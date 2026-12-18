import os
import subprocess
import glob
import csv

BASE_DIR = os.environ.get("HERC_REPO_ROOT", os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..")))
GEN_DIR = os.path.join(BASE_DIR, r"port\versions\SCES-00891\generated_n64")
MEASURE_DIR = os.path.join(BASE_DIR, r"port\versions\SCES-00891\build-n64-measure")
SIZES_CSV = os.path.join(MEASURE_DIR, "sizes.csv")
N64_INST = os.environ.get("N64_INST", r"C:\msys64\pyrite64-sdk")
GCC = os.path.join(N64_INST, "bin", "mips64-elf-gcc.exe")
SIZE = os.path.join(N64_INST, "bin", "mips64-elf-size.exe")
INC_DIR = os.path.join(BASE_DIR, r"port\n64\include")

# Read existing sizes.csv (PC target)
pc_rows = []
if os.path.isfile(SIZES_CSV):
    with open(SIZES_CSV, 'r', encoding='utf-8') as f:
        reader = csv.reader(f)
        header = next(reader, None)
        for row in reader:
            if not row or not row[0].strip():
                continue
            # If target column already exists
            if row[0] in ('pc', 'n64'):
                if row[0] == 'pc':
                    pc_rows.append(row[1:])
            else:
                pc_rows.append(row)

# Get all .c files in generated_n64 plus psyq_stubs.c
c_files = sorted(glob.glob(os.path.join(GEN_DIR, "*.c")))
stubs_c = os.path.join(BASE_DIR, r"port\n64\src\psyq_stubs.c")
if os.path.exists(stubs_c):
    c_files.append(stubs_c)

n64_rows = []
for c_file in c_files:
    fname = os.path.basename(c_file)
    obj_file = os.path.splitext(c_file)[0] + ".o"
    if os.path.exists(obj_file):
        os.remove(obj_file)
    
    cmd = [GCC, "-c", "-Os", "-march=vr4300", "-mabi=32", "-I", INC_DIR, c_file, "-o", obj_file]
    print(f"Compiling {fname}...", flush=True)
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        err = (res.stderr or res.stdout).replace('\n', ' ').strip()
        print(f"  FAILED: {err}", flush=True)
        n64_rows.append([fname, "FAIL", "0", "0", "0", err])
        continue
    
    # Run size -A
    size_res = subprocess.run([SIZE, "-A", obj_file], capture_output=True, text=True)
    if os.path.exists(obj_file):
        os.remove(obj_file)
        
    sections = {}
    for line in size_res.stdout.splitlines():
        parts = line.split()
        if len(parts) >= 2 and parts[1].isdigit():
            sections[parts[0]] = int(parts[1])
            
    text_sz = sum(v for k, v in sections.items() if k.startswith('.text'))
    data_sz = sum(v for k, v in sections.items() if k.startswith('.data'))
    rodata_sz = sum(v for k, v in sections.items() if k.startswith('.rodata'))
    
    print(f"  OK: text={text_sz}, data={data_sz}, rodata={rodata_sz}", flush=True)
    n64_rows.append([fname, "OK", str(text_sz), str(data_sz), str(rodata_sz), ""])

# Write out combined sizes.csv with 'target' column
with open(SIZES_CSV, 'w', encoding='utf-8', newline='\n') as f:
    writer = csv.writer(f)
    writer.writerow(["target", "file", "status", "text", "data", "rodata", "error"])
    for r in pc_rows:
        writer.writerow(["pc"] + r)
    for r in n64_rows:
        writer.writerow(["n64"] + r)

print("Finished measuring. sizes.csv updated successfully.")
