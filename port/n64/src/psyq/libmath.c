/* port/n64/src/psyq/libmath.c - PsyQ LIBMATH implementation for N64 */
#include <stdio.h>
#include <string.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"

/* Double helpers (PS1 MIPS O32 little-endian register pairs: low in even, high in odd) */
static inline double psx_get_double(uint32_t lo, uint32_t hi) {
    uint64_t u = ((uint64_t)hi << 32) | (uint64_t)lo;
    double d;
    memcpy(&d, &u, sizeof(double));
    return d;
}

static inline void psx_set_double(double d, uint32_t* lo, uint32_t* hi) {
    uint64_t u;
    memcpy(&u, &d, sizeof(double));
    *lo = (uint32_t)u;
    *hi = (uint32_t)(u >> 32);
}

void herc___adddf3(CPUState* cpu) {
    double a = psx_get_double(cpu->gpr[4], cpu->gpr[5]);
    double b = psx_get_double(cpu->gpr[6], cpu->gpr[7]);
    double r = a + b;
    psx_set_double(r, &cpu->gpr[2], &cpu->gpr[3]);
}

void herc___muldf3(CPUState* cpu) {
    double a = psx_get_double(cpu->gpr[4], cpu->gpr[5]);
    double b = psx_get_double(cpu->gpr[6], cpu->gpr[7]);
    double r = a * b;
    psx_set_double(r, &cpu->gpr[2], &cpu->gpr[3]);
}

void herc___fixdfsi(CPUState* cpu) {
    double a = psx_get_double(cpu->gpr[4], cpu->gpr[5]);
    cpu->gpr[2] = (uint32_t)(int32_t)a;
}

void herc___floatsidf(CPUState* cpu) {
    int32_t i = (int32_t)cpu->gpr[4];
    double r = (double)i;
    psx_set_double(r, &cpu->gpr[2], &cpu->gpr[3]);
}
