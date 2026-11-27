#include <stdio.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "image_signatures.h"

CPUState* g_current_cpu = NULL;
volatile int g_trampoline_depth = 0;
int g_herc_direct_depth = 0;

#define TRAMPOLINE_MAX_DEPTH 32
static uint32_t s_trampoline_pcs[TRAMPOLINE_MAX_DEPTH];
static uint32_t s_trampoline_engine_gen[TRAMPOLINE_MAX_DEPTH];
static uint32_t s_trampoline_overlay_gen[TRAMPOLINE_MAX_DEPTH];

void n64_dump_trampoline_pcs(void) {
    HERR("[STACK] profundidade=%d niveis:", g_trampoline_depth);
    for (int i = 0; i < g_trampoline_depth && i < TRAMPOLINE_MAX_DEPTH; i++) HERR(" %08lX", (unsigned long)s_trampoline_pcs[i]);
    HERR("\n");
}

bool n64_images_on_stack(void) {
    int count = g_trampoline_depth - 1;
    if (count > TRAMPOLINE_MAX_DEPTH) {
        count = TRAMPOLINE_MAX_DEPTH;
    }
    for (int i = 0; i < count; i++) {
        uint32_t pc = s_trampoline_pcs[i];
        if (pc >= 0x80038350u && pc < 0x80200000u) {
            return true;
        }
    }
    return false;
}

typedef struct {
    uint32_t tag; /* pc + 1 (0: empty) */
    uint8_t is_overlay;
} DispatchSlot;

#define DISPATCH_CACHE_SLOTS 4096
static DispatchSlot s_dispatch_cache[DISPATCH_CACHE_SLOTS];

static bool s_engine_region_dirty = false;
static bool s_overlay_region_dirty = false;
static struct {
    const ImageSignature *image;
    uint32_t source, size;
} s_cart_image;
static const ImageSignature *s_cart_engine, *s_cart_overlay;

void n64_record_cart_image(uint32_t lba, uint32_t dst, uint32_t bytes) {
    for (unsigned i = 0; i < NUM_ENGINE_SIGNATURES; ++i) {
        const ImageSignature *image = &k_engine_signatures[i];
        if (image->cart_lba != lba) continue;
        s_cart_image.image = NULL;
        if (bytes <= 2048 || n64_mem_read_u32(dst) != 0x582D5350u ||
            n64_mem_read_u32(dst + 4) != 0x45584520u ||
            n64_mem_read_u32(dst + 24) != image->vram_base)
            return;
        uint32_t size = n64_mem_read_u32(dst + 28);
        if (!size || size > bytes - 2048) return;
        s_cart_image.image = image;
        s_cart_image.source = dst + 2048;
        s_cart_image.size = size;
        return;
    }
    for (unsigned i = 0; i < NUM_OVERLAY_SIGNATURES; ++i) {
        const ImageSignature *image = &k_overlay_signatures[i];
        if (image->cart_lba != lba) continue;
        s_cart_image.image = NULL;
#ifdef HERC_SHOT_FRAMES
        debugf("[OVREAD] %s source=%08lx bytes=%lu word=%08lx expected=%08lx\n", image->name,
               (unsigned long)dst, (unsigned long)bytes, (unsigned long)n64_mem_read_u32(dst),
               (unsigned long)image->word0);
#endif
        if (bytes < image->cart_bytes || n64_mem_read_u32(dst) != image->word0) return;
        s_cart_image.image = image;
        s_cart_image.source = dst;
        s_cart_image.size = image->cart_bytes;
        return;
    }
}

void n64_record_image_relocation(uint32_t dst, uint32_t src, uint32_t bytes) {
    const ImageSignature *image = s_cart_image.image;
#ifdef HERC_SHOT_FRAMES
    if (dst == HERC_ENGINE1_LEVEL_BASE || dst == HERC_ENGINE3_LEVEL_BASE)
        debugf("[OVMOVE] %s src=%08lx dst=%08lx size=%lu expected-src=%08lx expected-size=%lu\n",
               image ? image->name : "-", (unsigned long)src, (unsigned long)dst,
               (unsigned long)bytes, (unsigned long)s_cart_image.source, (unsigned long)s_cart_image.size);
#endif
    if (!image || dst != image->vram_base || src != s_cart_image.source)
        return;
    /* The level loader rounds the archive's byte count to a whole word. */
    uint32_t size = s_cart_image.size;
    if (bytes != size && (image->engine_id || bytes != ((size + 3) & ~3u)))
        return;
    if (image->engine_id)
        s_cart_engine = image;
    else
        s_cart_overlay = image;
    s_cart_image.image = NULL;
}

void n64_notify_mem_write(uint32_t dst, uint32_t len) {
    uint32_t end = dst + len;
    if (s_cart_image.image && dst < s_cart_image.source + s_cart_image.size && end > s_cart_image.source)
        s_cart_image.image = NULL;
    if (s_cart_overlay && dst < s_cart_overlay->vram_base + 16 && end > s_cart_overlay->vram_base)
        s_cart_overlay = NULL;
    /* Engine region: 0x80038350 .. 0x80080000 */
    if (dst < 0x80080000u && end > 0x80038350u) {
        if (dst < 0x80038360u) s_cart_engine = NULL;
        s_engine_region_dirty = true;
    }
    if (dst < 0x80084000u && end > HERC_ENGINE3_LEVEL_BASE) {
        s_overlay_region_dirty = true;
    }
}

void n64_check_dirty_images(uint32_t pc) {
    if (s_engine_region_dirty && pc >= 0x80038350u && pc < 0x80080000u) {
        const ImageSignature *matched = s_cart_engine;
        s_cart_engine = NULL;
        if (matched) HERR("[IMG] %s identificado pelo arquivo do cartucho\n", matched->name);
        uint32_t base = 0x80038350u;
        uint32_t w0 = n64_mem_read_u32(base + 0);
        uint32_t w1 = n64_mem_read_u32(base + 4);
        uint32_t w2 = n64_mem_read_u32(base + 8);
        uint32_t w3 = n64_mem_read_u32(base + 12);
        for (int i = 0; !matched && i < NUM_ENGINE_SIGNATURES; i++) {
            const ImageSignature* sig = &k_engine_signatures[i];
            if (sig->word0 == w0 && sig->word2 == w2 && sig->word3 == w3) {
                uint32_t mid_w = n64_mem_read_u32(base + sig->mid_offset);
                if (mid_w == sig->mid_word) {
                    matched = sig;
                    break;
                }
            }
        }
        if (matched) {
            if (g_n64_engine != matched->engine_id) {
                n64_load_engine(matched->engine_id, pc);
                g_n64_engine = matched->engine_id;
                if (g_n64_level != 0) {
                    n64_unload_overlay();
                }
                g_n64_level = 0;
                n64_dispatch_cache_clear();
                HLOG("[IMAGE SWITCH] Engine matched by signature: %s (engine=%lu) at PC=0x%08lX\n",
                       matched->name, (unsigned long)matched->engine_id, (unsigned long)pc);
            }
            s_engine_region_dirty = false;
        } else {
            HERR("FATAL [IMAGE TRAP]: No signature match for engine at 0x80038350! PC=0x%08lX w0=0x%08lX w1=0x%08lX w2=0x%08lX w3=0x%08lX\n",
                   (unsigned long)pc, (unsigned long)w0, (unsigned long)w1, (unsigned long)w2, (unsigned long)w3);
            for (int k = 0; k < 48; k++) HERR("[pad ..............................................................................................]\n");
            n64_trap_bad_pc(pc);
        }
    }

    uint32_t overlay_base = g_n64_engine == 1 ? HERC_ENGINE1_LEVEL_BASE : HERC_ENGINE3_LEVEL_BASE;
    if (s_overlay_region_dirty && g_n64_engine >= 1 && g_n64_engine <= 2 &&
        pc >= overlay_base && pc < 0x80084000u) {
        const ImageSignature* matched = s_cart_overlay && s_cart_overlay->vram_base == overlay_base
                                      ? s_cart_overlay : NULL;
        s_cart_overlay = NULL;
        if (matched) HERR("[IMG] %s identificado pelo arquivo do cartucho\n", matched->name);
        for (int i = 0; !matched && i < NUM_OVERLAY_SIGNATURES; i++) {
            const ImageSignature* sig = &k_overlay_signatures[i];
            if (sig->vram_base != overlay_base) continue;
            if (sig->word0 != n64_mem_read_u32(overlay_base) ||
                sig->word1 != n64_mem_read_u32(overlay_base + 4)) continue;
            if (sig->header_words == 4 &&
                (sig->word2 != n64_mem_read_u32(overlay_base + 8) ||
                 sig->word3 != n64_mem_read_u32(overlay_base + 12))) continue;
            if (sig->mid_word == n64_mem_read_u32(overlay_base + sig->mid_offset)) {
                matched = sig;
                break;
            }
        }
        if (matched) {
            n64_load_overlay(matched->level_id, pc);
            g_n64_level = matched->level_id;
            s_overlay_region_dirty = false;
            n64_dispatch_cache_clear();
            HLOG("[IMAGE SWITCH] Level overlay matched by signature: %s (level=%lu) at PC=0x%08lX\n",
                   matched->name, (unsigned long)matched->level_id, (unsigned long)pc);
        } else {
            HERR("FATAL [IMAGE TRAP]: No signature match for level overlay! PC=0x%08lX\n", (unsigned long)pc);
            for (int k = 0; k < 48; k++) HERR("[pad ..............................................................................................]\n");
            n64_trap_bad_pc(pc);
        }
    }
}

void n64_dispatch_cache_clear(void) {
    for (int i = 0; i < DISPATCH_CACHE_SLOTS; i++) {
        s_dispatch_cache[i].tag = 0;
    }
}

void n64_dispatch_cache_invalidate_range(uint32_t start_pc, uint32_t end_pc) {
    for (int i = 0; i < DISPATCH_CACHE_SLOTS; i++) {
        if (s_dispatch_cache[i].tag != 0) {
            uint32_t pc = s_dispatch_cache[i].tag - 1u;
            if (pc >= start_pc && pc < end_pc) {
                s_dispatch_cache[i].tag = 0;
            }
        }
    }
}

#ifdef HERC_SHOT_FRAMES
uint32_t g_herc_diag_on = 0;
volatile uint32_t g_herc_pcring[32]; volatile uint32_t g_herc_pcring_i = 0;
#endif
#ifdef HERC_PROF
/* Perfil por funcao recompilada: tempo entre dois despachos atribuido ao PC que acabou de rodar
 * (inclui as chamadas diretas a funcoes PsyQ nativas, nao inclui as funcoes recompiladas chamadas por ele). */
typedef struct { uint32_t pc, n; uint64_t t; } PfFn;
static PfFn s_pf_fn[2048];
static uint32_t s_pf_prev = 0; static uint64_t s_pf_last = 0, s_pf_all = 0; static uint32_t s_pf_calls = 0;
static void pf_fn_add(uint32_t pc, uint64_t dt) {
    uint32_t h = (pc >> 2) * 2654435761u >> 21;   /* 11 bits */
    for (int k = 0; k < 2048; k++) {
        PfFn *f = &s_pf_fn[(h + k) & 2047];
        if (f->pc == pc || f->pc == 0) { f->pc = pc; f->n++; f->t += dt; return; }
    }
}
uint32_t herc_prof_last_pc(void) { return s_pf_prev; }
uint32_t herc_prof_calls(void) { return s_pf_calls; }
#ifndef HERC_PROF_TOP
#define HERC_PROF_TOP 10
#endif
void herc_prof_dump(void) {
    uint32_t top[HERC_PROF_TOP]; int nt = 0;
    for (int r = 0; r < HERC_PROF_TOP; r++) {
        int bi = -1; uint64_t bt = 0;
        for (int i = 0; i < 2048; i++) {
            if (!s_pf_fn[i].pc) continue;
            bool used = false; for (int q = 0; q < nt; q++) if ((uint32_t)top[q] == (uint32_t)i) used = true;
            if (!used && s_pf_fn[i].t > bt) { bt = s_pf_fn[i].t; bi = i; }
        }
        if (bi < 0) break;
        top[nt++] = (uint32_t)bi;
    }
    { extern uint32_t g_gte_fast_ok, g_gte_fast_fail[8]; debugf("[PROF] GTE rapido: ok=%lu falhas faixa=%lu div=%lu sxy32=%lu sxy16=%lu mac0=%lu ir0=%lu\n", (unsigned long)g_gte_fast_ok, (unsigned long)g_gte_fast_fail[0], (unsigned long)g_gte_fast_fail[1], (unsigned long)g_gte_fast_fail[2], (unsigned long)g_gte_fast_fail[3], (unsigned long)g_gte_fast_fail[4], (unsigned long)g_gte_fast_fail[5]); g_gte_fast_ok = 0; for (int q = 0; q < 8; q++) g_gte_fast_fail[q] = 0; }
    { extern uint64_t g_pf_gte_t[4]; extern uint32_t g_pf_gte_n[4]; debugf("[PROF] GTE: rtps %lums/%lu rtpt %lums/%lu nclip %lums/%lu\n", (unsigned long)(g_pf_gte_t[0]*1000ull/TICKS_PER_SECOND), (unsigned long)g_pf_gte_n[0], (unsigned long)(g_pf_gte_t[1]*1000ull/TICKS_PER_SECOND), (unsigned long)g_pf_gte_n[1], (unsigned long)(g_pf_gte_t[2]*1000ull/TICKS_PER_SECOND), (unsigned long)g_pf_gte_n[2]); for (int q = 0; q < 4; q++) { g_pf_gte_t[q] = 0; g_pf_gte_n[q] = 0; } }
    uint64_t tot = 0; for (int i = 0; i < 2048; i++) tot += s_pf_fn[i].t;
    debugf("[PROF] dispatch: total=%lums chamadas=%lu |", (unsigned long)(tot * 1000ull / TICKS_PER_SECOND), (unsigned long)s_pf_calls);
    for (int q = 0; q < nt; q++) { PfFn *f = &s_pf_fn[top[q]]; debugf(" %08lX:%lums/%lu", (unsigned long)f->pc, (unsigned long)(f->t * 1000ull / TICKS_PER_SECOND), (unsigned long)f->n); }
    debugf("\n");
    memset(s_pf_fn, 0, sizeof(s_pf_fn)); s_pf_calls = 0;
}
#endif
void n64_run_trampoline(CPUState* cpu, uint32_t entry_pc) {
    g_current_cpu = cpu;
    cpu->pc = entry_pc;
    int depth = g_trampoline_depth;
    if (depth < TRAMPOLINE_MAX_DEPTH) {
        s_trampoline_pcs[depth] = 0;
        s_trampoline_engine_gen[depth] = 0;
        s_trampoline_overlay_gen[depth] = 0;
    }
    g_trampoline_depth++;

    while (cpu->pc != 0 && cpu->pc != 0xDEADBEEFu) {
        uint32_t pc = cpu->pc;
        if (depth < TRAMPOLINE_MAX_DEPTH) {
            s_trampoline_pcs[depth] = 0;
            s_trampoline_engine_gen[depth] = 0;
            s_trampoline_overlay_gen[depth] = 0;
        }
#ifdef HERC_PROF
        { uint64_t now = (uint64_t)timer_ticks(); if (s_pf_prev) pf_fn_add(s_pf_prev, now - s_pf_last); s_pf_prev = pc; s_pf_last = now; s_pf_calls++; }
#endif
#ifdef HERC_SHOT_FRAMES
        if (__builtin_expect(g_herc_diag_on, 0)) {
            static uint32_t dn = 0;
            g_herc_pcring[(g_herc_pcring_i++) & 31] = pc; (void)dn;
            { static uint32_t last = 0xFFFFFFFFu; uint32_t cur = n64_mem_read_u32(0x80035FB8); if (cur != last) { debugf("[WIPE] 35FB8 %08lX -> %08lX at pc=%08lX ra=%08lX ring:", (unsigned long)last, (unsigned long)cur, (unsigned long)pc, (unsigned long)cpu->gpr[31]); for (int k = 12; k >= 1; k--) debugf(" %08lX", (unsigned long)g_herc_pcring[(g_herc_pcring_i - k) & 31]); debugf("\n"); last = cur; } }
        }
#endif
#ifdef HERC_WATCH
        {   /* Test only: report the function that last changed one guest word. */
            static uint32_t watch_prev, watch_prev_pc, watch_hits;
            uint32_t value = n64_mem_read_u32(HERC_WATCH);
#ifndef HERC_WATCH_FROM
#define HERC_WATCH_FROM 0
#endif
            extern uint32_t psyq_get_frame_counter(void);
            if (value != watch_prev && watch_hits < 200 && psyq_get_frame_counter() >= HERC_WATCH_FROM) {
                debugf("[WATCH q=%lu] %08lx -> %08lx depois de %08lx\n", (unsigned long)psyq_get_frame_counter(),
                       (unsigned long)watch_prev, (unsigned long)value, (unsigned long)watch_prev_pc);
                watch_hits++;
            }
            watch_prev = value;
            watch_prev_pc = pc;
        }
#endif
        if (__builtin_expect(s_engine_region_dirty || s_overlay_region_dirty, 0)) {
            n64_check_dirty_images(pc);
        }

        uint32_t slot = (pc >> 2) & (DISPATCH_CACHE_SLOTS - 1u);

        if (depth < TRAMPOLINE_MAX_DEPTH) {
            s_trampoline_pcs[depth] = pc;
            s_trampoline_engine_gen[depth] = g_engine_generation;
            s_trampoline_overlay_gen[depth] = g_overlay_generation;
        }

        if (__builtin_expect(s_dispatch_cache[slot].tag == pc + 1u, 1)) {
            if (s_dispatch_cache[slot].is_overlay) {
                if (__builtin_expect(n64_overlay_dispatch(cpu, pc), 1)) {
                    if (depth < TRAMPOLINE_MAX_DEPTH) {
                        s_trampoline_pcs[depth] = 0;
                        s_trampoline_engine_gen[depth] = 0;
                        s_trampoline_overlay_gen[depth] = 0;
                    }
                    continue;
                }
            } else {
                if (__builtin_expect(psx_dispatch_game_compiled(cpu, pc), 1)) {
                    if (depth < TRAMPOLINE_MAX_DEPTH) {
                        s_trampoline_pcs[depth] = 0;
                        s_trampoline_engine_gen[depth] = 0;
                        s_trampoline_overlay_gen[depth] = 0;
                    }
                    continue;
                }
            }
        }

        /* Cache miss */
#if defined(N64_TRACE_DISPATCH) && N64_TRACE_DISPATCH
        HLOG("[DISPATCH] PC=0x%08lX ($ra=0x%08lX)\n",
               (unsigned long)pc, (unsigned long)cpu->gpr[31]);
#endif

        if (psx_dispatch_game_compiled(cpu, pc)) {
            s_dispatch_cache[slot].tag = pc + 1u;
            s_dispatch_cache[slot].is_overlay = 0;
            if (depth < TRAMPOLINE_MAX_DEPTH) {
                s_trampoline_pcs[depth] = 0;
                s_trampoline_engine_gen[depth] = 0;
                s_trampoline_overlay_gen[depth] = 0;
            }
            continue;
        }

        if (n64_overlay_dispatch(cpu, pc)) {
            s_dispatch_cache[slot].tag = pc + 1u;
            s_dispatch_cache[slot].is_overlay = 1;
            if (depth < TRAMPOLINE_MAX_DEPTH) {
                s_trampoline_pcs[depth] = 0;
                s_trampoline_engine_gen[depth] = 0;
                s_trampoline_overlay_gen[depth] = 0;
            }
            continue;
        }

        /* Not found anywhere */
        if (depth < TRAMPOLINE_MAX_DEPTH) {
            s_trampoline_pcs[depth] = 0;
            s_trampoline_engine_gen[depth] = 0;
            s_trampoline_overlay_gen[depth] = 0;
        }
        HERR("FATAL: Target PC 0x%08lX not found in dispatch!\n", (unsigned long)pc);
        for (int k = 0; k < 48; k++) HERR("[pad ..............................................................................................]\n");
        n64_trap_bad_pc(pc);
        break;
    }
    if (depth < TRAMPOLINE_MAX_DEPTH) {
        s_trampoline_pcs[depth] = 0;
        s_trampoline_engine_gen[depth] = 0;
        s_trampoline_overlay_gen[depth] = 0;
    }
    g_trampoline_depth--;
}

void call_by_address(CPUState* cpu, uint32_t addr) {
    uint32_t old_ra = cpu->gpr[31];
    uint32_t old_pc = cpu->pc;
    cpu->gpr[31] = 0xDEADBEEFu;
    n64_run_trampoline(cpu, addr);
    cpu->gpr[31] = old_ra;
    cpu->pc = old_pc;

    int caller_level = g_trampoline_depth - 1;
    if (caller_level >= 0 && caller_level < TRAMPOLINE_MAX_DEPTH) {
        uint32_t caller_pc = s_trampoline_pcs[caller_level];
        if (caller_pc >= 0x80038350u) {
            uint32_t overlay_base = (g_n64_engine == 1) ? HERC_ENGINE1_LEVEL_BASE :
                                    (g_n64_engine == 2) ? HERC_ENGINE3_LEVEL_BASE :
                                    0x80080000u;
            if (caller_pc < overlay_base) {
                uint32_t recorded_gen = s_trampoline_engine_gen[caller_level];
                if (recorded_gen != g_engine_generation) {
                    HERR("FATAL [DSO]: retorno para imagem fechada! pc=0x%08lX (nivel %d), geracao gravada=%lu, atual=%lu\n",
                         (unsigned long)caller_pc, caller_level,
                         (unsigned long)recorded_gen, (unsigned long)g_engine_generation);
                    for (int k = 0; k < 48; k++) {
                        HERR("[pad ..............................................................................................]\n");
                    }
                    n64_trap_bad_pc(caller_pc);
                }
            } else {
                uint32_t recorded_gen = s_trampoline_overlay_gen[caller_level];
                if (recorded_gen != g_overlay_generation) {
                    HERR("FATAL [DSO]: retorno para imagem fechada! pc=0x%08lX (nivel %d), geracao gravada=%lu, atual=%lu\n",
                         (unsigned long)caller_pc, caller_level,
                         (unsigned long)recorded_gen, (unsigned long)g_overlay_generation);
                    for (int k = 0; k < 48; k++) {
                        HERR("[pad ..............................................................................................]\n");
                    }
                    n64_trap_bad_pc(caller_pc);
                }
            }
        }
    }
}

/* Runtime hooks required by recompiled code */
void psx_check_interrupts_at(CPUState* cpu, uint32_t addr) {
    (void)cpu; (void)addr;
}

void psx_check_interrupts_dispatch_entry(CPUState* cpu, uint32_t addr) {
    (void)cpu; (void)addr;
}

void psx_syscall(CPUState* cpu, uint32_t code) {
    HLOG("[SYSCALL] code=0x%08lX PC=0x%08lX $ra=0x%08lX\n",
           (unsigned long)code, (unsigned long)cpu->pc, (unsigned long)cpu->gpr[31]);
}

void psx_unknown_dispatch(CPUState* cpu, uint32_t addr, uint32_t phys) {
    (void)phys;
    cpu->pc = addr;
    n64_trap_bad_pc(addr);
}

void psx_rfe_mark_escape(void) {
}

void psx_overlay_static_get_stats(uint64_t *checks, uint64_t *hits,
                                  uint64_t *variant_misses, uint64_t *address_misses) {
    if (checks) *checks = 0;
    if (hits) *hits = 0;
    if (variant_misses) *variant_misses = 0;
    if (address_misses) *address_misses = 0;
}
