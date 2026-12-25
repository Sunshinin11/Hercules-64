#include "herc_native_mesh.h"
#include "n64_gte.h"

static inline int floor_int(float value) {
    int result;
    float scratch;
    __asm__("floor.w.s %1, %2\n\tmfc1 %0, %1"
            : "=r"(result), "=&f"(scratch) : "f"(value));
    return result;
}

static uint32_t project_view_point(const ObjectCamera *camera, float view_x, float view_y, float view_z) {
    float scale = view_z > camera->focal * 0.5f ? camera->focal / view_z : 2.0f;
    float screen_x = camera->center_x + view_x * scale;
    float screen_y = camera->center_y + view_y * scale;
    int sx = screen_x < -1024 ? -1024 : screen_x > 1023 ? 1023 : floor_int(screen_x);
    int sy = screen_y < -1024 ? -1024 : screen_y > 1023 ? 1023 : floor_int(screen_y);
    return ((uint32_t)(uint16_t)sy << 16) | (uint16_t)sx;
}

uint32_t herc_project_object_vertex(const ObjectCamera *camera, int x, int y, int z) {
    const float *horizontal = camera->basis[0];
    const float *vertical = camera->basis[1];
    const float *depth = camera->basis[2];
    float view_x = floor_int(horizontal[0] * x + horizontal[1] * y + horizontal[2] * z) + camera->translation[0];
    float view_y = floor_int(vertical[0] * x + vertical[1] * y + vertical[2] * z) + camera->translation[1];
    float view_z = floor_int(depth[0] * x + depth[1] * y + depth[2] * z) + camera->translation[2];
    return project_view_point(camera, view_x, view_y, view_z);
}

void herc_load_object_camera(ObjectCamera *camera) {
    for (unsigned i = 0; i < 3; ++i) {
        camera->translation[i] = (float)g_gte.TR[i];
        for (unsigned j = 0; j < 3; ++j)
            camera->basis[i][j] = g_gte.RT[i][j] * (1.f / 4096.f);
    }
    camera->center_x = g_gte.OFX * (1.f / 65536.f);
    camera->center_y = g_gte.OFY * (1.f / 65536.f);
    camera->focal = g_gte.H;
}

/* The engine1 scene builder still stores its camera in GTE control registers
 * and reads projected points from the scratchpad. Keep those two interfaces
 * while projecting this mesh on the VR4300. */
void herc_native_80046318(CPUState *cpu) {
    ObjectCamera camera;
    herc_load_object_camera(&camera);

    uint32_t source = cpu->gpr[4];
    uint32_t count = cpu->gpr[6];
    const bool mirror = n64_mem_read_u8(cpu->gpr[5] + 36) != 0;
    uint32_t point = 0x1F800040u;
    uint32_t packed = n64_mem_read_u32(source);
    source += 4;
    int z = 0;

    for (uint32_t i = 0; i < count; ++i, point += 8) {
        int x = (int8_t)packed;
        int y = (int16_t)(packed >> 8);
        z = (int8_t)(packed >> 24);
        if (!mirror)
            x = 64 - x;
        uint32_t xy = herc_project_object_vertex(&camera, x, y, z);
        packed = n64_mem_read_u32(source);
        source += 4;
        g_n64_scratchpad[(point & 0x3FCu) / 4] = xy;
        g_n64_scratchpad[((point + 4) & 0x3FCu) / 4] = 0;
    }

    cpu->gpr[2] = (uint32_t)z;
    cpu->gpr[3] = packed;
    cpu->gpr[4] = source;
    cpu->gpr[5] = point + 4;
    cpu->gpr[6] = 0;
    cpu->gpr[7] = point;
    if (!mirror)
        cpu->gpr[8] = 64;
    cpu->pc = cpu->gpr[31];
}

/* The offset-mesh variant leaves the translated Z in the auxiliary halfword.
 * Keep the upper halfword in the scene builder's scratch slot. */
void herc_native_800463F8(CPUState *cpu) {
    ObjectCamera camera;
    herc_load_object_camera(&camera);

    uint32_t source = cpu->gpr[4];
    uint32_t count = cpu->gpr[6];
    uint32_t object = cpu->gpr[5];
    const bool mirror = n64_mem_read_u8(object + 36) != 0;
    uint32_t offset_x = n64_mem_read_u32(object + 72) + (mirror ? 0 : 64);
    uint32_t offset_y = n64_mem_read_u32(object + 76);
    uint32_t offset_z = n64_mem_read_u32(object + 56);
    uint32_t point = 0x1F800040u;
    uint32_t packed = n64_mem_read_u32(source);
    source += 4;
    uint32_t z = 0;

    for (uint32_t i = 0; i < count; ++i, point += 8) {
        int x = (int8_t)packed;
        int16_t translated_x = (int16_t)(offset_x + (mirror ? x : -x));
        int16_t translated_y = (int16_t)(offset_y + (int16_t)(packed >> 8));
        z = offset_z + (int8_t)(packed >> 24);
        uint32_t xy = herc_project_object_vertex(&camera, translated_x, translated_y, (int16_t)z);
        packed = n64_mem_read_u32(source);
        source += 4;
        g_n64_scratchpad[(point & 0x3FCu) / 4] = xy;
        uint32_t *aux = &g_n64_scratchpad[((point + 4) & 0x3FCu) / 4];
        *aux = (*aux & 0xFFFF0000u) | (uint16_t)z;
    }

    cpu->gpr[2] = z;
    cpu->gpr[3] = packed;
    cpu->gpr[4] = source;
    cpu->gpr[5] = point + 4;
    cpu->gpr[6] = 0;
    cpu->gpr[7] = point;
    cpu->gpr[8] = offset_x;
    cpu->gpr[9] = offset_z;
    cpu->gpr[10] = offset_y;
    cpu->pc = cpu->gpr[31];
}

static int16_t clamp_view_component(int32_t value) {
    if (value < INT16_MIN)
        return INT16_MIN;
    if (value > INT16_MAX)
        return INT16_MAX;
    return (int16_t)value;
}

/* Object visibility also passes the view-space origin to the mesh builder.
 * Calculate it at full fixed-point precision before narrowing the result. */
static inline uint32_t project_object_origin_vals(int x, int y, int z, bool rebase, int16_t out_view[3]) {
    int32_t view[3];
    for (unsigned i = 0; i < 3; ++i) {
        const int16_t *row = g_gte.RT[i];
        int64_t dot = (int64_t)row[0] * x + (int64_t)row[1] * y + (int64_t)row[2] * z;
        view[i] = (int32_t)((dot >> 12) + g_gte.TR[i]);
    }

    int16_t view_x = clamp_view_component(view[0]);
    int16_t view_y = clamp_view_component(view[1]);
    int16_t view_z = clamp_view_component(view[2]);
    ObjectCamera camera = {
        .center_x = g_gte.OFX * (1.f / 65536.f),
        .center_y = g_gte.OFY * (1.f / 65536.f),
        .focal = g_gte.H,
    };
    float projection_z = view[2] > UINT16_MAX ? UINT16_MAX : view[2];
    uint32_t screen = project_view_point(&camera, view_x, view_y, projection_z);

    if (rebase) {
        /* The following legacy consumers still get their translation here. */
        for (unsigned i = 0; i < 3; ++i)
            g_gte.TR[i] = view[i];
    }
    out_view[0] = view_x;
    out_view[1] = view_y;
    out_view[2] = view_z;
    return screen;
}

void herc_project_object_origin(CPUState *cpu, bool rebase) {
    uint32_t xy = n64_mem_read_u32(cpu->gpr[18]);
    int x = (int16_t)xy;
    int y = (int16_t)(xy >> 16);
    int z = (int16_t)n64_mem_read_u16(cpu->gpr[18] + 4);
    int16_t view[3];
    uint32_t screen = project_object_origin_vals(x, y, z, rebase, view);
    n64_mem_write_u32(cpu->gpr[18], screen);
    cpu->gpr[12] = (int32_t)view[0];
    cpu->gpr[13] = (int32_t)view[1];
    cpu->gpr[14] = (int32_t)view[2];
}

#ifndef HERC_NO_NATIVE_CULL
static inline int32_t mul_shr12(int32_t a, int32_t b) {
    return (int32_t)((uint32_t)a * (uint32_t)b) >> 12;
}

static inline void trig_sincos(int16_t ang, int32_t *s_out, int32_t *c_out) {
    uint32_t idx;
    int32_t neg = 0;
    if (ang >= 0) {
        idx = (uint32_t)ang & 0x0FFFu;
    } else {
        idx = (uint32_t)(-(int32_t)ang) & 0x0FFFu;
        neg = 1;
    }
    uint32_t w = n64_mem_read_u32(0x8002AEE0u + (idx << 2));
    int32_t s = (int32_t)(int16_t)w;
    *s_out = neg ? -s : s;
    *c_out = (int32_t)w >> 16;
}

/* Exact transcription of engine1 80068EC0 (RotMatrixZYX). */
static inline void rot_matrix_zyx_native(int16_t rx, int16_t ry, int16_t rz, int16_t m[9]) {
    int32_t sx, cx, sy, cy, sz, cz;
    trig_sincos(rx, &sx, &cx);
    trig_sincos(ry, &sy, &cy);
    trig_sincos(rz, &sz, &cz);

    m[5] = (int16_t)(-sx);
    m[2] = (int16_t)mul_shr12(sy, cx);
    m[8] = (int16_t)mul_shr12(cy, cx);
    m[3] = (int16_t)mul_shr12(sz, cx);
    m[4] = (int16_t)mul_shr12(cz, cx);

    int32_t sysx = mul_shr12(sy, sx);
    m[0] = (int16_t)(mul_shr12(cy, cz) + mul_shr12(sysx, sz));
    m[1] = (int16_t)(-mul_shr12(cy, sz) + mul_shr12(sysx, cz));

    int32_t cysx = mul_shr12(cy, sx);
    m[7] = (int16_t)(mul_shr12(sy, sz) + mul_shr12(cysx, cz));
    m[6] = (int16_t)(-mul_shr12(sy, cz) + mul_shr12(cysx, sz));
}

/* Exact transcription of engine1 80068AD0 (ScaleMatrix). */
static inline void scale_matrix_native(int16_t m[9], uint32_t scale_addr) {
    int32_t sx = (int32_t)n64_mem_read_u32(scale_addr);
    int32_t sy = (int32_t)n64_mem_read_u32(scale_addr + 4u);
    int32_t sz = (int32_t)n64_mem_read_u32(scale_addr + 8u);

    int32_t m0 = mul_shr12(m[0], sx);
    int32_t m1 = mul_shr12(m[1], sy);
    int32_t m2 = mul_shr12(m[2], sz);
    int32_t m3 = mul_shr12(m[3], sx);
    int32_t m4 = mul_shr12(m[4], sy);
    int32_t m5 = mul_shr12(m[5], sz);
    int32_t m6 = mul_shr12(m[6], sx);
    int32_t m7 = mul_shr12(m[7], sy);
    int32_t m8 = mul_shr12(m[8], sz);

    g_n64_scratchpad[0] = ((uint32_t)m1 << 16) | ((uint32_t)m0 & 0xFFFFu);
    g_n64_scratchpad[1] = ((uint32_t)m3 << 16) | ((uint32_t)m2 & 0xFFFFu);
    g_n64_scratchpad[2] = ((uint32_t)m5 << 16) | ((uint32_t)m4 & 0xFFFFu);
    g_n64_scratchpad[3] = ((uint32_t)m7 << 16) | ((uint32_t)m6 & 0xFFFFu);
    g_n64_scratchpad[4] = (uint32_t)m8;

    m[0] = (int16_t)m0; m[1] = (int16_t)m1; m[2] = (int16_t)m2;
    m[3] = (int16_t)m3; m[4] = (int16_t)m4; m[5] = (int16_t)m5;
    m[6] = (int16_t)m6; m[7] = (int16_t)m7; m[8] = (int16_t)m8;
}

/* Native C object culling (engine1 80045FA4), including inline 80068EC0
 * (RotMatrixZYX) and 80068AD0 (ScaleMatrix). -DHERC_NO_NATIVE_CULL reverts. */
void herc_native_80045FA4(CPUState *cpu) {
    if (__builtin_expect(cpu->pc != 0u && cpu->pc != 0x80045FA4u, 0)) {
        n64_trap_bad_pc(cpu->pc);
        return;
    }

    uint32_t obj = cpu->gpr[4];
    uint32_t r3 = n64_mem_read_u16(obj + 42u);
    uint32_t r2 = n64_mem_read_u32(obj + 64u);
    uint32_t mesh = n64_mem_read_u32(obj + 8u);
    uint32_t r17;

    if (r3 != r2) {
        uint32_t r6 = n64_mem_read_u32(obj + 100u);
        n64_mem_write_u32(obj + 64u, r3);

        int32_t dx = (int32_t)(n64_mem_read_u32(mesh) - n64_mem_read_u32(obj + 84u)) >> 6;
        int32_t sa = (int16_t)n64_mem_read_u16(0x80030000u + (((r6 - 1024u) & 0x0FFFu) << 2) - 20766u);
        int32_t ca = (int16_t)n64_mem_read_u16(0x80030000u + ((r6 & 0x0FFFu) << 2) - 20766u);
        int32_t dz = (int32_t)(n64_mem_read_u32(mesh + 4u) - n64_mem_read_u32(obj + 92u)) >> 6;

        int32_t p_sdx = (int32_t)((uint32_t)sa * (uint32_t)dx);
        int32_t p_cdx = (int32_t)((uint32_t)ca * (uint32_t)dx);
        int32_t p_nsdz = (int32_t)((uint32_t)(-sa) * (uint32_t)dz);
        int32_t p_cdz = (int32_t)((uint32_t)ca * (uint32_t)dz);

        g_n64_scratchpad[20 / 4] = (uint32_t)(((int32_t)((uint32_t)p_cdx + (uint32_t)p_nsdz) >> 18) << 1);
        g_n64_scratchpad[28 / 4] = (uint32_t)((((int32_t)((uint32_t)p_sdx + (uint32_t)p_cdz) >> 18)
                                               + (int32_t)n64_mem_read_u32(obj + 60u)) << 1);

        uint32_t r6_b = n64_mem_read_u32(obj + 100u);
        uint32_t r2_ang = n64_mem_read_u32(mesh + 8u);
        uint32_t r4_rx = n64_mem_read_u32(obj + 96u);
        uint32_t g_flag = n64_mem_read_u32(0x80073B8Cu);
        r17 = 0u - ((r2_ang & 0x0FFFu) + r6_b);
        int16_t ry = (int16_t)(((g_flag | r17) == 0u) ? r17 : (r17 - 1u));

        int16_t m[9];
        rot_matrix_zyx_native((int16_t)r4_rx, ry, 0, m);
        scale_matrix_native(m, 0x80069CE0u);

        g_gte.RT[0][0] = m[0]; g_gte.RT[0][1] = m[1]; g_gte.RT[0][2] = m[2];
        g_gte.RT[1][0] = m[3]; g_gte.RT[1][1] = m[4]; g_gte.RT[1][2] = m[5];
        g_gte.RT[2][0] = m[6]; g_gte.RT[2][1] = m[7]; g_gte.RT[2][2] = m[8];
        n64_mem_write_u32(obj + 68u, r17);
    } else {
        r17 = n64_mem_read_u32(obj + 68u);
    }

    g_gte.TR[0] = (int32_t)g_n64_scratchpad[5];
    g_gte.TR[1] = (int32_t)g_n64_scratchpad[6];
    g_gte.TR[2] = (int32_t)g_n64_scratchpad[7];

    uint32_t r5 = n64_mem_read_u16(mesh + 14u) & 0x3FFFu;
    uint32_t r4 = (n64_mem_read_u32(obj + 28u) << 6) - n64_mem_read_u32(obj + 88u);
    uint32_t r5_x = (n64_mem_read_u32(obj + 24u) - r5) << 6;
    uint32_t cond = n64_mem_read_u32(0x80073B8Cu) | r17;
    int16_t vz = (int16_t)n64_mem_read_u32(obj + 56u);
    int16_t view[3];

    if (cond == 0u) {
        g_n64_scratchpad[0x44 / 4] = (g_n64_scratchpad[0x44 / 4] & 0xFFFF0000u) | (uint16_t)vz;
        uint32_t screen = project_object_origin_vals((int16_t)r5_x, (int16_t)r4, vz, true, view);
        g_n64_scratchpad[0x40 / 4] = screen;
        if ((screen >> 16) >= 257u)
            n64_mem_write_u8(obj + 22u, 1u);
        if ((screen & 0xFFFFu) >= 321u)
            n64_mem_write_u8(obj + 23u, 1u);
        n64_mem_write_u16(obj + 12u, (uint16_t)view[0]);
        n64_mem_write_u16(obj + 14u, (uint16_t)view[1]);
        n64_mem_write_u16(obj + 16u, (uint16_t)view[2]);
        cpu->gpr[12] = (uint32_t)(int32_t)view[0];
        cpu->gpr[13] = (uint32_t)(int32_t)view[1];
        cpu->gpr[14] = (uint32_t)(int32_t)view[2];
        int32_t depth = view[2];
        if (depth < 192) {
            cpu->gpr[2] = 0xFFFFFFFFu;
        } else {
            n64_mem_write_u16(obj + 16u, (uint16_t)(depth >> 2));
            cpu->gpr[2] = 0u;
        }
    } else {
        g_n64_scratchpad[0x44 / 4] = (g_n64_scratchpad[0x44 / 4] & 0xFFFF0000u) | (uint16_t)vz;
        uint32_t screen = project_object_origin_vals((int16_t)(r5_x + 32u), (int16_t)r4, vz, false, view);
        g_n64_scratchpad[0x40 / 4] = screen;
        int16_t sx = (int16_t)(screen & 0xFFFFu);
        if (n64_mem_read_u8(obj + 41u) != 0u) {
            if (sx < 0)
                n64_mem_write_u8(obj + 23u, 1u);
        } else {
            if (sx >= 321)
                n64_mem_write_u8(obj + 23u, 1u);
        }
        n64_mem_write_u16(obj + 12u, (uint16_t)view[0]);
        n64_mem_write_u16(obj + 14u, (uint16_t)view[1]);
        n64_mem_write_u16(obj + 16u, (uint16_t)view[2]);
        cpu->gpr[12] = (uint32_t)(int32_t)view[0];
        cpu->gpr[13] = (uint32_t)(int32_t)view[1];
        cpu->gpr[14] = (uint32_t)(int32_t)view[2];
        int32_t depth = view[2];
        if (depth < 256) {
            cpu->gpr[2] = 0xFFFFFFFFu;
        } else {
            n64_mem_write_u16(obj + 16u, (uint16_t)(depth >> 2));
            n64_mem_write_u32(obj + 72u, r5_x);
            n64_mem_write_u32(obj + 76u, r4);
            cpu->gpr[2] = 1u;
        }
    }
    cpu->pc = cpu->gpr[31];
}
#endif

static int32_t clamp_coordinate(int32_t value, int32_t minimum, int32_t maximum) {
    return value < minimum ? minimum : value > maximum ? maximum : value;
}

/* Fixed-point perspective projection with the camera kept in the GTE control
 * registers (rotation, translation, screen offset and focal distance). It gives the
 * same screen coordinates and depth as the previous path, including the saturated
 * cases. */
static inline uint32_t project_view(int32_t vx, int32_t vy, int32_t vz, uint16_t *depth_out, int32_t view[3]) {
    const int32_t vertex[3] = {vx, vy, vz};
    for (unsigned axis = 0; axis < 3; ++axis) {
        const int16_t *row = g_gte.RT[axis];
        int64_t transformed = (int64_t)g_gte.TR[axis] * 4096;
        transformed += (int64_t)row[0] * vertex[0]
                     + (int64_t)row[1] * vertex[1]
                     + (int64_t)row[2] * vertex[2];
        view[axis] = transformed >> 12;
    }
    uint16_t depth = clamp_coordinate(view[2], 0, UINT16_MAX);
    int32_t scale = herc_perspective_scale(g_gte.H, depth);
    int64_t x = g_gte.OFX + (int64_t)scale * clamp_coordinate(view[0], INT16_MIN, INT16_MAX);
    int64_t y = g_gte.OFY + (int64_t)scale * clamp_coordinate(view[1], INT16_MIN, INT16_MAX);
    uint16_t sx = clamp_coordinate(x >> 16, -1024, 1023);
    uint16_t sy = clamp_coordinate(y >> 16, -1024, 1023);
    *depth_out = depth;
    return ((uint32_t)sy << 16) | sx;
}

static inline uint32_t project_exact(int32_t vx, int32_t vy, int32_t vz, uint16_t *depth_out) {
    int32_t view[3];
    return project_view(vx, vy, vz, depth_out, view);
}

uint32_t herc_project_scene_point(uint32_t address) {
    uint32_t xy = n64_mem_read_u32(address);
    uint16_t depth;
    return project_exact((int16_t)xy, (int16_t)(xy >> 16), (int16_t)n64_mem_read_u16(address + 4), &depth);
}

/* ---- Point projections shared by the title, engine1 and engine3 ----
 * The point loops that follow these functions read the last screen coordinates and
 * depths again before projecting, so the screen and depth FIFOs keep the values
 * the projection would leave there. */
static inline void push_point(uint32_t xy, uint16_t depth) {
    g_gte.SXY[0] = g_gte.SXY[1];
    g_gte.SXY[1] = g_gte.SXY[2];
    g_gte.SXY[2] = (int32_t)xy;
    g_gte.SZ[0] = g_gte.SZ[1];
    g_gte.SZ[1] = g_gte.SZ[2];
    g_gte.SZ[2] = g_gte.SZ[3];
    g_gte.SZ[3] = depth;
}

#ifdef HERC_NATIVE_GTE_AUDIT
/* Runs the previous projection on the same vertex and compares the results. The
 * previous path also updates the projection state, so nothing is pushed here. */
static uint32_t point(int32_t x, int32_t y, int32_t z, uint16_t *depth) {
    static unsigned compared, different;
    uint32_t xy = project_exact(x, y, z, depth);
    n64_gte_write_data(0, ((uint32_t)(uint16_t)y << 16) | (uint16_t)x);
    n64_gte_write_data(1, (uint32_t)(uint16_t)z);
    n64_gte_rtps();
    uint32_t legacy_xy = n64_gte_read_data(14), legacy_z = n64_gte_read_data(19);
    different += xy != legacy_xy || *depth != legacy_z;
    if ((++compared & 1023) == 1)
        debugf("[GTE_NATIVE] pontos=%u divergentes=%u\n", compared, different);
    return xy;
}
#else
static inline uint32_t point(int32_t x, int32_t y, int32_t z, uint16_t *depth) {
    int32_t view[3];
    uint32_t xy = project_view(x, y, z, depth, view);
    push_point(xy, *depth);
    /* Callers such as engine3 8003A4D8 read the camera-space point after projecting. */
    g_gte.MAC1 = view[0];
    g_gte.MAC2 = view[1];
    g_gte.MAC3 = view[2];
    g_gte.IR1 = (int16_t)clamp_coordinate(view[0], INT16_MIN, INT16_MAX);
    g_gte.IR2 = (int16_t)clamp_coordinate(view[1], INT16_MIN, INT16_MAX);
    g_gte.IR3 = (int16_t)clamp_coordinate(view[2], INT16_MIN, INT16_MAX);
#ifdef HERC_GTE_TAINT
    herc_gte_taint_clear((7ull << 12) | (0xFull << 16) | (7ull << 25) | (7ull << 9));
#endif
    return xy;
}
#endif

/* Single projections left inside recompiled functions (tools/gte-rtps.awk). */
/* MAC0/IR0 (depth cue) and FLAG are not produced; the FIFOs, MAC1-3 and IR1-3 are. */
#define TAINT_RESULTS_NO_FIFO ((1ull << 32) | (1ull << 24) | (1ull << 8))
/* Later operations without their own loads reuse the vertex registers, so the
 * folded loads still leave the vertex there. */
static inline void set_vertex(int16_t *v, uint32_t xy, uint32_t z) {
    v[0] = (int16_t)xy;
    v[1] = (int16_t)(xy >> 16);
    v[2] = (int16_t)z;
#ifdef HERC_GTE_TAINT
    herc_gte_taint_clear(0x3Full);
#endif
}

uint32_t herc_gte_rtps_point(uint32_t xy, uint32_t z, uint16_t *depth) {
    uint32_t screen = point((int16_t)xy, (int16_t)(xy >> 16), (int16_t)z, depth);
    set_vertex(g_gte.V0, xy, z);
#ifdef HERC_GTE_TAINT
    herc_gte_taint_mark_mask(TAINT_RESULTS_NO_FIFO);
#endif
    return screen;
}

uint32_t herc_gte_rtps_v0(uint16_t *depth) {
    uint32_t screen = point(g_gte.V0[0], g_gte.V0[1], g_gte.V0[2], depth);
#ifdef HERC_GTE_TAINT
    herc_gte_taint_mark_mask(TAINT_RESULTS_NO_FIFO);
#endif
    return screen;
}

void herc_gte_rtpt_words(uint32_t xy0, uint32_t z0, uint32_t xy1, uint32_t z1, uint32_t xy2, uint32_t z2) {
    uint16_t depth;
    point((int16_t)xy0, (int16_t)(xy0 >> 16), (int16_t)z0, &depth);
    point((int16_t)xy1, (int16_t)(xy1 >> 16), (int16_t)z1, &depth);
    point((int16_t)xy2, (int16_t)(xy2 >> 16), (int16_t)z2, &depth);
    set_vertex(g_gte.V0, xy0, z0);
    set_vertex(g_gte.V1, xy1, z1);
    set_vertex(g_gte.V2, xy2, z2);
#ifdef HERC_GTE_TAINT
    herc_gte_taint_mark_mask(TAINT_RESULTS_NO_FIFO);
#endif
}

void herc_gte_rtpt_v(void) {
    uint16_t depth;
    point(g_gte.V0[0], g_gte.V0[1], g_gte.V0[2], &depth);
    point(g_gte.V1[0], g_gte.V1[1], g_gte.V1[2], &depth);
    point(g_gte.V2[0], g_gte.V2[1], g_gte.V2[2], &depth);
#ifdef HERC_GTE_TAINT
    herc_gte_taint_mark_mask(TAINT_RESULTS_NO_FIFO);
#endif
}

/* Area of the three screen points (MAC0), as the face tests read it. */
void herc_gte_nclip_fifo(void) {
    int32_t area = (int32_t)herc_screen_face_area((uint32_t)g_gte.SXY[0], (uint32_t)g_gte.SXY[1], (uint32_t)g_gte.SXY[2]);
#ifdef HERC_NATIVE_GTE_AUDIT
    n64_gte_nclip();
    static unsigned compared, different;
    different += g_gte.MAC0 != area;
    if ((++compared & 1023) == 1)
        debugf("[GTE_NATIVE] areas=%u divergentes=%u\n", compared, different);
#endif
    g_gte.MAC0 = area;
#ifdef HERC_GTE_TAINT
    herc_gte_taint_clear(1ull << 24);
    herc_gte_taint_mark_mask(1ull << 32);
#endif
}

/* Rotation and translation of one vertex (MAC1-3, and IR1-3 saturated to 16 bits),
 * read by the callers through the result registers. */
static void transform_vertex(int32_t vx, int32_t vy, int32_t vz) {
    const int32_t vertex[3] = {vx, vy, vz};
    int32_t view[3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        const int16_t *row = g_gte.RT[axis];
        int64_t transformed = (int64_t)g_gte.TR[axis] * 4096;
        transformed += (int64_t)row[0] * vertex[0] + (int64_t)row[1] * vertex[1] + (int64_t)row[2] * vertex[2];
        view[axis] = transformed >> 12;
    }
#ifdef HERC_NATIVE_GTE_AUDIT
    n64_gte_write_data(0, ((uint32_t)(uint16_t)vy << 16) | (uint16_t)vx);
    n64_gte_write_data(1, (uint32_t)(uint16_t)vz);
    n64_gte_mvmva();
    static unsigned compared, different;
    different += g_gte.MAC1 != view[0] || g_gte.MAC2 != view[1] || g_gte.MAC3 != view[2] ||
                 g_gte.IR1 != clamp_coordinate(view[0], INT16_MIN, INT16_MAX) ||
                 g_gte.IR2 != clamp_coordinate(view[1], INT16_MIN, INT16_MAX) ||
                 g_gte.IR3 != clamp_coordinate(view[2], INT16_MIN, INT16_MAX);
    if ((++compared & 255) == 1)
        debugf("[GTE_NATIVE] transformacoes=%u divergentes=%u\n", compared, different);
#endif
    g_gte.MAC1 = view[0];
    g_gte.MAC2 = view[1];
    g_gte.MAC3 = view[2];
    g_gte.IR1 = (int16_t)clamp_coordinate(view[0], INT16_MIN, INT16_MAX);
    g_gte.IR2 = (int16_t)clamp_coordinate(view[1], INT16_MIN, INT16_MAX);
    g_gte.IR3 = (int16_t)clamp_coordinate(view[2], INT16_MIN, INT16_MAX);
#ifdef HERC_GTE_TAINT
    herc_gte_taint_clear((7ull << 25) | (7ull << 9));
#endif
}

void herc_gte_mvmva_words(uint32_t xy, uint32_t z) {
    transform_vertex((int16_t)xy, (int16_t)(xy >> 16), (int16_t)z);
    set_vertex(g_gte.V0, xy, z);
#ifdef HERC_GTE_TAINT
    herc_gte_taint_mark_mask(1ull << 32);
#endif
}

void herc_gte_mvmva_v0(void) {
    transform_vertex(g_gte.V0[0], g_gte.V0[1], g_gte.V0[2]);
#ifdef HERC_GTE_TAINT
    herc_gte_taint_mark_mask(1ull << 32);
#endif
}

static inline void finish_points(void) {
#ifdef HERC_GTE_TAINT
    /* IR0, MAC0 and FLAG are no longer written by these functions. */
    herc_gte_taint_mark_mask((1ull << 32) | (1ull << 24) | (1ull << 8));
#endif
}

/* Packed vertex list (x in bits 8-23, y in bits 24-31, z in bits 0-7) projected to
 * consecutive scratchpad slots, starting one slot after `base`. */
static void point_list(CPUState *cpu, uint32_t base) {
    uint32_t sp = cpu->gpr[29] - 8;
    uint32_t source = cpu->gpr[5];
    uint32_t count = cpu->gpr[6];
    uint32_t packed = n64_mem_read_u32(source);
    uint32_t out = base;
    source += 4;
    do {
        int32_t xy = (int32_t)packed >> 8;
        uint16_t depth;
        uint32_t screen = point((int16_t)xy, (int16_t)(xy >> 16), (int8_t)packed, &depth);
        set_vertex(g_gte.V0, (uint32_t)xy, (uint32_t)(int32_t)(int8_t)packed);
        packed = n64_mem_read_u32(source);
        source += 4;
        out += 8;
        n64_mem_write_u32(out, screen);
        n64_mem_write_u32(out + 4, depth);
    } while (--count != 0);
    n64_mem_write_u32(sp, (uint32_t)((int32_t)packed >> 8));
    n64_mem_write_u32(sp + 4, (uint32_t)(int32_t)(int8_t)packed);
    cpu->gpr[2] = out + 4;
    cpu->gpr[3] = packed;
    cpu->gpr[4] = out;
    cpu->gpr[5] = source;
    cpu->gpr[6] = 0;
    finish_points();
    cpu->pc = cpu->gpr[31];
}
void herc_native_point_list_08(CPUState *cpu) { point_list(cpu, 0x1F800008u); }
void herc_native_point_list_10(CPUState *cpu) { point_list(cpu, 0x1F800010u); }

/* Indexed vertex list: each step projects vertex `index` into its slot after moving
 * the slot's previous contents to slot `next`. */
static void index_list(CPUState *cpu, uint32_t base) {
    uint32_t sp = cpu->gpr[29] - 8;
    uint32_t vertices = cpu->gpr[5];
    uint32_t cursor = cpu->gpr[6];
    uint32_t count = n64_mem_read_u8(cursor);
    uint32_t slot = 0, moved = 0, previous = 0;
    cursor += 1;
    do {
        uint32_t index = n64_mem_read_u8(cursor);
        uint32_t packed = n64_mem_read_u32(vertices + (index << 2));
        slot = base + (index << 3);
        int32_t xy = (int32_t)packed >> 8;
        n64_mem_write_u32(sp, (uint32_t)xy);
        n64_mem_write_u32(sp + 4, (uint32_t)(int32_t)(int8_t)packed);
        uint16_t depth;
        uint32_t screen = point((int16_t)xy, (int16_t)(xy >> 16), (int8_t)packed, &depth);
        set_vertex(g_gte.V0, (uint32_t)xy, (uint32_t)(int32_t)(int8_t)packed);
        moved = base + ((uint32_t)n64_mem_read_u8(cursor + 1) << 3);
        n64_mem_write_u32(moved, n64_mem_read_u32(slot));
        previous = n64_mem_read_u32(slot + 4);
        cursor += 2;
        n64_mem_write_u32(moved + 4, previous);
        n64_mem_write_u32(slot, screen);
        slot += 4;
        n64_mem_write_u32(slot, depth);
    } while (--count != 0);
    cpu->gpr[2] = moved;
    cpu->gpr[3] = previous;
    cpu->gpr[4] = slot;
    cpu->gpr[6] = cursor;
    cpu->gpr[7] = 0;
    cpu->gpr[8] = base;
    finish_points();
    cpu->pc = cpu->gpr[31];
}
void herc_native_index_list_10(CPUState *cpu) { index_list(cpu, 0x1F800010u); }
void herc_native_index_list_18(CPUState *cpu) { index_list(cpu, 0x1F800018u); }

/* Shared tail of the single-point projections: store the screen point and depth/4,
 * then report whether the depth is at least 65. */
static void store_single_point(CPUState *cpu, uint32_t screen, uint16_t depth) {
    uint32_t out = cpu->gpr[4];
    uint32_t quarter = depth >> 2;
    n64_mem_write_u32(out, screen);
    n64_mem_write_u32(out + 4, quarter);
    int32_t stored = (int16_t)n64_mem_read_u16(out + 4);
    cpu->gpr[2] = (stored < 65) ? 0 : 1;
    cpu->gpr[12] = quarter;
    finish_points();
    cpu->pc = cpu->gpr[31];
}

/* Object point: x from v0, y and z from the object record. */
void herc_native_object_point(CPUState *cpu) {
    uint32_t sp = cpu->gpr[29] - 8;
    int16_t x = (int16_t)cpu->gpr[2];
    int16_t y = (int16_t)n64_mem_read_u16(cpu->gpr[5] + 6);
    int16_t z = (int16_t)n64_mem_read_u16(cpu->gpr[5] + 10);
    n64_mem_write_u16(sp, (uint16_t)x);
    n64_mem_write_u16(sp + 2, (uint16_t)y);
    n64_mem_write_u16(sp + 4, (uint16_t)z);
    uint16_t depth;
    uint32_t screen = point(x, y, z, &depth);
    set_vertex(g_gte.V0, ((uint32_t)(uint16_t)y << 16) | (uint16_t)x, (uint16_t)z);
    store_single_point(cpu, screen, depth);
}

/* Point on a circle: x from the caller's product in LO, y from the angle table and
 * the object's radius, z = 0. */
void herc_native_angle_point(CPUState *cpu) {
    uint32_t sp = cpu->gpr[29] - 16;
    uint32_t angle = (cpu->gpr[6] & 0x0FFFu) << 2;
    int16_t x = (int16_t)((int32_t)cpu->lo >> 12);
    uint32_t table = 0x80030000u + angle;
    int32_t factor = (int16_t)n64_mem_read_u16(table - 20766);
    int32_t radius = (int16_t)n64_mem_read_u16(cpu->gpr[5] + 2);
    int64_t product = (int64_t)factor * radius;
    cpu->lo = (uint32_t)product;
    cpu->hi = (uint32_t)(product >> 32);
    int16_t y = (int16_t)((int32_t)cpu->lo >> 12);
    n64_mem_write_u16(sp, (uint16_t)x);
    n64_mem_write_u16(sp + 4, 0);
    n64_mem_write_u16(sp + 2, (uint16_t)y);
    uint16_t depth;
    uint32_t screen = point(x, y, 0, &depth);
    set_vertex(g_gte.V0, ((uint32_t)(uint16_t)y << 16) | (uint16_t)x, 0);
    cpu->gpr[1] = table;
    cpu->gpr[3] = (uint32_t)factor;
    cpu->gpr[6] = angle;
    cpu->gpr[7] = cpu->lo;
    store_single_point(cpu, screen, depth);
}

#ifdef HERC_SCENE_QUADS_AUDIT
void herc_scene_quad_audit(uint32_t projected, uint32_t legacy) {
    static unsigned compared, different, largest;
    int dx = (int16_t)projected - (int16_t)legacy;
    int dy = (int16_t)(projected >> 16) - (int16_t)(legacy >> 16);
    unsigned x = dx < 0 ? -dx : dx, y = dy < 0 ? -dy : dy;
    if (x > largest) largest = x;
    if (y > largest) largest = y;
    different += projected != legacy;
    if ((++compared & 255) == 1)
        debugf("[SCENE] projected=%u differing=%u max_delta=%u\n", compared, different, largest);
}
#endif
