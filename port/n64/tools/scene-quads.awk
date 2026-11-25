# Project the meshes made of three texture vertices and a closing vertex.
# Diagnostic builds can compare the results while preserving the legacy output.
function pc(value) { return sprintf("%08X", value) }

function quad(owner, base, a, b, c, d, off, end, i, at) {
    functions[pc(owner)] = 1
    a = "cpu->gpr[" a "]"
    b = "cpu->gpr[" b "]"
    c = "cpu->gpr[" c "]"
    d = "cpu->gpr[" d "]"
    begin[pc(base)] = "    herc_load_object_camera(&camera);\n" \
                    "    points[0] = herc_project_object_point(&camera, " a ");\n" \
                    "    points[1] = herc_project_object_point(&camera, " b ");\n" \
                    "    points[2] = herc_project_object_point(&camera, " c ");\n" \
                    "    have_triangle = true;"
    for (i = 0; i < 3; i++) {
        at = pc(base + off + i * 4)
        stores[at] = i
    }
    begin[pc(base + off + 24)] = "    herc_load_object_camera(&camera);\n" \
                               "    points[3] = herc_project_object_point(&camera, " d ");\n" \
                               "    have_fourth = true;"
    at = pc(base + end)
    stores[at] = 3
}
BEGIN {
    if (overlay == "overlays_title") {
        quad(0x800582C8, 0x80058508, 29, 2, 24, 24, 84, 236)
        quad(0x8005863C, 0x800588A8, 2, 22, 14, 14, 88, 248)
    } else if (overlay == "overlays_engine3") {
        quad(0x80040E38, 0x80041084, 29, 2, 24, 24, 84, 236)
        quad(0x800411B8, 0x80041430, 2, 22, 14, 14, 88, 248)
    } else {
        exit 1
    }
}
/^void ov_[0-9A-F_]+_func_[0-9A-F]+\([^;]*$/ {
    match($0, /_func_[0-9A-F]+/)
    scope = (substr($0, RSTART + 6, 8) in functions)
}
scope && /^\{/ {
    print
    print "#ifdef HERC_SCENE_QUADS_AUDIT"
    print "    ObjectCamera camera;"
    print "    uint32_t points[4] = {0};"
    print "    bool have_triangle = false, have_fourth = false;"
    print "#endif"
    declarations++
    next
}
scope && match($0, /\/\* 0x800[45][0-9A-F]+: 0x/) {
    at = substr($0, RSTART + 5, 8)
    if (at in begin && /n64_gte_/) {
        print "#ifdef HERC_SCENE_QUADS_AUDIT"
        print begin[at]
        print "#endif"
        seen[at]++
    } else if (at in stores && /n64_gte_read_data/) {
        vertex = stores[at]
        register = vertex == 3 ? 14 : 12 + vertex
        ready = vertex == 3 ? "have_fourth" : "have_triangle"
        print "#ifdef HERC_SCENE_QUADS_AUDIT"
        print "    if (" ready ") herc_scene_quad_audit(points[" vertex "], n64_gte_read_data(" register "));"
        print "#endif"
        seen[at]++
    }
}
{ print }
/^\}/ { scope = 0 }
END {
    for (at in begin) if (seen[at] != 1) bad = 1
    for (at in stores) if (seen[at] != 1) bad = 1
    if (bad || declarations != 2) {
        print "scene-quads: projection instructions changed in " overlay > "/dev/stderr"
        exit 1
    }
}
