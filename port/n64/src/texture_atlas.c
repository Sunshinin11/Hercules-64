#include "herc_texture_atlas.h"
#include "herc_texture_store.h"
#include "n64_rt.h"

enum { MAX_ASSETS = 64, ACTIVE_ASSETS = 4, TILE_BYTES = 2048 };

typedef struct {
    uint16_t x, y, width, height;
    uint32_t raw_offset, tile_offset, format;
} AtlasAsset;

static AtlasAsset assets[MAX_ASSETS];
static struct {
    const AtlasAsset *asset;
    bool materialized;
} active[ACTIVE_ASSETS];
static int atlas_file = DFS_ENOFILE;
static unsigned asset_count;
static bool initialized;

static bool atlas_read(int offset, void *destination, int size) {
    return dfs_seek(atlas_file, offset, SEEK_SET) >= 0 &&
           dfs_read(destination, 1, size, atlas_file) == size;
}

static int align_tile_start(int value, int dimension) {
    return (value + dimension - 1) & -dimension;
}

static bool atlas_open(void) {
    if (initialized) return asset_count != 0;
    initialized = true;
    atlas_file = dfs_open("/texture_atlas.bin");
    if (atlas_file < 0) return false;

    uint32_t header[2];
    int size = dfs_size(atlas_file);
    if (size < (int)sizeof(header) || !atlas_read(0, header, sizeof(header)))
        goto invalid;
    bool v1 = header[0] == 0x48544131u;
    if ((!v1 && header[0] != 0x48544132u) || !header[1] || header[1] > MAX_ASSETS)
        goto invalid;

    unsigned count = header[1];
    unsigned record_size = v1 ? 16 : sizeof(*assets);
    unsigned start = sizeof(header) + count * record_size;
    if (start > (unsigned)size) goto invalid;
    for (unsigned i = 0; i < count; ++i) {
        AtlasAsset *asset = &assets[i];
        if (!atlas_read(sizeof(header) + i * record_size, asset, record_size))
            goto invalid;
        if (v1) asset->format = 2;
        if (asset->format > 4 || !asset->width || !asset->height ||
            asset->x >= 1024 || asset->y >= 512)
            goto invalid;

        unsigned raw_bytes = (unsigned)asset->width * asset->height * 2;
        unsigned cooked_bytes;
        if (asset->format >= 3) {
            unsigned colors = asset->format == 3 ? 16 : 256;
            if (asset->height != 1 || asset->width != colors || asset->x % 16)
                goto invalid;
            cooked_bytes = raw_bytes * 3;
        } else {
            int bw = 16 << asset->format, bh = 64 >> asset->format;
            int end_x = asset->x + asset->width, end_y = asset->y + asset->height;
            int columns = (end_x - align_tile_start(asset->x, bw)) / bw;
            int rows = (end_y - align_tile_start(asset->y, bh)) / bh;
            if (end_x > 1024 || end_y > 512 || columns <= 0 || rows <= 0)
                goto invalid;
            cooked_bytes = (unsigned)columns * (unsigned)rows * TILE_BYTES;
        }
        if (asset->raw_offset < start || asset->tile_offset < start ||
            asset->raw_offset > (unsigned)size || asset->tile_offset > (unsigned)size ||
            raw_bytes > (unsigned)size - asset->raw_offset ||
            cooked_bytes > (unsigned)size - asset->tile_offset)
            goto invalid;
    }
    asset_count = count;
    return true;

invalid:
    dfs_close(atlas_file);
    return false;
}

/* Raw readers use the original upload only when they touch an atlas region. */
void herc_atlas_prepare_shadow(int x, int y, int width, int height, bool write) {
    if (width <= 0 || height <= 0) return;
    bool wraps = x < 0 || y < 0 || width > 1024 - x || height > 512 - y;
    for (unsigned i = 0; i < ACTIVE_ASSETS; ++i) {
        const AtlasAsset *asset = active[i].asset;
        if (!asset) continue;
        int right = asset->x + asset->width;
        int bottom = asset->y + asset->height;
        if (!wraps && (x >= right || x + width <= asset->x || y >= bottom || y + height <= asset->y))
            continue;

        bool replaced = write && !wraps && x <= asset->x && y <= asset->y &&
                        x + width >= right && y + height >= bottom;
        if (!active[i].materialized && !replaced) {
            int row_bytes = asset->width * 2;
            uint16_t words[1024] __attribute__((aligned(16)));
            for (unsigned row = 0; row < asset->height; ++row) {
                bool loaded = atlas_read(asset->raw_offset + row * row_bytes, words, row_bytes);
                assertf(loaded, "texture atlas: failed to recover an active upload");
                if (loaded) herc_texture_write_span(asset->x, asset->y + row, asset->width, words);
            }
            active[i].materialized = true;
#ifdef HERC_TEXTURE_TRACE
            debugf("[ATLAS] shadow %u %u\n", asset->x, asset->y);
#endif
        }
        if (write) active[i].asset = NULL;
    }
}

static bool atlas_matches(const AtlasAsset *asset, uint32_t source) {
    uint16_t words[256] __attribute__((aligned(16)));
    unsigned bytes = (unsigned)asset->width * asset->height * 2;
    for (unsigned i = 0; i < bytes; i += sizeof(words)) {
        unsigned size = bytes - i < sizeof(words) ? bytes - i : sizeof(words);
        if (!atlas_read(asset->raw_offset + i, words, size)) return false;
        for (unsigned j = 0; j < size; j += 2) {
            if (words[j / 2] != n64_mem_read_u16(source + i + j))
                return false;
        }
    }
    return true;
}

bool herc_atlas_bind(uint32_t source, int x, int y, int width, int height, int format) {
    if (!atlas_open()) return false;
    for (unsigned i = 0; i < asset_count; ++i) {
        const AtlasAsset *asset = &assets[i];
#ifdef HERC_SWAP_RB
        if (asset->format == 2) continue;
#endif
        if (asset->format >= 3 || asset->x != x || asset->y != y || asset->width != width || asset->height != height ||
            (format >= 0 && asset->format != (unsigned)format) || !atlas_matches(asset, source))
            continue;
        for (unsigned slot = 0; slot < ACTIVE_ASSETS; ++slot) {
            if (!active[slot].asset) {
                active[slot].asset = asset;
                active[slot].materialized = false;
#ifdef HERC_TEXTURE_TRACE
                debugf("[ATLAS] bind %u fmt=%lu %d %d %d %d\n", i, (unsigned long)asset->format, x, y, width, height);
#endif
                return true;
            }
        }
        return false;
    }
    return false;
}

bool herc_atlas_read_tile(int x, int y, int format, void *output) {
    int bw = 16 << format, bh = 64 >> format;
    for (unsigned i = 0; i < ACTIVE_ASSETS; ++i) {
        const AtlasAsset *asset = active[i].asset;
        if (!asset || asset->format != (unsigned)format) continue;
        int left = align_tile_start(asset->x, bw);
        int top = align_tile_start(asset->y, bh);
        int right = asset->x + asset->width;
        int bottom = asset->y + asset->height;
        if (x >= left && y >= top && x + bw <= right && y + bh <= bottom) {
            unsigned tile = ((y - top) / bh) * ((right - left) / bw) + (x - left) / bw;
            bool ok = atlas_read(asset->tile_offset + tile * TILE_BYTES, output, TILE_BYTES);
#ifdef HERC_TEXTURE_TRACE
            if (ok) debugf("[ATLAS] tile %d %d format=%d\n", x, y, format);
#endif
            return ok;
        }
    }
    return false;
}

/* Merge only the requested words from active uploads. Cached atlas uploads
 * have not necessarily written to the compatibility texture store yet. */
void herc_atlas_read_words(int x, int y, unsigned count, uint16_t *output) {
    herc_texture_read_span(x, y, count, output);
    x &= 1023;
    y &= 511;
    while (count) {
        unsigned width = count < (unsigned)(1024 - x) ? count : (unsigned)(1024 - x);
        for (unsigned i = 0; i < ACTIVE_ASSETS; ++i) {
            const AtlasAsset *asset = active[i].asset;
            if (!asset || active[i].materialized || y < asset->y || y >= asset->y + asset->height)
                continue;
            int left = x > asset->x ? x : asset->x;
            int right = x + width < asset->x + asset->width ? x + width : asset->x + asset->width;
            if (left >= right) continue;
            unsigned offset = (y - asset->y) * asset->width + (left - asset->x);
            bool read = atlas_read(asset->raw_offset + offset * 2, output + left - x, (right - left) * 2);
            assertf(read, "texture atlas: failed to read part of an active upload");
        }
        count -= width;
        output += width;
        x = 0;
    }
}

void herc_atlas_download(uint32_t address, int x, int y, int width, int height) {
    uint16_t words[64] __attribute__((aligned(16)));
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width;) {
            int count = width - col < 64 ? width - col : 64;
            herc_atlas_read_words(x + col, y + row, count, words);
            for (int i = 0; i < count; ++i)
                n64_mem_write_u16(address + i * 2, words[i]);
            address += count * 2;
            col += count;
        }
    }
}

bool herc_atlas_read_palette(const uint16_t *row, int x, int y, int format, uint16_t *output) {
#ifdef HERC_SWAP_RB
    (void)row; (void)x; (void)y; (void)format; (void)output;
#else
    if (!atlas_open()) return false;
    for (unsigned i = 0; i < asset_count; ++i) {
        const AtlasAsset *asset = &assets[i];
        if (asset->format != (unsigned)format + 3 || asset->x != x || asset->y != y)
            continue;
        uint16_t words[256] __attribute__((aligned(16)));
        if (!atlas_read(asset->raw_offset, words, asset->width * 2)) continue;
        unsigned color = 0;
        while (color < asset->width && row[color] == words[color])
            ++color;
        if (color != asset->width) continue;
        bool loaded = atlas_read(asset->tile_offset, output, asset->width * 6);
#ifdef HERC_TEXTURE_TRACE
        if (loaded) debugf("[ATLAS] palette %d %d format=%d\n", x, y, format);
#endif
        return loaded;
    }
#endif
    return false;
}
