/* port/n64/src/overlays.c - Dynamic DSO overlay management & loader-decided state */
#include <stdio.h>
#include <string.h>
#include <libdragon.h>
#include <dlfcn.h>
#include "n64_rt.h"
#include "herc_fs.h"
#include "image_signatures.h"

uint32_t g_n64_engine = 0;
uint32_t g_n64_level = 0;

typedef int (*n64_dispatch_fn)(CPUState *cpu, uint32_t pc);

typedef struct {
    const char *name;
    const char *path;
    const char *symbol;
    uint32_t min_heap;
} DsoImageInfo;

typedef struct {
    void *handle;
    n64_dispatch_fn dispatch;
    uint32_t id;
    const char *name;
} DsoSlot;

typedef struct {
    bool valid;
    int file_id;
    uint32_t engine_id;
    uint32_t level_id;
    const char *name;
    uint32_t vram_base;
    uint32_t src_addr;
    uint32_t byte_size;
} StagedImage;

uint32_t g_engine_generation = 0;
uint32_t g_overlay_generation = 0;
static uint32_t s_generation_counter = 0;

static StagedImage s_staged_engine = {0};
static StagedImage s_staged_overlay = {0};
static uint32_t s_pending_engine = 0;
static uint32_t s_pending_overlay = 0;
static uint32_t s_pending_overlay_base = 0;

static inline void n64_log_flush_pad(void) {
    for (int k = 0; k < 48; k++) {
        HERR("[pad ..............................................................................................]\n");
    }
}

static const DsoImageInfo k_engine_info[] = {
    [0] = { NULL, NULL, NULL, 0 },
    [1] = { "overlays_engine1", "rom:/overlays_engine1.dso", "n64_dispatch_engine1", 2000000u },
    [2] = { "overlays_engine3", "rom:/overlays_engine3.dso", "n64_dispatch_engine3", 1500000u },
    [3] = { "overlays_title",   "rom:/overlays_title.dso",   "n64_dispatch_title",   2000000u },
};
#define NUM_ENGINE_INFOS ((uint32_t)(sizeof(k_engine_info) / sizeof(k_engine_info[0])))

static const DsoImageInfo k_overlay_info[] = {
    [0]  = { NULL, NULL, NULL, 0 },
    [1]  = { "overlays_ov1",  "rom:/overlays_ov1.dso",  "n64_dispatch_ov1",  300000u },
    [2]  = { "overlays_ov2",  "rom:/overlays_ov2.dso",  "n64_dispatch_ov2",  300000u },
    [3]  = { "overlays_ov3",  "rom:/overlays_ov3.dso",  "n64_dispatch_ov3",  300000u },
    [4]  = { "overlays_ov4",  "rom:/overlays_ov4.dso",  "n64_dispatch_ov4",  300000u },
    [5]  = { "overlays_ov5",  "rom:/overlays_ov5.dso",  "n64_dispatch_ov5",  300000u },
    [6]  = { "overlays_ov6",  "rom:/overlays_ov6.dso",  "n64_dispatch_ov6",  300000u },
    [7]  = { "overlays_ov7",  "rom:/overlays_ov7.dso",  "n64_dispatch_ov7",  300000u },
    [8]  = { "overlays_ov8",  "rom:/overlays_ov8.dso",  "n64_dispatch_ov8",  300000u },
    [9]  = { "overlays_ov9",  "rom:/overlays_ov9.dso",  "n64_dispatch_ov9",  300000u },
    [10] = { "overlays_ov10", "rom:/overlays_ov10.dso", "n64_dispatch_ov10", 300000u },
    [11] = { "overlays_ov11", "rom:/overlays_ov11.dso", "n64_dispatch_ov11", 300000u },
};
#define NUM_OVERLAY_INFOS ((uint32_t)(sizeof(k_overlay_info) / sizeof(k_overlay_info[0])))

/* Single active slot per image type */
static DsoSlot s_engine_curr = {0};
static DsoSlot s_overlay_curr = {0};

static void close_dso_slot(DsoSlot *slot) {
    if (slot->handle != NULL) {
        void *handle = slot->handle;
        const char *name = slot->name;
        memset(slot, 0, sizeof(*slot));
        if (dlclose(handle) != 0) {
            HERR("WARNING [DSO]: dlclose failed for %s: %s\n", name, dlerror());
        }
        heap_stats_t heap_stats;
        sys_get_heap_stats(&heap_stats);
        HERR("[IMG] fechada %s, heap livre %d\n", name, heap_stats.free);
        (void)name;
    }
}

void n64_unload_overlay(void) {
    if (s_overlay_curr.handle != NULL) {
        close_dso_slot(&s_overlay_curr);
        g_overlay_generation = ++s_generation_counter;
    }
    g_n64_level = 0;
}

static void load_dso_slot(DsoSlot *curr, uint32_t id, const DsoImageInfo *info, uint32_t pc, bool is_engine) {
    if (!info || !info->path) {
        HERR("FATAL [DSO]: Invalid image id %lu at PC=0x%08lX\n", (unsigned long)id, (unsigned long)pc);
        n64_log_flush_pad();
        n64_trap_bad_pc(pc);
        return;
    }

    if (curr->handle != NULL && curr->id == id) {
        HLOG("[DSO] %s already active in current slot\n", curr->name);
        return;
    }

    if (curr->handle != NULL) {
        if (n64_images_on_stack()) {
            HERR("[IMG] %s sobrescrita (codigo de imagem na pilha)\n", curr->name);
            n64_dump_trampoline_pcs();
        }
        close_dso_slot(curr);
    }

    heap_stats_t heap_stats;
    sys_get_heap_stats(&heap_stats);
    int heap_before = heap_stats.free;

    if (info->min_heap != 0 && heap_before < (int)info->min_heap) {
        HERR("WARNING [DSO]: pouco heap para '%s': livre=%d, estimado=%lu (PC=0x%08lX)\n",
             info->path, heap_before, (unsigned long)info->min_heap, (unsigned long)pc);
        n64_log_flush_pad();
    }

    void *handle = dlopen(info->path, RTLD_LOCAL);
    if (!handle) {
        HERR("FATAL [DSO]: dlopen failed for '%s': %s (PC=0x%08lX, heap_free=%d)\n",
             info->path, dlerror(), (unsigned long)pc, heap_before);
        n64_log_flush_pad();
        n64_trap_bad_pc(pc);
        return;
    }

    n64_dispatch_fn fn = (n64_dispatch_fn)dlsym(handle, info->symbol);
    if (!fn) {
        HERR("FATAL [DSO]: dlsym failed for '%s' in '%s': %s (PC=0x%08lX)\n",
             info->symbol, info->path, dlerror(), (unsigned long)pc);
        n64_log_flush_pad();
        dlclose(handle);
        n64_trap_bad_pc(pc);
        return;
    }

    sys_get_heap_stats(&heap_stats);
    int heap_after = heap_stats.free;

    HERR("[IMG] %s, heap livre antes=%d, depois=%d (delta=%d bytes)\n",
         info->name, heap_before, heap_after, heap_after - heap_before);
    (void)heap_after;

    curr->handle = handle;
    curr->dispatch = fn;
    curr->id = id;
    curr->name = info->name;
    if (is_engine) {
        g_engine_generation = ++s_generation_counter;
    } else {
        g_overlay_generation = ++s_generation_counter;
    }
}

void n64_load_engine(uint32_t engine_id, uint32_t pc) {
    if (engine_id == 0 || engine_id >= NUM_ENGINE_INFOS || !k_engine_info[engine_id].path) {
        HERR("FATAL [DSO]: Unknown engine_id=%lu at PC=0x%08lX\n",
             (unsigned long)engine_id, (unsigned long)pc);
        n64_log_flush_pad();
        n64_trap_bad_pc(pc);
        return;
    }
    load_dso_slot(&s_engine_curr, engine_id, &k_engine_info[engine_id], pc, true);
}

void n64_load_overlay(uint32_t level_id, uint32_t pc) {
    if (level_id == 0 || level_id >= NUM_OVERLAY_INFOS || !k_overlay_info[level_id].path) {
        HERR("FATAL [DSO]: Unknown level_id=%lu at PC=0x%08lX\n",
             (unsigned long)level_id, (unsigned long)pc);
        n64_log_flush_pad();
        n64_trap_bad_pc(pc);
        return;
    }
    load_dso_slot(&s_overlay_curr, level_id, &k_overlay_info[level_id], pc, false);
}

/* --- Loader-decided image activation (zero memory signature scanning) --- */

void herc_loader_stage_image(int file_id, uint32_t engine_id, uint32_t level_id,
                             const char *name, uint32_t vram_base,
                             uint32_t src_addr, uint32_t byte_size) {
    StagedImage *slot = engine_id ? &s_staged_engine : &s_staged_overlay;
    slot->valid = true;
    slot->file_id = file_id;
    slot->engine_id = engine_id;
    slot->level_id = level_id;
    slot->name = name;
    slot->vram_base = vram_base;
    slot->src_addr = src_addr;
    slot->byte_size = byte_size;
    HLOG("[LOADER] staged file_id=%d %s (eng=%lu, ov=%lu) src=0x%08lX -> vram=0x%08lX size=%lu\n",
         file_id, name ? name : "?",
         (unsigned long)engine_id, (unsigned long)level_id,
         (unsigned long)src_addr, (unsigned long)vram_base, (unsigned long)byte_size);
}

static bool match_staged(const StagedImage *st, uint32_t dst, uint32_t src, uint32_t bytes) {
    if (!st->valid) return false;
    if (dst != st->vram_base || src != st->src_addr) return false;
    if (bytes == st->byte_size) return true;
    /* Level overlay loader rounds payload size up to a 4-byte word boundary. */
    if (st->engine_id == 0 && bytes == ((st->byte_size + 3u) & ~3u)) return true;
    return false;
}

bool herc_loader_commit_relocation(uint32_t dst, uint32_t src, uint32_t bytes) {
    if (match_staged(&s_staged_engine, dst, src, bytes)) {
        s_pending_engine = s_staged_engine.engine_id;
        HERR("[IMG] %s decidido pelo carregador (file_id=%d)\n",
             s_staged_engine.name ? s_staged_engine.name : "ENGINE", s_staged_engine.file_id);
        s_staged_engine.valid = false;
        return true;
    }
    if (match_staged(&s_staged_overlay, dst, src, bytes)) {
        s_pending_overlay = s_staged_overlay.level_id;
        s_pending_overlay_base = s_staged_overlay.vram_base;
        HERR("[IMG] %s decidido pelo carregador (file_id=%d)\n",
             s_staged_overlay.name ? s_staged_overlay.name : "OVERLAY", s_staged_overlay.file_id);
        s_staged_overlay.valid = false;
        return true;
    }
    return false;
}

void herc_loader_on_mem_write(uint32_t dst, uint32_t len) {
    uint32_t end = dst + len;
    if (s_staged_engine.valid &&
        dst < s_staged_engine.src_addr + s_staged_engine.byte_size &&
        end > s_staged_engine.src_addr) {
        s_staged_engine.valid = false;
    }
    if (s_staged_overlay.valid &&
        dst < s_staged_overlay.src_addr + s_staged_overlay.byte_size &&
        end > s_staged_overlay.src_addr) {
        s_staged_overlay.valid = false;
    }
    if (s_pending_overlay && s_pending_overlay_base &&
        dst < s_pending_overlay_base + 16u && end > s_pending_overlay_base) {
        s_pending_overlay = 0;
        s_pending_overlay_base = 0;
    }
}

bool herc_loader_activate_engine(uint32_t engine_id, uint32_t pc) {
    if (engine_id == 0 || engine_id >= NUM_ENGINE_INFOS || !k_engine_info[engine_id].path)
        return false;
    if (g_n64_engine != engine_id || s_engine_curr.id != engine_id) {
        n64_load_engine(engine_id, pc);
        g_n64_engine = engine_id;
        if (g_n64_level != 0 || s_overlay_curr.handle != NULL) {
            n64_unload_overlay();
        }
        s_pending_overlay = 0;
        s_pending_overlay_base = 0;
        n64_dispatch_cache_clear();
        HERR("[IMG] engine ativa=%lu (%s) pc=0x%08lX\n",
             (unsigned long)engine_id, k_engine_info[engine_id].name, (unsigned long)pc);
    }
    if (s_pending_engine == engine_id) {
        s_pending_engine = 0;
    }
    return true;
}

bool herc_loader_activate_overlay(uint32_t level_id, uint32_t pc) {
    if (level_id == 0 || level_id >= NUM_OVERLAY_INFOS || !k_overlay_info[level_id].path)
        return false;
    if (g_n64_level != level_id || s_overlay_curr.id != level_id) {
        n64_load_overlay(level_id, pc);
        g_n64_level = level_id;
        n64_dispatch_cache_clear();
        HERR("[IMG] overlay ativa=%lu (%s) pc=0x%08lX\n",
             (unsigned long)level_id, k_overlay_info[level_id].name, (unsigned long)pc);
    }
    if (s_pending_overlay == level_id) {
        s_pending_overlay = 0;
        s_pending_overlay_base = 0;
    }
    return true;
}

bool herc_loader_sync_pending(uint32_t pc) {
    bool changed = false;
    if (s_pending_engine != 0 && pc >= HERC_ENGINE_VRAM_BASE && pc < 0x80080000u) {
        changed |= herc_loader_activate_engine(s_pending_engine, pc);
    }
    if (s_pending_overlay != 0 && g_n64_engine >= 1 && g_n64_engine <= 2) {
        uint32_t overlay_base = (g_n64_engine == 1) ? HERC_ENGINE1_LEVEL_BASE : HERC_ENGINE3_LEVEL_BASE;
        if (s_pending_overlay_base == overlay_base && pc >= overlay_base && pc < 0x80084000u) {
            changed |= herc_loader_activate_overlay(s_pending_overlay, pc);
        }
    }
    return changed;
}

uint32_t herc_loader_pending_engine(void) {
    return s_pending_engine;
}

uint32_t herc_loader_pending_overlay(void) {
    return s_pending_overlay;
}

int n64_overlay_dispatch(CPUState *cpu, uint32_t pc) {
    if (g_n64_level != 0 && s_overlay_curr.dispatch != NULL) {
        uint32_t overlay_base = (g_n64_engine == 1) ? HERC_ENGINE1_LEVEL_BASE : HERC_ENGINE3_LEVEL_BASE;
        if (pc >= overlay_base) {
            if (s_overlay_curr.dispatch(cpu, pc))
                return 1;
        }
    }

    if (s_engine_curr.dispatch != NULL) {
        if (s_engine_curr.dispatch(cpu, pc))
            return 1;
    }

    return 0;
}

/* Stubs for backward-compatibility with generated code / telemetry */
int psx_overlay_dispatch(CPUState *cpu, uint32_t addr) {
    return n64_overlay_dispatch(cpu, addr);
}

int psx_overlay_static_can_dispatch(uint32_t addr) {
    (void)addr;
    return 1;
}

uint32_t psx_overlay_static_entry_count(void) {
    return 0;
}

int psx_overlay_static_entry_stats(uint32_t index, uint32_t *addr,
                                   uint32_t *variants, uint64_t *hits) {
    (void)index; (void)addr; (void)variants; (void)hits;
    return 0;
}
