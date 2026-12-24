#!/usr/bin/env python3
"""Convert Hercules's local SND banks into WAV64 samples and native tone maps."""
import argparse
from array import array
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import wave

from build_disc_pack import SECTOR_SIZE, parse_iso, read_sector_data

SAMPLE_RATE = 44100
FILTERS = ((0, 0), (60, 0), (115, -52), (98, -55), (122, -60))


def fnv1a(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


def decode_sample(data):
    pcm = array("h")
    previous = older = 0
    loop = None
    for offset in range(0, len(data), 16):
        mode, flags = data[offset:offset + 2]
        if flags == 7:
            break
        predictor, shift = mode >> 4, min(mode & 15, 12)
        if predictor >= len(FILTERS):
            raise ValueError(f"invalid ADPCM filter {predictor} at {offset}")
        a, b = FILTERS[predictor]
        if flags & 4:
            loop = len(pcm)
        for byte in data[offset + 2:offset + 16]:
            for nibble in (byte & 15, byte >> 4):
                residual = ((nibble if nibble < 8 else nibble - 16) << 12) >> shift
                value = residual + ((a * previous + b * older + 32) >> 6)
                value = max(-32768, min(32767, value))
                pcm.append(value)
                older, previous = previous, value
        if flags & 1:
            return pcm, loop if flags & 2 else None
    return pcm, None


def load_bank(data):
    body_offset, vh_offset, end = struct.unpack_from("<3I", data)
    if not 12 <= body_offset < vh_offset < end <= len(data):
        raise ValueError("invalid sound resource offsets")
    vh, body = data[vh_offset:end], data[body_offset:vh_offset]
    if vh[:4] != b"pBAV":
        raise ValueError("sound resource has no bank header")
    programs, _, samples = struct.unpack_from("<3H", vh, 18)
    if programs > 128 or samples > 255:
        raise ValueError("invalid bank dimensions")
    sizes = struct.unpack_from("<256H", vh, 2080 + programs * 512)
    if sum(sizes) * 8 != len(body):
        raise ValueError("sample sizes do not match sound bank body")
    tone_maps = bytearray(128 * 4)
    tones = bytearray()
    block = 2080
    for program in range(128):
        attributes = vh[32 + program * 16:48 + program * 16]
        count = attributes[0]
        if not count:
            continue
        if count > 16:
            raise ValueError("invalid number of tones in a program")
        struct.pack_into(">HBB", tone_maps, program * 4, len(tones) // 8, count, attributes[1])
        for index in range(count):
            t = vh[block + index * 32:block + (index + 1) * 32]
            sample = struct.unpack_from("<H", t, 22)[0]
            if not sample <= samples:
                raise ValueError("tone references an invalid sample")
            tones.extend((sample, t[4], t[5], t[2], t[3], t[6], t[7], 0))
        block += 512
    if block != 2080 + programs * 512:
        raise ValueError("programs do not match the bank tone table")
    waves = {}
    offset = 0
    for sample, size in enumerate(sizes[:samples + 1]):
        if size:
            waves[sample] = body[offset:offset + size * 8]
        offset += size * 8
    asset_id = fnv1a(vh + body)
    return asset_id, b"HSB1" + tone_maps + tones, waves


def load_bank_details(data):
    """Return extra PS1 VAB metadata (vab_mvol, program_pans, tone_adsrs, pb_ranges)."""
    body_offset, vh_offset, end = struct.unpack_from("<3I", data)
    if not 12 <= body_offset < vh_offset < end <= len(data):
        raise ValueError("invalid sound resource offsets")
    vh = data[vh_offset:end]
    if vh[:4] != b"pBAV":
        raise ValueError("sound resource has no bank header")
    programs = struct.unpack_from("<H", vh, 18)[0]
    vab_mvol = vh[24]
    program_pans = {}
    tone_adsrs = {}
    pb_ranges = {}
    block = 2080
    for program in range(128):
        attributes = vh[32 + program * 16:48 + program * 16]
        count = attributes[0]
        if not count:
            continue
        program_pans[program] = attributes[4]
        pb_max = 0
        for index in range(count):
            t = vh[block + index * 32:block + (index + 1) * 32]
            adsr1, adsr2 = struct.unpack_from("<HH", t, 16)
            tone_adsrs[(program, index)] = (adsr1, adsr2)
            pb_max = max(pb_max, t[13])
        pb_ranges[program] = pb_max
        block += 512
    if block != 2080 + programs * 512:
        raise ValueError("programs do not match the bank tone table")
    return vab_mvol, program_pans, tone_adsrs, pb_ranges


def convert_sample(data, key, output, converter, scratch):
    pcm, loop = decode_sample(data)
    if not pcm:
        return False
    if sys.byteorder != "little":
        pcm.byteswap()
    source = scratch / f"{key}.wav"
    with wave.open(str(source), "wb") as out:
        out.setparams((1, 2, SAMPLE_RATE, 0, "NONE", "not compressed"))
        out.writeframes(pcm.tobytes())
    args = [str(converter), "--wav-compress", "1", "--output", str(output.resolve())]
    if loop is not None and loop < len(pcm):
        args += ["--wav-loop", "true", "--wav-loop-offset", str(loop)]
    result = subprocess.run([*args, source.name], cwd=scratch, capture_output=True)
    if result.returncode:
        # The SDK's VADPCM encoder can reject some very short waveforms.
        # Keep those samples as native PCM, including their original loops.
        args[2] = "0"
        subprocess.run([*args, source.name], cwd=scratch, check=True)
    return True


def pack_attributes(header):
    programs = struct.unpack_from("<H", header, 18)[0]
    if programs > 128 or len(header) < 2080 + programs * 512 + 512:
        raise ValueError("invalid VAB attribute table")
    records, tones = bytearray(), bytearray()
    offset = 2080
    for program in range(128):
        record = header[32 + program * 16:48 + program * 16]
        count = record[0]
        if count > 16:
            raise ValueError("invalid VAB program tone count")
        records.extend(record)
        records.extend(struct.pack(">HH", len(tones) // 32, 0))
        if count:
            tones.extend(header[offset:offset + count * 32])
            offset += 512
    if offset != 2080 + programs * 512:
        raise ValueError("VAB program count differs from tone records")
    return b"HAT1" + records + tones


def write_attributes(data, output):
    _, start, end = struct.unpack_from("<3I", data)
    if start + 32 > end or end > len(data) or data[start:start + 4] != b"pBAV":
        return
    header = data[start:end]
    programs = struct.unpack_from("<H", header, 18)[0]
    header = header[:2080 + programs * 512 + 512]
    key = fnv1a(header)
    path = output / f"{key:08x}.bin"
    attributes = pack_attributes(header)
    if path.exists() and path.read_bytes() != attributes:
        raise ValueError(f"VAB attribute key collision: {key:08x}")
    path.write_bytes(attributes)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--attributes-only", action="store_true")
    args = parser.parse_args()
    sdk = os.environ.get("N64_INST")
    if not sdk and not args.attributes_only:
        parser.error("set N64_INST to the libdragon SDK")
    converter = Path(sdk or "") / "bin" / ("audioconv64.exe" if os.name == "nt" else "audioconv64")
    output = args.output / "sfx"
    attributes = args.output / "sfxattr"
    attributes.mkdir(parents=True, exist_ok=True)
    if not args.attributes_only:
        output.mkdir(parents=True, exist_ok=True)
    seen = {}
    count = 0
    with args.disc.open("rb") as disc, tempfile.TemporaryDirectory(prefix="herc-sfx-") as scratch:
        for name, lba, size in parse_iso(disc):
            if not name.startswith(("SND/SN.", "SND/MU.")):
                continue
            data = b"".join(read_sector_data(disc, lba + i)[2]
                            for i in range((size + SECTOR_SIZE - 1) // SECTOR_SIZE))[:size]
            write_attributes(data, attributes)
            if args.attributes_only or not name.startswith("SND/SN."):
                continue
            asset_id, tone_map, samples = load_bank(data)
            if asset_id in seen:
                if seen[asset_id] != (tone_map, samples):
                    raise ValueError(f"sound bank key collision for {name}")
                continue
            seen[asset_id] = tone_map, samples
            key = f"{asset_id:08x}"
            for sample, sample_data in samples.items():
                count += convert_sample(sample_data, f"{key}-{sample:02x}", output, converter, Path(scratch))
            (output / f"{key}.bin").write_bytes(tone_map)
            print(f"{name}: {key}, {len(samples)} samples", flush=True)
    print(f"{len(list(attributes.glob('*.bin')))} attribute tables")
    if not args.attributes_only:
        print(f"{len(seen)} banks, {count} samples converted")


if __name__ == "__main__":
    main()
