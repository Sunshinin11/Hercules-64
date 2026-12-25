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

#ifdef HERC_MEM_AUDIT
uint32_t g_mem_audit_oob = 0;
uint32_t g_mem_audit_scratch = 0;

static void n64_mem_audit_check(uint32_t addr, int is_write, int size) {
    if ((addr & 0x10000000u) != 0u) {
        g_mem_audit_scratch++;
        if ((addr & 0x1FFC00u) != 0u) {
            if (g_mem_audit_oob < 16u) {
                HERR("[MEM_AUDIT] OOB #%lu %s u%d addr=0x%08lX pc=0x%08lX ra=0x%08lX\n",
                     (unsigned long)g_mem_audit_oob, is_write ? "W" : "R", size * 8,
                     (unsigned long)addr,
                     g_current_cpu ? (unsigned long)g_current_cpu->pc : 0ul,
                     g_current_cpu ? (unsigned long)g_current_cpu->gpr[31] : 0ul);
            }
            g_mem_audit_oob++;
        }
    }
}

uint8_t n64_mem_read_u8_audit(uint32_t addr) {
    n64_mem_audit_check(addr, 0, 1);
    uint32_t p = addr & 0x1FFFFFFFu;
    if ((p & (1u << 28)) != 0) return ((const uint8_t*)g_n64_scratchpad)[(p & 0x3FFu) ^ 3u];
    return ((const uint8_t*)g_n64_ram)[(p & 0x1FFFFFu) ^ 3u];
}

uint16_t n64_mem_read_u16_audit(uint32_t addr) {
    n64_mem_audit_check(addr, 0, 2);
    uint32_t p = addr & 0x1FFFFFFFu;
    if ((p & (1u << 28)) != 0) return *(const uint16_t*)((const uint8_t*)g_n64_scratchpad + ((p & 0x3FFu) ^ 2u));
    return *(const uint16_t*)((const uint8_t*)g_n64_ram + ((p & 0x1FFFFFu) ^ 2u));
}

uint32_t n64_mem_read_u32_audit(uint32_t addr) {
    n64_mem_audit_check(addr, 0, 4);
    uint32_t p = addr & 0x1FFFFFFFu;
    if ((p & (1u << 28)) != 0) return *(const uint32_t*)((const uint8_t*)g_n64_scratchpad + (p & 0x3FCu));
    return *(const uint32_t*)((const uint8_t*)g_n64_ram + (p & 0x1FFFFCu));
}

void n64_mem_write_u8_audit(uint32_t addr, uint8_t val) {
    n64_mem_audit_check(addr, 1, 1);
    uint32_t p = addr & 0x1FFFFFFFu;
    if ((p & (1u << 28)) != 0) { ((uint8_t*)g_n64_scratchpad)[(p & 0x3FFu) ^ 3u] = val; return; }
    ((uint8_t*)g_n64_ram)[(p & 0x1FFFFFu) ^ 3u] = val;
}

void n64_mem_write_u16_audit(uint32_t addr, uint16_t val) {
    n64_mem_audit_check(addr, 1, 2);
    uint32_t p = addr & 0x1FFFFFFFu;
    if ((p & (1u << 28)) != 0) { *(uint16_t*)((uint8_t*)g_n64_scratchpad + ((p & 0x3FFu) ^ 2u)) = val; return; }
    *(uint16_t*)((uint8_t*)g_n64_ram + ((p & 0x1FFFFFu) ^ 2u)) = val;
}

void n64_mem_write_u32_audit(uint32_t addr, uint32_t val) {
    n64_mem_audit_check(addr, 1, 4);
    uint32_t p = addr & 0x1FFFFFFFu;
    if ((p & (1u << 28)) != 0) { *(uint32_t*)((uint8_t*)g_n64_scratchpad + (p & 0x3FCu)) = val; return; }
    *(uint32_t*)((uint8_t*)g_n64_ram + (p & 0x1FFFFCu)) = val;
}
#endif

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
