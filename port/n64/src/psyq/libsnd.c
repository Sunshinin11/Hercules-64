/* port/n64/src/psyq/libsnd.c - PsyQ LIBSND implementation for N64 */
#include <stdio.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"
#include "herc_sound.h"

void herc_SsInit(CPUState* cpu) {
    HLOG("[PSYQ] SsInit()\n");
    cpu->gpr[2] = 0;
}

void herc_SsSetTickMode(CPUState* cpu) {
    /* Uses 60 ticks/s as instructed */
    HLOG("[PSYQ] SsSetTickMode(%ld) (using 60 ticks/s)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SsSetMVol(CPUState* cpu) {
    herc_sound_set_volume((short)cpu->gpr[4], (short)cpu->gpr[5]);
    HLOG("[PSYQ] SsSetMVol(vol_l=%ld, vol_r=%ld)\n", (long)cpu->gpr[4], (long)cpu->gpr[5]);
    cpu->gpr[2] = 0;
}

void herc_SsSeqPause(CPUState* cpu) {
    herc_music_pause((short)cpu->gpr[4]);
    HLOG("[PSYQ] SsSeqPause(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SsSeqReplay(CPUState* cpu) {
    herc_music_replay((short)cpu->gpr[4]);
    HLOG("[PSYQ] SsSeqReplay(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SsQuit(CPUState* cpu) {
    herc_sound_suspend();
    HLOG("[PSYQ] SsQuit()\n");
    cpu->gpr[2] = 0;
}

void herc_SsSetTableSize(CPUState* cpu) {
    HLOG("[PSYQ] SsSetTableSize(table=0x%08lX, vag=%d, seq=%d)\n",
           (unsigned long)cpu->gpr[4], (int)cpu->gpr[5], (int)cpu->gpr[6]);
    cpu->gpr[2] = 0;
}

void herc_SsUtSetReverbType(CPUState* cpu) {
    HLOG("[PSYQ] SsUtSetReverbType(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SsUtGetReverbType(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SsUtSetReverbDepth(CPUState* cpu) {
    HLOG("[PSYQ] SsUtSetReverbDepth(left=%ld, right=%ld)\n", (long)cpu->gpr[4], (long)cpu->gpr[5]);
    cpu->gpr[2] = 0;
}

void herc_SsUtSetReverbFeedback(CPUState* cpu) {
    HLOG("[PSYQ] SsUtSetReverbFeedback(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SsUtSetReverbDelay(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SsUtSetVagAtr(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SsUtGetVagAtr(CPUState* cpu) {
    unsigned tone = (uint16_t)cpu->gpr[6];
    cpu->gpr[2] = herc_sound_get_attribute((uint16_t)cpu->gpr[4], (uint16_t)cpu->gpr[5],
                                          tone, cpu->gpr[7]) ? 0 : (uint32_t)-1;
}

/* Callback de tick do som: o jogo roda a logica de musica/efeitos nele. A PsyQ o chama a 60 ticks/s;
 * herc_VSync o dispara via herc_snd_tick() (2 ticks por VSync(0) de 30 quadros/s). */
static uint32_t s_snd_tick_cb = 0;
void herc_SsSetTickCallback(CPUState* cpu) {
    s_snd_tick_cb = cpu->gpr[4];
    HLOG("[PSYQ] SsSetTickCallback(0x%08lX)\n", (unsigned long)s_snd_tick_cb);
    cpu->gpr[2] = 0;
}
uint32_t herc_snd_tick_callback(void) { return s_snd_tick_cb; }

void herc_SsEnd(CPUState* cpu) {
    HLOG("[PSYQ] SsEnd()\n");
    cpu->gpr[2] = 0;
}

void herc_SsStart2(CPUState* cpu) {
    HLOG("[PSYQ] SsStart2()\n");
    cpu->gpr[2] = 0;
}

void herc_SsSeqOpen(CPUState* cpu) {
    HLOG("[PSYQ] SsSeqOpen(addr=0x%08lX, vab=%ld)\n", (unsigned long)cpu->gpr[4], (long)cpu->gpr[5]);
    cpu->gpr[2] = (uint32_t)herc_music_open(cpu->gpr[4], (short)cpu->gpr[5]);
}

void herc_SsSeqClose(CPUState* cpu) {
    herc_music_close((short)cpu->gpr[4]);
    HLOG("[PSYQ] SsSeqClose(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SsSeqPlay(CPUState* cpu) {
    herc_music_play((short)cpu->gpr[4], (short)cpu->gpr[6] == 0);
    HLOG("[PSYQ] SsSeqPlay(%ld, %ld, %ld)\n", (long)cpu->gpr[4], (long)cpu->gpr[5], (long)cpu->gpr[6]);
    cpu->gpr[2] = 0;
}

void herc_SsSeqStop(CPUState* cpu) {
    herc_music_stop((short)cpu->gpr[4]);
    HLOG("[PSYQ] SsSeqStop(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SsSeqSetVol(CPUState* cpu) {
    herc_music_volume((short)cpu->gpr[4], (short)cpu->gpr[5], (short)cpu->gpr[6]);
    cpu->gpr[2] = 0;
}

void herc_SsSeqGetVol(CPUState* cpu) {
    unsigned left = 0, right = 0;
    bool ok = herc_music_get_volume((short)cpu->gpr[4], &left, &right);
    if (cpu->gpr[5]) n64_mem_write_u16(cpu->gpr[5], (uint16_t)left);
    if (cpu->gpr[6]) n64_mem_write_u16(cpu->gpr[6], (uint16_t)right);
    cpu->gpr[2] = ok ? ((left << 8) | right) : (uint32_t)-1;
}

void herc_SsSepOpen(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SsSepClose(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SsSepPlay(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SsSepStop(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SsSepPause(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SsSepReplay(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SsSepSetVol(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SsVabOpenHeadSticky(CPUState* cpu) {
    short vab_id = (short)cpu->gpr[5];
    herc_sound_open_bank(vab_id, cpu->gpr[4]);
    HLOG("[PSYQ] SsVabOpenHeadSticky(addr=0x%08lX, vab=%d, sb=0x%08lX) -> %d\n",
           (unsigned long)cpu->gpr[4], (int)vab_id, (unsigned long)cpu->gpr[6], (int)vab_id);
    cpu->gpr[2] = (uint32_t)(uint16_t)vab_id;
}

void herc_SsVabOpenHead(CPUState* cpu) {
    short vab_id = (short)cpu->gpr[5];
    herc_sound_open_bank(vab_id, cpu->gpr[4]);
    HLOG("[PSYQ] SsVabOpenHead(addr=0x%08lX, vab=%d) -> %d\n",
           (unsigned long)cpu->gpr[4], (int)vab_id, (int)vab_id);
    cpu->gpr[2] = (uint32_t)(uint16_t)vab_id;
}

void herc_SsVabOpenHeadWithMode(CPUState* cpu) {
    short vab_id = (short)cpu->gpr[5];
    herc_sound_open_bank(vab_id, cpu->gpr[4]);
    HLOG("[PSYQ] SsVabOpenHeadWithMode(addr=0x%08lX, vab=%d) -> %d\n",
           (unsigned long)cpu->gpr[4], (int)vab_id, (int)vab_id);
    cpu->gpr[2] = (uint32_t)(uint16_t)vab_id;
}

void herc_SsVabTransBody(CPUState* cpu) {
    herc_sound_load_bank((short)cpu->gpr[5], cpu->gpr[4]);
    HLOG("[PSYQ] SsVabTransBody(addr=0x%08lX, vab=%ld)\n", (unsigned long)cpu->gpr[4], (long)cpu->gpr[5]);
    cpu->gpr[2] = cpu->gpr[5];
}

void herc_SsVabTransCompleted(CPUState* cpu) {
    cpu->gpr[2] = 1; /* 1 = completed */
}

void herc_SsVabClose(CPUState* cpu) {
    herc_sound_close_bank((short)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SsUtKeyOn(CPUState* cpu) {
    uint32_t stack = cpu->gpr[29];
    cpu->gpr[2] = (uint32_t)herc_sound_key_on((short)cpu->gpr[4], (short)cpu->gpr[5],
                                            (short)cpu->gpr[6], (short)cpu->gpr[7],
                                            (short)n64_mem_read_u32(stack + 16),
                                            (short)n64_mem_read_u32(stack + 20),
                                            (short)n64_mem_read_u32(stack + 24), -1);
}

void herc_SsUtKeyOff(CPUState* cpu) {
    bool stopped = herc_sound_key_off((short)cpu->gpr[4], (short)cpu->gpr[5],
                                      (short)cpu->gpr[6], (short)cpu->gpr[7],
                                      (short)n64_mem_read_u32(cpu->gpr[29] + 16));
    cpu->gpr[2] = stopped ? cpu->gpr[4] : (uint32_t)-1;
}

void herc_SsUtKeyOnV(CPUState* cpu) {
    uint32_t stack = cpu->gpr[29];
    cpu->gpr[2] = (uint32_t)herc_sound_key_on((short)cpu->gpr[5], (short)cpu->gpr[6],
                                            (short)cpu->gpr[7], (short)n64_mem_read_u32(stack + 16),
                                            (short)n64_mem_read_u32(stack + 20),
                                            (short)n64_mem_read_u32(stack + 24),
                                            (short)n64_mem_read_u32(stack + 28), (short)cpu->gpr[4]);
}

void herc_SsUtKeyOffV(CPUState* cpu) {
    herc_sound_stop_voice((short)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_SsUtFlush(CPUState* cpu) {
    herc_sound_poll();
    cpu->gpr[2] = 0;
}

void herc_SsStart(CPUState* cpu) {
    HLOG("[PSYQ] SsStart()\n");
    cpu->gpr[2] = 0;
}

void herc_SsUtReverbOff(CPUState* cpu) {
    HLOG("[PSYQ] SsUtReverbOff()\n");
    cpu->gpr[2] = 0;
}

void herc_SsUtReverbOn(CPUState* cpu) {
    HLOG("[PSYQ] SsUtReverbOn()\n");
    cpu->gpr[2] = 0;
}


/* Remaining entry points from PsyQ's sequencer and voice API. */
void herc_SsSeqCalledTbyT(CPUState* cpu)   { cpu->gpr[2] = 0; }
void herc_SsUtGetDetVVol(CPUState* cpu) {
    int left = 0, right = 0;
    bool ok = herc_sound_get_voice_volume((short)cpu->gpr[4], &left, &right);
    if (cpu->gpr[5]) n64_mem_write_u16(cpu->gpr[5], (uint16_t)(int16_t)left);
    if (cpu->gpr[6]) n64_mem_write_u16(cpu->gpr[6], (uint16_t)(int16_t)right);
    cpu->gpr[2] = ok ? 0 : (uint32_t)-1;
}
void herc_SsUtSetDetVVol(CPUState* cpu) {
    herc_sound_set_voice_volume((short)cpu->gpr[4], (short)cpu->gpr[5], (short)cpu->gpr[6]);
    cpu->gpr[2] = 0;
}
void herc_SsUtGetVVol(CPUState* cpu) {
    int left = 0, right = 0;
    bool ok = herc_sound_get_voice_volume((short)cpu->gpr[4], &left, &right);
    if (cpu->gpr[5]) n64_mem_write_u16(cpu->gpr[5], (uint16_t)(int16_t)left);
    if (cpu->gpr[6]) n64_mem_write_u16(cpu->gpr[6], (uint16_t)(int16_t)right);
    cpu->gpr[2] = ok ? 0 : (uint32_t)-1;
}
void herc_SsUtSetVVol(CPUState* cpu) {
    herc_sound_set_voice_volume((short)cpu->gpr[4], (short)cpu->gpr[5], (short)cpu->gpr[6]);
    cpu->gpr[2] = 0;
}
void herc_SsUtGetProgAtr(CPUState* cpu) {
    cpu->gpr[2] = herc_sound_get_attribute((uint16_t)cpu->gpr[4], (uint16_t)cpu->gpr[5],
                                          -1, cpu->gpr[6]) ? 0 : (uint32_t)-1;
}
void herc_SsUtGetVBaddrInSB(CPUState* cpu) { HLOG("[TEMP] audio mudo: SsUtGetVBaddrInSB\n"); cpu->gpr[2] = 0; }