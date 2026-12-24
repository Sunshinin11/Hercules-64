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
    audit_call["8003F11C"] = "    herc_emit_audit(0, cpu->gpr[13], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[21], np_tpage);"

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
    audit_call["8003ED4C"] = "    herc_emit_audit(1, cpu->gpr[13], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[17], np_tpage);"

    # --- 8004459C: builds FT4 records after projecting four vertices.
    # The legacy path linked the packet before the fourth XY was written.
    patch["80044750"] = "    np_uv[0] = (uint16_t)cpu->gpr[2];"
    patch["8004478C"] = "    np_uv[1] = (uint16_t)cpu->gpr[4];"
    patch["80044790"] = "    np_uv[2] = (uint16_t)cpu->gpr[6];"
    patch["80044798"] = "    np_uv[3] = (uint16_t)cpu->gpr[3];"
    patch["80044850"] = ""
    patch["80044858"] = "    np_col = cpu->gpr[21];"
    patch["8004485C"] = "    np_tpage = (uint16_t)cpu->gpr[3];"
    patch["80044860"] = "    np_xy[0] = n64_gte_read_data(12);"
    patch["80044864"] = "    np_xy[1] = n64_gte_read_data(13);"
    patch["80044868"] = "    np_xy[2] = n64_gte_read_data(14);"
    patch["800448A0"] = ""
    patch["800448B4"] = ""
    patch["800448C0"] = ""
    patch["80044900"] = "    np_xy[3] = n64_gte_read_data(14);\n    herc_native_ft4_emit(cpu->gpr[11], cpu->gpr[18], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[21], np_tpage);"
    audit_call["80044900"] = "    np_xy[3] = n64_gte_read_data(14);\n    herc_emit_audit(2, cpu->gpr[11], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[21], np_tpage);"

    # --- 80044228: variant of the projected FT4 producer with a different frame layout.
    patch["800443B8"] = "    np_uv[0] = (uint16_t)cpu->gpr[2];"
    patch["800443F4"] = "    np_uv[1] = (uint16_t)cpu->gpr[4];"
    patch["800443F8"] = "    np_uv[2] = (uint16_t)cpu->gpr[6];"
    patch["80044400"] = "    np_uv[3] = (uint16_t)cpu->gpr[3];"
    patch["800444AC"] = "    np_col = cpu->gpr[2];"
    patch["800444B4"] = ""
    patch["800444B8"] = "    np_tpage = (uint16_t)cpu->gpr[3];"
    patch["800444BC"] = "    np_xy[0] = n64_gte_read_data(12);"
    patch["800444C0"] = "    np_xy[1] = n64_gte_read_data(13);"
    patch["800444C4"] = "    np_xy[2] = n64_gte_read_data(14);"
    patch["800444FC"] = ""
    patch["80044510"] = ""
    patch["80044514"] = ""
    patch["80044554"] = "    np_xy[3] = n64_gte_read_data(14);\n    herc_native_ft4_emit(cpu->gpr[12], cpu->gpr[14], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[19], np_tpage);"
    audit_call["80044554"] = "    np_xy[3] = n64_gte_read_data(14);\n    herc_emit_audit(3, cpu->gpr[12], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[19], np_tpage);"
    # 8003F1AC emits scaled FT4s. The four UVs are prepared before either mirror branch.
    patch["8003F300"] = "    np_uv[0] = (uint16_t)cpu->gpr[2];"
    patch["8003F33C"] = "    np_uv[1] = (uint16_t)cpu->gpr[4];"
    patch["8003F340"] = "    np_uv[2] = (uint16_t)cpu->gpr[6];"
    patch["8003F348"] = "    np_uv[3] = (uint16_t)cpu->gpr[3];"
    patch["8003F3C4"] = "    np_xy[0] = cpu->gpr[3];"
    patch["8003F3D8"] = "    np_xy[1] = cpu->gpr[2];"
    patch["8003F404"] = "    np_xy[2] = cpu->gpr[4];"
    patch["8003F3F4"] = "    np_xy[3] = cpu->gpr[3];"
    patch["8003F41C"] = "    np_col = cpu->gpr[22];"
    patch["8003F420"] = ""
    patch["8003F424"] = ""
    patch["8003F42C"] = "    np_tpage = (uint16_t)cpu->gpr[3];"
    patch["8003F448"] = ""
    patch["8003F44C"] = "    herc_native_ft4_emit(cpu->gpr[11], cpu->gpr[15], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[24], np_tpage);"
    audit_call["8003F44C"] = "    herc_emit_audit(4, cpu->gpr[11], np_col, np_xy, np_uv, (uint16_t)cpu->gpr[24], np_tpage);"
    # 80039D34 emits FT4 for level models, including fogged palettes.
    patch["80039EEC"] = "    np_xy[0] = cpu->gpr[2];"
    patch["80039EF8"] = "    np_xy[1] = cpu->gpr[2];"
    patch["80039F04"] = "    np_xy[2] = cpu->gpr[2];"
    patch["80039F90"] = "    np_xy[0] = cpu->gpr[4];"
    patch["80039F88"] = "    np_xy[1] = cpu->gpr[2];"
    patch["80039F8C"] = "    np_xy[2] = cpu->gpr[3];"
    patch["80039FB0"] = "    np_xy[0] = n64_gte_read_data(12);"
    patch["80039FB4"] = "    np_xy[1] = n64_gte_read_data(13);"
    patch["80039FB8"] = "    np_xy[2] = n64_gte_read_data(14);"
    patch["80039FC4"] = "    np_xy[3] = cpu->gpr[2];"
    patch["8003A028"] = ""
    patch["8003A034"] = "    np_slot = cpu->gpr[4];"
    patch["8003A040"] = "    np_col = cpu->gpr[24];"
    patch["8003A060"] = "    np_uv[0] = (uint16_t)cpu->gpr[2]; np_clut = cpu->gpr[2] >> 16;"
    patch["8003A06C"] = "    np_uv[1] = (uint16_t)cpu->gpr[2]; np_tpage = cpu->gpr[2] >> 16;"
    patch["8003A070"] = "    np_uv[2] = (uint16_t)cpu->gpr[3];"
    patch["8003A098"] = "    np_uv[2] = (uint16_t)cpu->gpr[2];"
    patch["8003A0A0"] = "    np_uv[0] = (uint16_t)cpu->gpr[3]; np_clut = cpu->gpr[3] >> 16;"
    patch["8003A0A4"] = "    np_uv[1] = (uint16_t)cpu->gpr[4]; np_tpage = cpu->gpr[4] >> 16;"
    patch["8003A078"] = "    np_uv[3] = (uint16_t)cpu->gpr[3];"
    patch["8003A0A8"] = "    np_uv[3] = (uint16_t)cpu->gpr[2];"
    for (i in patch) {
        if (i != "8003A078" && i != "8003A0A8") continue
        audit_call[i] = patch[i] "\n    herc_emit_audit(6, cpu->gpr[17], np_col, np_xy, np_uv, np_clut, np_tpage);"
        patch[i] = patch[i] "\n    herc_native_ft4_emit(cpu->gpr[17], np_slot, np_col, np_xy, np_uv, np_clut, np_tpage);"
    }
    n_funcs = 6
    # Inline addPrim sites for mode/move packets:
    # 8003D35C (block_8003D62C): buf+112 -> buf+136, buf+124 -> buf+140
    # 8004913C (block_80049CF0): *(0x800748AC) -> buf+4980
    # 8003CDE4 (block_8003CE10): *(gp+10340) -> buf+136
}
/^void ov_[0-9A-F_]+_func_(8003EDD0|8003EA8C|8004459C|80044228|8003F1AC|80039D34)\([^;]*$/ {
    prims = 1
    model = /func_80039D34/
    tracks_resume = model || /func_(8004459C|80044228|8003F1AC)/
}
/^void ov_[0-9A-F_]+_func_8003D35C\([^;]*$/ { strip = 1 }
/^void ov_[0-9A-F_]+_func_8004913C\([^;]*$/ { mode_4913C = 1 }
/^void ov_[0-9A-F_]+_func_8003CDE4\([^;]*$/ { move_3CDE4 = 1 }
/^void ov_[0-9A-F_]+_func_8003F4D8\([^;]*$/ { ft4_3F4D8 = 1 }
/^void ov_[0-9A-F_]+_func_80049D78\([^;]*$/ { ft4_49D78 = 1 }
!audit && ft4_3F4D8 && /\/\* 0x8003F888: / {
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    cpu->gpr[16] = cpu->gpr[16] + 1;"
    print "    {"
    print "        uint32_t _p = cpu->gpr[14], _slot = cpu->gpr[19];"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x09000000u);"
    print "            n64_mem_write_u32(_slot, _p & 0x00FFFFFFu);"
    print "        }"
    print "    }"
    print "    goto block_8003F8A8_after_ft4;"
    print "#endif"
    mode_hooks++
}
!audit && ft4_3F4D8 && /\/\* 0x8003F8A8: / {
    print "block_8003F8A8_after_ft4:"
    mode_hooks++
}
!audit && ft4_49D78 && /\/\* 0x80049F28: / {
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _p = cpu->gpr[17], _slot = cpu->gpr[8] + 4980;"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot), _t = n64_mem_read_u32(_p);"
    print "            n64_mem_write_u32(_p, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_slot, (_h & 0xFF000000u) | (_p & 0x00FFFFFFu));"
    print "        }"
    print "        cpu->gpr[4] = 0x0160; cpu->gpr[5] = 0x0026; cpu->gpr[17] = _p + 40;"
    print "        cpu->gpr[31] = 0x80049F64u;"
    print "    }"
    print "    goto block_80049F64_after_ft4;"
    print "#endif"
    mode_hooks++
}
!audit && ft4_49D78 && /\/\* 0x80049F60: / {
    print
    print "block_80049F64_after_ft4:"
    mode_hooks++
    next
}
!audit && strip && /^block_8003D62C:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _buf = n64_mem_read_u32(0x80074940u);"
    print "        n64_mem_write_u32(cpu->gpr[28] + 10340, cpu->gpr[15]);"
    print "        if (!herc_native_add_prim(_buf + 136, _buf + 112)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 136), _t = n64_mem_read_u32(_buf + 112);"
    print "            n64_mem_write_u32(_buf + 112, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 136, (_h & 0xFF000000u) | ((_buf + 112) & 0x00FFFFFFu));"
    print "        }"
    print "        if (!herc_native_add_prim(_buf + 140, _buf + 124)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 140), _t = n64_mem_read_u32(_buf + 124);"
    print "            n64_mem_write_u32(_buf + 124, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 140, (_h & 0xFF000000u) | ((_buf + 124) & 0x00FFFFFFu));"
    print "        }"
    print "        cpu->gpr[4] = _buf;"
    print "    }"
    print "    goto block_8003D6A4_after_mode;"
    print "#endif"
    mode_hooks++
    next
}
!audit && strip && /\/\* 0x8003D6A4: / {
    print "block_8003D6A4_after_mode:"
    mode_hooks++
}
!audit && mode_4913C && /^block_80049CF0:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _p = n64_mem_read_u32(0x800748ACu);"
    print "        uint32_t _buf = n64_mem_read_u32(0x80074940u);"
    print "        n64_mem_write_u32(0x800748ACu, _p + 12);"
    print "        if (!herc_native_add_prim(_buf + 4980, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 4980), _t = n64_mem_read_u32(_p);"
    print "            n64_mem_write_u32(_p, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 4980, (_h & 0xFF000000u) | (_p & 0x00FFFFFFu));"
    print "        }"
    print "        cpu->gpr[4] = _p; cpu->gpr[6] = _buf;"
    print "    }"
    print "    goto block_80049D44_after_mode;"
    print "#endif"
    mode_hooks++
    next
}
!audit && mode_4913C && /\/\* 0x80049D44: / {
    print "block_80049D44_after_mode:"
    mode_hooks++
}
!audit && move_3CDE4 && /^block_8003CE10:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _buf = n64_mem_read_u32(0x80074940u);"
    print "        uint32_t _p = cpu->gpr[16];"
    print "        cpu->gpr[16] = _p + 24;"
    print "        n64_mem_write_u32(cpu->gpr[28] + 10340, cpu->gpr[16]);"
    print "        if (!herc_native_add_prim(_buf + 136, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 136), _t = n64_mem_read_u32(_p);"
    print "            n64_mem_write_u32(_p, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 136, (_h & 0xFF000000u) | (_p & 0x00FFFFFFu));"
    print "        }"
    print "        cpu->gpr[5] = _buf;"
    print "    }"
    print "    goto block_8003CE58_after_mode;"
    print "#endif"
    mode_hooks++
    next
}
!audit && move_3CDE4 && /\/\* 0x8003CE58: / {
    print "block_8003CE58_after_mode:"
    mode_hooks++
}
strip && /^block_8003D4E0:/ {
    print
    print "    {"
    print "        uint32_t tile = cpu->gpr[10];"
    print "        unsigned side = (tile >> 8) & 1;"
    print "        unsigned emitted = herc_native_strip_push(cpu->gpr[15],"
    print "            n64_mem_read_u32(0x80074940u) + 136 + side * 4,"
    print "            cpu->gpr[30], (uint16_t)tile, n64_mem_read_u16(cpu->gpr[28] + 10444),"
    print "            n64_mem_read_u16(cpu->gpr[29] + side * 2),"
    print "            (int16_t)cpu->gpr[14], (int16_t)cpu->gpr[24], cpu->gpr[8]);"
    print "        if (emitted) {"
    print "            cpu->gpr[6] += emitted;"
    print "            cpu->gpr[15] += emitted;"
    print "            goto block_8003D604;"
    print "        }"
    print "    }"
    strip_hooks++
    next
}
strip && /^block_8003D604:/ {
    print
    if (audit) print "    herc_strip_audit_compare();"
    strip_hooks++
    next
}
/^void ov_[0-9A-F_]+_func_80049FB0\([^;]*$/ { screen_sprite = 1 }
screen_sprite && /^\{/ {
    print
    print "    bool native_sprite = false;"
    sprite_declarations++
    next
}
screen_sprite && /^block_8004A004:/ {
    print
    print "    native_sprite = herc_native_sprt_push(cpu->gpr[16], n64_mem_read_u32(0x80074940u) + 4980,"
    print "        (n64_mem_read_u32(0x800748F4u) & 0xFFFFFFu) | 0x64000000u,"
    print "        (uint16_t)cpu->gpr[21] | (cpu->gpr[22] << 16),"
    print "        (uint8_t)cpu->gpr[17] | ((uint32_t)(uint8_t)cpu->gpr[18] << 8) | (cpu->gpr[2] << 16),"
    print "        (uint16_t)cpu->gpr[19] | (cpu->gpr[20] << 16));"
    sprite_writes++
    next
}
screen_sprite && /n64_mem_write_.*0x8004A(004|008|018|024|028|038|03C|040|044|048|064|084):/ {
    print "    if (!native_sprite)"
    sprite_writes++
    if (audit && /0x8004A064:/) {
        print
        print "    herc_sprt_audit_compare();"
        next
    }
}
screen_sprite && /n64_mem_read_u32.*0x8004A01C:/ {
    print "    if (native_sprite) cpu->gpr[4] = 0x04000000u;"
    print "    else"
    sprite_writes++
}
prims && /^\{/ {
    print
    if (tracks_resume) print "    uint32_t np_xy[4] = {0}; uint16_t np_uv[4] = {0}; uint32_t np_col = 0; uint16_t np_tpage = 0;"
    else print "    uint32_t np_xy[4]; uint16_t np_uv[4]; uint32_t np_col; uint16_t np_tpage;"
    if (tracks_resume) print "    bool np_resume = false;"
    if (model) print "    uint32_t np_slot = 0; uint16_t np_clut = 0;"
    declarations++
    next
}
model && /case 0x800(39(ED8|EE4|F(08|10|20|58|60|A8|B0|BC|C8|EC))|3A(000|00C|010|058|07C|0AC))u: goto/ {
    sub(/: goto/, ": np_resume = true; goto")
    model_resumes++
}
tracks_resume && /case 0x800(44(79C|7B8|7CC|8D8|900|404|420|434|52C|554)|3F(34C|364|374))u: goto/ {
    sub(/: goto/, ": np_resume = true; goto")
    resume_entries++
}
tracks_resume && /^block_800(44(6E4|34C)|3F2EC|39E94):/ {
    print
    print "    np_resume = false;"
    next
}
prims && match($0, /\/\* 0x800[34][0-9A-F]+: 0x/) {
    pc = substr($0, RSTART + 5, 8)
    if ((pc in patch) && /n64_mem_write_/) {
        if (audit) {
            # auditoria: mantem a escrita original e so captura os campos; o emissor compara depois
            print
            if (tracks_resume) print "    if (!np_resume) {"
            if (pc in audit_call)
                print audit_call[pc]
            else if (patch[pc] != "")
                print patch[pc]
            if (tracks_resume) print "    }"
        } else if (tracks_resume) {
            print "    if (np_resume) {"
            print
            if (patch[pc] != "") {
                print "    } else {"
                print patch[pc]
            }
            print "    }"
        } else if (patch[pc] != "")
            print patch[pc]
        seen[pc]++
        next
    }
}
/^\}/ { prims = 0; model = 0; tracks_resume = 0; screen_sprite = 0; strip = 0; mode_4913C = 0; move_3CDE4 = 0; ft4_3F4D8 = 0; ft4_49D78 = 0 }
{ print }
END {
    for (pc in patch) {
        if (seen[pc] != 1) {
            print "engine1-prims: unexpected instructions at 0x" pc > "/dev/stderr"
            bad = 1
        }
    }
    if (declarations != n_funcs || resume_entries != 13 || model_resumes != 18) {
        print "engine1-prims: function declaration count " declarations > "/dev/stderr"
        bad = 1
    }
    if (sprite_declarations != 1 || sprite_writes != 14 || strip_hooks != 2) {
        print "engine1-prims: unexpected screen sprite instructions" > "/dev/stderr"
        bad = 1
    }
    if (!audit && mode_hooks != 10) {
        print "engine1-prims: unexpected mode_hooks " mode_hooks > "/dev/stderr"
        bad = 1
    }
    if (bad)
        exit 1
}
