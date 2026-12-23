# Overlay inline addPrim hooks for DR_MODE/DR_TPAGE packets linked directly
# into the ordering table without calling AddPrim().
# Usage: awk -v overlay=overlays_ov2 -f tools/ov-prims.awk FILE
BEGIN {
    if (overlay != "overlays_ov2" && overlay != "overlays_ov6" && overlay != "overlays_ov8")
        passthrough = 1
}

passthrough { print; next }

/^#include "n64_rt\.h"/ && !included {
    print
    print "#include \"herc_native_mesh.h\""
    included = 1
    next
}

overlay == "overlays_ov2" && /^void ov_[0-9A-F_]+_func_80068554\([^;]*$/ { target = "ov2_80068554" }
overlay == "overlays_ov6" && /^void ov_[0-9A-F_]+_func_80074CE0\([^;]*$/ { target = "ov6_80074CE0" }
overlay == "overlays_ov8" && /^void ov_[0-9A-F_]+_func_80068644\([^;]*$/ { target = "ov8_80068644" }

target == "ov2_80068554" && /^block_80068834:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _buf = n64_mem_read_u32(0x800683C0u);"
    print "        if (!herc_native_add_prim(_buf + 140, _buf + 112)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 140), _t = n64_mem_read_u32(_buf + 112);"
    print "            n64_mem_write_u32(_buf + 112, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 140, (_h & 0xFF000000u) | ((_buf + 112) & 0x00FFFFFFu));"
    print "        }"
    print "        if (!herc_native_add_prim(_buf + 144, _buf + 124)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 144), _t = n64_mem_read_u32(_buf + 124);"
    print "            n64_mem_write_u32(_buf + 124, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 144, (_h & 0xFF000000u) | ((_buf + 124) & 0x00FFFFFFu));"
    print "        }"
    print "        cpu->gpr[4] = _buf;"
    print "    }"
    print "    goto block_800688A8_after_mode;"
    print "#endif"
    hooks++
    next
}
target == "ov2_80068554" && /\/\* 0x800688A8: / {
    print "block_800688A8_after_mode:"
    hooks++
}

target == "ov6_80074CE0" && /^block_80074CF8:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _buf = n64_mem_read_u32(0x80074940u);"
    print "        if (!herc_native_add_prim(_buf + 140, _buf + 112)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 140), _t = n64_mem_read_u32(_buf + 112);"
    print "            n64_mem_write_u32(_buf + 112, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 140, (_h & 0xFF000000u) | ((_buf + 112) & 0x00FFFFFFu));"
    print "        }"
    print "        cpu->gpr[5] = _buf;"
    print "    }"
    print "    goto block_80074D38_after_mode;"
    print "#endif"
    hooks++
    next
}
target == "ov6_80074CE0" && /\/\* 0x80074D38: / {
    print "block_80074D38_after_mode:"
    hooks++
}

target == "ov8_80068644" && /^block_8006871C:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _buf = n64_mem_read_u32(0x800683C0u);"
    print "        if (!herc_native_add_prim(_buf + 140, _buf + 112)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 140), _t = n64_mem_read_u32(_buf + 112);"
    print "            n64_mem_write_u32(_buf + 112, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 140, (_h & 0xFF000000u) | ((_buf + 112) & 0x00FFFFFFu));"
    print "        }"
    print "        if (!herc_native_add_prim(_buf + 144, _buf + 124)) {"
    print "            uint32_t _h = n64_mem_read_u32(_buf + 144), _t = n64_mem_read_u32(_buf + 124);"
    print "            n64_mem_write_u32(_buf + 124, (_t & 0xFF000000u) | (_h & 0x00FFFFFFu));"
    print "            n64_mem_write_u32(_buf + 144, (_h & 0xFF000000u) | ((_buf + 124) & 0x00FFFFFFu));"
    print "        }"
    print "        cpu->gpr[4] = _buf;"
    print "    }"
    print "    goto block_80068790_after_mode;"
    print "#endif"
    hooks++
    next
}
target == "ov8_80068644" && /\/\* 0x80068790: / {
    print "block_80068790_after_mode:"
    hooks++
}

/^\}/ { target = "" }
{ print }

END {
    if (!passthrough && hooks != 2) {
        print "ov-prims: unexpected hooks " hooks " for " overlay > "/dev/stderr"
        exit 1
    }
}
