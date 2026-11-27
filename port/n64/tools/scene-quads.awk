# Project the meshes made of three texture vertices and a closing vertex on the VR4300.
# The quads producers load three vertices for RTPT and the closing one for RTPS, then
# store the screen coordinates in the packet. The native path computes the same
# fixed-point projection from the camera kept in the GTE control registers and writes
# the coordinates directly, without touching the GTE data registers.
#
# The native path also captures the packet fields and sends the FT4 to the native
# ordering table when the closing vertex is ready; if the pool is full,
# herc_native_ft4_emit writes and links the packet as the original code did.
#
# HERC_SCENE_QUADS_AUDIT keeps the legacy operations and compares each coordinate.
# HERC_GTE_TAINT keeps the legacy operations and reports later reads of the GTE
# results that the native path no longer produces.
function pc(value) { return sprintf("%08X", value) }

# Packet field stores, relative to the first vertex load: offset, destination,
# capture (empty = store dropped).
function field(base, offset, dst, capture) {
    fdst[pc(base + offset)] = dst
    fcap[pc(base + offset)] = capture
}
function packet(base, family) {
    if (family == 1) {
        field(base, -176, "cpu->gpr[11] + -20, ", "np_uv[0]")
        field(base, -116, "cpu->gpr[11] + -12, ", "np_uv[1]")
        field(base, -112, "cpu->gpr[11] + -4, ", "np_uv[2]")
        field(base, -104, "cpu->gpr[11] + 4, ", "np_uv[3]")
        field(base, 68, "cpu->gpr[11] + -28, ", "np_col")
        field(base, 76, "cpu->gpr[11] + -29, ", "")
        field(base, 80, "cpu->gpr[11] + -10, ", "np_tpage")
        field(base, 148, "cpu->gpr[12], ", "")
        field(base, 168, "cpu->gpr[14], ", "")
        field(base, 172, "cpu->gpr[11] + -18, ", "np_clut")
        emit_args[pc(base)] = "cpu->gpr[12], cpu->gpr[14]"
    } else {
        field(base, -184, "cpu->gpr[10] + -20, ", "np_uv[0]")
        field(base, -124, "cpu->gpr[10] + -12, ", "np_uv[1]")
        field(base, -120, "cpu->gpr[10] + -4, ", "np_uv[2]")
        field(base, -112, "cpu->gpr[10] + 4, ", "np_uv[3]")
        field(base, 72, "cpu->gpr[10] + -29, ", "")
        field(base, 80, "cpu->gpr[10] + -28, ", "np_col")
        field(base, 84, "cpu->gpr[10] + -10, ", "np_tpage")
        field(base, 152, "cpu->gpr[11], ", "")
        field(base, 172, "cpu->gpr[18], ", "")
        field(base, 184, "cpu->gpr[10] + -18, ", "np_clut")
        emit_args[pc(base)] = "cpu->gpr[11], cpu->gpr[18]"
    }
}

function quad(owner, base, a, b, c, d, off, end, family, i, at) {
    packet(base, family)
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
    emit_at[at] = emit_args[pc(base)]
}
BEGIN {
    LEGACY = "#if defined(HERC_SCENE_QUADS_AUDIT) || defined(HERC_GTE_TAINT)"
    # Comparison builds keep the PS1 packets with the native projection.
    PACKETS = "#ifdef HERC_LEGACY_PACKETS"
    if (overlay == "overlays_title") {
        quad(0x800582C8, 0x80058508, 29, 2, 24, 24, 84, 236, 1)
        quad(0x8005863C, 0x800588A8, 2, 22, 14, 14, 88, 248, 2)
    } else if (overlay == "overlays_engine3") {
        quad(0x80040E38, 0x80041084, 29, 2, 24, 24, 84, 236, 1)
        quad(0x800411B8, 0x80041430, 2, 22, 14, 14, 88, 248, 2)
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
    print "    uint32_t np_xy[4] = {0}; uint16_t np_uv[4] = {0}; uint32_t np_col = 0; uint16_t np_tpage = 0, np_clut = 0;"
    print "    (void)np_xy; (void)np_uv; (void)np_col; (void)np_tpage; (void)np_clut;"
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
        legacy_native = $0
        sub("n64_gte_read_data\\(" register "\\)", "points[" vertex "]", legacy_native)
        native = "    np_xy[" vertex "] = points[" vertex "];"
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
        print PACKETS
        print legacy_native
        print "#else"
        print native
        print "#endif"
        if (vertex == 3) {
            print "#ifndef HERC_LEGACY_PACKETS"
            print "    herc_native_ft4_emit(" emit_at[at] ", np_col, np_xy, np_uv, np_clut, np_tpage);"
            print "#endif"
            print "    herc_scene_quad_commit(points[1], points[2], points[3]);"
        }
        print "#endif"
        seen[at]++
        next
    }
    if (at in fdst) {
        if (!/n64_mem_write_u/ || index($0, "(" fdst[at]) == 0) {
            print "scene-quads: unexpected packet store at " at " in " overlay > "/dev/stderr"
            exit 1
        }
        value = $0
        sub(/^[^,]*, /, "", value)
        sub(/\);[[:space:]]*(\/\*.*)?$/, "", value)
        print LEGACY
        print
        print "#else"
        print PACKETS
        print
        print "#endif"
        if (fcap[at] != "") print "    " fcap[at] " = " value ";"
        print "#endif"
        fseen[at]++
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
    for (at in fdst) if (fseen[at] != 1) { bad = 1; print "scene-quads: packet store " at " not found" > "/dev/stderr" }
    if (bad || declarations != 2 || ops_t != 2 || ops_s != 2 || loads != 16) {
        print "scene-quads: projection instructions changed in " overlay \
              " (rtpt=" ops_t " rtps=" ops_s " loads=" loads ")" > "/dev/stderr"
        exit 1
    }
}
