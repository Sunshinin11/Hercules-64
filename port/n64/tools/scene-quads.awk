# Project the meshes made of three texture vertices and a closing vertex on the VR4300.
# The quads producers load three vertices for RTPT and the closing one for RTPS, then
# store the screen coordinates in the packet. The native path computes the same
# fixed-point projection from the camera kept in the GTE control registers and writes
# the coordinates directly, without touching the GTE data registers.
#
# HERC_SCENE_QUADS_AUDIT keeps the legacy operations and compares each coordinate.
# HERC_GTE_TAINT keeps the legacy operations and reports later reads of the GTE
# results that the native path no longer produces.
function pc(value) { return sprintf("%08X", value) }

function quad(owner, base, a, b, c, d, off, end, i, at) {
    functions[pc(owner)] = 1
    a = "cpu->gpr[" a "]"
    b = "cpu->gpr[" b "]"
    c = "cpu->gpr[" c "]"
    d = "cpu->gpr[" d "]"
    begin[pc(base)] = "    points[0] = herc_project_scene_point(" a ");\n" \
                    "    points[1] = herc_project_scene_point(" b ");\n" \
                    "    points[2] = herc_project_scene_point(" c ");"
    for (i = 0; i < 3; i++) {
        at = pc(base + off + i * 4)
        stores[at] = i
    }
    begin[pc(base + off + 24)] = "    points[3] = herc_project_scene_point(" d ");"
    at = pc(base + end)
    stores[at] = 3
}
BEGIN {
    LEGACY = "#if defined(HERC_SCENE_QUADS_AUDIT) || defined(HERC_GTE_TAINT)"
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
    print "    uint32_t points[4] = {0};"
    print "    (void)points;"
    declarations++
    next
}
scope && match($0, /\/\* 0x800[45][0-9A-F]+: 0x/) {
    at = substr($0, RSTART + 5, 8)
    if (at in begin) {
        if (!/n64_gte_write_data/) {
            print "scene-quads: expected a vertex load at " at > "/dev/stderr"
            exit 1
        }
        print begin[at]
        seen[at]++
    }
    if (/n64_gte_write_data\(|n64_gte_rtp[st]\(\)/) {
        print LEGACY
        print
        print "#endif"
        if (/n64_gte_rtpt/) ops_t++
        else if (/n64_gte_rtps/) ops_s++
        else loads++
        next
    }
    if (at in stores && /n64_gte_read_data/) {
        vertex = stores[at]
        register = vertex == 3 ? 14 : 12 + vertex
        if (index($0, "n64_gte_read_data(" register ")") == 0) {
            print "scene-quads: unexpected register at " at > "/dev/stderr"
            exit 1
        }
        legacy = $0
        native = $0
        sub("n64_gte_read_data\\(" register "\\)", "points[" vertex "]", native)
        print LEGACY
        print "#ifdef HERC_SCENE_QUADS_AUDIT"
        print "    herc_scene_quad_audit(points[" vertex "], n64_gte_read_data(" register "));"
        print "#endif"
        print legacy
        if (vertex == 3) {
            print "#ifdef HERC_GTE_TAINT"
            print "    herc_gte_taint_mark();"
            print "#endif"
        }
        print "#else"
        print native
        if (vertex == 3)
            print "    herc_scene_quad_commit(points[1], points[2], points[3]);"
        print "#endif"
        seen[at]++
        next
    }
    if (/n64_gte_(nclip|mvmva|unknown|rtp)/) {
        print "scene-quads: unhandled GTE operation at " at > "/dev/stderr"
        exit 1
    }
}
{ print }
/^\}/ { scope = 0 }
END {
    for (at in begin) if (seen[at] != 1) bad = 1
    for (at in stores) if (seen[at] != 1) bad = 1
    if (bad || declarations != 2 || ops_t != 2 || ops_s != 2 || loads != 16) {
        print "scene-quads: projection instructions changed in " overlay \
              " (rtpt=" ops_t " rtps=" ops_s " loads=" loads ")" > "/dev/stderr"
        exit 1
    }
}
