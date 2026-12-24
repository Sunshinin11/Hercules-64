#!/usr/bin/env python3
"""Build disc pack and file-ID index (v2) for Hercules N64 native port.

Reads ISO 9660 from SCES-00891 disc image, extracts Form 1 files
(excluding movies, XA audio, dummy padding, and main executable from the
compressed pack), chunks into 32 KB (16 sectors) blocks, compresses with
mkasset (LZ4 Level 1), and produces:
  - port/n64/filesystem/cd_pack.bin   (compressed Form 1 data pack)
  - port/n64/filesystem/cd_index.bin  (CDPK v2: chunk table + file-ID table + string pool)

With --index-only, reuses the chunk table from an existing cd_index.bin
and leaves cd_pack.bin completely untouched (exact same compressed size).
"""

import argparse
import re
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[3]
DISC_BIN = REPO_ROOT / "port" / "versions" / "SCES-00891" / "disc" / "Disney's Action Game featuring Hercules (Europe).bin"
FS_DIR = REPO_ROOT / "port" / "n64" / "filesystem"
MKASSET_BIN = Path("/opt/libdragon/bin/mkasset")

RAW = 2352
SECTOR_SIZE = 2048
CHUNK_SECTORS = 16

HERC_FILE_DATA = 0
HERC_FILE_ENGINE = 1
HERC_FILE_OVERLAY = 2
HERC_FILE_MOVIE = 3
HERC_FILE_XA = 4
HERC_FILE_SYSTEM = 5

ENGINE_ID_BY_PATH = {
    "EX/ENGINE1.": 1,
    "EX/ENGINE3.": 2,
    "EX/TITLE.":   3,
}

OV_RE = re.compile(r"^OV/OV([1-9]|1[0-1])\.$")


def classify_file(path, is_packed):
    if not is_packed:
        if path.startswith("MV/"):
            return HERC_FILE_MOVIE, 0, 0
        if path.startswith("XA/"):
            return HERC_FILE_XA, 0, 0
        return HERC_FILE_DATA, 0, 0
    if path == "SYSTEM.CNF":
        return HERC_FILE_SYSTEM, 0, 0
    if path in ENGINE_ID_BY_PATH:
        return HERC_FILE_ENGINE, ENGINE_ID_BY_PATH[path], 0
    m = OV_RE.match(path)
    if m:
        return HERC_FILE_OVERLAY, 0, int(m.group(1))
    return HERC_FILE_DATA, 0, 0


def read_sector_data(f, lba):
    f.seek(lba * RAW)
    raw = f.read(RAW)
    submode = raw[18]
    is_form2 = bool(submode & 0x20)
    data = raw[24:24 + SECTOR_SIZE]
    return submode, is_form2, data


def parse_iso(f):
    f.seek(16 * RAW)
    pvd = f.read(RAW)[24:24 + SECTOR_SIZE]
    if pvd[1:6] != b"CD001":
        raise RuntimeError("Not an ISO 9660 image!")

    root_rec = pvd[156:156 + 34]
    root_lba = struct.unpack("<I", root_rec[2:6])[0]
    root_size = struct.unpack("<I", root_rec[10:14])[0]

    def records(lba, size):
        sectors = (size + SECTOR_SIZE - 1) // SECTOR_SIZE
        buf = bytearray()
        for i in range(sectors):
            _, _, d = read_sector_data(f, lba + i)
            buf.extend(d)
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

    return sorted(list(walk(root_lba, root_size)), key=lambda x: x[1])


def load_existing_chunks(index_path):
    data = index_path.read_bytes()
    magic, ver, base_lba, total_sectors, chunk_sectors, chunk_count = struct.unpack_from(">4sIIIII", data, 0)
    if magic != b"CDPK" or ver not in (1, 2):
        raise RuntimeError(f"Unsupported existing index format: magic={magic!r}, ver={ver}")
    chunks = []
    for i in range(chunk_count):
        chunks.append(struct.unpack_from(">IHH", data, 64 + i * 8))
    return base_lba, total_sectors, chunk_sectors, chunks


def write_index_v2(cd_index_path, min_lba, total_range_sectors, chunk_sectors, chunk_entries, file_entries):
    # Chunk table (8 bytes per chunk, big-endian)
    chunk_table = bytearray()
    for comp_offset, comp_size, uncomp_size in chunk_entries:
        chunk_table.extend(struct.pack(">IHH", comp_offset, comp_size, uncomp_size))

    # String pool + File table (24 bytes per file, big-endian)
    # 0x00: uint32_t lba
    # 0x04: uint32_t sector_count
    # 0x08: uint32_t byte_size
    # 0x0C: uint32_t pack_sector_offset (0xFFFFFFFF for non-packed MV/XA)
    # 0x10: uint16_t name_offset
    # 0x12: uint8_t  file_kind
    # 0x13: uint8_t  engine_id
    # 0x14: uint8_t  level_id
    # 0x15..0x17: reserved (0)
    string_pool = bytearray()
    file_table = bytearray()
    for path, lba, size, is_packed in file_entries:
        sec_cnt = (size + SECTOR_SIZE - 1) // SECTOR_SIZE
        pack_off = (lba - min_lba) if is_packed else 0xFFFFFFFF
        kind, engine_id, level_id = classify_file(path, is_packed)
        name_bytes = path.encode("ascii") + b"\x00"
        name_off = len(string_pool)
        if name_off > 0xFFFF:
            raise RuntimeError("String pool exceeded 64 KB!")
        string_pool.extend(name_bytes)
        file_table.extend(struct.pack(">IIIIHBBB3x", lba, sec_cnt, size, pack_off, name_off, kind, engine_id, level_id))

    file_table_offset = 64 + len(chunk_table)
    string_pool_offset = file_table_offset + len(file_table)
    string_pool_size = len(string_pool)

    # Pad string pool to 4-byte boundary for neatness
    pad = (4 - (string_pool_size % 4)) % 4
    if pad:
        string_pool.extend(b"\x00" * pad)

    idx_header = struct.pack(
        ">4sIIIIIIIII6I",
        b"CDPK",
        2,
        min_lba,
        total_range_sectors,
        chunk_sectors,
        len(chunk_entries),
        len(file_entries),
        file_table_offset,
        string_pool_offset,
        string_pool_size,
        0, 0, 0, 0, 0, 0,
    )

    with open(cd_index_path, "wb") as idx_f:
        idx_f.write(idx_header)
        idx_f.write(chunk_table)
        idx_f.write(file_table)
        idx_f.write(string_pool)

    n_eng = sum(1 for p, _, _, pk in file_entries if classify_file(p, pk)[0] == HERC_FILE_ENGINE)
    n_ov = sum(1 for p, _, _, pk in file_entries if classify_file(p, pk)[0] == HERC_FILE_OVERLAY)
    n_mv = sum(1 for p, _, _, pk in file_entries if classify_file(p, pk)[0] == HERC_FILE_MOVIE)
    n_xa = sum(1 for p, _, _, pk in file_entries if classify_file(p, pk)[0] == HERC_FILE_XA)
    print(f"Wrote index v2 -> {cd_index_path} ({cd_index_path.stat().st_size} bytes)")
    print(f"  files={len(file_entries)} (engines={n_eng}, overlays={n_ov}, movies={n_mv}, xa={n_xa}), strings={string_pool_size} B")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--disc", type=Path, default=DISC_BIN)
    parser.add_argument("--output", type=Path, default=FS_DIR)
    parser.add_argument("--window", type=int, choices=(4, 8, 16, 32), default=32)
    parser.add_argument("--index-only", action="store_true",
                        help="Rebuild cd_index.bin v2 from existing cd_index.bin chunk table without rewriting cd_pack.bin")
    args = parser.parse_args()

    print("=" * 60)
    print("Hercules N64 Disc Pack & File-ID Index Generator (v2)")
    print("=" * 60)

    if not args.disc.is_file():
        sys.exit(f"Error: Disc image not found at {args.disc}")

    args.output.mkdir(parents=True, exist_ok=True)
    cd_index_path = args.output / "cd_index.bin"
    cd_pack_path = args.output / "cd_pack.bin"

    with args.disc.open("rb") as f:
        all_files = parse_iso(f)
        print(f"Total ISO entries found: {len(all_files)}")

        included = []       # (path, lba, size, True)
        media_refs = []     # (path, lba, size, False)
        excluded = []

        for path, lba, size in all_files:
            _, is_form2, _ = read_sector_data(f, lba)
            if path.startswith("MV/"):
                media_refs.append((path, lba, size, False))
                excluded.append((path, lba, size, "MV/* (indexed by file_id, native stream)"))
            elif path.startswith("XA/") or is_form2:
                media_refs.append((path, lba, size, False))
                excluded.append((path, lba, size, "XA/* (indexed by file_id, native stream)"))
            elif "HERCULES" in path:
                excluded.append((path, lba, size, "HERCULES. (zero padding)"))
            elif "SCES_008" in path:
                excluded.append((path, lba, size, "Executable (in sces_00891.data)"))
            else:
                included.append((path, lba, size, True))

        min_lba = min(x[1] for x in included)
        max_file = max(included, key=lambda x: x[1])
        max_lba_end = max_file[1] + (max_file[2] + SECTOR_SIZE - 1) // SECTOR_SIZE
        total_range_sectors = max_lba_end - min_lba
        file_entries = included + media_refs

        print(f"Packed Form 1 files : {len(included)}")
        print(f"Media ref entries   : {len(media_refs)} (MV + XA)")
        print(f"Excluded padding/exe: {len(excluded) - len(media_refs)}")
        print(f"Base LBA            : {min_lba}")
        print(f"End LBA             : {max_lba_end}")
        print(f"Contiguous Sectors  : {total_range_sectors}")

        if args.index_only:
            if not cd_index_path.is_file() or not cd_pack_path.is_file():
                sys.exit("Error: --index-only requires existing cd_index.bin and cd_pack.bin")
            old_base, old_total, old_csec, chunk_entries = load_existing_chunks(cd_index_path)
            if old_base != min_lba or old_total != total_range_sectors:
                sys.exit(f"Error: existing pack mismatch (base {old_base} vs {min_lba}, total {old_total} vs {total_range_sectors})")
            write_index_v2(cd_index_path, old_base, old_total, old_csec, chunk_entries, file_entries)
            print(f"Kept existing pack -> {cd_pack_path} ({cd_pack_path.stat().st_size} bytes)")
            print("Index v2 build successfully finished!")
            return

        if not MKASSET_BIN.exists():
            sys.exit(f"Error: mkasset tool not found at {MKASSET_BIN}")

        total_chunks = (total_range_sectors + CHUNK_SECTORS - 1) // CHUNK_SECTORS
        print(f"Compressing {total_chunks} chunks using {MKASSET_BIN} (level 1)...")
        t0 = time.time()

        chunk_entries = []
        pack_data = bytearray()

        with tempfile.TemporaryDirectory() as tmp_dir:
            tmp_path = Path(tmp_dir)
            BATCH_SIZE = 128
            for b_start in range(0, total_chunks, BATCH_SIZE):
                b_end = min(b_start + BATCH_SIZE, total_chunks)
                batch_files = []
                chunk_uncomp_sizes = []

                for c_idx in range(b_start, b_end):
                    chunk_lba_start = min_lba + c_idx * CHUNK_SECTORS
                    chunk_lba_end = min(chunk_lba_start + CHUNK_SECTORS, max_lba_end)
                    sectors_in_chunk = chunk_lba_end - chunk_lba_start
                    uncomp_size = sectors_in_chunk * SECTOR_SIZE
                    chunk_uncomp_sizes.append(uncomp_size)

                    c_bytes = bytearray()
                    for s in range(sectors_in_chunk):
                        _, _, sdata = read_sector_data(f, chunk_lba_start + s)
                        c_bytes.extend(sdata)

                    c_file = tmp_path / f"chk_{c_idx:05d}.bin"
                    c_file.write_bytes(c_bytes)
                    batch_files.append(c_file)

                cmd = [str(MKASSET_BIN), "-c", "1", "--window", str(args.window), "-o", "."] + [bf.name for bf in batch_files]
                res = subprocess.run(cmd, cwd=str(tmp_path), capture_output=True)
                if res.returncode != 0:
                    sys.exit(f"mkasset failed on batch {b_start}..{b_end}: {res.stderr.decode()}")

                for i, bf in enumerate(batch_files):
                    uncomp_size = chunk_uncomp_sizes[i]
                    c_comp_data = bf.read_bytes()
                    comp_size = len(c_comp_data)
                    comp_offset = len(pack_data)

                    chunk_entries.append((comp_offset, comp_size, uncomp_size))
                    pack_data.extend(c_comp_data)
                    pad = (16 - (len(pack_data) % 16)) % 16
                    if pad:
                        pack_data.extend(b"\x00" * pad)

                print(f"  Processed chunks {b_start:4d}..{b_end-1:4d} / {total_chunks} ({len(pack_data)/(1024*1024):.2f} MB compressed)")

        t1 = time.time()
        total_uncompressed = total_range_sectors * SECTOR_SIZE
        total_compressed = len(pack_data)
        print(f"\nCompression complete in {t1 - t0:.2f}s!")
        print(f"Original size  : {total_uncompressed} bytes ({total_uncompressed/(1024*1024):.2f} MB)")
        print(f"Compressed size: {total_compressed} bytes ({total_compressed/(1024*1024):.2f} MB)")
        print(f"Ratio          : {(total_compressed / total_uncompressed) * 100.0:.1f}%")

        cd_pack_path.write_bytes(pack_data)
        print(f"Wrote pack -> {cd_pack_path}")
        write_index_v2(cd_index_path, min_lba, total_range_sectors, CHUNK_SECTORS, chunk_entries, file_entries)
        print("\nData pack build successfully finished!")


if __name__ == "__main__":
    main()
