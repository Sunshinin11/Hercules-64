/* Auto-generated image signatures and entry table for N64 dynamic image switching */
#ifndef IMAGE_SIGNATURES_H
#define IMAGE_SIGNATURES_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    const char* name;
    uint32_t engine_id;
    uint32_t level_id;
    uint32_t vram_base;
    uint32_t word0;
    uint32_t word1;
    uint32_t word2;
    uint32_t word3;
    uint32_t mid_offset;
    uint32_t mid_word;
    uint32_t gp;
    uint32_t main_entry;
    uint32_t header_words;
    uint32_t cart_lba, cart_bytes;
} ImageSignature;

#define HERC_ENGINE1_LEVEL_BASE 0x80074a14u
#define HERC_ENGINE3_LEVEL_BASE 0x80068468u

#define NUM_ENGINE_SIGNATURES 3
static const ImageSignature k_engine_signatures[NUM_ENGINE_SIGNATURES] = {
    { "TITLE", 3u, 0u, 0x80038350u, 0x03e00008u, 0x00000000u, 0x3c028008u, 0x2442dd68u, 0x400u, 0x00000000u, 0x8007a884u, 0x8005055cu, 4u, 88u, 290816u },
    { "ENGINE1", 1u, 0u, 0x80038350u, 0x03e00008u, 0x00000000u, 0x3c028007u, 0x244247c8u, 0x400u, 0x1480fff8u, 0x80072048u, 0x80038414u, 4u, 230u, 249856u },
    { "ENGINE3", 2u, 0u, 0x80038350u, 0x03e00008u, 0x00000000u, 0x3c028007u, 0x24428234u, 0x400u, 0x34040001u, 0x8006511cu, 0x80038414u, 4u, 352u, 198656u },
};

#define NUM_OVERLAY_SIGNATURES 11
static const ImageSignature k_overlay_signatures[NUM_OVERLAY_SIGNATURES] = {
    { "OV1", 0u, 1u, 0x80074a14u, 0x80079c08u, 0x800794bcu, 0x800795b4u, 0x80079c08u, 0x100u, 0x3c018007u, 0x00000000u, 0x00000000u, 4u, 452u, 53806u },
    { "OV2", 0u, 2u, 0x80068468u, 0x00000000u, 0x00000002u, 0x00000004u, 0x00000005u, 0x100u, 0xafb40030u, 0x00000000u, 0x00000000u, 4u, 479u, 46572u },
    { "OV3", 0u, 3u, 0x80074a14u, 0x80074f9cu, 0x80074facu, 0x80075060u, 0x80074fbcu, 0x100u, 0x800770a8u, 0x00000000u, 0x00000000u, 4u, 502u, 49084u },
    { "OV4", 0u, 4u, 0x80074a14u, 0x03e00008u, 0x00000000u, 0x00000000u, 0x00000000u, 0x4u, 0x00000000u, 0x00000000u, 0x00000000u, 2u, 526u, 8u },
    { "OV5", 0u, 5u, 0x80074a14u, 0x80076accu, 0x80076a68u, 0x80076a58u, 0x80076b60u, 0x100u, 0x0801d2cdu, 0x00000000u, 0x00000000u, 4u, 527u, 50292u },
    { "OV6", 0u, 6u, 0x80074a14u, 0x0000000au, 0x78677325u, 0x73253d74u, 0x74796720u, 0x100u, 0x20207325u, 0x00000000u, 0x00000000u, 4u, 552u, 40908u },
    { "OV7", 0u, 7u, 0x80074a14u, 0x8007580cu, 0x8007580cu, 0x8007580cu, 0x80075814u, 0x100u, 0x0040f809u, 0x00000000u, 0x00000000u, 4u, 572u, 24900u },
    { "OV8", 0u, 8u, 0x80068468u, 0x00000000u, 0x00000001u, 0x00000002u, 0x00000000u, 0x100u, 0x00000001u, 0x00000000u, 0x00000000u, 4u, 585u, 36656u },
    { "OV9", 0u, 9u, 0x80074a14u, 0x80076744u, 0x800769b4u, 0x800769b4u, 0x800769b4u, 0x100u, 0x800769b4u, 0x00000000u, 0x00000000u, 4u, 603u, 48600u },
    { "OV10", 0u, 10u, 0x80068468u, 0x00000000u, 0x00000001u, 0x00000002u, 0x00000001u, 0x100u, 0x00000007u, 0x00000000u, 0x00000000u, 4u, 627u, 46588u },
    { "OV11", 0u, 11u, 0x80074a14u, 0x8007679cu, 0x80076824u, 0x80076870u, 0x800768c8u, 0x100u, 0x0006000du, 0x00000000u, 0x00000000u, 4u, 650u, 25144u },
};

#endif /* IMAGE_SIGNATURES_H */
