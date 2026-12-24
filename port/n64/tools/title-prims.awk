# Title screen primitive emitters (overlays_title): route inline addPrim FT4/move
# packets directly into the native ordering table.
# Note: 800582C8 and 8005863C are already handled by scene-quads.awk, and
# sprites/tiles/modes linked via herc_AddPrim (including all ov_frag_* copies)
# are intercepted in libgpu.c automatically.
# Usage: awk -f tools/title-prims.awk FILE   (after scene-quads.awk)
BEGIN {
    # --- 80059038: scaled FT4 producer (engine1 8003F1AC sibling).
    # pkt = r13, r6 = pkt + 14, slot = r15.
    field("80059038", "800591BC", "cpu->gpr[6] + -2,",   "np_uv[0]")
    field("80059038", "800591D0", "cpu->gpr[6] + 22,",   "np_uv[3]")
    field("80059038", "800591D8", "cpu->gpr[6] + 14,",   "np_uv[2]")
    field("80059038", "800591E0", "cpu->gpr[6] + 6,",    "np_uv[1]")
    field("80059038", "8005920C", "cpu->gpr[6] + -2,",   "np_uv[0]")
    field("80059038", "80059220", "cpu->gpr[6] + 6,",    "np_uv[1]")
    field("80059038", "80059228", "cpu->gpr[6] + 14,",   "np_uv[2]")
    field("80059038", "80059230", "cpu->gpr[6] + 22,",   "np_uv[3]")
    field("80059038", "80059248", "cpu->gpr[6] + -6,",   "np_xy[0]")
    field("80059038", "8005925C", "cpu->gpr[6] + 2,",    "np_xy[1]")
    field("80059038", "80059260", "cpu->gpr[6] + 10,",   "np_xy[2]")
    field("80059038", "80059264", "cpu->gpr[6] + 18,",   "np_xy[3]")
    field("80059038", "80059288", "cpu->gpr[6] + -10,",  "np_col")
    field("80059038", "8005928C", "cpu->gpr[6] + -11,",  "")
    field("80059038", "80059290", "cpu->gpr[6],",        "np_clut")
    field("80059038", "80059298", "cpu->gpr[6] + 8,",    "np_tpage")
    field("80059038", "800592B0", "cpu->gpr[13],",       "")
    field("80059038", "800592C4", "cpu->gpr[15],",       "EMIT4 cpu->gpr[13], cpu->gpr[15]")
}
function field(fn, pc, dst, cap) {
    ft4_fn[fn] = 1
    sdst[pc] = dst
    scap[pc] = cap
}

/^void ov_00038350_218E8799_23889D4C_func_80052200\([^;]*$/ { move_52200 = 1 }
move_52200 && /^block_8005222C:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _buf = n64_mem_read_u32(0x8007E32Cu);"
    print "        uint32_t _p = cpu->gpr[16];"
    print "        cpu->gpr[16] = _p + 24;"
    print "        n64_mem_write_u32(cpu->gpr[28] + 14884, cpu->gpr[16]);"
    print "        if (!herc_native_add_prim(_buf + 112, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 112), _t = n64_mem_read_u32(_p);"
    print "            n64_mem_write_u32(_p, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 112, (_h & 0xFF000000u) | (_p & 0x00FFFFFFu));"
    print "        }"
    print "        cpu->gpr[5] = _buf;"
    print "    }"
    print "    goto block_80052274_after_mode;"
    print "#endif"
    move_hooks++
    next
}
move_52200 && /\/\* 0x80052274: / {
    print "block_80052274_after_mode:"
    move_hooks++
}

# --- 80051110: level model FT4 producer (engine1 80039D34 sibling).
# Save slot at 0x80051404 and push once UV/CLUT/TPAGE finish at block_80051488.
/^void ov_00038350_218E8799_23889D4C_func_80051110\([^;]*$/ { ft4_51110 = 1 }
ft4_51110 && /^\{/ {
    print
    print "    uint32_t np_slot_51110 = 0; (void)np_slot_51110;"
    extra_hooks++
    next
}
ft4_51110 && /\/\* 0x80051404: / {
    print "#ifdef HERC_LEGACY_PACKETS"
    print
    print "#else"
    print "    np_slot_51110 = cpu->gpr[4];"
    print "#endif"
    extra_hooks++
    next
}
ft4_51110 && /\/\* 0x80051410: / {
    print "#ifdef HERC_LEGACY_PACKETS"
    print
    print "#endif"
    extra_hooks++
    next
}
ft4_51110 && /^block_80051488:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _p = cpu->gpr[17];"
    print "        n64_mem_write_u8(_p + 3, 9);"
    print "        if (!herc_native_add_prim(np_slot_51110, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(np_slot_51110);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x09000000u);"
    print "            n64_mem_write_u32(np_slot_51110, _p & 0x00FFFFFFu);"
    print "        }"
    print "    }"
    print "#endif"
    extra_hooks++
    next
}

# --- 80052E74: FT4 producer, slot r15, pkt r13
/^void ov_00038350_218E8799_23889D4C_func_80052E74\([^;]*$/ { ft4_52E74 = 1 }
ft4_52E74 && /\/\* 0x8005311C: / {
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _p = cpu->gpr[13], _slot = cpu->gpr[15];"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x09000000u);"
    print "            n64_mem_write_u32(_slot, _p & 0x00FFFFFFu);"
    print "        }"
    print "    }"
    print "    goto block_80053138_after_ft4;"
    print "#endif"
    extra_hooks++
}
ft4_52E74 && /\/\* 0x80053138: / {
    print "block_80053138_after_ft4:"
    extra_hooks++
}

# --- 800531B8: FT4 producer, slot r19, pkt r13 (clut r21 written right after link)
/^void ov_00038350_218E8799_23889D4C_func_800531B8\([^;]*$/ { ft4_531B8 = 1 }
ft4_531B8 && /\/\* 0x800534E4: / {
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
    print "    goto block_80053508_after_ft4;"
    print "#endif"
    extra_hooks++
}
ft4_531B8 && /\/\* 0x80053508: / {
    print "block_80053508_after_ft4:"
    extra_hooks++
}

# --- 80053594: FT4 producer, slot r15, pkt r11
/^void ov_00038350_218E8799_23889D4C_func_80053594\([^;]*$/ { ft4_53594 = 1 }
ft4_53594 && /\/\* 0x80053818: / {
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    cpu->gpr[16] = cpu->gpr[16] + 1;"
    print "    {"
    print "        uint32_t _p = cpu->gpr[11], _slot = cpu->gpr[15];"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x09000000u);"
    print "            n64_mem_write_u32(_slot, _p & 0x00FFFFFFu);"
    print "        }"
    print "    }"
    print "    goto block_80053838_after_ft4;"
    print "#endif"
    extra_hooks++
}
ft4_53594 && /\/\* 0x80053838: / {
    print "block_80053838_after_ft4:"
    extra_hooks++
}

# --- 800538C0: FT4 producer, slot r19, pkt r13
/^void ov_00038350_218E8799_23889D4C_func_800538C0\([^;]*$/ { ft4_538C0 = 1 }
ft4_538C0 && /\/\* 0x80053C70: / {
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    cpu->gpr[16] = cpu->gpr[16] + 1;"
    print "    {"
    print "        uint32_t _p = cpu->gpr[13], _slot = cpu->gpr[19];"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x09000000u);"
    print "            n64_mem_write_u32(_slot, _p & 0x00FFFFFFu);"
    print "        }"
    print "    }"
    print "    goto block_80053C90_after_ft4;"
    print "#endif"
    extra_hooks++
}
ft4_538C0 && /\/\* 0x80053C90: / {
    print "block_80053C90_after_ft4:"
    extra_hooks++
}

/^void ov_00038350_218E8799_23889D4C_func_80059038\([^;]*$/ {
    ft4 = 1
}
ft4 && /^\{/ {
    print
    print "    uint32_t np_xy[4] = {0}; uint16_t np_uv[4] = {0}; uint32_t np_col = 0; uint16_t np_tpage = 0, np_clut = 0;"
    print "    (void)np_xy; (void)np_uv; (void)np_col; (void)np_tpage; (void)np_clut;"
    ft4_decl++
    next
}
ft4 && match($0, /\/\* 0x80059[0-9A-F]+: 0x/) {
    pc = substr($0, RSTART + 5, 8)
    if (pc in sdst) {
        if (!/n64_mem_write_u/ || index($0, "(" sdst[pc]) == 0) {
            print "title-prims: unexpected store at 0x" pc > "/dev/stderr"
            exit 1
        }
        value = $0
        sub(/^[^,]*, /, "", value)
        sub(/\);[[:space:]]*(\/\*.*)?$/, "", value)
        print "#ifdef HERC_LEGACY_PACKETS"
        print
        print "#else"
        if (scap[pc] ~ /^EMIT4 /) {
            print "    herc_native_ft4_emit(" substr(scap[pc], 7) ", np_col, np_xy, np_uv, np_clut, np_tpage);"
        } else if (scap[pc] != "") {
            print "    " scap[pc] " = " value ";"
        }
        print "#endif"
        sseen[pc]++
        next
    }
}

/^\}/ { move_52200 = 0; ft4 = 0; ft4_51110 = 0; ft4_52E74 = 0; ft4_531B8 = 0; ft4_53594 = 0; ft4_538C0 = 0 }
{ print }

END {
    if (move_hooks != 2) { print "title-prims: unexpected move_hooks " move_hooks > "/dev/stderr"; exit 1 }
    if (ft4_decl != 1) { print "title-prims: unexpected ft4_decl " ft4_decl > "/dev/stderr"; exit 1 }
    if (extra_hooks != 12) { print "title-prims: unexpected extra_hooks " extra_hooks > "/dev/stderr"; exit 1 }
    for (pc in sdst) if (sseen[pc] != 1) { print "title-prims: store 0x" pc " not found" > "/dev/stderr"; exit 1 }
}
