#!/bin/bash
# uso: ab.sh ROM TAG  -> prof JSON + resumo
R=$1; T=$2
flock /tmp/ct.lock ${ARES_TEST:-ares-test} $(dirname "$0")/prof.js $R 110 20 ${OUT:-.}/$T.json --timeout 1200 2>&1 | grep -a JANELA
python3 $(dirname "$0")/symmap.py ${OUT:-.}/$T.json 2>/dev/null
python3 - <<PY
import json
r=json.load(open('${OUT:-.}/$T.json'))
d=[x for x in r if x['name']=='herc_DrawOTag'][0]
print("$T DrawOTag calls(20s)=",d['calls'],"incl%=",round(100*d['incl']/sum(x['excl'] for x in r),1))
PY
