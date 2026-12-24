#!/usr/bin/env python3
"""mkld.py PREFIXO MELHOR.best IMAGEM_ID  -> ordem de secoes da imagem (formato --section-ordering-file) na saida padrao."""
import sys
names = [l.rstrip('\n').split('\t', 1) for l in open(sys.argv[1] + '.names')]
idx = [int(x) for x in open(sys.argv[2]).read().split()]
k = sys.argv[3]
sel = [names[i][1] for i in idx if names[i][0] == k and names[i][1].startswith('.text.')]
print('.text : {')
print('  /* ordem achada pelo simulador do cache de instrucoes (traco do ares-64): %d secoes */' % len(sel))
for n in sel: print('  *(%s)' % n)
print('}')
