#!/usr/bin/env python3
"""Extract each XA dialogue channel from the local Hercules disc."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import wave

from build_disc_pack import RAW, SECTOR_SIZE, parse_iso
from build_sound_banks import fnv1a


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    sdk = os.environ.get("N64_INST")
    ffmpeg = shutil.which("ffmpeg")
    if not sdk or not ffmpeg:
        parser.error("set N64_INST and install ffmpeg")
    converter = Path(sdk) / "bin" / ("audioconv64.exe" if os.name == "nt" else "audioconv64")
    output = (args.output / "xa").resolve()
    output.mkdir(parents=True, exist_ok=True)
    records = []
    known = {}
    with args.disc.open("rb") as disc, tempfile.TemporaryDirectory(prefix="herc-xa-") as temp:
        work = Path(temp)
        for name, lba, size in parse_iso(disc):
            if not name.startswith("XA/"):
                continue
            blocks = (size + SECTOR_SIZE - 1) // SECTOR_SIZE
            channels = [bytearray() for _ in range(32)]
            disc.seek(lba * RAW)
            for _ in range(blocks):
                sector = disc.read(RAW)
                if len(sector) != RAW:
                    raise ValueError(f"truncated XA stream {name}")
                if sector[18] & 4:
                    if sector[16] != 1 or sector[17] >= len(channels):
                        raise ValueError(f"unexpected subheader in {name}")
                    channels[sector[17]].extend(sector)
            ids = []
            for raw in channels:
                if not raw:
                    ids.append(0)
                    continue
                (work / "voice.str").write_bytes(raw)
                subprocess.run([ffmpeg, "-v", "error", "-y", "-f", "psxstr", "-i", "voice.str",
                                "-c:a", "pcm_s16le", "-ar", "24000", "voice.wav"], cwd=work, check=True)
                with wave.open(str(work / "voice.wav"), "rb") as voice:
                    pcm = voice.readframes(voice.getnframes())
                if not any(pcm):
                    ids.append(0)
                    continue
                key = fnv1a(pcm)
                if not key or (key in known and known[key] != pcm):
                    raise ValueError(f"XA audio key collision in {name}")
                ids.append(key)
                if key not in known:
                    known[key] = pcm
                    wav = work / f"{key:08x}.wav"
                    (work / "voice.wav").replace(wav)
                    subprocess.run([str(converter), "--wav-compress", "3", "--output", str(output), wav.name],
                                   cwd=work, check=True)
            records.append(struct.pack(">34I", lba, lba + blocks, *ids))
            print(f"{name}: {sum(bool(key) for key in ids)} active channels", flush=True)
    (output / "index.bin").write_bytes(b"HXA1" + struct.pack(">I", len(records)) + b"".join(records))
    print(f"{len(known)} voice tracks, {sum(f.stat().st_size for f in output.iterdir())} bytes")


if __name__ == "__main__":
    main()
