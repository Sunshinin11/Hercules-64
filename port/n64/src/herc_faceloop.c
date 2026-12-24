/* engine1 800459D4: lacos de faces (POLY_FT4 e POLY_GT4) do objeto, transcritos do codigo recompilado
 * (blocos 80045B94..80045F70) para C nativo compacto. Mesmas leituras/escritas na RAM guest e mesma ordem de
 * primitivas registradas; so saem as escritas mortas do quadro de pilha (area da face em sp+16/+20, lida em
 * seguida) e os acessos ao scratchpad passam a ser direto (endereco 0x1F800040 + indice fixo).
 * tools/engine1-faceloop.awk desvia o bloco 80045B94 para ca; -DHERC_NO_FACELOOP volta ao codigo recompilado. */
#include "herc_native_mesh.h"

#define SPAD(off) (*(const uint32_t *)((const uint8_t *)g_n64_scratchpad + 0x40u + (off)))

/* caminho frio: a OT nativa recusou o registro (pool cheio ou -DHERC_NATIVE_OT_CHECK); grava o pacote PS1 como o codigo original */
static __attribute__((noinline, cold)) void ft4_packet(uint32_t r8, uint32_t r7, uint32_t r9, uint32_t r12, uint32_t r13,
        uint32_t r14, uint32_t r15, uint32_t xy0, uint32_t xy1, uint32_t xy2, uint32_t xy3, uint32_t flags) {
    n64_mem_write_u32(r8 + 8, xy0);
    n64_mem_write_u32(r8 + 16, xy1);
    n64_mem_write_u32(r8 + 24, xy2);
    n64_mem_write_u32(r7 - 4, xy3);
    n64_mem_write_u32(r7 - 32, r9 | ((flags & 0x20u) << 20));
    {
        uint32_t r6 = n64_mem_read_u32(r12 + 4);
        uint32_t slot = r15 - ((r6 >> 24) << 2);
        n64_mem_write_u32(r8, n64_mem_read_u32(slot) + 0x09000000u);
        n64_mem_write_u32(slot, (r8 << 8) >> 8);
        uint32_t r4 = r6 | 0xFF00u;
        if ((flags & 0x80u) == 0u) {
            uint32_t t = r14 + (r6 & 0xFFFFu);
            uint32_t a = n64_mem_read_u32(t), b = n64_mem_read_u32(t + 4), c = n64_mem_read_u32(t + 8);
            n64_mem_write_u16(r7 - 8, (uint16_t)c);
            n64_mem_write_u32(r7 - 24, a | r13);
            n64_mem_write_u32(r7 - 16, b);
            n64_mem_write_u16(r7, (uint16_t)(c >> 16));
        } else {
            uint32_t r3 = r4 & 0xFFFFu;
            n64_mem_write_u32(r7 - 24, r3 | r13);
            n64_mem_write_u32(r7 - 16, r3 | 0x009C0000u);
            n64_mem_write_u16(r7 - 8, (uint16_t)r4);
            n64_mem_write_u16(r7, (uint16_t)r4);
        }
    }
}

static __attribute__((noinline, cold)) void gt4_packet(uint32_t r8, uint32_t r7, uint32_t r12, uint32_t r13, uint32_t r14,
        uint32_t r15, uint32_t xy0, uint32_t xy1, uint32_t xy2, uint32_t v0, uint32_t v1, uint32_t v2, uint32_t v3, uint32_t flags) {
    n64_mem_write_u32(r8 + 8, xy0);
    n64_mem_write_u32(r8 + 20, xy1);
    n64_mem_write_u32(r8 + 32, xy2);
    n64_mem_write_u32(r7 - 4, n64_mem_read_u32(v3));
    {
        uint32_t c = n64_mem_read_u32(v0 + 4) | ((uint32_t)(((int32_t)(flags & 0x20u) >> 4) | 0x3Cu) << 24);
        n64_mem_write_u32(r7 - 44, c);
        n64_mem_write_u32(r7 - 32, n64_mem_read_u32(v1 + 4));
        n64_mem_write_u32(r7 - 20, n64_mem_read_u32(v2 + 4));
        n64_mem_write_u32(r7 - 8, n64_mem_read_u32(v3 + 4));
    }
    {
        uint32_t r6 = n64_mem_read_u32(r12 + 4);
        uint32_t slot = r15 - ((r6 >> 24) << 2);
        n64_mem_write_u32(r8, n64_mem_read_u32(slot) + 0x0C000000u);
        n64_mem_write_u32(slot, (r8 << 8) >> 8);
        uint32_t r4 = r6 | 0xFF00u;
        if ((flags & 0x80u) == 0u) {
            uint32_t t = r14 + (r6 & 0xFFFFu);
            uint32_t a = n64_mem_read_u32(t), b = n64_mem_read_u32(t + 4), c = n64_mem_read_u32(t + 8);
            n64_mem_write_u16(r7 - 12, (uint16_t)c);
            n64_mem_write_u32(r7 - 36, a | r13);
            n64_mem_write_u32(r7 - 24, b);
            n64_mem_write_u16(r7, (uint16_t)(c >> 16));
        } else {
            uint32_t r3 = r4 & 0xFFFFu;
            n64_mem_write_u32(r7 - 36, r3 | r13);
            n64_mem_write_u32(r7 - 24, r3 | 0x009C0000u);
            n64_mem_write_u16(r7 - 12, (uint16_t)r4);
            n64_mem_write_u16(r7, (uint16_t)r4);
        }
    }
}

void herc_face_loops(uint32_t obj, uint32_t r12, uint32_t cnt, uint32_t mode) {
    r12 -= 4u;
    int32_t depth = (int16_t)n64_mem_read_u16(obj + 16);
    uint32_t r8 = n64_mem_read_u32(0x800748ACu);
    uint32_t ot = n64_mem_read_u32(0x80074940u);
    uint32_t shift = n64_mem_read_u8(obj + 38) & 31u;
    uint32_t r14 = n64_mem_read_u32(0x80073BECu);
    uint32_t r15 = ot + (uint32_t)((0x4FF - depth) * 4 + 136);
    int32_t lvl = (int32_t)((uint32_t)(depth - 64)) >> shift;
    int32_t lim;
    if (lvl < 0) {
        lim = 0;
    } else {
        lim = (int32_t)n64_mem_read_u8(obj + 39);
        if (!(lim < lvl)) lim = lvl;
    }
    uint32_t r13 = ((uint32_t)(lim << 6) + 30768u) << 16;
    const uint32_t sflag = n64_mem_read_u8(obj + 36);

    if (mode == 0u) {
        uint32_t m = n64_mem_read_u16(obj + 44);
        uint32_t tab = 0x80069F20u + ((m & 7u) << 8) + ((m >> 4) & 0x3FCu);
        uint32_t r9 = n64_mem_read_u32(tab) | 0x2C000000u;
        uint32_t r7 = r8 + 36u;
        r12 += 8u;
        do {
            uint32_t r5 = n64_mem_read_u32(r12);
            uint32_t xy0 = SPAD((r5 << 3) & 0x1F8u);
            int32_t s = (int32_t)r5 >> 3;
            uint32_t xy1 = SPAD((uint32_t)s & 0x1F8u);
            s >>= 6;
            uint32_t xy2 = SPAD((uint32_t)s & 0x1F8u);
            s >>= 6;
            uint32_t area = herc_screen_face_area(xy0, xy1, xy2);
            uint32_t xy3 = SPAD((uint32_t)s & 0x1F8u);
            uint32_t flags = (uint32_t)(s >> 9);
            if (sflag == 0u ? ((int32_t)area < 0) : ((int32_t)area > 0)) goto ft4_next;
            if (herc_native_mesh_ft4(xy0, xy1, xy2, xy3, flags, r8, r9, r12, r13, r14, r15)) {
                r7 += 40u; r8 += 40u;
                goto ft4_next;
            }
            ft4_packet(r8, r7, r9, r12, r13, r14, r15, xy0, xy1, xy2, xy3, flags);
            r7 += 40u; r8 += 40u;
        ft4_next:
            r12 += 8u;
        } while (--cnt != 0u);
    } else if (mode == 1u) {
        uint32_t r7 = r8 + 48u;
        r12 += 8u;
        do {
            uint32_t r5 = n64_mem_read_u32(r12);
            uint32_t i0 = (r5 & 0x3Fu) << 3;
            int32_t s = (int32_t)r5 >> 3;
            uint32_t i1 = (uint32_t)s & 0x1F8u;
            s >>= 6;
            uint32_t i2 = (uint32_t)s & 0x1F8u;
            s >>= 6;
            uint32_t xy0 = SPAD(i0), xy1 = SPAD(i1), xy2 = SPAD(i2);
            uint32_t area = herc_screen_face_area(xy0, xy1, xy2);
            uint32_t i3 = (uint32_t)s & 0x1F8u;
            uint32_t flags = (uint32_t)(s >> 9);
            uint32_t v0 = 0x1F800040u + i0, v1 = 0x1F800040u + i1, v2 = 0x1F800040u + i2, v3 = 0x1F800040u + i3;
            if (sflag == 0u ? ((int32_t)area < 0) : ((int32_t)area > 0)) goto gt4_next;
            if (herc_native_mesh_gt4(xy0, xy1, xy2, v3, flags, v0, r8, v1, v2, r12, r13, r14, r15)) {
                r7 += 52u; r8 += 52u;
                goto gt4_next;
            }
            gt4_packet(r8, r7, r12, r13, r14, r15, xy0, xy1, xy2, v0, v1, v2, v3, flags);
            r7 += 52u; r8 += 52u;
        gt4_next:
            r12 += 8u;
        } while (--cnt != 0u);
    }
    n64_mem_write_u32(0x800748ACu, r8);
}
