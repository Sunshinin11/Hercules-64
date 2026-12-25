#ifndef N64_RT_H
#define N64_RT_H

#include <stdint.h>
#include <stdbool.h>
#include <libdragon.h>

/* Log verboso do port: so com make HERC_DEFS=-DHERC_DEBUG_LOG (deixa o jogo muito lento no Ares) */
#ifdef HERC_DEBUG_LOG
#define HLOG(...) debugf(__VA_ARGS__)
#else
#define HLOG(...) ((void)0)
#endif
/* Erros fatais (trap de PC invalido): visiveis tambem nas builds de captura */
#if defined(HERC_DEBUG_LOG) || defined(HERC_SHOT_FRAMES) || defined(HERC_FPSLOG)
#define HERR(...) debugf(__VA_ARGS__)
#else
#define HERR(...) ((void)0)
#endif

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

#include "herc_psyq.h"

/* Single contiguous memory block: 2 MB guest RAM followed by 1 KB scratchpad (16-byte aligned) */
extern uint32_t g_n64_ram[(0x200000 + 0x400) / 4];
#define g_n64_scratchpad (&g_n64_ram[0x200000 / 4])

/* Active engine and level overlay tracking:
 * g_n64_engine: 0 = none, 1 = ENGINE1, 2 = ENGINE3, 3 = TITLE
 * g_n64_level: 0..11 (OV0..OV11)
 */
extern uint32_t g_n64_engine;
extern uint32_t g_n64_level;

/* Trampoline depth, direct call depth, execution stack tracking, and diagnostic dumps */
extern volatile int g_trampoline_depth;
extern int g_herc_direct_depth;
bool n64_images_on_stack(void);
void n64_dump_trampoline_pcs(void);
void n64_unload_overlay(void);

/* Active image generation counters (for return guard) */
extern uint32_t g_engine_generation;
extern uint32_t g_overlay_generation;

/* Direct overlay dispatch by region without CRC or byte-matching guards */
int n64_overlay_dispatch(CPUState* cpu, uint32_t pc);

/* Dynamic DSO overlay loaders */
void n64_load_engine(uint32_t engine_id, uint32_t pc);
void n64_load_overlay(uint32_t level_id, uint32_t pc);

/* Invalidate trampoline dispatch cache */
void n64_dispatch_cache_clear(void);
void n64_dispatch_cache_invalidate_range(uint32_t start_pc, uint32_t end_pc);
void call_by_address(CPUState* cpu, uint32_t addr);

/* Image switching: memory writes and signature checks */
void n64_notify_mem_write(uint32_t dst, uint32_t len);
void n64_record_cart_image(uint32_t lba, uint32_t dst, uint32_t bytes);
void n64_record_image_relocation(uint32_t dst, uint32_t src, uint32_t bytes);
void n64_check_dirty_images(uint32_t pc);

/* Copy disc data in host byte order to guest RAM with word-native swapping */
static inline void n64_copy_guest_disk_data(uint32_t guest_dst_addr, const uint8_t *src, uint32_t size) {
    uint32_t p = guest_dst_addr & 0x1FFFFFFFu;
    uint8_t *dst = (uint8_t*)g_n64_ram + (p & 0x1FFFFFu);
    if (((uintptr_t)dst & 3) == 0 && ((uintptr_t)src & 3) == 0 && (size & 3) == 0) {
        uint32_t *d32 = (uint32_t*)dst;
        const uint32_t *s32 = (const uint32_t*)src;
        uint32_t count = size / 4;
        for (uint32_t i = 0; i < count; i++) {
            d32[i] = __builtin_bswap32(s32[i]);
        }
    } else {
        for (uint32_t i = 0; i < size; i++) {
            dst[i ^ 3] = src[i];
        }
    }
}

/* MMIO trap: unmapped or hardware MMIO accessed directly by guest code */
void n64_mmio_trap(uint32_t addr, int is_write, uint32_t val);

/* Trap on bad/unmapped execution PC (logs and halts) */
void n64_trap_bad_pc(uint32_t pc);

#ifdef HERC_PRODUCERS
extern int g_prod_armed;
void herc_prod_check(uint32_t p) __attribute__((noinline));
#endif

#ifdef HERC_MEM_AUDIT
extern uint32_t g_mem_audit_oob;
extern uint32_t g_mem_audit_scratch;
uint8_t  n64_mem_read_u8_audit(uint32_t addr);
uint16_t n64_mem_read_u16_audit(uint32_t addr);
uint32_t n64_mem_read_u32_audit(uint32_t addr);
void     n64_mem_write_u8_audit(uint32_t addr, uint8_t val);
void     n64_mem_write_u16_audit(uint32_t addr, uint16_t val);
void     n64_mem_write_u32_audit(uint32_t addr, uint32_t val);
#define n64_mem_read_u8(a)      n64_mem_read_u8_audit(a)
#define n64_mem_read_u16(a)     n64_mem_read_u16_audit(a)
#define n64_mem_read_u32(a)     n64_mem_read_u32_audit(a)
#define n64_mem_write_u8(a, v)  n64_mem_write_u8_audit((a), (v))
#define n64_mem_write_u16(a, v) n64_mem_write_u16_audit((a), (v))
#define n64_mem_write_u32(a, v) n64_mem_write_u32_audit((a), (v))
#else

#ifdef HERC_MEM_BRANCHED

/* Legacy branched accessors (-DHERC_MEM_BRANCHED):
 * Physical address p = addr & 0x1FFFFFFF:
 * - Scratchpad: bit 28 set -> g_n64_scratchpad[(p & 0x3FF) ...]
 * - RAM: bit 28 clear -> g_n64_ram[(p & 0x1FFFFF) ...]
 * - Byte: addr ^ 3
 * - Halfword: addr ^ 2
 * - Word: p & ~3
 */

static inline __attribute__((always_inline)) uint8_t n64_mem_read_u8(uint32_t addr) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect((p & (1u << 28)) != 0, 0)) {
        return ((const uint8_t*)g_n64_scratchpad)[(p & 0x3FFu) ^ 3u];
    }
    return ((const uint8_t*)g_n64_ram)[(p & 0x1FFFFFu) ^ 3u];
}

static inline __attribute__((always_inline)) uint16_t n64_mem_read_u16(uint32_t addr) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect((p & (1u << 28)) != 0, 0)) {
        return *(const uint16_t*)((const uint8_t*)g_n64_scratchpad + ((p & 0x3FFu) ^ 2u));
    }
    return *(const uint16_t*)((const uint8_t*)g_n64_ram + ((p & 0x1FFFFFu) ^ 2u));
}

static inline __attribute__((always_inline)) uint32_t n64_mem_read_u32(uint32_t addr) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect((p & (1u << 28)) != 0, 0)) {
        return *(const uint32_t*)((const uint8_t*)g_n64_scratchpad + (p & 0x3FCu));
    }
    return *(const uint32_t*)((const uint8_t*)g_n64_ram + (p & 0x1FFFFCu));
}

static inline __attribute__((always_inline)) void n64_mem_write_u8(uint32_t addr, uint8_t val) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect((p & (1u << 28)) != 0, 0)) {
        ((uint8_t*)g_n64_scratchpad)[(p & 0x3FFu) ^ 3u] = val;
        return;
    }
#ifdef HERC_PRODUCERS_HOOK_ALL
    if (__builtin_expect(g_prod_armed, 0)) herc_prod_check(p);
#endif
    ((uint8_t*)g_n64_ram)[(p & 0x1FFFFFu) ^ 3u] = val;
}

static inline __attribute__((always_inline)) void n64_mem_write_u16(uint32_t addr, uint16_t val) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect((p & (1u << 28)) != 0, 0)) {
        *(uint16_t*)((uint8_t*)g_n64_scratchpad + ((p & 0x3FFu) ^ 2u)) = val;
        return;
    }
#ifdef HERC_PRODUCERS_HOOK_ALL
    if (__builtin_expect(g_prod_armed, 0)) herc_prod_check(p);
#endif
    *(uint16_t*)((uint8_t*)g_n64_ram + ((p & 0x1FFFFFu) ^ 2u)) = val;
}

static inline __attribute__((always_inline)) void n64_mem_write_u32(uint32_t addr, uint32_t val) {
    uint32_t p = addr & 0x1FFFFFFFu;
    if (__builtin_expect((p & (1u << 28)) != 0, 0)) {
        *(uint32_t*)((uint8_t*)g_n64_scratchpad + (p & 0x3FCu)) = val;
        return;
    }
#ifdef HERC_PRODUCERS_HOOK
    if (__builtin_expect(g_prod_armed, 0)) herc_prod_check(p);
#endif
    *(uint32_t*)((uint8_t*)g_n64_ram + (p & 0x1FFFFCu)) = val;
}

#else /* !HERC_MEM_BRANCHED */

/* g_n64_ram[0..0x1FFFFF] = 2 MB RAM; g_n64_ram[0x200000..0x2003FF] = 1 KB scratchpad.
 * Bit 28 (0x10000000) maps directly to offset 0x200000 (>> 7). Audited 0 OOB accesses. */
static inline __attribute__((always_inline)) uint32_t n64_mem_off(uint32_t addr) {
    return ((addr >> 7) & 0x200000u) | (addr & 0x1FFFFFu);
}

static inline __attribute__((always_inline)) uint8_t n64_mem_read_u8(uint32_t addr) {
    return ((const uint8_t*)g_n64_ram)[n64_mem_off(addr) ^ 3u];
}

static inline __attribute__((always_inline)) uint16_t n64_mem_read_u16(uint32_t addr) {
    return *(const uint16_t*)((const uint8_t*)g_n64_ram + (n64_mem_off(addr) ^ 2u));
}

static inline __attribute__((always_inline)) uint32_t n64_mem_read_u32(uint32_t addr) {
    return *(const uint32_t*)((const uint8_t*)g_n64_ram + (((addr >> 7) & 0x200000u) | (addr & 0x1FFFFCu)));
}

static inline __attribute__((always_inline)) void n64_mem_write_u8(uint32_t addr, uint8_t val) {
#ifdef HERC_PRODUCERS_HOOK_ALL
    if (__builtin_expect(g_prod_armed && ((addr & 0x10000000u) == 0u), 0)) {
        uint32_t p = addr & 0x1FFFFFFFu;
        herc_prod_check(p);
    }
#endif
    ((uint8_t*)g_n64_ram)[n64_mem_off(addr) ^ 3u] = val;
}

static inline __attribute__((always_inline)) void n64_mem_write_u16(uint32_t addr, uint16_t val) {
#ifdef HERC_PRODUCERS_HOOK_ALL
    if (__builtin_expect(g_prod_armed && ((addr & 0x10000000u) == 0u), 0)) {
        uint32_t p = addr & 0x1FFFFFFFu;
        herc_prod_check(p);
    }
#endif
    *(uint16_t*)((uint8_t*)g_n64_ram + (n64_mem_off(addr) ^ 2u)) = val;
}

static inline __attribute__((always_inline)) void n64_mem_write_u32(uint32_t addr, uint32_t val) {
#ifdef HERC_PRODUCERS_HOOK
    if (__builtin_expect(g_prod_armed && ((addr & 0x10000000u) == 0u), 0)) {
        uint32_t p = addr & 0x1FFFFFFFu;
        herc_prod_check(p);
    }
#endif
    *(uint32_t*)((uint8_t*)g_n64_ram + (((addr >> 7) & 0x200000u) | (addr & 0x1FFFFCu))) = val;
}

#endif /* HERC_MEM_BRANCHED */

#endif /* HERC_MEM_AUDIT */

/* --- Unaligned memory access helpers (LWL/LWR/SWL/SWR) --- */

static inline __attribute__((always_inline)) uint32_t n64_lwl(uint32_t addr, uint32_t rt) {
    uint32_t word = n64_mem_read_u32(addr & ~3u);
    switch (addr & 3u) {
        case 0: return (rt & 0x00FFFFFFu) | (word << 24);
        case 1: return (rt & 0x0000FFFFu) | (word << 16);
        case 2: return (rt & 0x000000FFu) | (word << 8);
        default: return word;
    }
}

static inline __attribute__((always_inline)) uint32_t n64_lwr(uint32_t addr, uint32_t rt) {
    uint32_t word = n64_mem_read_u32(addr & ~3u);
    switch (addr & 3u) {
        case 0: return word;
        case 1: return (rt & 0xFF000000u) | (word >> 8);
        case 2: return (rt & 0xFFFF0000u) | (word >> 16);
        default: return (rt & 0xFFFFFF00u) | (word >> 24);
    }
}

static inline __attribute__((always_inline)) void n64_swl(uint32_t addr, uint32_t rt) {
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

static inline __attribute__((always_inline)) void n64_swr(uint32_t addr, uint32_t rt) {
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
