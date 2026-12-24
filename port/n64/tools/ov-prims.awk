# Overlay inline addPrim hooks for DR_MODE/DR_TPAGE/SPRT/POLY_FT4 packets
# linked directly into the ordering table without calling AddPrim().
# Usage: awk -v overlay=overlays_ov2 -f tools/ov-prims.awk FILE
BEGIN {
    if (overlay != "overlays_ov2" && overlay != "overlays_ov6" &&
        overlay != "overlays_ov8" && overlay != "overlays_ov9")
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
overlay == "overlays_ov2" && /^void ov_[0-9A-F_]+_func_800688D8\([^;]*$/ { target = "ov2_800688D8" }
overlay == "overlays_ov2" && /^void ov_[0-9A-F_]+_func_8006898C\([^;]*$/ { target = "ov2_8006898C" }
overlay == "overlays_ov6" && /^void ov_[0-9A-F_]+_func_80074CE0\([^;]*$/ { target = "ov6_80074CE0" }
overlay == "overlays_ov6" && /^void ov_[0-9A-F_]+_func_80074D48\([^;]*$/ { target = "ov6_80074D48" }
overlay == "overlays_ov8" && /^void ov_[0-9A-F_]+_func_80068644\([^;]*$/ { target = "ov8_80068644" }
overlay == "overlays_ov8" && /^void ov_[0-9A-F_]+_func_800687B0\([^;]*$/ { target = "ov8_800687B0" }
overlay == "overlays_ov9" && /^void ov_[0-9A-F_]+_func_800753A8\([^;]*$/ { target = "ov9_800753A8" }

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

# ov2 800688D8: SPRT (0x64, len 4) linked to buf + 140 + (r17 << 2)
target == "ov2_800688D8" && /^block_80068934:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _slot = n64_mem_read_u32(0x800683C0u) + (cpu->gpr[17] << 2) + 140;"
    print "        uint32_t _p = cpu->gpr[16];"
    print "        n64_mem_write_u8(_p + 3, 4);"
    print "        n64_mem_write_u8(_p + 7, 0x64);"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x04000000u);"
    print "            n64_mem_write_u32(_slot, _p & 0x00FFFFFFu);"
    print "        }"
    print "        cpu->gpr[16] = _p + 20;"
    print "        n64_mem_write_u32(0x8006831Cu, cpu->gpr[16]);"
    print "    }"
    print "    goto block_80068974_after_sprt;"
    print "#endif"
    hooks++
    next
}
target == "ov2_800688D8" && /\/\* 0x80068974: / {
    print "block_80068974_after_sprt:"
    hooks++
}

# ov2 8006898C: POLY_FT4 (0x2c, len 9) linked to buf + 148
target == "ov2_8006898C" && /^block_80068B08:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _slot = n64_mem_read_u32(0x800683C0u) + 148;"
    print "        uint32_t _p = cpu->gpr[16];"
    print "        n64_mem_write_u8(_p + 3, 9);"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x09000000u);"
    print "            n64_mem_write_u32(_slot, _p & 0x00FFFFFFu);"
    print "        }"
    print "        cpu->gpr[16] = _p + 40;"
    print "        n64_mem_write_u32(0x8006831Cu, cpu->gpr[16]);"
    print "    }"
    print "    goto block_80068B3C_after_ft4;"
    print "#endif"
    hooks++
    next
}
target == "ov2_8006898C" && /\/\* 0x80068B3C: / {
    print "block_80068B3C_after_ft4:"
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

target == "ov6_80074D48" && /\/\* 0x80074E78: / {
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _slot = cpu->gpr[4] + 140;"
    print "        uint32_t _p = cpu->gpr[6];"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x04000000u);"
    print "            n64_mem_write_u32(_slot, _p & 0x00FFFFFFu);"
    print "        }"
    print "        cpu->gpr[6] = _p + 20;"
    print "        n64_mem_write_u32(0x800748ACu, cpu->gpr[6]);"
    print "    }"
    print "    goto block_80074EA4;"
    print "#endif"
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

target == "ov8_800687B0" && /^block_8006880C:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _slot = n64_mem_read_u32(0x800683C0u) + (cpu->gpr[17] << 2) + 140;"
    print "        uint32_t _p = cpu->gpr[16];"
    print "        n64_mem_write_u8(_p + 3, 4);"
    print "        n64_mem_write_u8(_p + 7, 0x64);"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x04000000u);"
    print "            n64_mem_write_u32(_slot, _p & 0x00FFFFFFu);"
    print "        }"
    print "        cpu->gpr[16] = _p + 20;"
    print "        n64_mem_write_u32(0x8006831Cu, cpu->gpr[16]);"
    print "    }"
    print "    goto block_8006884C_after_sprt;"
    print "#endif"
    hooks++
    next
}
target == "ov8_800687B0" && /\/\* 0x8006884C: / {
    print "block_8006884C_after_sprt:"
    hooks++
}

target == "ov9_800753A8" && /^block_80075404:/ {
    print
    print "#ifndef HERC_LEGACY_PACKETS"
    print "    {"
    print "        uint32_t _slot = n64_mem_read_u32(0x80074940u) + (cpu->gpr[17] << 2) + 140;"
    print "        uint32_t _p = cpu->gpr[16];"
    print "        n64_mem_write_u8(_p + 3, 4);"
    print "        n64_mem_write_u8(_p + 7, 0x64);"
    print "        if (!herc_native_add_prim(_slot, _p)) {"
    print "            uint32_t _h = n64_mem_read_u32(_slot);"
    print "            n64_mem_write_u32(_p, (_h & 0x00FFFFFFu) | 0x04000000u);"
    print "            n64_mem_write_u32(_slot, _p & 0x00FFFFFFu);"
    print "        }"
    print "        cpu->gpr[16] = _p + 20;"
    print "        n64_mem_write_u32(0x800748ACu, cpu->gpr[16]);"
    print "    }"
    print "    goto block_80075444_after_sprt;"
    print "#endif"
    hooks++
    next
}
target == "ov9_800753A8" && /\/\* 0x80075444: / {
    print "block_80075444_after_sprt:"
    hooks++
}

/^\}/ { target = "" }
{ print }

END {
    if (!passthrough) {
        if (!included) { print "ov-prims: missing n64_rt.h include for " overlay > "/dev/stderr"; exit 1 }
        expect_hooks = (overlay == "overlays_ov2") ? 6 : (overlay == "overlays_ov6") ? 3 : (overlay == "overlays_ov8") ? 4 : 2
        if (hooks != expect_hooks) {
            print "ov-prims: unexpected hooks " hooks " (expected " expect_hooks ") for " overlay > "/dev/stderr"
            exit 1
        }
    }
}
