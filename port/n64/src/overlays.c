/* port/n64/src/overlays.c - Dynamic DSO overlay management for Nintendo 64 */
#include <stdio.h>
#include <string.h>
#include <libdragon.h>
#include <dlfcn.h>
#include "n64_rt.h"
#include "image_signatures.h"

uint32_t g_n64_engine = 0;
uint32_t g_n64_level = 0;

typedef int (*n64_dispatch_fn)(CPUState *cpu, uint32_t pc);

typedef struct {
    const char *name;
    const char *path;
    const char *symbol;
} DsoImageInfo;

typedef struct {
    void *handle;
    n64_dispatch_fn dispatch;
    uint32_t id;
    const char *name;
} DsoSlot;

static const DsoImageInfo k_engine_info[] = {
    [0] = { NULL, NULL, NULL },
    [1] = { "overlays_engine1", "rom:/overlays_engine1.dso", "n64_dispatch_engine1" },
    [2] = { "overlays_engine3", "rom:/overlays_engine3.dso", "n64_dispatch_engine3" },
    [3] = { "overlays_title",   "rom:/overlays_title.dso",   "n64_dispatch_title" },
};
#define NUM_ENGINE_INFOS ((uint32_t)(sizeof(k_engine_info) / sizeof(k_engine_info[0])))

static const DsoImageInfo k_overlay_info[] = {
    [0]  = { NULL, NULL, NULL },
    [1]  = { "overlays_ov1",  "rom:/overlays_ov1.dso",  "n64_dispatch_ov1" },
    [2]  = { "overlays_ov2",  "rom:/overlays_ov2.dso",  "n64_dispatch_ov2" },
    [3]  = { "overlays_ov3",  "rom:/overlays_ov3.dso",  "n64_dispatch_ov3" },
    [4]  = { "overlays_ov4",  "rom:/overlays_ov4.dso",  "n64_dispatch_ov4" },
    [5]  = { "overlays_ov5",  "rom:/overlays_ov5.dso",  "n64_dispatch_ov5" },
    [6]  = { "overlays_ov6",  "rom:/overlays_ov6.dso",  "n64_dispatch_ov6" },
    [7]  = { "overlays_ov7",  "rom:/overlays_ov7.dso",  "n64_dispatch_ov7" },
    [8]  = { "overlays_ov8",  "rom:/overlays_ov8.dso",  "n64_dispatch_ov8" },
    [9]  = { "overlays_ov9",  "rom:/overlays_ov9.dso",  "n64_dispatch_ov9" },
    [10] = { "overlays_ov10", "rom:/overlays_ov10.dso", "n64_dispatch_ov10" },
    [11] = { "overlays_ov11", "rom:/overlays_ov11.dso", "n64_dispatch_ov11" },
};
#define NUM_OVERLAY_INFOS ((uint32_t)(sizeof(k_overlay_info) / sizeof(k_overlay_info[0])))

/* Two slots per image type: current and previous (deferred unload) */
static DsoSlot s_engine_curr = {0};
static DsoSlot s_engine_prev = {0};

static DsoSlot s_overlay_curr = {0};
static DsoSlot s_overlay_prev = {0};

static void load_dso_slot(DsoSlot *curr, DsoSlot *prev, uint32_t id, const DsoImageInfo *info, uint32_t pc) {
    if (!info || !info->path) {
        HERR("FATAL [DSO]: Invalid image id %lu at PC=0x%08lX\n", (unsigned long)id, (unsigned long)pc);
        n64_trap_bad_pc(pc);
        return;
    }

    /* 1. If requested image is already active in curr, reuse */
    if (curr->handle != NULL && curr->id == id) {
        HLOG("[DSO] %s already active in current slot\n", curr->name);
        return;
    }

    /* 2. If requested image is in prev, swap curr and prev (both remain loaded) */
    if (prev->handle != NULL && prev->id == id) {
        DsoSlot tmp = *curr;
        *curr = *prev;
        *prev = tmp;
        HLOG("[DSO] Reused %s by swapping from previous slot\n", curr->name);
        return;
    }

    /* 3. New DSO needed. Close previous slot if it was occupied. */
    if (prev->handle != NULL) {
        HLOG("[DSO] Closing previous image %s\n", prev->name);
        if (dlclose(prev->handle) != 0) {
            HERR("WARNING [DSO]: dlclose failed for %s: %s\n", prev->name, dlerror());
        }
        memset(prev, 0, sizeof(*prev));
    }

    /* Move current to previous slot */
    *prev = *curr;
    memset(curr, 0, sizeof(*curr));

    /* Heap measurement before load */
    heap_stats_t heap_stats;
    sys_get_heap_stats(&heap_stats);
    int heap_before = heap_stats.free;

    /* Load DSO from DragonFS */
    void *handle = dlopen(info->path, RTLD_LOCAL);
    if (!handle) {
        HERR("FATAL [DSO]: dlopen failed for '%s': %s (PC=0x%08lX)\n",
             info->path, dlerror(), (unsigned long)pc);
        n64_trap_bad_pc(pc);
        return;
    }

    /* Locate dispatch symbol */
    n64_dispatch_fn fn = (n64_dispatch_fn)dlsym(handle, info->symbol);
    if (!fn) {
        HERR("FATAL [DSO]: dlsym failed for '%s' in '%s': %s (PC=0x%08lX)\n",
             info->symbol, info->path, dlerror(), (unsigned long)pc);
        dlclose(handle);
        n64_trap_bad_pc(pc);
        return;
    }

    /* Heap measurement after load */
    sys_get_heap_stats(&heap_stats);
    int heap_after = heap_stats.free;

    HERR("[IMG] %s, heap livre antes=%d, depois=%d (delta=%d bytes)\n",
         info->name, heap_before, heap_after, heap_after - heap_before);

    curr->handle = handle;
    curr->dispatch = fn;
    curr->id = id;
    curr->name = info->name;
}

void n64_load_engine(uint32_t engine_id, uint32_t pc) {
    if (engine_id == 0 || engine_id >= NUM_ENGINE_INFOS || !k_engine_info[engine_id].path) {
        HERR("FATAL [DSO]: Unknown engine_id=%lu at PC=0x%08lX\n",
             (unsigned long)engine_id, (unsigned long)pc);
        n64_trap_bad_pc(pc);
        return;
    }
    load_dso_slot(&s_engine_curr, &s_engine_prev, engine_id, &k_engine_info[engine_id], pc);
}

void n64_load_overlay(uint32_t level_id, uint32_t pc) {
    if (level_id == 0 || level_id >= NUM_OVERLAY_INFOS || !k_overlay_info[level_id].path) {
        HERR("FATAL [DSO]: Unknown level_id=%lu at PC=0x%08lX\n",
             (unsigned long)level_id, (unsigned long)pc);
        n64_trap_bad_pc(pc);
        return;
    }
    load_dso_slot(&s_overlay_curr, &s_overlay_prev, level_id, &k_overlay_info[level_id], pc);
}

int n64_overlay_dispatch(CPUState *cpu, uint32_t pc) {
    /* If a level overlay is active and pc is in the overlay region, test it first */
    if (g_n64_level != 0 && s_overlay_curr.dispatch != NULL) {
        uint32_t overlay_base = (g_n64_engine == 1) ? HERC_ENGINE1_LEVEL_BASE : HERC_ENGINE3_LEVEL_BASE;
        if (pc >= overlay_base) {
            if (s_overlay_curr.dispatch(cpu, pc))
                return 1;
        }
    }

    /* Test the active engine */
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
