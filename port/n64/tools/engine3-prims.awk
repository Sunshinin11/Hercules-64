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
}
/^void ov_[0-9A-F_]+_func_80042730\([^;]*$/ { mesh = 1 }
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
/^\}/ { mesh = 0 }
{ print }
END {
    for (pc in hook) if (seen[pc] != 1) { print "engine3-prims: hook 0x" pc " not found" > "/dev/stderr"; exit 1 }
}
