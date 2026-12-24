# engine3 80042730 (level meshes): FT4 and GT4 faces go to the native ordering table
# instead of PS1 packets. Same structure as engine1 800459D4, with this image's
# registers: packet r6, FT4 code/color r10, face r9, CLUT r11, UV templates r16,
# ordering table r14. If the native pool is full, the original packet path runs.
# Usage: awk -f engine3-prims.awk FILE   (after scene-faces.awk)
BEGIN {
    hook["80042A28"] = "    if (herc_native_mesh_ft4(n64_gte_read_data(12), n64_gte_read_data(13), n64_gte_read_data(14), cpu->gpr[3], cpu->gpr[5], cpu->gpr[6], cpu->gpr[10], cpu->gpr[9], cpu->gpr[11], cpu->gpr[16], cpu->gpr[14])) {\n        cpu->gpr[6] = cpu->gpr[6] + 40;\n        goto block_80042B08;\n    }"
    hook["80042BCC"] = "    if (herc_native_mesh_gt4_plain(cpu->gpr[21], cpu->gpr[24], cpu->gpr[25], cpu->gpr[3], cpu->gpr[7], cpu->gpr[8], cpu->gpr[6], cpu->gpr[5], cpu->gpr[4], cpu->gpr[9], cpu->gpr[11], cpu->gpr[16], cpu->gpr[14])) {\n        cpu->gpr[6] = cpu->gpr[6] + 52;\n        goto block_80042CEC;\n    }"
    # The original instruction expected at each hook point.
    expect["80042A28"] = "n64_mem_write_u32\\(cpu->gpr\\[6\\] \\+ 8, n64_gte_read_data\\(12\\)\\)"
    expect["80042BCC"] = "n64_mem_write_u32\\(cpu->gpr\\[6\\] \\+ 8, n64_gte_read_data\\(12\\)\\)"
    # Sprite FT4 producers (engine1 8003EA8C/8003EDD0 counterparts). Each packet field
    # has one store per iteration: capture it, drop the tag store and send the FT4 at
    # the final ordering-table store. "dst" checks the destination of the store.
    sprite_field("8003E8DC", "8003EA8C", "cpu->gpr[12] + -2,", "np_uv[0]")
    sprite_field("8003E8DC", "8003EAC8", "cpu->gpr[12] + 6,", "np_uv[1]")
    sprite_field("8003E8DC", "8003EACC", "cpu->gpr[12] + 14,", "np_uv[2]")
    sprite_field("8003E8DC", "8003EAD4", "cpu->gpr[12] + 22,", "np_uv[3]")
    sprite_field("8003E8DC", "8003EBD8", "cpu->gpr[12] + -6,", "np_xy[0]")
    sprite_field("8003E8DC", "8003EBFC", "cpu->gpr[12] + 2,", "np_xy[1]")
    sprite_field("8003E8DC", "8003EC58", "cpu->gpr[12] + 10,", "np_xy[2]")
    sprite_field("8003E8DC", "8003EC5C", "cpu->gpr[12] + 18,", "np_xy[3]")
    sprite_field("8003E8DC", "8003EC74", "cpu->gpr[12] + -11,", "")
    sprite_field("8003E8DC", "8003EC78", "cpu->gpr[12] + -10,", "np_col")
    sprite_field("8003E8DC", "8003EC84", "cpu->gpr[12],", "np_clut")
    sprite_field("8003E8DC", "8003EC94", "cpu->gpr[12] + 8,", "np_tpage")
    sprite_field("8003E8DC", "8003ECB0", "cpu->gpr[15],", "")
    sprite_field("8003E8DC", "8003ECB4", "cpu->gpr[19],", "EMIT cpu->gpr[15], cpu->gpr[19]")
    sprite_field("8003E5A4", "8003E704", "cpu->gpr[9] + -2,", "np_uv[0]")
    sprite_field("8003E5A4", "8003E740", "cpu->gpr[9] + 6,", "np_uv[1]")
    sprite_field("8003E5A4", "8003E744", "cpu->gpr[9] + 14,", "np_uv[2]")
    sprite_field("8003E5A4", "8003E74C", "cpu->gpr[9] + 22,", "np_uv[3]")
    sprite_field("8003E5A4", "8003E7C8", "cpu->gpr[9] + -6,", "np_xy[0]")
    sprite_field("8003E5A4", "8003E7DC", "cpu->gpr[9] + 2,", "np_xy[1]")
    sprite_field("8003E5A4", "8003E808", "cpu->gpr[9] + 10,", "np_xy[2]")
    sprite_field("8003E5A4", "8003E7F8", "cpu->gpr[9] + 18,", "np_xy[3]")
    sprite_field("8003E5A4", "8003E820", "cpu->gpr[9] + -10,", "np_col")
    sprite_field("8003E5A4", "8003E824", "cpu->gpr[9] + -11,", "")
    sprite_field("8003E5A4", "8003E828", "cpu->gpr[9],", "np_clut")
    sprite_field("8003E5A4", "8003E830", "cpu->gpr[9] + 8,", "np_tpage")
    sprite_field("8003E5A4", "8003E84C", "cpu->gpr[11],", "")
    sprite_field("8003E5A4", "8003E850", "cpu->gpr[14],", "EMIT cpu->gpr[11], cpu->gpr[14]")
    # 80039640: level models (engine1 80039D34 counterpart). Packet r17, r7 = packet + 36.
    # XY come from one of three paths; the slot is kept when the packet is linked;
    # the FT4 is sent where both UV paths join (block_800399B8).
    sprite_field("80039640", "800397F8", "cpu->gpr[7] + -28,", "np_xy[0]")
    sprite_field("80039640", "8003989C", "cpu->gpr[7] + -28,", "np_xy[0]")
    sprite_field("80039640", "800398BC", "cpu->gpr[17] + 8,", "np_xy[0]")
    sprite_field("80039640", "80039804", "cpu->gpr[7] + -20,", "np_xy[1]")
    sprite_field("80039640", "80039894", "cpu->gpr[7] + -20,", "np_xy[1]")
    sprite_field("80039640", "800398C0", "cpu->gpr[17] + 16,", "np_xy[1]")
    sprite_field("80039640", "80039810", "cpu->gpr[7] + -12,", "np_xy[2]")
    sprite_field("80039640", "80039898", "cpu->gpr[7] + -12,", "np_xy[2]")
    sprite_field("80039640", "800398C4", "cpu->gpr[17] + 24,", "np_xy[2]")
    sprite_field("80039640", "800398D0", "cpu->gpr[7] + -4,", "np_xy[3]")
    sprite_field("80039640", "80039934", "cpu->gpr[17],", "")
    sprite_field("80039640", "80039940", "cpu->gpr[4],", "np_slot = cpu->gpr[4]; (void)%v")
    sprite_field("80039640", "8003994C", "cpu->gpr[7] + -32,", "np_col")
    sprite_field("80039640", "8003996C", "cpu->gpr[7] + -24,", "np_uv[0] = (uint16_t)(%v); np_clut = (uint16_t)((%v) >> 16)")
    sprite_field("80039640", "800399AC", "cpu->gpr[7] + -24,", "np_uv[0] = (uint16_t)(%v); np_clut = (uint16_t)((%v) >> 16)")
    sprite_field("80039640", "80039978", "cpu->gpr[7] + -16,", "np_uv[1] = (uint16_t)(%v); np_tpage = (uint16_t)((%v) >> 16)")
    sprite_field("80039640", "800399B0", "cpu->gpr[7] + -16,", "np_uv[1] = (uint16_t)(%v); np_tpage = (uint16_t)((%v) >> 16)")
    sprite_field("80039640", "8003997C", "cpu->gpr[7] + -8,", "np_uv[2]")
    sprite_field("80039640", "800399A4", "cpu->gpr[7] + -8,", "np_uv[2]")
    sprite_field("80039640", "80039984", "cpu->gpr[7],", "np_uv[3]")
    sprite_field("80039640", "800399B4", "cpu->gpr[7],", "np_uv[3]")
    emit_label["800399B8"] = "cpu->gpr[17], np_slot"
    # 8003DE6C: scaled sprites (engine1 8003F1AC counterpart). Packet r13, r7 = packet + 14,
    # ordering-table slot r15; XY and the first UV come from either mirror branch.
    sprite_field("8003DE6C", "8003DFF0", "cpu->gpr[7] + -6,", "np_xy[0]")
    sprite_field("8003DE6C", "8003E070", "cpu->gpr[7] + -6,", "np_xy[0]")
    sprite_field("8003DE6C", "8003E008", "cpu->gpr[7] + 2,", "np_xy[1]")
    sprite_field("8003DE6C", "8003E08C", "cpu->gpr[7] + 2,", "np_xy[1]")
    sprite_field("8003DE6C", "8003E00C", "cpu->gpr[7] + 10,", "np_xy[2]")
    sprite_field("8003DE6C", "8003E090", "cpu->gpr[7] + 10,", "np_xy[2]")
    sprite_field("8003DE6C", "8003E014", "cpu->gpr[7] + 18,", "np_xy[3]")
    sprite_field("8003DE6C", "8003E098", "cpu->gpr[7] + 18,", "np_xy[3]")
    sprite_field("8003DE6C", "8003E044", "cpu->gpr[7] + -2,", "np_uv[0]")
    sprite_field("8003DE6C", "8003E0C0", "cpu->gpr[7] + -2,", "np_uv[0]")
    sprite_field("8003DE6C", "8003E0E0", "cpu->gpr[7] + 6,", "np_uv[1]")
    sprite_field("8003DE6C", "8003E0E4", "cpu->gpr[7] + 14,", "np_uv[2]")
    sprite_field("8003DE6C", "8003E0E8", "cpu->gpr[7] + 22,", "np_uv[3]")
    sprite_field("8003DE6C", "8003E10C", "cpu->gpr[7] + -10,", "np_col")
    sprite_field("8003DE6C", "8003E110", "cpu->gpr[7] + -11,", "")
    sprite_field("8003DE6C", "8003E114", "cpu->gpr[7],", "np_clut")
    sprite_field("8003DE6C", "8003E11C", "cpu->gpr[7] + 8,", "np_tpage")
    sprite_field("8003DE6C", "8003E12C", "cpu->gpr[13],", "")
    sprite_field("8003DE6C", "8003E138", "cpu->gpr[15],", "EMIT cpu->gpr[13], cpu->gpr[15]")
}
function sprite_field(fn, pc, dst, capture) {
    sprite_fn[fn] = 1
    sdst[pc] = dst
    scap[pc] = capture
}

/^void ov_[0-9A-F_]+_func_[0-9A-F]+\([^;]*$/ {
    match($0, /_func_[0-9A-F]+/)
    sprite = (substr($0, RSTART + 6, 8) in sprite_fn)
}
sprite && /^\{/ {
    print
    print "    uint32_t np_xy[4] = {0}; uint16_t np_uv[4] = {0}; uint32_t np_col = 0, np_slot = 0; uint16_t np_tpage = 0, np_clut = 0;"
    print "    (void)np_xy; (void)np_uv; (void)np_col; (void)np_slot; (void)np_tpage; (void)np_clut;"
    sprite_decl++
    next
}
sprite && /^block_[0-9A-F]+:/ {
    label = substr($0, 7, 8)
    if (label in emit_label) {
        print
        print "#ifndef HERC_LEGACY_PACKETS"
        print "    herc_native_ft4_emit(" emit_label[label] ", np_col, np_xy, np_uv, np_clut, np_tpage);"
        print "#endif"
        label_seen[label]++
        next
    }
}
sprite && match($0, /\/\* 0x800[34][0-9A-F]+: 0x/) {
    pc = substr($0, RSTART + 5, 8)
    if (pc in sdst) {
        if (!/n64_mem_write_u/ || index($0, "(" sdst[pc]) == 0) {
            print "engine3-prims: unexpected sprite store at 0x" pc > "/dev/stderr"
            exit 1
        }
        value = $0
        sub(/^[^,]*, /, "", value)
        sub(/\);[[:space:]]*(\/\*.*)?$/, "", value)
        print "#ifdef HERC_LEGACY_PACKETS"
        print
        print "#else"
        if (scap[pc] ~ /^EMIT /)
            print "    herc_native_ft4_emit(" substr(scap[pc], 6) ", np_col, np_xy, np_uv, np_clut, np_tpage);"
        else if (scap[pc] ~ /%v/) {
            line = scap[pc]
            gsub(/%v/, value, line)
            print "    " line ";"
        } else if (scap[pc] != "")
            print "    " scap[pc] " = " value ";"
        print "#endif"
        sseen[pc]++
        next
    }
}
# engine3 80046D64: screen sprite (engine1 80049FB0 counterpart). Packet r16,
# position r21/r22, UV r17/r18, CLUT from GetClut in r2, size r19/r20.
/^void ov_[0-9A-F_]+_func_80046D64\([^;]*$/ { screen = 1 }
screen && /^\{/ {
    print
    print "    bool native_sprite = false; (void)native_sprite;"
    screen_hooks++
    next
}
screen && /^block_80046DB8:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    native_sprite = herc_native_sprt_push(cpu->gpr[16], n64_mem_read_u32(0x800683C0u) + 8304,"
    print "        (n64_mem_read_u32(0x80068364u) & 0xFFFFFFu) | 0x64000000u,"
    print "        (uint16_t)cpu->gpr[21] | (cpu->gpr[22] << 16),"
    print "        (uint8_t)cpu->gpr[17] | ((uint32_t)(uint8_t)cpu->gpr[18] << 8) | (cpu->gpr[2] << 16),"
    print "        (uint16_t)cpu->gpr[19] | (cpu->gpr[20] << 16));"
    print "#endif"
    screen_hooks++
    next
}
screen && /n64_mem_write_.*0x80046(DB8|DBC|DCC|DD8|DDC|DEC|DF0|DF4|DF8|DFC|E18|E38):/ {
    print "    if (!native_sprite)"
    screen_writes++
}
/^void ov_[0-9A-F_]+_func_80042730\([^;]*$/ { mesh = 1 }
# engine3 8003C228: background tile strips, the same producer as engine1 8003D35C.
# Packet r15 (r6 = packet + 13), color r30, tile r10, x r14, y r24, run width r8.
/^void ov_[0-9A-F_]+_func_8003C228\([^;]*$/ { strip = 1 }
/^void ov_[0-9A-F_]+_func_800465C4\([^;]*$/ { mode_465C4 = 1 }
/^void ov_[0-9A-F_]+_func_8003C5A0\([^;]*$/ { move_3C5A0 = 1 }
/^void ov_[0-9A-F_]+_func_8003E1BC\([^;]*$/ { ft4_3E1BC = 1 }
ft4_3E1BC && /\/\* 0x8003E4F4: / {
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    n64_mem_write_u16(cpu->gpr[12], (uint16_t)cpu->gpr[21]);"
    print "    cpu->gpr[16] = cpu->gpr[16] + 1;"
    print "    {"
    print "        uint32_t _p = cpu->gpr[13], _slot = cpu->gpr[19];"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x09000000u);"
    print "            n64_mem_write_u32(_slot, _p & 0x00FFFFFFu);"
    print "        }"
    print "    }"
    print "    goto block_8003E518_after_ft4;"
    print "#endif"
    mode_hooks++
}
ft4_3E1BC && /\/\* 0x8003E518: / {
    print "block_8003E518_after_ft4:"
    mode_hooks++
}
strip && /^block_8003C4F8:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _buf = n64_mem_read_u32(0x800683C0u);"
    print "        n64_mem_write_u32(cpu->gpr[28] + 12800, cpu->gpr[15]);"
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
    print "    goto block_8003C570_after_mode;"
    print "#endif"
    mode_hooks++
    next
}
strip && /\/\* 0x8003C570: / {
    print "block_8003C570_after_mode:"
    mode_hooks++
}
mode_465C4 && /^block_80046CDC:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _p = n64_mem_read_u32(0x8006831Cu);"
    print "        uint32_t _buf = n64_mem_read_u32(0x800683C0u);"
    print "        n64_mem_write_u32(0x8006831Cu, _p + 12);"
    print "        if (!herc_native_add_prim(_buf + 8304, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 8304), _t = n64_mem_read_u32(_p);"
    print "            n64_mem_write_u32(_p, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 8304, (_h & 0xFF000000u) | (_p & 0x00FFFFFFu));"
    print "        }"
    print "        cpu->gpr[4] = _p; cpu->gpr[6] = _buf;"
    print "    }"
    print "    goto block_80046D30_after_mode;"
    print "#endif"
    mode_hooks++
    next
}
mode_465C4 && /\/\* 0x80046D30: / {
    print "block_80046D30_after_mode:"
    mode_hooks++
}
move_3C5A0 && /^block_8003C5CC:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _buf = n64_mem_read_u32(0x800683C0u);"
    print "        uint32_t _p = cpu->gpr[16];"
    print "        cpu->gpr[16] = _p + 24;"
    print "        n64_mem_write_u32(cpu->gpr[28] + 12800, cpu->gpr[16]);"
    print "        if (!herc_native_add_prim(_buf + 136, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 136), _t = n64_mem_read_u32(_p);"
    print "            n64_mem_write_u32(_p, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 136, (_h & 0xFF000000u) | (_p & 0x00FFFFFFu));"
    print "        }"
    print "        cpu->gpr[5] = _buf;"
    print "    }"
    print "    goto block_8003C614_after_mode;"
    print "#endif"
    mode_hooks++
    next
}
move_3C5A0 && /\/\* 0x8003C614: / {
    print "block_8003C614_after_mode:"
    mode_hooks++
}
strip && /^block_8003C3AC:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t tile = cpu->gpr[10];"
    print "        unsigned side = (tile >> 8) & 1;"
    print "        unsigned emitted = herc_native_strip_push(cpu->gpr[15],"
    print "            n64_mem_read_u32(0x800683C0u) + 136 + side * 4,"
    print "            cpu->gpr[30], (uint16_t)tile, n64_mem_read_u16(cpu->gpr[28] + 12924),"
    print "            n64_mem_read_u16(cpu->gpr[29] + side * 2),"
    print "            (int16_t)cpu->gpr[14], (int16_t)cpu->gpr[24], cpu->gpr[8]);"
    print "        if (emitted) {"
    print "            cpu->gpr[6] += emitted;"
    print "            cpu->gpr[15] += emitted;"
    print "            goto block_8003C4D0;"
    print "        }"
    print "    }"
    print "#endif"
    strips++
    next
}
mesh && match($0, /\/\* 0x80042[0-9A-F]+: 0x/) {
    pc = substr($0, RSTART + 5, 8)
    if (pc in hook) {
        if ($0 !~ expect[pc]) {
            print "engine3-prims: unexpected instruction at 0x" pc > "/dev/stderr"
            exit 1
        }
        print "#ifndef HERC_LEGACY_PACKETS"
        print hook[pc]
        print "#endif"
        seen[pc]++
    }
}
/^\}/ { mesh = 0; strip = 0; sprite = 0; screen = 0; mode_465C4 = 0; move_3C5A0 = 0; ft4_3E1BC = 0 }
{ print }
END {
    for (pc in sdst) if (sseen[pc] != 1) { print "engine3-prims: sprite store 0x" pc " not found" > "/dev/stderr"; exit 1 }
    for (l in emit_label) if (label_seen[l] != 1) { print "engine3-prims: emit label " l " not found" > "/dev/stderr"; exit 1 }
    if (sprite_decl != 4) { print "engine3-prims: sprite producers not found" > "/dev/stderr"; exit 1 }
    if (screen_hooks != 2 || screen_writes != 12) { print "engine3-prims: screen sprite hooks " screen_hooks " writes " screen_writes > "/dev/stderr"; exit 1 }
    if (strips != 1) { print "engine3-prims: strip hook not found" > "/dev/stderr"; exit 1 }
    if (mode_hooks != 8) { print "engine3-prims: unexpected mode_hooks " mode_hooks > "/dev/stderr"; exit 1 }
    for (pc in hook) if (seen[pc] != 1) { print "engine3-prims: hook 0x" pc " not found" > "/dev/stderr"; exit 1 }
}
