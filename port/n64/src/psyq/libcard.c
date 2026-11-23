/* port/n64/src/psyq/libcard.c - PsyQ LIBCARD implementation for N64 */
#include <stdio.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"

void herc_InitCARD(CPUState* cpu) {
    HLOG("[PSYQ] InitCARD(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 1; /* Clean return */
}

void herc_StartCARD(CPUState* cpu) {
    HLOG("[PSYQ] StartCARD()\n");
    cpu->gpr[2] = 1;
}

void herc_StopCARD(CPUState* cpu) {
    HLOG("[PSYQ] StopCARD()\n");
    cpu->gpr[2] = 1;
}

void herc__bu_init(CPUState* cpu) {
    HLOG("[PSYQ] _bu_init()\n");
    cpu->gpr[2] = 1;
}

/* [TEMP] Cartao de memoria ausente: cada comando responde com TIMEOUT (sem cartao).
 * Os saves vao para a SRAM em fase propria. Classes: HwCARD 0xF0000011, SwCARD 0xF4000001; EvSpTIMEOUT 0x0100. */
extern void herc_event_post(uint32_t class_desc, uint32_t spec);
static void card_no_card(CPUState* cpu, const char* name) {
    HLOG("[TEMP] cartao ausente: %s\n", name);
    herc_event_post(0xF0000011u, 0x0100u);
    herc_event_post(0xF4000001u, 0x0100u);
    cpu->gpr[2] = 1;
}
void herc__card_info(CPUState* cpu)  { card_no_card(cpu, "_card_info"); }
void herc__card_load(CPUState* cpu)  { card_no_card(cpu, "_card_load"); }
void herc__card_read(CPUState* cpu)  { card_no_card(cpu, "_card_read"); }
void herc__card_write(CPUState* cpu) { card_no_card(cpu, "_card_write"); }
void herc__card_clear(CPUState* cpu) { card_no_card(cpu, "_card_clear"); }
void herc__new_card(CPUState* cpu)   { HLOG("[TEMP] cartao ausente: _new_card\n"); cpu->gpr[2] = 0; }
void herc_InitCARD2(CPUState* cpu)   { HLOG("[PSYQ] InitCARD2\n");  cpu->gpr[2] = 1; }
void herc_StartCARD2(CPUState* cpu)  { HLOG("[PSYQ] StartCARD2\n"); cpu->gpr[2] = 1; }
void herc_StopCARD2(CPUState* cpu)   { HLOG("[PSYQ] StopCARD2\n");  cpu->gpr[2] = 1; }
/* Arquivos do cartao (BIOS): sem cartao, falham */
void herc_open(CPUState* cpu)      { HLOG("[TEMP] cartao ausente: open\n");      cpu->gpr[2] = (uint32_t)-1; }
void herc_close(CPUState* cpu)     { HLOG("[TEMP] cartao ausente: close\n");     cpu->gpr[2] = (uint32_t)-1; }
void herc_read(CPUState* cpu)      { HLOG("[TEMP] cartao ausente: read\n");      cpu->gpr[2] = (uint32_t)-1; }
void herc_write(CPUState* cpu)     { HLOG("[TEMP] cartao ausente: write\n");     cpu->gpr[2] = (uint32_t)-1; }
void herc_format(CPUState* cpu)    { HLOG("[TEMP] cartao ausente: format\n");    cpu->gpr[2] = 0; }
void herc_erase(CPUState* cpu)     { HLOG("[TEMP] cartao ausente: erase\n");     cpu->gpr[2] = 0; }
void herc_firstfile(CPUState* cpu) { HLOG("[TEMP] cartao ausente: firstfile\n"); cpu->gpr[2] = 0; }
void herc_nextfile(CPUState* cpu)  { HLOG("[TEMP] cartao ausente: nextfile\n");  cpu->gpr[2] = 0; }