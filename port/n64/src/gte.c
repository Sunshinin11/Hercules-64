#include <string.h>
#include <stdio.h>
#include "n64_rt.h"
#include "n64_gte.h"

N64_GTE g_gte;

/* PSX GTE Flag bit definitions */
#define FLAG_MAC1_POS   (1u << 30)
#define FLAG_MAC2_POS   (1u << 29)
#define FLAG_MAC3_POS   (1u << 28)
#define FLAG_MAC1_NEG   (1u << 27)
#define FLAG_MAC2_NEG   (1u << 26)
#define FLAG_MAC3_NEG   (1u << 25)
#define FLAG_IR1_SAT    (1u << 24)
#define FLAG_IR2_SAT    (1u << 23)
#define FLAG_IR3_SAT    (1u << 22)
#define FLAG_COLOR_R    (1u << 21)
#define FLAG_COLOR_G    (1u << 20)
#define FLAG_COLOR_B    (1u << 19)
#define FLAG_SZ3_OTZ    (1u << 18)
#define FLAG_DIV_OVF    (1u << 17)
#define FLAG_MAC0_POS   (1u << 16)
#define FLAG_MAC0_NEG   (1u << 15)
#define FLAG_SX2_SAT    (1u << 14)
#define FLAG_SY2_SAT    (1u << 13)
#define FLAG_IR0_SAT    (1u << 12)
#define FLAG_ERROR_MASK 0x7F87E000u
#define FLAG_ERROR_BIT  0x80000000u

static uint8_t s_gte_div_table[0x101];
static bool s_gte_div_table_init = false;

static void gte_init_div_table(void) {
    for (uint32_t divisor = 0x8000; divisor < 0x10000; divisor += 0x80) {
        uint32_t xa = 512;
        for (unsigned i = 1; i < 5; i++) {
            xa = (xa * (1024u * 512u - ((divisor >> 7) * xa))) >> 18;
        }
        s_gte_div_table[(divisor >> 7) & 0xFF] = (uint8_t)(((xa + 1) >> 1) - 0x101);
    }
    s_gte_div_table[0x100] = s_gte_div_table[0xFF];
    s_gte_div_table_init = true;
}

static inline int32_t gte_calc_recip(uint16_t divisor) {
    int32_t x = 0x101 + s_gte_div_table[(((divisor & 0x7FFF) + 0x40) >> 7)];
    int32_t tmp = (((int32_t)divisor * -x) + 0x80) >> 8;
    int32_t tmp2 = ((x * (131072 + tmp)) + 0x80) >> 8;
    return tmp2;
}

static inline unsigned gte_clz16(uint16_t v) {
    unsigned n = 0;
    for (int b = 15; b >= 0; --b) {
        if (v & (1u << b)) break;
        ++n;
    }
    return n;
}

static int32_t gte_divide(uint16_t H, uint16_t SZ3, uint32_t* FLAG) {
    if (__builtin_expect(!s_gte_div_table_init, 0)) {
        gte_init_div_table();
    }
    if ((uint32_t)SZ3 * 2 <= (uint32_t)H) {
        *FLAG |= FLAG_DIV_OVF;
        return 0x1FFFF;
    }
    unsigned shift_bias = gte_clz16(SZ3);
    uint32_t dividend = (uint32_t)H << shift_bias;
    uint32_t divisor = (uint32_t)SZ3 << shift_bias;
    uint32_t result = (uint32_t)(((uint64_t)dividend *
                                  (uint32_t)gte_calc_recip((uint16_t)(divisor | 0x8000)) + 32768) >> 16);
    if (result > 0x1FFFF) result = 0x1FFFF;
    return (int32_t)result;
}

static inline void check_mac_overflow(int64_t val, int mac_num) {
    if (val < -0x80000000000LL) {
        g_gte.FLAG |= (1u << (28 - mac_num));
    } else if (val > 0x7FFFFFFFFFFLL) {
        g_gte.FLAG |= (1u << (31 - mac_num));
    }
}

static inline void check_mac0_overflow(int64_t val) {
    if (val < -0x80000000LL) {
        g_gte.FLAG |= FLAG_MAC0_NEG;
    } else if (val > 0x7FFFFFFFLL) {
        g_gte.FLAG |= FLAG_MAC0_POS;
    }
}

static inline int16_t saturate_ir(int32_t val, int ir_num, bool lm) {
    int32_t min_v = lm ? 0 : -0x8000;
    if (val < min_v) {
        g_gte.FLAG |= (1u << (25 - ir_num));
        return (int16_t)min_v;
    }
    if (val > 0x7FFF) {
        g_gte.FLAG |= (1u << (25 - ir_num));
        return 0x7FFF;
    }
    return (int16_t)val;
}

static inline int16_t saturate_ir0(int32_t val) {
    if (val < 0) {
        g_gte.FLAG |= FLAG_IR0_SAT;
        return 0;
    }
    if (val > 0x1000) {
        g_gte.FLAG |= FLAG_IR0_SAT;
        return 0x1000;
    }
    return (int16_t)val;
}

static inline void push_sz(int32_t val) {
    g_gte.SZ[0] = g_gte.SZ[1];
    g_gte.SZ[1] = g_gte.SZ[2];
    g_gte.SZ[2] = g_gte.SZ[3];
    if (val < 0) {
        g_gte.FLAG |= FLAG_SZ3_OTZ;
        g_gte.SZ[3] = 0;
    } else if (val > 0xFFFF) {
        g_gte.FLAG |= FLAG_SZ3_OTZ;
        g_gte.SZ[3] = 0xFFFF;
    } else {
        g_gte.SZ[3] = (uint16_t)val;
    }
}

static inline void push_sxy(int64_t sx, int64_t sy) {
    g_gte.SXY[0] = g_gte.SXY[1];
    g_gte.SXY[1] = g_gte.SXY[2];
    int16_t x_clamped, y_clamped;
    if (sx < -0x400) {
        g_gte.FLAG |= FLAG_SX2_SAT;
        x_clamped = -0x400;
    } else if (sx > 0x3FF) {
        g_gte.FLAG |= FLAG_SX2_SAT;
        x_clamped = 0x3FF;
    } else {
        x_clamped = (int16_t)sx;
    }
    if (sy < -0x400) {
        g_gte.FLAG |= FLAG_SY2_SAT;
        y_clamped = -0x400;
    } else if (sy > 0x3FF) {
        g_gte.FLAG |= FLAG_SY2_SAT;
        y_clamped = 0x3FF;
    } else {
        y_clamped = (int16_t)sy;
    }
    g_gte.SXY[2] = ((uint32_t)(uint16_t)y_clamped << 16) | (uint16_t)x_clamped;
}

static inline void set_error_flag(void) {
    if (g_gte.FLAG & FLAG_ERROR_MASK) {
        g_gte.FLAG |= FLAG_ERROR_BIT;
    }
}

static void rtps_internal(int16_t* V, bool setMac0) {
    int64_t mac1 = ((int64_t)g_gte.TR[0] * 4096) +
                   (int64_t)g_gte.RT[0][0] * V[0] +
                   (int64_t)g_gte.RT[0][1] * V[1] +
                   (int64_t)g_gte.RT[0][2] * V[2];
    int64_t mac2 = ((int64_t)g_gte.TR[1] * 4096) +
                   (int64_t)g_gte.RT[1][0] * V[0] +
                   (int64_t)g_gte.RT[1][1] * V[1] +
                   (int64_t)g_gte.RT[1][2] * V[2];
    int64_t mac3 = ((int64_t)g_gte.TR[2] * 4096) +
                   (int64_t)g_gte.RT[2][0] * V[0] +
                   (int64_t)g_gte.RT[2][1] * V[1] +
                   (int64_t)g_gte.RT[2][2] * V[2];

    check_mac_overflow(mac1, 1);
    check_mac_overflow(mac2, 2);
    check_mac_overflow(mac3, 3);

    g_gte.MAC1 = (int32_t)(mac1 >> 12);
    g_gte.MAC2 = (int32_t)(mac2 >> 12);
    g_gte.MAC3 = (int32_t)(mac3 >> 12);

    g_gte.IR1 = saturate_ir(g_gte.MAC1, 1, false);
    g_gte.IR2 = saturate_ir(g_gte.MAC2, 2, false);
    (void)saturate_ir((int32_t)(mac3 >> 12), 3, false);
    {
        int32_t ir3 = g_gte.MAC3;
        if (ir3 < -0x8000) ir3 = -0x8000;
        if (ir3 > 0x7FFF)  ir3 = 0x7FFF;
        g_gte.IR3 = (int16_t)ir3;
    }

    push_sz((int32_t)(mac3 >> 12));
    int32_t h_div_sz = gte_divide(g_gte.H, g_gte.SZ[3], &g_gte.FLAG);

    int64_t sx16 = (int64_t)g_gte.OFX + (int64_t)g_gte.IR1 * h_div_sz;
    int64_t sy16 = (int64_t)g_gte.OFY + (int64_t)g_gte.IR2 * h_div_sz;

    check_mac0_overflow(sx16);
    check_mac0_overflow(sy16);

    push_sxy(sx16 >> 16, sy16 >> 16);

    if (setMac0) {
        int64_t mac0 = (int64_t)g_gte.DQA * h_div_sz + g_gte.DQB;
        check_mac0_overflow(mac0);
        g_gte.MAC0 = (int32_t)mac0;
        g_gte.IR0 = saturate_ir0((int32_t)(mac0 >> 12));
    }
}

/* Caminho rapido da RTPS: mesmo resultado de rtps_internal quando NENHUM flag de saturacao/overflow seria ativado
 * (a imensa maioria dos vertices). Calcula tudo em locais, confere as faixas e so entao grava o estado; se alguma
 * condicao falhar devolve false sem ter alterado nada e o chamador usa rtps_internal (exato, com flags). */
uint32_t g_gte_fast_ok = 0, g_gte_fast_fail[8];
static inline bool rtps_fast(const int16_t *V, bool setMac0) {
    const int32_t vx = V[0], vy = V[1], vz = V[2];
    const int64_t m1 = ((int64_t)g_gte.TR[0] << 12) + (int64_t)g_gte.RT[0][0] * vx + (int64_t)g_gte.RT[0][1] * vy + (int64_t)g_gte.RT[0][2] * vz;
    const int64_t m2 = ((int64_t)g_gte.TR[1] << 12) + (int64_t)g_gte.RT[1][0] * vx + (int64_t)g_gte.RT[1][1] * vy + (int64_t)g_gte.RT[1][2] * vz;
    const int64_t m3 = ((int64_t)g_gte.TR[2] << 12) + (int64_t)g_gte.RT[2][0] * vx + (int64_t)g_gte.RT[2][1] * vy + (int64_t)g_gte.RT[2][2] * vz;
    const int64_t a1 = m1 >> 12, a2 = m2 >> 12, a3 = m3 >> 12;
    if ((uint64_t)(a1 + 0x8000) > 0xFFFFu || (uint64_t)(a2 + 0x8000) > 0xFFFFu || (uint64_t)a3 > 0x7FFFu) { g_gte_fast_fail[0]++; return false; }
    const int32_t s1 = (int32_t)a1, s2 = (int32_t)a2, s3 = (int32_t)a3;
    const uint32_t H = g_gte.H;
    if ((uint32_t)s3 * 2 <= H) { g_gte_fast_fail[1]++; return false; }                 /* divisao em overflow: caminho exato */
    const unsigned shift = (unsigned)__builtin_clz((unsigned)s3) - 16u;   /* s3 em 1..0x7FFF: clz de 16 bits */
    const uint32_t dividend = H << shift;
    const uint32_t divisor = (uint32_t)s3 << shift;
    uint32_t h_div = (uint32_t)(((uint64_t)dividend * (uint32_t)gte_calc_recip((uint16_t)(divisor | 0x8000)) + 32768u) >> 16);
    if (h_div > 0x1FFFFu) h_div = 0x1FFFFu;
    const int64_t sx = (int64_t)g_gte.OFX + (int64_t)s1 * (int32_t)h_div;
    const int64_t sy = (int64_t)g_gte.OFY + (int64_t)s2 * (int32_t)h_div;
    if (sx != (int64_t)(int32_t)sx || sy != (int64_t)(int32_t)sy) { g_gte_fast_fail[2]++; return false; }
    const int32_t px = (int32_t)(sx >> 16), py = (int32_t)(sy >> 16);
    if ((uint32_t)(px + 0x400) > 0x7FFu || (uint32_t)(py + 0x400) > 0x7FFu) { g_gte_fast_fail[3]++; return false; }
    int32_t mac0 = 0, ir0 = 0;
    if (setMac0) {
        const int64_t m0 = (int64_t)g_gte.DQA * (int32_t)h_div + g_gte.DQB;
        if (m0 != (int64_t)(int32_t)m0) { g_gte_fast_fail[4]++; return false; }
        mac0 = (int32_t)m0;
        ir0 = mac0 >> 12;
        if (ir0 < 0)      { ir0 = 0;      g_gte.FLAG |= FLAG_IR0_SAT; }   /* idem saturate_ir0 */
        else if (ir0 > 0x1000) { ir0 = 0x1000; g_gte.FLAG |= FLAG_IR0_SAT; }
    }
    /* Tudo dentro das faixas: grava o estado (idem rtps_internal sem nenhum flag) */
    g_gte.MAC1 = s1; g_gte.MAC2 = s2; g_gte.MAC3 = s3;
    g_gte.IR1 = (int16_t)s1; g_gte.IR2 = (int16_t)s2; g_gte.IR3 = (int16_t)s3;
    g_gte.SZ[0] = g_gte.SZ[1]; g_gte.SZ[1] = g_gte.SZ[2]; g_gte.SZ[2] = g_gte.SZ[3]; g_gte.SZ[3] = (uint16_t)s3;
    g_gte.SXY[0] = g_gte.SXY[1]; g_gte.SXY[1] = g_gte.SXY[2];
    g_gte.SXY[2] = (int32_t)(((uint32_t)(uint16_t)py << 16) | (uint16_t)px);
    if (setMac0) { g_gte.MAC0 = mac0; g_gte.IR0 = (int16_t)ir0; }
    g_gte_fast_ok++;
    return true;
}

void n64_gte_init(void) {
    memset(&g_gte, 0, sizeof(g_gte));
    gte_init_div_table();
}

#ifdef HERC_PROF
uint64_t g_pf_gte_t[4]; uint32_t g_pf_gte_n[4];
#endif
#ifdef HERC_PROF_GTE   /* cronometrar cada chamada tem custo proprio (timer_ticks): so ligado de proposito */
#define PFG(i) uint64_t pfg0 = (uint64_t)timer_ticks(); g_pf_gte_n[i]++;
#define PFG_END(i) g_pf_gte_t[i] += (uint64_t)timer_ticks() - pfg0;
#else
#define PFG(i)
#define PFG_END(i)
#endif
void n64_gte_rtps(void) {
    PFG(0)
    g_gte.FLAG = 0;
    if (rtps_fast(g_gte.V0, true)) { PFG_END(0) return; }
    rtps_internal(g_gte.V0, true);
    set_error_flag();
    PFG_END(0)
}

void n64_gte_rtpt(void) {
    PFG(1)
    g_gte.FLAG = 0;
    if (!rtps_fast(g_gte.V0, false)) rtps_internal(g_gte.V0, false);
    if (!rtps_fast(g_gte.V1, false)) rtps_internal(g_gte.V1, false);
    if (!rtps_fast(g_gte.V2, true)) rtps_internal(g_gte.V2, true);
    set_error_flag();
    PFG_END(1)
}

void n64_gte_nclip(void) {
    PFG(2)
    g_gte.FLAG = 0;
    int64_t x0 = (int16_t)(g_gte.SXY[0] & 0xFFFF);
    int64_t y0 = (int16_t)(g_gte.SXY[0] >> 16);
    int64_t x1 = (int16_t)(g_gte.SXY[1] & 0xFFFF);
    int64_t y1 = (int16_t)(g_gte.SXY[1] >> 16);
    int64_t x2 = (int16_t)(g_gte.SXY[2] & 0xFFFF);
    int64_t y2 = (int16_t)(g_gte.SXY[2] >> 16);

    int64_t nclip = x0 * (y1 - y2) + x1 * (y2 - y0) + x2 * (y0 - y1);
    check_mac0_overflow(nclip);
    g_gte.MAC0 = (int32_t)nclip;
    set_error_flag();
    PFG_END(2)
}

void n64_gte_mvmva(void) {
    /* MVMVA: V0 by RT + TR (standard transform) */
    g_gte.FLAG = 0;
    int64_t mac1 = ((int64_t)g_gte.TR[0] * 4096) +
                   (int64_t)g_gte.RT[0][0] * g_gte.V0[0] +
                   (int64_t)g_gte.RT[0][1] * g_gte.V0[1] +
                   (int64_t)g_gte.RT[0][2] * g_gte.V0[2];
    int64_t mac2 = ((int64_t)g_gte.TR[1] * 4096) +
                   (int64_t)g_gte.RT[1][0] * g_gte.V0[0] +
                   (int64_t)g_gte.RT[1][1] * g_gte.V0[1] +
                   (int64_t)g_gte.RT[1][2] * g_gte.V0[2];
    int64_t mac3 = ((int64_t)g_gte.TR[2] * 4096) +
                   (int64_t)g_gte.RT[2][0] * g_gte.V0[0] +
                   (int64_t)g_gte.RT[2][1] * g_gte.V0[1] +
                   (int64_t)g_gte.RT[2][2] * g_gte.V0[2];

    check_mac_overflow(mac1, 1);
    check_mac_overflow(mac2, 2);
    check_mac_overflow(mac3, 3);

    g_gte.MAC1 = (int32_t)(mac1 >> 12);
    g_gte.MAC2 = (int32_t)(mac2 >> 12);
    g_gte.MAC3 = (int32_t)(mac3 >> 12);

    g_gte.IR1 = saturate_ir(g_gte.MAC1, 1, false);
    g_gte.IR2 = saturate_ir(g_gte.MAC2, 2, false);
    g_gte.IR3 = saturate_ir(g_gte.MAC3, 3, false);
    set_error_flag();
}

void n64_gte_unknown(uint32_t cmd) {
    (void)cmd;
}

uint32_t n64_gte_read_data(uint32_t r) {
    switch (r) {
        case 0:  return ((uint32_t)(uint16_t)g_gte.V0[1] << 16) | (uint16_t)g_gte.V0[0];
        case 1:  return (uint32_t)(int32_t)g_gte.V0[2];
        case 2:  return ((uint32_t)(uint16_t)g_gte.V1[1] << 16) | (uint16_t)g_gte.V1[0];
        case 3:  return (uint32_t)(int32_t)g_gte.V1[2];
        case 4:  return ((uint32_t)(uint16_t)g_gte.V2[1] << 16) | (uint16_t)g_gte.V2[0];
        case 5:  return (uint32_t)(int32_t)g_gte.V2[2];
        case 6:  return g_gte.RGBC;
        case 7:  return g_gte.OTZ;
        case 8:  return (uint32_t)(int32_t)g_gte.IR0;
        case 9:  return (uint32_t)(int32_t)g_gte.IR1;
        case 10: return (uint32_t)(int32_t)g_gte.IR2;
        case 11: return (uint32_t)(int32_t)g_gte.IR3;
        case 12: return (uint32_t)g_gte.SXY[0];
        case 13: return (uint32_t)g_gte.SXY[1];
        case 14: return (uint32_t)g_gte.SXY[2];
        case 15: return (uint32_t)g_gte.SXY[3];
        case 16: return g_gte.SZ[0];
        case 17: return g_gte.SZ[1];
        case 18: return g_gte.SZ[2];
        case 19: return g_gte.SZ[3];
        case 20: return g_gte.RGB[0];
        case 21: return g_gte.RGB[1];
        case 22: return g_gte.RGB[2];
        case 23: return g_gte.RES1;
        case 24: return (uint32_t)g_gte.MAC0;
        case 25: return (uint32_t)g_gte.MAC1;
        case 26: return (uint32_t)g_gte.MAC2;
        case 27: return (uint32_t)g_gte.MAC3;
        case 28: return g_gte.IRGB;
        case 29: return g_gte.ORGB;
        case 30: return (uint32_t)g_gte.LZCS;
        case 31: return (uint32_t)g_gte.LZCR;
        default: return 0;
    }
}

void n64_gte_write_data(uint32_t r, uint32_t v) {
    switch (r) {
        case 0:
            g_gte.V0[0] = (int16_t)(v & 0xFFFF);
            g_gte.V0[1] = (int16_t)(v >> 16);
            break;
        case 1:
            g_gte.V0[2] = (int16_t)(v & 0xFFFF);
            break;
        case 2:
            g_gte.V1[0] = (int16_t)(v & 0xFFFF);
            g_gte.V1[1] = (int16_t)(v >> 16);
            break;
        case 3:
            g_gte.V1[2] = (int16_t)(v & 0xFFFF);
            break;
        case 4:
            g_gte.V2[0] = (int16_t)(v & 0xFFFF);
            g_gte.V2[1] = (int16_t)(v >> 16);
            break;
        case 5:
            g_gte.V2[2] = (int16_t)(v & 0xFFFF);
            break;
        case 6:  g_gte.RGBC = v; break;
        case 7:  g_gte.OTZ = (uint16_t)v; break;
        case 8:  g_gte.IR0 = (int16_t)v; break;
        case 9:  g_gte.IR1 = (int16_t)v; break;
        case 10: g_gte.IR2 = (int16_t)v; break;
        case 11: g_gte.IR3 = (int16_t)v; break;
        case 12: g_gte.SXY[0] = (int32_t)v; break;
        case 13: g_gte.SXY[1] = (int32_t)v; break;
        case 14: g_gte.SXY[2] = (int32_t)v; break;
        case 15: g_gte.SXY[3] = (int32_t)v; break;
        case 16: g_gte.SZ[0] = (uint16_t)v; break;
        case 17: g_gte.SZ[1] = (uint16_t)v; break;
        case 18: g_gte.SZ[2] = (uint16_t)v; break;
        case 19: g_gte.SZ[3] = (uint16_t)v; break;
        case 20: g_gte.RGB[0] = v; break;
        case 21: g_gte.RGB[1] = v; break;
        case 22: g_gte.RGB[2] = v; break;
        case 23: g_gte.RES1 = v; break;
        case 24: g_gte.MAC0 = (int32_t)v; break;
        case 25: g_gte.MAC1 = (int32_t)v; break;
        case 26: g_gte.MAC2 = (int32_t)v; break;
        case 27: g_gte.MAC3 = (int32_t)v; break;
        case 28: g_gte.IRGB = v; break;
        case 29: g_gte.ORGB = v; break;
        case 30:
            g_gte.LZCS = (int32_t)v;
            {
                uint32_t x = (v ^ ((int32_t)v >> 31));
                unsigned lz = 0;
                for (int b = 31; b >= 0; --b) {
                    if (x & (1u << b)) break;
                    ++lz;
                }
                g_gte.LZCR = (int32_t)lz;
            }
            break;
        case 31: g_gte.LZCR = (int32_t)v; break;
        default: break;
    }
}

uint32_t n64_gte_read_ctrl(uint32_t r) {
    switch (r) {
        case 0:  return ((uint32_t)(uint16_t)g_gte.RT[0][1] << 16) | (uint16_t)g_gte.RT[0][0];
        case 1:  return ((uint32_t)(uint16_t)g_gte.RT[1][0] << 16) | (uint16_t)g_gte.RT[0][2];
        case 2:  return ((uint32_t)(uint16_t)g_gte.RT[1][2] << 16) | (uint16_t)g_gte.RT[1][1];
        case 3:  return ((uint32_t)(uint16_t)g_gte.RT[2][1] << 16) | (uint16_t)g_gte.RT[2][0];
        case 4:  return (uint32_t)(int32_t)g_gte.RT[2][2];
        case 5:  return (uint32_t)g_gte.TR[0];
        case 6:  return (uint32_t)g_gte.TR[1];
        case 7:  return (uint32_t)g_gte.TR[2];
        case 8:  return ((uint32_t)(uint16_t)g_gte.L[0][1] << 16) | (uint16_t)g_gte.L[0][0];
        case 9:  return ((uint32_t)(uint16_t)g_gte.L[1][0] << 16) | (uint16_t)g_gte.L[0][2];
        case 10: return ((uint32_t)(uint16_t)g_gte.L[1][2] << 16) | (uint16_t)g_gte.L[1][1];
        case 11: return ((uint32_t)(uint16_t)g_gte.L[2][1] << 16) | (uint16_t)g_gte.L[2][0];
        case 12: return (uint32_t)(int32_t)g_gte.L[2][2];
        case 13: return (uint32_t)g_gte.BK[0];
        case 14: return (uint32_t)g_gte.BK[1];
        case 15: return (uint32_t)g_gte.BK[2];
        case 16: return ((uint32_t)(uint16_t)g_gte.LC[0][1] << 16) | (uint16_t)g_gte.LC[0][0];
        case 17: return ((uint32_t)(uint16_t)g_gte.LC[1][0] << 16) | (uint16_t)g_gte.LC[0][2];
        case 18: return ((uint32_t)(uint16_t)g_gte.LC[1][2] << 16) | (uint16_t)g_gte.LC[1][1];
        case 19: return ((uint32_t)(uint16_t)g_gte.LC[2][1] << 16) | (uint16_t)g_gte.LC[2][0];
        case 20: return (uint32_t)(int32_t)g_gte.LC[2][2];
        case 21: return (uint32_t)g_gte.FC[0];
        case 22: return (uint32_t)g_gte.FC[1];
        case 23: return (uint32_t)g_gte.FC[2];
        case 24: return (uint32_t)g_gte.OFX;
        case 25: return (uint32_t)g_gte.OFY;
        case 26: return (uint32_t)(int16_t)g_gte.H;
        case 27: return (uint32_t)(int32_t)g_gte.DQA;
        case 28: return (uint32_t)g_gte.DQB;
        case 29: return (uint32_t)(int32_t)g_gte.ZSF3;
        case 30: return (uint32_t)(int32_t)g_gte.ZSF4;
        case 31: return g_gte.FLAG;
        default: return 0;
    }
}

void n64_gte_write_ctrl(uint32_t r, uint32_t v) {
    switch (r) {
        case 0:
            g_gte.RT[0][0] = (int16_t)(v & 0xFFFF);
            g_gte.RT[0][1] = (int16_t)(v >> 16);
            break;
        case 1:
            g_gte.RT[0][2] = (int16_t)(v & 0xFFFF);
            g_gte.RT[1][0] = (int16_t)(v >> 16);
            break;
        case 2:
            g_gte.RT[1][1] = (int16_t)(v & 0xFFFF);
            g_gte.RT[1][2] = (int16_t)(v >> 16);
            break;
        case 3:
            g_gte.RT[2][0] = (int16_t)(v & 0xFFFF);
            g_gte.RT[2][1] = (int16_t)(v >> 16);
            break;
        case 4:
            g_gte.RT[2][2] = (int16_t)(v & 0xFFFF);
            break;
        case 5:  g_gte.TR[0] = (int32_t)v; break;
        case 6:  g_gte.TR[1] = (int32_t)v; break;
        case 7:  g_gte.TR[2] = (int32_t)v; break;
        case 8:
            g_gte.L[0][0] = (int16_t)(v & 0xFFFF);
            g_gte.L[0][1] = (int16_t)(v >> 16);
            break;
        case 9:
            g_gte.L[0][2] = (int16_t)(v & 0xFFFF);
            g_gte.L[1][0] = (int16_t)(v >> 16);
            break;
        case 10:
            g_gte.L[1][1] = (int16_t)(v & 0xFFFF);
            g_gte.L[1][2] = (int16_t)(v >> 16);
            break;
        case 11:
            g_gte.L[2][0] = (int16_t)(v & 0xFFFF);
            g_gte.L[2][1] = (int16_t)(v >> 16);
            break;
        case 12:
            g_gte.L[2][2] = (int16_t)(v & 0xFFFF);
            break;
        case 13: g_gte.BK[0] = (int32_t)v; break;
        case 14: g_gte.BK[1] = (int32_t)v; break;
        case 15: g_gte.BK[2] = (int32_t)v; break;
        case 16:
            g_gte.LC[0][0] = (int16_t)(v & 0xFFFF);
            g_gte.LC[0][1] = (int16_t)(v >> 16);
            break;
        case 17:
            g_gte.LC[0][2] = (int16_t)(v & 0xFFFF);
            g_gte.LC[1][0] = (int16_t)(v >> 16);
            break;
        case 18:
            g_gte.LC[1][1] = (int16_t)(v & 0xFFFF);
            g_gte.LC[1][2] = (int16_t)(v >> 16);
            break;
        case 19:
            g_gte.LC[2][0] = (int16_t)(v & 0xFFFF);
            g_gte.LC[2][1] = (int16_t)(v >> 16);
            break;
        case 20:
            g_gte.LC[2][2] = (int16_t)(v & 0xFFFF);
            break;
        case 21: g_gte.FC[0] = (int32_t)v; break;
        case 22: g_gte.FC[1] = (int32_t)v; break;
        case 23: g_gte.FC[2] = (int32_t)v; break;
        case 24: g_gte.OFX = (int32_t)v; break;
        case 25: g_gte.OFY = (int32_t)v; break;
        case 26: g_gte.H = (uint16_t)v; break;
        case 27: g_gte.DQA = (int16_t)v; break;
        case 28: g_gte.DQB = (int32_t)v; break;
        case 29: g_gte.ZSF3 = (int16_t)v; break;
        case 30: g_gte.ZSF4 = (int16_t)v; break;
        case 31: g_gte.FLAG = v & 0x7FFFF000u; break;
        default: break;
    }
}
