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
    print "    uint32_t np_xy[4] = {0}; uint16_t np_uv[4] = {0}; uint32_t np_col = 0; uint16_t np_tpage = 0, np_clut = 0;"
    print "    (void)np_xy; (void)np_uv; (void)np_col; (void)np_tpage; (void)np_clut;"
    sprite_decl++
    next
}
sprite && match($0, /\/\* 0x8003E[0-9A-F]+: 0x/) {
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
        else if (scap[pc] != "")
            print "    " scap[pc] " = " value ";"
        print "#endif"
        sseen[pc]++
        next
    }
}
/^void ov_[0-9A-F_]+_func_80042730\([^;]*$/ { mesh = 1 }
# engine3 8003C228: background tile strips, the same producer as engine1 8003D35C.
# Packet r15 (r6 = packet + 13), color r30, tile r10, x r14, y r24, run width r8.
/^void ov_[0-9A-F_]+_func_8003C228\([^;]*$/ { strip = 1 }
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
/^\}/ { mesh = 0; strip = 0; sprite = 0 }
{ print }
END {
    for (pc in sdst) if (sseen[pc] != 1) { print "engine3-prims: sprite store 0x" pc " not found" > "/dev/stderr"; exit 1 }
    if (sprite_decl != 2) { print "engine3-prims: sprite producers not found" > "/dev/stderr"; exit 1 }
    if (strips != 1) { print "engine3-prims: strip hook not found" > "/dev/stderr"; exit 1 }
    for (pc in hook) if (seen[pc] != 1) { print "engine3-prims: hook 0x" pc " not found" > "/dev/stderr"; exit 1 }
}
