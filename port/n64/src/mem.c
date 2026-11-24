#include <stdio.h>
#include <string.h>
#include <libdragon.h>
#include "n64_rt.h"

/* Minimal CPUState declaration to access registers during traps */
extern CPUState* g_current_cpu;

/* Single memory block: 2 MB guest RAM followed by 1 KB scratchpad (16-byte aligned) */
uint32_t g_n64_ram[(0x200000 + 0x400) / 4] __attribute__((aligned(16)));

#undef g_n64_scratchpad
uint32_t * const g_n64_scratchpad = &g_n64_ram[0x200000 / 4];

void n64_mmio_trap(uint32_t addr, int is_write, uint32_t val) {
    HERR("[MMIO TRAP] %s addr=0x%08lX val=0x%08lX pc=0x%08lX ra=0x%08lX\n", is_write ? "WRITE" : "READ",
         (unsigned long)addr, (unsigned long)val, g_current_cpu ? (unsigned long)g_current_cpu->pc : 0ul,
         g_current_cpu ? (unsigned long)g_current_cpu->gpr[31] : 0ul);
    for (int k = 0; k < 48; k++) HERR("[pad ..............................................................................................]\n");
    HLOG("\n[MMIO TRAP] %s addr=0x%08lX val=0x%08lX\n",
           is_write ? "WRITE" : "READ", (unsigned long)addr, (unsigned long)val);
    if (g_current_cpu) {
        HLOG("  PC=0x%08lX  $ra=0x%08lX  $sp=0x%08lX  $gp=0x%08lX\n",
               (unsigned long)g_current_cpu->pc,
               (unsigned long)g_current_cpu->gpr[31],
               (unsigned long)g_current_cpu->gpr[29],
               (unsigned long)g_current_cpu->gpr[28]);
    }
    printf("\n[MMIO TRAP]\n%s addr: 0x%08lX\nval: 0x%08lX\n",
           is_write ? "WRITE" : "READ", (unsigned long)addr, (unsigned long)val);
    if (g_current_cpu) {
        printf("PC: 0x%08lX ra: 0x%08lX\n",
               (unsigned long)g_current_cpu->pc,
               (unsigned long)g_current_cpu->gpr[31]);
    }
    while (1) {
        /* freeze */
    }
}

void n64_trap_bad_pc(uint32_t pc) {
    HERR("\n[BAD PC TRAP] pc=0x%08lX\n", (unsigned long)pc);
    for (int k = 0; k < 48; k++) HERR("[pad ..............................................................................................]\n");
    if (g_current_cpu) {
        HERR("  $ra=0x%08lX  $sp=0x%08lX  $gp=0x%08lX  $a0=0x%08lX  $v0=0x%08lX\n",
               (unsigned long)g_current_cpu->gpr[31],
               (unsigned long)g_current_cpu->gpr[29],
               (unsigned long)g_current_cpu->gpr[28],
               (unsigned long)g_current_cpu->gpr[4],
               (unsigned long)g_current_cpu->gpr[2]);
    }
    printf("\n[BAD PC TRAP]\nTarget PC: 0x%08lX\n", (unsigned long)pc);
    if (g_current_cpu) {
        printf("ra: 0x%08lX sp: 0x%08lX\n",
               (unsigned long)g_current_cpu->gpr[31],
               (unsigned long)g_current_cpu->gpr[29]);
    }
    while (1) {
        /* freeze */
    }
}
