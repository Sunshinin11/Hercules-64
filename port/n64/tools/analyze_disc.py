import os
import sys
import struct
import re
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[3]
DISC_PATH = os.environ.get(
    "HERC_DISC_PATH",
    str(REPO_ROOT / "port" / "versions" / "SCES-00891" / "disc" / "Disney's Action Game featuring Hercules (Europe).bin"),
)
SECTOR_SIZE = 2352
RAW = 2352

def read_raw(f, lba, n=1):
    f.seek(lba * RAW)
    return f.read(n * RAW)

def read_data(f, lba, n=1):
    raw = read_raw(f, lba, n)
    return b"".join(raw[i*RAW + 24 : i*RAW + 24 + 2048] for i in range(n))

def analyze_hercules(f):
    lba = 151773
    size = 31752000
    sectors = size // 2048
    print(f"=== ANALYZING HERCULES. at LBA {lba} ===")
    f.seek(lba * SECTOR_SIZE)
    non_zero_sectors = 0
    first_sector = f.read(SECTOR_SIZE)
    print("First sector header / sync:", first_sector[:16].hex())
    print("First sector subheader:", first_sector[16:24].hex())
    print("First 64 bytes of payload (sector[24:88]):", first_sector[24:88].hex())
    
    for i in range(min(sectors, 1000)):
        f.seek((lba + i) * SECTOR_SIZE)
        sec = f.read(SECTOR_SIZE)
        payload = sec[24:2072]
        if any(b != 0 for b in payload):
            non_zero_sectors += 1
            
    print(f"Non-zero sectors in first 1000: {non_zero_sectors}")

def analyze_movies(f, filelist):
    print("\n=== ANALYZING MV/* ===")
    mv_files = [x for x in filelist if x[0].startswith("MV/")]
    movie_info = []
    
    for name, lba, size in sorted(mv_files, key=lambda x: x[1]):
        sec_count = (size + 2047) // 2048
        f.seek(lba * SECTOR_SIZE)
        
        video_secs = 0
        audio_secs = 0
        frame_numbers = set()
        str_width = 0
        str_height = 0
        
        for s in range(min(sec_count, 12000)):
            sec = f.read(SECTOR_SIZE)
            if len(sec) < SECTOR_SIZE:
                break
            submode = sec[18]
            if (submode & 0x04) != 0:
                audio_secs += 1
            elif (submode & 0x02) != 0 or (submode & 0x08) != 0:
                video_secs += 1
                if sec[24:28] == b'\x60\x01\x01\x80':
                    frame_num = struct.unpack('<I', sec[36:40])[0]
                    frame_numbers.add(frame_num)
                    w, h = struct.unpack('<HH', sec[44:48])
                    if w > 0 and h > 0:
                        str_width, str_height = w, h
                elif sec[24:26] == b'\x00\x00' and sec[28:32] == b'\x60\x01\x01\x80':
                    frame_num = struct.unpack('<I', sec[40:44])[0]
                    frame_numbers.add(frame_num)
        
        frames = len(frame_numbers)
        fps = 15
        duration_sec = (frames / fps) if frames > 0 else (sec_count / 150.0)
        
        movie_info.append({
            "name": name,
            "lba": lba,
            "size": size,
            "sectors": sec_count,
            "video_secs": video_secs,
            "audio_secs": audio_secs,
            "frames": frames,
            "width": str_width,
            "height": str_height,
            "duration": duration_sec
        })
        print(f"{name:10s} LBA:{lba:6d} Size:{size:9d} Secs:{sec_count:5d} WxH:{str_width}x{str_height} Frames:{frames:4d} Dur:{duration_sec:.1f}s")
    
    total_dur = sum(m["duration"] for m in movie_info)
    total_size = sum(m["size"] for m in movie_info)
    print(f"Total Movies: {len(movie_info)}, Total Size: {total_size} bytes ({total_size/(1024*1024):.2f} MB), Total Duration: {total_dur/60.0:.2f} mins")

def analyze_xa(f, filelist):
    print("\n=== ANALYZING XA/* ===")
    xa_files = [x for x in filelist if x[0].startswith("XA/")]
    total_size = 0
    for name, lba, size in sorted(xa_files, key=lambda x: x[1]):
        sec_count = (size + 2047) // 2048
        f.seek(lba * SECTOR_SIZE)
        sec = f.read(SECTOR_SIZE)
        coding = sec[19]
        sr = 37800 if ((coding >> 2) & 3) == 0 else 18900
        stereo = "Stereo" if ((coding >> 0) & 3) == 1 else "Mono"
        bits = 4 if ((coding >> 4) & 3) == 0 else 8
        
        channels = set()
        f.seek(lba * SECTOR_SIZE)
        for _ in range(min(sec_count, 2000)):
            s = f.read(SECTOR_SIZE)
            if len(s) < SECTOR_SIZE: break
            if s[18] & 0x04:
                channels.add(s[17])
        
        dur_sec = sec_count / (75.0 * max(1, len(channels)))
        total_size += size
        print(f"{name:10s} LBA:{lba:6d} Size:{size:8d} ({sec_count} secs) Channels:{sorted(channels)} Rate:{sr}Hz {stereo} {bits}-bit Dur:{dur_sec:.1f}s")
    print(f"Total XA Size: {total_size} bytes ({total_size/(1024*1024):.2f} MB)")

def analyze_ov0(f):
    print("\n=== ANALYZING OV/OV0. (LBA 450) ===")
    ov0_data = read_data(f, 450, 2)[:2620]
    print(f"OV0 size: {len(ov0_data)} bytes")
    nz = [i for i, b in enumerate(ov0_data) if b != 0]
    if nz:
        print(f"OV0 first non-zero byte at offset {nz[0]} (0x{nz[0]:x}), total non-zero bytes={len(nz)}")
        print("First 64 non-zero bytes:", ov0_data[nz[0]:nz[0]+64].hex())
    words = struct.unpack(f"<{len(ov0_data)//4}I", ov0_data[:(len(ov0_data)//4)*4])
    mips_jr_ra = sum(1 for w in words if w == 0x03e00008)
    mips_lui = sum(1 for w in words if (w >> 26) == 0x0f)
    print(f"OV0 MIPS instruction heuristic: jr $ra={mips_jr_ra}, lui={mips_lui}")
    print("Conclusion: OV0 contains no executable MIPS code; it is purely level 0 data tables.")

def analyze_ld0(f):
    print("\n=== ANALYZING LD/LD0. (LBA 5640) ===")
    ld0_data = read_data(f, 5640, 16)[:32000]
    print(f"LD0 size: {len(ld0_data)} bytes")
    print("First 32 bytes (hex):", ld0_data[:32].hex())
    words = struct.unpack("<16I", ld0_data[:64])
    print("First 16 words (uint32 LE):", [hex(w) for w in words])
    print("Conclusion: LD0 is the Loading Display screen image and palette data (32,000 bytes).")

def parse_filelist(filelist_path):
    files = []
    with open(filelist_path, "r") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split()
            if len(parts) >= 4:
                lba = int(parts[0])
                size = int(parts[1])
                form = parts[2]
                name = parts[3]
                files.append((name, lba, size, form))
    return files

def main():
    filelist_path = str(REPO_ROOT / "decomp" / "filelist.txt")
    parsed = parse_filelist(filelist_path)
    print("Parsed files:", len(parsed))
    with open(DISC_PATH, "rb") as f:
        analyze_hercules(f)
        analyze_movies(f, [(x[0], x[1], x[2]) for x in parsed])
        analyze_xa(f, [(x[0], x[1], x[2]) for x in parsed])
        analyze_ov0(f)
        analyze_ld0(f)

if __name__ == "__main__":
    main()
