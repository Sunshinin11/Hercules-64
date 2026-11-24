#ifndef HERC_NATIVE_MESH_H
#define HERC_NATIVE_MESH_H

#include "n64_rt.h"

typedef struct {
    float basis[3][3];
    float translation[3];
    float center_x, center_y, focal;
} ObjectCamera;

void herc_load_object_camera(ObjectCamera *camera);
uint32_t herc_project_object_vertex(const ObjectCamera *camera, int x, int y, int z);
void herc_project_object_origin(CPUState *cpu, bool rebase);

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

#endif
