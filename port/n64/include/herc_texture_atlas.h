#ifndef HERC_TEXTURE_ATLAS_H
#define HERC_TEXTURE_ATLAS_H

#include <stdbool.h>
#include <stdint.h>

void herc_atlas_prepare_shadow(int x, int y, int width, int height, bool write);
bool herc_atlas_bind(uint32_t source, int x, int y, int width, int height, int format);
bool herc_atlas_bind_clut(uint32_t source, int x, int y, int count);
bool herc_atlas_read_tile(int x, int y, int format, void *output);
bool herc_atlas_rect_shadowed(int x, int y, int width, int height);
void herc_atlas_read_words(int x, int y, unsigned count, uint16_t *output);
void herc_atlas_download(uint32_t address, int x, int y, int width, int height);

bool herc_atlas_get_bound_palette(int x, int y, int format, uint16_t *output);
bool herc_atlas_read_palette(const uint16_t *row, int x, int y, int format, uint16_t *output);

#ifdef HERC_TEXTURE_TRACE
void herc_atlas_get_stats(uint32_t *bind_hits, uint32_t *bind_misses,
                          uint32_t *tile_hits, uint32_t *tile_misses,
                          uint32_t *pal_hits, uint32_t *pal_misses);
#endif

#endif
