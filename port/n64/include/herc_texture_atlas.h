#ifndef HERC_TEXTURE_ATLAS_H
#define HERC_TEXTURE_ATLAS_H

#include <stdbool.h>
#include <stdint.h>

void herc_atlas_invalidate(int x, int y, int width, int height);
void herc_atlas_bind_rgba16(uint32_t source, int x, int y, int width, int height);
bool herc_atlas_read_rgba16(int x, int y, void *output);

#endif
