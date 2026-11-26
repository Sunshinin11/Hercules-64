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
void herc_project_object_origin(CPUState *cpu, bool rebase) {
    uint32_t xy = n64_mem_read_u32(cpu->gpr[18]);
    int x = (int16_t)xy;
    int y = (int16_t)(xy >> 16);
    int z = (int16_t)n64_mem_read_u16(cpu->gpr[18] + 4);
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
    n64_mem_write_u32(cpu->gpr[18], screen);

    if (rebase) {
        /* The following legacy consumers still get their translation here. */
        for (unsigned i = 0; i < 3; ++i)
            g_gte.TR[i] = view[i];
    }
    cpu->gpr[12] = (int32_t)view_x;
    cpu->gpr[13] = (int32_t)view_y;
    cpu->gpr[14] = (int32_t)view_z;
}

static int32_t clamp_coordinate(int32_t value, int32_t minimum, int32_t maximum) {
    return value < minimum ? minimum : value > maximum ? maximum : value;
}

/* Fixed-point projection of the scene quads (title and engine3). It matches the
 * screen coordinates of the previous path, including the saturated cases, using the
 * camera that the producers keep in the GTE control registers. */
uint32_t herc_project_scene_point(uint32_t address) {
    uint32_t xy = n64_mem_read_u32(address);
    int32_t vertex[3] = {(int16_t)xy, (int16_t)(xy >> 16), (int16_t)n64_mem_read_u16(address + 4)};
    int32_t view[3];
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
    return ((uint32_t)sy << 16) | sx;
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
