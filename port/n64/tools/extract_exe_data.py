import struct
import os
import sys

def main():
    base_dir = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
    exe_path = os.path.join(base_dir, "port", "versions", "SCES-00891", "disc", "SCES_008.91")
    out_dir = os.path.join(base_dir, "port", "n64", "filesystem")
    out_path = os.path.join(out_dir, "sces_00891.data")
    
    os.makedirs(out_dir, exist_ok=True)
    if not os.path.isfile(exe_path):
        print(f"Error: {exe_path} not found")
        sys.exit(1)
        
    with open(exe_path, "rb") as f:
        f.seek(0x800)
        data = f.read(126976)
        
    words = struct.unpack(f"<{len(data)//4}I", data)
    swapped = struct.pack(f">{len(words)}I", *words)
    with open(out_path, "wb") as f:
        f.write(swapped)
        
    print(f"Extracted and word-swapped {len(swapped)} bytes -> {out_path}")

if __name__ == "__main__":
    main()
