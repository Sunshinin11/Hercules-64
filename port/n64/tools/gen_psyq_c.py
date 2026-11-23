import os
import re
import glob

def main():
    base = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
    header_path = os.path.join(base, "include", "herc_psyq.h")
    psyq_dir = os.path.join(base, "src", "psyq")
    
    with open(header_path, "r") as f:
        header_text = f.read()

    funcs = set(re.findall(r"void\s+(herc_\w+)\s*\(\s*CPUState\s*\*\s*cpu\s*\)\s*;", header_text))
    print(f"Total declared functions in herc_psyq.h: {len(funcs)}")

    # Scan all implementations in src/psyq/*.c
    implemented = set()
    for c_file in glob.glob(os.path.join(psyq_dir, "*.c")):
        with open(c_file, "r") as f:
            c_text = f.read()
            found = re.findall(r"void\s+(herc_\w+)\s*\(\s*CPUState\s*\*\s*cpu\s*\)", c_text)
            for fn in found:
                implemented.add(fn)
    
    print(f"Total implemented functions in src/psyq/*.c: {len(implemented)}")

    # Remove old monolithic psyq.c if present
    old_psyq = os.path.join(base, "src", "psyq.c")
    if os.path.exists(old_psyq):
        os.remove(old_psyq)
        print(f"Removed monolithic {old_psyq}")

    # Generate stubs for remaining functions
    stubs_c = """/* Auto-generated PsyQ stubs for unimplemented functions (Phase 3b) */
#include <stdio.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"

static void psyq_unimplemented(const char* name, CPUState* cpu) {
    debugf("\\n[PSYQ UNIMPLEMENTED] %s\\n", name);
    debugf("  $a0=0x%08lX  $a1=0x%08lX  $a2=0x%08lX  $a3=0x%08lX\\n",
           (unsigned long)cpu->gpr[4], (unsigned long)cpu->gpr[5],
           (unsigned long)cpu->gpr[6], (unsigned long)cpu->gpr[7]);
    debugf("  $ra=0x%08lX  $sp=0x%08lX  $gp=0x%08lX  $pc=0x%08lX\\n",
           (unsigned long)cpu->gpr[31], (unsigned long)cpu->gpr[29],
           (unsigned long)cpu->gpr[28], (unsigned long)cpu->pc);
    printf("\\n[PSYQ UNIMPLEMENTED]\\n%s\\na0: 0x%08lX a1: 0x%08lX\\na2: 0x%08lX a3: 0x%08lX\\nra: 0x%08lX\\n",
           name, (unsigned long)cpu->gpr[4], (unsigned long)cpu->gpr[5],
           (unsigned long)cpu->gpr[6], (unsigned long)cpu->gpr[7], (unsigned long)cpu->gpr[31]);
    while (1) {
        /* halt */
    }
}
"""

    stubs = []
    for fn in sorted(funcs):
        if fn in implemented:
            continue
        name_clean = fn[5:]  # strip 'herc_'
        stubs.append(f'void {fn}(CPUState* cpu) {{\n    psyq_unimplemented("{name_clean}", cpu);\n}}\n\n')

    out_path = os.path.join(base, "src", "psyq_stubs_gen.c")
    with open(out_path, "w") as f:
        f.write(stubs_c + "\n" + "".join(stubs))

    print(f"Wrote {out_path} with {len(stubs)} stubs (skipped {len(implemented)} implemented).")

if __name__ == "__main__":
    main()
