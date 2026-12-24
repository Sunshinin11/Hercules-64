/* port/n64/src/psyq/libspu.c - PsyQ LIBSPU implementation for N64 */
#include <stdio.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"
#include "herc_sound.h"

void herc_SpuInit(CPUState* cpu) {
    HLOG("[PSYQ] SpuInit()\n");
    cpu->gpr[2] = 0;
}

void herc_SpuSetCommonAttr(CPUState* cpu) {
    HLOG("[PSYQ] SpuSetCommonAttr(0x%08lX)\n", (unsigned long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SpuGetCommonAttr(CPUState* cpu) {
    HLOG("[PSYQ] SpuGetCommonAttr(0x%08lX)\n", (unsigned long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SpuQuit(CPUState* cpu) {
    HLOG("[PSYQ] SpuQuit()\n");
    cpu->gpr[2] = 0;
}

void herc_SpuReserveReverbWorkArea(CPUState* cpu) {
    HLOG("[PSYQ] SpuReserveReverbWorkArea(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 1; /* SPU_SUCCESS */
}

void herc_SpuClearReverbWorkArea(CPUState* cpu) {
    HLOG("[PSYQ] SpuClearReverbWorkArea(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 1;
}

void herc_SpuSetReverb(CPUState* cpu) {
    HLOG("[PSYQ] SpuSetReverb(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SpuSetReverbModeParam(CPUState* cpu) {
    HLOG("[PSYQ] SpuSetReverbModeParam(0x%08lX)\n", (unsigned long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SpuInitMalloc(CPUState* cpu) {
    HLOG("[PSYQ] SpuInitMalloc(num=%ld, top=0x%08lX)\n", (long)cpu->gpr[4], (unsigned long)cpu->gpr[5]);
    cpu->gpr[2] = cpu->gpr[4];
}

static uint32_t s_spu_malloc_ptr = 0x1010;
void herc_SpuMalloc(CPUState* cpu) {
    uint32_t sz = cpu->gpr[4];
    uint32_t addr = s_spu_malloc_ptr;
    s_spu_malloc_ptr += (sz + 15) & ~15u;
    HLOG("[PSYQ] SpuMalloc(size=%lu) -> 0x%08lX\n", (unsigned long)sz, (unsigned long)addr);
    cpu->gpr[2] = addr;
}

void herc_SpuFree(CPUState* cpu) {
    HLOG("[PSYQ] SpuFree(0x%08lX)\n", (unsigned long)cpu->gpr[4]);
}

void herc_SpuSetTransferMode(CPUState* cpu) {
    HLOG("[PSYQ] SpuSetTransferMode(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SpuSetTransferStartAddr(CPUState* cpu) {
    HLOG("[PSYQ] SpuSetTransferStartAddr(0x%08lX)\n", (unsigned long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SpuIsTransferCompleted(CPUState* cpu) {
    cpu->gpr[2] = 1; /* always completed */
}

void herc_SpuStart(CPUState* cpu) {
    HLOG("[PSYQ] SpuStart()\n");
    cpu->gpr[2] = 0;
}

void herc_SpuReadDecodedData(CPUState* cpu) {
    uint32_t buf = cpu->gpr[4];
    if (buf) {
        for (int i = 0; i < 1024; i += 4) {
            n64_mem_write_u32(buf + i, 0);
        }
    }
    cpu->gpr[2] = 1;
}



/* The game uses these flags to recycle completed sound effects.
 * Voices 0..15 map to SFX mixer channels; 16..23 report SPU_OFF (0) because
 * mixer channels 16..30 are reserved for SF64 music and 31 for XA dialogue. */
void herc_SpuGetAllKeysStatus(CPUState* cpu) {
    uint32_t p = cpu->gpr[4];
    for (uint32_t i = 0; p && i < 24; i++)
        n64_mem_write_u8(p + i, i < 16 ? (uint8_t)herc_sound_voice_playing((int)i) : 0);
    cpu->gpr[2] = 0;
}
void herc_SpuRGetAllKeysStatus(CPUState* cpu) { herc_SpuGetAllKeysStatus(cpu); }
void herc_SpuGetVoiceStartAddr(CPUState* cpu) { cpu->gpr[2] = 0; }
void herc_SpuRead(CPUState* cpu)              { cpu->gpr[2] = cpu->gpr[5]; }
void herc_SpuSetNoiseVoice(CPUState* cpu)     { cpu->gpr[2] = 0; }