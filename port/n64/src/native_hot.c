#include "n64_rt.h"
#include "n64_gte.h"

typedef struct {
    float basis[3][3];
    float translation[3];
    float center_x, center_y, focal;
} ObjectCamera;

static inline int floor_int(float value) {
    int result;
    float scratch;
    __asm__("floor.w.s %1, %2\n\tmfc1 %0, %1"
            : "=r"(result), "=&f"(scratch) : "f"(value));
    return result;
}

static uint32_t object_screen_point(const ObjectCamera *camera, int x, int y, int z) {
    const float *horizontal = camera->basis[0];
    const float *vertical = camera->basis[1];
    const float *depth = camera->basis[2];
    float view_x = floor_int(horizontal[0] * x + horizontal[1] * y + horizontal[2] * z) + camera->translation[0];
    float view_y = floor_int(vertical[0] * x + vertical[1] * y + vertical[2] * z) + camera->translation[1];
    float view_z = floor_int(depth[0] * x + depth[1] * y + depth[2] * z) + camera->translation[2];
    float scale = view_z > camera->focal * 0.5f ? camera->focal / view_z : 2.0f;
    float screen_x = camera->center_x + view_x * scale;
    float screen_y = camera->center_y + view_y * scale;
    int sx = screen_x < -1024 ? -1024 : screen_x > 1023 ? 1023 : floor_int(screen_x);
    int sy = screen_y < -1024 ? -1024 : screen_y > 1023 ? 1023 : floor_int(screen_y);
    return ((uint32_t)(uint16_t)sy << 16) | (uint16_t)sx;
}

static inline void load_object_camera(ObjectCamera *camera) {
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
    load_object_camera(&camera);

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
        uint32_t xy = object_screen_point(&camera, x, y, z);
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
    load_object_camera(&camera);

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
        uint32_t xy = object_screen_point(&camera, translated_x, translated_y, (int16_t)z);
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
