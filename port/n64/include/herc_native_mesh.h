#ifndef HERC_NATIVE_MESH_H
#define HERC_NATIVE_MESH_H

#include "n64_rt.h"
#include "n64_gte.h"

typedef struct {
    float basis[3][3];
    float translation[3];
    float center_x, center_y, focal;
} ObjectCamera;

void herc_load_object_camera(ObjectCamera *camera);
uint32_t herc_project_object_vertex(const ObjectCamera *camera, int x, int y, int z);
void herc_project_object_origin(CPUState *cpu, bool rebase);
uint32_t herc_project_scene_point(uint32_t address);
/* Fixed-point RTPS replacements (tools/gte-rtps.awk): screen point returned, depth
 * in *depth, both also kept in the screen and depth FIFOs. */
uint32_t herc_gte_rtps_point(uint32_t xy, uint32_t z, uint16_t *depth);
uint32_t herc_gte_rtps_v0(uint16_t *depth);
void herc_gte_rtpt_words(uint32_t xy0, uint32_t z0, uint32_t xy1, uint32_t z1, uint32_t xy2, uint32_t z2);
void herc_gte_rtpt_v(void);
void herc_gte_nclip_fifo(void);
void herc_gte_mvmva_words(uint32_t xy, uint32_t z);
void herc_gte_mvmva_v0(void);
/* The engine3 point loops (800437EC) store the screen FIFO's last entry before their
 * first projection, so they may consume the last point of the previous quad. Leave
 * the FIFO as RTPT + RTPS would: the second, third and fourth points. */
static inline void herc_scene_quad_commit(uint32_t p1, uint32_t p2, uint32_t p3) {
    g_gte.SXY[0] = (int32_t)p1;
    g_gte.SXY[1] = (int32_t)p2;
    g_gte.SXY[2] = (int32_t)p3;
}
#ifdef HERC_SCENE_QUADS_AUDIT
void herc_scene_quad_audit(uint32_t projected, uint32_t legacy);
#endif
#ifdef HERC_GTE_TAINT
void herc_gte_taint_mark(void);
void herc_gte_taint_mark_mask(uint64_t registers);
void herc_gte_taint_clear(uint64_t registers);
#endif

/* Signed double area in screen coordinates. Use modulo 2^32 for the
 * legacy caller's 32-bit result, including out-of-range vertex inputs. */
static inline uint32_t herc_screen_face_area(uint32_t a, uint32_t b, uint32_t c) {
    int ax = (int16_t)a, ay = (int16_t)(a >> 16);
    int bx = (int16_t)b, by = (int16_t)(b >> 16);
    int cx = (int16_t)c, cy = (int16_t)(c >> 16);
    return (uint32_t)(bx - ax) * (uint32_t)(cy - ay)
         - (uint32_t)(by - ay) * (uint32_t)(cx - ax);
}

/* Recover the local vertices when the dispatcher enters a continuation
 * after the triangle's area was already stored in the current stack frame. */
static inline void herc_resume_triangle(CPUState *cpu, uint32_t xy[3]) {
    uint32_t face = n64_mem_read_u32(cpu->gpr[12]);
    uint32_t points = cpu->gpr[11];
    xy[0] = n64_mem_read_u32(points + ((face << 3) & 0x1F8u));
    xy[1] = n64_mem_read_u32(points + ((face >> 3) & 0x1F8u));
    xy[2] = n64_mem_read_u32(points + ((face >> 9) & 0x1F8u));
}

typedef struct {
    int16_t x[4];
    int16_t y[4];
    uint16_t tpage;
    uint16_t clut;
    uint8_t u[4];
    uint8_t v[4];
    uint8_t colors[4][3];
    uint8_t n_verts;
    uint8_t code;
#ifdef HERC_NATIVE_OT_CHECK
    uint32_t guest_addr;
#endif
} HercNativePrim;

bool herc_native_ot_push(uint32_t ot_slot_addr, const HercNativePrim *p);
/* engine1 800459D4: lacos de faces FT4/GT4 em C nativo (src/herc_faceloop.c, tools/engine1-faceloop.awk) */
void herc_face_loops(uint32_t obj, uint32_t vertex_end, uint32_t count, uint32_t mode);
bool herc_native_add_prim(uint32_t ot_slot_addr, uint32_t p_addr);
bool herc_native_sprt_push(uint32_t packet, uint32_t slot, uint32_t color,
                           uint32_t xy, uint32_t uv_clut, uint32_t size);
unsigned herc_native_strip_push(uint32_t packet, uint32_t slot, uint32_t color, uint16_t tile,
                                uint16_t clut, uint16_t page, int x, int y, unsigned width);


static inline void herc_native_mesh_fill_prim_uv_xy(HercNativePrim *prim,
                                                   uint32_t xy0, uint32_t xy1,
                                                   uint32_t xy2, uint32_t xy3,
                                                   uint32_t flags, uint32_t w1,
                                                   uint32_t clut_hi, uint32_t tpl_base) {
    prim->n_verts = 4;
    prim->x[0] = (int16_t)xy0; prim->y[0] = (int16_t)(xy0 >> 16);
    prim->x[1] = (int16_t)xy1; prim->y[1] = (int16_t)(xy1 >> 16);
    prim->x[2] = (int16_t)xy2; prim->y[2] = (int16_t)(xy2 >> 16);
    prim->x[3] = (int16_t)xy3; prim->y[3] = (int16_t)(xy3 >> 16);

    if (flags & 0x80u) {
        uint8_t u = (uint8_t)w1;
        prim->u[0] = u; prim->u[1] = u; prim->u[2] = u; prim->u[3] = u;
        prim->v[0] = 0xFFu; prim->v[1] = 0xFFu; prim->v[2] = 0xFFu; prim->v[3] = 0xFFu;
        prim->clut = (uint16_t)(clut_hi >> 16);
        prim->tpage = 0x009Cu;
    } else {
        uint32_t tpl = tpl_base + (w1 & 0xFFFFu);
        uint32_t t0 = n64_mem_read_u32(tpl) | clut_hi;
        uint32_t t1 = n64_mem_read_u32(tpl + 4);
        uint32_t t2 = n64_mem_read_u32(tpl + 8);
        prim->u[0] = (uint8_t)t0;         prim->v[0] = (uint8_t)(t0 >> 8);
        prim->clut = (uint16_t)(t0 >> 16);
        prim->u[1] = (uint8_t)t1;         prim->v[1] = (uint8_t)(t1 >> 8);
        prim->tpage = (uint16_t)(t1 >> 16);
        prim->u[2] = (uint8_t)t2;         prim->v[2] = (uint8_t)(t2 >> 8);
        prim->u[3] = (uint8_t)(t2 >> 16); prim->v[3] = (uint8_t)(t2 >> 24);
    }
}

static inline bool herc_native_mesh_ft4(uint32_t xy0, uint32_t xy1, uint32_t xy2, uint32_t xy3,
                                        uint32_t flags, uint32_t p, uint32_t rgb_code,
                                        uint32_t face_ptr, uint32_t clut_hi,
                                        uint32_t tpl_base, uint32_t ot_base) {
    uint32_t w1 = n64_mem_read_u32(face_ptr + 4);
    uint32_t ot_slot = ot_base - ((w1 >> 24) << 2);
    uint32_t hdr = rgb_code | ((flags & 0x20u) << 20);

    HercNativePrim prim;
    prim.colors[0][0] = (uint8_t)hdr;
    prim.colors[0][1] = (uint8_t)(hdr >> 8);
    prim.colors[0][2] = (uint8_t)(hdr >> 16);
    prim.code = (uint8_t)(hdr >> 24);
    herc_native_mesh_fill_prim_uv_xy(&prim, xy0, xy1, xy2, xy3, flags, w1, clut_hi, tpl_base);
#ifdef HERC_NATIVE_OT_CHECK
    prim.guest_addr = p;
#else
    (void)p;
#endif
    return herc_native_ot_push(ot_slot, &prim);
}

#ifdef HERC_EMIT_AUDIT
void herc_sprt_audit_compare(void);
void herc_strip_audit_compare(void);
/* auditoria (tools/engine1-prims.awk -v audit=1): as escritas originais ficam; DrawOTag compara a captura com o pacote */
void herc_emit_audit(unsigned producer, uint32_t pkt, uint32_t col, const uint32_t xy[4], const uint16_t uv[4], uint16_t clut, uint16_t tpage);
#endif

/* Emite um POLY_FT4 montado campo a campo pelas funcoes de objeto do engine1 (tools/engine1-prims.awk).
 * Caminho normal: registro na OT nativa, sem escrever o pacote no guest. Se o pool encher, grava o pacote
 * exatamente como o codigo original (tag = cabeca antiga + len 9, slot = pacote). */
static inline void herc_native_ft4_emit(uint32_t pkt, uint32_t slot, uint32_t col,
                                        const uint32_t xy[4], const uint16_t uv[4],
                                        uint16_t clut, uint16_t tpage) {
    HercNativePrim prim;
    prim.n_verts = 4;
    prim.code = (uint8_t)(col >> 24);
    prim.colors[0][0] = (uint8_t)col; prim.colors[0][1] = (uint8_t)(col >> 8); prim.colors[0][2] = (uint8_t)(col >> 16);
    for (int i = 0; i < 4; i++) {
        prim.x[i] = (int16_t)xy[i]; prim.y[i] = (int16_t)(xy[i] >> 16);
        prim.u[i] = (uint8_t)uv[i]; prim.v[i] = (uint8_t)(uv[i] >> 8);
    }
    prim.tpage = tpage; prim.clut = clut;
#ifdef HERC_NATIVE_OT_CHECK
    prim.guest_addr = pkt;
#endif
    if (herc_native_ot_push(slot, &prim)) return;
    n64_mem_write_u32(pkt, n64_mem_read_u32(slot) + 0x09000000u);
    n64_mem_write_u32(pkt + 4, col);
    n64_mem_write_u32(pkt + 8, xy[0]);  n64_mem_write_u16(pkt + 12, uv[0]); n64_mem_write_u16(pkt + 14, clut);
    n64_mem_write_u32(pkt + 16, xy[1]); n64_mem_write_u16(pkt + 20, uv[1]); n64_mem_write_u16(pkt + 22, tpage);
    n64_mem_write_u32(pkt + 24, xy[2]); n64_mem_write_u16(pkt + 28, uv[2]);
    n64_mem_write_u32(pkt + 32, xy[3]); n64_mem_write_u16(pkt + 36, uv[3]);
    n64_mem_write_u32(slot, pkt & 0x00FFFFFFu);
}

static inline bool herc_native_mesh_gt4_coded(uint32_t xy0, uint32_t xy1, uint32_t xy2, uint32_t v3_ptr,
                                              uint32_t flags, uint32_t v0_ptr, uint32_t p,
                                              uint32_t v1_ptr, uint32_t v2_ptr, uint32_t face_ptr,
                                              uint32_t clut_hi, uint32_t tpl_base, uint32_t ot_base,
                                              bool keep_color_code);

/* engine1 800459D4: the code byte keeps the bits of the first vertex color word. */
static inline bool herc_native_mesh_gt4(uint32_t xy0, uint32_t xy1, uint32_t xy2, uint32_t v3_ptr,
                                        uint32_t flags, uint32_t v0_ptr, uint32_t p,
                                        uint32_t v1_ptr, uint32_t v2_ptr, uint32_t face_ptr,
                                        uint32_t clut_hi, uint32_t tpl_base, uint32_t ot_base) {
    return herc_native_mesh_gt4_coded(xy0, xy1, xy2, v3_ptr, flags, v0_ptr, p, v1_ptr, v2_ptr, face_ptr,
                                      clut_hi, tpl_base, ot_base, true);
}

/* engine3 80042730: the code byte is written as 0x3C, or 0x3E when semi-transparent. */
static inline bool herc_native_mesh_gt4_plain(uint32_t xy0, uint32_t xy1, uint32_t xy2, uint32_t v3_ptr,
                                              uint32_t flags, uint32_t v0_ptr, uint32_t p,
                                              uint32_t v1_ptr, uint32_t v2_ptr, uint32_t face_ptr,
                                              uint32_t clut_hi, uint32_t tpl_base, uint32_t ot_base) {
    return herc_native_mesh_gt4_coded(xy0, xy1, xy2, v3_ptr, flags, v0_ptr, p, v1_ptr, v2_ptr, face_ptr,
                                      clut_hi, tpl_base, ot_base, false);
}

static inline bool herc_native_mesh_gt4_coded(uint32_t xy0, uint32_t xy1, uint32_t xy2, uint32_t v3_ptr,
                                              uint32_t flags, uint32_t v0_ptr, uint32_t p,
                                              uint32_t v1_ptr, uint32_t v2_ptr, uint32_t face_ptr,
                                              uint32_t clut_hi, uint32_t tpl_base, uint32_t ot_base,
                                              bool keep_color_code) {
    uint32_t xy3 = n64_mem_read_u32(v3_ptr);
    uint32_t c0 = n64_mem_read_u32(v0_ptr + 4);
    uint32_t c1 = n64_mem_read_u32(v1_ptr + 4);
    uint32_t c2 = n64_mem_read_u32(v2_ptr + 4);
    uint32_t c3 = n64_mem_read_u32(v3_ptr + 4);
    uint32_t w1 = n64_mem_read_u32(face_ptr + 4);
    uint32_t ot_slot = ot_base - ((w1 >> 24) << 2);

    HercNativePrim prim;
    prim.code = (uint8_t)((keep_color_code ? (c0 >> 24) : 0u) | 0x3Cu | ((flags & 0x20u) >> 4));
    prim.colors[0][0] = (uint8_t)c0; prim.colors[0][1] = (uint8_t)(c0 >> 8); prim.colors[0][2] = (uint8_t)(c0 >> 16);
    prim.colors[1][0] = (uint8_t)c1; prim.colors[1][1] = (uint8_t)(c1 >> 8); prim.colors[1][2] = (uint8_t)(c1 >> 16);
    prim.colors[2][0] = (uint8_t)c2; prim.colors[2][1] = (uint8_t)(c2 >> 8); prim.colors[2][2] = (uint8_t)(c2 >> 16);
    prim.colors[3][0] = (uint8_t)c3; prim.colors[3][1] = (uint8_t)(c3 >> 8); prim.colors[3][2] = (uint8_t)(c3 >> 16);
    herc_native_mesh_fill_prim_uv_xy(&prim, xy0, xy1, xy2, xy3, flags, w1, clut_hi, tpl_base);
#ifdef HERC_NATIVE_OT_CHECK
    prim.guest_addr = p;
#else
    (void)p;
#endif
    return herc_native_ot_push(ot_slot, &prim);
}

#endif
