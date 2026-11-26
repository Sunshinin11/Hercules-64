#ifndef HERC_TEXTURE_ATLAS_H
#define HERC_TEXTURE_ATLAS_H

#include <stdbool.h>
#include <stdint.h>

void herc_atlas_prepare_shadow(int x, int y, int width, int height, bool write);
bool herc_atlas_bind(uint32_t source, int x, int y, int width, int height, int format);
bool herc_atlas_read_tile(int x, int y, int format, void *output);
void herc_atlas_read_words(int x, int y, unsigned count, uint16_t *output);
void herc_atlas_download(uint32_t address, int x, int y, int width, int height);

bool herc_atlas_read_palette(const uint16_t *row, int x, int y, int format, uint16_t *output);

#endif
