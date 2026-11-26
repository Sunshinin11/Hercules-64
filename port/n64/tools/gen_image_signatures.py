import os
import sys
import struct
import json
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent.parent.parent
DISC_BIN = BASE_DIR / "versions" / "SCES-00891" / "disc" / "Disney's Action Game featuring Hercules (Europe).bin"
FILELIST = BASE_DIR.parent / "decomp" / "filelist.txt"
MANIFEST = BASE_DIR / "versions" / "SCES-00891" / "aot" / "overlays.json"
OUTPUT_H = BASE_DIR / "n64" / "include" / "image_signatures.h"

RAW = 2352

def main():
    print(f"Reading disc: {DISC_BIN}")
    f = open(DISC_BIN, "rb")

    files = {}
    with open(FILELIST, "r") as fl:
        for line in fl:
            p = line.split()
            if len(p) >= 4:
                files[p[3]] = (int(p[0]), int(p[1]))

    def read_file(fname):
        lba, sz = files[fname]
        secs = (sz + 2047) // 2048
        f.seek(lba * RAW)
        raw = f.read(secs * RAW)
        data = b''.join(raw[i*RAW+24 : i*RAW+24+2048] for i in range(secs))[:sz]
        return data

    engines = [
        ("TITLE",   "EX/TITLE.",   3, 0x80038350, 0x8007A884, 0x8005055C),
        ("ENGINE1", "EX/ENGINE1.", 1, 0x80038350, 0x80072048, 0x80038414),
        ("ENGINE3", "EX/ENGINE3.", 2, 0x80038350, 0x8006511C, 0x80038414),
    ]

    engine_entries = []
    for name, fname, eid, vram, gp, main_addr in engines:
        data = read_file(fname)[2048:] # payload after 2048-byte PS-X EXE header
        w0, w1, w2, w3 = struct.unpack('<4I', data[:16])
        mid_off = 0x400
        mid_w = struct.unpack('<I', data[mid_off:mid_off+4])[0]
        engine_entries.append((name, eid, 0, vram, w0, w1, w2, w3, mid_off, mid_w, gp, main_addr, *files[fname]))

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
        w0 = struct.unpack('<I', data[:4])[0] if sz >= 4 else 0
        w1 = struct.unpack('<I', data[4:8])[0] if sz >= 8 else 0
        w2 = struct.unpack('<I', data[8:12])[0] if sz >= 12 else 0
        w3 = struct.unpack('<I', data[12:16])[0] if sz >= 16 else 0
        mid_off = min(sz - 4, 0x100) if sz >= 4 else 0
        mid_w = struct.unpack('<I', data[mid_off:mid_off+4])[0] if sz >= 4 else 0
        overlay_entries.append((f"OV{i}", 0, i, vram, w0, w1, w2, w3, mid_off, mid_w, 0, 0, min(sz // 4, 4), *files[fname]))

    out_lines = [
        "/* Auto-generated image signatures and entry table for N64 dynamic image switching */",
        "#ifndef IMAGE_SIGNATURES_H",
        "#define IMAGE_SIGNATURES_H",
        "",
        "#include <stdint.h>",
        "#include <stdbool.h>",
        "",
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
        f'#define HERC_ENGINE1_LEVEL_BASE 0x{load_addresses["OV/OV1."]:08x}u',
        f'#define HERC_ENGINE3_LEVEL_BASE 0x{load_addresses["OV/OV2."]:08x}u',
        "",
        f"#define NUM_ENGINE_SIGNATURES {len(engine_entries)}",
        "static const ImageSignature k_engine_signatures[NUM_ENGINE_SIGNATURES] = {",
    ]

    for name, eid, lid, vram, w0, w1, w2, w3, mid_off, mid_w, gp, main_addr, lba, size in engine_entries:
        out_lines.append(f'    {{ "{name}", {eid}u, {lid}u, 0x{vram:08x}u, 0x{w0:08x}u, 0x{w1:08x}u, 0x{w2:08x}u, 0x{w3:08x}u, 0x{mid_off:x}u, 0x{mid_w:08x}u, 0x{gp:08x}u, 0x{main_addr:08x}u, 4u, {lba}u, {size}u }},')
    out_lines.append("};")
    out_lines.append("")

    out_lines.append(f"#define NUM_OVERLAY_SIGNATURES {len(overlay_entries)}")
    out_lines.append("static const ImageSignature k_overlay_signatures[NUM_OVERLAY_SIGNATURES] = {")
    for name, eid, lid, vram, w0, w1, w2, w3, mid_off, mid_w, gp, main_addr, header_words, lba, size in overlay_entries:
        out_lines.append(f'    {{ "{name}", {eid}u, {lid}u, 0x{vram:08x}u, 0x{w0:08x}u, 0x{w1:08x}u, 0x{w2:08x}u, 0x{w3:08x}u, 0x{mid_off:x}u, 0x{mid_w:08x}u, 0x{gp:08x}u, 0x{main_addr:08x}u, {header_words}u, {lba}u, {size}u }},')
    out_lines.append("};")
    out_lines.append("")
    out_lines.append("#endif /* IMAGE_SIGNATURES_H */")
    out_lines.append("")

    OUTPUT_H.write_text("\n".join(out_lines), encoding="utf-8")
    print(f"Generated {OUTPUT_H} with {len(engine_entries)} engines and {len(overlay_entries)} overlays.")

if __name__ == "__main__":
    main()
