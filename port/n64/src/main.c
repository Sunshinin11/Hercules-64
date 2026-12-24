#include <libdragon.h>
#include <vi.h>
#include <stdio.h>
#include <string.h>
#include "n64_rt.h"
#include "n64_gte.h"

extern CPUState* g_current_cpu;
void n64_run_trampoline(CPUState* cpu, uint32_t entry_pc);
void func_80011E30(CPUState* cpu);

#define PSX_RAM_BASE        0x80000000u
#define PSX_RAM_SIZE        0x00200000u /* 2 MB */
#define PSX_EXE_LOAD_ADDR   0x80010000u
#define PSX_BSS_START       0x8002EEE8u
#define PSX_BSS_END         0x80038350u
#define PSX_INIT_SP         0x80200000u
#define PSX_INIT_GP         0x8002EEE8u
#define PSX_TRAP_RA         0xDEADBEEFu
#define PSX_GAME_MAIN_PC    0x80011D04u
#define PSX_HEAP_BASE       0x80038354u
#define PSX_STACK_SIZE      0x00008000u /* 32 KB stack (from 0x8002833C) */
#define PSX_HEAP_SIZE       (PSX_INIT_SP - PSX_STACK_SIZE - PSX_HEAP_BASE) /* 0x001BFCACu */

static CPUState s_cpu;

extern void herc_heap_align_touch(void);
int main(void) {
    herc_heap_align_touch();
#if defined(HERC_DEBUG_LOG) || defined(HERC_SHOT_FRAMES) || defined(HERC_PROF) || defined(HERC_FPSLOG)
    debug_init_isviewer(); /* log verboso so com -DHERC_DEBUG_LOG; capturas de tela so com -DHERC_SHOT_FRAMES=a,b,c */
#endif
    timer_init();
    vi_init();
    vi_set_yscale(256.0f);
    rdpq_init();
    joypad_init();
    extern void herc_sys_init(void);
    herc_sys_init();
    /* The perspective division table must exist before the first projection. Before
     * 27/11/2026 only the profiling build built it, and the emulated fast RTPS path
     * divided with an empty table until something else initialised it. */
    n64_gte_init();
    dfs_init(DFS_DEFAULT_LOCATION);

    HLOG("\n========================================\n");
    HLOG("Disney's Hercules N64 Native Port (SCES-00891)\n");
    HLOG("========================================\n\n");

#if defined(HERC_PROF) && defined(HERC_GTE_OPERATIONS)
    {   /* microbenchmark da GTE emulada (so nas builds de comparacao) (valores plausiveis; mede ciclos reais por chamada) */
        extern void n64_gte_rtps(void); extern uint32_t n64_gte_read_data(uint32_t); extern void n64_gte_write_data(uint32_t, uint32_t);
        n64_gte_init();
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) g_gte.RT[i][j] = (i == j) ? 0x1000 : 0;
        g_gte.TR[0] = 0; g_gte.TR[1] = 0; g_gte.TR[2] = 0; g_gte.H = 500; g_gte.OFX = 160 << 16; g_gte.OFY = 120 << 16;
        g_gte.V0[0] = 100; g_gte.V0[1] = 50; g_gte.V0[2] = 300;
        uint64_t t0 = (uint64_t)timer_ticks();
        for (int i = 0; i < 20000; i++) n64_gte_rtps();
        uint64_t t1 = (uint64_t)timer_ticks();
        uint32_t acc = 0;
        for (int i = 0; i < 20000; i++) { n64_gte_write_data(0, 0x00320064u + i); n64_gte_write_data(1, 300); n64_gte_rtps(); acc += n64_gte_read_data(14); }
        uint64_t t2 = (uint64_t)timer_ticks();
        debugf("[BENCH] rtps puro=%lu ciclos/chamada; vertice completo (2 write+rtps+read)=%lu ciclos acc=%lu\n",
               (unsigned long)((t1 - t0) * 2ull / 20000ull),
               (unsigned long)((t2 - t1) * 2ull / 20000ull), (unsigned long)acc);
        { extern uint32_t g_gte_fast_ok, g_gte_fast_fail[8]; debugf("[BENCH] fast ok=%lu falhas: faixa=%lu div=%lu sxy32=%lu sxy16=%lu mac0=%lu ir0=%lu\n", (unsigned long)g_gte_fast_ok, (unsigned long)g_gte_fast_fail[0], (unsigned long)g_gte_fast_fail[1], (unsigned long)g_gte_fast_fail[2], (unsigned long)g_gte_fast_fail[3], (unsigned long)g_gte_fast_fail[4], (unsigned long)g_gte_fast_fail[5]); }
        for (int k = 0; k < 40; k++) debugf("[pad ..............................................................................................]\n");
    }
#endif
    /* 1. Load PS-X EXE data payload from DFS into guest RAM at 0x80010000 */
    int fp = dfs_open("sces_00891.data");
    if (fp < 0) {
        HLOG("FATAL: Failed to open sces_00891.data from DFS!\n");
        printf("FATAL: sces_00891.data not found in DFS!\n");
        while (1) {}
    }
    int file_size = dfs_size(fp);
    HLOG("DFS: sces_00891.data size = %d bytes\n", file_size);
    uint32_t ram_offset = PSX_EXE_LOAD_ADDR - PSX_RAM_BASE; /* 0x10000 */
    dfs_read((uint8_t*)g_n64_ram + ram_offset, 1, file_size, fp);
    dfs_close(fp);
    HLOG("Payload loaded into guest RAM at offset 0x%08lX\n", (unsigned long)ram_offset);

    /* 2. Zero BSS (0x8002EEE8..0x80038350, 37992 bytes) */
    uint32_t bss_offset = PSX_BSS_START - PSX_RAM_BASE;
    uint32_t bss_size = PSX_BSS_END - PSX_BSS_START;
    HLOG("Zeroing BSS: offset 0x%08lX, size %lu bytes\n",
           (unsigned long)bss_offset, (unsigned long)bss_size);
    memset((uint8_t*)g_n64_ram + bss_offset, 0, bss_size);

    /* 3. Initialize CPUState (stup1/stup2 register setup) */
    memset(&s_cpu, 0, sizeof(s_cpu));
    s_cpu.gpr[28] = PSX_INIT_GP;       /* $gp */
    s_cpu.gpr[29] = PSX_INIT_SP;       /* $sp */
    s_cpu.gpr[30] = PSX_INIT_SP;       /* $fp */
    s_cpu.gpr[31] = PSX_TRAP_RA;       /* $ra */

    /* 4. InitHeap(0x80038354, 0x1C7C9C) - matches stup2 jal 0x80011E30 */
    HLOG("Calling InitHeap / func_80011E30(0x%08lX, 0x%08lX)...\n",
           (unsigned long)PSX_HEAP_BASE, (unsigned long)PSX_HEAP_SIZE);
    s_cpu.gpr[4] = PSX_HEAP_BASE;
    s_cpu.gpr[5] = PSX_HEAP_SIZE;
    s_cpu.gpr[31] = PSX_TRAP_RA;
    func_80011E30(&s_cpu);
    herc_InitHeap(&s_cpu);

    /* 5. Start game main (func_80011D04) via CPS trampoline */
    HLOG("Starting game main at PC=0x%08lX...\n", (unsigned long)PSX_GAME_MAIN_PC);
    printf("Starting game main...\n");
    n64_run_trampoline(&s_cpu, PSX_GAME_MAIN_PC);

    HLOG("Trampoline finished! PC=0x%08lX, $v0=0x%08lX\n",
           (unsigned long)s_cpu.pc, (unsigned long)s_cpu.gpr[2]);
    printf("Game main finished!\n");

    while (1) {
        /* halt */
    }
    return 0;
}
