#!/usr/bin/env python3
"""Generate N64 image descriptor table (and optional legacy signature table).

Reads EX/* and OV/* directly from the SCES-00891 ISO 9660 disc image and
overlays.json manifest, emitting port/n64/include/image_signatures.h with:
  - EngineImageInfo / k_engine_descriptors (no memory signatures)
  - OverlayImageInfo / k_overlay_descriptors (no memory signatures)
  - Legacy ImageSignature / k_engine_signatures / k_overlay_signatures guarded
    by #ifndef HERC_NO_LEGACY_SIGNATURES for compatibility until trampoline.c
    is switched fully to loader-decided activation.
"""

import json
import struct
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent.parent.parent
DISC_BIN = BASE_DIR / "versions" / "SCES-00891" / "disc" / "Disney's Action Game featuring Hercules (Europe).bin"
MANIFEST = BASE_DIR / "versions" / "SCES-00891" / "aot" / "overlays.json"
OUTPUT_H = BASE_DIR / "n64" / "include" / "image_signatures.h"

RAW = 2352
SECTOR_SIZE = 2048


def read_sector_data(f, lba):
    f.seek(lba * RAW)
    raw = f.read(RAW)
    return raw[24:24 + SECTOR_SIZE]


def parse_iso(f):
    pvd = read_sector_data(f, 16)
    if pvd[1:6] != b"CD001":
        raise RuntimeError("Not an ISO 9660 image!")
    root_rec = pvd[156:156 + 34]
    root_lba = struct.unpack("<I", root_rec[2:6])[0]
    root_size = struct.unpack("<I", root_rec[10:14])[0]

    def records(lba, size):
        sectors = (size + SECTOR_SIZE - 1) // SECTOR_SIZE
        buf = bytearray()
        for i in range(sectors):
            buf.extend(read_sector_data(f, lba + i))
        pos = 0
        while pos < size:
            n = buf[pos]
            if n == 0:
                pos = ((pos // SECTOR_SIZE) + 1) * SECTOR_SIZE
                continue
            rec = buf[pos:pos + n]
            ext = struct.unpack_from("<I", rec, 2)[0]
            length = struct.unpack_from("<I", rec, 10)[0]
            flags, nlen = rec[25], rec[32]
            name = rec[33:33 + nlen]
            if name not in (b"\x00", b"\x01"):
                yield name.decode("latin1", "ignore").split(";")[0], ext, length, bool(flags & 2)
            pos += n

    def walk(lba, size, prefix=""):
        for name, ext, length, is_dir in records(lba, size):
            path = f"{prefix}{name}"
            if is_dir:
                yield from walk(ext, length, path + "/")
            else:
                yield path, ext, length

    return {path: (lba, size) for path, lba, size in walk(root_lba, root_size)}


def main():
    print(f"Reading disc: {DISC_BIN}")
    with open(DISC_BIN, "rb") as f:
        files = parse_iso(f)

        def read_file(fname):
            lba, sz = files[fname]
            secs = (sz + SECTOR_SIZE - 1) // SECTOR_SIZE
            f.seek(lba * RAW)
            raw = f.read(secs * RAW)
            return b"".join(raw[i * RAW + 24:i * RAW + 24 + SECTOR_SIZE] for i in range(secs))[:sz]

        engines = [
            ("TITLE",   "EX/TITLE.",   3, 0x80038350, 0x8007A884, 0x8005055C),
            ("ENGINE1", "EX/ENGINE1.", 1, 0x80038350, 0x80072048, 0x80038414),
            ("ENGINE3", "EX/ENGINE3.", 2, 0x80038350, 0x8006511C, 0x80038414),
        ]

        engine_entries = []
        for name, fname, eid, vram, gp, main_addr in engines:
            raw = read_file(fname)
            data = raw[2048:]  # payload after 2048-byte PS-X EXE header
            w0, w1, w2, w3 = struct.unpack("<4I", data[:16])
            mid_off = 0x400
            mid_w = struct.unpack("<I", data[mid_off:mid_off + 4])[0]
            lba, sz = files[fname]
            engine_entries.append((name, fname, eid, 0, vram, w0, w1, w2, w3, mid_off, mid_w, gp, main_addr, lba, sz))

        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        load_addresses = {
            name: int(image["load_addr"], 16)
            for image in manifest["images"] if "load_addr" in image
            for name in image["files"]
        }
        overlay_entries = []
        for i in range(1, 12):
            fname = f"OV/OV{i}."
            vram = load_addresses[fname]
            data = read_file(fname)
            sz = len(data)
            w0 = struct.unpack("<I", data[:4])[0] if sz >= 4 else 0
            w1 = struct.unpack("<I", data[4:8])[0] if sz >= 8 else 0
            w2 = struct.unpack("<I", data[8:12])[0] if sz >= 12 else 0
            w3 = struct.unpack("<I", data[12:16])[0] if sz >= 16 else 0
            mid_off = min(sz - 4, 0x100) if sz >= 4 else 0
            mid_w = struct.unpack("<I", data[mid_off:mid_off + 4])[0] if sz >= 4 else 0
            lba, disc_sz = files[fname]
            overlay_entries.append((f"OV{i}", fname, 0, i, vram, w0, w1, w2, w3, mid_off, mid_w, 0, 0, min(sz // 4, 4), lba, disc_sz))

    out_lines = [
        "/* Auto-generated image descriptor table for N64 loader-decided image switching */",
        "#ifndef IMAGE_SIGNATURES_H",
        "#define IMAGE_SIGNATURES_H",
        "",
        "#include <stdint.h>",
        "#include <stdbool.h>",
        "",
        "/* Clean loader-decided descriptors (no memory signature fields) */",
        "typedef struct {",
        "    const char* name;",
        "    const char* file_path;",
        "    uint32_t engine_id;",
        "    uint32_t vram_base;",
        "    uint32_t gp;",
        "    uint32_t main_entry;",
        "    uint32_t byte_size;",
        "} EngineImageInfo;",
        "",
        "typedef struct {",
        "    const char* name;",
        "    const char* file_path;",
        "    uint32_t level_id;",
        "    uint32_t vram_base;",
        "    uint32_t byte_size;",
        "} OverlayImageInfo;",
        "",
        f'#define HERC_ENGINE1_LEVEL_BASE 0x{load_addresses["OV/OV1."]:08x}u',
        f'#define HERC_ENGINE3_LEVEL_BASE 0x{load_addresses["OV/OV2."]:08x}u',
        "#define HERC_ENGINE_VRAM_BASE   0x80038350u",
        "",
        f"#define NUM_ENGINE_DESCRIPTORS {len(engine_entries)}",
        "static const EngineImageInfo k_engine_descriptors[NUM_ENGINE_DESCRIPTORS] = {",
    ]
    for name, fname, eid, _lid, vram, _w0, _w1, _w2, _w3, _mo, _mw, gp, main_addr, _lba, size in engine_entries:
        out_lines.append(f'    {{ "{name}", "{fname}", {eid}u, 0x{vram:08x}u, 0x{gp:08x}u, 0x{main_addr:08x}u, {size}u }},')
    out_lines.append("};")
    out_lines.append("")

    out_lines.append(f"#define NUM_OVERLAY_DESCRIPTORS {len(overlay_entries)}")
    out_lines.append("static const OverlayImageInfo k_overlay_descriptors[NUM_OVERLAY_DESCRIPTORS] = {")
    for name, fname, _eid, lid, vram, _w0, _w1, _w2, _w3, _mo, _mw, _gp, _ma, _hw, _lba, size in overlay_entries:
        out_lines.append(f'    {{ "{name}", "{fname}", {lid}u, 0x{vram:08x}u, {size}u }},')
    out_lines.append("};")
    out_lines.append("")

    # Legacy compatibility definitions for trampoline.c until Supervisor integrates patch
    out_lines.extend([
        "#ifndef HERC_NO_LEGACY_SIGNATURES",
        "typedef struct {",
        "    const char* name;",
        "    uint32_t engine_id;",
        "    uint32_t level_id;",
        "    uint32_t vram_base;",
        "    uint32_t word0;",
        "    uint32_t word1;",
        "    uint32_t word2;",
        "    uint32_t word3;",
        "    uint32_t mid_offset;",
        "    uint32_t mid_word;",
        "    uint32_t gp;",
        "    uint32_t main_entry;",
        "    uint32_t header_words;",
        "    uint32_t cart_lba, cart_bytes;",
        "} ImageSignature;",
        "",
        f"#define NUM_ENGINE_SIGNATURES {len(engine_entries)}",
        "static const ImageSignature k_engine_signatures[NUM_ENGINE_SIGNATURES] = {",
    ])
    for name, _fname, eid, lid, vram, w0, w1, w2, w3, mid_off, mid_w, gp, main_addr, lba, size in engine_entries:
        out_lines.append(f'    {{ "{name}", {eid}u, {lid}u, 0x{vram:08x}u, 0x{w0:08x}u, 0x{w1:08x}u, 0x{w2:08x}u, 0x{w3:08x}u, 0x{mid_off:x}u, 0x{mid_w:08x}u, 0x{gp:08x}u, 0x{main_addr:08x}u, 4u, {lba}u, {size}u }},')
    out_lines.append("};")
    out_lines.append("")
    out_lines.append(f"#define NUM_OVERLAY_SIGNATURES {len(overlay_entries)}")
    out_lines.append("static const ImageSignature k_overlay_signatures[NUM_OVERLAY_SIGNATURES] = {")
    for name, _fname, eid, lid, vram, w0, w1, w2, w3, mid_off, mid_w, gp, main_addr, header_words, lba, size in overlay_entries:
        out_lines.append(f'    {{ "{name}", {eid}u, {lid}u, 0x{vram:08x}u, 0x{w0:08x}u, 0x{w1:08x}u, 0x{w2:08x}u, 0x{w3:08x}u, 0x{mid_off:x}u, 0x{mid_w:08x}u, 0x{gp:08x}u, 0x{main_addr:08x}u, {header_words}u, {lba}u, {size}u }},')
    out_lines.append("};")
    out_lines.append("#endif /* HERC_NO_LEGACY_SIGNATURES */")
    out_lines.append("")
    out_lines.append("#endif /* IMAGE_SIGNATURES_H */")
    out_lines.append("")

    OUTPUT_H.write_text("\n".join(out_lines), encoding="utf-8")
    print(f"Generated {OUTPUT_H} with {len(engine_entries)} engines and {len(overlay_entries)} overlays.")


if __name__ == "__main__":
    main()
