#ifndef HERC_TEXTURE_STORE_H
#define HERC_TEXTURE_STORE_H

#include <stdint.h>

void herc_texture_read_span(int x, int y, int count, uint16_t *out);
void herc_texture_write_span(int x, int y, int count, const uint16_t *words);
void herc_texture_clear(int x, int y, int width, int height, uint16_t word);
void herc_texture_copy(int x, int y, int width, int height, int dst_x, int dst_y);
void herc_texture_upload(uint32_t address, int x, int y, int width, int height);

#ifdef HERC_TEXTURE_TRACE
unsigned herc_texture_store_blocks(void);
unsigned herc_texture_store_peak_blocks(void);
unsigned herc_texture_store_peak_bytes(void);
void herc_texture_store_stats_reset(void);
#endif

#endif
