# F5c: funcoes de objeto do engine1 que montam POLY_FT4 campo a campo (nao as malhas de 800459D4).
# Cada escrita do pacote vira atribuicao a um local; na ligacao com a OT chama herc_native_ft4_emit,
# que registra o poligono na OT nativa (sem pacote PS1 no guest). Roda depois de engine1-native.awk.
# Com -v audit=1 as escritas originais ficam e a captura e conferida em DrawOTag (herc_emit_audit).
BEGIN {
    # --- 8003EDD0: laco, um FT4 por iteracao (r13=pacote, r19=slot da OT, r30=cor/codigo, r21=clut) ---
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
    audit_call["8003F11C"] = "    herc_emit_audit(cpu->gpr[13], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[21], np_tpage);"

    # --- 8003EA8C: irma de 8003EDD0 (r13=pacote, r15=slot, r21=cor, r17=clut), xy/uv em dois ramos (espelhado ou nao) ---
    patch["8003EC04"] = "    np_xy[0] = cpu->gpr[2];"
    patch["8003EC1C"] = "    np_xy[1] = cpu->gpr[4];"
    patch["8003EC20"] = "    np_xy[2] = cpu->gpr[5];"
    patch["8003EC28"] = "    np_xy[3] = cpu->gpr[3];"
    patch["8003EC84"] = "    np_xy[0] = cpu->gpr[2];"
    patch["8003ECA0"] = "    np_xy[1] = cpu->gpr[4];"
    patch["8003ECA4"] = "    np_xy[2] = cpu->gpr[5];"
    patch["8003ECAC"] = "    np_xy[3] = cpu->gpr[3];"
    patch["8003EC58"] = "    np_uv[0] = (uint16_t)cpu->gpr[2];"
    patch["8003ECD4"] = "    np_uv[0] = (uint16_t)cpu->gpr[2];"
    patch["8003ECF4"] = "    np_uv[1] = (uint16_t)cpu->gpr[4];"
    patch["8003ECF8"] = "    np_uv[2] = (uint16_t)cpu->gpr[5];"
    patch["8003ECFC"] = "    np_uv[3] = (uint16_t)cpu->gpr[2];"
    patch["8003ED20"] = "    np_col = cpu->gpr[21];"
    patch["8003ED24"] = ""
    patch["8003ED28"] = ""
    patch["8003ED30"] = "    np_tpage = (uint16_t)cpu->gpr[3];"
    patch["8003ED40"] = ""
    patch["8003ED4C"] = "    herc_native_ft4_emit(cpu->gpr[13], cpu->gpr[15], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[17], np_tpage);"
    audit_call["8003ED4C"] = "    herc_emit_audit(cpu->gpr[13], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[17], np_tpage);"

    n_funcs = 2
}
/^void ov_[0-9A-F_]+_func_(8003EDD0|8003EA8C)\([^;]*$/ { prims = 1 }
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
            if (pc in audit_call)
                print audit_call[pc]
            else if (patch[pc] != "")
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
    if (declarations != n_funcs) {
        print "engine1-prims: function declaration count " declarations > "/dev/stderr"
        bad = 1
    }
    if (bad)
        exit 1
}
