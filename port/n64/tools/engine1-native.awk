# Replace the two face tests in engine1's mesh builder. Match guest PC
# comments within the original function, so regenerated source stays intact.
BEGIN {
    patch["80045CA0"] = "    triangle_xy[0] = cpu->gpr[3];\n    triangle_xy[1] = cpu->gpr[4];\n    triangle_xy[2] = cpu->gpr[2];"
    patch["80045CA4"] = ""
    patch["80045CA8"] = ""
    patch["80045CB4"] = "    n64_mem_write_u32(cpu->gpr[29] + 16, herc_screen_face_area(triangle_xy[0], triangle_xy[1], triangle_xy[2]));"
    patch["80045CCC"] = ""
    patch["80045D08"] = "    n64_mem_write_u32(cpu->gpr[8] + 8, triangle_xy[0]);"
    patch["80045D0C"] = "    n64_mem_write_u32(cpu->gpr[8] + 16, triangle_xy[1]);"
    patch["80045D10"] = "    n64_mem_write_u32(cpu->gpr[8] + 24, triangle_xy[2]);"

    patch["80045E10"] = ""
    patch["80045E14"] = ""
    patch["80045E18"] = ""
    patch["80045E24"] = "    n64_mem_write_u32(cpu->gpr[29] + 20, herc_screen_face_area(cpu->gpr[21], cpu->gpr[24], cpu->gpr[25]));"
    patch["80045E38"] = ""
    patch["80045E74"] = "    n64_mem_write_u32(cpu->gpr[8] + 8, cpu->gpr[21]);"
    patch["80045E78"] = "    n64_mem_write_u32(cpu->gpr[8] + 20, cpu->gpr[24]);"
    patch["80045E7C"] = "    n64_mem_write_u32(cpu->gpr[8] + 32, cpu->gpr[25]);"
}
!includes && /^#include "n64_rt.h"[[:space:]]*$/ {
    print
    print "#include \"herc_native_mesh.h\""
    print "extern void herc_native_80046318(CPUState*);"
    print "extern void herc_native_800463F8(CPUState*);"
    includes++
    next
}
/\{ 0x80046318u, ov_[0-9A-F_]+_func_80046318/ {
    sub(/ov_[0-9A-F_]+_func_80046318/, "herc_native_80046318")
    mesh_projection++
}
/\{ 0x800463F8u, ov_[0-9A-F_]+_func_800463F8/ {
    sub(/ov_[0-9A-F_]+_func_800463F8/, "herc_native_800463F8")
    offset_projection++
}
/^void ov_[0-9A-F_]+_func_800459D4\([^;]*$/ {
    mesh = 1
}
mesh && /^\{/ {
    print
    print "    uint32_t triangle_xy[3];"
    declarations++
    next
}
mesh && /case 0x80045(CE0|CF0|CF8|D08)u: goto/ {
    sub(/: goto/, ": herc_resume_triangle(cpu, triangle_xy); goto")
    resumes++
}
mesh && match($0, /\/\* 0x80045[0-9A-F]+: 0x/) {
    pc = substr($0, RSTART + 5, 8)
    if (pc in patch && / n64_gte_|n64_gte_read_data/) {
        if (patch[pc] != "")
            print patch[pc]
        seen[pc]++
        next
    }
}
mesh && /^\}/ {
    mesh = 0
}
{ print }
END {
    for (pc in patch) {
        if (seen[pc] != 1) {
            print "engine1-native: unexpected instructions at 0x" pc > "/dev/stderr"
            bad = 1
        }
    }
    if (includes != 1 || mesh_projection != 1 || offset_projection != 1) {
        print "engine1-native: unexpected projection dispatch" > "/dev/stderr"
        bad = 1
    }
    if (declarations != 1 || resumes != 4) {
        print "engine1-native: unexpected mesh function or resume targets" > "/dev/stderr"
        bad = 1
    }
    if (bad)
        exit 1
}
