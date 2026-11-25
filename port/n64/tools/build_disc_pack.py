#!/usr/bin/env python3
"""Build disc pack for Hercules N64 native port.

Reads ISO 9660 from SCES-00891 disc image, extracts Form 1 files
(excluding movies, XA audio, dummy padding, and main executable),
chunks into 32 KB (16 sectors) blocks, compresses with mkasset (LZ4 Level 1),
and produces:
  - port/n64/filesystem/cd_index.bin
  - port/n64/filesystem/cd_pack.bin
"""

import argparse
import os
import sys
import struct
import tempfile
import subprocess
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[3]
DISC_BIN = REPO_ROOT / "port" / "versions" / "SCES-00891" / "disc" / "Disney's Action Game featuring Hercules (Europe).bin"
FS_DIR = REPO_ROOT / "port" / "n64" / "filesystem"
MKASSET_BIN = Path(r"C:\msys64\pyrite64-sdk\bin\mkasset.exe")

RAW = 2352
SECTOR_SIZE = 2048
CHUNK_SECTORS = 16
CHUNK_SIZE = CHUNK_SECTORS * SECTOR_SIZE # 32768 bytes

def read_sector_data(f, lba):
    f.seek(lba * RAW)
    raw = f.read(RAW)
    submode = raw[18]
    is_form2 = bool(submode & 0x20)
    data = raw[24:24 + SECTOR_SIZE]
    return submode, is_form2, data

def parse_iso(f):
    # Sector 16: PVD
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
            ext, length = struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0]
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

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--disc", type=Path, default=DISC_BIN)
    parser.add_argument("--output", type=Path, default=FS_DIR)
    parser.add_argument("--window", type=int, choices=(4, 8, 16, 32), default=32)
    args = parser.parse_args()
    print("=" * 60)
    print("Hercules N64 Disc Pack Generator")
    print("=" * 60)
    
    if not args.disc.is_file():
        sys.exit(f"Error: Disc image not found at {args.disc}")
    if not MKASSET_BIN.exists():
        sys.exit(f"Error: mkasset tool not found at {MKASSET_BIN}")

    args.output.mkdir(parents=True, exist_ok=True)
    f = args.disc.open("rb")

    all_files = parse_iso(f)
    print(f"Total ISO entries found: {len(all_files)}")

    excluded = []
    included = []

    for path, lba, size in all_files:
        # Check Form 2 / Submode
        _, is_form2, _ = read_sector_data(f, lba)
        
        if path.startswith("MV/"):
            excluded.append((path, lba, size, "MV/* (movie video)"))
        elif path.startswith("XA/") or is_form2:
            excluded.append((path, lba, size, "XA/* (Form 2 audio)"))
        elif "HERCULES" in path:
            excluded.append((path, lba, size, "HERCULES. (zero padding)"))
        elif "SCES_008" in path:
            excluded.append((path, lba, size, "Executable (in sces_00891.data)"))
        else:
            included.append((path, lba, size))

    print("\n--- EXCLUDED FILES ---")
    for p, lba, sz, reason in excluded:
        print(f"  EXCLUDE: {p:16s} LBA:{lba:6d} Size:{sz:10d} ({reason})")
    print(f"Total excluded: {len(excluded)} files")

    print("\n--- INCLUDED FILES ---")
    min_lba = min(x[1] for x in included)
    max_file = max(included, key=lambda x: x[1])
    max_lba_end = max_file[1] + (max_file[2] + SECTOR_SIZE - 1) // SECTOR_SIZE
    total_range_sectors = max_lba_end - min_lba
    total_chunks = (total_range_sectors + CHUNK_SECTORS - 1) // CHUNK_SECTORS

    print(f"Included file count   : {len(included)}")
    print(f"Base LBA              : {min_lba}")
    print(f"End LBA               : {max_lba_end}")
    print(f"Contiguous Sectors    : {total_range_sectors}")
    print(f"Uncompressed Data Size: {total_range_sectors * SECTOR_SIZE} bytes ({total_range_sectors * SECTOR_SIZE / (1024*1024):.2f} MB)")
    print(f"Number of 32 KB Chunks: {total_chunks}")

    # Build chunk data and compress
    print(f"\nCompressing {total_chunks} chunks using {MKASSET_BIN} (level 1)...")
    t0 = time.time()

    chunk_entries = [] # (comp_offset, comp_size, uncomp_size)
    pack_data = bytearray()

    with tempfile.TemporaryDirectory() as tmp_dir:
        tmp_path = Path(tmp_dir)
        
        # Process in batches to avoid command line length limits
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

                # Read sectors from disc
                c_bytes = bytearray()
                for s in range(sectors_in_chunk):
                    _, _, sdata = read_sector_data(f, chunk_lba_start + s)
                    c_bytes.extend(sdata)

                # Write uncompressed chunk file
                c_file = tmp_path / f"chk_{c_idx:05d}.bin"
                c_file.write_bytes(c_bytes)
                batch_files.append(c_file)

            # Compress batch with mkasset -c 1
            cmd = [str(MKASSET_BIN), "-c", "1", "--window", str(args.window), "-o", "."] + [bf.name for bf in batch_files]
            res = subprocess.run(cmd, cwd=str(tmp_path), capture_output=True)
            if res.returncode != 0:
                sys.exit(f"mkasset failed on batch {b_start}..{b_end}: {res.stderr.decode()}")

            # Read back compressed chunks and append to pack
            for i, bf in enumerate(batch_files):
                c_idx = b_start + i
                uncomp_size = chunk_uncomp_sizes[i]
                c_comp_data = bf.read_bytes()
                comp_size = len(c_comp_data)
                comp_offset = len(pack_data)

                chunk_entries.append((comp_offset, comp_size, uncomp_size))
                pack_data.extend(c_comp_data)
                # Align next chunk to 16 bytes for N64 DMA alignment
                pad = (16 - (len(pack_data) % 16)) % 16
                if pad:
                    pack_data.extend(b"\x00" * pad)

            print(f"  Processed chunks {b_start:4d}..{b_end-1:4d} / {total_chunks} ({len(pack_data)/(1024*1024):.2f} MB compressed)")

    t1 = time.time()
    total_uncompressed = total_range_sectors * SECTOR_SIZE
    total_compressed = len(pack_data)
    ratio = (total_compressed / total_uncompressed) * 100.0
    print(f"\nCompression complete in {t1 - t0:.2f}s!")
    print(f"Original size  : {total_uncompressed} bytes ({total_uncompressed/(1024*1024):.2f} MB)")
    print(f"Compressed size: {total_compressed} bytes ({total_compressed/(1024*1024):.2f} MB)")
    print(f"Compression ratio: {ratio:.1f}% of original size")

    # Write cd_pack.bin
    cd_pack_path = args.output / "cd_pack.bin"
    cd_pack_path.write_bytes(pack_data)
    print(f"\nWrote pack -> {cd_pack_path}")

    # Build cd_index.bin
    # Header format:
    # 0x00: magic 'CDPK' (0x4344504B)
    # 0x04: version 1
    # 0x08: base_lba (86)
    # 0x0C: total_sectors (21452)
    # 0x10: chunk_sectors (16)
    # 0x14: chunk_count (1341)
    # 0x18: file_count (274)
    # 0x1C..0x3F: reserved (36 bytes)
    idx_header = struct.pack(
        ">4sIIIIII9I",
        b"CDPK",
        1,
        min_lba,
        total_range_sectors,
        CHUNK_SECTORS,
        len(chunk_entries),
        len(included),
        0, 0, 0, 0, 0, 0, 0, 0, 0
    )

    # Chunk table (8 bytes per chunk, big-endian for N64):
    # uint32_t comp_offset
    # uint16_t comp_size
    # uint16_t uncomp_size
    chunk_table = bytearray()
    for comp_offset, comp_size, uncomp_size in chunk_entries:
        chunk_table.extend(struct.pack(">IHH", comp_offset, comp_size, uncomp_size))

    # File table (16 bytes per file, big-endian for N64):
    # uint32_t lba
    # uint32_t sector_count
    # uint32_t byte_size
    # uint32_t pack_sector_offset (lba - base_lba)
    file_table = bytearray()
    for path, lba, size in included:
        sec_cnt = (size + SECTOR_SIZE - 1) // SECTOR_SIZE
        file_table.extend(struct.pack(">IIII", lba, sec_cnt, size, lba - min_lba))

    cd_index_path = args.output / "cd_index.bin"
    with open(cd_index_path, "wb") as idx_f:
        idx_f.write(idx_header)
        idx_f.write(chunk_table)
        idx_f.write(file_table)

    print(f"Wrote index -> {cd_index_path} ({cd_index_path.stat().st_size} bytes)")
    print("\nData pack build successfully finished!")

if __name__ == "__main__":
    main()
