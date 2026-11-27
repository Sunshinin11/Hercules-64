# Point projections shared by the title, engine1 and engine3 run as native C
# (src/native_hot.c). The dispatch table entry is replaced, so the trampoline and the
# direct calls added later by direct_calls.awk both reach the native function.
# Each replaced function is checked by size and by its single RTPS.
function map(addr, name, size) {
    native[addr] = name
    expected[addr] = size
}
BEGIN {
    if (overlay == "overlays_title") {
        map("80051560", "herc_native_point_list_10", 140)
        map("800515F0", "herc_native_index_list_18", 156)
        map("80051B44", "herc_native_object_point", 104)
        map("80051BD4", "herc_native_angle_point", 136)
    } else if (overlay == "overlays_engine1") {
        map("8003A184", "herc_native_point_list_10", 140)
        map("8003A214", "herc_native_index_list_18", 156)
        map("8003A6FC", "herc_native_object_point", 104)
        map("8003A78C", "herc_native_angle_point", 136)
    } else if (overlay == "overlays_engine3") {
        map("80039A90", "herc_native_point_list_08", 140)
        map("80039B20", "herc_native_index_list_10", 156)
        map("8003A008", "herc_native_object_point", 104)
        map("8003A098", "herc_native_angle_point", 136)
    } else {
        exit 1
    }
}
!declared && /^#include "n64_rt.h"[[:space:]]*$/ {
    print
    for (addr in native)
        if (!(native[addr] in emitted)) {
            print "extern void " native[addr] "(CPUState*);"
            emitted[native[addr]] = 1
        }
    declared = 1
    next
}
/^void ov_[0-9A-F_]+_func_[0-9A-F]+\([^;]*$/ {
    match($0, /_func_[0-9A-F]+/)
    current = substr($0, RSTART + 6, 8)
    if (!(current in native)) current = ""
}
current != "" && match($0, /Address: 0x[0-9A-F]+, Size: [0-9]+ bytes/) {
    split(substr($0, RSTART, RLENGTH), f, /[ ,]+/)
    size[current] = f[4]
}
current != "" && /n64_gte_rtps\(\)/ { rtps[current]++ }
current != "" && /n64_gte_(rtpt|nclip|mvmva)\(\)/ { other[current]++ }
/^\}/ { current = "" }
/^[[:space:]]*\{ 0x[0-9A-F]+u, ov_[0-9A-F_]+_func_[0-9A-F]+ \},?/ {
    match($0, /0x[0-9A-F]+u/)
    addr = substr($0, RSTART + 2, 8)
    if (addr in native) {
        sub(/ov_[0-9A-F_]+_func_[0-9A-F]+/, native[addr])
        replaced[addr]++
    }
}
{ print }
END {
    for (addr in native) {
        if (replaced[addr] != 1 || size[addr] != expected[addr] || rtps[addr] != 1 || other[addr]) {
            print "native-points: unexpected function " addr " in " overlay \
                  " (size=" size[addr] " rtps=" rtps[addr] " table=" replaced[addr] ")" > "/dev/stderr"
            bad = 1
        }
    }
    if (!declared) bad = 1
    if (bad) exit 1
}
