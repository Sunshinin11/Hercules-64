# F5c: funcoes de objeto do engine1 que montam POLY_FT4 campo a campo (nao as malhas de 800459D4).
# Cada escrita do pacote vira atribuicao a um local; na ligacao com a OT chama herc_native_ft4_emit,
# que registra o poligono na OT nativa (sem pacote PS1 no guest). Roda depois de engine1-native.awk.
BEGIN {
    # 8003EDD0: laco, um FT4 por iteracao (r13=pacote, r19=slot da OT, r30=cor/codigo)
    patch["8003EF48"] = "    np_uv[0] = (uint16_t)cpu->gpr[2];"
    patch["8003EF84"] = "    np_uv[1] = (uint16_t)cpu->gpr[4];"
    patch["8003EF88"] = "    np_uv[2] = (uint16_t)cpu->gpr[6];"
    patch["8003EF90"] = "    np_uv[3] = (uint16_t)cpu->gpr[3];"
    patch["8003F054"] = "    np_xy[0] = cpu->gpr[3];"
    patch["8003F080"] = "    np_xy[1] = cpu->gpr[4];"
    patch["8003F0D4"] = "    np_xy[2] = cpu->gpr[6];"
    patch["8003F0D8"] = "    np_xy[3] = cpu->gpr[8];"
    patch["8003F0EC"] = "    np_col = cpu->gpr[30];"
    patch["8003F0F0"] = ""
    patch["8003F0F8"] = "    np_tpage = (uint16_t)cpu->gpr[3];"
    patch["8003F114"] = ""
    patch["8003F118"] = ""
    patch["8003F11C"] = "    herc_native_ft4_emit(cpu->gpr[13], cpu->gpr[19], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[21], np_tpage);"
}
/^void ov_[0-9A-F_]+_func_8003EDD0\([^;]*$/ { prims = 1 }
prims && /^\{/ {
    print
    print "    uint32_t np_xy[4]; uint16_t np_uv[4]; uint32_t np_col; uint16_t np_tpage;"
    declarations++
    next
}
prims && match($0, /\/\* 0x8003[0-9A-F]+: 0x/) {
    pc = substr($0, RSTART + 5, 8)
    if ((pc in patch) && /n64_mem_write_/) {
        if (audit) {
            # auditoria: mantem a escrita original e so captura os campos; o emissor compara depois
            print
            if (pc == "8003F11C")
                print "    herc_emit_audit(cpu->gpr[13], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[21], np_tpage);"
            else if (patch[pc] != "" && pc != "8003F11C")
                print patch[pc]
        } else if (patch[pc] != "")
            print patch[pc]
        seen[pc]++
        next
    }
}
/^\}/ { prims = 0 }
{ print }
END {
    for (pc in patch) {
        if (seen[pc] != 1) {
            print "engine1-prims: unexpected instructions at 0x" pc > "/dev/stderr"
            bad = 1
        }
    }
    if (declarations != 1) {
        print "engine1-prims: function declaration count " declarations > "/dev/stderr"
        bad = 1
    }
    if (bad)
        exit 1
}
