#include "herc_texture_atlas.h"
#include "n64_rt.h"

enum { MAX_ASSETS = 64, ACTIVE_ASSETS = 4, TILE_BYTES = 2048 };

typedef struct {
    uint16_t x, y, width, height;
    uint32_t raw_offset, tile_offset;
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

static bool atlas_open(void) {
    if (initialized) return asset_count != 0;
    initialized = true;
    atlas_file = dfs_open("/texture_atlas.bin");
    if (atlas_file < 0) return false;

    uint32_t header[2];
    int size = dfs_size(atlas_file);
    if (size >= (int)sizeof(header) && atlas_read(0, header, sizeof(header)) &&
        header[0] == 0x48544131u && header[1] > 0 && header[1] <= MAX_ASSETS) {
        unsigned count = header[1];
        unsigned start = sizeof(header) + count * sizeof(*assets);
        if (start <= (unsigned)size && atlas_read(sizeof(header), assets, count * sizeof(*assets))) {
            for (unsigned i = 0; i < count; ++i) {
                const AtlasAsset *asset = &assets[i];
                unsigned end_x = (unsigned)asset->x + asset->width;
                unsigned end_y = (unsigned)asset->y + asset->height;
                unsigned bytes = (unsigned)asset->width * asset->height * 2;
                if (!asset->width || !asset->height || end_x > 1024 || end_y > 512 ||
                    (asset->x | asset->width) % 64 || (asset->y | asset->height) % 16 ||
                    asset->raw_offset < start || asset->tile_offset < start ||
                    asset->raw_offset > (unsigned)size || asset->tile_offset > (unsigned)size ||
                    bytes > (unsigned)size - asset->raw_offset ||
                    bytes > (unsigned)size - asset->tile_offset) {
                    dfs_close(atlas_file);
                    return false;
                }
            }
            asset_count = count;
            return true;
        }
    }
    dfs_close(atlas_file);
    return false;
}

/* Raw readers use the original upload only when they touch an atlas region. */
void herc_atlas_prepare_shadow(uint16_t *shadow, int x, int y, int width, int height, bool write) {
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
            for (unsigned row = 0; row < asset->height; ++row) {
                uint16_t *destination = shadow + (asset->y + row) * 1024 + asset->x;
                bool loaded = atlas_read(asset->raw_offset + row * row_bytes, destination, row_bytes);
                assertf(loaded, "texture atlas: failed to recover an active upload");
                (void)loaded;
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

bool herc_atlas_bind_rgba16(uint32_t source, int x, int y, int width, int height) {
    if (!atlas_open()) return false;
    for (unsigned i = 0; i < asset_count; ++i) {
        const AtlasAsset *asset = &assets[i];
        if (asset->x != x || asset->y != y || asset->width != width || asset->height != height ||
            !atlas_matches(asset, source))
            continue;
        for (unsigned slot = 0; slot < ACTIVE_ASSETS; ++slot) {
            if (!active[slot].asset) {
                active[slot].asset = asset;
                active[slot].materialized = false;
#ifdef HERC_TEXTURE_TRACE
                debugf("[ATLAS] bind %u %d %d %d %d\n", i, x, y, width, height);
#endif
                return true;
            }
        }
        return false;
    }
    return false;
}

bool herc_atlas_read_rgba16(int x, int y, void *output) {
    for (unsigned i = 0; i < ACTIVE_ASSETS; ++i) {
        const AtlasAsset *asset = active[i].asset;
        if (asset && x >= asset->x && y >= asset->y &&
            x + 64 <= asset->x + asset->width && y + 16 <= asset->y + asset->height) {
            unsigned tile = ((y - asset->y) / 16) * (asset->width / 64) + (x - asset->x) / 64;
            bool ok = atlas_read(asset->tile_offset + tile * TILE_BYTES, output, TILE_BYTES);
#ifdef HERC_TEXTURE_TRACE
            if (ok) debugf("[ATLAS] tile %d %d\n", x, y);
#endif
            return ok;
        }
    }
    return false;
}
