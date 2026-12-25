/* port/n64/src/psyq/libgpu.c - Native PsyQ LIBGPU implementation for N64 */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <libdragon.h>
#include <vi.h>
#include "n64_rt.h"
#include "herc_psyq.h"
#include "herc_movies.h"
#include "herc_texture_atlas.h"
#include "herc_texture_store.h"
#include "herc_native_mesh.h"
#include "herc_osd_prof.h"
#ifdef HERC_PRODUCERS
#include <stdlib.h>
#include <dlfcn.h>
#ifndef HERC_PROD_FRAME
#define HERC_PROD_FRAME 2500u
#endif
#endif

#define FB_WIDTH   320
#define FB_HEIGHT  256
#ifdef HERC_OSD_PROF
/* Perfil na tela (so com -DHERC_OSD_PROF): particao disjunta via CP0 Count (TICKS_PER_SECOND). */
static bool s_osd_started = false;
static uint32_t s_osd_frame_t0 = 0;
static uint32_t s_osd_n = 0;
static uint64_t s_osd_tot = 0, s_osd_prp = 0, s_osd_drw = 0, s_osd_rdp = 0, s_osd_vbl = 0;
static uint32_t s_osd_prims = 0, s_osd_tmem = 0, s_osd_clut = 0;
static int s_osd_prp_depth = 0;
static uint32_t s_osd_prp_t0 = 0;
static int s_osd_drw_depth = 0;
static uint32_t s_osd_drw_t0 = 0;
static uint64_t s_osd_rdp_in_drw = 0;
static int s_osd_rdp_depth = 0;
static uint32_t s_osd_rdp_t0 = 0;
static int s_osd_vbl_depth = 0;
static uint32_t s_osd_vbl_t0 = 0;
static char s_osd_lines[5][40] = { "OSD WAIT", "", "", "", "" };

static inline void osd_prof_reset_clock(void) {
    s_osd_started = false;
}
static inline void osd_prof_prp_begin(void) {
    if (s_osd_prp_depth++ == 0) s_osd_prp_t0 = C0_COUNT();
}
static inline void osd_prof_prp_end(void) {
    if (--s_osd_prp_depth == 0 && s_osd_started && s_osd_drw_depth == 0 && s_osd_rdp_depth == 0 && s_osd_vbl_depth == 0)
        s_osd_prp += (uint32_t)(C0_COUNT() - s_osd_prp_t0);
}
static inline void osd_prof_drw_begin(void) {
    if (s_osd_drw_depth++ == 0) { s_osd_drw_t0 = C0_COUNT(); s_osd_rdp_in_drw = 0; }
}
static inline void osd_prof_drw_end(void) {
    if (--s_osd_drw_depth == 0 && s_osd_started) {
        uint32_t dt = (uint32_t)(C0_COUNT() - s_osd_drw_t0);
        s_osd_drw += (dt > s_osd_rdp_in_drw) ? ((uint64_t)dt - s_osd_rdp_in_drw) : 0ull;
    }
}
static inline void osd_prof_rdp_begin(void) {
    if (s_osd_rdp_depth++ == 0) s_osd_rdp_t0 = C0_COUNT();
}
static inline void osd_prof_rdp_end(void) {
    if (--s_osd_rdp_depth == 0 && s_osd_started) {
        uint32_t dt = (uint32_t)(C0_COUNT() - s_osd_rdp_t0);
        s_osd_rdp += dt;
        if (s_osd_drw_depth > 0) s_osd_rdp_in_drw += dt;
    }
}
void osd_prof_vbl_begin(void) {
    if (s_osd_vbl_depth++ == 0) s_osd_vbl_t0 = C0_COUNT();
}
void osd_prof_vbl_end(void) {
    if (--s_osd_vbl_depth == 0 && s_osd_started)
        s_osd_vbl += (uint32_t)(C0_COUNT() - s_osd_vbl_t0);
}
#endif
/* Estado do RDP deixado pela ultima passada texturizada: se a proxima passada pede o mesmo modo, a mesma paleta e a
 * mesma textura, os comandos correspondentes nao sao reenviados. Qualquer outro codigo que mude o modo do RDP
 * (poligonos sem textura, preenchimentos, attach/detach) deve chamar ps_invalidate(). */
static struct {
    bool mode_ok;
    int tformat, abr, kind;
    uint8_t pr, pg, pb;
    bool tlut_ok; const void *tlut; uint32_t tlut_gen;
    bool tex_ok;  const void *tex;  uint32_t tex_gen;
} s_ps;
/* Emissao enxuta de triangulos texturizados (modelo do Driver 2): escreve os 3 vertices ja em ponto fixo direto no
 * overlay do rdpq do RSP, sem o preparo em float por vertice do rdpq_triangle (floorf, conversoes, divisao).
 * Vertice: v[0]=x, v[1]=y (pixels), v[2..4]=rgb em 0..1 (so se shaded), v[to]=s, v[to+1]=t em texels. */
extern void __rdpq_autosync_use(uint32_t res);
static inline int herc_fl4(float v) { return (int)(v * 4.0f + 16384.0f) - 16384; }   /* floor(v*4) para |v| < 4096 */
static inline void herc_emit_tex_tri(const float *a, const float *b, const float *c, bool shaded, int to) {
#ifdef HERC_NO_EMIT
    return;
#endif
    __rdpq_autosync_use(AUTOSYNC_PIPE | AUTOSYNC_TILE(0) | AUTOSYNC_TMEM(0));
    const float *d[3] = { a, b, c };
    for (int i = 0; i < 3; i++) {
        const float *v = d[i];
        int16_t x = (int16_t)herc_fl4(v[0]), y = (int16_t)herc_fl4(v[1]);
        uint32_t rgba = 0xFFFFFFFFu;
        if (shaded) {
            uint32_t r = (uint32_t)(v[2] * 255.0f + 0.5f), g = (uint32_t)(v[3] * 255.0f + 0.5f), bl = (uint32_t)(v[4] * 255.0f + 0.5f);
            r = r > 255 ? 255 : r; g = g > 255 ? 255 : g; bl = bl > 255 ? 255 : bl;
            rgba = (r << 24) | (g << 16) | (bl << 8) | 255u;
        }
        int16_t s = (int16_t)(int)(v[to] * 32.0f), t = (int16_t)(int)(v[to + 1] * 32.0f);
        rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 32 * i, ((uint32_t)(uint16_t)x << 16) | (uint16_t)y, 0, rgba,
                   ((uint32_t)(uint16_t)s << 16) | (uint16_t)t, 0x10000, 0x10000);
    }
    rdpq_write(20, RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, 0xC000 | ((RDPQ_CMD_TRI | 6) << 8));
}
/* Versao inteira: x,y em 1/4 de pixel, s,t em 1/32 de texel (ja relativos ao bloco), cor RGBA ja empacotada.
 * Nenhuma conta em float: e o caminho do poligono que cabe inteiro num bloco (a maioria). */
static inline void herc_emit_tex_tri_i(const int16_t *px, const int16_t *py, const int16_t *ps, const int16_t *pt,
                                       const uint32_t *rgba, int i0, int i1, int i2) {
#ifdef HERC_NO_EMIT
    return;   /* experimento de perfil: mede o custo do desenho sem preencher triangulos no RDP */
#endif
    __rdpq_autosync_use(AUTOSYNC_PIPE | AUTOSYNC_TILE(0) | AUTOSYNC_TMEM(0));
    const int idx[3] = { i0, i1, i2 };
    for (int k = 0; k < 3; k++) {
        const int i = idx[k];
        rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 32 * k, ((uint32_t)(uint16_t)px[i] << 16) | (uint16_t)py[i], 0, rgba[i],
                   ((uint32_t)(uint16_t)ps[i] << 16) | (uint16_t)pt[i], 0x10000, 0x10000);
    }
    rdpq_write(20, RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, 0xC000 | ((RDPQ_CMD_TRI | 6) << 8));
}/* Mesma coisa a partir das palavras ja empacotadas no registro (xy, st) e da cor RGBA: so copia palavras para a fila do RSP.
 * Uma unica checagem de espaco para as 22 palavras (3 x TRIANGLE_DATA de 7 + 1 TRIANGLE), ponteiro local; cada comando
 * ainda tem a primeira palavra escrita por ultimo, como em rspq_write (o RSP so enxerga o comando completo). */
static inline void herc_emit_tex_tri_w(const uint32_t *xy, const uint32_t *st, const uint32_t *rgba, int i0, int i1, int i2) {
#ifdef HERC_NO_EMIT
    return;
#endif
    __rdpq_autosync_use(AUTOSYNC_PIPE | AUTOSYNC_TILE(0) | AUTOSYNC_TMEM(0));
    if (__builtin_expect(rspq_block != NULL, 0)) __rdpq_block_reserve(20);
    if (__builtin_expect(rspq_cur_pointer > rspq_cur_sentinel - 22, 0)) rspq_next_buffer();   /* como rspq_write_begin: cabem as 22 palavras */
    volatile uint32_t *q = rspq_cur_pointer;
    const uint32_t hd = RDPQ_OVL_ID + ((uint32_t)RDPQ_CMD_TRIANGLE_DATA << 24);
    const int idx[3] = { i0, i1, i2 };
    for (int k = 0; k < 3; k++) {
        const int i = idx[k];
        q[1] = xy[i]; q[2] = 0; q[3] = rgba[i]; q[4] = st[i]; q[5] = 0x10000; q[6] = 0x10000;
        q[0] = hd | (uint32_t)(32 * k);
        q += 7;
    }
    q[0] = (RDPQ_OVL_ID + ((uint32_t)RDPQ_CMD_TRIANGLE << 24)) | (0xC000u | ((uint32_t)(RDPQ_CMD_TRI | 6) << 8));
    rspq_cur_pointer = q + 1;
    if (__builtin_expect(rspq_cur_pointer > rspq_cur_sentinel, 0)) rspq_next_buffer();
}
/* Quadrilatero FT4/GT4 = triangulos (v0,v1,v2) e (v1,v3,v2). Os tres slots de vertice do RSP (RDPQ_TRI_DATA0..2) so sao
 * lidos pelo comando TRIANGLE (nunca alterados), e o segundo triangulo tem o vertice v2 no slot 2 como o primeiro: so
 * v1 (slot 0) e v3 (slot 1) precisam ser reenviados. 37 palavras em vez de 44, uma checagem de espaco, um autosync. */
static inline void herc_emit_tex_quad_w(const uint32_t *xy, const uint32_t *st, const uint32_t *rgba) {
#ifdef HERC_NO_EMIT
    return;
#endif
    __rdpq_autosync_use(AUTOSYNC_PIPE | AUTOSYNC_TILE(0) | AUTOSYNC_TMEM(0));
    if (__builtin_expect(rspq_block != NULL, 0)) __rdpq_block_reserve(40);
    if (__builtin_expect(rspq_cur_pointer > rspq_cur_sentinel - 37, 0)) rspq_next_buffer();
    volatile uint32_t *q = rspq_cur_pointer;
    const uint32_t hd = RDPQ_OVL_ID + ((uint32_t)RDPQ_CMD_TRIANGLE_DATA << 24);
    const uint32_t trig = (RDPQ_OVL_ID + ((uint32_t)RDPQ_CMD_TRIANGLE << 24)) | (0xC000u | ((uint32_t)(RDPQ_CMD_TRI | 6) << 8));
    static const uint8_t first[3] = { 0, 1, 2 };
    for (int k = 0; k < 3; k++) {
        const int i = first[k];
        q[1] = xy[i]; q[2] = 0; q[3] = rgba[i]; q[4] = st[i]; q[5] = 0x10000; q[6] = 0x10000;
        q[0] = hd | (uint32_t)(32 * k);
        q += 7;
    }
    q[0] = trig; q++;
    for (int k = 0; k < 2; k++) {
        const int i = k == 0 ? 1 : 3;      /* slot 0 <- v1, slot 1 <- v3; slot 2 continua com v2 */
        q[1] = xy[i]; q[2] = 0; q[3] = rgba[i]; q[4] = st[i]; q[5] = 0x10000; q[6] = 0x10000;
        q[0] = hd | (uint32_t)(32 * k);
        q += 7;
    }
    q[0] = trig;
    rspq_cur_pointer = q + 1;
    if (__builtin_expect(rspq_cur_pointer > rspq_cur_sentinel, 0)) rspq_next_buffer();
}
/* Carga direta do bloco (2 KB) na TMEM com LOAD_BLOCK, como o rdpq_tex_upload faz, sem o preparo generico dele:
 * os blocos tem tamanho e formato fixos, entao as tiles so precisam ser reconfiguradas quando o formato muda. */
static int s_tcfg_fmt = -1;
static inline void herc_tmem_load(const void *data, int tformat) {
    const int pitch = tformat == 0 ? 32 : tformat == 1 ? 64 : 128;
    const int gh = tformat == 0 ? 64 : tformat == 1 ? 32 : 16;
    if (s_tcfg_fmt != tformat) {
        rdpq_set_tile(TILE1, FMT_RGBA16, 0, 0, NULL);   /* tile interna da carga (LOAD_BLOCK exige pitch 0) */
        rdpq_set_tile(TILE0, tformat == 0 ? FMT_CI4 : tformat == 1 ? FMT_CI8 : FMT_RGBA16, 0, pitch, NULL);
        rdpq_set_tile_size(TILE0, 0, 0, 64, gh);
        s_tcfg_fmt = tformat;
    }
    rdpq_set_texture_image_raw(0, PhysicalAddr(data), FMT_RGBA16, pitch / 2, gh);
    rdpq_load_block(TILE1, 0, 0, 1024, pitch);
#ifdef HERC_OSD_PROF
    s_osd_tmem++;
#endif
}
#ifdef HERC_TEX_QUEUE_AUDIT
static uint32_t s_tlut_reads_after_wait, s_texture_reads_after_wait;
#endif
static uint32_t s_gen_counter = 0;   /* geracao: muda cada vez que uma entrada de textura/paleta e (re)preenchida */
static inline void ps_invalidate(void) { s_ps.mode_ok = false; s_ps.tlut_ok = false; s_ps.tex_ok = false; s_tcfg_fmt = -1; }

#ifdef HERC_PROF
/* Perfil (so com -DHERC_PROF): contadores por janela de 10 quadros apresentados */
static uint32_t pf_miss, pf_hit, pf_wait_n, pf_pass, pf_poly, pf_conv_px;
uint32_t g_pf_size[4], g_pf_uv[4]; uint64_t g_pf_part[3];
static uint64_t pf_wait_t, pf_conv_t, pf_draw_t;
static uint32_t pf_pagemask[3];
static uint32_t pf_pmiss, pf_phit, pf_modeset, pf_texup, pf_tlutup;
static uint64_t pf_poly_t, pf_sprt_t; static uint32_t pf_sprt_n;
static uint32_t pf_geo_seen[3][512], pf_geo_fit[3], pf_geo_req; static uint32_t pf_blk_miss, pf_exact_miss, pf_exact_px; static uint32_t pf_seen[192], pf_req_total, pf_req_inblock; static uint32_t pf_inv_calls, pf_inv_hit, pf_inv_log; static int16_t pf_inv_r[6][4];
static uint64_t pf_fmt_t[3]; static uint32_t pf_fmt_px[3], pf_fmt_n[3];
static uint64_t pf_mode_t, pf_texup_t, pf_tlutup_t, pf_tri_t, pf_clip_t;
static uint32_t pf_ot_native, pf_ot_guest;
static uint32_t pf_quads, pf_quad_axis, pf_quad_axis_flat;
static uint64_t pf_push_t; static uint32_t pf_push_n;
#endif
#ifdef HERC_NATIVE_OT_CHECK
static uint32_t s_ot_check_total = 0;
static uint32_t s_ot_check_mismatch = 0;
#endif

/* PS1 VRAM in RDRAM (1024x512 16-bit halfwords = 1 MB) */

/* Native tracking structures */
typedef struct {
    int16_t x, y;
    int16_t w, h;
} HercRect;

typedef struct {
    HercRect clip;
    int16_t ofs[2];
    HercRect tw;
    uint16_t tpage;
    uint8_t dtd;
    uint8_t dfe;
    uint8_t isbg;
    uint8_t r0, g0, b0;
} HercDrawEnv;

typedef struct {
    HercRect disp;
    HercRect screen;
    uint8_t isinter;
    uint8_t isrgb24;
} HercDispEnv;

static HercDrawEnv s_cur_drawenv;
static HercDispEnv s_cur_dispenv;
static uint32_t s_drawenv_gen = 1u;
static int s_disp_mask = 0;

/* Explicit double buffering framebuffers */
static uint16_t s_fb_pixels[2][FB_WIDTH * FB_HEIGHT] __attribute__((aligned(64)));
static surface_t s_ps1_fb[2];
static surface_t s_movie_fb[2];
static int s_draw_buf_idx = 0;   /* Active RDP drawing target (0 or 1) */
static int s_disp_buf_idx = 1;   /* Active VI scanout buffer (0 or 1) */
/* Hercules places the two drawing areas at y=0 and y=height in VRAM. */
static HercRect s_draw_buffers[2] = {{0, 0, 320, 256}, {0, 256, 320, 256}};
/* Buffers: o jogo ve 2 buffers logicos (y<256 e y>=256), mas o desenho vai sempre para o buffer FISICO que
 * nao esta na tela, e a tela so troca quando algo foi realmente desenhado (evita desenhar no buffer exibido
 * e apresentar um buffer so com o fundo limpo quando o jogo chama VSync mais de uma vez por quadro). */
static int s_log2phys[2] = {0, 1};  /* buffer fisico atual de cada buffer logico (para ClearImage) */
static int s_phys_draw = 1;         /* buffer fisico do quadro em desenho */
static int s_phys_shown = 0;        /* buffer fisico que o VI mostra */
static bool s_frame_open = false;   /* ha um quadro em desenho (fill/primitivas pendentes) */
static bool s_prims_since_present = false;
static bool s_rdpq_attached = false;
static uint32_t s_frame_counter = 0;
#ifdef HERC_PRIM_HASH
/* prova de equivalencia: hash corrido de toda primitiva registrada (ordem e campos), impresso a cada 250 quadros */
static uint64_t s_ph_hash = 1469598103934665603ull;
static uint32_t s_ph_n;
static inline void ph_mix(uint32_t v) { s_ph_hash = (s_ph_hash ^ v) * 1099511628211ull; }
static void herc_ph_prim(uint32_t slot, const HercNativePrim *p) {
    ph_mix(slot); ph_mix(p->n_verts); ph_mix(p->code); ph_mix(p->tpage); ph_mix(p->clut);
    for (int i = 0; i < p->n_verts && i < 4; i++) {
        ph_mix((uint16_t)p->x[i]); ph_mix((uint16_t)p->y[i]); ph_mix(p->u[i]); ph_mix(p->v[i]);
        if (i == 0 || (p->code & 0x10u)) { ph_mix(p->colors[i][0]); ph_mix(p->colors[i][1]); ph_mix(p->colors[i][2]); }   /* so as cores inicializadas */
    }
    s_ph_n++;
}
#endif

#ifdef HERC_TEXTURE_TRACE
static uint32_t s_texture_trace_epoch;
static uint32_t s_runtime_block_converts;
static uint32_t s_runtime_pal_converts;

static uint32_t texture_trace_byte(uint32_t crc, uint8_t byte) {
    crc ^= byte;
    for (unsigned bit = 0; bit < 8; ++bit)
        crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    return crc;
}

#ifdef HERC_TEXTURE_READS
static uint32_t texture_trace_buffer(uint32_t crc, const void *bytes, size_t length) {
    const uint8_t *p = bytes;
    while (length--) crc = texture_trace_byte(crc, *p++);
    return crc;
}
#endif
/* Hash the uploaded words high byte first, independent of host endianness. */
static uint32_t texture_upload_crc(uint32_t address, int width, int height) {
    uint32_t crc = UINT32_MAX;
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            uint16_t word = n64_mem_read_u16(address);
            address += 2;
            crc = texture_trace_byte(crc, word >> 8);
            crc = texture_trace_byte(crc, word);
        }
    }
    return ~crc;
}

#ifdef HERC_TEXTURE_PAYLOADS
static void trace_texture_literals(char *line, unsigned *words) {
    if (*words) {
        line[*words * 4] = '\0';
        debugf("[TEXDATA] %s\n", line);
        *words = 0;
    }
}

/* Compress repeated words before sending them over the emulator's serial log. */
static void trace_texture_payload(uint32_t address, int width, int height) {
    static const char digits[] = "0123456789abcdef";
    char line[257];
    unsigned used = 0;
    unsigned remaining = (unsigned)width * (unsigned)height;
    disable_interrupts();   /* the VI pulse also writes to the log */
    while (remaining) {
        uint16_t word = n64_mem_read_u16(address);
        unsigned run = 1;
        while (run < remaining && n64_mem_read_u16(address + run * 2) == word)
            ++run;
        if (run >= 8) {
            trace_texture_literals(line, &used);
            debugf("[TEXRUN] %u %04x\n", run, word);
        } else {
            for (unsigned i = 0; i < run; ++i) {
                char *out = line + used * 4;
                out[0] = digits[word >> 12];
                out[1] = digits[(word >> 8) & 15];
                out[2] = digits[(word >> 4) & 15];
                out[3] = digits[word & 15];
                if (++used == 64) trace_texture_literals(line, &used);
            }
        }
        address += run * 2;
        remaining -= run;
    }
    trace_texture_literals(line, &used);
    enable_interrupts();
}
#endif
static void trace_texture_upload(const char *operation, uint32_t address,
                                 int x, int y, int width, int height, int format) {
    if (width <= 0 || height <= 0) return;
    ++s_texture_trace_epoch;
    debugf("[TEXTRACE] %lu %s %08lx %d %d %d %d %d %08lx\n",
           (unsigned long)s_frame_counter, operation, (unsigned long)address,
           x, y, width, height, format, (unsigned long)texture_upload_crc(address, width, height));
#ifdef HERC_TEXTURE_PAYLOADS
    trace_texture_payload(address, width, height);
#endif
}
#endif


/* Primitive histogram */
static struct {
    uint32_t poly_f3;
    uint32_t poly_f4;
    uint32_t poly_ft3;
    uint32_t poly_ft4;
    uint32_t poly_g3;
    uint32_t poly_g4;
    uint32_t poly_gt3;
    uint32_t poly_gt4;
    uint32_t sprt;
    uint32_t sprt_8;
    uint32_t sprt_16;
    uint32_t tile;
    uint32_t tile_1;
    uint32_t tile_8;
    uint32_t tile_16;
    uint32_t dr_tpage;
    uint32_t dr_area;
    uint32_t dr_offset;
    uint32_t other;
} s_prim_hist;

/* PS1 15-bit color (0x0BBBBBGGGGGRRRRR) to N64 RDP RGBA16 (RRRRRGGGGGBBBBBA)
 * In PS1: 0x0000 = transparent (Alpha = 0).
 * Any non-zero color = opaque (Alpha = 1).
 */
static inline uint16_t ps1_to_rdp_color(uint16_t v) {
    if (v == 0) return 0;
#ifdef HERC_SWAP_RB
    uint16_t b = (v & 0x1F);
    uint16_t g = ((v >> 5) & 0x1F);
    uint16_t r = ((v >> 10) & 0x1F);
#else
    uint16_t r = (v & 0x1F);
    uint16_t g = ((v >> 5) & 0x1F);
    uint16_t b = ((v >> 10) & 0x1F);
#endif
    return (r << 11) | (g << 6) | (b << 1) | 1;
}

static void init_framebuffers_if_needed(void) {
    static bool inited = false;
    if (!inited) {
        memset(s_fb_pixels, 0, sizeof(s_fb_pixels));
        s_ps1_fb[0] = surface_make_linear(s_fb_pixels[0], FMT_RGBA16, FB_WIDTH, FB_HEIGHT);
        s_ps1_fb[1] = surface_make_linear(s_fb_pixels[1], FMT_RGBA16, FB_WIDTH, FB_HEIGHT);
        s_movie_fb[0] = surface_make_linear(s_fb_pixels[0], FMT_RGBA16, FB_WIDTH, 240);
        s_movie_fb[1] = surface_make_linear(s_fb_pixels[1], FMT_RGBA16, FB_WIDTH, 240);
        inited = true;
    }
}

static void psyq_ensure_rdpq_attached(void) {
    init_framebuffers_if_needed();
    if (s_rdpq_attached) return;
    if (!s_frame_open) {
        s_phys_draw = (s_phys_shown == 0) ? 1 : 0;   /* nunca o buffer que esta na tela */
        s_frame_open = true;
    }
    s_log2phys[s_draw_buf_idx] = s_phys_draw;
    rdpq_attach(&s_ps1_fb[s_phys_draw], NULL);
    s_rdpq_attached = true;
    ps_invalidate();
#ifdef HERC_SHOT_FRAMES
    { extern int herc_vbl_count(void); if (s_frame_counter >= 700 && s_frame_counter < 730) debugf("[A %d %d]\n", herc_vbl_count(), s_phys_draw); }
#endif
}

static void apply_draw_scissor(bool clear_background) {
    psyq_ensure_rdpq_attached();
    const HercRect *buffer = &s_draw_buffers[s_draw_buf_idx];
    int y_base = buffer->y;
    int x0 = s_cur_drawenv.clip.x;
    int y0 = s_cur_drawenv.clip.y - y_base;
    int x1 = x0 + s_cur_drawenv.clip.w;
    int y1 = y0 + s_cur_drawenv.clip.h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x0 >= buffer->w) x0 = buffer->w - 1;
    if (y0 >= buffer->h) y0 = buffer->h - 1;
    if (x1 > buffer->w) x1 = buffer->w;
    if (y1 > buffer->h) y1 = buffer->h;
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    rdpq_set_scissor(x0, y0, x1, y1);

    if (clear_background && s_cur_drawenv.isbg) {
        ps_invalidate();
        rdpq_set_mode_fill(RGBA32(s_cur_drawenv.r0, s_cur_drawenv.g0, s_cur_drawenv.b0, 255));
        rdpq_fill_rectangle(x0, y0, x1, y1);
    }
}

#ifdef HERC_SHOT_FRAMES
/* Captura de tela pelo log: o Ares roda oculto e o texto RLE16 do framebuffer vira PNG (tools/extract_shots.py) */
static void herc_dump_shot(const uint16_t *px, uint32_t frame) {
    /* The VI interrupt also writes to the log: keep it out of the dump. */
    disable_interrupts();
    debugf("[SHOT_START:%lu:%dx%d]\n", (unsigned long)frame, FB_WIDTH, FB_HEIGHT);
    uint32_t n = FB_WIDTH * FB_HEIGHT, i = 0, col = 0;
    while (i < n) {
        uint16_t v = px[i]; uint32_t run = 1;
        while (i + run < n && px[i + run] == v && run < 65535) run++;
        debugf("%lu*%04X,", (unsigned long)run, v);
        i += run;
        if (++col == 12) { debugf("\n"); col = 0; }
    }
    debugf("\n[SHOT_END:%lu]\n", (unsigned long)frame);
    enable_interrupts();
}
#endif

#ifdef HERC_SHOT_FRAMES
/* Diagnostico (chamado do handler de VI): qual buffer o VI esta varrendo e um checksum esparso do conteudo */
uint32_t psyq_diag_scan(uint32_t *frame_out) {
    uint32_t org = *(volatile uint32_t *)0xA4400004u & 0x00FFFFFFu;
    int idx = -1;
    for (int i = 0; i < 2; i++) if (org == (((uint32_t)s_fb_pixels[i]) & 0x1FFFFFFFu)) idx = i;
    uint32_t sum = 0;
    if (idx >= 0) { const volatile uint16_t *px = (const volatile uint16_t *)((uint32_t)s_fb_pixels[idx] | 0xA0000000u); (void)px; }
    *frame_out = s_frame_counter;
    return ((uint32_t)(idx & 3) << 30) | (sum & 0x3FFFFFFFu);
}
#endif
#ifdef HERC_OSD_PROF
/* Painel OSD de perfil no canto superior esquerdo (fonte 3x5 ampliada 2x, fundo preto opaco, margem segura CRT). */
static const struct { char ch; uint16_t bits; } k_osd_font[] = {
    { ' ', 0x0000u }, { ':', 0x0410u }, { '.', 0x0002u }, { '-', 0x01C0u },
    { '0', 0x7B6Fu }, { '1', 0x2C97u }, { '2', 0x73E7u }, { '3', 0x73CFu },
    { '4', 0x5BC9u }, { '5', 0x79CFu }, { '6', 0x79EFu }, { '7', 0x7249u },
    { '8', 0x7BEFu }, { '9', 0x7BCFu }, { 'B', 0x6BAFu }, { 'C', 0x7927u },
    { 'D', 0x6B6Eu }, { 'F', 0x79A4u }, { 'G', 0x796Fu }, { 'K', 0x5BADu },
    { 'L', 0x4927u }, { 'M', 0x5F6Du }, { 'O', 0x7B6Fu }, { 'P', 0x7BE4u },
    { 'R', 0x6BADu }, { 'S', 0x79CFu }, { 'T', 0x7492u }, { 'V', 0x5B6Au },
    { 'W', 0x5B7Du },
};
static uint16_t osd_glyph_bits(char ch) {
    for (unsigned i = 0; i < sizeof(k_osd_font) / sizeof(k_osd_font[0]); i++) {
        if (k_osd_font[i].ch == ch) return k_osd_font[i].bits;
    }
    return 0u;
}
static void osd_prof_draw(int buf_idx) {
    volatile uint16_t *px = (volatile uint16_t *)((uint32_t)s_fb_pixels[buf_idx] | 0xA0000000u);
    const int x0 = 14, y0 = 10, sc = 2, pad = 2;
    const int cw = 4 * sc, ch_h = 6 * sc;
    int nrows = 0, max_len = 0;
    for (int i = 0; i < 5; i++) {
        int l = (int)strlen(s_osd_lines[i]);
        if (l > 0) nrows = i + 1;
        if (l > max_len) max_len = l;
    }
    if (max_len > 22) max_len = 22;
    if (nrows == 0 || max_len == 0) return;
    int bw = max_len * cw - sc + pad * 2;
    int bh = nrows * ch_h - sc + pad * 2;
    if (x0 + bw > FB_WIDTH) bw = FB_WIDTH - x0;
    if (y0 + bh > FB_HEIGHT) bh = FB_HEIGHT - y0;
    for (int y = y0; y < y0 + bh; y++) {
        volatile uint16_t *row = px + y * FB_WIDTH + x0;
        for (int x = 0; x < bw; x++) row[x] = 0x0001u;
    }
    for (int li = 0; li < nrows; li++) {
        const char *s = s_osd_lines[li];
        int ly = y0 + pad + li * ch_h;
        for (int ci = 0; s[ci] && ci < max_len; ci++) {
            uint16_t bits = osd_glyph_bits(s[ci]);
            if (!bits) continue;
            int lx = x0 + pad + ci * cw;
            for (int r = 0; r < 5; r++) {
                for (int c = 0; c < 3; c++) {
                    if (!((bits >> (14 - (r * 3 + c))) & 1u)) continue;
                    for (int yy = 0; yy < sc; yy++) {
                        int py = ly + r * sc + yy;
                        if (py >= FB_HEIGHT) continue;
                        volatile uint16_t *dst = px + py * FB_WIDTH + lx + c * sc;
                        for (int xx = 0; xx < sc; xx++) {
                            if (lx + c * sc + xx < FB_WIDTH) dst[xx] = 0xFFFFu;
                        }
                    }
                }
            }
        }
    }
}
static inline uint32_t osd_ticks_to_d10ms(uint64_t ticks, uint32_t n) {
    uint64_t denom = (uint64_t)TICKS_PER_SECOND * (uint64_t)n;
    return (uint32_t)((ticks * 10000ull + denom / 2ull) / denom);
}
static void osd_prof_frame_and_draw(int buf_idx) {
    uint32_t now = C0_COUNT();
    if (!s_osd_started) {
        s_osd_started = true;
        s_osd_frame_t0 = now;
        s_osd_n = 0;
        s_osd_tot = s_osd_prp = s_osd_drw = s_osd_rdp = s_osd_vbl = 0;
        s_osd_prims = s_osd_tmem = s_osd_clut = 0;
    } else {
        s_osd_tot += (uint32_t)(now - s_osd_frame_t0);
        s_osd_frame_t0 = now;
        if (++s_osd_n >= 10u) {
            uint32_t n = s_osd_n;
            uint64_t sum = s_osd_prp + s_osd_drw + s_osd_rdp + s_osd_vbl;
            uint64_t log_t = (s_osd_tot > sum) ? (s_osd_tot - sum) : 0ull;
            uint32_t tot_d = osd_ticks_to_d10ms(s_osd_tot, n);
            uint32_t log_d = osd_ticks_to_d10ms(log_t, n);
            uint32_t prp_d = osd_ticks_to_d10ms(s_osd_prp, n);
            uint32_t drw_d = osd_ticks_to_d10ms(s_osd_drw, n);
            uint32_t rdp_d = osd_ticks_to_d10ms(s_osd_rdp, n);
            uint32_t vbl_d = osd_ticks_to_d10ms(s_osd_vbl, n);
            uint32_t fps = s_osd_tot ? (uint32_t)(((uint64_t)n * (uint64_t)TICKS_PER_SECOND + s_osd_tot / 2ull) / s_osd_tot) : 0u;
            unsigned ram_mb = is_memory_expanded() ? 8u : 4u;
            heap_stats_t hs;
            sys_get_heap_stats(&hs);
            int free_kb = hs.free > 0 ? (hs.free / 1024) : 0;
            uint32_t p_avg = s_osd_prims / n;
            uint32_t t_avg = s_osd_tmem / n;
            uint32_t c_avg = s_osd_clut / n;
            snprintf(s_osd_lines[0], sizeof(s_osd_lines[0]), "FPS:%lu TOT:%lu.%lu %uM",
                     (unsigned long)fps, (unsigned long)(tot_d / 10u), (unsigned long)(tot_d % 10u), ram_mb);
            snprintf(s_osd_lines[1], sizeof(s_osd_lines[1]), "LOG:%lu.%lu PRP:%lu.%lu",
                     (unsigned long)(log_d / 10u), (unsigned long)(log_d % 10u),
                     (unsigned long)(prp_d / 10u), (unsigned long)(prp_d % 10u));
            snprintf(s_osd_lines[2], sizeof(s_osd_lines[2]), "DRW:%lu.%lu RDP:%lu.%lu",
                     (unsigned long)(drw_d / 10u), (unsigned long)(drw_d % 10u),
                     (unsigned long)(rdp_d / 10u), (unsigned long)(rdp_d % 10u));
            snprintf(s_osd_lines[3], sizeof(s_osd_lines[3]), "VBL:%lu.%lu FR:%dK",
                     (unsigned long)(vbl_d / 10u), (unsigned long)(vbl_d % 10u), free_kb);
            snprintf(s_osd_lines[4], sizeof(s_osd_lines[4]), "P:%lu T:%lu C:%lu",
                     (unsigned long)p_avg, (unsigned long)t_avg, (unsigned long)c_avg);
#ifdef HERC_FPSLOG
            debugf("[OSD] fps=%lu tot=%lu.%lu log=%lu.%lu prp=%lu.%lu drw=%lu.%lu rdp=%lu.%lu vbl=%lu.%lu ram=%uM free=%dKB p=%lu t=%lu c=%lu%s\n",
                   (unsigned long)fps,
                   (unsigned long)(tot_d / 10u), (unsigned long)(tot_d % 10u),
                   (unsigned long)(log_d / 10u), (unsigned long)(log_d % 10u),
                   (unsigned long)(prp_d / 10u), (unsigned long)(prp_d % 10u),
                   (unsigned long)(drw_d / 10u), (unsigned long)(drw_d % 10u),
                   (unsigned long)(rdp_d / 10u), (unsigned long)(rdp_d % 10u),
                   (unsigned long)(vbl_d / 10u), (unsigned long)(vbl_d % 10u),
                   ram_mb, free_kb,
                   (unsigned long)p_avg, (unsigned long)t_avg, (unsigned long)c_avg,
                   (sum > s_osd_tot) ? " OVF" : "");
            for (int k = 0; k < 2; k++) debugf("[pad ..............................................................................................]\n");
#endif
            s_osd_n = 0;
            s_osd_tot = s_osd_prp = s_osd_drw = s_osd_rdp = s_osd_vbl = 0;
            s_osd_prims = s_osd_tmem = s_osd_clut = 0;
        }
    }
    osd_prof_draw(buf_idx);
}
#elif !defined(HERC_NO_FPS)
/* Medidor de FPS: conta quadros realmente mostrados por segundo e escreve "NN" no canto superior esquerdo do
 * buffer pronto (fonte 3x5 ampliada 2x, escrita pela CPU no alias sem cache; o RDP ja terminou). */
static const uint16_t k_fps_font[10] = {   /* 15 bits: 5 linhas de 3 bits, linha de cima = bits mais altos */
    0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF };
static void fps_draw(int buf_idx, int value) {
    volatile uint16_t *px = (volatile uint16_t *)((uint32_t)s_fb_pixels[buf_idx] | 0xA0000000u);
    if (value > 99) value = 99;
    int digits[2] = { value / 10, value % 10 };
    const int x0 = 14, y0 = 10, sc = 2;
    for (int d = 0; d < 2; d++) {
        for (int r = 0; r < 5; r++) for (int c = 0; c < 3; c++) {
            bool on = (k_fps_font[digits[d]] >> (14 - (r * 3 + c))) & 1;
            uint16_t col = on ? 0xFFFF : 0x0001;
            for (int yy = 0; yy < sc; yy++) for (int xx = 0; xx < sc; xx++)
                px[(y0 + r * sc + yy) * FB_WIDTH + x0 + d * 4 * sc + c * sc + xx] = col;
        }
    }
}
#ifdef HERC_FPSLOG
static uint32_t pf_dummy_polys = 0;
#endif
static void fps_tick(int buf_idx) {
    static uint32_t t_start = 0; static int frames = 0, shown = 0;
    uint32_t now = timer_ticks();
    if (!t_start) t_start = now;
    frames++;
    if ((now - t_start) >= TICKS_PER_SECOND) {
        shown = (int)((uint64_t)frames * TICKS_PER_SECOND / (now - t_start));
        frames = 0; t_start = now;
#ifdef HERC_FPSLOG
        debugf("[FPS] %d (scene polys=%lu)\n", shown, (unsigned long)pf_dummy_polys);
        for (int k = 0; k < 3; k++) debugf("[pad ..............................................................................................]\n");
#endif
    }
    fps_draw(buf_idx, shown);
}
#endif
void herc_before_movie(void) {
    if (s_rdpq_attached) {
        rdpq_detach_wait();
        s_rdpq_attached = false;
    } else {
        rspq_wait();
    }
#ifdef HERC_OSD_PROF
    osd_prof_reset_clock();
#endif
    s_frame_open = false;
    s_prims_since_present = false;
    ps_invalidate();
}

surface_t *herc_movie_fb(int idx) {
    init_framebuffers_if_needed();
    return &s_movie_fb[idx & 1];
}

void herc_movie_show_fb(int idx) {
    init_framebuffers_if_needed();
    s_phys_shown = idx & 1;
    vi_show(&s_movie_fb[s_phys_shown]);
}

void herc_after_movie(void) {
    init_framebuffers_if_needed();
    vi_set_yscale(256.0f);
    surface_t visible = s_ps1_fb[s_phys_shown];
    visible.width = s_draw_buffers[s_draw_buf_idx].w;
    visible.height = s_draw_buffers[s_draw_buf_idx].h;
    vi_show(&visible);
}
volatile int g_herc_stage = 0;   /* diagnostico: onde o jogo esta dentro de psyq_present_frame */
void psyq_present_frame(void) {
    g_herc_stage = 1;
    init_framebuffers_if_needed();
    bool submitted = s_prims_since_present && s_frame_open;
    if (submitted) {
        /* Quadro completo: espera o RDP e mostra o buffer recem-desenhado ANTES do vblank. O callback de VSync
         * do jogo troca o alvo de desenho logo depois, e o desenho seguinte cai no outro buffer. */
        if (s_rdpq_attached) {
            g_herc_stage = 2;
#ifdef HERC_OSD_PROF
            osd_prof_rdp_begin();
#endif
            rdpq_detach_wait();
#ifdef HERC_OSD_PROF
            osd_prof_rdp_end();
#endif
            g_herc_stage = 3;
            s_rdpq_attached = false;
        }
#ifdef HERC_OSD_PROF
        osd_prof_frame_and_draw(s_phys_draw);
#elif !defined(HERC_NO_FPS)
        fps_tick(s_phys_draw);
#endif
        s_phys_shown = s_phys_draw;
        s_frame_open = false;
        s_prims_since_present = false;
        const HercRect *buffer = &s_draw_buffers[s_draw_buf_idx];
        surface_t visible = s_ps1_fb[s_phys_shown];
        visible.width = buffer->w;
        visible.height = buffer->h;
        vi_show(&visible);
    } else if (s_rdpq_attached) {
        rdpq_detach();   /* so o fill do fundo esta pendente: o quadro continua aberto, a tela nao muda */
        s_rdpq_attached = false;
    }
    int show_idx = s_phys_shown;
#ifdef HERC_SHOT_FRAMES
    { extern int herc_vbl_count(void); if (s_frame_counter >= 700 && s_frame_counter < 730) debugf("[P %d %d]\n", herc_vbl_count(), show_idx); }
#endif
#ifdef HERC_PROF
    if (submitted) {
        static int pf_n = 0; static uint32_t pf_start = 0;
        if (!pf_start) pf_start = timer_ticks();
        if (++pf_n >= 10) {
            uint32_t now = timer_ticks();
            #define PF_MS(t) ((unsigned long)(((uint64_t)(t)) * 1000ull / (uint64_t)TICKS_PER_SECOND))
            debugf("[PROF] 10 quadros: total=%lums draw=%lums conv=%lums wait=%lums(%lu) | tex miss=%lu hit=%lu conv_px=%lu | polys=%lu passes=%lu\n",
                   PF_MS(now - pf_start), PF_MS(pf_draw_t), PF_MS(pf_conv_t), PF_MS(pf_wait_t), (unsigned long)pf_wait_n,
                   (unsigned long)pf_miss, (unsigned long)pf_hit, (unsigned long)pf_conv_px, (unsigned long)pf_poly, (unsigned long)pf_pass);
            debugf("[PROF] ot/quadro: nativo=%lu guest=%lu (10q: nativo=%lu guest=%lu)\n",
                   (unsigned long)(pf_ot_native / 10u), (unsigned long)(pf_ot_guest / 10u),
                   (unsigned long)pf_ot_native, (unsigned long)pf_ot_guest);
            debugf("[PROF] quads nativos/quadro=%lu alinhados=%lu (sem gouraud=%lu)\n",
                   (unsigned long)(pf_quads / 10u), (unsigned long)(pf_quad_axis / 10u), (unsigned long)(pf_quad_axis_flat / 10u));
            pf_quads = pf_quad_axis = pf_quad_axis_flat = 0;
            debugf("[PROF] registro nativo: %lu/quadro, %lu us cada\n", (unsigned long)(pf_push_n / 10u),
                   (unsigned long)(pf_push_n ? pf_push_t * 1000000ull / TICKS_PER_SECOND / pf_push_n : 0));
            pf_push_t = 0; pf_push_n = 0;
            pf_ot_native = pf_ot_guest = 0;
            debugf("[PROF] paginas: CI4=%08lX CI8=%08lX 15bpp=%08lX | paleta miss=%lu hit=%lu\n", (unsigned long)pf_pagemask[0], (unsigned long)pf_pagemask[1], (unsigned long)pf_pagemask[2], (unsigned long)pf_pmiss, (unsigned long)pf_phit);
            debugf("[PROF] emissao: modo=%lums(%lu) tlut=%lums(%lu) tex=%lums(%lu) tri=%lums\n", PF_MS(pf_mode_t), (unsigned long)pf_modeset, PF_MS(pf_tlutup_t), (unsigned long)pf_tlutup, PF_MS(pf_texup_t), (unsigned long)pf_texup, PF_MS(pf_tri_t));
            debugf("[PROF] polys_tex=%lums sprites=%lums(%lu)\n", PF_MS(pf_poly_t), PF_MS(pf_sprt_t), (unsigned long)pf_sprt_n);
            debugf("[PROF] prims: f3=%lu f4=%lu ft3=%lu ft4=%lu g3=%lu g4=%lu gt3=%lu gt4=%lu sprt=%lu s8=%lu s16=%lu tile=%lu t1=%lu t8=%lu t16=%lu tpage=%lu area=%lu ofs=%lu outro=%lu\n",
                   (unsigned long)s_prim_hist.poly_f3, (unsigned long)s_prim_hist.poly_f4, (unsigned long)s_prim_hist.poly_ft3, (unsigned long)s_prim_hist.poly_ft4,
                   (unsigned long)s_prim_hist.poly_g3, (unsigned long)s_prim_hist.poly_g4, (unsigned long)s_prim_hist.poly_gt3, (unsigned long)s_prim_hist.poly_gt4,
                   (unsigned long)s_prim_hist.sprt, (unsigned long)s_prim_hist.sprt_8, (unsigned long)s_prim_hist.sprt_16, (unsigned long)s_prim_hist.tile,
                   (unsigned long)s_prim_hist.tile_1, (unsigned long)s_prim_hist.tile_8, (unsigned long)s_prim_hist.tile_16, (unsigned long)s_prim_hist.dr_tpage,
                   (unsigned long)s_prim_hist.dr_area, (unsigned long)s_prim_hist.dr_offset, (unsigned long)s_prim_hist.other);
            memset(&s_prim_hist, 0, sizeof(s_prim_hist));
            { extern uint32_t g_pf_size[4], g_pf_uv[4]; uint64_t g_pf_part[3]; debugf("[PROF] tamanho tela <=16:%lu <=32:%lu <=64:%lu maior:%lu | uv <=16:%lu <=32:%lu <=64:%lu maior:%lu\n",
                (unsigned long)g_pf_size[0], (unsigned long)g_pf_size[1], (unsigned long)g_pf_size[2], (unsigned long)g_pf_size[3],
                (unsigned long)g_pf_uv[0], (unsigned long)g_pf_uv[1], (unsigned long)g_pf_uv[2], (unsigned long)g_pf_uv[3]);
              for (int q = 0; q < 4; q++) g_pf_size[q] = g_pf_uv[q] = 0; }
            { extern uint64_t g_pf_part[3]; debugf("[PROF] partes: cache_tex_pal=%lums tex_pass=%lums\n", PF_MS(g_pf_part[1]), PF_MS(g_pf_part[2])); g_pf_part[0] = g_pf_part[1] = g_pf_part[2] = 0; }
            debugf("[PROF] decod: CI4 %lums/%lu/%lupx CI8 %lums/%lu/%lupx 15bpp %lums/%lu/%lupx\n", PF_MS(pf_fmt_t[0]), (unsigned long)pf_fmt_n[0], (unsigned long)pf_fmt_px[0], PF_MS(pf_fmt_t[1]), (unsigned long)pf_fmt_n[1], (unsigned long)pf_fmt_px[1], PF_MS(pf_fmt_t[2]), (unsigned long)pf_fmt_n[2], (unsigned long)pf_fmt_px[2]);
            pf_fmt_t[0] = pf_fmt_t[1] = pf_fmt_t[2] = 0; pf_fmt_px[0] = pf_fmt_px[1] = pf_fmt_px[2] = 0; pf_fmt_n[0] = pf_fmt_n[1] = pf_fmt_n[2] = 0;
            debugf("[PROF] invalida: chamadas=%lu entradas=%lu | rects:", (unsigned long)pf_inv_calls, (unsigned long)pf_inv_hit); for (uint32_t q = 0; q < pf_inv_log; q++) debugf(" (%d,%d %dx%d)", pf_inv_r[q][0], pf_inv_r[q][1], pf_inv_r[q][2], pf_inv_r[q][3]); debugf("\n");
            debugf("[PROF] miss: bloco=%lu exato=%lu (exato px=%lu)\n", (unsigned long)pf_blk_miss, (unsigned long)pf_exact_miss, (unsigned long)pf_exact_px); pf_blk_miss = pf_exact_miss = pf_exact_px = 0;
            { int distinct = 0; for (int q = 0; q < 192; q++) distinct += __builtin_popcount(pf_seen[q]); debugf("[PROF] blocos distintos pedidos=%d pedidos=%lu cabem_em_1_bloco=%lu\n", distinct, (unsigned long)pf_req_total, (unsigned long)pf_req_inblock); for (int q = 0; q < 192; q++) pf_seen[q] = 0; pf_req_total = pf_req_inblock = 0; }
            { int dc[3]; for (int g = 0; g < 3; g++) { dc[g] = 0; for (int q = 0; q < 512; q++) { dc[g] += __builtin_popcount(pf_geo_seen[g][q]); pf_geo_seen[g][q] = 0; } } debugf("[PROF] geometria: pedidos=%lu | 64x64/64x32: caber=%lu distintos=%d | 32x32/32x16: caber=%lu distintos=%d | 16x16/16x8: caber=%lu distintos=%d\n", (unsigned long)pf_geo_req, (unsigned long)pf_geo_fit[0], dc[0], (unsigned long)pf_geo_fit[1], dc[1], (unsigned long)pf_geo_fit[2], dc[2]); pf_geo_fit[0] = pf_geo_fit[1] = pf_geo_fit[2] = 0; pf_geo_req = 0; }
            pf_inv_calls = pf_inv_hit = pf_inv_log = 0;
            pf_poly_t = pf_sprt_t = 0; pf_sprt_n = 0;
            pf_modeset = pf_texup = pf_tlutup = 0; pf_mode_t = pf_texup_t = pf_tlutup_t = pf_tri_t = 0;
            { heap_stats_t hs; sys_get_heap_stats(&hs); debugf("[PROF] heap: total=%d usado=%d livre=%d\n", hs.total, hs.used, hs.total - hs.used); }
            { extern void herc_prof_dump(void); herc_prof_dump(); }
            pf_pmiss = pf_phit = 0;
            for (int k = 0; k < 8; k++) debugf("[pad ..............................................................................................]\n");   /* forca o flush do stdout do Ares */
            pf_pagemask[0] = pf_pagemask[1] = pf_pagemask[2] = 0;
            pf_n = 0; pf_start = now; pf_miss = pf_hit = pf_wait_n = pf_pass = pf_poly = pf_conv_px = 0; pf_wait_t = pf_conv_t = pf_draw_t = 0;
        }
    }
#endif
    g_herc_stage = 4;
    if (submitted) {
        /* Let the VI latch the new front buffer before the old one can be drawn again.
         * The caller already handles pacing when no new buffer was queued. */
        extern int herc_vbl_count(void);
        int c0 = herc_vbl_count();
        uint32_t t0 = timer_ticks();
#ifdef HERC_OSD_PROF
        osd_prof_vbl_begin();
#endif
        while (herc_vbl_count() == c0 && (timer_ticks() - t0) < (TICKS_PER_SECOND / 20)) { }
#ifdef HERC_OSD_PROF
        osd_prof_vbl_end();
#endif
    }
    static bool s_dumped = false;
    if (!s_dumped) {
        s_dumped = true;
        vi_debug_dump(1);
    }
    s_frame_counter++;
#ifdef HERC_RAM_HASH
    /* Test only (with -DHERC_FIXED_VBL): hash of the game RAM in 64 KiB blocks, to find
     * where two builds start to diverge. HERC_RAM_HASH=first,last,step (game frames). */
    {
        static const uint32_t range[3] = { HERC_RAM_HASH };
        if (s_frame_counter >= range[0] && s_frame_counter <= range[1] &&
            (s_frame_counter - range[0]) % range[2] == 0) {
            debugf("[HASH %lu]", (unsigned long)s_frame_counter);
            for (unsigned block = 0; block < 32; ++block) {
                const uint32_t *words = &g_n64_ram[block * 16384u];
                uint32_t h = 2166136261u;
                for (unsigned i = 0; i < 16384u; ++i) h = (h ^ words[i]) * 16777619u;
                debugf(" %08lx", (unsigned long)h);
            }
            debugf("\n");
        }
    }
#endif
#ifdef HERC_FPSLOG
    {   /* Janela de 100 quadros do jogo: o roteiro de teste e indexado por este contador. */
        extern int herc_vbl_count(void);
        static uint32_t ft_ticks, ft_presented;
        static int ft_vbl;
        ft_presented += submitted;
        if ((s_frame_counter % 100u) == 0u) {
            uint32_t now = timer_ticks();
            int vbl = herc_vbl_count();
            if (ft_ticks)
                debugf("[FT] q=%lu us=%lu apres=%lu vbl=%d\n", (unsigned long)s_frame_counter,
                       (unsigned long)((uint64_t)(now - ft_ticks) * 10000u / TICKS_PER_SECOND),
                       (unsigned long)ft_presented, vbl - ft_vbl);
            ft_ticks = now;
            ft_vbl = vbl;
            ft_presented = 0;
        }
    }
#endif
#ifdef HERC_TEX_QUEUE_AUDIT
    if ((s_frame_counter & 255u) == 0u)
        debugf("[TMEM] late reads: textures=%lu palettes=%lu at frame %lu\n",
               (unsigned long)s_texture_reads_after_wait, (unsigned long)s_tlut_reads_after_wait,
               (unsigned long)s_frame_counter);
#endif
#ifdef HERC_NATIVE_OT_CHECK
    if ((s_frame_counter % 300u) == 0u) {
        HERR("[NATIVE_OT_CHECK] frame=%lu checked=%lu mismatches=%lu\n",
             (unsigned long)s_frame_counter,
             (unsigned long)s_ot_check_total,
             (unsigned long)s_ot_check_mismatch);
    }
#endif
#ifdef HERC_PRIM_HASH
    if ((s_frame_counter % 250u) == 0u) debugf("[PH frame=%lu n=%lu h=%08lX%08lX]\n", (unsigned long)s_frame_counter, (unsigned long)s_ph_n, (unsigned long)(s_ph_hash >> 32), (unsigned long)s_ph_hash);
#endif
#ifdef HERC_SHOT_FRAMES
    {
        if ((s_frame_counter % 60) == 0) debugf("[HB frame=%lu heap=%08lX/%08lX/%08lX]\n", (unsigned long)s_frame_counter, (unsigned long)n64_mem_read_u32(0x80035F98), (unsigned long)n64_mem_read_u32(0x80035FB8), (unsigned long)n64_mem_read_u32(0x80035FBC));
        if (s_frame_counter >= 530 && s_frame_counter < 600) debugf("[T frame=%lu ms=%lu]\n", (unsigned long)s_frame_counter, (unsigned long)TIMER_MICROS(timer_ticks()) / 1000);
#ifdef HERC_DIAG
        { extern uint32_t g_herc_diag_on; if (s_frame_counter >= 541) g_herc_diag_on = 1; }   /* diagnostico antigo, muito lento */
#endif
        static const uint32_t shot_frames[] = { HERC_SHOT_FRAMES };
        for (unsigned k = 0; k < sizeof(shot_frames) / sizeof(shot_frames[0]); k++) {
            if (s_frame_counter == shot_frames[k]) {
                data_cache_hit_invalidate(s_fb_pixels[show_idx], sizeof(s_fb_pixels[0]));
                herc_dump_shot(s_fb_pixels[show_idx], s_frame_counter);
            }
        }
    }
#endif

    if ((s_frame_counter % 30) == 0 || s_frame_counter == 1) {
        HLOG("[FRAME %lu] prims: f3=%lu f4=%lu ft3=%lu ft4=%lu g3=%lu g4=%lu gt3=%lu gt4=%lu sprt=%lu s8=%lu s16=%lu tile=%lu t1=%lu t8=%lu t16=%lu tpage=%lu area=%lu ofs=%lu other=%lu\n",
               (unsigned long)s_frame_counter,
               (unsigned long)s_prim_hist.poly_f3, (unsigned long)s_prim_hist.poly_f4,
               (unsigned long)s_prim_hist.poly_ft3, (unsigned long)s_prim_hist.poly_ft4,
               (unsigned long)s_prim_hist.poly_g3, (unsigned long)s_prim_hist.poly_g4,
               (unsigned long)s_prim_hist.poly_gt3, (unsigned long)s_prim_hist.poly_gt4,
               (unsigned long)s_prim_hist.sprt, (unsigned long)s_prim_hist.sprt_8,
               (unsigned long)s_prim_hist.sprt_16, (unsigned long)s_prim_hist.tile,
               (unsigned long)s_prim_hist.tile_1, (unsigned long)s_prim_hist.tile_8,
               (unsigned long)s_prim_hist.tile_16, (unsigned long)s_prim_hist.dr_tpage,
               (unsigned long)s_prim_hist.dr_area, (unsigned long)s_prim_hist.dr_offset,
               (unsigned long)s_prim_hist.other);
    }
}

uint32_t psyq_get_frame_counter(void) {
    return s_frame_counter;
}

/* =========================================================================
 * Bounded Texture Cache
 * =========================================================================
 * Duas caches independentes:
 *  - regioes de textura decodificadas (so indices/texels; NAO dependem da CLUT)
 *  - paletas (CLUT), decodificadas uma vez e validadas pela escrita na VRAM
 * A origem da regiao decodificada e alinhada a uma palavra da VRAM (4 texels CI4, 2 CI8): assim a decodificacao
 * converte palavras inteiras (sem laco por texel) e a regiao pode ser reaproveitada por quem a contem. */
#define TEX_CACHE_SIZE 140

static int texture_pitch(int format, int width) {
    int bytes = format == 0 ? (width + 1) / 2 : format == 1 ? width : width * 2;
    return (bytes + 7) & ~7;
}

static int texture_budget(int format) {
    (void)format;
    return 2048; /* CI usa a metade alta da TMEM para a TLUT; 15 bpp tambem fica em 2 KB para o cache de blocos */
}

/* Alinhamento da origem a uma palavra da VRAM e a folga de largura que isso pode acrescentar */
static inline int tex_align_mask(int format) { return format == 0 ? 3 : format == 1 ? 1 : 0; }
static inline int tex_slack(int format) { return format == 0 ? 6 : format == 1 ? 2 : 0; }

typedef struct {
    bool valid;
    uint32_t gen;   /* muda a cada preenchimento (ver s_gen_counter) */
    uint8_t pkey;   /* tpage & 0x1F: coluna e linha da pagina na VRAM */
    uint8_t format; /* 0=CI4, 1=CI8, 2=15-bit */
    uint8_t u, v;   /* origem (u alinhado a palavra) */
    uint16_t w, h;  /* dimensoes decodificadas (w inclui o deslocamento do alinhamento) */
    /* VRAM bounding box for invalidation */
    int16_t vram_x, vram_y, vram_w, vram_h;
    surface_t surf;
    uint64_t use_seq; /* sequencia global do ultimo comando enfileirado que le data */
    uint8_t data[2048] __attribute__((aligned(16)));
} TexCacheEntry;

#define PAL4_N 128   /* paletas CI4 (16 cores) */
#define PAL8_N 8     /* paletas CI8 (256 cores) */
typedef struct {
    bool valid;
    uint8_t format; /* 0=CI4 (16 cores), 1=CI8 (256 cores) */
    int16_t x, y;   /* posicao da CLUT na VRAM */
    uint32_t gen;
    uint64_t use_seq;
    /* Semitransparencia PS1: so os texels com o bit STP (bit 15) sao misturados; os demais ficam opacos.
     * opq mostra so os texels sem STP, stp so os com STP (duas passadas). */
    uint16_t *tlut, *opq, *stp;
} PalEntry;

static TexCacheEntry s_tex_cache[TEX_CACHE_SIZE];
static int16_t s_blk_map[32 * 3 * 64];   /* (pagina,formato,bloco) -> indice na cache; -1 = nenhum */
static PalEntry s_pal_cache[PAL4_N + PAL8_N];
static uint16_t s_pal4_data[PAL4_N][3][16] __attribute__((aligned(8)));
static uint16_t s_pal8_data[PAL8_N][3][256] __attribute__((aligned(8)));
static int16_t s_pal_map[1024];
static bool s_pal_ptrs_ready = false;

/* O RDP le data/tlut de forma assincrona (fila do RSP). Antes de reescrever uma
 * entrada que pode ainda estar na fila, esperamos o RSP esvaziar (uma vez por lote). */
static uint64_t s_tex_use_seq = 0;
static uint64_t s_tex_synced_seq = 0;

static void tex_cache_invalidate_rect(int16_t rx, int16_t ry, int16_t rw, int16_t rh) {
#ifdef HERC_PROF
    pf_inv_calls++; if (pf_inv_log < 6) { pf_inv_r[pf_inv_log][0]=rx; pf_inv_r[pf_inv_log][1]=ry; pf_inv_r[pf_inv_log][2]=rw; pf_inv_r[pf_inv_log][3]=rh; pf_inv_log++; }
#endif
    int rx1 = rx + rw;
    int ry1 = ry + rh;
    for (int i = 0; i < TEX_CACHE_SIZE; i++) {
        TexCacheEntry *e = &s_tex_cache[i];
        if (!e->valid) continue;
        int ex1 = e->vram_x + e->vram_w;
        int ey1 = e->vram_y + e->vram_h;
        if (!(rx >= ex1 || rx1 <= e->vram_x || ry >= ey1 || ry1 <= e->vram_y)) { e->valid = false;
#ifdef HERC_PROF
            pf_inv_hit++;
#endif
        }
    }
    for (int i = 0; i < PAL4_N + PAL8_N; i++) {
        PalEntry *p = &s_pal_cache[i];
        if (!p->valid) continue;
        int pw = p->format == 0 ? 16 : 256;
        if (!(rx >= p->x + pw || rx1 <= p->x || ry >= p->y + 1 || ry1 <= p->y)) p->valid = false;
    }
}

/* Espera o RDP terminar de ler data/tlut ja enfileirados, se a entrada a ser reescrita ainda pode estar na fila */
static inline void tex_cache_sync_for(uint64_t entry_use_seq) {
    if (entry_use_seq > s_tex_synced_seq) {
#ifdef HERC_PROF
        uint64_t pf_w0 = (uint64_t)timer_ticks();
#endif
#ifdef HERC_OSD_PROF
        osd_prof_rdp_begin();
#endif
        rdpq_sync_full(NULL, NULL);
        rspq_wait();
#ifdef HERC_OSD_PROF
        osd_prof_rdp_end();
#endif
#ifdef HERC_PROF
        pf_wait_t += (uint64_t)timer_ticks() - pf_w0; pf_wait_n++;
#endif
        s_tex_synced_seq = s_tex_use_seq;
    }
}

/* Paleta (CLUT) decodificada: 16 cores (CI4) ou 256 (CI8), em 3 variantes. Acerto por mapa direto (sem varredura);
 * substituicao LRU em cada reserva. Devolve NULL para formato sem paleta. */
static __attribute__((noinline)) PalEntry* pal_cache_get_slow(uint16_t clut, int format) {
    if (format > 1) return NULL;
    if (__builtin_expect(!s_pal_ptrs_ready, 0)) {
        for (int i = 0; i < PAL4_N; i++) {
            s_pal_cache[i].tlut = s_pal4_data[i][0]; s_pal_cache[i].opq = s_pal4_data[i][1]; s_pal_cache[i].stp = s_pal4_data[i][2];
        }
        for (int i = 0; i < PAL8_N; i++) {
            PalEntry *p = &s_pal_cache[PAL4_N + i];
            p->tlut = s_pal8_data[i][0]; p->opq = s_pal8_data[i][1]; p->stp = s_pal8_data[i][2];
        }
        s_pal_ptrs_ready = true;
    }
    const int x = (clut & 0x3F) * 16;
    const int y = (clut >> 6) & 0x1FF;
    const int map_idx = (((clut * 2 + format) * 2654435761u) >> 22) & 1023;
    int slot = s_pal_map[map_idx];
    if (slot >= 0) {
        PalEntry *p = &s_pal_cache[slot];
        if (p->valid && p->format == format && p->x == x && p->y == y) {
            p->use_seq = ++s_tex_use_seq;
#ifdef HERC_PROF
            pf_phit++;
#endif
            return p;
        }
    }
#ifdef HERC_PROF
    pf_pmiss++;
    uint64_t pf_t0 = (uint64_t)timer_ticks();
#endif
    const int lo = format == 0 ? 0 : PAL4_N, hi = format == 0 ? PAL4_N : PAL4_N + PAL8_N;
    int best = lo;
    uint64_t oldest = UINT64_MAX;
    for (int i = lo; i < hi; i++) {
        if (!s_pal_cache[i].valid) { best = i; break; }
        if (s_pal_cache[i].use_seq < oldest) { oldest = s_pal_cache[i].use_seq; best = i; }
    }
    PalEntry *p = &s_pal_cache[best];
    if (p->valid) {   /* desfaz o mapeamento da paleta que sai */
        const int omap = (((((uint32_t)(p->y << 6) | (uint32_t)(p->x >> 4)) * 2 + p->format) * 2654435761u) >> 22) & 1023;
        if (s_pal_map[omap] == best) s_pal_map[omap] = -1;
    }
    tex_cache_sync_for(p->use_seq);
    p->use_seq = ++s_tex_use_seq;
    p->valid = true;
    p->gen = ++s_gen_counter;
    p->format = (uint8_t)format;
    p->x = (int16_t)x;
    p->y = (int16_t)y;
    s_pal_map[map_idx] = (int16_t)best;
    const int n = format == 0 ? 16 : 256;
    bool from_atlas = herc_atlas_get_bound_palette(x, y, format, p->tlut);
    if (!from_atlas) {
        uint16_t row[256];
        herc_atlas_read_words(x, y, n, row);
        from_atlas = herc_atlas_read_palette(row, x, y, format, p->tlut);
        if (!from_atlas) {
#ifdef HERC_TEXTURE_TRACE
            s_runtime_pal_converts++;
#endif
            for (int i = 0; i < n; i++) {
                uint16_t c15 = row[i];
                uint16_t c = ps1_to_rdp_color(c15);
                p->tlut[i] = c;
                p->opq[i] = (c15 & 0x8000) ? 0 : c;
                p->stp[i] = (c15 & 0x8000) ? c : 0;
            }
        }
    }
    /* O RDP le a RAM direto: descarregar o cache de dados da CPU */
    data_cache_hit_writeback(p->tlut, n * 2);
    data_cache_hit_writeback(p->opq, n * 2);
    data_cache_hit_writeback(p->stp, n * 2);
#if defined(HERC_TEXTURE_TRACE) && defined(HERC_TEXTURE_READS)
    uint32_t trace_crc = texture_trace_buffer(UINT32_MAX, p->tlut, n * 2);
    trace_crc = texture_trace_buffer(trace_crc, p->opq, n * 2);
    trace_crc = texture_trace_buffer(trace_crc, p->stp, n * 2);
    debugf("[TEXREADY] %lu %lu palette %u %d %08lx\n",
           (unsigned long)s_frame_counter, (unsigned long)s_texture_trace_epoch, clut, format,
           (unsigned long)~trace_crc);
#endif
#ifdef HERC_PROF
    pf_conv_t += (uint64_t)timer_ticks() - pf_t0;
#endif
    return p;
}

/* Bloco de textura decodificado da grade fixa (64 texels de largura; altura 64 CI4, 32 CI8, 16 em 15 bpp: sempre
 * 2 KB). (bu, bv) e a origem do bloco na pagina e deve ser multipla do tamanho do bloco. O acerto e por mapa
 * direto (sem varredura); a substituicao e LRU. Quem desenha divide o poligono/sprite pelos limites dos blocos. */
static __attribute__((noinline)) TexCacheEntry* tex_cache_get_slow(uint16_t tpage, uint8_t format, uint8_t bu, uint8_t bv) {
    const uint8_t pkey = (uint8_t)(tpage & 0x1F);
    const int gh = (format == 0) ? 64 : (format == 1) ? 32 : 16;
    /* gh e potencia de 2 (64, 32, 16): bv / gh vira deslocamento (divu do VR4300 custa ~37 ciclos) */
    const int map_idx = ((pkey * 3 + format) * 64) + ((bv >> (format == 0 ? 6 : format == 1 ? 5 : 4)) * 4 + (bu >> 6));
    int slot = s_blk_map[map_idx];
    if (slot >= 0) {
        TexCacheEntry *e = &s_tex_cache[slot];
        if (e->valid && e->pkey == pkey && e->format == format && e->u == bu && e->v == bv) {
            e->use_seq = ++s_tex_use_seq;
#ifdef HERC_PROF
            pf_hit++;
#endif
            return e;
        }
    }
#ifdef HERC_PROF
    pf_miss++; pf_conv_px += 64u * gh;
    uint64_t pf_t0 = (uint64_t)timer_ticks();
#endif
    int best_slot = 0;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < TEX_CACHE_SIZE; i++) {
        if (!s_tex_cache[i].valid) { best_slot = i; break; }
        if (s_tex_cache[i].use_seq < oldest) { oldest = s_tex_cache[i].use_seq; best_slot = i; }
    }
    TexCacheEntry *e = &s_tex_cache[best_slot];
    if (e->valid) {   /* desfaz o mapeamento do bloco que sai */
        const int ogh = (e->format == 0) ? 64 : (e->format == 1) ? 32 : 16;
        const int oidx = ((e->pkey * 3 + e->format) * 64) + ((e->v / ogh) * 4 + (e->u >> 6));
        if (s_blk_map[oidx] == best_slot) s_blk_map[oidx] = -1;
    }
    tex_cache_sync_for(e->use_seq);
    e->use_seq = ++s_tex_use_seq;
    e->valid = true;
    e->gen = ++s_gen_counter;
    e->pkey = pkey;
    e->format = format;
    e->u = bu; e->v = bv; e->w = 64; e->h = (uint16_t)gh;
    s_blk_map[map_idx] = (int16_t)best_slot;

    const int page_x = (tpage & 0x0F) * 64;
    const int page_y = ((tpage >> 4) & 1) * 256;
    const int stride = texture_pitch(format, 64);

    static const tex_format_t formats[] = {FMT_CI4, FMT_CI8, FMT_RGBA16};
    const int words = 16 << format;
    const int w0 = page_x + bu / (4 >> format);
    if (!herc_atlas_read_tile(w0, page_y + bv, format, e->data)) {
#ifdef HERC_TEXTURE_TRACE
        s_runtime_block_converts++;
#endif
        const bool shadowed = herc_atlas_rect_shadowed(w0, page_y + bv, words, gh);
        uint16_t source[64];
        uint16_t *out = (uint16_t *)e->data;
        if (format == 0) {
            for (int row = 0; row < gh; ++row, out += words) {
                if (shadowed) herc_atlas_read_words(w0, page_y + bv + row, words, source);
                else herc_texture_read_span(w0, page_y + bv + row, words, source);
                for (int col = 0; col < words; ++col) {
                    uint16_t word = source[col];
                    out[col] = ((word & 15) << 12) | ((word & 0xf0) << 4) |
                               ((word & 0xf00) >> 4) | (word >> 12);
                }
            }
        } else if (format == 1) {
            for (int row = 0; row < gh; ++row, out += words) {
                if (shadowed) herc_atlas_read_words(w0, page_y + bv + row, words, source);
                else herc_texture_read_span(w0, page_y + bv + row, words, source);
                for (int col = 0; col < words; ++col) {
                    uint16_t word = source[col];
                    out[col] = (word << 8) | (word >> 8);
                }
            }
        } else {
            for (int row = 0; row < gh; ++row, out += words) {
                if (shadowed) herc_atlas_read_words(w0, page_y + bv + row, words, source);
                else herc_texture_read_span(w0, page_y + bv + row, words, source);
                for (int col = 0; col < words; ++col)
                    out[col] = ps1_to_rdp_color(source[col]);
            }
        }
    }
    e->surf = surface_make(e->data, formats[format], 64, gh, stride);

    /* Caixa da VRAM (em palavras) para invalidacao */
    const int tpw = 4 >> format;   /* texels por palavra */
    e->vram_x = (int16_t)((page_x + bu / tpw) & 1023); e->vram_w = (int16_t)(64 / tpw);
    e->vram_y = (int16_t)(page_y + bv);       e->vram_h = (int16_t)gh;

    /* O RDP le a RAM direto: descarregar o cache de dados da CPU */
    data_cache_hit_writeback(e->data, 2048);
#if defined(HERC_TEXTURE_TRACE) && defined(HERC_TEXTURE_READS)
    uint32_t trace_crc = ~texture_trace_buffer(UINT32_MAX, e->data, 2048);
    debugf("[TEXREADY] %lu %lu tile %u %u %u %u %08lx\n",
           (unsigned long)s_frame_counter, (unsigned long)s_texture_trace_epoch,
           tpage & 31u, format, bu, bv, (unsigned long)trace_crc);
#endif
#ifdef HERC_PROF
    { uint64_t d = (uint64_t)timer_ticks() - pf_t0; pf_conv_t += d; int fi = format > 2 ? 2 : format; pf_fmt_t[fi] += d; pf_fmt_px[fi] += 64u * gh; pf_fmt_n[fi]++; }
#endif
    return e;
}

/* Idem para a cache de paletas: acerto em linha; falta, formato sem paleta e primeira chamada vao para a versao completa. */
static inline __attribute__((always_inline)) PalEntry* pal_cache_get(uint16_t clut, int format) {
    if (format > 1) return NULL;
    if (__builtin_expect(s_pal_ptrs_ready, 1)) {
        const int x = (clut & 0x3F) * 16;
        const int y = (clut >> 6) & 0x1FF;
        const int map_idx = (((clut * 2 + format) * 2654435761u) >> 22) & 1023;
        const int slot = s_pal_map[map_idx];
        if (slot >= 0) {
            PalEntry *p = &s_pal_cache[slot];
            if (__builtin_expect(p->valid && p->format == format && p->x == x && p->y == y, 1)) {
                p->use_seq = ++s_tex_use_seq;
#ifdef HERC_PROF
                pf_phit++;
#endif
                return p;
            }
        }
    }
    return pal_cache_get_slow(clut, format);
}

/* Caminho de acerto da cache de blocos em linha no chamador (sem o prologo de 280 bytes de pilha da funcao inteira);
 * a falta cai em tex_cache_get_slow, que refaz a busca e preenche. Mesmo resultado e mesmos efeitos (use_seq). */
static inline __attribute__((always_inline)) TexCacheEntry* tex_cache_get(uint16_t tpage, uint8_t format, uint8_t bu, uint8_t bv) {
    const uint8_t pkey = (uint8_t)(tpage & 0x1F);
    const int map_idx = ((pkey * 3 + format) * 64) + ((bv >> (format == 0 ? 6 : format == 1 ? 5 : 4)) * 4 + (bu >> 6));
    const int slot = s_blk_map[map_idx];
    if (__builtin_expect(slot >= 0, 1)) {
        TexCacheEntry *e = &s_tex_cache[slot];
        if (__builtin_expect(e->valid && e->pkey == pkey && e->format == format && e->u == bu && e->v == bv, 1)) {
            e->use_seq = ++s_tex_use_seq;
#ifdef HERC_PROF
            pf_hit++;
#endif
            return e;
        }
    }
    return tex_cache_get_slow(tpage, format, bu, bv);
}

/* =========================================================================
 * Native Primitive Drawing
 * ========================================================================= */
/* Uma passada de desenho texturizado: modo, paleta, combinador, mistura (abr < 0 = opaco) e upload da textura.
 * PS1: abr 0 = B/2+F/2, 1 = B+F, 2 = B-F (aproximado por escurecimento), 3 = B+F/4.
 * Modo, paleta e textura iguais aos da passada anterior nao sao reenviados (ver s_ps / ps_invalidate). */
static __attribute__((noinline)) void herc_tex_pass_slow(TexCacheEntry *e, int tformat, PalEntry *palette, uint16_t *tlut, int abr,
                          uint8_t r0, uint8_t g0, uint8_t b0, uint8_t code, bool shaded) {
    const uint32_t tlut_gen = palette ? palette->gen : 0;
#ifdef HERC_PROF
    pf_pass++;
#endif
    /* Marcamos a leitura quando o DMA é enfileirado. Entre buscar a paleta e
     * desenhar, uma busca de textura pode atualizar s_tex_synced_seq, e vice-versa. */
    /* Variante de subtracao (HERC_SUB_IA16) nao usa o cache de estado */
#ifdef HERC_SUB_IA16
    const bool sub = (abr == 2 && tformat < 2);   /* Driver 2: escurece B*(1-intensidade); ainda nao medido no Ares */
#else
    const bool sub = false;
#endif
    if (sub) {
        ps_invalidate();
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_POINT);
        rdpq_mode_alphacompare(1);
        rdpq_mode_tlut(TLUT_IA16);
#ifdef HERC_TEX_QUEUE_AUDIT
        if (palette->use_seq <= s_tex_synced_seq) s_tlut_reads_after_wait++;
#endif
        palette->use_seq = ++s_tex_use_seq;
        rdpq_tex_upload_tlut(tlut, 0, tformat == 0 ? 16 : 256);
#ifdef HERC_OSD_PROF
        s_osd_clut++;
#endif
        uint8_t mi = r0 > g0 ? (r0 > b0 ? r0 : b0) : (g0 > b0 ? g0 : b0);
        int ma = (code & 1) ? 255 : (mi * 2 > 255 ? 255 : mi * 2);
        rdpq_set_prim_color(RGBA32(0, 0, 0, ma));
        rdpq_mode_combiner(RDPQ_COMBINER1((ZERO, ZERO, ZERO, ZERO), (TEX0, ZERO, PRIM, ZERO)));
        rdpq_mode_blender(RDPQ_BLENDER((IN_RGB, IN_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
#ifdef HERC_TEX_QUEUE_AUDIT
        if (e->use_seq <= s_tex_synced_seq) s_texture_reads_after_wait++;
#endif
        e->use_seq = ++s_tex_use_seq;
        rdpq_tex_upload(TILE0, &e->surf, NULL);
#ifdef HERC_OSD_PROF
        s_osd_tmem++;
#endif
        return;
    }

    /* Combinador: modulacao PS1 (128 = 1.0) */
    const int kind = shaded ? 0 : (((code & 1) != 0 || (r0 >= 128 && g0 >= 128 && b0 >= 128)) ? 1 : 2);
    uint8_t pr = 0, pg = 0, pb = 0;
    if (kind == 2) {
        pr = (r0 * 2 > 255) ? 255 : (r0 * 2);
        pg = (g0 * 2 > 255) ? 255 : (g0 * 2);
        pb = (b0 * 2 > 255) ? 255 : (b0 * 2);
    }

    if (!(s_ps.mode_ok && s_ps.tformat == tformat && s_ps.abr == abr && s_ps.kind == kind &&
          (kind != 2 || (s_ps.pr == pr && s_ps.pg == pg && s_ps.pb == pb)))) {
#ifdef HERC_PROF
        uint64_t pf_m0 = (uint64_t)timer_ticks(); pf_modeset++;
#endif
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_POINT);
        rdpq_mode_alphacompare(1);
        rdpq_mode_tlut(tformat < 2 ? TLUT_RGBA16 : TLUT_NONE);

        if (kind == 0) {
            rdpq_mode_combiner(RDPQ_COMBINER_TEX_SHADE);
        } else if (kind == 1) {
            rdpq_mode_combiner(RDPQ_COMBINER_TEX);
        } else {
            rdpq_set_prim_color(RGBA32(pr, pg, pb, 255));
            rdpq_mode_combiner(RDPQ_COMBINER_TEX_FLAT);
        }

        if (abr < 0) {
            rdpq_mode_blender(0);
        } else if (abr == 0) {
            rdpq_mode_blender(RDPQ_BLENDER((IN_RGB, FOG_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
            rdpq_set_fog_color(RGBA32(0, 0, 0, 128));
        } else if (abr == 1) {
            /* B+F: o RDP nao satura a soma (da a volta no overflow e gera cores aleatorias). Como o Diablo 1,
             * usa lerp com o que ja esta na tela: ~0,85F + 0,15B */
            rdpq_mode_blender(RDPQ_BLENDER((IN_RGB, FOG_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
            rdpq_set_fog_color(RGBA32(0, 0, 0, 217));
        } else if (abr == 2) {
            /* B-F: o RDP nao subtrai; escurece o fundo em 25% (como o Diablo 1: fades e sombras sao sobreposicoes escuras) */
            rdpq_mode_blender(RDPQ_BLENDER((FOG_RGB, FOG_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
            rdpq_set_fog_color(RGBA32(0, 0, 0, 64));
        } else {
            /* B+F/4 como lerp (sem overflow): ~0,2F + 0,8B */
            rdpq_mode_blender(RDPQ_BLENDER((IN_RGB, FOG_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
            rdpq_set_fog_color(RGBA32(0, 0, 0, 51));
        }
#ifdef HERC_PROF
        pf_mode_t += (uint64_t)timer_ticks() - pf_m0;
#endif
        s_ps.mode_ok = true;
        s_ps.tformat = tformat; s_ps.abr = abr; s_ps.kind = kind; s_ps.pr = pr; s_ps.pg = pg; s_ps.pb = pb;
    }

    if (tformat < 2 && !(s_ps.tlut_ok && s_ps.tlut == tlut && s_ps.tlut_gen == tlut_gen)) {
#ifdef HERC_PROF
        uint64_t pf_l0 = (uint64_t)timer_ticks(); pf_tlutup++;
#endif
#ifdef HERC_TEX_QUEUE_AUDIT
        if (palette->use_seq <= s_tex_synced_seq) s_tlut_reads_after_wait++;
#endif
        palette->use_seq = ++s_tex_use_seq;
        rdpq_tex_upload_tlut(tlut, 0, tformat == 0 ? 16 : 256);
#ifdef HERC_OSD_PROF
        s_osd_clut++;
#endif
#ifdef HERC_PROF
        pf_tlutup_t += (uint64_t)timer_ticks() - pf_l0;
#endif
        s_ps.tlut_ok = true; s_ps.tlut = tlut; s_ps.tlut_gen = tlut_gen;
    }
    if (!(s_ps.tex_ok && s_ps.tex == e && s_ps.tex_gen == e->gen)) {
#ifdef HERC_PROF
        uint64_t pf_u0 = (uint64_t)timer_ticks(); pf_texup++;
#endif
#ifdef HERC_TEX_QUEUE_AUDIT
        if (e->use_seq <= s_tex_synced_seq) s_texture_reads_after_wait++;
#endif
        e->use_seq = ++s_tex_use_seq;
        herc_tmem_load(e->data, tformat);
#ifdef HERC_PROF
        pf_texup_t += (uint64_t)timer_ticks() - pf_u0;
#endif
        s_ps.tex_ok = true; s_ps.tex = e; s_ps.tex_gen = e->gen;
    }
}
#ifndef HERC_SUB_IA16
/* Passada em linha: se modo, paleta e textura ja sao os do RDP (caso comum) nao ha nada a enviar e nao se paga o prologo
 * da funcao completa; qualquer diferenca cai em herc_tex_pass_slow (a funcao original, sem mudanca). */
static inline __attribute__((always_inline)) void herc_tex_pass(TexCacheEntry *e, int tformat, PalEntry *palette, uint16_t *tlut, int abr,
                                  uint8_t r0, uint8_t g0, uint8_t b0, uint8_t code, bool shaded) {
    const int kind = shaded ? 0 : (((code & 1) != 0 || (r0 >= 128 && g0 >= 128 && b0 >= 128)) ? 1 : 2);
    uint8_t pr = 0, pg = 0, pb = 0;
    if (kind == 2) {
        pr = (r0 * 2 > 255) ? 255 : (r0 * 2);
        pg = (g0 * 2 > 255) ? 255 : (g0 * 2);
        pb = (b0 * 2 > 255) ? 255 : (b0 * 2);
    }
    if (__builtin_expect(s_ps.mode_ok && s_ps.tformat == tformat && s_ps.abr == abr && s_ps.kind == kind &&
                         (kind != 2 || (s_ps.pr == pr && s_ps.pg == pg && s_ps.pb == pb)) &&
                         (tformat >= 2 || (s_ps.tlut_ok && s_ps.tlut == tlut && s_ps.tlut_gen == (palette ? palette->gen : 0u))) &&
                         s_ps.tex_ok && s_ps.tex == e && s_ps.tex_gen == e->gen, 1)) {
#ifdef HERC_PROF
        pf_pass++;
#endif
        return;
    }
    herc_tex_pass_slow(e, tformat, palette, tlut, abr, r0, g0, b0, code, shaded);
}
#else
#define herc_tex_pass herc_tex_pass_slow
#endif
static void draw_sprt_impl(int16_t x0, int16_t y0, int16_t w, int16_t h,
                      uint8_t u0, uint8_t v0, uint16_t tpage, uint16_t clut,
                      uint8_t r0, uint8_t g0, uint8_t b0, uint8_t code) {
    if (w <= 0 || h <= 0) return;
    psyq_ensure_rdpq_attached();

    int tformat = (tpage >> 7) & 3;
    if (tformat > 2) tformat = 0;
    const int gh = (tformat == 0) ? 64 : (tformat == 1) ? 32 : 16;

    int passes = ((code & 2) && tformat < 2) ? 2 : 1;
    int abr = (tpage >> 5) & 3;
    PalEntry *pe = pal_cache_get(clut, tformat);
    /* O sprite e dividido pelos limites dos blocos da pagina (a textura da PS1 da a volta em 256) */
    for (int oy = 0; oy < h; ) {
        const int vv = (v0 + oy) & 255;
        const int bv = vv - (vv % gh);
        int ph = bv + gh - vv; if (ph > h - oy) ph = h - oy;
        for (int ox = 0; ox < w; ) {
            const int uu = (u0 + ox) & 255;
            const int bu = uu & ~63;
            int pw = bu + 64 - uu; if (pw > w - ox) pw = w - ox;
            TexCacheEntry *e = tex_cache_get(tpage, tformat, (uint8_t)bu, (uint8_t)bv);
            const int draw_x = x0 + ox, draw_y = y0 + oy;
            for (int pass = 0; pass < passes; pass++) {
                uint16_t *tl = !pe ? NULL : (passes == 2) ? (pass == 0 ? pe->opq : pe->stp) : pe->tlut;
                int blend = (code & 2) ? ((passes == 2 && pass == 0) ? -1 : abr) : -1;
                herc_tex_pass(e, tformat, pe, tl, blend, r0, g0, b0, code, false);
                rdpq_texture_rectangle(TILE0, draw_x, draw_y, draw_x + pw, draw_y + ph, uu - bu, vv - bv);
            }
            ox += pw;
        }
        oy += ph;
    }
}

/* Vertice no espaco da textura: x,y de tela e u,v continuos (texels desde o canto da caixa) */
typedef struct { float x, y, u, v; float rgb[3]; } PolyV;

static inline void polyv_copy(PolyV *d, const PolyV *s) {
    d->x = s->x; d->y = s->y; d->u = s->u; d->v = s->v;
    d->rgb[0] = s->rgb[0]; d->rgb[1] = s->rgb[1]; d->rgb[2] = s->rgb[2];
}

/* Recorta o poligono contra u/v >= ou <= limite (Sutherland-Hodgman); interpola x,y,u,v.
 * Mesma conta (mesma ordem de operacoes em float) da versao com copia de estrutura por memcpy; so que:
 * (1) copias campo a campo, sem chamar memcpy; (2) se todos os vertices ficam dentro devolve o proprio `in` (sem copiar);
 * (3) se todos ficam fora devolve 0 vertices sem tocar em `out`. Devolve o ponteiro do resultado e o numero em *pm. */
static const PolyV *poly_clip(const PolyV *in, int n, PolyV *out, int use_v, float bound, int keep_ge, int *pm) {
    unsigned inside = 0;
    for (int i = 0; i < n; i++) {
        float c = use_v ? in[i].v : in[i].u;
        inside |= (unsigned)(keep_ge ? (c >= bound) : (c <= bound)) << i;
    }
    if (inside == (1u << n) - 1u) { *pm = n; return in; }
    if (inside == 0u) { *pm = 0; return out; }
    int m = 0;
    for (int i = 0; i < n; i++) {
        const PolyV *a = &in[i], *b = &in[i + 1 == n ? 0 : i + 1];
        const bool ia = (inside >> i) & 1u;
        const bool ib = (inside >> (i + 1 == n ? 0 : i + 1)) & 1u;
        if (ia) polyv_copy(&out[m++], a);
        if (ia != ib) {
            float ca = use_v ? a->v : a->u, cb = use_v ? b->v : b->u;
            float t = (bound - ca) / (cb - ca);
            PolyV *c = &out[m++];
            c->x = a->x + (b->x - a->x) * t;
            c->y = a->y + (b->y - a->y) * t;
            c->u = a->u + (b->u - a->u) * t;
            c->v = a->v + (b->v - a->v) * t;
            for (int channel = 0; channel < 3; channel++)
                c->rgb[channel] = a->rgb[channel] + (b->rgb[channel] - a->rgb[channel]) * t;
        }
    }
    *pm = m;
    return out;
}

/* Recorta um triangulo ao retangulo de textura [u0,u1]x[v0,v1]; devolve o numero de vertices (0 ou >= 3) e em *res
 * o ponteiro do resultado (pode ser o proprio triangulo, ou um dos dois buffers sa/sb de 12 vertices) */
static int tri_clip_to_tile(const PolyV *tri, float u0, float u1, float v0, float v1, PolyV *sa, PolyV *sb, const PolyV **res) {
    int n = 3;
    const PolyV *p = poly_clip(tri, n, sa, 0, u0, 1, &n); if (n < 3) return 0;
    p = poly_clip(p, n, sb, 0, u1, 0, &n); if (n < 3) return 0;
    p = poly_clip(p, n, sa, 1, v0, 1, &n); if (n < 3) return 0;
    p = poly_clip(p, n, sb, 1, v1, 0, &n);
    if (n < 3) return 0;
    *res = p;
    return n;
}

static void draw_textured_poly_impl(int n_verts, const int16_t *x, const int16_t *y,
                               const uint8_t *u, const uint8_t *v,
                               uint16_t tpage, uint16_t clut,
                               const uint8_t colors[4][3], uint8_t code) {
#ifdef HERC_PROF
    pf_poly++;
    {   /* tamanho na tela (caixa envolvente) e tamanho da regiao UV: mostra se sao ladrilhos pequenos */
        extern uint32_t g_pf_size[4], g_pf_uv[4]; uint64_t g_pf_part[3];
        int x0 = x[0], x1 = x[0], y0 = y[0], y1 = y[0], u0 = u[0], u1 = u[0], v0 = v[0], v1 = v[0];
        for (int i = 1; i < n_verts; i++) {
            x0 = x[i] < x0 ? x[i] : x0; x1 = x[i] > x1 ? x[i] : x1; y0 = y[i] < y0 ? y[i] : y0; y1 = y[i] > y1 ? y[i] : y1;
            u0 = u[i] < u0 ? u[i] : u0; u1 = u[i] > u1 ? u[i] : u1; v0 = v[i] < v0 ? v[i] : v0; v1 = v[i] > v1 ? v[i] : v1;
        }
        int s = (x1 - x0) > (y1 - y0) ? (x1 - x0) : (y1 - y0); int t = (u1 - u0) > (v1 - v0) ? (u1 - u0) : (v1 - v0);
        g_pf_size[s <= 16 ? 0 : s <= 32 ? 1 : s <= 64 ? 2 : 3]++; g_pf_uv[t <= 16 ? 0 : t <= 32 ? 1 : t <= 64 ? 2 : 3]++;
    }
#endif
    bool shaded = (code & 0x11) == 0x10;
    const int tex_offset = shaded ? 6 : 2;

    /* Reject a polygon only if all its vertices are outside the same
     * scissor edge. Use the original path for degenerate draw areas. */
    const HercRect *buffer = &s_draw_buffers[s_draw_buf_idx];
    const HercRect *clip = &s_cur_drawenv.clip;
    int left = clip->x;
    int top = clip->y - buffer->y;
    int right = left + clip->w;
    int bottom = top + clip->h;
    if (clip->w > 0 && clip->h > 0 && right > 0 && bottom > 0 &&
        left < buffer->w && top < buffer->h) {
        if (left < 0) left = 0;
        if (top < 0) top = 0;
        if (right > buffer->w) right = buffer->w;
        if (bottom > buffer->h) bottom = buffer->h;
        unsigned outside = 15;
        for (int i = 0; i < n_verts && outside; i++)
            outside &= (x[i] < left) | ((x[i] >= right) << 1) |
                       ((y[i] < top) << 2) | ((y[i] >= bottom) << 3);
        if (outside) return;
    }

    psyq_ensure_rdpq_attached();
    int tformat = (tpage >> 7) & 3;
    if (tformat > 2) tformat = 0;

    uint8_t min_u = 255, max_u = 0, min_v = 255, max_v = 0;
    for (int i = 0; i < n_verts; i++) {
        if (u[i] < min_u) min_u = u[i];
        if (u[i] > max_u) max_u = u[i];
        if (v[i] < min_v) min_v = v[i];
        if (v[i] > max_v) max_v = v[i];
    }
    const int gh = (tformat == 0) ? 64 : (tformat == 1) ? 32 : 16;
    const int bu0 = min_u & ~63, bu1 = max_u & ~63;                    /* faixa de blocos que o poligono toca */
    const int bv0 = min_v - (min_v % gh), bv1 = max_v - (max_v % gh);
    const bool split_texture = (bu0 != bu1) || (bv0 != bv1);
    if (!split_texture) {
        /* Caminho inteiro: o poligono cabe em UM bloco. Sem floats: x,y*4, (u,v - origem do bloco)*32, cor empacotada. */
        int16_t px[4], py[4], ps[4], pt[4];
        uint32_t rgba[4];
        for (int i = 0; i < n_verts; i++) {
            px[i] = (int16_t)(x[i] * 4); py[i] = (int16_t)(y[i] * 4);
            ps[i] = (int16_t)((u[i] - bu0) * 32); pt[i] = (int16_t)((v[i] - bv0) * 32);
            if (shaded) {
                uint32_t cr = colors[i][0], cg = colors[i][1], cb = colors[i][2];
                cr = cr < 128 ? (cr * 255 + 64) >> 7 : 255;   /* idem intensidade/128 * 255 arredondado */
                cg = cg < 128 ? (cg * 255 + 64) >> 7 : 255;
                cb = cb < 128 ? (cb * 255 + 64) >> 7 : 255;
                rgba[i] = (cr << 24) | (cg << 16) | (cb << 8) | 255u;
            } else {
                rgba[i] = 0xFFFFFFFFu;
            }
        }
#ifdef HERC_PROF
        extern uint64_t g_pf_part[3]; uint64_t pf_a = (uint64_t)timer_ticks();
#endif
        TexCacheEntry *e = tex_cache_get(tpage, tformat, (uint8_t)bu0, (uint8_t)bv0);
        PalEntry *pe = pal_cache_get(clut, tformat);
#ifdef HERC_PROF
        uint64_t pf_b = (uint64_t)timer_ticks(); g_pf_part[1] += pf_b - pf_a;
#endif
        const int passes = ((code & 2) && tformat < 2) ? 2 : 1;
        const int abr = (tpage >> 5) & 3;
        for (int pass = 0; pass < passes; pass++) {
            uint16_t *tl = !pe ? NULL : (passes == 2) ? (pass == 0 ? pe->opq : pe->stp) : pe->tlut;
            int blend = (code & 2) ? ((passes == 2 && pass == 0) ? -1 : abr) : -1;
            herc_tex_pass(e, tformat, pe, tl, blend, colors[0][0], colors[0][1], colors[0][2], code, shaded);
#ifdef HERC_PROF
            uint64_t pf_g0 = (uint64_t)timer_ticks(); g_pf_part[2] += pf_g0 - pf_b; pf_b = pf_g0;
#endif
            herc_emit_tex_tri_i(px, py, ps, pt, rgba, 0, 1, 2);
            if (n_verts == 4) herc_emit_tex_tri_i(px, py, ps, pt, rgba, 1, 3, 2);
#ifdef HERC_PROF
            pf_tri_t += (uint64_t)timer_ticks() - pf_g0;
#endif
        }
        return;
    }

    /* Triangulos em coordenadas continuas de textura (u-min_u, v-min_v) */
    PolyV tris[2][3];
    int ntri = (n_verts == 4) ? 2 : 1;
    static const int idx[2][3] = { {0, 1, 2}, {1, 3, 2} };
    for (int t = 0; t < ntri; t++) {
        for (int k = 0; k < 3; k++) {
            int i = idx[t][k];
            tris[t][k].x = (float)x[i];
            tris[t][k].y = (float)y[i];
            tris[t][k].u = (float)(u[i] - min_u);
            tris[t][k].v = (float)(v[i] - min_v);
            for (int channel = 0; channel < 3; channel++) {
                int intensity = shaded ? colors[i][channel] : 0;
                tris[t][k].rgb[channel] = intensity < 128 ? intensity * (1.0f / 128.0f) : 1.0f;
            }
        }
    }

    const int passes = ((code & 2) && tformat < 2) ? 2 : 1;
    const int abr = (tpage >> 5) & 3;
    PalEntry *pe = pal_cache_get(clut, tformat);
#ifdef HERC_TRI_BBOX
    /* Caixa U/V de cada triangulo: um bloco que ela nao toca (estritamente fora) daria 0 vertices no recorte, entao
     * pula os quatro poly_clip (mesmo resultado; os limites sao inteiros e os u,v interpolados ficam dentro da caixa). */
    float bb_u0[2], bb_u1[2], bb_v0[2], bb_v1[2];
    for (int t = 0; t < ntri; t++) {
        bb_u0[t] = bb_u1[t] = tris[t][0].u; bb_v0[t] = bb_v1[t] = tris[t][0].v;
        for (int k = 1; k < 3; k++) {
            if (tris[t][k].u < bb_u0[t]) bb_u0[t] = tris[t][k].u;
            if (tris[t][k].u > bb_u1[t]) bb_u1[t] = tris[t][k].u;
            if (tris[t][k].v < bb_v0[t]) bb_v0[t] = tris[t][k].v;
            if (tris[t][k].v > bb_v1[t]) bb_v1[t] = tris[t][k].v;
        }
    }
#endif

    for (int bv = bv0; bv <= bv1; bv += gh) {
        for (int bu = bu0; bu <= bu1; bu += 64) {
            /* Limites do bloco em coordenadas relativas a (min_u, min_v) */
            const float tu0 = (float)(bu - min_u), tu1 = (float)(bu + 64 - min_u);
            const float tv0 = (float)(bv - min_v), tv1 = (float)(bv + gh - min_v);

            PolyV clip_a[2][12], clip_b[2][12];
            const PolyV *vertices[2] = {tris[0], tris[1]};
            int cn[2] = {3, 3};
            if (split_texture) {
                bool any = false;
                for (int t = 0; t < ntri; t++) {
#ifdef HERC_TRI_BBOX
                    if (bb_u1[t] < tu0 || bb_u0[t] > tu1 || bb_v1[t] < tv0 || bb_v0[t] > tv1) { cn[t] = 0; continue; }
#endif
                    cn[t] = tri_clip_to_tile(tris[t], tu0, tu1, tv0, tv1, clip_a[t], clip_b[t], &vertices[t]);
                    if (cn[t]) any = true;
                }
                if (!any) continue;
            }

            TexCacheEntry *e = tex_cache_get(tpage, tformat, (uint8_t)bu, (uint8_t)bv);
            const float u_off = (float)(min_u - bu);   /* coordenada no bloco = u relativo + (min_u - origem do bloco) */
            const float v_off = (float)(min_v - bv);

            for (int pass = 0; pass < passes; pass++) {
                uint16_t *tl = !pe ? NULL : (passes == 2) ? (pass == 0 ? pe->opq : pe->stp) : pe->tlut;
                int blend = (code & 2) ? ((passes == 2 && pass == 0) ? -1 : abr) : -1;
                herc_tex_pass(e, tformat, pe, tl, blend, colors[0][0], colors[0][1], colors[0][2], code, shaded);
                for (int t = 0; t < ntri; t++) {
                    int n = cn[t];
                    if (!n) continue;
                    float vt[12][9];
                    for (int i = 0; i < n; i++) {
                        const PolyV *vertex = &vertices[t][i];
                        vt[i][0] = vertex->x;
                        vt[i][1] = vertex->y;
                        if (shaded) {
                            vt[i][2] = vertex->rgb[0];
                            vt[i][3] = vertex->rgb[1];
                            vt[i][4] = vertex->rgb[2];
                            vt[i][5] = 1.0f;
                        }
                        vt[i][tex_offset] = vertex->u + u_off;
                        vt[i][tex_offset + 1] = vertex->v + v_off;
                        vt[i][tex_offset + 2] = 1.0f;
                    }
#ifdef HERC_PROF
                    uint64_t pf_g0 = (uint64_t)timer_ticks();
#endif
                    for (int i = 1; i + 1 < n; i++)
                        herc_emit_tex_tri(vt[0], vt[i], vt[i + 1], shaded, tex_offset);
#ifdef HERC_PROF
                    pf_tri_t += (uint64_t)timer_ticks() - pf_g0;
#endif
                }
            }
        }
    }
}
static void move_image(int16_t rx, int16_t ry, int16_t rw, int16_t rh, int16_t dst_x, int16_t dst_y);

#ifdef HERC_PROF
static void draw_textured_poly(int n_verts, const int16_t *x, const int16_t *y, const uint8_t *u, const uint8_t *v,
                               uint16_t tpage, uint16_t clut, const uint8_t colors[4][3], uint8_t code) {
    uint64_t t0 = (uint64_t)timer_ticks();
    draw_textured_poly_impl(n_verts, x, y, u, v, tpage, clut, colors, code);
    pf_poly_t += (uint64_t)timer_ticks() - t0;
}
static void draw_sprt(int16_t x0, int16_t y0, int16_t w, int16_t h, uint8_t u0, uint8_t v0, uint16_t tpage, uint16_t clut,
                      uint8_t r0, uint8_t g0, uint8_t b0, uint8_t code) {
    uint64_t t0 = (uint64_t)timer_ticks(); pf_sprt_n++;
    draw_sprt_impl(x0, y0, w, h, u0, v0, tpage, clut, r0, g0, b0, code);
    pf_sprt_t += (uint64_t)timer_ticks() - t0;
}
#else
#define draw_textured_poly draw_textured_poly_impl
#define draw_sprt draw_sprt_impl
#endif
/* Drawing-state packets (DR_MODE/DR_TPAGE and DR_AREA/DR_OFFSET words). Used for
 * PS1 packets in the ordering table and for the native records of the same packets. */
static void apply_mode_packet(uint8_t code, const uint32_t *words, uint32_t len) {
    if (code == 0xE1) {
        /* DR_TPAGE */
        s_prim_hist.dr_tpage++;
        s_cur_drawenv.tpage = (uint16_t)(words[0] & 0x00FFFFFF);
        return;
    }
    /* An ordering-table node can carry both halves of a draw-area update. */
    for (uint32_t i = 0; i < len; i++) {
        uint32_t word = words[i];
        switch (word >> 24) {
        case 0xE3: {
            int right = s_cur_drawenv.clip.x + s_cur_drawenv.clip.w;
            int bottom = s_cur_drawenv.clip.y + s_cur_drawenv.clip.h;
            s_cur_drawenv.clip.x = word & 1023;
            s_cur_drawenv.clip.y = (word >> 10) & 511;
            s_cur_drawenv.clip.w = right - s_cur_drawenv.clip.x;
            s_cur_drawenv.clip.h = bottom - s_cur_drawenv.clip.y;
            s_prim_hist.dr_area++;
            break;
        }
        case 0xE4:
            s_cur_drawenv.clip.w = (word & 1023) + 1 - s_cur_drawenv.clip.x;
            s_cur_drawenv.clip.h = ((word >> 10) & 511) + 1 - s_cur_drawenv.clip.y;
            s_prim_hist.dr_area++;
            break;
        case 0xE5: {
            int ox = word & 2047;
            int oy = (word >> 11) & 2047;
            s_cur_drawenv.ofs[0] = ox >= 1024 ? ox - 2048 : ox;
            s_cur_drawenv.ofs[1] = oy >= 1024 ? oy - 2048 : oy;
            s_prim_hist.dr_offset++;
            break;
        }
        }
    }
    if (code == 0xE3 || code == 0xE4)
        apply_draw_scissor(false);
    s_drawenv_gen++;
}
static void draw_flat_gouraud_poly(bool is_quad, bool is_gouraud,
                                   const int16_t x[4], const int16_t y[4],
                                   const uint8_t colors[4][3]) {
    if (is_gouraud) {
        if (is_quad) s_prim_hist.poly_g4++; else s_prim_hist.poly_g3++;
        rdpq_set_mode_standard();
        rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
        float v[4][6];
        int nv = is_quad ? 4 : 3;
        for (int i = 0; i < nv; i++) {
            v[i][0] = (float)x[i];
            v[i][1] = (float)y[i];
            v[i][2] = colors[i][0] * (1.0f / 255.0f);
            v[i][3] = colors[i][1] * (1.0f / 255.0f);
            v[i][4] = colors[i][2] * (1.0f / 255.0f);
            v[i][5] = 1.0f;
        }
        rdpq_triangle(&TRIFMT_SHADE, v[0], v[1], v[2]);
        if (is_quad) rdpq_triangle(&TRIFMT_SHADE, v[1], v[3], v[2]);
    } else {
        if (is_quad) s_prim_hist.poly_f4++; else s_prim_hist.poly_f3++;
        rdpq_set_mode_standard();
        rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
        rdpq_set_prim_color(RGBA32(colors[0][0], colors[0][1], colors[0][2], 255));
        float v0[2] = { (float)x[0], (float)y[0] };
        float v1[2] = { (float)x[1], (float)y[1] };
        float v2[2] = { (float)x[2], (float)y[2] };
        rdpq_triangle(&TRIFMT_FILL, v0, v1, v2);
        if (is_quad) {
            float v3[2] = { (float)x[3], (float)y[3] };
            rdpq_triangle(&TRIFMT_FILL, v1, v3, v2);
        }
    }
}

static void draw_tile_rect(int16_t x0, int16_t y0, int16_t w, int16_t h,
                           uint8_t r0, uint8_t g0, uint8_t b0, uint8_t code) {
    if (w <= 0 || h <= 0) return;
    if ((code & 2) != 0) {
        rdpq_set_mode_standard();
        rdpq_set_prim_color(RGBA32(r0, g0, b0, 255));
        rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
        rdpq_mode_blender(RDPQ_BLENDER((IN_RGB, IN_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
        rdpq_fill_rectangle(x0, y0, x0 + w, y0 + h);
    } else {
        rdpq_set_mode_fill(RGBA32(r0, g0, b0, 255));
        rdpq_fill_rectangle(x0, y0, x0 + w, y0 + h);
    }
}

static void draw_primitive(uint32_t p, uint8_t code, uint32_t len) {
    /* SetDrawMove prefixes the VRAM copy command with a texture-cache flush. */
    if (code == 0x01 && len == 5) {
        p += 4;
        code = n64_mem_read_u8(p + 7);
        len--;
    }
    if (code == 0x80 && len >= 4) {
        move_image(n64_mem_read_u16(p + 8), n64_mem_read_u16(p + 10),
                   n64_mem_read_u16(p + 16), n64_mem_read_u16(p + 18),
                   n64_mem_read_u16(p + 12), n64_mem_read_u16(p + 14));
        return;
    }
    psyq_ensure_rdpq_attached();
    int y_base = s_draw_buffers[s_draw_buf_idx].y;
    int ofx = s_cur_drawenv.ofs[0];
    int ofy = s_cur_drawenv.ofs[1] - y_base;

    uint8_t type = code & 0xF0;

    if (code >= 0xE1 && code <= 0xE5) {
        uint32_t words[4] = {0};
        uint32_t count = len > 4 ? 4 : len;
        for (uint32_t i = 0; i < count; i++) words[i] = n64_mem_read_u32(p + 4 + i * 4);
        apply_mode_packet(code, words, count);
        return;
    }

    s_prims_since_present = true; /* primitiva de desenho (nao so estado): ha conteudo novo para apresentar */

    /* Tudo que nao for poligono ou sprite texturizado muda o modo do RDP por conta propria */
    if (!((code & 0x04) && (type == 0x20 || type == 0x30 || type == 0x60 || type == 0x70)))
        ps_invalidate();

    /* Polygons (0x20..0x3F) */
    if (type == 0x20 || type == 0x30) {
        bool is_quad = (code & 0x08) != 0;
        bool is_tex = (code & 0x04) != 0;
        bool is_gouraud = (code & 0x10) != 0;
        uint8_t r0 = n64_mem_read_u8(p + 4);
        uint8_t g0 = n64_mem_read_u8(p + 5);
        uint8_t b0 = n64_mem_read_u8(p + 6);

        if (!is_tex) {
            int16_t x[4] = {0}, y[4] = {0};
            uint8_t colors[4][3] = {{r0, g0, b0}};
            if (is_gouraud) {
                x[0] = (int16_t)n64_mem_read_u16(p + 8) + ofx;
                y[0] = (int16_t)n64_mem_read_u16(p + 10) + ofy;
                colors[1][0] = n64_mem_read_u8(p + 12);
                colors[1][1] = n64_mem_read_u8(p + 13);
                colors[1][2] = n64_mem_read_u8(p + 14);
                x[1] = (int16_t)n64_mem_read_u16(p + 16) + ofx;
                y[1] = (int16_t)n64_mem_read_u16(p + 18) + ofy;
                colors[2][0] = n64_mem_read_u8(p + 20);
                colors[2][1] = n64_mem_read_u8(p + 21);
                colors[2][2] = n64_mem_read_u8(p + 22);
                x[2] = (int16_t)n64_mem_read_u16(p + 24) + ofx;
                y[2] = (int16_t)n64_mem_read_u16(p + 26) + ofy;
                if (is_quad) {
                    colors[3][0] = n64_mem_read_u8(p + 28);
                    colors[3][1] = n64_mem_read_u8(p + 29);
                    colors[3][2] = n64_mem_read_u8(p + 30);
                    x[3] = (int16_t)n64_mem_read_u16(p + 32) + ofx;
                    y[3] = (int16_t)n64_mem_read_u16(p + 34) + ofy;
                }
            } else {
                x[0] = (int16_t)n64_mem_read_u16(p + 8) + ofx;
                y[0] = (int16_t)n64_mem_read_u16(p + 10) + ofy;
                x[1] = (int16_t)n64_mem_read_u16(p + 12) + ofx;
                y[1] = (int16_t)n64_mem_read_u16(p + 14) + ofy;
                x[2] = (int16_t)n64_mem_read_u16(p + 16) + ofx;
                y[2] = (int16_t)n64_mem_read_u16(p + 18) + ofy;
                if (is_quad) {
                    x[3] = (int16_t)n64_mem_read_u16(p + 20) + ofx;
                    y[3] = (int16_t)n64_mem_read_u16(p + 22) + ofy;
                }
            }
            draw_flat_gouraud_poly(is_quad, is_gouraud, x, y, colors);
            return;
        } else {
            /* FT packets store XY/UV pairs. GT packets also store a color before each XY. */
            int vertex_count = is_quad ? 4 : 3;
            int vertex_stride = is_gouraud ? 12 : 8;
            uint32_t words = (vertex_count * vertex_stride + (is_gouraud ? 0 : 4)) / 4;
            if (len < words) return;
            if (is_gouraud) {
                if (is_quad) s_prim_hist.poly_gt4++;
                else s_prim_hist.poly_gt3++;
            } else {
                if (is_quad) s_prim_hist.poly_ft4++;
                else s_prim_hist.poly_ft3++;
            }

            int16_t x[4], y[4];
            uint8_t u[4], v[4];
            uint8_t colors[4][3] = {{r0, g0, b0}};
            uint32_t first_xy = p + 8;
            uint16_t clut = n64_mem_read_u16(first_xy + 6);
            uint16_t tpage = n64_mem_read_u16(first_xy + vertex_stride + 6);
            for (int i = 0; i < vertex_count; i++) {
                uint32_t xy = first_xy + i * vertex_stride;
                x[i] = (int16_t)n64_mem_read_u16(xy) + ofx;
                y[i] = (int16_t)n64_mem_read_u16(xy + 2) + ofy;
                u[i] = n64_mem_read_u8(xy + 4);
                v[i] = n64_mem_read_u8(xy + 5);
                if (is_gouraud && i != 0) {
                    colors[i][0] = n64_mem_read_u8(xy - 4);
                    colors[i][1] = n64_mem_read_u8(xy - 3);
                    colors[i][2] = n64_mem_read_u8(xy - 2);
                }
            }
            draw_textured_poly(vertex_count, x, y, u, v, tpage, clut, colors, code);
            return;
        }
    }

    /* Rectangles / Sprites / Tiles (0x60..0x7F) */
    if (type == 0x60 || type == 0x70) {
        uint8_t r0 = n64_mem_read_u8(p + 4);
        uint8_t g0 = n64_mem_read_u8(p + 5);
        uint8_t b0 = n64_mem_read_u8(p + 6);
        int16_t x0 = (int16_t)n64_mem_read_u16(p + 8) + ofx;
        int16_t y0 = (int16_t)n64_mem_read_u16(p + 10) + ofy;
        int16_t w = 0, h = 0;

        uint8_t kind = code & 0xFC;
        bool tex = (kind == 0x64 || kind == 0x74 || kind == 0x7C);

        uint8_t u0 = 0, v0 = 0;
        uint16_t clut = 0;

        if (kind == 0x60) {
            /* TILE */
            s_prim_hist.tile++;
            w = (int16_t)n64_mem_read_u16(p + 12);
            h = (int16_t)n64_mem_read_u16(p + 14);
        } else if (kind == 0x64) {
            /* SPRT */
            s_prim_hist.sprt++;
            u0 = n64_mem_read_u8(p + 12);
            v0 = n64_mem_read_u8(p + 13);
            clut = n64_mem_read_u16(p + 14);
            w = (int16_t)n64_mem_read_u16(p + 16);
            h = (int16_t)n64_mem_read_u16(p + 18);
        } else if (kind == 0x68) {
            /* TILE_1 */
            s_prim_hist.tile_1++;
            w = h = 1;
        } else if (kind == 0x70) {
            /* TILE_8 */
            s_prim_hist.tile_8++;
            w = h = 8;
        } else if (kind == 0x74) {
            /* SPRT_8 */
            s_prim_hist.sprt_8++;
            u0 = n64_mem_read_u8(p + 12);
            v0 = n64_mem_read_u8(p + 13);
            clut = n64_mem_read_u16(p + 14);
            w = h = 8;
        } else if (kind == 0x78) {
            /* TILE_16 */
            s_prim_hist.tile_16++;
            w = h = 16;
        } else if (kind == 0x7C) {
            /* SPRT_16 */
            s_prim_hist.sprt_16++;
            u0 = n64_mem_read_u8(p + 12);
            v0 = n64_mem_read_u8(p + 13);
            clut = n64_mem_read_u16(p + 14);
            w = h = 16;
        }

        if (w <= 0 || h <= 0) return;

        if (!tex) {
            draw_tile_rect(x0, y0, w, h, r0, g0, b0, code);
        } else {
#ifdef HERC_DEBUG_LOG
            static int s_sprt_diag_count = 0;
            if (s_sprt_diag_count < 25) {
                s_sprt_diag_count++;
                int page_x = (s_cur_drawenv.tpage & 0x0F) * 64;
                int page_y = ((s_cur_drawenv.tpage >> 4) & 1) * 256;
                int clut_x = (clut & 0x3F) * 16;
                int clut_y = (clut >> 6) & 0x1FF;
                uint16_t colors[4], texels[2];
                herc_atlas_read_words(clut_x, clut_y, 4, colors);
                herc_atlas_read_words(page_x + (u0 >> 2), page_y + v0, 2, texels);
                HLOG("[DIAG SPRT #%d] frame=%lu buf=%d pos=(%d,%d) sz=(%d,%d) uv=(%d,%d) tpage=0x%04X(fmt=%d,xy=[%d,%d]) clut=0x%04X(xy=[%d,%d]) c=[0x%04X,0x%04X,0x%04X,0x%04X] t=[0x%04X,0x%04X] rgb=(%u,%u,%u) code=0x%02X\n",
                       s_sprt_diag_count, (unsigned long)s_frame_counter, s_draw_buf_idx,
                       x0, y0, w, h, u0, v0,
                       s_cur_drawenv.tpage, (s_cur_drawenv.tpage >> 7) & 3, page_x, page_y,
                       clut, clut_x, clut_y, colors[0], colors[1], colors[2], colors[3], texels[0], texels[1], r0, g0, b0, code);
            }
#endif
            draw_sprt(x0, y0, w, h, u0, v0, s_cur_drawenv.tpage, clut, r0, g0, b0, code);
        }
        return;
    }

    s_prim_hist.other++;
    HLOG("[PSYQ LIBGPU] Unknown primitive code=0x%02X len=%lu at 0x%08lX\n",
           code, (unsigned long)len, (unsigned long)p);
}

void herc_ResetGraph(CPUState* cpu) {
    int mode = (int)cpu->gpr[4];
    s_disp_mask = 0;
    memset(&s_cur_drawenv, 0, sizeof(s_cur_drawenv));
    memset(&s_cur_dispenv, 0, sizeof(s_cur_dispenv));
    s_drawenv_gen++;
    HLOG("[PSYQ] ResetGraph(%d)\n", mode);
    cpu->gpr[2] = 0;
}

void herc_SetDispMask(CPUState* cpu) {
    int mask = (int)cpu->gpr[4];
    s_disp_mask = mask;
    HLOG("[PSYQ] SetDispMask(%d)\n", mask);
    cpu->gpr[2] = 0;
}

void herc_SetDefDrawEnv(CPUState* cpu) {
    uint32_t env_ptr = cpu->gpr[4];
    int16_t x = (int16_t)cpu->gpr[5];
    int16_t y = (int16_t)cpu->gpr[6];
    int16_t w = (int16_t)cpu->gpr[7];
    int16_t h = (int16_t)n64_mem_read_u32(cpu->gpr[29] + 16);

    HLOG("[PSYQ] SetDefDrawEnv(0x%08lX, x=%d, y=%d, w=%d, h=%d)\n",
           (unsigned long)env_ptr, x, y, w, h);

    if (env_ptr) {
        if (x == 0 && w > 0 && w <= FB_WIDTH && h > 0 && h <= FB_HEIGHT &&
            (y == 0 || y == h)) {
            s_draw_buffers[0] = (HercRect){0, 0, w, h};
            s_draw_buffers[1] = (HercRect){0, h, w, h};
            s_drawenv_gen++;
        }
        n64_mem_write_u16(env_ptr + 0x00, (uint16_t)x);
        n64_mem_write_u16(env_ptr + 0x02, (uint16_t)y);
        n64_mem_write_u16(env_ptr + 0x04, (uint16_t)w);
        n64_mem_write_u16(env_ptr + 0x06, (uint16_t)h);
        n64_mem_write_u16(env_ptr + 0x08, (uint16_t)x);
        n64_mem_write_u16(env_ptr + 0x0A, (uint16_t)y);
        n64_mem_write_u16(env_ptr + 0x0C, 0);
        n64_mem_write_u16(env_ptr + 0x0E, 0);
        n64_mem_write_u16(env_ptr + 0x10, 0);
        n64_mem_write_u16(env_ptr + 0x12, 0);
        n64_mem_write_u16(env_ptr + 0x14, 0);
        n64_mem_write_u8(env_ptr + 0x16, 1);
        n64_mem_write_u8(env_ptr + 0x17, 0);
        n64_mem_write_u8(env_ptr + 0x18, 0);
        n64_mem_write_u8(env_ptr + 0x19, 0);
        n64_mem_write_u8(env_ptr + 0x1A, 0);
        n64_mem_write_u8(env_ptr + 0x1B, 0);
    }
    cpu->gpr[2] = env_ptr;
}

void herc_SetDefDispEnv(CPUState* cpu) {
    uint32_t env_ptr = cpu->gpr[4];
    int16_t x = (int16_t)cpu->gpr[5];
    int16_t y = (int16_t)cpu->gpr[6];
    int16_t w = (int16_t)cpu->gpr[7];
    int16_t h = (int16_t)n64_mem_read_u32(cpu->gpr[29] + 16);

    HLOG("[PSYQ] SetDefDispEnv(0x%08lX, x=%d, y=%d, w=%d, h=%d)\n",
           (unsigned long)env_ptr, x, y, w, h);

    if (env_ptr) {
        n64_mem_write_u16(env_ptr + 0x00, (uint16_t)x);
        n64_mem_write_u16(env_ptr + 0x02, (uint16_t)y);
        n64_mem_write_u16(env_ptr + 0x04, (uint16_t)w);
        n64_mem_write_u16(env_ptr + 0x06, (uint16_t)h);
        n64_mem_write_u16(env_ptr + 0x08, 0);
        n64_mem_write_u16(env_ptr + 0x0A, 0);
        n64_mem_write_u16(env_ptr + 0x0C, (uint16_t)w);
        n64_mem_write_u16(env_ptr + 0x0E, (uint16_t)h);
        n64_mem_write_u8(env_ptr + 0x10, 0);
        n64_mem_write_u8(env_ptr + 0x11, 0);
    }
    cpu->gpr[2] = env_ptr;
}

void herc_PutDrawEnv(CPUState* cpu) {
    uint32_t env_ptr = cpu->gpr[4];
    if (env_ptr) {
        s_cur_drawenv.clip.x = (int16_t)n64_mem_read_u16(env_ptr + 0x00);
        s_cur_drawenv.clip.y = (int16_t)n64_mem_read_u16(env_ptr + 0x02);
        s_cur_drawenv.clip.w = (int16_t)n64_mem_read_u16(env_ptr + 0x04);
        s_cur_drawenv.clip.h = (int16_t)n64_mem_read_u16(env_ptr + 0x06);
        s_cur_drawenv.ofs[0] = (int16_t)n64_mem_read_u16(env_ptr + 0x08);
        s_cur_drawenv.ofs[1] = (int16_t)n64_mem_read_u16(env_ptr + 0x0A);
        s_cur_drawenv.tw.x = (int16_t)n64_mem_read_u16(env_ptr + 0x0C);
        s_cur_drawenv.tw.y = (int16_t)n64_mem_read_u16(env_ptr + 0x0E);
        s_cur_drawenv.tw.w = (int16_t)n64_mem_read_u16(env_ptr + 0x10);
        s_cur_drawenv.tw.h = (int16_t)n64_mem_read_u16(env_ptr + 0x12);
        s_cur_drawenv.tpage = n64_mem_read_u16(env_ptr + 0x14);
        s_cur_drawenv.dtd = n64_mem_read_u8(env_ptr + 0x16);
        s_cur_drawenv.dfe = n64_mem_read_u8(env_ptr + 0x17);
        s_cur_drawenv.isbg = n64_mem_read_u8(env_ptr + 0x18);
        s_cur_drawenv.r0 = n64_mem_read_u8(env_ptr + 0x19);
        s_cur_drawenv.g0 = n64_mem_read_u8(env_ptr + 0x1A);
        s_cur_drawenv.b0 = n64_mem_read_u8(env_ptr + 0x1B);

        int new_target = (s_cur_drawenv.clip.y >= 128) ? 1 : 0;
        if (s_rdpq_attached && s_draw_buf_idx != new_target) {
            rdpq_detach();
            s_rdpq_attached = false;
        }
        s_draw_buf_idx = new_target;
        s_drawenv_gen++;
        apply_draw_scissor(true);

        HLOG("[PSYQ] PutDrawEnv(0x%08lX) target=buf%d clip=[%d,%d,%d,%d] ofs=[%d,%d] tpage=0x%04X isbg=%d rgb=[%u,%u,%u]\n",
               (unsigned long)env_ptr, s_draw_buf_idx,
               s_cur_drawenv.clip.x, s_cur_drawenv.clip.y,
               s_cur_drawenv.clip.w, s_cur_drawenv.clip.h,
               s_cur_drawenv.ofs[0], s_cur_drawenv.ofs[1],
               s_cur_drawenv.tpage, s_cur_drawenv.isbg,
               s_cur_drawenv.r0, s_cur_drawenv.g0, s_cur_drawenv.b0);
    }
    cpu->gpr[2] = env_ptr;
}

void herc_PutDispEnv(CPUState* cpu) {
    uint32_t env_ptr = cpu->gpr[4];
#ifdef HERC_SHOT_FRAMES
    { static uint32_t n = 0; if (s_frame_counter >= 540 && n++ < 4) debugf("[DIAG PutDispEnv ra=%08lX sp=%08lX]\n", (unsigned long)cpu->gpr[31], (unsigned long)cpu->gpr[29]); }
#endif
    if (env_ptr) {
        s_cur_dispenv.disp.x = (int16_t)n64_mem_read_u16(env_ptr + 0x00);
        s_cur_dispenv.disp.y = (int16_t)n64_mem_read_u16(env_ptr + 0x02);
        s_cur_dispenv.disp.w = (int16_t)n64_mem_read_u16(env_ptr + 0x04);
        s_cur_dispenv.disp.h = (int16_t)n64_mem_read_u16(env_ptr + 0x06);

        s_disp_buf_idx = (s_cur_dispenv.disp.y >= 128) ? 1 : 0;

        HLOG("[PSYQ] PutDispEnv(0x%08lX) vi_scanout=buf%d disp=[%d,%d,%d,%d]\n",
               (unsigned long)env_ptr, s_disp_buf_idx,
               s_cur_dispenv.disp.x, s_cur_dispenv.disp.y,
               s_cur_dispenv.disp.w, s_cur_dispenv.disp.h);
    }
    cpu->gpr[2] = env_ptr;
}

void herc_SetDrawArea(CPUState* cpu) {
    uint32_t packet = cpu->gpr[4];
    uint32_t rect = cpu->gpr[5];
    if (packet && rect) {
        int x = (int16_t)n64_mem_read_u16(rect);
        int y = (int16_t)n64_mem_read_u16(rect + 2);
        int w = (int16_t)n64_mem_read_u16(rect + 4);
        int h = (int16_t)n64_mem_read_u16(rect + 6);
        uint32_t top_left = ((uint32_t)x & 1023u) | (((uint32_t)y & 511u) << 10);
        uint32_t bottom_right = ((uint32_t)(x + w - 1) & 1023u) |
                                (((uint32_t)(y + h - 1) & 511u) << 10);
        n64_mem_write_u8(packet + 3, 2);
        n64_mem_write_u32(packet + 4, 0xE3000000u | top_left);
        n64_mem_write_u32(packet + 8, 0xE4000000u | bottom_right);
    }
}

void herc_SetDrawMode(CPUState* cpu) {
    uint32_t packet = cpu->gpr[4];
    if (!packet) return;

    uint32_t tpage = cpu->gpr[7] & 0x9FFu;
    uint32_t draw_mode = 0xE1000000u | tpage;
    if (cpu->gpr[5]) draw_mode |= 0x400u; /* drawing to display area */
    if (cpu->gpr[6]) draw_mode |= 0x200u; /* dithering */
    uint32_t window_rect = n64_mem_read_u32(cpu->gpr[29] + 16);
    uint32_t texture_window = 0;
    if (window_rect) {
        uint32_t x = n64_mem_read_u8(window_rect + 0) >> 3;
        uint32_t y = n64_mem_read_u8(window_rect + 2) >> 3;
        uint32_t w = (-n64_mem_read_u16(window_rect + 4) & 255) >> 3;
        uint32_t h = (-n64_mem_read_u16(window_rect + 6) & 255) >> 3;
        texture_window = 0xE2000000u | (y << 15) | (x << 10) | (h << 5) | w;
    }
    n64_mem_write_u8(packet + 3, 2);
    n64_mem_write_u32(packet + 4, draw_mode);
    n64_mem_write_u32(packet + 8, texture_window);
}

void herc_SetDrawMove(CPUState* cpu) {
    uint32_t packet = cpu->gpr[4];
    uint32_t source = cpu->gpr[5];
    if (!packet || !source) return;

    uint32_t size = n64_mem_read_u32(source + 4);
    uint32_t destination = (cpu->gpr[7] << 16) | (cpu->gpr[6] & 0xFFFFu);
    n64_mem_write_u8(packet + 3, (size & 0xFFFFu) && (size >> 16) ? 5 : 0);
    n64_mem_write_u32(packet + 4, 0x01000000u);
    n64_mem_write_u32(packet + 8, 0x80000000u);
    n64_mem_write_u32(packet + 12, n64_mem_read_u32(source));
    n64_mem_write_u32(packet + 16, destination);
    n64_mem_write_u32(packet + 20, size);
}

void herc_SetGraphDebug(CPUState* cpu) {
    HLOG("[PSYQ] SetGraphDebug(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_FntLoad(CPUState* cpu) {
    HLOG("[PSYQ] FntLoad(tx=%ld, ty=%ld)\n", (long)cpu->gpr[4], (long)cpu->gpr[5]);
    cpu->gpr[2] = 0;
}

void herc_FntOpen(CPUState* cpu) {
    HLOG("[PSYQ] FntOpen(x=%ld, y=%ld, w=%ld, h=%ld, isbg=%ld, n=%ld)\n",
           (long)cpu->gpr[4], (long)cpu->gpr[5], (long)cpu->gpr[6], (long)cpu->gpr[7],
           (long)n64_mem_read_u32(cpu->gpr[29] + 16), (long)n64_mem_read_u32(cpu->gpr[29] + 20));
    cpu->gpr[2] = 0;
}

void herc_FntFlush(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_FntPrint(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_SetDumpFnt(CPUState* cpu) {
    HLOG("[PSYQ] SetDumpFnt(0x%08lX)\n", (unsigned long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_DrawSync(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_LoadImage(CPUState* cpu) {
    uint32_t rect_ptr = cpu->gpr[4];
    uint32_t p_data = cpu->gpr[5];

    if (rect_ptr && p_data) {
        int16_t rx = (int16_t)n64_mem_read_u16(rect_ptr + 0);
        int16_t ry = (int16_t)n64_mem_read_u16(rect_ptr + 2);
        int16_t rw = (int16_t)n64_mem_read_u16(rect_ptr + 4);
        int16_t rh = (int16_t)n64_mem_read_u16(rect_ptr + 6);

        HLOG("[PSYQ] LoadImage(RECT=[x=%d, y=%d, w=%d, h=%d], size=%ld bytes)\n",
               rx, ry, rw, rh, (long)(rw * rh * 2));

#ifdef HERC_TEXTURE_TRACE
        trace_texture_upload("load", p_data, rx, ry, rw, rh, -1);
#endif
        herc_atlas_prepare_shadow(rx, ry, rw, rh, true);
        tex_cache_invalidate_rect(rx, ry, rw, rh);
        if (herc_atlas_bind(p_data, rx, ry, rw, rh, -1)) {
            cpu->gpr[2] = 0;
            return;
        }
        herc_texture_upload(p_data, rx, ry, rw, rh);
    }
    cpu->gpr[2] = 0;
}

void herc_StoreImage(CPUState* cpu) {
    uint32_t rect_ptr = cpu->gpr[4];
    uint32_t p_data = cpu->gpr[5];

    if (rect_ptr && p_data) {
        int16_t rx = (int16_t)n64_mem_read_u16(rect_ptr + 0);
        int16_t ry = (int16_t)n64_mem_read_u16(rect_ptr + 2);
        int16_t rw = (int16_t)n64_mem_read_u16(rect_ptr + 4);
        int16_t rh = (int16_t)n64_mem_read_u16(rect_ptr + 6);

        HLOG("[PSYQ] StoreImage(RECT=[x=%d, y=%d, w=%d, h=%d])\n", rx, ry, rw, rh);

#ifdef HERC_TEXTURE_TRACE
        ++s_texture_trace_epoch;
        debugf("[TEXTRACE] %lu store %08lx %d %d %d %d\n", (unsigned long)s_frame_counter, (unsigned long)p_data, rx, ry, rw, rh);
#endif
        herc_atlas_download(p_data, rx, ry, rw, rh);
    }
    cpu->gpr[2] = 0;
}

static void move_image(int16_t rx, int16_t ry, int16_t rw, int16_t rh, int16_t dst_x, int16_t dst_y) {
    HLOG("[PSYQ] MoveImage(from=[%d,%d,%d,%d] to=[%d,%d])\n", rx, ry, rw, rh, dst_x, dst_y);
#ifdef HERC_TEXTURE_TRACE
    ++s_texture_trace_epoch;
    debugf("[TEXTRACE] %lu move %d %d %d %d %d %d\n", (unsigned long)s_frame_counter, rx, ry, rw, rh, dst_x, dst_y);
#endif
    herc_atlas_prepare_shadow(rx, ry, rw, rh, false);
    herc_atlas_prepare_shadow(dst_x, dst_y, rw, rh, true);
    herc_texture_copy(rx, ry, rw, rh, dst_x, dst_y);
    tex_cache_invalidate_rect(dst_x, dst_y, rw, rh);
}

void herc_MoveImage(CPUState* cpu) {
    uint32_t rect = cpu->gpr[4];
    if (rect) {
        move_image(n64_mem_read_u16(rect + 0), n64_mem_read_u16(rect + 2),
                   n64_mem_read_u16(rect + 4), n64_mem_read_u16(rect + 6),
                   cpu->gpr[5], cpu->gpr[6]);
    }
    cpu->gpr[2] = 0;
}

static void do_clear_image(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r, uint8_t g, uint8_t b) {
    uint16_t c15 = ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3);
#ifdef HERC_TEXTURE_TRACE
    if (w > 0 && h > 0) {
        ++s_texture_trace_epoch;
        debugf("[TEXTRACE] %lu clear %d %d %d %d %04x\n",
               (unsigned long)s_frame_counter, x, y, w, h, c15);
    }
#endif
    herc_atlas_prepare_shadow(x, y, w, h, true);
    herc_texture_clear(x, y, w, h, c15);
    tex_cache_invalidate_rect(x, y, w, h);

    init_framebuffers_if_needed();
    for (int i = 0; i < 2; i++) {
        const HercRect *buffer = &s_draw_buffers[i];
        int bx0 = x < 0 ? 0 : x;
        int by0 = y < buffer->y ? 0 : y - buffer->y;
        int bx1 = (x + w) > buffer->w ? buffer->w : (x + w);
        int by1 = (y + h) - buffer->y;
        if (by1 > buffer->h) by1 = buffer->h;
        if (bx1 > bx0 && by1 > by0) {
            if (s_rdpq_attached) { rdpq_detach(); s_rdpq_attached = false; }
            ps_invalidate();
            rdpq_attach(&s_ps1_fb[s_log2phys[i]], NULL);
            rdpq_set_scissor(bx0, by0, bx1, by1);
            rdpq_set_mode_fill(RGBA32(r, g, b, 255));
            rdpq_fill_rectangle(bx0, by0, bx1, by1);
            rdpq_detach();
        }
    }
}

void herc_ClearImage(CPUState* cpu) {
    uint32_t rect_ptr = cpu->gpr[4];
    uint8_t r = (uint8_t)cpu->gpr[5];
    uint8_t g = (uint8_t)cpu->gpr[6];
    uint8_t b = (uint8_t)cpu->gpr[7];
    int16_t x = 0, y = 0, w = 0, h = 0;
    if (rect_ptr) {
        x = (int16_t)n64_mem_read_u16(rect_ptr + 0);
        y = (int16_t)n64_mem_read_u16(rect_ptr + 2);
        w = (int16_t)n64_mem_read_u16(rect_ptr + 4);
        h = (int16_t)n64_mem_read_u16(rect_ptr + 6);
    }
    HLOG("[PSYQ] ClearImage(rect=[%d,%d,%d,%d], rgb=[%u,%u,%u])\n", x, y, w, h, r, g, b);
    do_clear_image(x, y, w, h, r, g, b);
    cpu->gpr[2] = 0;
}

void herc_ClearImage2(CPUState* cpu) {
    herc_ClearImage(cpu);
}

/* =========================================================================
 * Native Ordering Table (F5a)
 * ========================================================================= */
#define NATIVE_OT_POOL_SIZE 4096
#define NATIVE_OT_HASH_SIZE 8192
#define NATIVE_OT_HASH_MASK (NATIVE_OT_HASH_SIZE - 1u)

typedef struct {
    uint32_t key;
    uint32_t gen;
    int16_t head;
} NativeOtBucket;

/* Registro da OT nativa: 64 bytes (4 linhas de 16 B do dcache do VR4300), alinhado em 16. Cabecalho de 16 B + vertices ja
 * empacotados como as palavras de comando do rdpq (xy: x*4<<16|y*4; st: s*32<<16|t*32) para o desenho so copiar palavras.
 * tformat/abr/blend0/shaded/passes saem de tpage+code (ver native_entry_*). Para registros que guardam o primitivo inteiro
 * em s_ot_full (sprite, TILE, POLY, poligono que cruza bloco de textura) o indice vai em xy[0]. */
typedef struct {
    int16_t push_ofx, push_ofy;
    uint16_t tpage, clut;
    uint8_t code, n_verts;
    uint8_t bu, bv;
    uint8_t col[3];
    uint8_t fl;          /* bit0 = cabe num bloco de textura; bits 1..3 = passes (poligono) ou numero de palavras (registro de modo) */
    uint32_t xy[4];
    uint32_t st[4];
    uint32_t rgba[4];
#ifdef HERC_NATIVE_OT_CHECK
    HercNativePrim prim;
#endif
} __attribute__((aligned(16))) NativeOtEntry;
_Static_assert(sizeof(((NativeOtEntry *)0)->xy) == 16, "xy");
#ifndef HERC_NATIVE_OT_CHECK
_Static_assert(sizeof(NativeOtEntry) == 64, "NativeOtEntry deve ter 64 bytes");
#endif
static inline int native_entry_tformat(const NativeOtEntry *e) { int t = (e->tpage >> 7) & 3; return t > 2 ? 0 : t; }
static inline int native_entry_passes(const NativeOtEntry *e) { return e->fl >> 1; }
static inline int native_entry_full(const NativeOtEntry *e) { return (int)e->xy[0]; }


typedef struct {
    uint32_t env_gen;
    int ofx, ofy;
    bool clip_active;
    int left4, top4, right4, bottom4;
} NativeDrawCtx;

static NativeOtEntry s_ot_pool[NATIVE_OT_POOL_SIZE];
#define NATIVE_OT_FULL_SIZE 1024
static HercNativePrim s_ot_full[NATIVE_OT_FULL_SIZE];
static int s_ot_full_count = 0;
static const uint32_t k_white_rgba[4] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
static int16_t s_ot_next[NATIVE_OT_POOL_SIZE];
static NativeOtBucket s_ot_map[NATIVE_OT_HASH_SIZE];
static uint32_t s_ot_present[NATIVE_OT_HASH_SIZE / 32];
static uint32_t s_ot_gen = 1u;
static int s_ot_count = 0;
static uint32_t s_ot_min_key = 0;
static uint32_t s_ot_max_key = 0;

static inline void native_draw_ctx_refresh(NativeDrawCtx *ctx) {
    if (__builtin_expect(ctx->env_gen == s_drawenv_gen, 1)) return;
    ctx->env_gen = s_drawenv_gen;
    const HercRect *buffer = &s_draw_buffers[s_draw_buf_idx];
    const HercRect *clip = &s_cur_drawenv.clip;
    ctx->ofx = s_cur_drawenv.ofs[0];
    ctx->ofy = s_cur_drawenv.ofs[1] - buffer->y;
    int left = clip->x;
    int top = clip->y - buffer->y;
    int right = left + clip->w;
    int bottom = top + clip->h;
    if (clip->w > 0 && clip->h > 0 && right > 0 && bottom > 0 &&
        left < buffer->w && top < buffer->h) {
        if (left < 0) left = 0;
        if (top < 0) top = 0;
        if (right > buffer->w) right = buffer->w;
        if (bottom > buffer->h) bottom = buffer->h;
        ctx->clip_active = true;
        ctx->left4 = left * 4;
        ctx->top4 = top * 4;
        ctx->right4 = right * 4;
        ctx->bottom4 = bottom * 4;
    } else {
        ctx->clip_active = false;
    }
}

/* Ordering tables registered by ClearOTag/ClearOTagR. A key inside one of them (the
 * usual case: the slot still holds its link to the next slot) indexes its list head
 * directly; keys of PS1 packets already linked into a slot use the hash table. */
#define NATIVE_OT_RANGES 4
typedef struct {
    uint32_t base, size;   /* bytes, guest physical addresses */
    int16_t *heads;
    int32_t lo, hi;        /* used head indexes since the last reset */
} NativeOtRange;
static NativeOtRange s_ot_ranges[NATIVE_OT_RANGES];
static int s_ot_range_count = 0, s_ot_range_next = 0;

#ifdef HERC_ALWAYS_INLINE
#define HERC_OT_INLINE __attribute__((always_inline))
#else
#define HERC_OT_INLINE
#endif
static inline HERC_OT_INLINE int16_t *native_ot_direct(uint32_t key, NativeOtRange **range_out) {
    for (int i = 0; i < s_ot_range_count; i++) {
        NativeOtRange *r = &s_ot_ranges[i];
        if (key - r->base < r->size) {
            *range_out = r;
            return &r->heads[(key - r->base) >> 2];
        }
    }
    return NULL;
}

static void native_ot_register_range(uint32_t ot, int32_t n) {
    uint32_t base = ot & 0x001FFFFCu, size = (uint32_t)n * 4u;
    for (int i = 0; i < s_ot_range_count; i++)
        if (s_ot_ranges[i].base == base && s_ot_ranges[i].size == size) return;
    NativeOtRange *r;
    if (s_ot_range_count < NATIVE_OT_RANGES) {
        r = &s_ot_ranges[s_ot_range_count++];
    } else {
        r = &s_ot_ranges[s_ot_range_next];
        s_ot_range_next = (s_ot_range_next + 1) % NATIVE_OT_RANGES;
        free(r->heads);
    }
    r->heads = malloc(size / 2u);
    if (!r->heads) { r->size = 0; return; }
    memset(r->heads, 0xFF, size / 2u);
    r->base = base;
    r->size = size;
    r->lo = INT32_MAX;
    r->hi = -1;
}

static inline uint32_t native_ot_hash(uint32_t key) {
    return (((key >> 2) * 2654435761u) >> 20) & NATIVE_OT_HASH_MASK;
}

static void native_ot_reset(void) {
    if (s_ot_count == 0) return;
    s_ot_count = 0;
    s_ot_full_count = 0;
    for (int i = 0; i < s_ot_range_count; i++) {
        NativeOtRange *r = &s_ot_ranges[i];
        if (r->hi >= r->lo)
            memset(&r->heads[r->lo], 0xFF, (size_t)(r->hi - r->lo + 1) * sizeof(int16_t));
        r->lo = INT32_MAX;
        r->hi = -1;
    }
    s_ot_min_key = 0;
    s_ot_max_key = 0;
    memset(s_ot_present, 0, sizeof(s_ot_present));
    if (++s_ot_gen == 0u) {
        memset(s_ot_map, 0, sizeof(s_ot_map));
        s_ot_gen = 1u;
    }
}

static inline void native_ot_clear_range(uint32_t ot, int32_t n) {
    if (s_ot_count <= 0 || !ot || n <= 0) return;
    uint32_t start = ot & 0x001FFFFCu;
    uint32_t end = start + (uint32_t)n * 4u;
    if (start <= s_ot_max_key && end > s_ot_min_key) {
        native_ot_reset();
    }
}

static inline HERC_OT_INLINE int16_t native_ot_take(uint32_t ot_slot_addr) {
    uint32_t key = ot_slot_addr & 0x001FFFFCu;
    if (key < s_ot_min_key || key > s_ot_max_key) return -1;
    NativeOtRange *range;
    int16_t *direct = native_ot_direct(key, &range);
    if (direct) {
        int16_t head = *direct;
        *direct = -1;
        return head;
    }
    uint32_t h = native_ot_hash(key);
    if ((s_ot_present[h >> 5] & (1u << (h & 31u))) == 0u) return -1;
    while (s_ot_map[h].gen == s_ot_gen) {
        if (s_ot_map[h].key == key) {
            int16_t head = s_ot_map[h].head;
            s_ot_map[h].head = -1;
            return head;
        }
        h = (h + 1u) & NATIVE_OT_HASH_MASK;
    }
    return -1;
}

/* List head of the slot this record goes in front of. The key is what the slot holds
 * now (the newest PS1 packet linked there, or the next ordering-table node). */
static inline HERC_OT_INLINE int16_t *native_ot_head_for(uint32_t ot_slot_addr, uint32_t *key_out) {
    uint32_t key = n64_mem_read_u32(ot_slot_addr) & 0x001FFFFCu;
    *key_out = key;
    NativeOtRange *range = NULL;
    int16_t *head_slot = native_ot_direct(key, &range);
    if (head_slot) {
        int32_t index = (int32_t)((key - range->base) >> 2);
        if (index < range->lo) range->lo = index;
        if (index > range->hi) range->hi = index;
        return head_slot;
    }
    uint32_t h = native_ot_hash(key);
    s_ot_present[h >> 5] |= 1u << (h & 31u);
    while (s_ot_map[h].gen == s_ot_gen && s_ot_map[h].key != key) {
        h = (h + 1u) & NATIVE_OT_HASH_MASK;
    }
    if (s_ot_map[h].gen != s_ot_gen) {
        s_ot_map[h].key = key;
        s_ot_map[h].gen = s_ot_gen;
        s_ot_map[h].head = -1;
    }
    return &s_ot_map[h].head;
}

static inline HERC_OT_INLINE void native_ot_link(int idx, int16_t *head_slot, uint32_t key) {
    s_ot_next[idx] = *head_slot;
    *head_slot = (int16_t)idx;
    if (idx == 0) {
        s_ot_min_key = key;
        s_ot_max_key = key;
    } else {
        if (key < s_ot_min_key) s_ot_min_key = key;
        if (key > s_ot_max_key) s_ot_max_key = key;
    }
}

/* Drawing-state packets (DR_MODE, DR_AREA, DR_OFFSET, VRAM move) and
 * general primitives (TILE/SPRT/POLY) linked by AddPrim/AddPrims/inline addPrim
 * become native records applied at the exact same position of the ordering table. */
#define NATIVE_POLY_RECORD 0xFCu
#define NATIVE_TILE_RECORD 0xFDu
#define NATIVE_MODE_RECORD 0xFEu
static bool native_mode_push(uint32_t ot_slot_addr, uint8_t code, const uint32_t *words, uint32_t len) {
    if (s_ot_count >= NATIVE_OT_POOL_SIZE || len == 0 || len > 4) return false;
    uint32_t key;
    int16_t *head_slot = native_ot_head_for(ot_slot_addr, &key);
    int idx = s_ot_count++;
    NativeOtEntry *e = &s_ot_pool[idx];
    e->n_verts = NATIVE_MODE_RECORD;
    e->code = code;
    e->fl = (uint8_t)(len << 1);
    for (uint32_t i = 0; i < len; i++) e->rgba[i] = words[i];
    native_ot_link(idx, head_slot, key);
    return true;
}

static bool native_full_push(uint32_t ot_slot_addr, uint8_t tag, const HercNativePrim *p) {
    if (s_ot_count >= NATIVE_OT_POOL_SIZE || s_ot_full_count >= NATIVE_OT_FULL_SIZE)
        return false;
    uint32_t key;
    int16_t *head_slot = native_ot_head_for(ot_slot_addr, &key);
    int idx = s_ot_count++;
    NativeOtEntry *e = &s_ot_pool[idx];
    e->n_verts = tag;
    e->code = p->code;
    e->xy[0] = (uint32_t)s_ot_full_count;
    s_ot_full[s_ot_full_count++] = *p;
    native_ot_link(idx, head_slot, key);
    return true;
}

static bool native_prim_eligible(uint32_t p_addr, uint8_t *out_code, uint32_t *out_len) {
    if (!p_addr) return false;
    p_addr = 0x80000000u | (p_addr & 0x00FFFFFFu);
    uint32_t tag = n64_mem_read_u32(p_addr);
    uint32_t len = (tag >> 24) & 0xFFu;
    if (len == 0) return true;
    uint8_t code = n64_mem_read_u8(p_addr + 7);
    if (out_code) *out_code = code;
    if (out_len) *out_len = len;
    if (code >= 0xE1 && code <= 0xE5 && len <= 4) return true;
    if (code == 0x01 && len == 5) return true;
    if (code == 0x80 && len >= 4) return true;
    uint8_t type = code & 0xF0u;
    if (type == 0x20 || type == 0x30) {
        bool is_quad = (code & 0x08u) != 0;
        bool is_tex = (code & 0x04u) != 0;
        bool is_gouraud = (code & 0x10u) != 0;
        if (!is_tex) {
            uint32_t need = is_gouraud ? (is_quad ? 8u : 6u) : (is_quad ? 5u : 4u);
            return len >= need;
        }
        int vc = is_quad ? 4 : 3;
        int stride = is_gouraud ? 12 : 8;
        uint32_t words = (uint32_t)(vc * stride + (is_gouraud ? 0 : 4)) / 4u;
        return len >= words;
    }
    if (type == 0x60 || type == 0x70) {
        uint8_t kind = code & 0xFCu;
        if (kind == 0x60) return len >= 3;
        if (kind == 0x64) return len >= 4;
        if (kind == 0x68 || kind == 0x70 || kind == 0x78) return len >= 2;
        if (kind == 0x74 || kind == 0x7C) return len >= 3;
    }
    return false;
}

#ifdef HERC_OSD_PROF
static bool native_add_prim_impl(uint32_t ot_slot_addr, uint32_t p_addr);
bool herc_native_add_prim(uint32_t ot_slot_addr, uint32_t p_addr) {
    osd_prof_prp_begin();
    bool ok = native_add_prim_impl(ot_slot_addr, p_addr);
    osd_prof_prp_end();
    return ok;
}
static bool native_add_prim_impl(uint32_t ot_slot_addr, uint32_t p_addr) {
#else
bool herc_native_add_prim(uint32_t ot_slot_addr, uint32_t p_addr) {
#endif
#ifdef HERC_LEGACY_PACKETS
    (void)ot_slot_addr; (void)p_addr;
    return false;
#else
    if (!ot_slot_addr || !p_addr) return false;
    p_addr = 0x80000000u | (p_addr & 0x00FFFFFFu);
    uint32_t tag = n64_mem_read_u32(p_addr);
    uint32_t len = (tag >> 24) & 0xFFu;
    if (len == 0) return true; /* empty node */
    uint8_t code = n64_mem_read_u8(p_addr + 7);
    if (code >= 0xE1 && code <= 0xE5 && len <= 4) {
        uint32_t words[4];
        for (uint32_t i = 0; i < len; i++) words[i] = n64_mem_read_u32(p_addr + 4 + i * 4);
        return native_mode_push(ot_slot_addr, code, words, len);
    }
#ifdef HERC_NATIVE_OT_CHECK
    return false;
#else
    if (code == 0x01 && len == 5) {
        p_addr += 4;
        code = n64_mem_read_u8(p_addr + 7);
        len = 4;
    }
    if (code == 0x80 && len >= 4) {
        uint32_t words[4];
        for (uint32_t i = 0; i < 4; i++) words[i] = n64_mem_read_u32(p_addr + 4 + i * 4);
        return native_mode_push(ot_slot_addr, 0x80, words, 4);
    }
    uint8_t type = code & 0xF0u;
    if (type == 0x20 || type == 0x30) {
        bool is_quad = (code & 0x08u) != 0;
        bool is_tex = (code & 0x04u) != 0;
        bool is_gouraud = (code & 0x10u) != 0;
        HercNativePrim prim;
        prim.code = code;
        prim.n_verts = is_quad ? 4 : 3;
        prim.colors[0][0] = n64_mem_read_u8(p_addr + 4);
        prim.colors[0][1] = n64_mem_read_u8(p_addr + 5);
        prim.colors[0][2] = n64_mem_read_u8(p_addr + 6);
        if (!is_tex) {
            uint32_t need = is_gouraud ? (is_quad ? 8u : 6u) : (is_quad ? 5u : 4u);
            if (len < need) return false;
            prim.tpage = 0; prim.clut = 0;
            if (is_gouraud) {
                for (int i = 0; i < prim.n_verts; i++) {
                    uint32_t xy = p_addr + 8 + (uint32_t)i * 8u;
                    prim.x[i] = (int16_t)n64_mem_read_u16(xy);
                    prim.y[i] = (int16_t)n64_mem_read_u16(xy + 2);
                    if (i != 0) {
                        prim.colors[i][0] = n64_mem_read_u8(xy - 4);
                        prim.colors[i][1] = n64_mem_read_u8(xy - 3);
                        prim.colors[i][2] = n64_mem_read_u8(xy - 2);
                    }
                }
            } else {
                for (int i = 0; i < prim.n_verts; i++) {
                    uint32_t xy = p_addr + 8 + (uint32_t)i * 4u;
                    prim.x[i] = (int16_t)n64_mem_read_u16(xy);
                    prim.y[i] = (int16_t)n64_mem_read_u16(xy + 2);
                }
            }
            return native_full_push(ot_slot_addr, NATIVE_POLY_RECORD, &prim);
        }
        int stride = is_gouraud ? 12 : 8;
        uint32_t words = (uint32_t)(prim.n_verts * stride + (is_gouraud ? 0 : 4)) / 4u;
        if (len < words) return false;
#ifndef HERC_NO_FAST_PACKET
        {   /* Pacote na RAM do jogo (o caso comum): le por palavra, sem a checagem de scratchpad a cada campo.
             * Mesmos valores da leitura campo a campo abaixo (palavras logicas do PS1, little-endian). */
            const uint32_t pa = p_addr & 0x1FFFFFu;
            if (__builtin_expect(pa < 0x1FFF00u, 1)) {
                const uint8_t *pb = (const uint8_t *)g_n64_ram + pa;
#define HERC_RD32(o) (*(const uint32_t *)(pb + (o)))
                uint32_t w4 = HERC_RD32(4);
                prim.colors[0][0] = (uint8_t)w4; prim.colors[0][1] = (uint8_t)(w4 >> 8); prim.colors[0][2] = (uint8_t)(w4 >> 16);
                for (int i = 0; i < prim.n_verts; i++) {
                    const uint32_t o = 8u + (uint32_t)(i * stride);
                    uint32_t xyw = HERC_RD32(o), uvw = HERC_RD32(o + 4);
                    prim.x[i] = (int16_t)xyw;
                    prim.y[i] = (int16_t)(xyw >> 16);
                    prim.u[i] = (uint8_t)uvw;
                    prim.v[i] = (uint8_t)(uvw >> 8);
                    if (i == 0) prim.clut = (uint16_t)(uvw >> 16);
                    if (i == 1) prim.tpage = (uint16_t)(uvw >> 16);
                    if (is_gouraud && i != 0) {
                        uint32_t cw = HERC_RD32(o - 4);
                        prim.colors[i][0] = (uint8_t)cw; prim.colors[i][1] = (uint8_t)(cw >> 8); prim.colors[i][2] = (uint8_t)(cw >> 16);
                    }
                }
#undef HERC_RD32
                return herc_native_ot_push(ot_slot_addr, &prim);
            }
        }
#endif
        uint32_t first_xy = p_addr + 8;
        prim.clut = n64_mem_read_u16(first_xy + 6);
        prim.tpage = n64_mem_read_u16(first_xy + (uint32_t)stride + 6);
        for (int i = 0; i < prim.n_verts; i++) {
            uint32_t xy = first_xy + (uint32_t)(i * stride);
            prim.x[i] = (int16_t)n64_mem_read_u16(xy);
            prim.y[i] = (int16_t)n64_mem_read_u16(xy + 2);
            prim.u[i] = n64_mem_read_u8(xy + 4);
            prim.v[i] = n64_mem_read_u8(xy + 5);
            if (is_gouraud && i != 0) {
                prim.colors[i][0] = n64_mem_read_u8(xy - 4);
                prim.colors[i][1] = n64_mem_read_u8(xy - 3);
                prim.colors[i][2] = n64_mem_read_u8(xy - 2);
            }
        }
        return herc_native_ot_push(ot_slot_addr, &prim);
    }
    if (type == 0x60 || type == 0x70) {
        uint8_t kind = code & 0xFCu;
        bool tex = (kind == 0x64 || kind == 0x74 || kind == 0x7C);
        int16_t w = 0, h = 0;
        uint8_t u0 = 0, v0 = 0;
        uint16_t clut = 0;
        if (kind == 0x60) {
            if (len < 3) return false;
            w = (int16_t)n64_mem_read_u16(p_addr + 12);
            h = (int16_t)n64_mem_read_u16(p_addr + 14);
        } else if (kind == 0x64) {
            if (len < 4) return false;
            u0 = n64_mem_read_u8(p_addr + 12);
            v0 = n64_mem_read_u8(p_addr + 13);
            clut = n64_mem_read_u16(p_addr + 14);
            w = (int16_t)n64_mem_read_u16(p_addr + 16);
            h = (int16_t)n64_mem_read_u16(p_addr + 18);
        } else if (kind == 0x68) {
            if (len < 2) return false;
            w = h = 1;
        } else if (kind == 0x70) {
            if (len < 2) return false;
            w = h = 8;
        } else if (kind == 0x74) {
            if (len < 3) return false;
            u0 = n64_mem_read_u8(p_addr + 12);
            v0 = n64_mem_read_u8(p_addr + 13);
            clut = n64_mem_read_u16(p_addr + 14);
            w = h = 8;
        } else if (kind == 0x78) {
            if (len < 2) return false;
            w = h = 16;
        } else if (kind == 0x7C) {
            if (len < 3) return false;
            u0 = n64_mem_read_u8(p_addr + 12);
            v0 = n64_mem_read_u8(p_addr + 13);
            clut = n64_mem_read_u16(p_addr + 14);
            w = h = 16;
        } else {
            return false;
        }
        HercNativePrim prim;
        prim.code = code;
        prim.n_verts = 0;
        prim.tpage = 0;
        prim.colors[0][0] = n64_mem_read_u8(p_addr + 4);
        prim.colors[0][1] = n64_mem_read_u8(p_addr + 5);
        prim.colors[0][2] = n64_mem_read_u8(p_addr + 6);
        prim.x[0] = (int16_t)n64_mem_read_u16(p_addr + 8);
        prim.y[0] = (int16_t)n64_mem_read_u16(p_addr + 10);
        prim.x[1] = w;
        prim.y[1] = h;
        prim.u[0] = u0;
        prim.v[0] = v0;
        prim.clut = clut;
        return tex ? herc_native_ot_push(ot_slot_addr, &prim)
                   : native_full_push(ot_slot_addr, NATIVE_TILE_RECORD, &prim);
    }
    return false;
#endif
#endif
}
#if defined(HERC_PROF) || defined(HERC_OSD_PROF)
static bool native_ot_push_impl(uint32_t ot_slot_addr, const HercNativePrim *p);
bool herc_native_ot_push(uint32_t ot_slot_addr, const HercNativePrim *p) {
#ifdef HERC_PROF
    uint64_t t0 = (uint64_t)timer_ticks();
#endif
#ifdef HERC_OSD_PROF
    osd_prof_prp_begin();
#endif
    bool ok = native_ot_push_impl(ot_slot_addr, p);
#ifdef HERC_OSD_PROF
    osd_prof_prp_end();
#endif
#ifdef HERC_PROF
    pf_push_t += (uint64_t)timer_ticks() - t0;
    pf_push_n++;
#endif
    return ok;
}
static bool native_ot_push_impl(uint32_t ot_slot_addr, const HercNativePrim *p) {
#else
bool herc_native_ot_push(uint32_t ot_slot_addr, const HercNativePrim *p) {
#endif
#ifdef HERC_PRIM_HASH
    herc_ph_prim(ot_slot_addr, p);
#endif
    if (__builtin_expect(s_ot_count >= NATIVE_OT_POOL_SIZE, 0)) {
        static bool s_overflow_logged = false;
        if (!s_overflow_logged) {
            s_overflow_logged = true;
            HERR("[NATIVE_OT] pool cheio (%d), usando OT do guest\n", NATIVE_OT_POOL_SIZE);
        }
        return false;
    }

    const int n_verts = p->n_verts;
    int tformat = (p->tpage >> 7) & 3;
    if (tformat > 2) tformat = 0;

    uint8_t min_u = p->u[0], max_u = p->u[0], min_v = p->v[0], max_v = p->v[0];
    for (int i = 1; i < n_verts; i++) {
        if (p->u[i] < min_u) min_u = p->u[i];
        if (p->u[i] > max_u) max_u = p->u[i];
        if (p->v[i] < min_v) min_v = p->v[i];
        if (p->v[i] > max_v) max_v = p->v[i];
    }
    const int gh = (tformat == 0) ? 64 : (tformat == 1) ? 32 : 16;
    const int bu0 = min_u & ~63, bu1 = max_u & ~63;
    const int bv0 = min_v & ~(gh - 1), bv1 = max_v & ~(gh - 1);
    const bool single_block = (bu0 == bu1) && (bv0 == bv1);
    const bool need_full = n_verts == 0 || !single_block;
    if (__builtin_expect(need_full && s_ot_full_count >= NATIVE_OT_FULL_SIZE, 0))
        return false;

    /* Chave = o que o slot guardava agora (o pacote do guest mais novo ja ligado ou o proximo no da OT):
     * o registro e mais novo que esse no e mais velho que os ligados depois, entao DrawOTag o desenha
     * imediatamente antes desse no. Preserva a ordem exata entre pacotes nativos e do guest no mesmo slot. */
    uint32_t key;
    int16_t *head_slot = native_ot_head_for(ot_slot_addr, &key);

    int idx = s_ot_count++;
    NativeOtEntry *e = &s_ot_pool[idx];
#ifndef HERC_NO_ENTRY_CDX   /* medido: 316 -> 319 quadros (o registro de 64 B alinhado ocupa 4 linhas inteiras) */
    /* O registro e escrito inteiro em seguida: as linhas de 16 bytes totalmente dentro dele sao alocadas sujas sem
     * buscar da RAM (cache op Create Dirty Exclusive). Linhas parciais nas pontas ficam de fora. */
    {
        uintptr_t la = ((uintptr_t)e + 15u) & ~(uintptr_t)15u, lz = ((uintptr_t)e + sizeof(*e)) & ~(uintptr_t)15u;
        for (; la < lz; la += 16u) __asm__ volatile("cache 0x0d, 0(%0)" :: "r"(la) : "memory");
    }
#endif
#ifdef HERC_NATIVE_OT_CHECK
    e->prim = *p;
#endif
    e->tpage = p->tpage;
    e->clut = p->clut;
    e->code = p->code;
    e->n_verts = (uint8_t)n_verts;
    e->col[0] = p->colors[0][0];
    e->col[1] = p->colors[0][1];
    e->col[2] = p->colors[0][2];
    if (need_full) {
        e->xy[0] = (uint32_t)s_ot_full_count;
        s_ot_full[s_ot_full_count++] = *p;
    }

    const bool shaded = (p->code & 0x11u) == 0x10u;
    const int passes = ((p->code & 2u) && tformat < 2) ? 2 : 1;

    e->bu = (uint8_t)bu0;
    e->bv = (uint8_t)bv0;
    e->fl = (uint8_t)((passes << 1) | (single_block ? 1u : 0u));
    const int push_ofx = s_cur_drawenv.ofs[0];
    const int push_ofy = s_cur_drawenv.ofs[1] - s_draw_buffers[s_draw_buf_idx].y;
    e->push_ofx = (int16_t)push_ofx;
    e->push_ofy = (int16_t)push_ofy;

    if (single_block) {
        for (int i = 0; i < n_verts; i++) {
            e->xy[i] = ((uint32_t)(uint16_t)((p->x[i] + push_ofx) * 4) << 16) | (uint16_t)((p->y[i] + push_ofy) * 4);
            e->st[i] = ((uint32_t)(uint16_t)((p->u[i] - bu0) * 32) << 16) | (uint16_t)((p->v[i] - bv0) * 32);
            if (shaded) {
                uint32_t cr = p->colors[i][0], cg = p->colors[i][1], cb = p->colors[i][2];
                cr = cr < 128 ? (cr * 255 + 64) >> 7 : 255;
                cg = cg < 128 ? (cg * 255 + 64) >> 7 : 255;
                cb = cb < 128 ? (cb * 255 + 64) >> 7 : 255;
                e->rgba[i] = (cr << 24) | (cg << 16) | (cb << 8) | 255u;
            }
        }
    }

    native_ot_link(idx, head_slot, key);

#ifdef HERC_NATIVE_OT_CHECK
    return false;
#else
    return true;
#endif
}

static void draw_native_prim(const NativeOtEntry *e, const NativeDrawCtx *ctx) {
    if (e->n_verts == NATIVE_MODE_RECORD) {
        if (e->code == 0x80 && native_entry_passes(e) >= 4) {
            uint32_t src = e->rgba[1], dst = e->rgba[2], sz = e->rgba[3];
            move_image((int16_t)(src & 0xFFFFu), (int16_t)(src >> 16),
                       (int16_t)(sz & 0xFFFFu), (int16_t)(sz >> 16),
                       (int16_t)(dst & 0xFFFFu), (int16_t)(dst >> 16));
        } else {
            psyq_ensure_rdpq_attached();
            apply_mode_packet(e->code, e->rgba, (uint8_t)native_entry_passes(e));
        }
        return;
    }
    if (e->n_verts == NATIVE_TILE_RECORD) {
        const HercNativePrim *np = &s_ot_full[native_entry_full(e)];
        uint8_t kind = np->code & 0xFCu;
        if (kind == 0x60) s_prim_hist.tile++;
        else if (kind == 0x68) s_prim_hist.tile_1++;
        else if (kind == 0x70) s_prim_hist.tile_8++;
        else if (kind == 0x78) s_prim_hist.tile_16++;
        s_prims_since_present = true;
        psyq_ensure_rdpq_attached();
        ps_invalidate();
        draw_tile_rect(np->x[0] + ctx->ofx, np->y[0] + ctx->ofy, np->x[1], np->y[1],
                       np->colors[0][0], np->colors[0][1], np->colors[0][2], np->code);
        return;
    }
    if (e->n_verts == NATIVE_POLY_RECORD) {
        const HercNativePrim *np = &s_ot_full[native_entry_full(e)];
        int16_t x[4] = {0}, y[4] = {0};
        for (int i = 0; i < np->n_verts; i++) {
            x[i] = np->x[i] + ctx->ofx;
            y[i] = np->y[i] + ctx->ofy;
        }
        s_prims_since_present = true;
        psyq_ensure_rdpq_attached();
        ps_invalidate();
        draw_flat_gouraud_poly(np->n_verts == 4, (np->code & 0x10u) != 0u, x, y, np->colors);
        return;
    }
    const int n_verts = e->n_verts;
    if (n_verts == 0) {
        const HercNativePrim *np = &s_ot_full[native_entry_full(e)];
        s_prim_hist.sprt++;
        s_prims_since_present = true;
        draw_sprt(np->x[0] + ctx->ofx, np->y[0] + ctx->ofy, np->x[1], np->y[1],
                  np->u[0], np->v[0], s_cur_drawenv.tpage, np->clut,
                  np->colors[0][0], np->colors[0][1], np->colors[0][2], np->code);
        return;
    }
    bool is_quad = (n_verts == 4);
    bool is_gouraud = (e->code & 0x10u) != 0u;
    if (is_gouraud) {
        if (is_quad) s_prim_hist.poly_gt4++;
        else s_prim_hist.poly_gt3++;
    } else {
        if (is_quad) s_prim_hist.poly_ft4++;
        else s_prim_hist.poly_ft3++;
    }

    psyq_ensure_rdpq_attached();
    s_prims_since_present = true;

    if (__builtin_expect(!(e->fl & 1u), 0)) {
        const HercNativePrim *np = &s_ot_full[native_entry_full(e)];
        int16_t x[4], y[4];
        for (int i = 0; i < n_verts; i++) {
            x[i] = np->x[i] + ctx->ofx;
            y[i] = np->y[i] + ctx->ofy;
        }
        draw_textured_poly(n_verts, x, y, np->u, np->v, np->tpage, np->clut, np->colors, np->code);
        return;
    }

#ifdef HERC_PROF
    uint64_t pf_t0 = (uint64_t)timer_ticks();
    pf_poly++;
#endif
    const uint32_t *xy = e->xy;
    uint32_t adj_xy[4];
    if (__builtin_expect(ctx->ofx != e->push_ofx || ctx->ofy != e->push_ofy, 0)) {
        const int16_t dx4 = (int16_t)((ctx->ofx - e->push_ofx) * 4);
        const int16_t dy4 = (int16_t)((ctx->ofy - e->push_ofy) * 4);
        for (int i = 0; i < n_verts; i++) {
            const int16_t ax = (int16_t)((int16_t)(e->xy[i] >> 16) + dx4), ay = (int16_t)((int16_t)e->xy[i] + dy4);
            adj_xy[i] = ((uint32_t)(uint16_t)ax << 16) | (uint16_t)ay;
        }
        xy = adj_xy;
    }

    if (ctx->clip_active) {
        unsigned outside = 15;
        for (int i = 0; i < n_verts && outside; i++) {
            const int px = (int16_t)(xy[i] >> 16), py = (int16_t)xy[i];
            outside &= (px < ctx->left4) | ((px >= ctx->right4) << 1) |
                       ((py < ctx->top4) << 2) | ((py >= ctx->bottom4) << 3);
        }
        if (outside) {
#ifdef HERC_PROF
            pf_poly_t += (uint64_t)timer_ticks() - pf_t0;
#endif
            return;
        }
    }

    const int tformat = native_entry_tformat(e);
    const int abr = (e->tpage >> 5) & 3;
    const bool shaded = (e->code & 0x11u) == 0x10u;
    TexCacheEntry *tex = tex_cache_get(e->tpage, (uint8_t)tformat, e->bu, e->bv);
    PalEntry *pe = pal_cache_get(e->clut, (uint8_t)tformat);
    const int passes = native_entry_passes(e);
    for (int pass = 0; pass < passes; pass++) {
        uint16_t *tl = !pe ? NULL : (passes == 2) ? (pass == 0 ? pe->opq : pe->stp) : pe->tlut;
        int blend = (pass == 0) ? (((e->code & 2u) && passes == 1) ? abr : -1) : abr;
        herc_tex_pass(tex, tformat, pe, tl, blend,
                      e->col[0], e->col[1], e->col[2],
                      e->code, shaded);
        const uint32_t *rgba = shaded ? e->rgba : k_white_rgba;
        if (is_quad) herc_emit_tex_quad_w(xy, e->st, rgba);
        else herc_emit_tex_tri_w(xy, e->st, rgba, 0, 1, 2);
    }
#ifdef HERC_PROF
    pf_poly_t += (uint64_t)timer_ticks() - pf_t0;
#endif
}

#ifdef HERC_NATIVE_OT_CHECK
static bool native_ot_prim_matches_guest(const HercNativePrim *np, uint32_t q) {
    uint8_t code = n64_mem_read_u8(q + 7);
    if (code != np->code) return false;
    if (np->n_verts == 0)
        return n64_mem_read_u8(q + 4) == np->colors[0][0]
            && n64_mem_read_u8(q + 5) == np->colors[0][1]
            && n64_mem_read_u8(q + 6) == np->colors[0][2]
            && n64_mem_read_u16(q + 8) == (uint16_t)np->x[0]
            && n64_mem_read_u16(q + 10) == (uint16_t)np->y[0]
            && n64_mem_read_u8(q + 12) == np->u[0] && n64_mem_read_u8(q + 13) == np->v[0]
            && n64_mem_read_u16(q + 14) == np->clut
            && n64_mem_read_u16(q + 16) == (uint16_t)np->x[1]
            && n64_mem_read_u16(q + 18) == (uint16_t)np->y[1];
    bool is_quad = (code & 0x08u) != 0u;
    bool is_gouraud = (code & 0x10u) != 0u;
    int n_verts = is_quad ? 4 : 3;
    if (n_verts != np->n_verts) return false;

    int stride = is_gouraud ? 12 : 8;
    uint32_t first_xy = q + 8;
    uint16_t clut = n64_mem_read_u16(first_xy + 6);
    uint16_t tpage = n64_mem_read_u16(first_xy + stride + 6);
    if (clut != np->clut || tpage != np->tpage) return false;

    if (n64_mem_read_u8(q + 4) != np->colors[0][0] ||
        n64_mem_read_u8(q + 5) != np->colors[0][1] ||
        n64_mem_read_u8(q + 6) != np->colors[0][2]) {
        return false;
    }

    for (int i = 0; i < n_verts; i++) {
        uint32_t xy = first_xy + (uint32_t)i * (uint32_t)stride;
        int16_t gx = (int16_t)n64_mem_read_u16(xy);
        int16_t gy = (int16_t)n64_mem_read_u16(xy + 2);
        uint8_t gu = n64_mem_read_u8(xy + 4);
        uint8_t gv = n64_mem_read_u8(xy + 5);
        if (gx != np->x[i] || gy != np->y[i] || gu != np->u[i] || gv != np->v[i]) {
            return false;
        }
        if (is_gouraud && i != 0) {
            if (n64_mem_read_u8(xy - 4) != np->colors[i][0] ||
                n64_mem_read_u8(xy - 3) != np->colors[i][1] ||
                n64_mem_read_u8(xy - 2) != np->colors[i][2]) {
                return false;
            }
        }
    }
    return true;
}

static uint32_t native_ot_check_slot(int16_t head, uint32_t cur) {
    uint32_t checked = 0;
    int16_t idx = head;
    uint32_t guard = 0;
    while (idx >= 0 && cur && (cur & 0x00FFFFFFu) != 0x00FFFFFFu && guard < 4096) {
        uint32_t q = 0x80000000u | (cur & 0x00FFFFFFu);
        uint32_t tag = n64_mem_read_u32(q);
        uint32_t len = (tag >> 24) & 0xFFu;
        if (len == 0u) break;
        if ((s_ot_pool[idx].prim.guest_addr & 0x00FFFFFFu) == (cur & 0x00FFFFFFu)) {
            s_ot_check_total++;
            checked++;
            if (!native_ot_prim_matches_guest(&s_ot_pool[idx].prim, q)) {
                s_ot_check_mismatch++;
                if (s_ot_check_mismatch <= 10) {
                    HERR("[NATIVE_OT_CHECK] divergencia em q=0x%08lX (code nat=%02X gst=%02X)\n",
                         (unsigned long)q, s_ot_pool[idx].prim.code, n64_mem_read_u8(q + 7));
                }
            }
            idx = s_ot_next[idx];
        }
        cur = tag & 0x00FFFFFFu;
        guard++;
    }
    while (idx >= 0) {
        s_ot_check_total++;
        s_ot_check_mismatch++;
        checked++;
        if (s_ot_check_mismatch <= 10) {
            HERR("[NATIVE_OT_CHECK] pacote ausente no slot q=0x%08lX\n",
                 (unsigned long)s_ot_pool[idx].prim.guest_addr);
        }
        idx = s_ot_next[idx];
    }
    return checked;
}
#endif

#ifdef HERC_PRODUCERS
#define PROD_MAX_FUNCS 96
#define PROD_MAX_CODES 6
#define PROD_MAX_PKTS  4096

int g_prod_armed = 0;

typedef struct {
    uint32_t addr;
    uint16_t len;
    uint8_t  code;
} ProdPkt;

typedef struct {
    const void *saddr;
    char        sname[64];
    char        fname[64];
    const void *fbase;
    const void *first_pc;
    uint32_t    writes;
    uint8_t     codes[PROD_MAX_CODES];
    uint32_t    code_counts[PROD_MAX_CODES];
    uint8_t     n_codes;
} ProdFuncEntry;

static uint8_t *g_prod_watch = NULL;
static ProdPkt *s_prod_pkts = NULL;
static int s_prod_pkt_n = 0;
static ProdFuncEntry *s_prod_funcs = NULL;
static int s_prod_func_n = 0;
static uint32_t s_prod_guest_code_counts[256];
static uint32_t s_prod_capture_frame = 0;
static bool s_prod_done = false;

static void prod_copy_str(char *dst, size_t dst_sz, const char *src) {
    if (!src || !src[0]) src = "?";
    size_t i = 0;
    while (i + 1 < dst_sz && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void prod_free(void) {
    free(g_prod_watch);
    free(s_prod_pkts);
    free(s_prod_funcs);
    g_prod_watch = NULL;
    s_prod_pkts = NULL;
    s_prod_funcs = NULL;
    s_prod_pkt_n = 0;
    s_prod_func_n = 0;
    memset(s_prod_guest_code_counts, 0, sizeof(s_prod_guest_code_counts));
    s_prod_capture_frame = 0;
}

static bool prod_alloc(void) {
    size_t watch_sz = 0x200000u / 32u;
    size_t pkts_sz = (size_t)PROD_MAX_PKTS * sizeof(ProdPkt);
    size_t funcs_sz = (size_t)PROD_MAX_FUNCS * sizeof(ProdFuncEntry);
    g_prod_watch = (uint8_t *)malloc(watch_sz);
    s_prod_pkts = (ProdPkt *)malloc(pkts_sz);
    s_prod_funcs = (ProdFuncEntry *)malloc(funcs_sz);
    if (!g_prod_watch || !s_prod_pkts || !s_prod_funcs) {
        debugf("[PROD] sem memoria\n");
        prod_free();
        return false;
    }
    memset(g_prod_watch, 0, watch_sz);
    memset(s_prod_pkts, 0, pkts_sz);
    memset(s_prod_funcs, 0, funcs_sz);
    s_prod_pkt_n = 0;
    s_prod_func_n = 0;
    memset(s_prod_guest_code_counts, 0, sizeof(s_prod_guest_code_counts));
    s_prod_capture_frame = 0;
    return true;
}

static void prod_register_packet(uint32_t p_addr, uint32_t len, uint8_t code) {
    s_prod_guest_code_counts[code]++;
    for (uint32_t k = 1; k <= len; k++) {
        uint32_t w = ((p_addr + k * 4u) & 0x1FFFFCu) >> 2;
        g_prod_watch[w >> 3] |= (uint8_t)(1u << (w & 7u));
    }
    if (s_prod_pkt_n < PROD_MAX_PKTS) {
        s_prod_pkts[s_prod_pkt_n].addr = p_addr & 0x1FFFFCu;
        s_prod_pkts[s_prod_pkt_n].len = (uint16_t)len;
        s_prod_pkts[s_prod_pkt_n].code = code;
        s_prod_pkt_n++;
    }
}

void herc_prod_check(uint32_t p) {
    if (!g_prod_watch || !s_prod_pkts || !s_prod_funcs) return;
    uint32_t w = (p & 0x1FFFFCu) >> 2;
    if ((g_prod_watch[w >> 3] & (1u << (w & 7u))) == 0u) return;

    const void *pc = __builtin_return_address(0);
    Dl_info info = {0};
    int ok = dladdr(pc, &info);
    const void *key = ok ? info.dli_saddr : NULL;

    uint32_t pw = p & 0x1FFFFCu;
    uint8_t pkt_code = 0;
    bool has_code = false;
    for (int i = 0; i < s_prod_pkt_n; i++) {
        uint32_t base = s_prod_pkts[i].addr;
        uint32_t end = base + (uint32_t)s_prod_pkts[i].len * 4u;
        if (pw >= base + 4u && pw <= end) {
            pkt_code = s_prod_pkts[i].code;
            has_code = true;
            break;
        }
    }

    int idx = -1;
    for (int i = 0; i < s_prod_func_n; i++) {
        if (s_prod_funcs[i].saddr == key) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        if (s_prod_func_n >= PROD_MAX_FUNCS) return;
        idx = s_prod_func_n++;
        ProdFuncEntry *e = &s_prod_funcs[idx];
        memset(e, 0, sizeof(*e));
        e->saddr = key;
        prod_copy_str(e->sname, sizeof(e->sname), ok ? info.dli_sname : NULL);
        prod_copy_str(e->fname, sizeof(e->fname), ok ? info.dli_fname : NULL);
        e->fbase = ok ? info.dli_fbase : NULL;
        e->first_pc = pc;
    }

    ProdFuncEntry *e = &s_prod_funcs[idx];
    e->writes++;
    if (has_code) {
        for (int c = 0; c < e->n_codes; c++) {
            if (e->codes[c] == pkt_code) {
                e->code_counts[c]++;
                return;
            }
        }
        if (e->n_codes < PROD_MAX_CODES) {
            e->codes[e->n_codes] = pkt_code;
            e->code_counts[e->n_codes] = 1;
            e->n_codes++;
        }
    }
}

static void prod_dump_report(void) {
    debugf("[PROD] quadro=%lu pacotes guest por codigo:", (unsigned long)s_prod_capture_frame);
    for (int c = 0; c < 256; c++) {
        if (s_prod_guest_code_counts[c] > 0) {
            debugf(" %02X:%lu", c, (unsigned long)s_prod_guest_code_counts[c]);
        }
    }
    debugf("\n");

    for (int i = 0; i < s_prod_func_n - 1; i++) {
        int best = i;
        for (int j = i + 1; j < s_prod_func_n; j++) {
            if (s_prod_funcs[j].writes > s_prod_funcs[best].writes) {
                best = j;
            }
        }
        if (best != i) {
            ProdFuncEntry tmp = s_prod_funcs[i];
            s_prod_funcs[i] = s_prod_funcs[best];
            s_prod_funcs[best] = tmp;
        }
    }

    for (int i = 0; i < s_prod_func_n; i++) {
        const ProdFuncEntry *e = &s_prod_funcs[i];
        uintptr_t raw_pc = (uintptr_t)e->first_pc;
        uintptr_t base = (uintptr_t)e->fbase;
        uintptr_t off = (base && raw_pc >= base) ? (raw_pc - base) : 0;
        debugf("[PROD] fn=%s arq=%s pc=%08lX off=%08lX escritas=%lu codigos=",
               e->sname, e->fname, (unsigned long)raw_pc, (unsigned long)off,
               (unsigned long)e->writes);
        if (e->n_codes == 0) {
            debugf("-");
        } else {
            for (int c = 0; c < e->n_codes; c++) {
                debugf("%s%02X:%lu", c ? "," : "", e->codes[c], (unsigned long)e->code_counts[c]);
            }
        }
        debugf("\n");
    }
}
#endif

#ifdef HERC_EMIT_AUDIT
typedef struct { uint32_t pkt, col, xy[4]; uint16_t uv[4], clut, tpage; unsigned producer; } AuditRec;
static AuditRec s_audit[1024];
static int s_audit_n = 0;
static uint32_t s_audit_sprt_bad;
static AuditRec s_audit_sprt;
static AuditRec s_audit_strip;
static unsigned s_audit_strip_kind;
static uint32_t s_audit_strip_ft4, s_audit_strip_bad;
static uint32_t s_audit_total = 0, s_audit_bad = 0;
static uint32_t s_audit_by_producer[7];

void herc_emit_audit(unsigned producer, uint32_t pkt, uint32_t col, const uint32_t xy[4], const uint16_t uv[4], uint16_t clut, uint16_t tpage) {
    if (s_audit_n >= 1024) return;
    AuditRec *r = &s_audit[s_audit_n++];
    r->producer = producer; r->pkt = pkt; r->col = col; r->clut = clut; r->tpage = tpage;
    for (int i = 0; i < 4; i++) { r->xy[i] = xy[i]; r->uv[i] = uv[i]; }
}

void herc_sprt_audit_compare(void) {
    const AuditRec *r = &s_audit_sprt;
    uint32_t color = n64_mem_read_u32(r->pkt + 4);
    uint32_t xy = n64_mem_read_u32(r->pkt + 8);
    uint32_t uv_clut = n64_mem_read_u32(r->pkt + 12);
    uint32_t size = n64_mem_read_u32(r->pkt + 16);
    if (color != r->col || xy != r->xy[0] || uv_clut != r->xy[1] || size != r->xy[2]) {
        if (s_audit_sprt_bad++ < 6)
            debugf("[AUDIT] sprite %08lx/%08lx %08lx/%08lx %08lx/%08lx %08lx/%08lx\n",
                   (unsigned long)color, (unsigned long)r->col, (unsigned long)xy,
                   (unsigned long)r->xy[0], (unsigned long)uv_clut,
                   (unsigned long)r->xy[1], (unsigned long)size, (unsigned long)r->xy[2]);
    }
    s_audit_by_producer[5]++;
}

void herc_strip_audit_compare(void) {
    unsigned kind = s_audit_strip_kind;
    s_audit_strip_kind = 0;
    if (kind == 1) {
        herc_sprt_audit_compare();
    } else if (kind == 2) {
        const AuditRec *r = &s_audit_strip;
        bool bad = n64_mem_read_u32(r->pkt + 4) != r->col ||
                   n64_mem_read_u16(r->pkt + 14) != r->clut ||
                   n64_mem_read_u16(r->pkt + 22) != r->tpage;
        for (int vertex = 0; vertex < 4; vertex++) {
            bad |= n64_mem_read_u32(r->pkt + 8 + 8 * vertex) != r->xy[vertex] ||
                   n64_mem_read_u16(r->pkt + 12 + 8 * vertex) != r->uv[vertex];
        }
        s_audit_strip_ft4++;
        s_audit_strip_bad += bad;
    }
}

static void audit_check(void) {
    for (int n = 0; n < s_audit_n; n++) {
        const AuditRec *r = &s_audit[n];
        uint32_t g_col = n64_mem_read_u32(r->pkt + 4);
        uint32_t g_xy[4] = { n64_mem_read_u32(r->pkt + 8), n64_mem_read_u32(r->pkt + 16), n64_mem_read_u32(r->pkt + 24), n64_mem_read_u32(r->pkt + 32) };
        uint16_t g_uv[4] = { n64_mem_read_u16(r->pkt + 12), n64_mem_read_u16(r->pkt + 20), n64_mem_read_u16(r->pkt + 28), n64_mem_read_u16(r->pkt + 36) };
        uint16_t g_clut = n64_mem_read_u16(r->pkt + 14), g_tp = n64_mem_read_u16(r->pkt + 22);
        bool bad = (g_col != r->col) || g_clut != r->clut || g_tp != r->tpage;
        for (int i = 0; i < 4; i++) bad |= (g_xy[i] != r->xy[i]) || (g_uv[i] != r->uv[i]);
        s_audit_total++;
        if (r->producer < sizeof(s_audit_by_producer) / sizeof(*s_audit_by_producer))
            s_audit_by_producer[r->producer]++;
        if (bad) {
            s_audit_bad++;
            if (s_audit_bad <= 12) {
                HERR("[AUDIT] pkt=%08lX col %08lX/%08lX clut %04X/%04X tp %04X/%04X xy0 %08lX/%08lX uv0 %04X/%04X\n",
                       (unsigned long)r->pkt, (unsigned long)r->col, (unsigned long)g_col, r->clut, g_clut, r->tpage, g_tp,
                       (unsigned long)r->xy[0], (unsigned long)g_xy[0], r->uv[0], g_uv[0]);
            }
        }
    }
    s_audit_n = 0;
    static uint32_t s_audit_calls = 0;
    if (s_audit_total && (++s_audit_calls % 200u) == 0u) {
        HERR("[AUDIT] total=%lu divergentes=%lu scaled=%lu\n", (unsigned long)s_audit_total,
             (unsigned long)s_audit_bad, (unsigned long)s_audit_by_producer[4]);
        HERR("[AUDIT] screen sprites=%lu divergentes=%lu\n", (unsigned long)s_audit_by_producer[5],
             (unsigned long)s_audit_sprt_bad);
        HERR("[AUDIT] model FT4=%lu\n", (unsigned long)s_audit_by_producer[6]);
        HERR("[AUDIT] strip FT4=%lu divergentes=%lu\n",
             (unsigned long)s_audit_strip_ft4, (unsigned long)s_audit_strip_bad);
    }
}
#endif

bool herc_native_sprt_push(uint32_t packet, uint32_t slot, uint32_t color,
                           uint32_t xy, uint32_t uv_clut, uint32_t size) {
#ifdef HERC_EMIT_AUDIT
    s_audit_sprt = (AuditRec){ .pkt = packet, .col = color, .xy = { xy, uv_clut, size } };
    return false;
#else
    HercNativePrim sprite = {
        .code = color >> 24,
        .colors = {{color, color >> 8, color >> 16}},
        .x = {(int16_t)xy, (int16_t)size},
        .y = {(int16_t)(xy >> 16), (int16_t)(size >> 16)},
        .u = {uv_clut},
        .v = {uv_clut >> 8},
        .clut = uv_clut >> 16,
#ifdef HERC_NATIVE_OT_CHECK
        .guest_addr = packet,
#endif
    };
    return herc_native_ot_push(slot, &sprite);
#endif
}

/* A run of background tiles uses an axis-aligned sprite unless its flags
 * require stretching or a shorter UV range. Both share the same OT order. */
unsigned herc_native_strip_push(uint32_t packet, uint32_t slot, uint32_t color, uint16_t tile,
                                uint16_t clut, uint16_t page, int x, int y, unsigned width) {
    unsigned u = tile & 0xF8u, v = (tile >> 8) & 0xF8u;
    unsigned flags = tile & 3u;
    uint32_t top_left = (uint16_t)x | ((uint32_t)(uint16_t)y << 16);
#ifdef HERC_EMIT_AUDIT
    s_audit_strip_kind = 0;
#endif
    if (!flags) {
#ifdef HERC_EMIT_AUDIT
        s_audit_strip_kind = 1;
#endif
        bool pushed = herc_native_sprt_push(packet, slot, (color & 0xFFFFFFu) | 0x64000000u,
                                            top_left, u | (v << 8) | ((uint32_t)clut << 16),
                                            width | (16u << 16));
        return pushed ? 20 : 0;
    }
    if ((color >> 24 & 0xFCu) != 0x2Cu) return 0;
    uint16_t right = (uint16_t)(x + width);
    uint32_t top = (uint32_t)(uint16_t)y << 16;
    uint32_t bottom = (uint32_t)(uint16_t)(y + 16) << 16;
    unsigned u_right = (u + (width >> (flags & 1u)) - 1) & 0xFFu;
    unsigned v_bottom = (v + 15 - ((flags & 2u) << 2)) & 0xFFu;
    uint32_t xy[] = { top_left, top | right, bottom | (uint16_t)x, bottom | right };
    uint16_t uv[] = { u | (v << 8), u_right | (v << 8), u | (v_bottom << 8), u_right | (v_bottom << 8) };
#ifdef HERC_EMIT_AUDIT
    s_audit_strip_kind = 2;
    s_audit_strip = (AuditRec){ .pkt = packet, .col = color,
        .xy = { xy[0], xy[1], xy[2], xy[3] }, .uv = { uv[0], uv[1], uv[2], uv[3] },
        .clut = clut, .tpage = page };
    return 0;
#else
    HercNativePrim quad = {
        .n_verts = 4,
        .code = color >> 24,
        .colors = {{color, color >> 8, color >> 16}},
        .tpage = page,
        .clut = clut,
#ifdef HERC_NATIVE_OT_CHECK
        .guest_addr = packet,
#endif
    };
    for (int vertex = 0; vertex < 4; vertex++) {
        quad.x[vertex] = (int16_t)xy[vertex];
        quad.y[vertex] = (int16_t)(xy[vertex] >> 16);
        quad.u[vertex] = uv[vertex];
        quad.v[vertex] = uv[vertex] >> 8;
    }
    return herc_native_ot_push(slot, &quad) ? 40 : 0;
#endif
}

#ifdef HERC_GUEST_CENSUS
/* Diagnostico: pacotes PS1 que ainda chegam ao DrawOTag/DrawPrim, por codigo, com a faixa de
 * enderecos dos pacotes, a cada 300 quadros. Separa o que falta migrar por cena. */
static uint32_t s_census_n[256], s_census_lo[256], s_census_hi[256];
static uint32_t s_census_frames, s_census_prim, s_census_native;
static void census_add(uint8_t code, uint32_t addr) {
    if (!s_census_n[code] || addr < s_census_lo[code]) s_census_lo[code] = addr;
    if (!s_census_n[code] || addr > s_census_hi[code]) s_census_hi[code] = addr;
    s_census_n[code]++;
}
static void census_frame(uint32_t native) {
    s_census_native += native;
    if (++s_census_frames < 300) return;
    char line[1024];
    int n = snprintf(line, sizeof(line), "[CENSUS q=%lu eng=%lu] nativos=%lu prim=%lu guest:",
                     (unsigned long)s_frame_counter, (unsigned long)g_n64_engine,
                     (unsigned long)s_census_native, (unsigned long)s_census_prim);
    for (int c = 0; c < 256 && n < (int)sizeof(line) - 40; c++)
        if (s_census_n[c])
            n += snprintf(line + n, sizeof(line) - n, " %02x:%lu(%06lx-%06lx)", c,
                          (unsigned long)s_census_n[c], (unsigned long)(s_census_lo[c] & 0xFFFFFF),
                          (unsigned long)(s_census_hi[c] & 0xFFFFFF));
    debugf("%s\n", line);
    memset(s_census_n, 0, sizeof(s_census_n));
    s_census_frames = s_census_prim = s_census_native = 0;
}
#endif

void herc_DrawOTag(CPUState* cpu) {
#ifdef HERC_EMIT_AUDIT
    audit_check();
#endif
#ifdef HERC_PRODUCERS
    if (g_prod_armed) {
        /* buffer duplo: os enderecos vigiados so sao reescritos 2 quadros depois */
        static int s_prod_wait = 0;
        if (++s_prod_wait >= 12) {
            g_prod_armed = 0;
            prod_dump_report();
            prod_free();
            s_prod_done = true;
        }
    }
    bool prod_capture = false;
    if (!s_prod_done && s_frame_counter >= (uint32_t)(HERC_PROD_FRAME)) {
        if (prod_alloc()) {
            prod_capture = true;
        } else {
            s_prod_done = true;
        }
    }
#endif
    uint32_t p = cpu->gpr[4];
    uint32_t count = 0;
    uint32_t drawn = 0;
    uint32_t native_drawn = 0;
    bool has_native = (s_ot_count > 0);
    NativeDrawCtx draw_ctx = {0};
#ifdef HERC_PROF
    uint64_t pf_d0 = (uint64_t)timer_ticks();
#endif
#ifdef HERC_OSD_PROF
    osd_prof_drw_begin();
#endif
    while (p && (p & 0x00FFFFFF) != 0x00FFFFFF && count < 16384) {
        uint32_t p_addr = 0x80000000 | (p & 0x00FFFFFF);
        uint32_t tag = n64_mem_read_u32(p_addr);
        uint32_t len = (tag >> 24) & 0xFF;
        uint32_t next = tag & 0x00FFFFFF;

        if (has_native) {
            int16_t head = native_ot_take(p_addr);
            if (head >= 0) {
#ifdef HERC_NATIVE_OT_CHECK
                native_drawn += native_ot_check_slot(head, next);
#else
                for (int16_t idx = head; idx >= 0; idx = s_ot_next[idx]) {
                    native_draw_ctx_refresh(&draw_ctx);   /* mode records change the drawing state */
                    draw_native_prim(&s_ot_pool[idx], &draw_ctx);
                    native_drawn++;
                }
#endif
            }
        }

        if (len > 0) {
            uint8_t code = n64_mem_read_u8(p_addr + 7);
#ifdef HERC_PRODUCERS
            if (prod_capture) {
                prod_register_packet(p_addr, len, code);
            }
#endif
#ifdef HERC_GUEST_ADDRS
            { static uint32_t shown; if (s_frame_counter >= HERC_GUEST_ADDRS && shown < 40 && (code & 0xE0) != 0xE0) { shown++; debugf("[GUEST q=%lu] pacote %08lx codigo %02x len %lu\n", (unsigned long)s_frame_counter, (unsigned long)p_addr, code, (unsigned long)len); } }
#endif
#ifdef HERC_GUEST_CENSUS
            census_add(code, p_addr);
#endif
            draw_primitive(p_addr, code, len);
            drawn++;
        }

        p = next;
        count++;
    }
    if (has_native) {
        /* registros cujo predecessor era o terminador da lista (slot mais baixo vazio) */
        int16_t head = native_ot_take(0x80FFFFFFu);
        if (head >= 0) {
            for (int16_t idx = head; idx >= 0; idx = s_ot_next[idx]) {
                native_draw_ctx_refresh(&draw_ctx);
                draw_native_prim(&s_ot_pool[idx], &draw_ctx);
                native_drawn++;
            }
        }
    }
    if (native_drawn > 0) {
        native_ot_reset();
    }
#ifdef HERC_OSD_PROF
    osd_prof_drw_end();
    s_osd_prims += native_drawn;
#endif
#ifdef HERC_GUEST_CENSUS
    census_frame(native_drawn);
#endif
#ifdef HERC_TEXTURE_TRACE
    {
        static uint32_t s_texstats_frames = 0;
        if (++s_texstats_frames >= 300) {
            uint32_t bh = 0, bm = 0, th = 0, tm = 0, ph = 0, pm = 0;
            herc_atlas_get_stats(&bh, &bm, &th, &tm, &ph, &pm);
            debugf("[TEXSTATS q=%lu] peak_compat_blocks=%u peak_compat_bytes=%u runtime_block_converts=%lu runtime_pal_converts=%lu bind_hit=%lu bind_miss=%lu tile_hit=%lu tile_miss=%lu pal_hit=%lu pal_miss=%lu\n",
                   (unsigned long)s_frame_counter,
                   herc_texture_store_peak_blocks(),
                   herc_texture_store_peak_bytes(),
                   (unsigned long)s_runtime_block_converts,
                   (unsigned long)s_runtime_pal_converts,
                   (unsigned long)bh, (unsigned long)bm,
                   (unsigned long)th, (unsigned long)tm,
                   (unsigned long)ph, (unsigned long)pm);
            s_texstats_frames = 0;
        }
    }
#endif
#ifdef HERC_PRODUCERS
    if (prod_capture) {
        s_prod_capture_frame = s_frame_counter;
        g_prod_armed = 1;
    }
#endif
#ifdef HERC_PROF
    pf_draw_t += (uint64_t)timer_ticks() - pf_d0;
    pf_ot_native += native_drawn;
    pf_ot_guest += drawn;
    { static uint32_t pf_nodes = 0; pf_nodes += count; (void)pf_nodes; }
#endif
    if (drawn > 0 || native_drawn > 0) {
        static int s_otag_diag_count = 0;
        if (s_otag_diag_count < 25) {
            s_otag_diag_count++;
            HLOG("[PSYQ] DrawOTag(0x%08lX): frame=%lu buf=%d traversed %lu nodes, drew %lu guest + %lu native primitives\n",
                   (unsigned long)cpu->gpr[4], (unsigned long)s_frame_counter, s_draw_buf_idx,
                   (unsigned long)count, (unsigned long)drawn, (unsigned long)native_drawn);
        }
    }
    cpu->gpr[2] = 0;
}

void herc_DrawOTagEnv(CPUState* cpu) {
    uint32_t ot = cpu->gpr[4];
    uint32_t env = cpu->gpr[5];
    if (env) {
        cpu->gpr[4] = env;
        herc_PutDrawEnv(cpu);
        cpu->gpr[4] = ot;
    }
    herc_DrawOTag(cpu);
}

void herc_DrawPrim(CPUState* cpu) {
    uint32_t p = cpu->gpr[4];
    HLOG("[PSYQ] DrawPrim(p=0x%08lX)\n", (unsigned long)p);
    if (p) {
        uint32_t p_addr = 0x80000000 | (p & 0x00FFFFFF);
        uint32_t tag = n64_mem_read_u32(p_addr);
        uint32_t len = (tag >> 24) & 0xFF;
        uint8_t code = n64_mem_read_u8(p_addr + 7);
        HLOG("[PSYQ] DrawPrim: tag=0x%08lX len=%lu code=0x%02X\n", (unsigned long)tag, (unsigned long)len, code);
#ifdef HERC_GUEST_CENSUS
        s_census_prim++;
#endif
        draw_primitive(p_addr, code, len);
    }
    cpu->gpr[2] = 0;
}

void herc_ClearOTag(CPUState* cpu) {
    uint32_t ot = cpu->gpr[4];
    int32_t n = (int32_t)cpu->gpr[5];
    native_ot_clear_range(ot, n);
    if (ot && n > 0) native_ot_register_range(ot, n);
    if (ot && n > 0) {
        for (int i = 0; i < n - 1; i++) {
            n64_mem_write_u32(ot + i * 4, (ot + (i + 1) * 4) & 0x00FFFFFF);
        }
        n64_mem_write_u32(ot + (n - 1) * 4, 0x00FFFFFF);
    }
    cpu->gpr[2] = ot;
}

void herc_ClearOTagR(CPUState* cpu) {
    uint32_t ot = cpu->gpr[4];
    int32_t n = (int32_t)cpu->gpr[5];
    native_ot_clear_range(ot, n);
    if (ot && n > 0) native_ot_register_range(ot, n);
    if (ot && n > 0) {
        n64_mem_write_u32(ot, 0x00FFFFFF);
        for (int i = 1; i < n; i++) {
            n64_mem_write_u32(ot + i * 4, (ot + (i - 1) * 4) & 0x00FFFFFF);
        }
    }
    cpu->gpr[2] = ot;
}

void herc_AddPrim(CPUState* cpu) {
    uint32_t ot = cpu->gpr[4];
    uint32_t p = cpu->gpr[5];
#ifndef HERC_LEGACY_PACKETS
    if (ot && p && herc_native_add_prim(ot, p)) {
        cpu->gpr[2] = 0;
        return;
    }
#endif
    if (ot && p) {
        uint32_t head = n64_mem_read_u32(ot);
        uint32_t prim_tag = n64_mem_read_u32(p);
        prim_tag = (prim_tag & 0xFF000000) | (head & 0x00FFFFFF);
        n64_mem_write_u32(p, prim_tag);
        head = (head & 0xFF000000) | (p & 0x00FFFFFF);
        n64_mem_write_u32(ot, head);
    }
    cpu->gpr[2] = 0;
}

void herc_AddPrims(CPUState* cpu) {
    uint32_t ot = cpu->gpr[4];
    uint32_t p0 = cpu->gpr[5];
    uint32_t p1 = cpu->gpr[6];
#ifndef HERC_LEGACY_PACKETS
    if (ot && p0 && p1) {
        uint32_t chain[64];
        int count = 0;
        uint32_t cur = 0x80000000u | (p0 & 0x00FFFFFFu);
        uint32_t end = 0x80000000u | (p1 & 0x00FFFFFFu);
        bool all_ok = true;
        while (count < 64) {
            if (!native_prim_eligible(cur, NULL, NULL)) { all_ok = false; break; }
            chain[count++] = cur;
            if (cur == end) break;
            uint32_t next = n64_mem_read_u32(cur) & 0x00FFFFFFu;
            if (next == 0x00FFFFFFu || next == 0) { all_ok = false; break; }
            cur = 0x80000000u | next;
        }
        if (all_ok && count > 0 && chain[count - 1] == end &&
            s_ot_count + count <= NATIVE_OT_POOL_SIZE &&
            s_ot_full_count + count <= NATIVE_OT_FULL_SIZE) {
            for (int i = count - 1; i >= 0; --i) {
                bool ok = herc_native_add_prim(ot, chain[i]);
                assertf(ok, "AddPrims: unexpected push failure");
                (void)ok;
            }
            cpu->gpr[2] = 0;
            return;
        }
    }
#endif
    if (ot && p0 && p1) {
        uint32_t head = n64_mem_read_u32(ot);
        uint32_t p1_tag = n64_mem_read_u32(p1);
        p1_tag = (p1_tag & 0xFF000000) | (head & 0x00FFFFFF);
        n64_mem_write_u32(p1, p1_tag);
        head = (head & 0xFF000000) | (p0 & 0x00FFFFFF);
        n64_mem_write_u32(ot, head);
    }
    cpu->gpr[2] = 0;
}

void herc_CatPrim(CPUState* cpu) {
    uint32_t p0 = cpu->gpr[4];
    uint32_t p1 = cpu->gpr[5];
    if (p0 && p1) {
        uint32_t tag0 = n64_mem_read_u32(p0);
        tag0 = (tag0 & 0xFF000000) | (p1 & 0x00FFFFFF);
        n64_mem_write_u32(p0, tag0);
    }
    cpu->gpr[2] = 0;
}

void herc_GetClut(CPUState* cpu) {
    int x = (int)cpu->gpr[4];
    int y = (int)cpu->gpr[5];
    cpu->gpr[2] = (uint32_t)((y << 6) | ((x >> 4) & 0x3F));
}

void herc_GetTPage(CPUState* cpu) {
    int mode = (int)cpu->gpr[4];
    int abr = (int)cpu->gpr[5];
    int x = (int)cpu->gpr[6];
    int y = (int)cpu->gpr[7];
    uint32_t tp = ((mode & 3) << 7) | ((abr & 3) << 5) | ((y & 256) >> 4) | ((x & 0x3FF) >> 6);
    cpu->gpr[2] = tp;
}

void herc_LoadClut(CPUState* cpu) {
    uint32_t clut_ptr = cpu->gpr[4];
    int x = (int)cpu->gpr[5];
    int y = (int)cpu->gpr[6];
    if (clut_ptr) {
#ifdef HERC_TEXTURE_TRACE
        trace_texture_upload("clut", clut_ptr, x, y, 16, 1, -1);
#endif
        herc_atlas_prepare_shadow(x, y, 16, 1, true);
        tex_cache_invalidate_rect(x, y, 16, 1);
        if (!herc_atlas_bind_clut(clut_ptr, x, y, 16)) {
            herc_texture_upload(clut_ptr, x, y, 16, 1);
        }
    }
    cpu->gpr[2] = (uint32_t)((y << 6) | ((x >> 4) & 0x3F));
}

void herc_LoadClut2(CPUState* cpu) {
    herc_LoadClut(cpu);
}

void herc_LoadTPage(CPUState* cpu) {
    uint32_t pix = cpu->gpr[4];
    int mode = (int)cpu->gpr[5];
    int abr = (int)cpu->gpr[6];
    int x = (int)cpu->gpr[7];
    int y = (int)n64_mem_read_u32(cpu->gpr[29] + 16);
    int w = (int)n64_mem_read_u32(cpu->gpr[29] + 20);
    int h = (int)n64_mem_read_u32(cpu->gpr[29] + 24);

    HLOG("[PSYQ] LoadTPage(pix=0x%08lX, mode=%d, abr=%d, x=%d, y=%d, w=%d, h=%d)\n",
           (unsigned long)pix, mode, abr, x, y, w, h);

    int rect_w = w;
    if (mode == 0) rect_w = (w + 3) / 4;
    else if (mode == 1) rect_w = (w + 1) / 2;

    if (pix && rect_w > 0 && h > 0) {
#ifdef HERC_TEXTURE_TRACE
        trace_texture_upload("tpage", pix, x, y, rect_w, h, mode);
#endif
        herc_atlas_prepare_shadow(x, y, rect_w, h, true);
        tex_cache_invalidate_rect(x, y, rect_w, h);
        if (!herc_atlas_bind(pix, x, y, rect_w, h, mode)) {
            herc_texture_upload(pix, x, y, rect_w, h);
        }
    }
    cpu->gpr[2] = ((mode & 3) << 7) | ((abr & 3) << 5) | ((y & 256) >> 4) | ((x & 0x3FF) >> 6);
}

void herc_DumpClut(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_DumpTPage(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_DumpDispEnv(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

void herc_DumpDrawEnv(CPUState* cpu) {
    cpu->gpr[2] = 0;
}

/* Primitive initialization helpers (PS1 set* macros) */
static void init_prim_header(uint32_t p, uint8_t len, uint8_t code) {
    if (!p) return;
    uint32_t tag = n64_mem_read_u32(p);
    tag = (tag & 0x00FFFFFF) | ((uint32_t)len << 24);
    n64_mem_write_u32(p, tag);
    n64_mem_write_u8(p + 7, code);
}

void herc_SetPolyF3(CPUState* cpu)   { init_prim_header(cpu->gpr[4], 4, 0x20); cpu->gpr[2] = 0; }
void herc_SetPolyFT3(CPUState* cpu)  { init_prim_header(cpu->gpr[4], 7, 0x24); cpu->gpr[2] = 0; }
void herc_SetPolyG3(CPUState* cpu)   { init_prim_header(cpu->gpr[4], 6, 0x30); cpu->gpr[2] = 0; }
void herc_SetPolyGT3(CPUState* cpu)  { init_prim_header(cpu->gpr[4], 9, 0x34); cpu->gpr[2] = 0; }
void herc_SetPolyF4(CPUState* cpu)   { init_prim_header(cpu->gpr[4], 5, 0x28); cpu->gpr[2] = 0; }
void herc_SetPolyFT4(CPUState* cpu)  { init_prim_header(cpu->gpr[4], 9, 0x2C); cpu->gpr[2] = 0; }
void herc_SetPolyG4(CPUState* cpu)   { init_prim_header(cpu->gpr[4], 8, 0x38); cpu->gpr[2] = 0; }
void herc_SetPolyGT4(CPUState* cpu)  { init_prim_header(cpu->gpr[4], 12, 0x3C); cpu->gpr[2] = 0; }
void herc_SetSprt(CPUState* cpu)     { init_prim_header(cpu->gpr[4], 4, 0x64); cpu->gpr[2] = 0; }
void herc_SetSprt8(CPUState* cpu)    { init_prim_header(cpu->gpr[4], 3, 0x74); cpu->gpr[2] = 0; }
void herc_SetSprt16(CPUState* cpu)   { init_prim_header(cpu->gpr[4], 3, 0x7C); cpu->gpr[2] = 0; }
void herc_SetTile(CPUState* cpu)     { init_prim_header(cpu->gpr[4], 3, 0x60); cpu->gpr[2] = 0; }
void herc_SetTile1(CPUState* cpu)    { init_prim_header(cpu->gpr[4], 2, 0x68); cpu->gpr[2] = 0; }
void herc_SetTile8(CPUState* cpu)    { init_prim_header(cpu->gpr[4], 2, 0x70); cpu->gpr[2] = 0; }
void herc_SetTile16(CPUState* cpu)   { init_prim_header(cpu->gpr[4], 2, 0x78); cpu->gpr[2] = 0; }

void herc_SetDrawTPage(CPUState* cpu) {
    uint32_t p = cpu->gpr[4];
    int dfe = (int)cpu->gpr[5];
    int dtd = (int)cpu->gpr[6];
    int tpage = (int)cpu->gpr[7];
    if (p) {
        n64_mem_write_u32(p, ((uint32_t)1 << 24));
        n64_mem_write_u32(p + 4, 0xE1000000u | ((dfe & 1) << 10) | ((dtd & 1) << 9) | (tpage & 0x1FF));
    }
    cpu->gpr[2] = 0;
}

void herc_SetDrawOffset(CPUState* cpu) {
    uint32_t p = cpu->gpr[4];
    uint32_t ofs_ptr = cpu->gpr[5];
    if (p && ofs_ptr) {
        int16_t ox = (int16_t)n64_mem_read_u16(ofs_ptr + 0);
        int16_t oy = (int16_t)n64_mem_read_u16(ofs_ptr + 2);
        n64_mem_write_u32(p, ((uint32_t)1 << 24));
        n64_mem_write_u32(p + 4, 0xE5000000u | ((oy & 2047) << 11) | (ox & 2047));
    }
    cpu->gpr[2] = 0;
}

void herc_SetSemiTrans(CPUState* cpu) {
    uint32_t p = cpu->gpr[4];
    int b = (int)cpu->gpr[5];
    if (p) {
        uint8_t c = n64_mem_read_u8(p + 7);
        if (b) c |= 2; else c &= ~2;
        n64_mem_write_u8(p + 7, c);
    }
    cpu->gpr[2] = 0;
}

void herc_SetShadeTex(CPUState* cpu) {
    uint32_t p = cpu->gpr[4];
    int b = (int)cpu->gpr[5];
    if (p) {
        uint8_t c = n64_mem_read_u8(p + 7);
        if (b) c |= 1; else c &= ~1;
        n64_mem_write_u8(p + 7, c);
    }
    cpu->gpr[2] = 0;
}

void herc_IsEndPrim(CPUState* cpu) {
    uint32_t p = cpu->gpr[4];
    uint32_t tag = p ? n64_mem_read_u32(p) : 0x00FFFFFF;
    cpu->gpr[2] = ((tag & 0x00FFFFFF) == 0x00FFFFFF) ? 1 : 0;
}

void herc_NextPrim(CPUState* cpu) {
    uint32_t p = cpu->gpr[4];
    if (p) {
        uint32_t tag = n64_mem_read_u32(p);
        uint32_t next = tag & 0x00FFFFFF;
        cpu->gpr[2] = (next == 0x00FFFFFF) ? 0 : (0x80000000 | next);
    } else {
        cpu->gpr[2] = 0;
    }
}

void herc_TermPrim(CPUState* cpu) {
    uint32_t p = cpu->gpr[4];
    if (p) {
        uint32_t tag = n64_mem_read_u32(p);
        tag = (tag & 0xFF000000) | 0x00FFFFFF;
        n64_mem_write_u32(p, tag);
    }
    cpu->gpr[2] = 0;
}
