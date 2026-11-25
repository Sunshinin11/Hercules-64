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
from build_sound_banks import decode_sample, fnv1a, load_bank, SAMPLE_RATE


def convert_sequence(seq):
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
    raise ValueError("sequence has no end event")


def riff_chunk(tag, data):
    return tag + struct.pack("<I", len(data)) + data + (b"\0" if len(data) % 2 else b"")


def riff_list(kind, chunks):
    return riff_chunk(b"LIST", kind + b"".join(riff_chunk(tag, body) for tag, body in chunks))


def soundfont(tone_map, samples):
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
        zones = []
        for tone in range(first, first + count):
            offset = 4 + 128 * 4 + tone * 8
            sample, root, fine, gain, pan, low, high, _ = tone_map[offset:offset + 8]
            if sample not in indices or not gain or not volume:
                continue
            sample_index, looping = indices[sample]
            attenuation = min(1440, round(-200 * math.log10(gain * volume / (127 * 127))))
            zones.append(((43, low | (high << 8)), (17, round((pan - 64) * 500 / 64)),
                          (48, attenuation), (58, root), (52, -round(fine * 100 / 128)),
                          (54, 1 if looping else 0), (53, sample_index)))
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
            if table_size >= 12:
                bank, tones, samples = load_bank(data)
                target = f"{bank:08x}.sf2"
                (scratch / target).write_bytes(soundfont(tones, samples))
                subprocess.run([str(converter), "--output", str(out), target], cwd=scratch, check=True)
            for offset, end in zip(offsets, (*offsets[1:], len(data))):
                sequence = data[offset:end]
                if not sequence.startswith(b"pQES"):
                    continue
                midi, consumed = convert_sequence(sequence)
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
