/* port/n64/src/psyq/libgte.c - PsyQ LIBGTE implementation for N64 */
#include <stdio.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "n64_gte.h"
#include "herc_psyq.h"

/* GTE operations are handled by the recompiled GTE engine in gte.c / n64_gte.h */

void herc__patch_gte(CPUState* cpu) {
    HLOG("[PSYQ] _patch_gte() initialized\n");
    cpu->gpr[2] = 1;
}

void herc_SetGeomOffset(CPUState* cpu) {
    /* SetGeomOffset receives whole pixels; the GTE registers use 16.16. */
    g_gte.OFX = (int32_t)(cpu->gpr[4] << 16);
    g_gte.OFY = (int32_t)(cpu->gpr[5] << 16);
    HLOG("[GTE] SetGeomOffset(OFX=%ld, OFY=%ld)\n", (long)g_gte.OFX, (long)g_gte.OFY);
}

void herc_SetGeomScreen(CPUState* cpu) {
    g_gte.H = (uint16_t)cpu->gpr[4];
    HLOG("[GTE] SetGeomScreen(H=%u)\n", (unsigned)g_gte.H);
}

