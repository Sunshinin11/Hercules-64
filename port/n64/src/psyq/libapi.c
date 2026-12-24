/* port/n64/src/psyq/libapi.c - PsyQ LIBAPI implementation for N64 */
#include <stdio.h>
#include <string.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"
#include "herc_fs.h"
#include "image_signatures.h"

/* Critical section: safe single-thread no-op */
void herc_EnterCriticalSection(CPUState* cpu) {
    cpu->gpr[2] = 1;
}

void herc_ExitCriticalSection(CPUState* cpu) {
    (void)cpu;
}

void herc_FlushCache(CPUState* cpu) {
    (void)cpu;
}

void herc_GetSp(CPUState* cpu) {
    cpu->gpr[2] = cpu->gpr[29];
}

void herc_SetSp(CPUState* cpu) {
    uint32_t old_sp = cpu->gpr[29];
    cpu->gpr[29] = cpu->gpr[4];
    cpu->gpr[2] = old_sp;
    HLOG("[PSYQ] SetSp(0x%08lX) -> old 0x%08lX\n", (unsigned long)cpu->gpr[29], (unsigned long)old_sp);
}

static void resolve_active_engine(uint32_t pc) {
    uint32_t pending = herc_loader_pending_engine();
    if (pending != 0) {
        herc_loader_activate_engine(pending, pc);
        return;
    }
#ifndef HERC_NO_LEGACY_SIGNATURES
    /* Compatibility path until trampoline.c calls herc_loader_commit_relocation directly. */
    n64_check_dirty_images(HERC_ENGINE_VRAM_BASE);
#else
    herc_loader_sync_pending(pc);
#endif
}

/* Execute sub-program / overlay */
void herc_Exec(CPUState* cpu) {
    uint32_t exec_ptr = cpu->gpr[4];
    uint32_t pc0 = n64_mem_read_u32(exec_ptr + 0);
    uint32_t gp0 = n64_mem_read_u32(exec_ptr + 4);
    uint32_t sp0 = n64_mem_read_u32(exec_ptr + 40);

    HLOG("[PSYQ] Exec: pc0=0x%08lX, gp0=0x%08lX, sp0=0x%08lX\n",
           (unsigned long)pc0, (unsigned long)gp0, (unsigned long)sp0);

    resolve_active_engine(pc0);

    if (gp0) cpu->gpr[28] = gp0;
    if (sp0) cpu->gpr[29] = sp0;

    call_by_address(cpu, pc0);
    cpu->gpr[2] = 1;
}

void herc_stup0(CPUState* cpu) {
    (void)cpu;
}

void herc_stup1(CPUState* cpu) {
    (void)cpu;
}

void herc_stup2(CPUState* cpu) {
    uint32_t pc = cpu->pc;
    HLOG("[PSYQ] stup2 called (PC=0x%08lX)\n", (unsigned long)pc);

    resolve_active_engine(HERC_ENGINE_VRAM_BASE);

    const EngineImageInfo* eng = NULL;
    for (int i = 0; i < NUM_ENGINE_DESCRIPTORS; i++) {
        if (k_engine_descriptors[i].engine_id == g_n64_engine) {
            eng = &k_engine_descriptors[i];
            break;
        }
    }

    if (!eng) {
        HERR("FATAL [IMAGE TRAP]: stup2 called with unknown engine %lu at PC=0x%08lX\n",
               (unsigned long)g_n64_engine, (unsigned long)pc);
        n64_trap_bad_pc(pc);
        return;
    }

    cpu->gpr[28] = eng->gp;
    HLOG("[PSYQ] stup2 -> jumping to %s main (0x%08lX), GP=0x%08lX\n",
           eng->name, (unsigned long)eng->main_entry, (unsigned long)eng->gp);
    call_by_address(cpu, eng->main_entry);
}

/* Heap initialization */
static uint32_t s_heap_base = 0;
static uint32_t s_heap_size = 0;

void herc_InitHeap(CPUState* cpu) {
    s_heap_base = cpu->gpr[4];
    s_heap_size = cpu->gpr[5];
    HLOG("[PSYQ] InitHeap(0x%08lX, 0x%08lX)\n", (unsigned long)s_heap_base, (unsigned long)s_heap_size);
    n64_mem_write_u32(0x80035FB8u, s_heap_base);
    n64_mem_write_u32(0x80035FBCu, s_heap_size);
    cpu->gpr[2] = s_heap_base;
}

/* Event Management: Native descriptor state tracking, no BIOS */
typedef struct {
    uint32_t class_desc;
    uint32_t spec;
    uint32_t mode;
    uint32_t func;
    int in_use;
    int enabled;
    int status;
} HercEvent;

#define MAX_HERC_EVENTS 32
static HercEvent s_events[MAX_HERC_EVENTS];

void herc_OpenEvent(CPUState* cpu) {
    uint32_t c = cpu->gpr[4];
    uint32_t spec = cpu->gpr[5];
    uint32_t mode = cpu->gpr[6];
    uint32_t func = cpu->gpr[7];

    int slot = -1;
    for (int i = 0; i < MAX_HERC_EVENTS; i++) {
        if (!s_events[i].in_use) {
            slot = i;
            break;
        }
    }

    if (slot < 0) {
        HERR("[PSYQ ERROR] OpenEvent: out of event descriptors!\n");
        cpu->gpr[2] = 0xFFFFFFFFu;
        return;
    }

    s_events[slot].in_use = 1;
    s_events[slot].class_desc = c;
    s_events[slot].spec = spec;
    s_events[slot].mode = mode;
    s_events[slot].func = func;
    s_events[slot].enabled = 0;
    s_events[slot].status = 0;

    /* PS1 event handles are typically 0xF0000000 | slot */
    uint32_t handle = 0xF0000000u | (uint32_t)slot;
    HLOG("[PSYQ] OpenEvent(class=0x%08lX, spec=0x%08lX, mode=0x%08lX, func=0x%08lX) -> handle 0x%08lX\n",
           (unsigned long)c, (unsigned long)spec, (unsigned long)mode, (unsigned long)func, (unsigned long)handle);
    cpu->gpr[2] = handle;
}

void herc_EnableEvent(CPUState* cpu) {
    uint32_t handle = cpu->gpr[4];
    uint32_t slot = handle & 0xFFFFu;
    if (slot < MAX_HERC_EVENTS && s_events[slot].in_use) {
        s_events[slot].enabled = 1;
        HLOG("[PSYQ] EnableEvent(0x%08lX)\n", (unsigned long)handle);
        cpu->gpr[2] = 1;
    } else {
        cpu->gpr[2] = 0;
    }
}

void herc_DisableEvent(CPUState* cpu) {
    uint32_t handle = cpu->gpr[4];
    uint32_t slot = handle & 0xFFFFu;
    if (slot < MAX_HERC_EVENTS && s_events[slot].in_use) {
        s_events[slot].enabled = 0;
        HLOG("[PSYQ] DisableEvent(0x%08lX)\n", (unsigned long)handle);
        cpu->gpr[2] = 1;
    } else {
        cpu->gpr[2] = 0;
    }
}

void herc_CloseEvent(CPUState* cpu) {
    uint32_t handle = cpu->gpr[4];
    uint32_t slot = handle & 0xFFFFu;
    if (slot < MAX_HERC_EVENTS && s_events[slot].in_use) {
        s_events[slot].in_use = 0;
        s_events[slot].enabled = 0;
        s_events[slot].status = 0;
        HLOG("[PSYQ] CloseEvent(0x%08lX)\n", (unsigned long)handle);
        cpu->gpr[2] = 1;
    } else {
        cpu->gpr[2] = 0;
    }
}

void herc_TestEvent(CPUState* cpu) {
    uint32_t handle = cpu->gpr[4];
    uint32_t slot = handle & 0xFFFFu;
    if (slot < MAX_HERC_EVENTS && s_events[slot].in_use) {
        int st = s_events[slot].status;
        s_events[slot].status = 0;
        cpu->gpr[2] = (uint32_t)st;
    } else {
        cpu->gpr[2] = 0;
    }
}

/* Clear any stale pending event flags for a given class before posting a new response */
void herc_event_clear_class(uint32_t class_desc) {
    for (int i = 0; i < MAX_HERC_EVENTS; i++) {
        if (s_events[i].in_use && s_events[i].class_desc == class_desc) {
            s_events[i].status = 0;
        }
    }
}

/* Deliver an event to open and enabled descriptors matching (class_desc, spec) */
void herc_event_post(uint32_t class_desc, uint32_t spec) {
    for (int i = 0; i < MAX_HERC_EVENTS; i++) {
        if (s_events[i].in_use && s_events[i].enabled &&
            s_events[i].class_desc == class_desc && s_events[i].spec == spec) {
            s_events[i].status = 1;
        }
    }
}

void herc_WaitEvent(CPUState* cpu) {
    uint32_t handle = cpu->gpr[4];
    uint32_t slot = handle & 0xFFFFu;
    HLOG("[PSYQ] WaitEvent(0x%08lX)\n", (unsigned long)handle);
    if (slot < MAX_HERC_EVENTS && s_events[slot].in_use) {
        int st = s_events[slot].status;
        s_events[slot].status = 0;
        cpu->gpr[2] = st ? 1u : 0u;
    } else {
        cpu->gpr[2] = 0;
    }
}
