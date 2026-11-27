# Replace the remaining GTE operations of the title, engine1 and engine3 (RTPS, RTPT,
# NCLIP and MVMVA) with fixed-point code in src/native_hot.c.
#
# RTPS/RTPT: when the vertices are loaded right before the operation, the loads and
# the operation become one call that takes the vertex words directly. Otherwise the
# call reads the vertex registers that earlier loads wrote. Screen points and depths
# stay in the screen and depth FIFOs, as the point loops read them again later. RTPS
# reads of the point and depth in the same block use the returned values.
# NCLIP: the area of the three screen points goes to MAC0.
# MVMVA: the transformed vertex goes to MAC1-3 and IR1-3, which the callers read.
#
# Vertex loads are removed only in functions where every operation has its own
# adjacent loads and nothing else reads the vertex registers.
#
# Usage: awk -f gte-rtps.awk FILE FILE   (two passes over the same file)
function is_header(s) { return s ~ /^void ov_[0-9A-F_]+_func_[0-9A-F]+\(CPUState\* (restrict )?cpu\)$/ }
function preproc(s,   t) {
    if (s ~ /^#if/) {
        t = (s ~ /HERC_SCENE_QUADS_AUDIT|HERC_GTE_TAINT|HERC_EMIT_AUDIT|HERC_NATIVE_OT_CHECK/)
        stack[++depth] = t
        return 1
    }
    if (s ~ /^#else/ && depth) { stack[depth] = !stack[depth]; return 1 }
    if (s ~ /^#endif/ && depth) { depth--; return 1 }
    return 0
}
function operand(s) {
    sub(/^[[:space:]]*n64_gte_write_data\([0-5], /, "", s)
    sub(/\);[[:space:]]*(\/\*.*)?$/, "", s)
    return s
}
function legacy(   i) { for (i = 1; i <= depth; i++) if (stack[i]) return 1; return 0 }
# Find `count` loads of registers 0..count-1, in order, right before line L.
function adjacent(L, count,   p, k) {
    p = L
    for (k = count - 1; k >= 0; k--) {
        p--; while (p > fn_start && nop[p]) p--
        if (wd[p] != k + 1) return 0
        load[L, k] = p
    }
    return 1
}
function finish_function(   i, L, n, all, k) {
    if (!fn_start) return
    all = 1
    for (i = 1; i <= nops; i++) {
        L = opl[i]
        n = (kind[L] == "rtpt") ? 6 : (kind[L] == "nclip") ? 0 : 2
        if (n == 0) continue
        if (adjacent(L, n)) loads[L] = n
        else all = 0
    }
    if (nops) {
        uses[fn_start] = 1
        if (all && !vread)
            for (i = 1; i <= nops; i++) {
                L = opl[i]
                for (k = 0; k < loads[L]; k++) drop[load[L, k]] = 1
                if (loads[L]) folded[L] = 1
            }
    }
    nops = 0; vread = 0; fn_start = 0
}
NR == FNR {
    if (preproc($0)) next
    if (is_header($0)) {
        finish_function(); fn_start = FNR
        match($0, /_func_[0-9A-F]+/); fn_addr = substr($0, RSTART + 6, 8)
        # Bisection aid: -v only=ADDR,ADDR limits the rewrite to those functions.
        if (only != "" && index("," only ",", "," fn_addr ",") == 0) fn_start = 0
        next
    }
    if (!fn_start) next
    if ($0 ~ /^\}/) { finish_function(); next }
    if (legacy()) next
    if ($0 ~ /^[[:space:]]*\/\* nop \*\//) nop[FNR] = 1
    if (match($0, /^[[:space:]]*n64_gte_write_data\([0-5], .*\);/)) {
        wd[FNR] = substr($0, index($0, "(") + 1, 1) + 1
        expr[FNR] = operand($0)
    }
    if ($0 ~ /n64_gte_rtps\(\)/) { kind[FNR] = "rtps"; opl[++nops] = FNR }
    if ($0 ~ /n64_gte_rtpt\(\)/) { kind[FNR] = "rtpt"; opl[++nops] = FNR }
    if ($0 ~ /n64_gte_mvmva\(\)/) { kind[FNR] = "mvmva"; opl[++nops] = FNR }
    if ($0 ~ /n64_gte_nclip\(\)/) { kind[FNR] = "nclip"; opl[++nops] = FNR }
    if ($0 ~ /n64_gte_read_data\([0-5]\)/) vread = 1
    next
}
FNR == 1 { depth = 0 }
{
    line = $0
    if (preproc(line)) { print line; next }
    if (is_header(line)) { infn = 1; local = 0; print line; next }
    if (infn && line ~ /^\{/ && uses[FNR - 1]) {
        print line
        print "    uint32_t gte_xy = 0; uint16_t gte_z = 0; (void)gte_xy; (void)gte_z;"
        next
    }
    if (line ~ /^\}/) { infn = 0; local = 0; print line; next }
    if (!infn || legacy()) { print line; next }
    if (FNR in drop) { dropped++; next }
    if (FNR in kind) {
        k = kind[FNR]
        if (k == "rtps" && (FNR in folded))
            call = "gte_xy = herc_gte_rtps_point(" expr[load[FNR, 0]] ", " expr[load[FNR, 1]] ", \\&gte_z);"
        else if (k == "rtps")
            call = "gte_xy = herc_gte_rtps_v0(\\&gte_z);"
        else if (k == "rtpt" && (FNR in folded))
            call = "herc_gte_rtpt_words(" expr[load[FNR, 0]] ", " expr[load[FNR, 1]] ", " expr[load[FNR, 2]] ", " \
                   expr[load[FNR, 3]] ", " expr[load[FNR, 4]] ", " expr[load[FNR, 5]] ");"
        else if (k == "rtpt")
            call = "herc_gte_rtpt_v();"
        else if (k == "mvmva" && (FNR in folded))
            call = "herc_gte_mvmva_words(" expr[load[FNR, 0]] ", " expr[load[FNR, 1]] ");"
        else if (k == "mvmva")
            call = "herc_gte_mvmva_v0();"
        else
            call = "herc_gte_nclip_fifo();"
        count[k (FNR in folded ? " direta" : "")]++
        sub(/n64_gte_[a-z]+\(\);/, call, line)
        print line
        local = (k == "rtps")
        next
    }
    if (line ~ /^block_[0-9A-F]+:/ || line ~ /goto |return;/) local = 0
    if (line ~ /n64_gte_write_data\(1[2-9],/) local = 0
    if (local) {
        n = gsub(/n64_gte_read_data\(14\)/, "gte_xy", line)
        n += gsub(/n64_gte_read_data\(19\)/, "(uint32_t)gte_z", line)
        reads += n
    }
    print line
}
END {
    msg = ""
    for (k in count) msg = msg " " k "=" count[k]
    printf "gte-rtps:%s, %d cargas removidas, %d leituras locais\n", msg, dropped, reads > "/dev/stderr"
}
