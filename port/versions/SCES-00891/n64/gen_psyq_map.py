#!/usr/bin/env python3
"""Generate psyq_map.toml for Disney's Hercules (SCES-00891)."""

import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]

BT = chr(96)
psyq_usage = {}
current_lib = None
with open(ROOT / 'decomp/docs/psyq_usage.md', encoding='utf-8') as f:
    for line in f:
        line = line.strip()
        if line.startswith('## '):
            current_lib = line.split()[1]
        elif line.startswith('| ' + BT) and current_lib:
            parts = [p.strip() for p in line.split('|')[1:-1]]
            func = parts[0].strip(BT)
            who = [x.strip() for x in parts[1].split(',')]
            psyq_usage[func] = (current_lib, who)

def get_lib_main(addr, name):
    if addr < 0x800137CC: return '2MBYTE.OBJ'
    if addr < 0x80015D1C: return 'LIBCD'
    if addr < 0x80016194: return 'LIBAPI'
    if addr < 0x80016EE0: return 'LIBETC'
    if addr < 0x8001B590: return 'LIBGPU'
    if addr < 0x8001B5CC: return 'LIBC'
    if addr < 0x8001B790: return 'LIBSPU'
    if addr < 0x8001B7B0: return 'LIBAPI'
    if addr < 0x8001CD10: return 'LIBSPU'
    if addr < 0x8001F59C: return 'LIBSND'
    if addr < 0x8001F618: return 'LIBSPU'
    if addr < 0x8001F6DC: return 'LIBAPI'
    if addr < 0x800229DC: return 'LIBSND'
    if addr < 0x80022AAC: return 'LIBSPU'
    if addr < 0x80026DF4: return 'LIBSND'
    if addr < 0x80026E44: return 'LIBAPI'
    if addr < 0x80026EF0: return 'LIBC'
    return 'LIBCARD'

def get_lib_e1(addr, name):
    if addr < 0x80038470: return '2MBYTE.OBJ'
    if addr < 0x800691DC: return 'LIBGTE'
    if addr < 0x80069468: return 'LIBCD'
    if addr < 0x800695EC: return 'LIBSPU'
    if addr < 0x80069C7C: return 'LIBSND'
    return 'LIBC'

def get_lib_e3(addr, name):
    if addr < 0x80038470: return '2MBYTE.OBJ'
    if addr < 0x8005FF24: return 'LIBGTE'
    if addr < 0x800601B0: return 'LIBCD'
    if addr < 0x80060334: return 'LIBSPU'
    if addr < 0x800609C4: return 'LIBSND'
    if addr < 0x800609D4: return 'LIBC'
    return 'LIBMATH'

def get_lib_title(addr, name):
    if addr < 0x80038470: return '2MBYTE.OBJ'
    if addr < 0x800627D0: return 'LIBGTE'
    if addr < 0x8006362C: return 'LIBCD'
    if addr < 0x8006381C: return 'LIBC'
    if addr < 0x8006389C: return 'LIBAPI'
    if addr < 0x80063A20: return 'LIBSPU'
    if addr < 0x800640B0: return 'LIBSND'
    if addr < 0x800640D0: return 'LIBC'
    if addr < 0x80064BC8: return 'LIBPRESS'
    return 'LIBCARD'

# In ENGINE1 and ENGINE3, the game main starts at 0x80038414 after stup0 and its padding.
images = [
    ('SCES_008.91', 'symbol_addrs.main.txt', [(0x80013708, 0x800271FC)], get_lib_main),
    ('ENGINE1', 'symbol_addrs.engine1.txt', [(0x80038350, 0x80038414), (0x80068ABC, 0x80069CA0)], get_lib_e1),
    ('ENGINE3', 'symbol_addrs.engine3.txt', [(0x80038350, 0x80038414), (0x8005FA94, 0x80061680)], get_lib_e3),
    ('TITLE', 'symbol_addrs.title.txt', [(0x80038350, 0x80038470), (0x8006237C, 0x80064C80)], get_lib_title),
]

toml_lines = [
    '# PsyQ function and library map for Disney\'s Hercules (SCES-00891)',
    '# Generated automatically for N64 native recompiler target (Phase 2)',
    '',
]

all_entries = []

for img_name, sym_file, blocks, lib_fn in images:
    raw_syms = []
    with open(ROOT / 'decomp/config' / sym_file, encoding='utf-8') as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('//'): continue
            name, rest = line.split(' = ')
            addr = int(rest.split(';')[0], 16)
            if img_name == 'SCES_008.91' and name == 'StSetRing' and addr == 0x80010128:
                continue
            raw_syms.append((addr, name))
    raw_syms.sort()
    
    for i, (addr, name) in enumerate(raw_syms):
        b_end = None
        for b_lo, b_hi in blocks:
            if b_lo <= addr <= b_hi:
                b_end = b_hi
                break
        if b_end is None:
            b_end = raw_syms[i+1][0] if i + 1 < len(raw_syms) else addr + 16
            
        if i + 1 < len(raw_syms) and raw_syms[i+1][0] <= b_end:
            sz = raw_syms[i+1][0] - addr
        else:
            sz = b_end - addr
            if sz <= 0: sz = 16
            
        clean_name = name
        for p in ['engine1_', 'engine3_', 'title_']:
            if clean_name.startswith(p): clean_name = clean_name[len(p):]
            
        is_usage_target = clean_name in psyq_usage
        lib = lib_fn(addr, name)
        callers = psyq_usage[clean_name][1] if is_usage_target else []

        # The SCES-00891 engines move the German library entry points by
        # 20 bytes, except for _patch_gte, which uses preexisting padding.
        if img_name in ("ENGINE1", "ENGINE3") and lib != "2MBYTE.OBJ":
            # Keep the guest matrix routines in the recompilation.
            if clean_name in ("ScaleMatrix", "RotMatrix", "RotMatrixYXZ"):
                continue
            if clean_name == "_patch_gte":
                sz += 0x14
            else:
                addr += 0x14
                if clean_name == "RotMatrixYXZ":
                    sz -= 0x14
        
        all_entries.append({
            'name': clean_name,
            'address': addr,
            'image': img_name,
            'library': lib,
            'size': sz,
            'is_caller_target': is_usage_target,
            'callers': callers,
        })
        
        toml_lines.append('[[function]]')
        toml_lines.append(f'name = "{clean_name}"')
        toml_lines.append(f'address = "0x{addr:08X}"')
        toml_lines.append(f'image = "{img_name}"')
        toml_lines.append(f'library = "{lib}"')
        toml_lines.append(f'size = {sz}')
        toml_lines.append(f'is_caller_target = {str(is_usage_target).lower()}')
        if callers:
            c_str = ', '.join(f'"{c}"' for c in callers)
            toml_lines.append(f'callers = [{c_str}]')
        toml_lines.append('')

out_path = ROOT / 'port/versions/SCES-00891/n64/psyq_map.toml'
out_path.parent.mkdir(parents=True, exist_ok=True)
with open(out_path, 'w', encoding='utf-8') as f:
    f.write('\n'.join(toml_lines))

print(f'Wrote {len(all_entries)} functions to {out_path}')
