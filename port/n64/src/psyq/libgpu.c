/* port/n64/src/psyq/libgpu.c - Native PsyQ LIBGPU implementation for N64 */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <libdragon.h>
#include <vi.h>
#include "n64_rt.h"
#include "herc_psyq.h"

#define FB_WIDTH   320
#define FB_HEIGHT  256

/* PS1 VRAM in RDRAM (1024x512 16-bit halfwords = 1 MB) */
static uint16_t s_vram[1024 * 512] __attribute__((aligned(16)));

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
static int s_disp_mask = 0;

/* Explicit double buffering framebuffers */
static uint16_t s_fb_pixels[2][FB_WIDTH * FB_HEIGHT] __attribute__((aligned(64)));
static surface_t s_ps1_fb[2];
static int s_draw_buf_idx = 0;   /* Active RDP drawing target (0 or 1) */
static int s_disp_buf_idx = 1;   /* Active VI scanout buffer (0 or 1) */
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
#ifdef HERC_SHOT_FRAMES
    { extern int herc_vbl_count(void); if (s_frame_counter >= 700 && s_frame_counter < 730) debugf("[A %d %d]\n", herc_vbl_count(), s_phys_draw); }
#endif
}

static void apply_scissor_and_bg(void) {
    psyq_ensure_rdpq_attached();
    int y_base = s_draw_buf_idx * 256;
    int x0 = s_cur_drawenv.clip.x;
    int y0 = s_cur_drawenv.clip.y - y_base;
    int x1 = x0 + s_cur_drawenv.clip.w;
    int y1 = y0 + s_cur_drawenv.clip.h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > FB_WIDTH) x1 = FB_WIDTH;
    if (y1 > FB_HEIGHT) y1 = FB_HEIGHT;
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    rdpq_set_scissor(x0, y0, x1, y1);

    if (s_cur_drawenv.isbg) {
        rdpq_set_mode_fill(RGBA32(s_cur_drawenv.r0, s_cur_drawenv.g0, s_cur_drawenv.b0, 255));
        rdpq_fill_rectangle(x0, y0, x1, y1);
    }
}

#ifdef HERC_SHOT_FRAMES
/* Captura de tela pelo log: o Ares roda oculto e o texto RLE16 do framebuffer vira PNG (tools/extract_shots.py) */
static void herc_dump_shot(const uint16_t *px, uint32_t frame) {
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
#ifndef HERC_NO_FPS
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
static void fps_tick(int buf_idx) {
    static uint32_t t_start = 0; static int frames = 0, shown = 0;
    uint32_t now = timer_ticks();
    if (!t_start) t_start = now;
    frames++;
    if ((now - t_start) >= TICKS_PER_SECOND) {
        shown = (int)((uint64_t)frames * TICKS_PER_SECOND / (now - t_start));
        frames = 0; t_start = now;
    }
    fps_draw(buf_idx, shown);
}
#endif
volatile int g_herc_stage = 0;   /* diagnostico: onde o jogo esta dentro de psyq_present_frame */
void psyq_present_frame(void) {
    g_herc_stage = 1;
    init_framebuffers_if_needed();
    if (s_prims_since_present && s_frame_open) {
        /* Quadro completo: espera o RDP e mostra o buffer recem-desenhado ANTES do vblank. O callback de VSync
         * do jogo troca o alvo de desenho logo depois, e o desenho seguinte cai no outro buffer. */
        if (s_rdpq_attached) {
            g_herc_stage = 2;
            rdpq_detach_wait();
            g_herc_stage = 3;
            s_rdpq_attached = false;
        }
#ifndef HERC_NO_FPS
        fps_tick(s_phys_draw);
#endif
        s_phys_shown = s_phys_draw;
        s_frame_open = false;
        s_prims_since_present = false;
        vi_show(&s_ps1_fb[s_phys_shown]);
    } else if (s_rdpq_attached) {
        rdpq_detach();   /* so o fill do fundo esta pendente: o quadro continua aberto, a tela nao muda */
        s_rdpq_attached = false;
    }
    int show_idx = s_phys_shown;
#ifdef HERC_SHOT_FRAMES
    { extern int herc_vbl_count(void); if (s_frame_counter >= 700 && s_frame_counter < 730) debugf("[P %d %d]\n", herc_vbl_count(), show_idx); }
#endif
    g_herc_stage = 4;
    {   /* espera o proximo VBlank pelo contador do nosso handler de VI, com limite de 50 ms: o vi_wait_vblank da
         * libdragon ficava preso para sempre depois que o jogo reconfigura o video ao iniciar a fase */
        extern int herc_vbl_count(void);
        int c0 = herc_vbl_count();
        uint32_t t0 = timer_ticks();
        while (herc_vbl_count() == c0 && (timer_ticks() - t0) < (TICKS_PER_SECOND / 20)) { }
    }
    static bool s_dumped = false;
    if (!s_dumped) {
        s_dumped = true;
        vi_debug_dump(1);
    }
    s_frame_counter++;
#ifdef HERC_SHOT_FRAMES
    {
        if ((s_frame_counter % 60) == 0) debugf("[HB frame=%lu heap=%08lX/%08lX/%08lX]\n", (unsigned long)s_frame_counter, (unsigned long)n64_mem_read_u32(0x80035F98), (unsigned long)n64_mem_read_u32(0x80035FB8), (unsigned long)n64_mem_read_u32(0x80035FBC));
        if (s_frame_counter >= 530 && s_frame_counter < 600) debugf("[T frame=%lu ms=%lu]\n", (unsigned long)s_frame_counter, (unsigned long)TIMER_MICROS(timer_ticks()) / 1000);
        { extern uint32_t g_herc_diag_on; if (s_frame_counter >= 541) g_herc_diag_on = 1; }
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
 * ========================================================================= */
#define TEX_CACHE_SIZE 32
#define TMEM_MAX_TEXELS_CI4  8192
#define TMEM_MAX_TEXELS_CI8  4096
#define TMEM_MAX_TEXELS_15B  2048

typedef struct {
    bool valid;
    uint16_t tpage;
    uint16_t clut;
    uint8_t format; /* 0=CI4, 1=CI8, 2=15-bit */
    uint8_t u, v, w, h;
    /* VRAM bounding box for invalidation */
    int16_t vram_x, vram_y, vram_w, vram_h;
    int16_t clut_x, clut_y;
    surface_t surf;
    uint32_t last_used;
    uint32_t use_seq; /* sequencia global do ultimo comando enfileirado que le data/tlut */
    uint16_t tlut[256] __attribute__((aligned(8)));
    /* Semitransparencia PS1: so os texels com o bit STP (bit 15) sao misturados; os demais ficam opacos.
     * tlut_opq mostra so os texels sem STP, tlut_stp so os com STP (duas passadas). */
    uint16_t tlut_opq[256] __attribute__((aligned(8)));
    uint16_t tlut_stp[256] __attribute__((aligned(8)));
    /* Subtracao (abr 2): paleta IA16 so com os texels STP; alfa = canal maximo (idea do Driver 2): o fundo e
     * escurecido por B*(1-alfa), aproximando B-F sem subtracao no RDP. */
    uint16_t tlut_sub[256] __attribute__((aligned(8)));
    uint8_t data[4096] __attribute__((aligned(16)));
} TexCacheEntry;

static TexCacheEntry s_tex_cache[TEX_CACHE_SIZE];

/* O RDP le data/tlut de forma assincrona (fila do RSP). Antes de reescrever uma
 * entrada que pode ainda estar na fila, esperamos o RSP esvaziar (uma vez por lote). */
static uint32_t s_tex_use_seq = 0;
static uint32_t s_tex_synced_seq = 0;

static void tex_cache_invalidate_rect(int16_t rx, int16_t ry, int16_t rw, int16_t rh) {
    int rx1 = rx + rw;
    int ry1 = ry + rh;
    for (int i = 0; i < TEX_CACHE_SIZE; i++) {
        TexCacheEntry *e = &s_tex_cache[i];
        if (!e->valid) continue;
        int ex1 = e->vram_x + e->vram_w;
        int ey1 = e->vram_y + e->vram_h;
        bool tex_overlap = !(rx >= ex1 || rx1 <= e->vram_x || ry >= ey1 || ry1 <= e->vram_y);

        int clut_w = (e->format == 0 ? 16 : (e->format == 1 ? 256 : 0));
        bool clut_overlap = false;
        if (clut_w > 0) {
            int cx1 = e->clut_x + clut_w;
            int cy1 = e->clut_y + 1;
            clut_overlap = !(rx >= cx1 || rx1 <= e->clut_x || ry >= cy1 || ry1 <= e->clut_y);
        }

        if (tex_overlap || clut_overlap) {
            e->valid = false;
        }
    }
}

static TexCacheEntry* tex_cache_get(uint16_t tpage, uint16_t clut, uint8_t format,
                                   uint8_t u, uint8_t v, uint8_t w, uint8_t h) {
    if (w == 0 || h == 0) return NULL;

    /* 1. Cache lookup */
    for (int i = 0; i < TEX_CACHE_SIZE; i++) {
        TexCacheEntry *e = &s_tex_cache[i];
        if (e->valid && e->tpage == tpage && e->clut == clut &&
            e->format == format && e->u == u && e->v == v &&
            e->w == w && e->h == h) {
            e->last_used = s_frame_counter;
            e->use_seq = ++s_tex_use_seq;
            return e;
        }
    }

    /* 2. Allocate LRU entry */
    int best_slot = 0;
    uint32_t oldest = 0xFFFFFFFFu;
    for (int i = 0; i < TEX_CACHE_SIZE; i++) {
        if (!s_tex_cache[i].valid) {
            best_slot = i;
            break;
        }
        if (s_tex_cache[i].last_used < oldest) {
            oldest = s_tex_cache[i].last_used;
            best_slot = i;
        }
    }

    TexCacheEntry *e = &s_tex_cache[best_slot];
    if (e->use_seq > s_tex_synced_seq) {
        rdpq_sync_full(NULL, NULL); /* RDP termina de ler data/tlut ja enfileirados */
        rspq_wait();
        s_tex_synced_seq = s_tex_use_seq;
    }
    e->use_seq = ++s_tex_use_seq;
    e->valid = true;
    e->tpage = tpage;
    e->clut = clut;
    e->format = format;
    e->u = u; e->v = v; e->w = w; e->h = h;
    e->last_used = s_frame_counter;

    int page_x = (tpage & 0x0F) * 64;
    int page_y = ((tpage >> 4) & 1) * 256;
    int clut_x = (clut & 0x3F) * 16;
    int clut_y = (clut >> 6) & 0x1FF;

    e->clut_x = clut_x;
    e->clut_y = clut_y;

    /* 3. Convert on demand */
    if (format == 0) {
        /* 4-bit CI4: 2 texels per byte. N64 requires left pixel in high nibble! */
        int stride = ((w + 1) / 2 + 7) & ~7;
        if (stride * h > (int)sizeof(e->data)) stride = sizeof(e->data) / h;
        memset(e->data, 0, stride * h);

        for (int row = 0; row < h; row++) {
            int vy = (page_y + v + row) & 511;
            uint8_t *dst = &e->data[row * stride];
            for (int col = 0; col < w; col += 2) {
                int u0_t = (u + col) & 255;
                int vx0 = (page_x + (u0_t >> 2)) & 1023;
                uint16_t w16_0 = s_vram[vy * 1024 + vx0];
                uint8_t p0 = (w16_0 >> ((u0_t & 3) * 4)) & 0x0F;

                uint8_t p1 = 0;
                if (col + 1 < w) {
                    int u1_t = (u + col + 1) & 255;
                    int vx1 = (page_x + (u1_t >> 2)) & 1023;
                    uint16_t w16_1 = s_vram[vy * 1024 + vx1];
                    p1 = (w16_1 >> ((u1_t & 3) * 4)) & 0x0F;
                }
                dst[col / 2] = (p0 << 4) | (p1 & 0x0F);
            }
        }
        e->surf = surface_make(e->data, FMT_CI4, w, h, stride);

        for (int i = 0; i < 16; i++) {
            uint16_t c15 = s_vram[clut_y * 1024 + ((clut_x + i) & 1023)];
            e->tlut[i] = ps1_to_rdp_color(c15);
            e->tlut_opq[i] = (c15 & 0x8000) ? 0 : e->tlut[i];
            e->tlut_stp[i] = (c15 & 0x8000) ? e->tlut[i] : 0;
            {
                int r5 = c15 & 31, g5 = (c15 >> 5) & 31, b5 = (c15 >> 10) & 31;
                int r8 = (r5 << 3) | (r5 >> 2), g8 = (g5 << 3) | (g5 >> 2), b8 = (b5 << 3) | (b5 >> 2);
                int mx = r8 > g8 ? (r8 > b8 ? r8 : b8) : (g8 > b8 ? g8 : b8);
                e->tlut_sub[i] = ((c15 & 0x8000) && c15 != 0) ? (uint16_t)mx : 0;
            }
        }
        e->vram_x = (page_x + (u >> 2)) & 1023;
        e->vram_y = (page_y + v) & 511;
        e->vram_w = (w + 3) / 4;
        e->vram_h = h;
    } else if (format == 1) {
        /* 8-bit CI8: 1 texel per byte */
        int stride = (w + 7) & ~7;
        if (stride * h > (int)sizeof(e->data)) stride = sizeof(e->data) / h;
        memset(e->data, 0, stride * h);

        for (int row = 0; row < h; row++) {
            int vy = (page_y + v + row) & 511;
            uint8_t *dst = &e->data[row * stride];
            for (int col = 0; col < w; col++) {
                int u_t = (u + col) & 255;
                int vx = (page_x + (u_t >> 1)) & 1023;
                uint16_t w16 = s_vram[vy * 1024 + vx];
                uint8_t p = (w16 >> ((u_t & 1) * 8)) & 0xFF;
                dst[col] = p;
            }
        }
        e->surf = surface_make(e->data, FMT_CI8, w, h, stride);

        for (int i = 0; i < 256; i++) {
            uint16_t c15 = s_vram[clut_y * 1024 + ((clut_x + i) & 1023)];
            e->tlut[i] = ps1_to_rdp_color(c15);
            e->tlut_opq[i] = (c15 & 0x8000) ? 0 : e->tlut[i];
            e->tlut_stp[i] = (c15 & 0x8000) ? e->tlut[i] : 0;
            {
                int r5 = c15 & 31, g5 = (c15 >> 5) & 31, b5 = (c15 >> 10) & 31;
                int r8 = (r5 << 3) | (r5 >> 2), g8 = (g5 << 3) | (g5 >> 2), b8 = (b5 << 3) | (b5 >> 2);
                int mx = r8 > g8 ? (r8 > b8 ? r8 : b8) : (g8 > b8 ? g8 : b8);
                e->tlut_sub[i] = ((c15 & 0x8000) && c15 != 0) ? (uint16_t)mx : 0;
            }
        }
        e->vram_x = (page_x + (u >> 1)) & 1023;
        e->vram_y = (page_y + v) & 511;
        e->vram_w = (w + 1) / 2;
        e->vram_h = h;
    } else {
        /* 15-bit direct RGB -> RGBA16 */
        int stride = (w * 2 + 7) & ~7;
        if (stride * h > (int)sizeof(e->data)) stride = sizeof(e->data) / h;
        memset(e->data, 0, stride * h);

        for (int row = 0; row < h; row++) {
            int vy = (page_y + v + row) & 511;
            uint16_t *dst = (uint16_t*)&e->data[row * stride];
            for (int col = 0; col < w; col++) {
                int u_t = (u + col) & 255;
                int vx = (page_x + u_t) & 1023;
                dst[col] = ps1_to_rdp_color(s_vram[vy * 1024 + vx]);
            }
        }
        e->surf = surface_make(e->data, FMT_RGBA16, w, h, stride);
        e->vram_x = (page_x + u) & 1023;
        e->vram_y = (page_y + v) & 511;
        e->vram_w = w;
        e->vram_h = h;
    }

    /* O RDP le a RAM direto: descarregar o cache de dados da CPU (textura e paleta) */
    data_cache_hit_writeback(e->data, (e->surf.stride * e->surf.height + 15) & ~15);
    data_cache_hit_writeback(e->tlut, sizeof(e->tlut));
    data_cache_hit_writeback(e->tlut_opq, sizeof(e->tlut_opq));
    data_cache_hit_writeback(e->tlut_stp, sizeof(e->tlut_stp));
    data_cache_hit_writeback(e->tlut_sub, sizeof(e->tlut_sub));

    return e;
}

/* =========================================================================
 * Native Primitive Drawing
 * ========================================================================= */
/* Uma passada de desenho texturizado: modo, paleta, combinador, mistura (abr < 0 = opaco) e upload da textura.
 * PS1: abr 0 = B/2+F/2, 1 = B+F, 2 = B-F (aproximado por escurecimento), 3 = B+F/4. */
static void herc_tex_pass(TexCacheEntry *e, int tformat, uint16_t *tlut, int abr,
                          uint8_t r0, uint8_t g0, uint8_t b0, uint8_t code) {
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_POINT);
    rdpq_mode_alphacompare(1);

    #ifdef HERC_SUB_IA16
    bool sub = (abr == 2 && tformat < 2);   /* Driver 2: escurece B*(1-intensidade); ainda nao medido no Ares */
#else
    bool sub = false;
#endif
    if (tformat == 0) {
        rdpq_mode_tlut(sub ? TLUT_IA16 : TLUT_RGBA16);
        rdpq_tex_upload_tlut(tlut, 0, 16);
    } else if (tformat == 1) {
        rdpq_mode_tlut(sub ? TLUT_IA16 : TLUT_RGBA16);
        rdpq_tex_upload_tlut(tlut, 0, 256);
    } else {
        rdpq_mode_tlut(TLUT_NONE);
    }

    if (sub) {
        /* RGB = 0, alfa = alfa do texel x intensidade da modulacao; mistura: B*(1-alfa) */
        uint8_t mi = r0 > g0 ? (r0 > b0 ? r0 : b0) : (g0 > b0 ? g0 : b0);
        int ma = (code & 1) ? 255 : (mi * 2 > 255 ? 255 : mi * 2);
        rdpq_set_prim_color(RGBA32(0, 0, 0, ma));
        rdpq_mode_combiner(RDPQ_COMBINER1((ZERO, ZERO, ZERO, ZERO), (TEX0, ZERO, PRIM, ZERO)));
        rdpq_mode_blender(RDPQ_BLENDER((IN_RGB, IN_ALPHA, MEMORY_RGB, INV_MUX_ALPHA)));
        rdpq_tex_upload(TILE0, &e->surf, NULL);
        return;
    }

    /* Combinador: modulacao PS1 (128 = 1.0) */
    if ((code & 1) != 0 || (r0 >= 128 && g0 >= 128 && b0 >= 128)) {
        rdpq_mode_combiner(RDPQ_COMBINER_TEX);
    } else {
        uint8_t pr = (r0 * 2 > 255) ? 255 : (r0 * 2);
        uint8_t pg = (g0 * 2 > 255) ? 255 : (g0 * 2);
        uint8_t pb = (b0 * 2 > 255) ? 255 : (b0 * 2);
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

    rdpq_tex_upload(TILE0, &e->surf, NULL);
}
static void draw_sprt(int16_t x0, int16_t y0, int16_t w, int16_t h,
                      uint8_t u0, uint8_t v0, uint16_t tpage, uint16_t clut,
                      uint8_t r0, uint8_t g0, uint8_t b0, uint8_t code) {
    if (w <= 0 || h <= 0) return;
    psyq_ensure_rdpq_attached();

    int tformat = (tpage >> 7) & 3;
    if (tformat > 2) tformat = 0;

    int max_texels = (tformat == 0 ? TMEM_MAX_TEXELS_CI4 :
                     (tformat == 1 ? TMEM_MAX_TEXELS_CI8 : TMEM_MAX_TEXELS_15B));
    int max_h = max_texels / w;
    if (max_h <= 0) max_h = 1;
    if (max_h > 256) max_h = 256;

    int cur_y = 0;
    while (cur_y < h) {
        int strip_h = h - cur_y;
        if (strip_h > max_h) strip_h = max_h;

        int sx0 = x0;
        int sy0 = y0 + cur_y;
        int sx1 = sx0 + w;
        int sy1 = sy0 + strip_h;
        uint8_t cur_v = (v0 + cur_y) & 255;

        TexCacheEntry *e = tex_cache_get(tpage, clut, tformat, u0, cur_v, w, strip_h);
        if (!e) break;

        int passes = ((code & 2) && tformat < 2) ? 2 : 1;
        int abr = (tpage >> 5) & 3;
        for (int pass = 0; pass < passes; pass++) {
            uint16_t *tl = (passes == 2) ? (pass == 0 ? e->tlut_opq : e->tlut_stp) : e->tlut;
            int blend = (code & 2) ? ((passes == 2 && pass == 0) ? -1 : abr) : -1;
            herc_tex_pass(e, tformat, tl, blend, r0, g0, b0, code);
            rdpq_texture_rectangle(TILE0, sx0, sy0, sx1, sy1, 0, 0);
        }
        cur_y += strip_h;
    }
}

/* Vertice no espaco da textura: x,y de tela e u,v continuos (texels desde o canto da caixa) */
typedef struct { float x, y, u, v; } PolyV;

/* Recorta o poligono contra u/v >= ou <= limite (Sutherland-Hodgman); interpola x,y,u,v */
static int poly_clip(const PolyV *in, int n, PolyV *out, int use_v, float bound, int keep_ge) {
    int m = 0;
    for (int i = 0; i < n; i++) {
        const PolyV *a = &in[i], *b = &in[(i + 1) % n];
        float ca = use_v ? a->v : a->u, cb = use_v ? b->v : b->u;
        bool ia = keep_ge ? (ca >= bound) : (ca <= bound);
        bool ib = keep_ge ? (cb >= bound) : (cb <= bound);
        if (ia) out[m++] = *a;
        if (ia != ib) {
            float t = (bound - ca) / (cb - ca);
            PolyV c;
            c.x = a->x + (b->x - a->x) * t;
            c.y = a->y + (b->y - a->y) * t;
            c.u = a->u + (b->u - a->u) * t;
            c.v = a->v + (b->v - a->v) * t;
            out[m++] = c;
        }
    }
    return m;
}

/* Recorta um triangulo ao retangulo de textura [u0,u1]x[v0,v1]; devolve o numero de vertices (0 ou >= 3) */
static int tri_clip_to_tile(const PolyV *tri, float u0, float u1, float v0, float v1, PolyV *res) {
    PolyV a[12], b[12];
    int n = 3;
    for (int i = 0; i < 3; i++) a[i] = tri[i];
    n = poly_clip(a, n, b, 0, u0, 1); if (n < 3) return 0;
    n = poly_clip(b, n, a, 0, u1, 0); if (n < 3) return 0;
    n = poly_clip(a, n, b, 1, v0, 1); if (n < 3) return 0;
    n = poly_clip(b, n, res, 1, v1, 0);
    return n < 3 ? 0 : n;
}

static void draw_poly_ft(int n_verts, const int16_t *x, const int16_t *y,
                         const uint8_t *u, const uint8_t *v,
                         uint16_t tpage, uint16_t clut,
                         uint8_t r0, uint8_t g0, uint8_t b0, uint8_t code) {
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
    int W = max_u - min_u + 1;
    int H = max_v - min_v + 1;
    if (W <= 0 || H <= 0) return;

    /* Maior tile que cabe na TMEM (linhas alinhadas a 8 bytes; CI4/CI8 dividem a TMEM com a paleta) */
    int tw = W, th = H;
    for (;;) {
        int bpr = (tformat == 0) ? (tw + 1) / 2 : (tformat == 1 ? tw : tw * 2);
        int pitch = (bpr + 7) & ~7;
        int limit = (tformat == 2) ? 4096 : 2048;
        if (pitch * th <= limit || (tw <= 1 && th <= 1)) break;
        if (tw >= th) tw = (tw + 1) / 2; else th = (th + 1) / 2;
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
        }
    }

    for (int ty = 0; ty < H; ty += th) {
        for (int tx = 0; tx < W; tx += tw) {
            int w = (tx + tw <= W) ? tw : W - tx;
            int h = (ty + th <= H) ? th : H - ty;
            float tu0 = (float)tx, tu1 = (float)(tx + w), tv0 = (float)ty, tv1 = (float)(ty + h);

            PolyV clipped[2][12];
            int cn[2] = { 0, 0 };
            bool any = false;
            for (int t = 0; t < ntri; t++) {
                cn[t] = tri_clip_to_tile(tris[t], tu0, tu1, tv0, tv1, clipped[t]);
                if (cn[t]) any = true;
            }
            if (!any) continue;

            TexCacheEntry *e = tex_cache_get(tpage, clut, tformat, min_u + tx, min_v + ty, w, h);
            if (!e) continue;

            int passes = ((code & 2) && tformat < 2) ? 2 : 1;
            int abr = (tpage >> 5) & 3;
            for (int pass = 0; pass < passes; pass++) {
                uint16_t *tl = (passes == 2) ? (pass == 0 ? e->tlut_opq : e->tlut_stp) : e->tlut;
                int blend = (code & 2) ? ((passes == 2 && pass == 0) ? -1 : abr) : -1;
                herc_tex_pass(e, tformat, tl, blend, r0, g0, b0, code);

                /* TRIFMT_TEX le S, T e W nos indices 2, 3 e 4 (W = 1) */
                for (int t = 0; t < ntri; t++) {
                    int n = cn[t];
                    if (!n) continue;
                    float vt[12][5];
                    for (int i = 0; i < n; i++) {
                        vt[i][0] = clipped[t][i].x;
                        vt[i][1] = clipped[t][i].y;
                        vt[i][2] = clipped[t][i].u - tu0;
                        vt[i][3] = clipped[t][i].v - tv0;
                        vt[i][4] = 1.0f;
                    }
                    for (int i = 1; i + 1 < n; i++) rdpq_triangle(&TRIFMT_TEX, vt[0], vt[i], vt[i + 1]);
                }
            }        }
    }
}
static void draw_primitive(uint32_t p, uint8_t code, uint32_t len) {
    psyq_ensure_rdpq_attached();
    int y_base = s_draw_buf_idx * 256;
    int ofx = s_cur_drawenv.ofs[0];
    int ofy = s_cur_drawenv.ofs[1] - y_base;

    uint8_t type = code & 0xF0;

    if (code == 0xE1) {
        /* DR_TPAGE */
        s_prim_hist.dr_tpage++;
        uint32_t w1 = n64_mem_read_u32(p + 4);
        s_cur_drawenv.tpage = (uint16_t)(w1 & 0x00FFFFFF);
        return;
    }
    if (code >= 0xE2 && code <= 0xE5) {
        uint32_t w1 = n64_mem_read_u32(p + 4);
        if (code == 0xE3) {
            /* DR_AREA top-left */
            s_prim_hist.dr_area++;
            s_cur_drawenv.clip.x = (int16_t)(w1 & 1023);
            s_cur_drawenv.clip.y = (int16_t)((w1 >> 10) & 1023);
        } else if (code == 0xE4) {
            /* DR_AREA bottom-right */
            s_prim_hist.dr_area++;
            int16_t x1 = (int16_t)(w1 & 1023);
            int16_t y1 = (int16_t)((w1 >> 10) & 1023);
            s_cur_drawenv.clip.w = x1 - s_cur_drawenv.clip.x;
            s_cur_drawenv.clip.h = y1 - s_cur_drawenv.clip.y;
            apply_scissor_and_bg();
        } else if (code == 0xE5) {
            /* DR_OFFSET */
            s_prim_hist.dr_offset++;
            int16_t ox = (int16_t)(w1 & 2047);
            int16_t oy = (int16_t)((w1 >> 11) & 2047);
            if (ox & 1024) ox -= 2048;
            if (oy & 1024) oy -= 2048;
            s_cur_drawenv.ofs[0] = ox;
            s_cur_drawenv.ofs[1] = oy;
        }
        return;
    }

    s_prims_since_present = true; /* primitiva de desenho (nao so estado): ha conteudo novo para apresentar */

    /* Polygons (0x20..0x3F) */
    if (type == 0x20 || type == 0x30) {
        bool is_quad = (code & 0x08) != 0;
        bool is_tex = (code & 0x04) != 0;
        bool is_gouraud = (code & 0x10) != 0;
        uint8_t r0 = n64_mem_read_u8(p + 4);
        uint8_t g0 = n64_mem_read_u8(p + 5);
        uint8_t b0 = n64_mem_read_u8(p + 6);

        if (!is_tex) {
            if (is_gouraud) {
                if (!is_quad) {
                    /* POLY_G3 */
                    s_prim_hist.poly_g3++;
                    int16_t x0 = (int16_t)n64_mem_read_u16(p + 8) + ofx;
                    int16_t y0 = (int16_t)n64_mem_read_u16(p + 10) + ofy;

                    uint8_t r1 = n64_mem_read_u8(p + 12);
                    uint8_t g1 = n64_mem_read_u8(p + 13);
                    uint8_t b1 = n64_mem_read_u8(p + 14);
                    int16_t x1 = (int16_t)n64_mem_read_u16(p + 16) + ofx;
                    int16_t y1 = (int16_t)n64_mem_read_u16(p + 18) + ofy;

                    uint8_t r2 = n64_mem_read_u8(p + 20);
                    uint8_t g2 = n64_mem_read_u8(p + 21);
                    uint8_t b2 = n64_mem_read_u8(p + 22);
                    int16_t x2 = (int16_t)n64_mem_read_u16(p + 24) + ofx;
                    int16_t y2 = (int16_t)n64_mem_read_u16(p + 26) + ofy;

                    rdpq_set_mode_standard();
                    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
                    float v0[6] = { (float)x0, (float)y0, r0 * (1.0f / 255.0f), g0 * (1.0f / 255.0f), b0 * (1.0f / 255.0f), 1.0f };
                    float v1[6] = { (float)x1, (float)y1, r1 * (1.0f / 255.0f), g1 * (1.0f / 255.0f), b1 * (1.0f / 255.0f), 1.0f };
                    float v2[6] = { (float)x2, (float)y2, r2 * (1.0f / 255.0f), g2 * (1.0f / 255.0f), b2 * (1.0f / 255.0f), 1.0f };
                    rdpq_triangle(&TRIFMT_SHADE, v0, v1, v2);
                } else {
                    /* POLY_G4 */
                    s_prim_hist.poly_g4++;
                    int16_t x0 = (int16_t)n64_mem_read_u16(p + 8) + ofx;
                    int16_t y0 = (int16_t)n64_mem_read_u16(p + 10) + ofy;

                    uint8_t r1 = n64_mem_read_u8(p + 12);
                    uint8_t g1 = n64_mem_read_u8(p + 13);
                    uint8_t b1 = n64_mem_read_u8(p + 14);
                    int16_t x1 = (int16_t)n64_mem_read_u16(p + 16) + ofx;
                    int16_t y1 = (int16_t)n64_mem_read_u16(p + 18) + ofy;

                    uint8_t r2 = n64_mem_read_u8(p + 20);
                    uint8_t g2 = n64_mem_read_u8(p + 21);
                    uint8_t b2 = n64_mem_read_u8(p + 22);
                    int16_t x2 = (int16_t)n64_mem_read_u16(p + 24) + ofx;
                    int16_t y2 = (int16_t)n64_mem_read_u16(p + 26) + ofy;

                    uint8_t r3 = n64_mem_read_u8(p + 28);
                    uint8_t g3 = n64_mem_read_u8(p + 29);
                    uint8_t b3 = n64_mem_read_u8(p + 30);
                    int16_t x3 = (int16_t)n64_mem_read_u16(p + 32) + ofx;
                    int16_t y3 = (int16_t)n64_mem_read_u16(p + 34) + ofy;

                    rdpq_set_mode_standard();
                    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
                    float v0[6] = { (float)x0, (float)y0, r0 * (1.0f / 255.0f), g0 * (1.0f / 255.0f), b0 * (1.0f / 255.0f), 1.0f };
                    float v1[6] = { (float)x1, (float)y1, r1 * (1.0f / 255.0f), g1 * (1.0f / 255.0f), b1 * (1.0f / 255.0f), 1.0f };
                    float v2[6] = { (float)x2, (float)y2, r2 * (1.0f / 255.0f), g2 * (1.0f / 255.0f), b2 * (1.0f / 255.0f), 1.0f };
                    float v3[6] = { (float)x3, (float)y3, r3 * (1.0f / 255.0f), g3 * (1.0f / 255.0f), b3 * (1.0f / 255.0f), 1.0f };
                    rdpq_triangle(&TRIFMT_SHADE, v0, v1, v2);
                    rdpq_triangle(&TRIFMT_SHADE, v1, v3, v2);
                }
                return;
            } else {
                if (!is_quad) {
                    /* POLY_F3 */
                    s_prim_hist.poly_f3++;
                    int16_t x0 = (int16_t)n64_mem_read_u16(p + 8) + ofx;
                    int16_t y0 = (int16_t)n64_mem_read_u16(p + 10) + ofy;
                    int16_t x1 = (int16_t)n64_mem_read_u16(p + 12) + ofx;
                    int16_t y1 = (int16_t)n64_mem_read_u16(p + 14) + ofy;
                    int16_t x2 = (int16_t)n64_mem_read_u16(p + 16) + ofx;
                    int16_t y2 = (int16_t)n64_mem_read_u16(p + 18) + ofy;

                    rdpq_set_mode_standard();
                    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
                    rdpq_set_prim_color(RGBA32(r0, g0, b0, 255));
                    float v0[2] = { (float)x0, (float)y0 };
                    float v1[2] = { (float)x1, (float)y1 };
                    float v2[2] = { (float)x2, (float)y2 };
                    rdpq_triangle(&TRIFMT_FILL, v0, v1, v2);
                } else {
                    /* POLY_F4 */
                    s_prim_hist.poly_f4++;
                    int16_t x0 = (int16_t)n64_mem_read_u16(p + 8) + ofx;
                    int16_t y0 = (int16_t)n64_mem_read_u16(p + 10) + ofy;
                    int16_t x1 = (int16_t)n64_mem_read_u16(p + 12) + ofx;
                    int16_t y1 = (int16_t)n64_mem_read_u16(p + 14) + ofy;
                    int16_t x2 = (int16_t)n64_mem_read_u16(p + 16) + ofx;
                    int16_t y2 = (int16_t)n64_mem_read_u16(p + 18) + ofy;
                    int16_t x3 = (int16_t)n64_mem_read_u16(p + 20) + ofx;
                    int16_t y3 = (int16_t)n64_mem_read_u16(p + 22) + ofy;

                    rdpq_set_mode_standard();
                    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
                    rdpq_set_prim_color(RGBA32(r0, g0, b0, 255));
                    float v0[2] = { (float)x0, (float)y0 };
                    float v1[2] = { (float)x1, (float)y1 };
                    float v2[2] = { (float)x2, (float)y2 };
                    float v3[2] = { (float)x3, (float)y3 };
                    rdpq_triangle(&TRIFMT_FILL, v0, v1, v2);
                    rdpq_triangle(&TRIFMT_FILL, v1, v3, v2);
                }
                return;
            }
        } else {
            /* POLY_FT3 / POLY_FT4 */
            if (!is_quad) s_prim_hist.poly_ft3++;
            else s_prim_hist.poly_ft4++;

            int16_t x[4], y[4];
            uint8_t u[4], v[4];

            x[0] = (int16_t)n64_mem_read_u16(p + 8) + ofx;
            y[0] = (int16_t)n64_mem_read_u16(p + 10) + ofy;
            u[0] = n64_mem_read_u8(p + 12);
            v[0] = n64_mem_read_u8(p + 13);
            uint16_t clut = n64_mem_read_u16(p + 14);

            x[1] = (int16_t)n64_mem_read_u16(p + 16) + ofx;
            y[1] = (int16_t)n64_mem_read_u16(p + 18) + ofy;
            u[1] = n64_mem_read_u8(p + 20);
            v[1] = n64_mem_read_u8(p + 21);
            uint16_t tpage = n64_mem_read_u16(p + 22);

            x[2] = (int16_t)n64_mem_read_u16(p + 24) + ofx;
            y[2] = (int16_t)n64_mem_read_u16(p + 26) + ofy;
            u[2] = n64_mem_read_u8(p + 28);
            v[2] = n64_mem_read_u8(p + 29);

            if (is_quad) {
                x[3] = (int16_t)n64_mem_read_u16(p + 32) + ofx;
                y[3] = (int16_t)n64_mem_read_u16(p + 34) + ofy;
                u[3] = n64_mem_read_u8(p + 36);
                v[3] = n64_mem_read_u8(p + 37);
                draw_poly_ft(4, x, y, u, v, tpage, clut, r0, g0, b0, code);
            } else {
                draw_poly_ft(3, x, y, u, v, tpage, clut, r0, g0, b0, code);
            }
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

        uint8_t kind = code & 0xFD;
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
        } else {
            static int s_sprt_diag_count = 0;
            if (s_sprt_diag_count < 25) {
                s_sprt_diag_count++;
                int page_x = (s_cur_drawenv.tpage & 0x0F) * 64;
                int page_y = ((s_cur_drawenv.tpage >> 4) & 1) * 256;
                int clut_x = (clut & 0x3F) * 16;
                int clut_y = (clut >> 6) & 0x1FF;
                uint16_t c0 = s_vram[clut_y * 1024 + (clut_x & 1023)];
                uint16_t c1 = s_vram[clut_y * 1024 + ((clut_x + 1) & 1023)];
                uint16_t c2 = s_vram[clut_y * 1024 + ((clut_x + 2) & 1023)];
                uint16_t c3 = s_vram[clut_y * 1024 + ((clut_x + 3) & 1023)];
                uint16_t t0 = s_vram[((page_y + v0) & 511) * 1024 + ((page_x + (u0 >> 2)) & 1023)];
                uint16_t t1 = s_vram[((page_y + v0) & 511) * 1024 + ((page_x + (u0 >> 2) + 1) & 1023)];
                HLOG("[DIAG SPRT #%d] frame=%lu buf=%d pos=(%d,%d) sz=(%d,%d) uv=(%d,%d) tpage=0x%04X(fmt=%d,xy=[%d,%d]) clut=0x%04X(xy=[%d,%d]) c=[0x%04X,0x%04X,0x%04X,0x%04X] t=[0x%04X,0x%04X] rgb=(%u,%u,%u) code=0x%02X\n",
                       s_sprt_diag_count, (unsigned long)s_frame_counter, s_draw_buf_idx,
                       x0, y0, w, h, u0, v0,
                       s_cur_drawenv.tpage, (s_cur_drawenv.tpage >> 7) & 3, page_x, page_y,
                       clut, clut_x, clut_y, c0, c1, c2, c3, t0, t1, r0, g0, b0, code);
            }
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
        apply_scissor_and_bg();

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
    uint32_t env_ptr = cpu->gpr[4];
    uint32_t rect_ptr = cpu->gpr[5];
    if (env_ptr && rect_ptr) {
        uint16_t x = n64_mem_read_u16(rect_ptr + 0);
        uint16_t y = n64_mem_read_u16(rect_ptr + 2);
        uint16_t w = n64_mem_read_u16(rect_ptr + 4);
        uint16_t h = n64_mem_read_u16(rect_ptr + 6);
        n64_mem_write_u16(env_ptr + 0x00, x);
        n64_mem_write_u16(env_ptr + 0x02, y);
        n64_mem_write_u16(env_ptr + 0x04, w);
        n64_mem_write_u16(env_ptr + 0x06, h);
        HLOG("[PSYQ] SetDrawArea(0x%08lX, rect=[%d,%d,%d,%d])\n",
               (unsigned long)env_ptr, x, y, w, h);
    }
    cpu->gpr[2] = env_ptr;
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

        for (int y = 0; y < rh; y++) {
            int vy = (ry + y) & 511;
            for (int x = 0; x < rw; x++) {
                int vx = (rx + x) & 1023;
                uint16_t pix = n64_mem_read_u16(p_data + (y * rw + x) * 2);
                s_vram[vy * 1024 + vx] = pix;
            }
        }
        tex_cache_invalidate_rect(rx, ry, rw, rh);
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

        for (int y = 0; y < rh; y++) {
            int vy = (ry + y) & 511;
            for (int x = 0; x < rw; x++) {
                int vx = (rx + x) & 1023;
                uint16_t pix = s_vram[vy * 1024 + vx];
                n64_mem_write_u16(p_data + (y * rw + x) * 2, pix);
            }
        }
    }
    cpu->gpr[2] = 0;
}

void herc_MoveImage(CPUState* cpu) {
    uint32_t rect_ptr = cpu->gpr[4];
    int16_t dst_x = (int16_t)cpu->gpr[5];
    int16_t dst_y = (int16_t)cpu->gpr[6];

    if (rect_ptr) {
        int16_t rx = (int16_t)n64_mem_read_u16(rect_ptr + 0);
        int16_t ry = (int16_t)n64_mem_read_u16(rect_ptr + 2);
        int16_t rw = (int16_t)n64_mem_read_u16(rect_ptr + 4);
        int16_t rh = (int16_t)n64_mem_read_u16(rect_ptr + 6);

        HLOG("[PSYQ] MoveImage(from=[%d,%d,%d,%d] to=[%d,%d])\n", rx, ry, rw, rh, dst_x, dst_y);

        if (dst_y < ry || (dst_y == ry && dst_x <= rx)) {
            for (int y = 0; y < rh; y++) {
                int sy = (ry + y) & 511;
                int dy = (dst_y + y) & 511;
                for (int x = 0; x < rw; x++) {
                    int sx = (rx + x) & 1023;
                    int dx = (dst_x + x) & 1023;
                    s_vram[dy * 1024 + dx] = s_vram[sy * 1024 + sx];
                }
            }
        } else {
            for (int y = rh - 1; y >= 0; y--) {
                int sy = (ry + y) & 511;
                int dy = (dst_y + y) & 511;
                for (int x = rw - 1; x >= 0; x--) {
                    int sx = (rx + x) & 1023;
                    int dx = (dst_x + x) & 1023;
                    s_vram[dy * 1024 + dx] = s_vram[sy * 1024 + sx];
                }
            }
        }
        tex_cache_invalidate_rect(rx, ry, rw, rh);
        tex_cache_invalidate_rect(dst_x, dst_y, rw, rh);
    }
    cpu->gpr[2] = 0;
}

static void do_clear_image(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r, uint8_t g, uint8_t b) {
    uint16_t c15 = ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3);
    for (int j = 0; j < h; j++) {
        int vy = (y + j) & 511;
        for (int i = 0; i < w; i++) {
            int vx = (x + i) & 1023;
            s_vram[vy * 1024 + vx] = c15;
        }
    }
    tex_cache_invalidate_rect(x, y, w, h);

    init_framebuffers_if_needed();
    /* RDP fill rectangle for Buffer 0 (y in 0..255) */
    if (y < 256 && (y + h) > 0 && x < FB_WIDTH && (x + w) > 0) {
        int bx0 = x < 0 ? 0 : x;
        int by0 = y < 0 ? 0 : y;
        int bx1 = (x + w) > FB_WIDTH ? FB_WIDTH : (x + w);
        int by1 = (y + h) > 256 ? 256 : (y + h);
        if (bx1 > bx0 && by1 > by0) {
            if (s_rdpq_attached) { rdpq_detach(); s_rdpq_attached = false; }
            rdpq_attach(&s_ps1_fb[s_log2phys[0]], NULL);
            rdpq_set_scissor(bx0, by0, bx1, by1);
            rdpq_set_mode_fill(RGBA32(r, g, b, 255));
            rdpq_fill_rectangle(bx0, by0, bx1, by1);
            rdpq_detach();
        }
    }
    /* RDP fill rectangle for Buffer 1 (y in 256..511) */
    if ((y + h) > 256 && y < 512 && x < FB_WIDTH && (x + w) > 0) {
        int bx0 = x < 0 ? 0 : x;
        int by0 = (y < 256 ? 256 : y) - 256;
        int bx1 = (x + w) > FB_WIDTH ? FB_WIDTH : (x + w);
        int by1 = ((y + h) > 512 ? 512 : (y + h)) - 256;
        if (bx1 > bx0 && by1 > by0) {
            if (s_rdpq_attached) { rdpq_detach(); s_rdpq_attached = false; }
            rdpq_attach(&s_ps1_fb[s_log2phys[1]], NULL);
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

void herc_DrawOTag(CPUState* cpu) {
    uint32_t p = cpu->gpr[4];
    uint32_t count = 0;
    uint32_t drawn = 0;
    while (p && (p & 0x00FFFFFF) != 0x00FFFFFF && count < 16384) {
        uint32_t p_addr = 0x80000000 | (p & 0x00FFFFFF);
        uint32_t tag = n64_mem_read_u32(p_addr);
        uint32_t len = (tag >> 24) & 0xFF;
        uint32_t next = tag & 0x00FFFFFF;

        if (len > 0) {
            uint8_t code = n64_mem_read_u8(p_addr + 7);
            draw_primitive(p_addr, code, len);
            drawn++;
        }

        p = next;
        count++;
    }
    if (drawn > 0) {
        static int s_otag_diag_count = 0;
        if (s_otag_diag_count < 25) {
            s_otag_diag_count++;
            HLOG("[PSYQ] DrawOTag(0x%08lX): frame=%lu buf=%d traversed %lu nodes, drew %lu primitives\n",
                   (unsigned long)cpu->gpr[4], (unsigned long)s_frame_counter, s_draw_buf_idx,
                   (unsigned long)count, (unsigned long)drawn);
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
        draw_primitive(p_addr, code, len);
    }
    cpu->gpr[2] = 0;
}

void herc_ClearOTag(CPUState* cpu) {
    uint32_t ot = cpu->gpr[4];
    int32_t n = (int32_t)cpu->gpr[5];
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
        for (int i = 0; i < 16; i++) {
            uint16_t col = n64_mem_read_u16(clut_ptr + i * 2);
            s_vram[(y & 511) * 1024 + ((x + i) & 1023)] = col;
        }
        tex_cache_invalidate_rect(x, y, 16, 1);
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
        int non_zero_texels = 0;
        uint16_t sample[4] = {0};
        for (int row = 0; row < h; row++) {
            int vy = (y + row) & 511;
            for (int col = 0; col < rect_w; col++) {
                int vx = (x + col) & 1023;
                uint16_t val = n64_mem_read_u16(pix + (row * rect_w + col) * 2);
                s_vram[vy * 1024 + vx] = val;
                if (val != 0) {
                    if (non_zero_texels < 4) sample[non_zero_texels] = val;
                    non_zero_texels++;
                }
            }
        }
        HLOG("[PSYQ] LoadTPage: loaded %d non-zero texels out of %d. Samples: 0x%04X 0x%04X 0x%04X 0x%04X\n",
               non_zero_texels, rect_w * h, sample[0], sample[1], sample[2], sample[3]);
        tex_cache_invalidate_rect(x, y, rect_w, h);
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
