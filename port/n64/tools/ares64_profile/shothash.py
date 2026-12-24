#!/usr/bin/env python3
"""Hash por captura de tela do log do logrun.js (linhas RLE16 entre [SHOT_START:n:WxH] e [SHOT_END:n]).
uso: shothash.py log.txt [log2.txt]  -> imprime sha256 por quadro; com dois logs, compara e retorna 1 se diferir."""
import sys, re, hashlib
def shots(p):
    out, cur, body = {}, None, []
    for l in open(p, errors="replace"):
        l = l.strip()
        m = re.match(r"\[SHOT_START:(\d+):", l)
        if m: cur, body = int(m.group(1)), []; continue
        if l.startswith("[SHOT_END"):
            if cur is not None: out[cur] = hashlib.sha256("".join(body).encode()).hexdigest()[:16]
            cur = None; continue
        if cur is not None: body.append(l)
    return out
a = shots(sys.argv[1])
if len(sys.argv) < 3:
    for k, v in sorted(a.items()): print(k, v)
    sys.exit(0)
b = shots(sys.argv[2]); bad = 0
for k in sorted(set(a) | set(b)):
    ok = a.get(k) == b.get(k) and k in a
    bad += not ok
    print("quadro", k, a.get(k), b.get(k), "IGUAL" if ok else "DIFERENTE")
sys.exit(1 if bad else 0)
