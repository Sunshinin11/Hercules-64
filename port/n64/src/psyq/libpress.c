/* port/n64/src/psyq/libpress.c - PsyQ LIBPRESS implementation for N64 */
#include <stdio.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"

/* Movie / MDEC decompression stubs */
void herc_DecDCTvlcSize(CPUState* cpu) {
    HLOG("[PSYQ] DecDCTvlcSize(0x%08lX)\n", (unsigned long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_DecDCTvlc(CPUState* cpu) {
    HLOG("[PSYQ] DecDCTvlc(0x%08lX, 0x%08lX)\n", (unsigned long)cpu->gpr[4], (unsigned long)cpu->gpr[5]);
    cpu->gpr[2] = 0;
}

/* [TEMP] Cadeia de filme pulada: o MDEC e o anel de streaming ainda nao existem no N64.
 * O codigo do jogo chama estas funcoes e depois consulta StGetNext (herc_StGetNext), que
 * informa fim de fluxo. Decisao pendente do usuario: qualidade do filme vs espaco da ROM. */
void herc_DecDCTReset(CPUState* cpu) { HLOG("[TEMP] filme pulado: DecDCTReset\n"); cpu->gpr[2] = 0; }
void herc_DecDCTin(CPUState* cpu) { HLOG("[TEMP] filme pulado: DecDCTin\n"); cpu->gpr[2] = 0; }
void herc_DecDCTinCallback(CPUState* cpu) { HLOG("[TEMP] filme pulado: DecDCTinCallback\n"); cpu->gpr[2] = 0; }
void herc_DecDCTinSync(CPUState* cpu) { HLOG("[TEMP] filme pulado: DecDCTinSync\n"); cpu->gpr[2] = 0; }
void herc_DecDCTout(CPUState* cpu) { HLOG("[TEMP] filme pulado: DecDCTout\n"); cpu->gpr[2] = 0; }
void herc_DecDCToutCallback(CPUState* cpu) { HLOG("[TEMP] filme pulado: DecDCToutCallback\n"); cpu->gpr[2] = 0; }
void herc_DecDCToutSync(CPUState* cpu) { HLOG("[TEMP] filme pulado: DecDCToutSync\n"); cpu->gpr[2] = 0; }
void herc_DecDCTBufSize(CPUState* cpu) { HLOG("[TEMP] filme pulado: DecDCTBufSize\n"); cpu->gpr[2] = 0; }
void herc_DecDCTGetEnv(CPUState* cpu) { HLOG("[TEMP] filme pulado: DecDCTGetEnv\n"); cpu->gpr[2] = 0; }
void herc_DecDCTPutEnv(CPUState* cpu) { HLOG("[TEMP] filme pulado: DecDCTPutEnv\n"); cpu->gpr[2] = 0; }
void herc_MDEC_in(CPUState* cpu) { HLOG("[TEMP] filme pulado: MDEC_in\n"); cpu->gpr[2] = 0; }
void herc_MDEC_in_sync(CPUState* cpu) { HLOG("[TEMP] filme pulado: MDEC_in_sync\n"); cpu->gpr[2] = 0; }
void herc_MDEC_out(CPUState* cpu) { HLOG("[TEMP] filme pulado: MDEC_out\n"); cpu->gpr[2] = 0; }
void herc_MDEC_out_sync(CPUState* cpu) { HLOG("[TEMP] filme pulado: MDEC_out_sync\n"); cpu->gpr[2] = 0; }
void herc_MDEC_reset(CPUState* cpu) { HLOG("[TEMP] filme pulado: MDEC_reset\n"); cpu->gpr[2] = 0; }
void herc_MDEC_status(CPUState* cpu) { HLOG("[TEMP] filme pulado: MDEC_status\n"); cpu->gpr[2] = 0; }
void herc_StSetRing(CPUState* cpu) { HLOG("[TEMP] filme pulado: StSetRing\n"); cpu->gpr[2] = 0; }
void herc_StClearRing(CPUState* cpu) { HLOG("[TEMP] filme pulado: StClearRing\n"); cpu->gpr[2] = 0; }
void herc_StUnSetRing(CPUState* cpu) { HLOG("[TEMP] filme pulado: StUnSetRing\n"); cpu->gpr[2] = 0; }
void herc_StSetMask(CPUState* cpu) { HLOG("[TEMP] filme pulado: StSetMask\n"); cpu->gpr[2] = 0; }
void herc_StGetBackloc(CPUState* cpu) { HLOG("[TEMP] filme pulado: StGetBackloc\n"); cpu->gpr[2] = 0; }