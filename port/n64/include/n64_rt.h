#ifndef N64_RT_H
#define N64_RT_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Minimal CPUState for VR4300 native N64 execution */
typedef struct CPUState {
    uint32_t gpr[32];   /* $0 - $31 */
    uint32_t pc;        /* Program counter */
    uint32_t hi;        /* HI register */
    uint32_t lo;        /* LO register */
    uint32_t cop0[32];  /* System control coprocessor registers */
} CPUState;

/* 2 MB guest RAM and 1 KB scratchpad stored as 32-bit native words */
extern uint32_t g_n64_ram[0x200000 / 4];
extern uint32_t g_n64_scratchpad[0x400 / 4];

/* MMIO trap: unmapped or hardware MMIO accessed directly by guest code */
void n64_mmio_trap(uint32_t addr, int is_write, uint32_t val);

/* Trap on bad/unmapped execution PC (logs and halts) */
void n64_trap_bad_pc(uint32_t pc);

/* --- Word-native memory accessors ---
 * Physical address p = addr & 0x1FFFFFFF:
 * - RAM: p < 0x00800000 (2 MB mirror, index p & 0x1FFFFF)
 * - Scratchpad: (p & 0xFFFFFC00) == 0x1F800000 (1 KB, index p & 0x3FF)
 * - Byte: addr ^ 3
 * - Halfword: addr ^ 2
 */

static inline uint8_t n64_mem_read_u8(uint32_t addr) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect(p < 0x00800000u, 1)) {
        return ((const uint8_t*)g_n64_ram)[(p & 0x1FFFFFu) ^ 3u];
    }
    if (__builtin_expect((p & 0xFFFFFC00u) == 0x1F800000u, 0)) {
        return ((const uint8_t*)g_n64_scratchpad)[(p & 0x3FFu) ^ 3u];
    }
    n64_mmio_trap(addr, 0, 0);
    return 0;
}

static inline uint16_t n64_mem_read_u16(uint32_t addr) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect(p < 0x00800000u, 1)) {
        return *(const uint16_t*)((const uint8_t*)g_n64_ram + ((p & 0x1FFFFFu) ^ 2u));
    }
    if (__builtin_expect((p & 0xFFFFFC00u) == 0x1F800000u, 0)) {
        return *(const uint16_t*)((const uint8_t*)g_n64_scratchpad + ((p & 0x3FFu) ^ 2u));
    }
    n64_mmio_trap(addr, 0, 0);
    return 0;
}

static inline uint32_t n64_mem_read_u32(uint32_t addr) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect(p < 0x00800000u, 1)) {
        return *(const uint32_t*)((const uint8_t*)g_n64_ram + (p & 0x1FFFFCu));
    }
    if (__builtin_expect((p & 0xFFFFFC00u) == 0x1F800000u, 0)) {
        return *(const uint32_t*)((const uint8_t*)g_n64_scratchpad + (p & 0x3FCu));
    }
    n64_mmio_trap(addr, 0, 0);
    return 0;
}

static inline void n64_mem_write_u8(uint32_t addr, uint8_t val) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect(p < 0x00800000u, 1)) {
        ((uint8_t*)g_n64_ram)[(p & 0x1FFFFFu) ^ 3u] = val;
        return;
    }
    if (__builtin_expect((p & 0xFFFFFC00u) == 0x1F800000u, 0)) {
        ((uint8_t*)g_n64_scratchpad)[(p & 0x3FFu) ^ 3u] = val;
        return;
    }
    n64_mmio_trap(addr, 1, val);
}

static inline void n64_mem_write_u16(uint32_t addr, uint16_t val) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect(p < 0x00800000u, 1)) {
        *(uint16_t*)((uint8_t*)g_n64_ram + ((p & 0x1FFFFFu) ^ 2u)) = val;
        return;
    }
    if (__builtin_expect((p & 0xFFFFFC00u) == 0x1F800000u, 0)) {
        *(uint16_t*)((uint8_t*)g_n64_scratchpad + ((p & 0x3FFu) ^ 2u)) = val;
        return;
    }
    n64_mmio_trap(addr, 1, val);
}

static inline void n64_mem_write_u32(uint32_t addr, uint32_t val) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect(p < 0x00800000u, 1)) {
        *(uint32_t*)((uint8_t*)g_n64_ram + (p & 0x1FFFFCu)) = val;
        return;
    }
    if (__builtin_expect((p & 0xFFFFFC00u) == 0x1F800000u, 0)) {
        *(uint32_t*)((uint8_t*)g_n64_scratchpad + (p & 0x3FCu)) = val;
        return;
    }
    n64_mmio_trap(addr, 1, val);
}

/* --- Unaligned memory access helpers (LWL/LWR/SWL/SWR) --- */

static inline uint32_t n64_lwl(uint32_t addr, uint32_t rt) {
    uint32_t word = n64_mem_read_u32(addr & ~3u);
    switch (addr & 3u) {
        case 0: return (rt & 0x00FFFFFFu) | (word << 24);
        case 1: return (rt & 0x0000FFFFu) | (word << 16);
        case 2: return (rt & 0x000000FFu) | (word << 8);
        default: return word;
    }
}

static inline uint32_t n64_lwr(uint32_t addr, uint32_t rt) {
    uint32_t word = n64_mem_read_u32(addr & ~3u);
    switch (addr & 3u) {
        case 0: return word;
        case 1: return (rt & 0xFF000000u) | (word >> 8);
        case 2: return (rt & 0xFFFF0000u) | (word >> 16);
        default: return (rt & 0xFFFFFF00u) | (word >> 24);
    }
}

static inline void n64_swl(uint32_t addr, uint32_t rt) {
    uint32_t aligned = addr & ~3u;
    uint32_t word = n64_mem_read_u32(aligned);
    switch (addr & 3u) {
        case 0: word = (word & 0xFFFFFF00u) | (rt >> 24); break;
        case 1: word = (word & 0xFFFF0000u) | (rt >> 16); break;
        case 2: word = (word & 0xFF000000u) | (rt >> 8); break;
        default: word = rt; break;
    }
    n64_mem_write_u32(aligned, word);
}

static inline void n64_swr(uint32_t addr, uint32_t rt) {
    uint32_t aligned = addr & ~3u;
    uint32_t word = n64_mem_read_u32(aligned);
    switch (addr & 3u) {
        case 0: word = rt; break;
        case 1: word = (word & 0x000000FFu) | (rt << 8); break;
        case 2: word = (word & 0x0000FFFFu) | (rt << 16); break;
        default: word = (word & 0x00FFFFFFu) | (rt << 24); break;
    }
    n64_mem_write_u32(aligned, word);
}

/* --- GTE command and register functions --- */
void n64_gte_rtps(void);
void n64_gte_rtpt(void);
void n64_gte_nclip(void);
void n64_gte_mvmva(void);
void n64_gte_unknown(uint32_t cmd);
uint32_t n64_gte_read_data(uint32_t r);
uint32_t n64_gte_read_ctrl(uint32_t r);
void n64_gte_write_data(uint32_t r, uint32_t v);
void n64_gte_write_ctrl(uint32_t r, uint32_t v);

/* --- Runtime dispatch and hook declarations --- */
void call_by_address(CPUState* cpu, uint32_t addr);
void psx_check_interrupts_at(CPUState* cpu, uint32_t addr);
void psx_check_interrupts_dispatch_entry(CPUState* cpu, uint32_t addr);
void psx_syscall(CPUState* cpu, uint32_t code);
void psx_unknown_dispatch(CPUState* cpu, uint32_t addr, uint32_t phys);
void psx_rfe_mark_escape(void);

int psx_overlay_static_code_matches(const uint32_t *ranges, uint32_t count, uint32_t crc);
int psx_overlay_dispatch(CPUState *cpu, uint32_t addr);
int psx_overlay_static_can_dispatch(uint32_t addr);
uint32_t psx_overlay_static_entry_count(void);
int psx_overlay_static_entry_stats(uint32_t index, uint32_t *addr, uint32_t *variants, uint64_t *hits);
void psx_overlay_static_get_stats(uint64_t *checks, uint64_t *hits, uint64_t *variant_misses, uint64_t *address_misses);

int psx_game_address_in_text(uint32_t addr);
int psx_game_text_native_ok(uint32_t addr);
int psx_game_text_native_ok_full(uint32_t addr);
int psx_game_is_function_entry(uint32_t addr);
int psx_dispatch_game_compiled(CPUState* cpu, uint32_t addr);

static inline void psx_native_bad_entry(CPUState* cpu, uint32_t host, uint32_t cont) {
    (void)cpu; (void)host;
    n64_trap_bad_pc(cont);
}

/* Widescreen / mod hook declarations (for builds with WS or mod hooks enabled) */
void psx_ws_sprite_tag(CPUState* cpu);
void psx_ws_mmx6_bg_stage_init(void);
int  psx_ws_x_margin(void);
int32_t psx_ws_player_x_bound(int32_t vanilla);
int32_t psx_ws_screen_x_bound(int32_t vanilla);
int  psx_ws_cull_sltiu(uint32_t sx, uint32_t imm);
int  psx_ws_cull_slti(uint32_t sx, uint32_t imm);
int  psx_ws_cull_slti_lower(uint32_t sx, uint32_t imm);
int  psx_ws_cull_bltz(uint32_t v);
int  psx_ws_cull_bgez(uint32_t v);
uint32_t psx_ws_clip_edge_x(uint32_t v, uint32_t w);
int  psx_ws_cull_vxrange(uint32_t x, uint32_t imm);
int32_t psx_ws_depth_bound(int32_t imm);
int32_t psx_ws_plane_nx(int32_t nx);
uint32_t psx_ws_xclip_bound(uint32_t vanilla);
uint32_t psx_ws_cull_keep_result(uint32_t vanilla, uint32_t forced);
int32_t psx_ws_cull_scale(int32_t bound, int32_t half_extent);
uint32_t psx_ws_aspect_cone_result(uint32_t site, uint32_t vanilla, uint32_t object, int32_t x, int32_t z, int32_t y);
uint32_t psx_ws_angle_widen(uint32_t vanilla);
int  psx_ws_backdrop_x(int x);
int  psx_ws_bg2d_cols(int base);
int  psx_ws_bg2d_startcol(int col, unsigned mask);
int  psx_ws_bg2d_startx(int x);
int  psx_ws_bg2d_stream_left(int x);
int  psx_ws_bg2d_stream_right(int x);
int  psx_ws_bg2d_undercap(int counter, int native_cap);
int  psx_ws_mmx6_bg_bufbase(int addr);
int  psx_ws_mmx6_bg_undercap(int counter);
int  psx_game_option_store(uint32_t addr, int val);
uint32_t psx_ws_backdrop_value(uint32_t orig, int is_end, int window_cols);
void gte_ws_set_suppress(int on);
void psx_mod_instruction(CPUState* cpu, uint32_t addr, uint32_t instr);
int  psx_mod_function_entry(CPUState* cpu, uint32_t address);

#ifdef __cplusplus
}
#endif

#endif /* N64_RT_H */
