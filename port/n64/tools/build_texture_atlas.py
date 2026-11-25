#!/usr/bin/env python3
"""Replay F6 texture captures offline and export RDP-ready tiles and palettes."""
import argparse
import json
from pathlib import Path
import struct
import zlib


VRAM_WIDTH = 1024
VRAM_HEIGHT = 512
TILE_WIDTH = 64
TILE_HEIGHT = (64, 32, 16)


def rgba5551(word):
    if word == 0:
        return 0
    return ((word & 31) << 11) | ((word & 0x3E0) << 1) | ((word & 0x7C00) >> 9) | 1


class Capture:
    def __init__(self):
        self.words = bytearray(VRAM_WIDTH * VRAM_HEIGHT * 2)

    @staticmethod
    def offset(x, y):
        return ((y % VRAM_HEIGHT) * VRAM_WIDTH + x % VRAM_WIDTH) * 2

    def word(self, x, y):
        return struct.unpack_from(">H", self.words, self.offset(x, y))[0]

    def upload(self, x, y, width, height, data):
        for row in range(height):
            column = 0
            while column < width:
                first = (x + column) % VRAM_WIDTH
                count = min(width - column, VRAM_WIDTH - first)
                offset = self.offset(first, y + row)
                source = (row * width + column) * 2
                self.words[offset:offset + count * 2] = data[source:source + count * 2]
                column += count

    def apply(self, event, directory):
        operation = event["operation"]
        x, y, w, h = (event[name] for name in ("x", "y", "width", "height"))
        if w <= 0 or h <= 0 or operation == "store":
            return
        if operation == "move":
            dx, dy = event["dst_x"], event["dst_y"]
            reverse = (dy, dx) > (y, x)
            rows = range(h - 1, -1, -1) if reverse else range(h)
            columns = range(w - 1, -1, -1) if reverse else range(w)
            for row in rows:
                for column in columns:
                    src = self.offset(x + column, y + row)
                    dst = self.offset(dx + column, dy + row)
                    self.words[dst:dst + 2] = self.words[src:src + 2]
            return
        if operation == "clear":
            data = struct.pack(">H", event["color"]) * (w * h)
        elif operation in {"load", "clut", "tpage"}:
            data = (directory / event["payload"]).read_bytes()
            if len(data) != 2 * w * h or f"{zlib.crc32(data):08x}" != event["crc32"]:
                raise ValueError(f"invalid data for frame {event['frame']}")
        else:
            raise ValueError(f"unknown operation {operation!r}")
        self.upload(x, y, w, h, data)

    def tile(self, page, fmt, u, v):
        height = TILE_HEIGHT[fmt] if fmt in (0, 1, 2) else 0
        if not (height and 0 <= u < 256 and 0 <= v < 256 and u % 64 == v % height == 0):
            raise ValueError("expected an aligned CI4, CI8 or RGBA16 tile")
        x = (page & 15) * 64 + (u >> (2 - fmt))
        y = ((page >> 4) & 1) * 256 + v
        data = bytearray()
        for row in range(height):
            for i in range(TILE_WIDTH >> (2 - fmt)):
                word = self.word(x + i, y + row)
                if fmt == 0:
                    data.extend(((word & 15) * 16 + ((word >> 4) & 15),
                                 ((word >> 8) & 15) * 16 + (word >> 12)))
                elif fmt == 1:
                    data.extend((word & 255, word >> 8))
                else:
                    data.extend(struct.pack(">H", rgba5551(word)))
        return data

    def palette(self, clut, fmt):
        if fmt not in (0, 1):
            raise ValueError("expected a CI4 or CI8 palette")
        x, y = (clut & 63) * 16, (clut >> 6) & 511
        words = [self.word(x + i, y) for i in range(16 if fmt == 0 else 256)]
        rgba = [rgba5551(word) for word in words]
        opaque = [color if not word & 0x8000 else 0 for color, word in zip(rgba, words)]
        translucent = [color if word & 0x8000 else 0 for color, word in zip(rgba, words)]
        return struct.pack(f">{len(words) * 3}H", *rgba, *opaque, *translucent)


def pack_requests(events, requests, directory):
    if not requests:
        raise ValueError("no texture requests in capture")
    image = Capture()
    pool, index = bytearray(), []
    offsets = {}
    applied = 0
    for request in requests:
        epoch = request["epoch"]
        if not applied <= epoch <= len(events):
            raise ValueError(f"request epoch {epoch} out of order or outside capture")
        for event in events[applied:epoch]:
            image.apply(event, directory)
        applied = epoch
        kind, key = request["kind"], request["key"]
        data = bytes(image.tile(*key) if kind == "tile" else image.palette(*key))
        checksum = f"{zlib.crc32(data):08x}"
        if checksum != request["crc32"]:
            raise ValueError(f"frame {request['frame']} {kind} {key}: "
                             f"runtime CRC {request['crc32']}, offline CRC {checksum}")
        if data not in offsets:
            offsets[data] = len(pool)
            pool.extend(data)
        index.append({**request, "offset": offsets[data], "size": len(data)})
    return pool, index


def pack_direct_uploads(events, requests, directory):
    used_tiles = set()
    for request in requests:
        if request["kind"] == "tile":
            page, fmt, u, v = request["key"]
            x = (page & 15) * 64 + (u >> (2 - fmt))
            y = (page >> 4) * 256 + v
            used_tiles.add((fmt, x, y))

    entries = {}
    for event in events:
        operation = event["operation"]
        if operation not in {"load", "tpage"}:
            continue
        x, y, width, height = (event[k] for k in ("x", "y", "width", "height"))
        if not (0 <= x < VRAM_WIDTH and 0 <= y < VRAM_HEIGHT and
                0 < width <= VRAM_WIDTH - x and 0 < height <= VRAM_HEIGHT - y):
            continue
        formats = (event["format"],) if operation == "tpage" else (0, 1, 2)
        best = None
        for fmt in formats:
            if fmt not in (0, 1, 2):
                continue
            bw, bh = 16 << fmt, TILE_HEIGHT[fmt]
            columns = range((x + bw - 1) // bw * bw, x + width - bw + 1, bw)
            rows = range((y + bh - 1) // bh * bh, y + height - bh + 1, bh)
            if not columns or not rows:
                continue
            hits = sum((fmt, column, row) in used_tiles for row in rows for column in columns)
            if operation == "load" and not hits:
                continue
            if best is None or hits > best[0]:
                best = hits, fmt, rows, columns
        if best is None:
            continue
        _, fmt, rows, columns = best
        raw = (directory / event["payload"]).read_bytes()
        key = (x, y, width, height, fmt, raw)
        if key in entries:
            continue
        source = Capture()
        source.apply(event, directory)
        tiles = bytearray()
        for row in rows:
            for column in columns:
                page = column // 64 | ((row // 256) << 4)
                u = (column % 64) << (2 - fmt)
                tiles.extend(source.tile(page, fmt, u, row % 256))
        entries[key] = tiles
    # Palette colors are keyed by their exact source words, including STP.
    image = Capture()
    applied = 0
    for request in requests:
        if request["kind"] != "palette":
            continue
        epoch = request["epoch"]
        if not applied <= epoch <= len(events):
            raise ValueError("palette request references an invalid epoch")
        for event in events[applied:epoch]:
            image.apply(event, directory)
        applied = epoch
        clut, fmt = request["key"]
        x, y = (clut & 63) * 16, (clut >> 6) & 511
        width = 16 if fmt == 0 else 256
        words = [image.word(x + column, y) for column in range(width)]
        raw = struct.pack(f">{width}H", *words)
        cooked = image.palette(clut, fmt)
        if f"{zlib.crc32(cooked):08x}" != request["crc32"]:
            raise ValueError(f"palette CRC differs at frame {request['frame']}")
        entries[x, y, width, 1, fmt + 3, raw] = cooked

    if not 0 < len(entries) <= 64:
        raise ValueError("expected 1 to 64 distinct aligned uploads")
    header = bytearray(struct.pack(">4sI", b"HTA2", len(entries)))
    blobs = bytearray()
    data_start = len(header) + len(entries) * 20
    for (x, y, w, h, fmt, raw), tiles in entries.items():
        offset = data_start + len(blobs)
        header.extend(struct.pack(">4H3I", x, y, w, h, offset, offset + len(raw), fmt))
        blobs.extend(raw)
        blobs.extend(tiles)
    return header + blobs, len(entries)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("payload_dir", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--after", type=int, help="zero-based event index")
    choice = parser.add_mutually_exclusive_group(required=True)
    choice.add_argument("--direct", action="store_true", help="build the runtime atlas")
    choice.add_argument("--pack", action="store_true", help="verify requests and write a deduplicated atlas")
    choice.add_argument("--tile", nargs=4, metavar=("PAGE", "FORMAT", "U", "V"),
                        type=lambda value: int(value, 0))
    choice.add_argument("--palette", nargs=2, metavar=("CLUT", "FORMAT"),
                        type=lambda value: int(value, 0))
    args = parser.parse_args()
    try:
        manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
        events = manifest["events"]
        if manifest["version"] != 1:
            raise ValueError("unsupported manifest version")
        if args.direct:
            data, count = pack_direct_uploads(events, manifest.get("requests", []), args.payload_dir)
            args.output.write_bytes(data)
            print(f"{count} exact uploads, {len(data)} bytes")
            return
        if args.pack:
            data, requests = pack_requests(events, manifest.get("requests", []), args.payload_dir)
            args.output.mkdir(parents=True, exist_ok=True)
            (args.output / "tiles.bin").write_bytes(data)
            (args.output / "index.json").write_text(
                json.dumps({"version": 1, "requests": requests}, indent=2) + "\n", encoding="utf-8")
            print(f"{len(requests)} verified requests, {len(data)} bytes")
            return
        if args.after is None or not 0 <= args.after < len(events):
            raise ValueError("specify a valid --after event for a single tile or palette")
        image = Capture()
        for event in events[:args.after + 1]:
            image.apply(event, args.payload_dir)
        data = image.tile(*args.tile) if args.tile is not None else image.palette(*args.palette)
    except (OSError, ValueError, KeyError) as error:
        parser.error(str(error))
    args.output.write_bytes(data)
    print(f"{len(data)} bytes, CRC32 {zlib.crc32(data):08x}")


if __name__ == "__main__":
    main()
