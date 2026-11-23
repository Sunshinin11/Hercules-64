import tomllib
import re

with open('port/versions/SCES-00891/n64/psyq_map.toml', 'rb') as f:
    d = tomllib.load(f)
psyq_addrs = {int(fn['address'], 16): fn['name'] for fn in d['function']}

syms = {}
with open('decomp/config/symbol_addrs.main.txt') as f:
    for line in f:
        line = line.strip()
        if '=' in line:
            parts = line.split('//')[0].strip().split('=')
            name = parts[0].strip()
            addr_str = parts[1].replace(';', '').strip()
            try:
                addr = int(addr_str, 16)
                syms[addr] = name
            except: pass

with open('port/versions/SCES-00891/generated/SCES_008.91_dispatch.c') as f:
    content = f.read()

dispatch_owners = set()
for m in re.finditer(r'func_([0-9A-Fa-f]{8})', content):
    dispatch_owners.add(int(m.group(1), 16))

in_range = {a for a in dispatch_owners if 0x80013708 <= a <= 0x800271FC}
unmapped = in_range - set(psyq_addrs.keys())
print(f'Total dispatch owners in PsyQ range: {len(in_range)}')
print(f'Mapped: {len(in_range & set(psyq_addrs.keys()))}')
print(f'Unmapped: {len(unmapped)}')
for u in sorted(unmapped):
    print(f'0x{u:08X}: sym={syms.get(u, "NONE")}')
