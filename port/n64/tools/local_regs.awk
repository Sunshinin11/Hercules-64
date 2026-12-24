# Disney's Hercules (SCES-00891) - Nintendo 64 Native Port
# tools/local_regs.awk
# Phase F3b: Guest CPU registers in function-local C variables.
#
# Applied to DSO objects before compilation, after direct_calls.awk.
# Usage: awk -f tools/local_regs.awk <source.c> <source.c>

BEGIN { if (SHARED_SPILL == "") SHARED_SPILL = 1 }   # -v SHARED_SPILL=0 reproduz a base (spill inline em cada saida)

# -------------------------------------------------------------
# Pass 1: Scan functions, collect register sets U and W, verify safety
# -------------------------------------------------------------
NR == FNR {
    # Function definition header: void NAME(CPUState* [restrict] cpu)
    if (!p1_in_fn && $0 ~ /^[[:space:]]*void[[:space:]]+[A-Za-z0-9_]+[[:space:]]*\([[:space:]]*CPUState\*[[:space:]]*(restrict[[:space:]]+)?cpu[[:space:]]*\)[[:space:]]*\{?$/) {
        p1_in_fn = 1
        p1_fn_id++
        next
    }

    # Function closing brace at column 0
    if (p1_in_fn && $0 ~ /^}/) {
        p1_in_fn = 0
        next
    }

    # Inside function definition
    if (p1_in_fn) {
        # Check for address-of or non-standard gpr usage
        if ($0 ~ /&[[:space:]]*cpu->gpr/) {
            fn_unsafe[p1_fn_id] = 1
        }

        # Check for cpu->gpr not followed by constant [0-9]+]
        s = $0
        while (match(s, /cpu->gpr/)) {
            pos = RSTART + RLENGTH
            tail = substr(s, pos)
            if (tail !~ /^\[[0-9]+\]/) {
                fn_unsafe[p1_fn_id] = 1
                break
            }
            s = substr(tail, 2)
        }

        # Scan for all cpu->gpr[N]
        s = $0
        while (match(s, /cpu->gpr\[[0-9]+\]/)) {
            m_str = substr(s, RSTART, RLENGTH)
            reg_num = substr(m_str, 10, length(m_str) - 10) + 0

            before_part = substr(s, 1, RSTART - 1)
            after_part = substr(s, RSTART + RLENGTH)

            # Check if this occurrence is on LHS of an assignment
            is_write = 0
            if (after_part ~ /^[[:space:]]*([+\-*/%&|^]|<<|>>)?=[^=]/ && before_part !~ /(!|<|>|=)[[:space:]]*$/) {
                is_write = 1
            }

            if (reg_num >= 1 && reg_num <= 31) {
                fn_U[p1_fn_id, reg_num] = 1
                if (is_write) {
                    fn_W[p1_fn_id, reg_num] = 1
                }
            } else if (reg_num > 31) {
                fn_unsafe[p1_fn_id] = 1
            }

            s = substr(s, RSTART + RLENGTH)
        }
    }

    next
}

# -------------------------------------------------------------
# Pass 2: Rewrite register variables and insert synchronization
# -------------------------------------------------------------

# One-time initialization at start of Pass 2
!pass2_init {
    pass2_init = 1
    for (f = 1; f <= p1_fn_id; f++) {
        sp = ""
        for (n = 1; n <= 31; n++) {
            if ((f, n) in fn_W) {
                sp = sp "cpu->gpr[" n "] = r" n "; "
            }
        }
        fn_spill[f] = sp

        rl = ""
        for (n = 1; n <= 31; n++) {
            if ((f, n) in fn_U) {
                rl = rl "r" n " = cpu->gpr[" n "]; "
            }
        }
        fn_reload[f] = rl
    }
}

# Pass 2 body (single action block)
{
# Function definition header
if (!p2_in_fn && $0 ~ /^[[:space:]]*void[[:space:]]+[A-Za-z0-9_]+[[:space:]]*\([[:space:]]*CPUState\*[[:space:]]*(restrict[[:space:]]+)?cpu[[:space:]]*\)[[:space:]]*\{?$/) {
    p2_fn_id++
    p2_in_fn = 1
    p2_is_unsafe = fn_unsafe[p2_fn_id]
    if (p2_is_unsafe) {
        fn_kept++
    } else {
        fn_converted++
    }

    if ($0 ~ /\{[[:space:]]*$/) {
        match($0, /\{[[:space:]]*$/)
        head_line = substr($0, 1, RSTART - 1)
        print head_line "{"
        if (!p2_is_unsafe) {
            for (n = 1; n <= 31; n++) {
                if ((p2_fn_id, n) in fn_U) {
                    printf "    uint32_t r%d = cpu->gpr[%d];\n", n, n
                }
            }
        }
        p2_brace_done = 1
    } else {
        print
        p2_brace_done = 0
    }
    next
}

# Opening brace on its own line after function header
if (p2_in_fn && !p2_brace_done) {
    if ($0 ~ /^[[:space:]]*\{[[:space:]]*$/) {
        print
        if (!p2_is_unsafe) {
            for (n = 1; n <= 31; n++) {
                if ((p2_fn_id, n) in fn_U) {
                    printf "    uint32_t r%d = cpu->gpr[%d];\n", n, n
                }
            }
        }
        p2_brace_done = 1
        next
    } else {
        print
        next
    }
}

# Function end at column 0
if (p2_in_fn && $0 ~ /^}/) {
    if (!p2_is_unsafe && p2_spill_used) {
        # Cauda unica de spill: as saidas frias (profundidade, retorno em outro PC, returns) saltam para ca em vez de
        # repetir os stores dos registradores convidados em cada ponto (so reduz codigo; a semantica e a mesma).
        print "    herc_spill_ret: { " fn_spill[p2_fn_id] "return; }"
    }
    p2_spill_used = 0
    p2_in_fn = 0
    p2_brace_done = 0
    p2_is_unsafe = 0
    print
    next
}

# Lines outside function definitions: print unchanged
if (!p2_in_fn) {
    print
    next
}

# Unsafe functions: print unchanged
if (p2_is_unsafe) {
    print
    next
}

# Inside safe function body:
line = $0
sp = fn_spill[p2_fn_id]
rl = fn_reload[p2_fn_id]

# 1. Discard assignments to cpu->gpr[0]: cpu->gpr[0] = RHS; -> (void)(RHS);
while (match(line, /cpu->gpr\[0\][[:space:]]*([+\-*/%&|^]|<<|>>)?=[[:space:]]*/)) {
    b_part = substr(line, 1, RSTART - 1)
    a_part = substr(line, RSTART + RLENGTH)
    sc = index(a_part, ";")
    if (sc > 0) {
        rhs = substr(a_part, 1, sc - 1)
        tail = substr(a_part, sc)
        line = b_part "(void)(" rhs ")" tail
    } else {
        break
    }
}

# 2. Replace remaining rvalue occurrences of cpu->gpr[0] with 0u
gsub(/cpu->gpr\[0\]/, "0u", line)

# 3. Replace cpu->gpr[N] with rN for N = 31 down to 1
for (n = 31; n >= 1; n--) {
    if ((p2_fn_id, n) in fn_U) {
        gsub("cpu->gpr\\[" n "\\]", "r" n, line)
    }
}

# 4. Synchronization

# 4a. Direct calls block from direct_calls.awk:
# { if (__builtin_expect(g_herc_direct_depth < 48, 1)) { ... TARGET(cpu); ... goto block_R; } return; } ... return; }
if (line ~ /\{[[:space:]]*if[[:space:]]*\(__builtin_expect\(g_herc_direct_depth[[:space:]]*<[[:space:]]*48/) {
    # Spill before TARGET(cpu); and reload after TARGET(cpu);
    if (match(line, /cpu->pc[[:space:]]*=[[:space:]]*(0x[0-9A-Fa-f]+u|0u);[[:space:]]*[A-Za-z0-9_]+\(cpu\);/)) {
        m = substr(line, RSTART, RLENGTH)
        sc = index(m, ";")
        pc_call = substr(m, 1, sc)
        call_part = substr(m, sc + 1)
        sub(/^[[:space:]]*/, "", call_part)
        rep = pc_call " " (sp != "" ? sp : "") call_part (rl != "" ? " " rl : "")
        line = substr(line, 1, RSTART - 1) rep substr(line, RSTART + RLENGTH)
    }

    # Spill before each return; of the block
    if (sp != "") {
        if (SHARED_SPILL) {
            if (sub(/\}[[:space:]]*return;[[:space:]]*\}/, "} goto herc_spill_ret; }", line)) p2_spill_used = 1
            if (sub(/;[[:space:]]*return;[[:space:]]*\}[[:space:]]*$/, "; goto herc_spill_ret; }", line)) p2_spill_used = 1
        } else {
            sub(/\}[[:space:]]*return;[[:space:]]*\}/, "} " sp "return; }", line)
            sub(/;[[:space:]]*return;[[:space:]]*\}[[:space:]]*$/, "; " sp "return; }", line)
        }
    }
    sync_points += 3
    print line
    next
}

# 4b. Functions called with cpu: herc_*(cpu...), (cpu), (cpu, , cpu)
if (line !~ /CPUState/ && (line ~ /\(cpu\)/ || line ~ /\(cpu[[:space:]]*,/ || line ~ /,[[:space:]]*cpu[[:space:]]*\)/ || line ~ /,[[:space:]]*cpu[[:space:]]*,/)) {
    sync_points++
    if (line ~ /^[[:space:]]*(case[[:space:]]+[^:]+|default|[A-Za-z0-9_]+):/) {
        match(line, /^[[:space:]]*(case[[:space:]]+[^:]+|default|[A-Za-z0-9_]+):[[:space:]]*/)
        lbl_pfx = substr(line, 1, RLENGTH)
        stmt_rest = substr(line, RLENGTH + 1)
        sc = index(stmt_rest, ";")
        if (sc > 0) {
            call_st = substr(stmt_rest, 1, sc)
            tail_st = substr(stmt_rest, sc + 1)
            line = lbl_pfx "{ " (sp != "" ? sp : "") call_st (rl != "" ? " " rl : "") "}" tail_st
        } else {
            line = lbl_pfx "{ " (sp != "" ? sp : "") stmt_rest (rl != "" ? " " rl : "") "}"
        }
    } else {
        match(line, /^[[:space:]]*/)
        ind = substr(line, 1, RLENGTH)
        body = substr(line, RLENGTH + 1)
        cmt = ""
        if (match(body, /[[:space:]]*\/\*.*\*\/[[:space:]]*$/)) {
            cmt = substr(body, RSTART)
            body = substr(body, 1, RSTART - 1)
        }
        sub(/[[:space:]]+$/, "", body)
        line = ind "{ " (sp != "" ? sp : "") body (rl != "" ? " " rl : "") "}" (cmt != "" ? "  " cmt : "")
    }
    print line
    next
}

# 4c. Lines with return;
if (line ~ /return;/) {
    tmp = line
    while (match(tmp, /return;/)) {
        sync_points++
        tmp = substr(tmp, RSTART + RLENGTH)
    }
    if (sp != "") {
        if (SHARED_SPILL) { if (gsub(/return;/, "goto herc_spill_ret;", line)) p2_spill_used = 1 }
        else gsub(/return;/, sp "return;", line)
    }
    print line
    next
}

# Default: print line
print line
}

END {
    printf("    [LOCAL_REGS] %s: %d funcoes convertidas, %d mantidas, %d pontos de sincronizacao\n", FILENAME, fn_converted, fn_kept, sync_points) > "/dev/stderr"
}
