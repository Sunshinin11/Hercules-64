# Disney's Hercules (SCES-00891) - Nintendo 64 Native Port
# tools/direct_calls.awk
# Phase F3a: Direct function calls within the same image.
#
# Applied to DSO objects before compilation.
# Usage: awk -f tools/direct_calls.awk <source.c> <source.c>

BEGIN { if (HERC_ENTRY_PC0 == "") HERC_ENTRY_PC0 = 1 }   # -v HERC_ENTRY_PC0=0 reproduz a base

# -------------------------------------------------------------
# Pass 1: Collect dispatch table, declarations, and labels
# -------------------------------------------------------------
NR == FNR {
    # 1. Parse dispatch table entries:
    # static const N64OverlayDispatchEntry_X k_n64_dispatch_X[] = {
    if ($0 ~ /static const N64OverlayDispatchEntry.*k_n64_dispatch/) {
        p1_in_dispatch = 1
        next
    }
    if (p1_in_dispatch) {
        if ($0 ~ /^\};/) {
            p1_in_dispatch = 0
            next
        }
        if ($0 ~ /\{[[:space:]]*0x[0-9A-Fa-f]+u[[:space:]]*,[[:space:]]*[A-Za-z0-9_]+[[:space:]]*\}/) {
            match($0, /0x[0-9A-Fa-f]+u/)
            d_lit = substr($0, RSTART, RLENGTH)
            d_hex = toupper(substr(d_lit, 3, length(d_lit) - 3))
            cpos = index($0, ",")
            tail = substr($0, cpos + 1)
            match(tail, /[A-Za-z0-9_]+/)
            d_name = substr(tail, RSTART, RLENGTH)
            dispatch_target[d_hex] = d_name
        }
        next
    }

    # 2. Collect top-level forward declarations (before first function body)
    if (!p1_seen_fn && $0 ~ /^[[:space:]]*(extern[[:space:]]+)?void[[:space:]]+[A-Za-z0-9_]+[[:space:]]*\([^;]*\);/) {
        line_decl = $0
        sub(/^[[:space:]]*(extern[[:space:]]+)?void[[:space:]]+/, "", line_decl)
        match(line_decl, /^[A-Za-z0-9_]+/)
        fname = substr(line_decl, RSTART, RLENGTH)
        is_top_declared[fname] = 1
        next
    }

    # 3. Detect start of a function definition
    if ($0 ~ /^void[[:space:]]+[A-Za-z0-9_]+[[:space:]]*\([^;]*$/) {
        p1_seen_fn = 1
        p1_in_fn = 1
        p1_fn_id++
        p1_last_r_hex = ""
        p1_last_r_lit = ""
        next
    }

    # 4. Detect end of a function definition
    if (p1_in_fn && $0 ~ /^}/) {
        p1_in_fn = 0
        p1_last_r_hex = ""
        p1_last_r_lit = ""
        next
    }

    # 5. Inside function definition: collect labels, jal link, and CPS jal candidates
    if (p1_in_fn) {
        # Label definition: block_XXXXXXXX:
        if ($0 ~ /^[[:space:]]*block_[0-9A-Fa-f]+:/) {
            match($0, /block_[0-9A-Fa-f]+:/)
            lbl = toupper(substr($0, RSTART + 6, RLENGTH - 7))
            p1_fn_labels[p1_fn_id, lbl] = 1
            next
        }

        # jal link before delay slot
        if ($0 ~ /cpu->gpr\[31\][[:space:]]*=[[:space:]]*0x[0-9A-Fa-f]+u;[[:space:]]*\/\* jal link before delay slot \*\//) {
            match($0, /0x[0-9A-Fa-f]+u/)
            p1_last_r_lit = substr($0, RSTART, RLENGTH)
            p1_last_r_hex = toupper(substr(p1_last_r_lit, 3, length(p1_last_r_lit) - 3))
            next
        }

        # CPS jal call candidate
        if ($0 ~ /cpu->pc[[:space:]]*=[[:space:]]*0x[0-9A-Fa-f]+u;[[:space:]]*return;[[:space:]]*\/\* CPS jal/) {
            if (p1_last_r_hex != "") {
                match($0, /0x[0-9A-Fa-f]+u/)
                t_lit = substr($0, RSTART, RLENGTH)
                t_hex = toupper(substr(t_lit, 3, length(t_lit) - 3))
                cand_count++
                cand_fn[cand_count] = p1_fn_id
                cand_t_hex[cand_count] = t_hex
                cand_r_hex[cand_count] = p1_last_r_hex
                p1_last_r_hex = ""
                p1_last_r_lit = ""
            }
            next
        }
    }

    next
}

# -------------------------------------------------------------
# Pass 2: Rewrite direct calls and output modified file
# -------------------------------------------------------------

# One-time initialization at start of Pass 2
!pass2_started {
    pass2_started = 1
    for (i = 1; i <= cand_count; i++) {
        f = cand_fn[i]
        t = cand_t_hex[i]
        r = cand_r_hex[i]
        if ((t in dispatch_target) && ((f, r) in p1_fn_labels)) {
            fn_called = dispatch_target[t]
            used_target[fn_called] = 1
        }
    }
}

# Insert extern declarations after the first #include "n64_rt.h"
!header_done && /^#include "n64_rt.h"[[:space:]]*$/ {
    print
    print "extern int g_herc_direct_depth;"
    for (fn in used_target) {
        if (!is_top_declared[fn] && fn !~ /^herc_/) {
            print "extern void " fn "(CPUState* cpu);"
        }
    }
    header_done = 1
    next
}

# Function start in Pass 2
/^void[[:space:]]+[A-Za-z0-9_]+[[:space:]]*\([^;]*$/ {
    p2_in_fn = 1
    p2_fn_id++
    p2_last_r_hex = ""
    p2_last_r_lit = ""
    print
    next
}

# Function end in Pass 2
p2_in_fn && /^}/ {
    p2_in_fn = 0
    p2_last_r_hex = ""
    p2_last_r_lit = ""
    print
    next
}

# Inside function in Pass 2
p2_in_fn {
    # jal link before delay slot
    if ($0 ~ /cpu->gpr\[31\][[:space:]]*=[[:space:]]*0x[0-9A-Fa-f]+u;[[:space:]]*\/\* jal link before delay slot \*\//) {
        match($0, /0x[0-9A-Fa-f]+u/)
        p2_last_r_lit = substr($0, RSTART, RLENGTH)
        p2_last_r_hex = toupper(substr(p2_last_r_lit, 3, length(p2_last_r_lit) - 3))
        print
        next
    }

    # CPS jal call
    if ($0 ~ /cpu->pc[[:space:]]*=[[:space:]]*0x[0-9A-Fa-f]+u;[[:space:]]*return;[[:space:]]*\/\* CPS jal/) {
        match($0, /0x[0-9A-Fa-f]+u/)
        t_lit = substr($0, RSTART, RLENGTH)
        t_hex = toupper(substr(t_lit, 3, length(t_lit) - 3))

        if (p2_last_r_hex != "" && (t_hex in dispatch_target) && ((p2_fn_id, p2_last_r_hex) in p1_fn_labels)) {
            target_fn = dispatch_target[t_hex]
            r_hex = p2_last_r_hex
            r_lit = p2_last_r_lit

            match($0, /^[[:space:]]*/)
            indent = substr($0, RSTART, RLENGTH)

            # Entrada no prologo da funcao (endereco = sufixo _func_XXXXXXXX do nome): o chamado nao precisa do switch de
            # continuacao (cpu->pc != 0), entao passa 0 e cai direto no prologo.
            pc_in = t_lit
            if (HERC_ENTRY_PC0 != 0 && target_fn ~ /_func_[0-9A-Fa-f]+$/) {
                en = target_fn; sub(/^.*_func_/, "", en)
                if (toupper(en) == t_hex) pc_in = "0u"
            }
            printf "%s{ if (__builtin_expect(g_herc_direct_depth < 48, 1)) { g_herc_direct_depth++; cpu->pc = %s; %s(cpu); g_herc_direct_depth--; if (cpu->pc == %s) { cpu->pc = 0; goto block_%s; } return; } cpu->pc = %s; return; }\n", indent, pc_in, target_fn, r_lit, r_hex, t_lit
            converted_calls++
            p2_last_r_hex = ""
            p2_last_r_lit = ""
            next
        } else {
            kept_calls++
            p2_last_r_hex = ""
            p2_last_r_lit = ""
            print
            next
        }
    }
}

# Any other line: print unchanged
{
    print
}

END {
    printf("    [DIRECT_CALLS] %s: %d chamadas convertidas, %d mantidas\n", FILENAME, converted_calls, kept_calls) > "/dev/stderr"
}
