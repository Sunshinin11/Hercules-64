# engine1 800459D4: desvia os lacos de faces (a partir do bloco 80045B94) para herc_face_loops (src/herc_faceloop.c).
# Depois do desvio o codigo recompilado dos lacos continua no arquivo (frio; ainda alcancavel pelas continuacoes do switch).
# -DHERC_NO_FACELOOP desliga o desvio.
/^void ov_[0-9A-F_]+_func_800459D4\([^;]*$/ { inf = 1 }
inf && /^block_80045B94:/ {
    print
    print "#ifndef HERC_NO_FACELOOP"
    print "    herc_face_loops(r16, r17 + r2, r19, r20); goto block_80045F78;"
    print "#endif"
    done++
    next
}
/^\}/ { inf = 0 }
{ print }
END {
    if (done != 1) { print "engine1-faceloop: block_80045B94 nao encontrado" > "/dev/stderr"; exit 1 }
}
