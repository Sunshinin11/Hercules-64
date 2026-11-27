#ifndef N64_GTE_H
#define N64_GTE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct N64_GTE {
    /* Data Registers (0..31) */
    int16_t  V0[3];         /* r0..r1: V0 (X, Y, Z) */
    int16_t  V1[3];         /* r2..r3: V1 (X, Y, Z) */
    int16_t  V2[3];         /* r4..r5: V2 (X, Y, Z) */
    uint32_t RGBC;          /* r6: Color / code */
    uint16_t OTZ;           /* r7: Average Z */
    int16_t  IR0, IR1, IR2, IR3; /* r8..r11: Intermediate results */
    int32_t  SXY[4];        /* r12..r15: Screen XY FIFO (SXY0..SXY2, SXYP) */
    uint16_t SZ[4];         /* r16..r19: Screen Z FIFO (SZ0..SZ3) */
    uint32_t RGB[3];        /* r20..r22: Color FIFO (RGB0..RGB2) */
    uint32_t RES1;          /* r23: Reserved */
    int32_t  MAC0, MAC1, MAC2, MAC3; /* r24..r27: Multiply-accumulators */
    uint32_t IRGB;          /* r28: 15-bit color input */
    uint32_t ORGB;          /* r29: 15-bit color output */
    int32_t  LZCS;          /* r30: Leading zero count source */
    int32_t  LZCR;          /* r31: Leading zero count result */

    /* Control Registers (0..31) */
    int16_t  RT[3][3];      /* cr0..cr4: Rotation matrix (s3.12) */
    int32_t  TR[3];         /* cr5..cr7: Translation vector (32-bit) */
    int16_t  L[3][3];       /* cr8..cr12: Light matrix (s3.12) */
    int32_t  BK[3];         /* cr13..cr15: Background color */
    int16_t  LC[3][3];      /* cr16..cr20: Light color matrix (s3.12) */
    int32_t  FC[3];         /* cr21..cr23: Far color */
    int32_t  OFX, OFY;      /* cr24..cr25: Screen offset (s15.16) */
    uint16_t H;             /* cr26: Projection plane distance (h) */
    int16_t  DQA;           /* cr27: Depth cueing coefficient A */
    int32_t  DQB;           /* cr28: Depth cueing coefficient B */
    int16_t  ZSF3, ZSF4;    /* cr29..cr30: Z scale factors */
    uint32_t FLAG;          /* cr31: Error/saturation flags */
} N64_GTE;

extern N64_GTE g_gte;

/* Emulated GTE operations are built only for the comparison and audit builds. */
#if defined(HERC_LEGACY_GTE) || defined(HERC_NATIVE_GTE_AUDIT) || defined(HERC_SCENE_QUADS_AUDIT) || defined(HERC_GTE_TAINT)
#define HERC_GTE_OPERATIONS 1
#endif

void n64_gte_init(void);
uint32_t herc_perspective_scale(uint16_t focal, uint16_t depth);

#ifdef __cplusplus
}
#endif

#endif /* N64_GTE_H */
