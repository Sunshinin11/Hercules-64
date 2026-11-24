/* Substituicoes NATIVAS de funcoes quentes do jogo (identificadas pelo perfil por funcao, HERC_PROF).
 * Cada uma reproduz EXATAMENTE a funcao recompilada (mesmos acessos a memoria, mesmos registradores de saida), mas
 * sem o custo do codigo gerado (estado do CPU em memoria, chamadas a funcoes da GTE por registrador). A troca e
 * feita na tabela de despacho da imagem correspondente pelo Makefile (so a imagem engine1, 0x80046318). */
#include <string.h>
#include "n64_rt.h"
#include "n64_gte.h"

extern void n64_gte_rtps(void);

/* Escrita/leitura direta no scratchpad do PS1 (mesma convencao de n64_mem_*: palavras trocadas) */
static inline void sp_write_u16(uint32_t addr, uint16_t v) { *(uint16_t*)((uint8_t*)g_n64_scratchpad + ((addr & 0x3FFu) ^ 2u)) = v; }
static inline void sp_write_u32(uint32_t addr, uint32_t v) { *(uint32_t*)((uint8_t*)g_n64_scratchpad + (addr & 0x3FCu)) = v; }
static inline uint32_t sp_read_u32(uint32_t addr) { return *(const uint32_t*)((const uint8_t*)g_n64_scratchpad + (addr & 0x3FCu)); }

/* engine1 0x80046318: para cada vertice empacotado (x:int8, y:bits 8..23, z:int8 do topo) transforma pela GTE (RTPS)
 * e grava o SXY2 no scratchpad. a0 = vertices (words), a1 = estrutura (byte +36 = espelhar x), a2 = quantidade (>= 1). */
void herc_native_80046318(CPUState *cpu) {
    uint32_t a0 = cpu->gpr[4], a1 = cpu->gpr[5], a2 = cpu->gpr[6];
    const uint32_t mirror = n64_mem_read_u8(a1 + 36);
    uint32_t r3 = n64_mem_read_u32(a0);
    a0 += 4;
    uint32_t r7 = 0x1F800040u, r5 = 0x1F800044u, r2 = mirror;
    uint32_t r8 = cpu->gpr[8];
    if (mirror) {
        do {
            r2 = (uint32_t)(int32_t)(int8_t)(r3 & 0xFFu);
            sp_write_u16(r7, (uint16_t)r2);
            r2 = (uint32_t)((int32_t)r3 >> 8);
            sp_write_u16(r5 - 2, (uint16_t)r2);
            r2 = (uint32_t)((int32_t)r3 >> 24);
            sp_write_u16(r5, (uint16_t)r2);
            { const uint32_t w0 = sp_read_u32(r7), w1 = sp_read_u32(r7 + 4);
              g_gte.V0[0] = (int16_t)(w0 & 0xFFFFu); g_gte.V0[1] = (int16_t)(w0 >> 16); g_gte.V0[2] = (int16_t)(w1 & 0xFFFFu); }
            n64_gte_rtps();
            r3 = n64_mem_read_u32(a0); a0 += 4;
            sp_write_u32(r5, 0);
            sp_write_u32(r7, (uint32_t)g_gte.SXY[2]);
            r5 += 8; a2 -= 1; r7 += 8;
        } while (a2 != 0);
    } else {
        r8 = 0x40u;
        do {
            r2 = r8 - (uint32_t)(int32_t)(int8_t)(r3 & 0xFFu);
            sp_write_u16(r7, (uint16_t)r2);
            r2 = (uint32_t)((int32_t)r3 >> 8);
            sp_write_u16(r5 - 2, (uint16_t)r2);
            r2 = (uint32_t)((int32_t)r3 >> 24);
            sp_write_u16(r5, (uint16_t)r2);
            { const uint32_t w0 = sp_read_u32(r7), w1 = sp_read_u32(r7 + 4);
              g_gte.V0[0] = (int16_t)(w0 & 0xFFFFu); g_gte.V0[1] = (int16_t)(w0 >> 16); g_gte.V0[2] = (int16_t)(w1 & 0xFFFFu); }
            n64_gte_rtps();
            r3 = n64_mem_read_u32(a0); a0 += 4;
            sp_write_u32(r5, 0);
            sp_write_u32(r7, (uint32_t)g_gte.SXY[2]);
            r5 += 8; a2 -= 1; r7 += 8;
        } while (a2 != 0);
    }
    cpu->gpr[2] = r2; cpu->gpr[3] = r3; cpu->gpr[4] = a0; cpu->gpr[5] = r5; cpu->gpr[6] = a2; cpu->gpr[7] = r7; cpu->gpr[8] = r8;
    cpu->pc = cpu->gpr[31];
}
