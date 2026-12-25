# engine1 800459D4: desvia os lacos de faces (a partir do bloco 80045B94) para herc_face_loops (src/herc_faceloop.c).
# Quando no_faceloop == 0 (padrao), omite o corpo morto 80045BE4..80045F70 e seus cases no switch de continuacao
# (inspecao provou 0 chamadas CPS e 0 entradas externas nesse intervalo), evitando tambem spills/reloads mortos em local_regs.awk.
# -DHERC_NO_FACELOOP (no_faceloop=1) mantem o corpo recompilado e desliga o desvio.
BEGIN {
    if (no_faceloop == "") no_faceloop = 0
}
/^void ov_[0-9A-F_]+_func_800459D4\([^;]*$/ { inf = 1; in_dead = 0 }
inf && !no_faceloop && /case 0x80045[0-9A-F]{3}u:/ {
    match($0, /0x80045[0-9A-F]{3}/)
    caddr = strtonum(substr($0, RSTART, RLENGTH))
    if (caddr > 0x80045B94 && caddr < 0x80045F78) {
        dropped_cases++
        next
    }
}
inf && /^block_80045B94:/ {
    print
    print "#ifndef HERC_NO_FACELOOP"
    print "    herc_face_loops(r16, r17 + r2, r19, r20); goto block_80045F78;"
    print "#endif"
    if (!no_faceloop) {
        in_dead = 1
    }
    done++
    next
}
inf && in_dead && /^block_80045F78:/ {
    in_dead = 0
}
inf && in_dead {
    dropped_lines++
    next
}
/^\}/ { inf = 0; in_dead = 0 }
{ print }
END {
    if (done != 1) { print "engine1-faceloop: block_80045B94 nao encontrado" > "/dev/stderr"; exit 1 }
    if (!no_faceloop && dropped_cases != 30) {
        print "engine1-faceloop: esperado 30 cases mortos, encontrado " dropped_cases > "/dev/stderr"
        exit 1
    }
}
