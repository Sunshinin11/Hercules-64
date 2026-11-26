/* port/n64/src/psyq/libc.c - PsyQ LIBC implementation for N64 */
#include <stdio.h>
#include <string.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"

/* memset: word-aligned fast path + word-native byte helper */
void herc_memset(CPUState* cpu) {
    uint32_t dst = cpu->gpr[4];
    uint8_t  val = (uint8_t)cpu->gpr[5];
    uint32_t len = cpu->gpr[6];
    uint32_t p = dst;

    HLOG("[PSYQ] memset(0x%08lX, %u, %lu)\n", (unsigned long)dst, (unsigned)val, (unsigned long)len);
    n64_notify_mem_write(dst, len);

    while ((p & 3u) && len > 0) {
        n64_mem_write_u8(p, val);
        p++;
        len--;
    }
    if (len >= 4) {
        uint32_t w = ((uint32_t)val) | (((uint32_t)val) << 8) |
                     (((uint32_t)val) << 16) | (((uint32_t)val) << 24);
        while (len >= 4) {
            n64_mem_write_u32(p, w);
            p += 4;
            len -= 4;
        }
    }
    while (len > 0) {
        n64_mem_write_u8(p, val);
        p++;
        len--;
    }
    cpu->gpr[2] = dst;
}

/* memcpy: word-aligned fast path + word-native byte helper */
void herc_memcpy(CPUState* cpu) {
    uint32_t dst = cpu->gpr[4];
    uint32_t src = cpu->gpr[5];
    uint32_t len = cpu->gpr[6];

    HLOG("[PSYQ] memcpy(0x%08lX, 0x%08lX, %lu)\n", (unsigned long)dst, (unsigned long)src, (unsigned long)len);
    n64_notify_mem_write(dst, len);

    if (((dst | src) & 3u) == 0) {
        uint32_t d = dst;
        uint32_t s = src;
        while (len >= 4) {
            n64_mem_write_u32(d, n64_mem_read_u32(s));
            d += 4;
            s += 4;
            len -= 4;
        }
        while (len > 0) {
            n64_mem_write_u8(d, n64_mem_read_u8(s));
            d++;
            s++;
            len--;
        }
    } else {
        for (uint32_t i = 0; i < len; i++) {
            n64_mem_write_u8(dst + i, n64_mem_read_u8(src + i));
        }
    }
    cpu->gpr[2] = dst;
}

/* memmove: overlap-safe copy */
void herc_memmove(CPUState* cpu) {
    uint32_t dst = cpu->gpr[4];
    uint32_t src = cpu->gpr[5];
    uint32_t len = cpu->gpr[6];

    HLOG("[PSYQ] memmove(0x%08lX, 0x%08lX, %lu)\n", (unsigned long)dst, (unsigned long)src, (unsigned long)len);
    n64_notify_mem_write(dst, len);

    if (dst > src && dst < src + len) {
        for (int32_t i = (int32_t)len - 1; i >= 0; i--) {
            n64_mem_write_u8(dst + (uint32_t)i, n64_mem_read_u8(src + (uint32_t)i));
        }
    } else {
        herc_memcpy(cpu);
    }
    uint32_t caller = cpu->gpr[31];
    if (caller == 0x80013074u || (caller == 0x80043C28u && g_n64_engine == 1) ||
        (caller == 0x80049608u && g_n64_engine == 2))
        n64_record_image_relocation(dst, src, len);
    cpu->gpr[2] = dst;
}

/* strcat: byte-by-byte string concatenation */
void herc_strcat(CPUState* cpu) {
    uint32_t dst = cpu->gpr[4];
    uint32_t src = cpu->gpr[5];
    uint32_t d = dst;
    while (n64_mem_read_u8(d) != 0) {
        d++;
    }
    uint32_t s = src;
    uint8_t c;
    do {
        c = n64_mem_read_u8(s++);
        n64_mem_write_u8(d++, c);
    } while (c != 0);
    cpu->gpr[2] = dst;
}

/* rand: standard PS1 linear congruential generator */
static uint32_t s_rand_seed = 1;

void herc_rand(CPUState* cpu) {
    s_rand_seed = s_rand_seed * 1103515245u + 12345u;
    cpu->gpr[2] = (s_rand_seed >> 16) & 0x7FFFu;
}

/* srand */
void herc_srand(CPUState* cpu) {
    s_rand_seed = cpu->gpr[4];
    HLOG("[PSYQ] srand(0x%08lX)\n", (unsigned long)s_rand_seed);
}
