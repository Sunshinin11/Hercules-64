# Connect the title's movie table to cartridge assets after its eligibility checks.
!included && /^#include "n64_rt.h"[[:space:]]*$/ {
    print
    print "#include \"herc_movies.h\""
    included++
    next
}
/^void ov_[0-9A-F_]+_func_80059444\([^;]*$/ { movie = 1 }
movie && /\/\* 0x800594B8: 0x00629021 \*\// {
    print
    print "    {"
    print "        uint32_t movie_entry = n64_mem_read_u32(cpu->gpr[18]);"
    print "        int result = herc_play_movie(n64_mem_read_u32(movie_entry), cpu->gpr[21]);"
    print "        if (result >= 0) {"
    print "            cpu->gpr[2] = (uint32_t)result;"
    print "            goto block_800599E8;"
    print "        }"
    print "    }"
    patched++
    next
}
/^\}/ { movie = 0 }
{ print }
END {
    if (included != 1 || patched != 1) {
        print "title-movies: unexpected source layout" > "/dev/stderr"
        exit 1
    }
}
