#!/usr/bin/env python3
"""Convert local Hercules music sequences and banks to libdragon MID64 and SF64."""
import argparse
from array import array
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from build_disc_pack import SECTOR_SIZE, parse_iso, read_sector_data
from build_sound_banks import decode_sample, fnv1a, load_bank, load_bank_details, SAMPLE_RATE


def psx_adsr_step_samples(rate, mode_exp, increasing, start_level, target_level):
    """Simulate PS1 SPU ADSR counter (PSX-SPX) at 44100 Hz."""
    if increasing and start_level >= target_level:
        return 0
    if not increasing and start_level <= target_level:
        return 0
    shift = rate >> 2
    base = (7 - (rate & 3)) if increasing else -(8 - (rate & 3))
    cycle_shift = max(0, shift - 11)
    step_shift = max(0, 11 - shift)
    base_step = base << step_shift
    base_cycles = 1 << cycle_shift
    level = start_level
    samples = 0
    max_samples = SAMPLE_RATE * 12
    while samples < max_samples:
        cycles = base_cycles
        step = base_step
        if increasing:
            if mode_exp and level > 0x6000:
                cycles *= 4
            level += step
            samples += cycles
            if level >= target_level:
                break
        else:
            if mode_exp:
                step = (step * level) >> 15
                if step == 0:
                    step = -1
            level += step
            samples += cycles
            if level <= target_level:
                break
    return min(samples, max_samples)


def sec_to_timecents(sec):
    sec = max(0.001, min(sec, 100.0))
    return max(-12000, min(8000, round(1200.0 * math.log2(sec))))


def psx_adsr_to_sf2(adsr1, adsr2):
    """Convert PS1 hardware ADSR1/ADSR2 pair into SF2 volEnv generators."""
    am = (adsr1 >> 15) & 1
    ar = (adsr1 >> 8) & 0x7F
    dr = (adsr1 >> 4) & 0x0F
    sl = adsr1 & 0x0F
    sm = (adsr2 >> 15) & 1
    sd = (adsr2 >> 14) & 1
    sr = (adsr2 >> 6) & 0x7F
    rm = (adsr2 >> 5) & 1
    rr = adsr2 & 0x1F

    attack_s = psx_adsr_step_samples(ar, bool(am), True, 0, 0x7FFF) / float(SAMPLE_RATE)
    sustain_level = (sl + 1) * 0x800
    if sl == 15:
        if sd == 1 and sr < 127:
            decay_s = psx_adsr_step_samples(sr, bool(sm), False, 0x7FFF, 0x200) / float(SAMPLE_RATE)
            sustain_cb = 1440
        else:
            decay_s = 0.001
            sustain_cb = 0
    else:
        decay_s = psx_adsr_step_samples(dr * 4, True, False, 0x7FFF, sustain_level) / float(SAMPLE_RATE)
        sustain_cb = max(0, min(1440, round(-200.0 * math.log10((sl + 1) / 16.0))))
    release_s = min(4.0, psx_adsr_step_samples(rr * 4, bool(rm), False, 0x7FFF, 0x100) / float(SAMPLE_RATE))
    return (
        sec_to_timecents(attack_s),
        sec_to_timecents(decay_s),
        sustain_cb,
        sec_to_timecents(release_s),
    )


def convert_sequence(seq, pb_ranges=None):
    if seq[:8] != b"pQES\0\0\0\1":
        raise ValueError("unsupported sequence header")
    division = seq[8:10]
    track = bytearray(b"\0\xff\x51\x03" + seq[10:13])
    track += bytes((0, 0xFF, 0x58, 4, seq[13], seq[14], 24, 8))
    # The original bank has program 0 drums on MIDI channel 10, not GM bank 128.
    track.extend(b"\0\xb9\0\0\0\xb9\x20\0\0\xc9\0")
    pos = 15
    running = 0
    while pos < len(seq):
        start = pos
        while pos < len(seq) and seq[pos] & 0x80:
            pos += 1
        if pos >= len(seq) or pos - start > 3:
            raise ValueError("invalid sequence time delta")
        track.extend(seq[start:pos + 1])
        pos += 1
        if seq[pos] & 0x80:
            status = seq[pos]
            pos += 1
        else:
            if not running:
                raise ValueError("sequence event has no status")
            status = running
        track.append(status)
        if status == 0xFF:
            running = status
            kind = seq[pos]
            pos += 1
            track.append(kind)
            if kind == 0x2F:
                track.append(0)
                if pos < len(seq) and seq[pos] == 0:
                    pos += 1
                midi = b"MThd" + struct.pack(">IHH", 6, 0, 1) + division
                return midi + b"MTrk" + struct.pack(">I", len(track)) + track, pos
            if kind != 0x51:
                raise ValueError(f"unsupported sequence meta event {kind:#x} at {pos:#x}")
            track.extend(b"\3" + seq[pos:pos + 3])
            pos += 3
            continue
        if not 0x80 <= status < 0xF0:
            raise ValueError(f"unsupported sequence status {status:#x} at {pos:#x}")
        running = status
        length = 1 if status >> 4 in (12, 13) else 2
        operands = seq[pos:pos + length]
        if len(operands) != length or any(byte & 0x80 for byte in operands):
            raise ValueError(f"invalid sequence operands at {pos:#x}")
        track.extend(operands)
        pos += length
        # Apply per-program PS1 VAB pitch bend range via MIDI RPN 0,0 (SF64 defaults to +/-2).
        if pb_ranges and (status >> 4) == 0xC:
            ch = status & 0x0F
            prog = operands[0]
            pb_max = pb_ranges.get(prog)
            if pb_max is not None and pb_max != 2:
                pb_max = max(0, min(24, pb_max))
                cc = 0xB0 | ch
                track.extend(bytes((
                    0, cc, 101, 0,
                    0, cc, 100, 0,
                    0, cc, 6, pb_max,
                    0, cc, 38, 0,
                    0, cc, 101, 127,
                    0, cc, 100, 127,
                )))
    raise ValueError("sequence has no end event")


def riff_chunk(tag, data):
    return tag + struct.pack("<I", len(data)) + data + (b"\0" if len(data) % 2 else b"")


def riff_list(kind, chunks):
    return riff_chunk(b"LIST", kind + b"".join(riff_chunk(tag, body) for tag, body in chunks))


def soundfont(tone_map, samples, vab_mvol=127, program_pans=None, tone_adsrs=None):
    sample_data = array("h")
    sample_headers = bytearray()
    indices = {}
    for number, data in samples.items():
        pcm, loop = decode_sample(data)
        if not pcm:
            continue
        begin, end = len(sample_data), len(sample_data) + len(pcm)
        looping = loop is not None and loop + 4 < len(pcm)
        indices[number] = (len(sample_headers) // 46, looping)
        loop_start = begin + loop if looping else begin
        sample_headers.extend(struct.pack("<20s5IBbHH", f"Sample {number}".encode(),
                                          begin, end, loop_start, end, SAMPLE_RATE, 60, 0, 0, 1))
        sample_data.extend(pcm)
        sample_data.extend([0] * 46)
    sample_headers.extend(struct.pack("<20s5IBbHH", b"EOS", 0, 0, 0, 0, 0, 0, 0, 0, 0))
    if sys.byteorder != "little":
        sample_data.byteswap()

    presets, preset_bags, preset_gens = bytearray(), bytearray(), bytearray()
    instruments, inst_bags, inst_gens = bytearray(), bytearray(), bytearray()
    for program in range(128):
        first, count, volume = struct.unpack_from(">HBB", tone_map, 4 + program * 4)
        prog_pan = program_pans.get(program, 64) if program_pans else 64
        zones = []
        for tone_idx, tone in enumerate(range(first, first + count)):
            offset = 4 + 128 * 4 + tone * 8
            sample, root, fine, gain, pan, low, high, _ = tone_map[offset:offset + 8]
            if sample not in indices or not gain or not volume or not vab_mvol:
                continue
            sample_index, looping = indices[sample]
            linear_gain = (gain * volume * vab_mvol) / (127.0 * 127.0 * 127.0)
            attenuation = min(1440, round(-200.0 * math.log10(linear_gain)))
            eff_pan = max(0, min(127, prog_pan + pan - 64))
            sf2_pan = round((eff_pan - 64) * 500 / 64)
            generators = [
                (43, low | (high << 8)),
                (17, sf2_pan),
            ]
            if tone_adsrs and (program, tone_idx) in tone_adsrs:
                adsr1, adsr2 = tone_adsrs[(program, tone_idx)]
                att_tc, dec_tc, sus_cb, rel_tc = psx_adsr_to_sf2(adsr1, adsr2)
                generators.extend((
                    (34, att_tc),
                    (36, dec_tc),
                    (37, sus_cb),
                    (38, rel_tc),
                ))
            generators.extend((
                (48, attenuation),
                (52, -round(fine * 100 / 128)),
                (54, 1 if looping else 0),
                (58, root),
                (53, sample_index),
            ))
            zones.append(tuple(generators))
        if not zones:
            continue
        name = f"Program {program}".encode()
        presets.extend(struct.pack("<20sHHHIII", name, program, 0, len(preset_bags) // 4, 0, 0, 0))
        preset_bags.extend(struct.pack("<HH", len(preset_gens) // 4, 0))
        preset_gens.extend(struct.pack("<HH", 41, len(instruments) // 22))
        instruments.extend(struct.pack("<20sH", name, len(inst_bags) // 4))
        for generators in zones:
            inst_bags.extend(struct.pack("<HH", len(inst_gens) // 4, 0))
            for operator, value in generators:
                inst_gens.extend(struct.pack("<HH", operator, value & 0xFFFF))
    presets.extend(struct.pack("<20sHHHIII", b"EOP", 0, 0, len(preset_bags) // 4, 0, 0, 0))
    instruments.extend(struct.pack("<20sH", b"EOI", len(inst_bags) // 4))
    preset_bags.extend(struct.pack("<HH", len(preset_gens) // 4, 0))
    inst_bags.extend(struct.pack("<HH", len(inst_gens) // 4, 0))
    preset_gens.extend(b"\0" * 4)
    inst_gens.extend(b"\0" * 4)
    info = riff_list(b"INFO", ((b"ifil", struct.pack("<HH", 2, 1)), (b"INAM", b"Hercules\0")))
    waves = riff_list(b"sdta", ((b"smpl", sample_data.tobytes()),))
    hydra = riff_list(b"pdta", ((b"phdr", presets), (b"pbag", preset_bags), (b"pmod", b"\0" * 10),
                               (b"pgen", preset_gens), (b"inst", instruments), (b"ibag", inst_bags),
                               (b"imod", b"\0" * 10), (b"igen", inst_gens), (b"shdr", sample_headers)))
    return riff_chunk(b"RIFF", b"sfbk" + info + waves + hydra)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--legacy-adsr", action="store_true",
                        help="omit SF2 ADSR generators for A/B performance comparison")
    args = parser.parse_args()
    sdk = os.environ.get("N64_INST")
    if not sdk:
        parser.error("set N64_INST to the libdragon SDK")
    converter = Path(sdk) / "bin" / ("audioconv64.exe" if os.name == "nt" else "audioconv64")
    out = (args.output / "music").resolve()
    out.mkdir(parents=True, exist_ok=True)
    sequences = set()
    with args.disc.open("rb") as disc, tempfile.TemporaryDirectory(prefix="herc-music-") as directory:
        scratch = Path(directory)
        for name, lba, size in parse_iso(disc):
            if not name.startswith(("SND/MU.", "SND/SEQ.")):
                continue
            data = b"".join(read_sector_data(disc, lba + i)[2]
                            for i in range((size + SECTOR_SIZE - 1) // SECTOR_SIZE))[:size]
            table_size = struct.unpack_from("<I", data)[0]
            offsets = struct.unpack_from(f"<{table_size // 4}I", data)
            bank = None
            pb_ranges = None
            if table_size >= 12:
                bank, tones, samples = load_bank(data)
                vab_mvol, program_pans, tone_adsrs, pb_ranges = load_bank_details(data)
                target = f"{bank:08x}.sf2"
                (scratch / target).write_bytes(soundfont(
                    tones, samples, vab_mvol, program_pans,
                    None if args.legacy_adsr else tone_adsrs))
                subprocess.run([str(converter), "--output", str(out), target], cwd=scratch, check=True)
            for offset, end in zip(offsets, (*offsets[1:], len(data))):
                sequence = data[offset:end]
                if not sequence.startswith(b"pQES"):
                    continue
                midi, consumed = convert_sequence(sequence, pb_ranges)
                key = fnv1a(sequence[:64])
                if key in sequences:
                    continue
                sequences.add(key)
                name_key = f"{key:08x}.mid"
                (scratch / name_key).write_bytes(midi)
                subprocess.run([str(converter), "--output", str(out), name_key], cwd=scratch, check=True)
                print(f"{name}: {key:08x} bank={bank if bank is None else format(bank, '08x')} bytes={consumed}", flush=True)
    print(f"{len(sequences)} sequences")


if __name__ == "__main__":
    main()
