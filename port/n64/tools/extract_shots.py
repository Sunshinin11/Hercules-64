#!/usr/bin/env python3
"""Converte as capturas [SHOT_START..SHOT_END] (RLE16 RGBA5551) do log do Ares em PNG.
Uso: extract_shots.py <log> <pasta_saida>"""
import re, struct, sys, zlib, os

def png(path, w, h, rgb):
    def chunk(t, d):
        c = struct.pack('>I', len(d)) + t + d
        return c + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    raw = b''.join(b'\x00' + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))

def main():
    log, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    text = open(log, 'r', errors='ignore').read()
    n = 0
    for m in re.finditer(r'\[SHOT_START:(\d+):(\d+)x(\d+)\](.*?)\[SHOT_END:\1\]', text, re.S):
        w, h = int(m.group(2)), int(m.group(3))
        rgb = bytearray()
        # O pulso do VI (interrupcao) pode escrever no meio de uma linha de dados: remove as linhas dele.
        # Remove as mensagens que a interrupcao do VI e o emulador escrevem no meio do bloco.
        body = re.sub(r'\[(VI|pad|FPS|FT|HB)\b[^\n]*\n?|VI WARNING: [^\n]*?period: \d+\n?|CPU JIT: flushing all blocks\n?',
                      '', m.group(4))
        payload = re.sub(r'\s+', '', body)
        for run, val in re.findall(r'(\d+)\*([0-9A-Fa-f]{4})', payload):
            v = int(val, 16)
            px = bytes((((v >> 11) & 31) * 255 // 31, ((v >> 6) & 31) * 255 // 31, ((v >> 1) & 31) * 255 // 31))
            rgb += px * int(run)
        if len(rgb) != w * h * 3:
            print('quadro %s incompleto, ignorado' % m.group(1), file=sys.stderr)
            continue
        p = os.path.join(out, 'quadro_%s.png' % m.group(1))
        png(p, w, h, rgb); n += 1
        print(p)
    print('%d captura(s)' % n)

main()
