#!/usr/bin/env python3
"""Convert the local Hercules disc movies into native libdragon H.264 and wav64."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from build_disc_pack import parse_iso, RAW, SECTOR_SIZE


def parse_movies(disc):
    with disc.open("rb") as source:
        return [(name, lba, size) for name, lba, size in parse_iso(source)
                if name.startswith("MV/")]


def convert(movie, disc, output, converter, ffmpeg, ffprobe, quality):
    name, lba, size = movie
    key = f"mv{lba:05d}"
    with tempfile.TemporaryDirectory(prefix="herc-fmv-") as directory:
        work = Path(directory)
        raw, lossless = work / f"{key}.str", work / f"{key}.mkv"
        byte_size = ((size + SECTOR_SIZE - 1) // SECTOR_SIZE) * RAW
        with disc.open("rb") as source, raw.open("wb") as target:
            source.seek(lba * RAW)
            while byte_size:
                data = source.read(min(byte_size, 1024 * 1024))
                if not data:
                    raise ValueError(f"truncated STR sectors for {name}")
                target.write(data)
                byte_size -= len(data)
        subprocess.run([ffmpeg, "-hide_banner", "-v", "error", "-i", str(raw),
                        "-map", "0:v:0", "-map", "0:a:0?", "-c:v", "ffv1",
                        "-c:a", "pcm_s16le", str(lossless)], check=True)
        subprocess.run([str(converter), "--no-progress", "--codec", "h264",
                        "--width", "320", "--quality", str(quality),
                        "--audio-parms", "18900,1",
                        "--ffmpeg-opts",
                        "-profile:v baseline -level 1.3 -x264-params ref=1:dpb-size=1:bframes=0:cabac=0",
                        "--ffmpeg-path", ffmpeg, "--ffprobe-path", ffprobe,
                        "--output", str(work), str(lossless)], check=True)
        video = work / f"{key}.h264"
        audio = work / f"{key}.wav64"
        if not video.is_file() or not video.stat().st_size:
            raise ValueError(f"converter did not produce video for {name}")
        shutil.copyfile(video, output / video.name)
        if audio.is_file():
            shutil.copyfile(audio, output / audio.name)
        size = video.stat().st_size + (audio.stat().st_size if audio.is_file() else 0)
        return name, key, size


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--movie", action="append", help="movie name like M1, repeat to select several")
    parser.add_argument("--quality", default=56, type=int, choices=range(101), metavar="0..100")
    args = parser.parse_args()
    sdk = os.environ.get("N64_INST")
    ffmpeg, ffprobe = shutil.which("ffmpeg"), shutil.which("ffprobe")
    if not sdk or not ffmpeg or not ffprobe:
        parser.error("set N64_INST and install ffmpeg and ffprobe")
    converter = Path(sdk) / "bin" / ("videoconv64.exe" if os.name == "nt" else "videoconv64")
    movies = parse_movies(args.disc)
    if args.movie:
        names = {name.upper().rstrip(".") for name in args.movie}
        movies = [movie for movie in movies if movie[0].split("/")[-1].rstrip(".") in names]
        if len(movies) != len(names):
            parser.error("a requested movie was not found on the disc")
    args.output.mkdir(parents=True, exist_ok=True)
    total = 0
    for movie in movies:
        name, key, size = convert(movie, args.disc, args.output, converter, ffmpeg, ffprobe, args.quality)
        print(f"{name}: {key}, {size} bytes", flush=True)
        total += size
    print(f"{len(movies)} movies, {total} bytes total")


if __name__ == "__main__":
    main()
