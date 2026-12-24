#!/usr/bin/env python3
"""Traco do ares-64 + secoes dos .map (varias imagens: exe e DSOs) -> arquivos binarios para o simulador (icsim.c).
uso: prep.py SAIDA TRACO IMG [IMG...]     IMG = nome:tipo:secs.json:base[:default.json[:hot.ld]]
  tipo exe|dso; base = endereco de execucao do inicio do .text da imagem (hex) ; secs.json vem de mapsec.py do build do traco;
  default.json = ordem padrao do linker (link sem lista) e hot.ld = lista usada no build do traco (para a lista inicial)."""
import json, struct, sys, bisect, re
from collections import Counter
out, trace = sys.argv[1:3]
imgs = []
for spec in sys.argv[3:]:
    p = spec.split(':')
    imgs.append(dict(name=p[0], kind=p[1], real=json.load(open(p[2])), base=int(p[3], 16),
                     dflt=json.load(open(p[4])) if len(p) > 4 and p[4] else None, hot=p[5] if len(p) > 5 else None))
key = lambda s: (s['name'], s['file'])
S = []; names = []; real_addr = []; secimg = []; movable = []; gidx = {}   # gidx[(img, key)] -> indice global
hotinit = []
for k, im in enumerate(imgs):
    D = im['dflt'] or im['real']
    cnt = Counter(s['name'] for s in D)
    base = dict(); [base.__setitem__(key(s), s['addr']) for s in im['real']]
    for s in D:
        if im['dflt'] is None: pass
        gidx[(k, key(s))] = len(S)
        a = base.get(key(s), 0)
        S.append(s); names.append('%d\t%s' % (k, s['name'])); secimg.append(k)
        real_addr.append(a + (im['base'] if a else 0) if im['kind'] == 'dso' else a)
        movable.append(1 if (s['name'].startswith('.text.') and cnt[s['name']] == 1 and s['size'] > 0) else 0)
    if im['kind'] == 'exe':
        gidx[(k, ('.boot', 'boot'))] = len(S)
        S.append(dict(name='.boot', addr=0, size=0x80, align=16, file='boot')); names.append('%d\t.boot' % k); secimg.append(k)
        real_addr.append(0x80000400); movable.append(0)
# lista inicial (hot.ld) -> indices
byname = {}
for i, (n, k) in enumerate(zip(names, secimg)):
    byname.setdefault((k, n.split('\t', 1)[1]), []).append(i)
for k, im in enumerate(imgs):
    if im['hot']:
        for l in open(im['hot']):
            m = re.match(r'\s*\*\((\S+)\)', l)
            if m and m.group(1).startswith('.text.') and len(byname.get((k, m.group(1)), [])) == 1:
                hotinit.append(byname[(k, m.group(1))][0])
# mapeia o traco (enderecos reais) para (secao global, deslocamento)
ranges = []   # (addr, end, gidx)
for k, im in enumerate(imgs):
    for s in im['real']:
        if s['size'] == 0: continue
        a = s['addr'] + (im['base'] if im['kind'] == 'dso' else 0)
        g = gidx.get((k, key(s)))
        if g is not None: ranges.append((a, a + s['size'], g))
    if im['kind'] == 'exe': ranges.append((0x80000400, 0x80000480, gidx[(k, ('.boot', 'boot'))]))
ranges.sort(); oa = [r[0] for r in ranges]
runs = []; fixed = 0; nrec = 0; fixedbytes = 0
data = open(trace, 'rb').read(); assert data[:8] == b'P64XTRC1'
for k in range(2080, len(data) - 11, 12):
    a, b, tc = struct.unpack_from('<III', data, k)
    if tc >> 28 != 0: continue
    nrec += 1
    while a < b:
        j = bisect.bisect_right(oa, a) - 1
        r = ranges[j] if j >= 0 else None
        if r is None or a >= r[1]:
            nxt = oa[j + 1] if j + 1 < len(oa) else 0xffffffff
            end = min(b, nxt); runs.append((0xffffffff, a, end)); fixed += 1; fixedbytes += end - a; a = end; continue
        end = min(b, r[1]); runs.append((r[2], a - r[0], end - r[0])); a = end
with open(out + '.secs', 'wb') as o:
    o.write(struct.pack('<I', len(S)))
    for s, mv, ra, im in zip(S, movable, real_addr, secimg): o.write(struct.pack('<IIIBB', s['size'], s['align'] or 1, ra, mv, im))
with open(out + '.imgs', 'wb') as o:
    o.write(struct.pack('<I', len(imgs)))
    for im in imgs: o.write(struct.pack('<I', 0x80000400 if im['kind'] == 'exe' else im['base']))
with open(out + '.runs', 'wb') as o:
    o.write(struct.pack('<I', len(runs)))
    for r in runs: o.write(struct.pack('<III', *r))
open(out + '.names', 'w').write('\n'.join(names) + '\n')
open(out + '.hot', 'w').write(' '.join(map(str, hotinit)) + '\n')
print('registros', nrec, 'trechos', len(runs), 'fora das secoes', fixed, 'bytes', fixedbytes, 'secoes', len(S), 'lista inicial', len(hotinit))
