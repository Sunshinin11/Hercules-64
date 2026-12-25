# Replace face tests and shaded-mesh projection. Match guest PC
# comments within the original function, so regenerated source stays intact.
BEGIN {
    if (no_cull == "") no_cull = 0
    patch["80045CA0"] = "    triangle_xy[0] = cpu->gpr[3];\n    triangle_xy[1] = cpu->gpr[4];\n    triangle_xy[2] = cpu->gpr[2];"
    patch["80045CA4"] = ""
    patch["80045CA8"] = ""
    patch["80045CB4"] = "    n64_mem_write_u32(cpu->gpr[29] + 16, herc_screen_face_area(triangle_xy[0], triangle_xy[1], triangle_xy[2]));"
    patch["80045CCC"] = ""
    patch["80045D08"] = "    if (herc_native_mesh_ft4(triangle_xy[0], triangle_xy[1], triangle_xy[2], cpu->gpr[3], cpu->gpr[5], cpu->gpr[8], cpu->gpr[9], cpu->gpr[12], cpu->gpr[13], cpu->gpr[14], cpu->gpr[15])) goto block_80045DB4;\n    n64_mem_write_u32(cpu->gpr[8] + 8, triangle_xy[0]);"
    patch["80045D0C"] = "    n64_mem_write_u32(cpu->gpr[8] + 16, triangle_xy[1]);"
    patch["80045D10"] = "    n64_mem_write_u32(cpu->gpr[8] + 24, triangle_xy[2]);"

    patch["80045E10"] = ""
    patch["80045E14"] = ""
    patch["80045E18"] = ""
    patch["80045E24"] = "    n64_mem_write_u32(cpu->gpr[29] + 20, herc_screen_face_area(cpu->gpr[21], cpu->gpr[24], cpu->gpr[25]));"
    patch["80045E38"] = ""
    patch["80045E74"] = "    if (herc_native_mesh_gt4(cpu->gpr[21], cpu->gpr[24], cpu->gpr[25], cpu->gpr[4], cpu->gpr[5], cpu->gpr[6], cpu->gpr[8], cpu->gpr[9], cpu->gpr[10], cpu->gpr[12], cpu->gpr[13], cpu->gpr[14], cpu->gpr[15])) goto block_80045F58;\n    n64_mem_write_u32(cpu->gpr[8] + 8, cpu->gpr[21]);"
    patch["80045E78"] = "    n64_mem_write_u32(cpu->gpr[8] + 20, cpu->gpr[24]);"
    patch["80045E7C"] = "    n64_mem_write_u32(cpu->gpr[8] + 32, cpu->gpr[25]);"

    # The color lookup uses the unpacked X and Y from the original vertex.
    # Store projected XY directly into its output slot before the lookup.
    patch["80046D10"] = ""
    patch["80046D18"] = ""
    patch["80046D24"] = ""
    patch["80046D28"] = ""
    patch["80046D2C"] = ""
    patch["80046D38"] = "    n64_mem_write_u32(cpu->gpr[9], herc_project_object_vertex(&camera, (int16_t)(cpu->gpr[3] + cpu->gpr[13]), (int16_t)(cpu->gpr[4] + cpu->gpr[14]), (int16_t)cpu->gpr[2]));"
    patch["80046DB8"] = ""

    patch["80046DF8"] = ""
    patch["80046E00"] = ""
    patch["80046E0C"] = ""
    patch["80046E10"] = ""
    patch["80046E14"] = ""
    patch["80046E20"] = "    n64_mem_write_u32(cpu->gpr[9], herc_project_object_vertex(&camera, (int16_t)(cpu->gpr[13] + 64 - cpu->gpr[3]), (int16_t)(cpu->gpr[8] + cpu->gpr[14]), (int16_t)cpu->gpr[2]));"
    patch["80046EC4"] = ""

    # Object culling consumes camera-space coordinates as well as screen XY.
    patch["80046184"] = ""
    patch["80046188"] = ""
    patch["80046194"] = "    herc_project_object_origin(cpu, true);"
    patch["80046198"] = ""
    patch["8004619C"] = ""
    patch["800461A0"] = ""
    patch["800461A4"] = ""
    patch["800461A8"] = ""
    patch["800461AC"] = ""
    patch["800461B0"] = ""
    patch["800461EC"] = ""
    patch["800461F0"] = ""
    patch["800461F4"] = ""

    patch["80046244"] = ""
    patch["80046248"] = ""
    patch["80046254"] = "    herc_project_object_origin(cpu, false);"
    patch["80046258"] = ""
    patch["800462A4"] = ""
    patch["800462A8"] = ""
    patch["800462AC"] = ""
}
!includes && /^#include "n64_rt.h"[[:space:]]*$/ {
    print
    print "#include \"herc_native_mesh.h\""
    print "extern void herc_native_80046318(CPUState*);"
    print "extern void herc_native_800463F8(CPUState*);"
    if (!no_cull)
        print "extern void herc_native_80045FA4(CPUState*);"
    includes++
    next
}
/\{ 0x80045FA4u, ov_[0-9A-F_]+_func_80045FA4/ {
    if (!no_cull)
        sub(/ov_[0-9A-F_]+_func_80045FA4/, "herc_native_80045FA4")
    cull_dispatch++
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
/^void ov_[0-9A-F_]+_func_80046C54\([^;]*$/ {
    shaded_mesh = 1
}
shaded_mesh && /^\{/ {
    print
    print "    ObjectCamera camera;"
    print "    herc_load_object_camera(&camera);"
    shaded_declarations++
    next
}
/^void ov_[0-9A-F_]+_func_80045FA4\([^;]*$/ {
    object_culling = 1
}
(mesh || shaded_mesh || object_culling) && match($0, /\/\* 0x8004[56][0-9A-F]+: 0x/) {
    pc = substr($0, RSTART + 5, 8)
    if (pc in patch && /n64_gte_|n64_mem_write_u16/) {
        if (patch[pc] != "")
            print patch[pc]
        seen[pc]++
        next
    }
}
/^\}/ {
    mesh = 0
    shaded_mesh = 0
    object_culling = 0
}
{ print }
END {
    for (pc in patch) {
        if (seen[pc] != 1) {
            print "engine1-native: unexpected instructions at 0x" pc > "/dev/stderr"
            bad = 1
        }
    }
    if (includes != 1 || mesh_projection != 1 || offset_projection != 1 || cull_dispatch != 1) {
        print "engine1-native: unexpected projection dispatch" > "/dev/stderr"
        bad = 1
    }
    if (declarations != 1 || shaded_declarations != 1 || resumes != 4) {
        print "engine1-native: unexpected mesh function or resume targets" > "/dev/stderr"
        bad = 1
    }
    if (bad)
        exit 1
}
