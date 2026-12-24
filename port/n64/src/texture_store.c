#include "herc_texture_store.h"
#include "n64_rt.h"
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 1024, HEIGHT = 512, TW = 64, TH = 16, TILE_BYTES = TW * TH * 2 };
static uint16_t *tiles[HEIGHT / TH][WIDTH / TW];
#ifdef HERC_TEXTURE_TRACE
static unsigned resident_tiles;
static unsigned peak_resident_tiles;

unsigned herc_texture_store_blocks(void) { return resident_tiles; }
unsigned herc_texture_store_peak_blocks(void) { return peak_resident_tiles; }
unsigned herc_texture_store_peak_bytes(void) { return peak_resident_tiles * TILE_BYTES; }
void herc_texture_store_stats_reset(void) { peak_resident_tiles = resident_tiles; }
#endif

static uint16_t *ensure_tile(uint16_t **slot) {
    if (!*slot) {
        *slot = calloc(TW * TH, sizeof(uint16_t));
        assertf(*slot, "texture store: failed to allocate backing tile");
#ifdef HERC_TEXTURE_TRACE
        ++resident_tiles;
        if (resident_tiles > peak_resident_tiles)
            peak_resident_tiles = resident_tiles;
#endif
    }
    return *slot;
}

static uint16_t **tile_at(unsigned x, unsigned y) {
    return &tiles[y / TH][x / TW];
}

static int count_in_tile(unsigned x, int remaining) {
    int tail = TW - (x % TW);
    return remaining < tail ? remaining : tail;
}

void herc_texture_read_span(int x, int y, int count, uint16_t *out) {
    unsigned py = (unsigned)y & (HEIGHT - 1);
    while (count > 0) {
        unsigned px = (unsigned)x & (WIDTH - 1);
        int n = count_in_tile(px, count);
        const uint16_t *tile = *tile_at(px, py);
        if (tile)
            memcpy(out, tile + (py % TH) * TW + px % TW, n * sizeof(*out));
        else
            memset(out, 0, n * sizeof(*out));
        x += n;
        out += n;
        count -= n;
    }
}

void herc_texture_write_span(int x, int y, int count, const uint16_t *words) {
    unsigned py = (unsigned)y & (HEIGHT - 1);
    while (count > 0) {
        unsigned px = (unsigned)x & (WIDTH - 1);
        int n = count_in_tile(px, count);
        uint16_t **slot = tile_at(px, py);
        bool needed = *slot != NULL;
        for (int i = 0; i < n && !needed; ++i)
            needed = words[i] != 0;
        if (needed)
            memcpy(ensure_tile(slot) + (py % TH) * TW + px % TW, words, n * sizeof(*words));
        x += n;
        words += n;
        count -= n;
    }
}

static void clear_full_tiles(int x, int y, int width, int height) {
    int first_col = (x + TW - 1) / TW, first_row = (y + TH - 1) / TH;
    int last_col = (x + width) / TW, last_row = (y + height) / TH;
    for (int row = first_row; row < last_row; ++row) {
        for (int col = first_col; col < last_col; ++col) {
            uint16_t **slot = &tiles[row][col];
            if (*slot) {
                free(*slot);
                *slot = NULL;
#ifdef HERC_TEXTURE_TRACE
                --resident_tiles;
#endif
            }
        }
    }
}

void herc_texture_clear(int x, int y, int width, int height, uint16_t word) {
    if (width <= 0 || height <= 0) return;
    if (!word && width >= WIDTH && height >= HEIGHT) {
        clear_full_tiles(0, 0, WIDTH, HEIGHT);
        return;
    }
    if (!word && x >= 0 && y >= 0 && x + width <= WIDTH && y + height <= HEIGHT)
        clear_full_tiles(x, y, width, height);
    for (int row = 0; row < height; ++row) {
        unsigned py = (unsigned)(y + row) & (HEIGHT - 1);
        for (int col = 0; col < width;) {
            unsigned px = (unsigned)(x + col) & (WIDTH - 1);
            int n = count_in_tile(px, width - col);
            uint16_t **slot = tile_at(px, py);
            if (*slot || word) {
                uint16_t *out = ensure_tile(slot) + (py % TH) * TW + px % TW;
                if (!word)
                    memset(out, 0, n * sizeof(*out));
                else
                    for (int i = 0; i < n; ++i) out[i] = word;
            }
            col += n;
        }
    }
}

void herc_texture_copy(int x, int y, int width, int height, int dx, int dy) {
    if (width <= 0 || height <= 0) return;
    bool reverse = dy > y || (dy == y && dx > x);
    int step = reverse ? -1 : 1;
    int first_row = reverse ? height - 1 : 0;
    int first_column = reverse ? width - 1 : 0;
    for (int row = 0, sy = first_row; row < height; ++row, sy += step) {
        for (int col = 0, sx = first_column; col < width; ++col, sx += step) {
            uint16_t word;
            herc_texture_read_span(x + sx, y + sy, 1, &word);
            herc_texture_write_span(dx + sx, dy + sy, 1, &word);
        }
    }
}

void herc_texture_upload(uint32_t address, int x, int y, int width, int height) {
    uint16_t words[TW];
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width;) {
            int count = width - col < TW ? width - col : TW;
            for (int i = 0; i < count; ++i)
                words[i] = n64_mem_read_u16(address + i * 2);
            herc_texture_write_span(x + col, y + row, count, words);
            address += count * 2;
            col += count;
        }
    }
#ifdef HERC_TEXTURE_TRACE
    debugf("[TEXSTORE] tiles=%u bytes=%u peak_tiles=%u peak_bytes=%u\n",
           resident_tiles, resident_tiles * TILE_BYTES,
           peak_resident_tiles, peak_resident_tiles * TILE_BYTES);
#endif
}
