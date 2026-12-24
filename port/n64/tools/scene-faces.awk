# Calculate the signed screen-space area for the title and engine3 mesh builders.
# Existing vertex stores still consume the three coordinates from the projection
# interface until those builders are migrated as a whole.
BEGIN {
    if (overlay == "overlays_title") {
        area["8005131C"] = area["8005135C"] = 1
        stores["80051320"] = stores["80051370"] = 1
    } else if (overlay == "overlays_engine3") {
        area["8003984C"] = area["8003988C"] = 1
        area["800429D4"] = area["80042B88"] = 1
        stores["80039850"] = stores["800398A0"] = 1
        stores["800429EC"] = stores["80042B90"] = 1
    } else {
        exit 1
    }
}
!included && /^#include "n64_rt.h"[[:space:]]*$/ {
    print
    print "#include \"herc_native_mesh.h\""
    included++
    next
}
match($0, /\/\* 0x800[345][0-9A-F]+: 0x/) {
    pc = substr($0, RSTART + 5, 8)
    if (pc in area && /n64_gte_nclip\(\)/) {
        removed[pc]++
        next
    }
    if (pc in stores && /n64_gte_read_data\(24\)/) {
        sub(/n64_gte_read_data\(24\)/, "herc_screen_face_area(n64_gte_read_data(12), n64_gte_read_data(13), n64_gte_read_data(14))")
        replaced[pc]++
    }
}
{ print }
END {
    if (included != 1) bad = 1
    for (pc in area) if (removed[pc] != 1) bad = 1
    for (pc in stores) if (replaced[pc] != 1) bad = 1
    if (bad) {
        print "scene-faces: unexpected source layout for " overlay > "/dev/stderr"
        exit 1
    }
}

