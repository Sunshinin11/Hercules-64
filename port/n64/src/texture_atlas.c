#include "herc_texture_atlas.h"
#include "herc_texture_store.h"
#include "n64_rt.h"
#include <stdlib.h>
#include <string.h>

enum {
    MAGIC_HTA1 = 0x48544131u,
    MAGIC_HTA2 = 0x48544132u,
    MAGIC_HTA3 = 0x48544133u,
    HTA3_FLAG_LZ4 = 1u,
    MAX_LEGACY_ASSETS = 64,
    ACTIVE_ASSETS = 16,
    ACTIVE_PALS = 64,
    TILE_BYTES = 2048,
    TILE_RING_SLOTS = 4,
    ASSET_HASH_SIZE = 256,
    ASSET_HASH_MASK = ASSET_HASH_SIZE - 1u
};

typedef struct {
    uint16_t x, y, width, height;
    uint32_t raw_offset, tile_offset, format; /* HTA1/HTA2: raw_offset/tile_offset; HTA3: index_offset */
    uint32_t sig_crc32, sig_fnv1a;            /* HTA3: compact signature of BE16 source words */
    uint16_t cols, rows;                      /* HTA3: tile grid dims (or 0 for palettes) */
} AtlasAsset;

typedef struct {
    uint32_t offset;
    uint16_t comp_size;
    uint16_t uncomp_size;
} PoolEntry;

static AtlasAsset *assets;
static int16_t *asset_next;
static int16_t asset_buckets[ASSET_HASH_SIZE];
static PoolEntry *tile_pool;
static PoolEntry *pal_pool;
static unsigned unique_tile_count;
static unsigned unique_pal_count;
static uint32_t atlas_flags;
static bool is_hta3;

/* Fast lookup filters: avoid scanning or hashing on misses (critical for F2 throughput). */
static uint32_t s_crc_table[256];
static uint32_t s_atlas_tile_y[16];
static uint32_t s_atlas_pal_y[16];
static uint8_t s_atlas_fmt_mask;

static struct {
    const AtlasAsset *asset;
    bool materialized;
} active[ACTIVE_ASSETS];
static uint32_t s_active_slot_mask;
static uint32_t s_active_tile_y[16];
static uint8_t s_active_fmt_mask;
static uint8_t s_active_count;

static struct {
    const AtlasAsset *asset;
    bool valid;
} active_pals[ACTIVE_PALS];
static uint32_t s_active_pal_y[16];
static uint8_t s_active_pal_count;

/* Small ring cache for recently decoded HTA3 tiles (avoids repeated LZ4 work). */
static struct {
    bool valid;
    uint16_t tile_id;
    uint8_t data[TILE_BYTES] __attribute__((aligned(16)));
} s_tile_ring[TILE_RING_SLOTS];
static unsigned s_tile_ring_next;

static int atlas_file = DFS_ENOFILE;
static unsigned asset_count;
static bool initialized;

#ifdef HERC_TEXTURE_TRACE
static uint32_t s_bind_hits, s_bind_misses;
static uint32_t s_tile_hits, s_tile_misses;
static uint32_t s_pal_hits, s_pal_misses;

void herc_atlas_get_stats(uint32_t *bind_hits, uint32_t *bind_misses,
                          uint32_t *tile_hits, uint32_t *tile_misses,
                          uint32_t *pal_hits, uint32_t *pal_misses) {
    if (bind_hits) *bind_hits = s_bind_hits;
    if (bind_misses) *bind_misses = s_bind_misses;
    if (tile_hits) *tile_hits = s_tile_hits;
    if (tile_misses) *tile_misses = s_tile_misses;
    if (pal_hits) *pal_hits = s_pal_hits;
    if (pal_misses) *pal_misses = s_pal_misses;
}
#endif

static inline uint32_t asset_hash_rect(int x, int y, int width, int height) {
    uint32_t h = ((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u) ^
                 ((uint32_t)width * 83492791u) ^ ((uint32_t)height * 2654435761u);
    return (h ^ (h >> 16)) & ASSET_HASH_MASK;
}

static inline void mark_y_range(uint32_t bits[16], int y, int height) {
    if (height <= 0) return;
    int y0 = y < 0 ? 0 : y;
    int y1 = y + height;
    if (y1 > 512) y1 = 512;
    for (int r = y0; r < y1; ++r)
        bits[r >> 5] |= 1u << (r & 31);
}

static inline bool test_y_bit(const uint32_t bits[16], int y) {
    y &= 511;
    return (bits[y >> 5] & (1u << (y & 31))) != 0;
}

static inline bool test_y_range(const uint32_t bits[16], int y, int height) {
    if (height <= 0) return false;
    if (y < 0 || y + height > 512) return true;
    int w0 = y >> 5, w1 = (y + height - 1) >> 5;
    if (w0 == w1) {
        uint32_t shift = (uint32_t)(y & 31);
        uint32_t mask = (height >= 32) ? 0xFFFFFFFFu : (((1u << height) - 1u) << shift);
        return (bits[w0] & mask) != 0;
    }
    for (int w = w0; w <= w1; ++w) {
        uint32_t mask = 0xFFFFFFFFu;
        if (w == w0) mask = ~((1u << (y & 31)) - 1u);
        else if (w == w1) {
            int rem = (y + height) & 31;
            if (rem) mask = (1u << rem) - 1u;
        }
        if (bits[w] & mask) return true;
    }
    return false;
}

static void rebuild_active_masks(void) {
    memset(s_active_tile_y, 0, sizeof(s_active_tile_y));
    s_active_slot_mask = 0;
    s_active_fmt_mask = 0;
    s_active_count = 0;
    for (unsigned i = 0; i < ACTIVE_ASSETS; ++i) {
        const AtlasAsset *a = active[i].asset;
        if (!a) continue;
        s_active_slot_mask |= 1u << i;
        s_active_fmt_mask |= (uint8_t)(1u << a->format);
        ++s_active_count;
        if (!active[i].materialized)
            mark_y_range(s_active_tile_y, a->y, a->height);
    }
}

static void rebuild_active_pal_masks(void) {
    memset(s_active_pal_y, 0, sizeof(s_active_pal_y));
    s_active_pal_count = 0;
    for (unsigned i = 0; i < ACTIVE_PALS; ++i) {
        const AtlasAsset *p = active_pals[i].asset;
        if (!active_pals[i].valid || !p) continue;
        ++s_active_pal_count;
        mark_y_range(s_active_pal_y, p->y, 1);
    }
}

static void init_crc_table(void) {
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int b = 0; b < 8; ++b)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        s_crc_table[i] = c;
    }
}

static void build_asset_index(void) {
    for (unsigned i = 0; i < ASSET_HASH_SIZE; ++i) asset_buckets[i] = -1;
    memset(s_atlas_tile_y, 0, sizeof(s_atlas_tile_y));
    memset(s_atlas_pal_y, 0, sizeof(s_atlas_pal_y));
    s_atlas_fmt_mask = 0;
    for (unsigned i = 0; i < asset_count; ++i) {
        const AtlasAsset *a = &assets[i];
        uint32_t h = asset_hash_rect(a->x, a->y, a->width, a->height);
        asset_next[i] = asset_buckets[h];
        asset_buckets[h] = (int16_t)i;
        s_atlas_fmt_mask |= (uint8_t)(1u << a->format);
        if (a->format >= 3)
            mark_y_range(s_atlas_pal_y, a->y, 1);
        else
            mark_y_range(s_atlas_tile_y, a->y, a->height);
    }
}

static bool atlas_read(int offset, void *destination, int size) {
    return size >= 0 &&
           dfs_seek(atlas_file, offset, SEEK_SET) >= 0 &&
           dfs_read(destination, 1, size, atlas_file) == size;
}

static int align_tile_start(int value, int dimension) {
    return (value + dimension - 1) & -dimension;
}

/* Inline bounds-checked LZ4 block decompressor (no heap allocation). */
static bool lz4_decompress_block(const uint8_t *src, unsigned src_len,
                                 uint8_t *dst, unsigned dst_cap, unsigned *out_len) {
    unsigned ip = 0, op = 0;
    while (ip < src_len) {
        uint8_t token = src[ip++];
        unsigned lit_len = token >> 4;
        if (lit_len == 15) {
            uint8_t b;
            do {
                if (ip >= src_len) return false;
                b = src[ip++];
                lit_len += b;
            } while (b == 255);
        }
        if (ip + lit_len > src_len || op + lit_len > dst_cap)
            return false;
        if (lit_len) {
            memcpy(dst + op, src + ip, lit_len);
            ip += lit_len;
            op += lit_len;
        }
        if (ip >= src_len)
            break;
        if (ip + 2 > src_len)
            return false;
        unsigned offset = (unsigned)src[ip] | ((unsigned)src[ip + 1] << 8);
        ip += 2;
        if (offset == 0 || offset > op)
            return false;
        unsigned match_len = (token & 0x0Fu) + 4u;
        if ((token & 0x0Fu) == 15u) {
            uint8_t b;
            do {
                if (ip >= src_len) return false;
                b = src[ip++];
                match_len += b;
            } while (b == 255);
        }
        if (op + match_len > dst_cap)
            return false;
        unsigned ref = op - offset;
        for (unsigned i = 0; i < match_len; ++i)
            dst[op + i] = dst[ref + i];
        op += match_len;
    }
    if (out_len) *out_len = op;
    return true;
}

static inline void sig_update_word(uint32_t *crc, uint32_t *fnv, uint16_t word) {
    uint8_t hi = (uint8_t)(word >> 8);
    uint8_t lo = (uint8_t)(word & 0xFFu);
    *crc = (*crc >> 8) ^ s_crc_table[(*crc ^ hi) & 0xFFu];
    *crc = (*crc >> 8) ^ s_crc_table[(*crc ^ lo) & 0xFFu];
    *fnv = (*fnv ^ hi) * 16777619u;
    *fnv = (*fnv ^ lo) * 16777619u;
}

static void sig_guest_words(uint32_t source, unsigned word_count,
                            uint32_t *out_crc, uint32_t *out_fnv) {
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t fnv = 2166136261u;
    for (unsigned i = 0; i < word_count; ++i)
        sig_update_word(&crc, &fnv, n64_mem_read_u16(source + i * 2));
    *out_crc = ~crc;
    *out_fnv = fnv;
}

static void sig_host_words(const uint16_t *words, unsigned word_count,
                           uint32_t *out_crc, uint32_t *out_fnv) {
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t fnv = 2166136261u;
    for (unsigned i = 0; i < word_count; ++i)
        sig_update_word(&crc, &fnv, words[i]);
    *out_crc = ~crc;
    *out_fnv = fnv;
}

static bool pool_read(const PoolEntry *pe, void *output, unsigned expected_size) {
    if (pe->uncomp_size != expected_size || pe->comp_size == 0 || pe->comp_size > expected_size)
        return false;
    if (pe->comp_size == expected_size)
        return atlas_read((int)pe->offset, output, (int)expected_size);
    if (!(atlas_flags & HTA3_FLAG_LZ4))
        return false;
    uint8_t comp[TILE_BYTES] __attribute__((aligned(16)));
    if (pe->comp_size > sizeof(comp))
        return false;
    if (!atlas_read((int)pe->offset, comp, (int)pe->comp_size))
        return false;
    unsigned out_len = 0;
    return lz4_decompress_block(comp, pe->comp_size, (uint8_t *)output, expected_size, &out_len) &&
           out_len == expected_size;
}

static bool atlas_open_hta3(int size) {
    uint32_t h[5];
    if (size < (int)sizeof(h) || !atlas_read(0, h, sizeof(h)))
        return false;
    unsigned count = h[1];
    unsigned nt = h[2];
    unsigned np = h[3];
    atlas_flags = h[4];
    if (!count || count > 4096 || nt > 16384 || np > 4096)
        return false;

    unsigned assets_off = sizeof(h);
    unsigned tiles_off = assets_off + count * 24u;
    unsigned pals_off = tiles_off + nt * 8u;
    unsigned start = pals_off + np * 8u;
    if (start > (unsigned)size)
        return false;

    assets = calloc(count, sizeof(*assets));
    asset_next = calloc(count, sizeof(*asset_next));
    if (!assets || !asset_next) goto fail;
    if (nt) {
        tile_pool = calloc(nt, sizeof(*tile_pool));
        if (!tile_pool) goto fail;
    }
    if (np) {
        pal_pool = calloc(np, sizeof(*pal_pool));
        if (!pal_pool) goto fail;
    }

    for (unsigned i = 0; i < count; ++i) {
        struct {
            uint16_t x, y, width, height;
            uint32_t sig_crc32, sig_fnv1a, index_offset, format;
        } rec;
        if (!atlas_read((int)(assets_off + i * 24u), &rec, 24))
            goto fail;
        AtlasAsset *a = &assets[i];
        a->x = rec.x;
        a->y = rec.y;
        a->width = rec.width;
        a->height = rec.height;
        a->sig_crc32 = rec.sig_crc32;
        a->sig_fnv1a = rec.sig_fnv1a;
        a->tile_offset = rec.index_offset;
        a->format = rec.format;
        if (a->format > 4 || !a->width || !a->height || a->x >= 1024 || a->y >= 512)
            goto fail;
        if (a->format >= 3) {
            unsigned colors = a->format == 3 ? 16 : 256;
            if (a->height != 1 || a->width != colors || (a->x % 16) || a->tile_offset >= np)
                goto fail;
        } else {
            int bw = 16 << a->format, bh = 64 >> a->format;
            int end_x = a->x + a->width, end_y = a->y + a->height;
            int cols = (end_x - align_tile_start(a->x, bw)) / bw;
            int rows = (end_y - align_tile_start(a->y, bh)) / bh;
            if (end_x > 1024 || end_y > 512 || cols <= 0 || rows <= 0)
                goto fail;
            a->cols = (uint16_t)cols;
            a->rows = (uint16_t)rows;
            unsigned idx_bytes = (unsigned)cols * (unsigned)rows * 2u;
            if (a->tile_offset < start || a->tile_offset > (unsigned)size ||
                idx_bytes > (unsigned)size - a->tile_offset)
                goto fail;
        }
    }

    for (unsigned i = 0; i < nt; ++i) {
        if (!atlas_read((int)(tiles_off + i * 8u), &tile_pool[i], 8))
            goto fail;
        tile_pool[i].uncomp_size = TILE_BYTES;
        if (tile_pool[i].offset < start || tile_pool[i].offset > (unsigned)size ||
            tile_pool[i].comp_size > (unsigned)size - tile_pool[i].offset ||
            tile_pool[i].comp_size == 0 || tile_pool[i].comp_size > TILE_BYTES)
            goto fail;
    }

    for (unsigned i = 0; i < np; ++i) {
        if (!atlas_read((int)(pals_off + i * 8u), &pal_pool[i], 8))
            goto fail;
        if (pal_pool[i].offset < start || pal_pool[i].offset > (unsigned)size ||
            pal_pool[i].comp_size > (unsigned)size - pal_pool[i].offset ||
            (pal_pool[i].uncomp_size != 96 && pal_pool[i].uncomp_size != 1536) ||
            pal_pool[i].comp_size == 0 || pal_pool[i].comp_size > pal_pool[i].uncomp_size)
            goto fail;
    }

    asset_count = count;
    unique_tile_count = nt;
    unique_pal_count = np;
    is_hta3 = true;
    return true;

fail:
    free(assets); assets = NULL;
    free(asset_next); asset_next = NULL;
    free(tile_pool); tile_pool = NULL;
    free(pal_pool); pal_pool = NULL;
    return false;
}

static bool atlas_open_legacy(uint32_t magic, unsigned count, int size) {
    bool v1 = (magic == MAGIC_HTA1);
    if (!count || count > MAX_LEGACY_ASSETS)
        return false;
    unsigned record_size = v1 ? 16 : 20;
    unsigned start = 8u + count * record_size;
    if (start > (unsigned)size)
        return false;

    assets = calloc(count, sizeof(*assets));
    asset_next = calloc(count, sizeof(*asset_next));
    if (!assets || !asset_next) goto fail;
    for (unsigned i = 0; i < count; ++i) {
        struct {
            uint16_t x, y, width, height;
            uint32_t raw_offset, tile_offset, format;
        } rec;
        if (!atlas_read((int)(8u + i * record_size), &rec, (int)record_size))
            goto fail;
        if (v1) rec.format = 2;
        if (rec.format > 4 || !rec.width || !rec.height || rec.x >= 1024 || rec.y >= 512)
            goto fail;
        unsigned raw_bytes = (unsigned)rec.width * rec.height * 2u;
        unsigned cooked_bytes;
        if (rec.format >= 3) {
            unsigned colors = rec.format == 3 ? 16 : 256;
            if (rec.height != 1 || rec.width != colors || (rec.x % 16))
                goto fail;
            cooked_bytes = raw_bytes * 3u;
        } else {
            int bw = 16 << rec.format, bh = 64 >> rec.format;
            int end_x = rec.x + rec.width, end_y = rec.y + rec.height;
            int cols = (end_x - align_tile_start(rec.x, bw)) / bw;
            int rows = (end_y - align_tile_start(rec.y, bh)) / bh;
            if (end_x > 1024 || end_y > 512 || cols <= 0 || rows <= 0)
                goto fail;
            cooked_bytes = (unsigned)cols * (unsigned)rows * TILE_BYTES;
        }
        if (rec.raw_offset < start || rec.tile_offset < start ||
            rec.raw_offset > (unsigned)size || rec.tile_offset > (unsigned)size ||
            raw_bytes > (unsigned)size - rec.raw_offset ||
            cooked_bytes > (unsigned)size - rec.tile_offset)
            goto fail;
        AtlasAsset *a = &assets[i];
        a->x = rec.x; a->y = rec.y; a->width = rec.width; a->height = rec.height;
        a->raw_offset = rec.raw_offset; a->tile_offset = rec.tile_offset; a->format = rec.format;
    }
    asset_count = count;
    is_hta3 = false;
    return true;

fail:
    free(assets); assets = NULL;
    free(asset_next); asset_next = NULL;
    return false;
}

static bool atlas_open(void) {
    if (initialized) return asset_count != 0;
    initialized = true;
    init_crc_table();
    atlas_file = dfs_open("/texture_atlas.bin");
    if (atlas_file < 0) return false;

    uint32_t header[2];
    int size = dfs_size(atlas_file);
    if (size < (int)sizeof(header) || !atlas_read(0, header, sizeof(header)))
        goto invalid;
    bool ok = false;
    if (header[0] == MAGIC_HTA3)
        ok = atlas_open_hta3(size);
    else if (header[0] == MAGIC_HTA1 || header[0] == MAGIC_HTA2)
        ok = atlas_open_legacy(header[0], header[1], size);
    if (ok) {
        build_asset_index();
#ifdef HERC_TEXTURE_TRACE
        debugf("[ATLAS] opened %s: assets=%u unique_tiles=%u unique_pals=%u bytes=%d\n",
               is_hta3 ? "HTA3" : "legacy", asset_count, unique_tile_count, unique_pal_count, size);
#endif
        return true;
    }

invalid:
    dfs_close(atlas_file);
    atlas_file = DFS_ENOFILE;
    return false;
}

static bool hta3_fetch_tile(const AtlasAsset *asset, unsigned tile_index, void *output) {
    uint16_t id;
    if (!atlas_read((int)(asset->tile_offset + tile_index * 2u), &id, 2) || id >= unique_tile_count)
        return false;
    for (unsigned i = 0; i < TILE_RING_SLOTS; ++i) {
        if (s_tile_ring[i].valid && s_tile_ring[i].tile_id == id) {
            memcpy(output, s_tile_ring[i].data, TILE_BYTES);
            return true;
        }
    }
    if (!pool_read(&tile_pool[id], output, TILE_BYTES))
        return false;
    unsigned slot = s_tile_ring_next;
    s_tile_ring_next = (s_tile_ring_next + 1u) & (TILE_RING_SLOTS - 1u);
    memcpy(s_tile_ring[slot].data, output, TILE_BYTES);
    s_tile_ring[slot].tile_id = id;
    s_tile_ring[slot].valid = true;
    return true;
}

static uint16_t uncooked_word(uint16_t cooked, unsigned format) {
    if (format == 0) {
        return (uint16_t)(((cooked & 0xF000u) >> 12) | ((cooked & 0x0F00u) >> 4) |
                          ((cooked & 0x00F0u) << 4)  | ((cooked & 0x000Fu) << 12));
    }
    if (format == 1) {
        return (uint16_t)((cooked >> 8) | (cooked << 8));
    }
    if (cooked == 0) return 0;
    return (uint16_t)(((cooked & 0x003Eu) << 9) | ((cooked & 0x07C0u) >> 1) | ((cooked & 0xF800u) >> 11));
}

static uint16_t uncooked_palette_word(uint16_t rgba, uint16_t stp) {
    uint16_t c15 = rgba ? (uint16_t)(((rgba & 0x003Eu) << 9) | ((rgba & 0x07C0u) >> 1) | ((rgba & 0xF800u) >> 11)) : 0;
    return stp ? (uint16_t)(c15 | 0x8000u) : c15;
}

bool herc_atlas_rect_shadowed(int x, int y, int width, int height) {
    (void)x;
    if ((s_active_count | s_active_pal_count) == 0) return false;
    if (s_active_count && test_y_range(s_active_tile_y, y, height)) return true;
    if (s_active_pal_count && test_y_range(s_active_pal_y, y, height)) return true;
    return false;
}

/* Raw readers use the active upload only when they touch an atlas region. */
void herc_atlas_prepare_shadow(int x, int y, int width, int height, bool write) {
    if (width <= 0 || height <= 0) return;
    if ((s_active_count | s_active_pal_count) == 0) return;
    bool wraps = x < 0 || y < 0 || width > 1024 - x || height > 512 - y;

    if (write && s_active_pal_count && (wraps || test_y_range(s_active_pal_y, y, height))) {
        bool changed = false;
        for (unsigned i = 0; i < ACTIVE_PALS; ++i) {
            const AtlasAsset *p = active_pals[i].asset;
            if (!active_pals[i].valid || !p) continue;
            int right = p->x + p->width;
            int bottom = p->y + 1;
            if (wraps || !(x >= right || x + width <= p->x || y >= bottom || y + height <= p->y)) {
                active_pals[i].valid = false;
                changed = true;
            }
        }
        if (changed) rebuild_active_pal_masks();
    }

    if (!s_active_count) return;
    bool changed_active = false;
    uint32_t mask = s_active_slot_mask;
    while (mask) {
        unsigned i = (unsigned)__builtin_ctz(mask);
        mask &= mask - 1u;
        const AtlasAsset *asset = active[i].asset;
        if (!asset) continue;
        int right = asset->x + asset->width;
        int bottom = asset->y + asset->height;
        if (!wraps && (x >= right || x + width <= asset->x || y >= bottom || y + height <= asset->y))
            continue;

        bool replaced = write && !wraps && x <= asset->x && y <= asset->y &&
                        x + width >= right && y + height >= bottom;
        if (!active[i].materialized && !replaced) {
            if (!is_hta3) {
                int row_bytes = asset->width * 2;
                uint16_t words[1024] __attribute__((aligned(16)));
                for (unsigned row = 0; row < asset->height; ++row) {
                    bool loaded = atlas_read((int)(asset->raw_offset + row * row_bytes), words, row_bytes);
                    assertf(loaded, "texture atlas: failed to recover an active upload");
                    if (loaded) herc_texture_write_span(asset->x, asset->y + (int)row, asset->width, words);
                }
            } else {
                int bw = 16 << asset->format, bh = 64 >> asset->format;
                int left = align_tile_start(asset->x, bw);
                int top = align_tile_start(asset->y, bh);
                uint16_t tile[TILE_BYTES / 2] __attribute__((aligned(16)));
                uint16_t words[64];
                for (unsigned tr = 0; tr < asset->rows; ++tr) {
                    for (unsigned tc = 0; tc < asset->cols; ++tc) {
                        if (!hta3_fetch_tile(asset, tr * asset->cols + tc, tile))
                            continue;
                        for (int r = 0; r < bh; ++r) {
                            for (int c = 0; c < bw; ++c)
                                words[c] = uncooked_word(tile[r * bw + c], asset->format);
                            herc_texture_write_span(left + (int)tc * bw, top + (int)tr * bh + r, bw, words);
                        }
                    }
                }
            }
            active[i].materialized = true;
            changed_active = true;
#ifdef HERC_TEXTURE_TRACE
            debugf("[ATLAS] shadow %u %u\n", asset->x, asset->y);
#endif
        }
        if (write) {
            active[i].asset = NULL;
            changed_active = true;
        }
    }
    if (changed_active) rebuild_active_masks();
}

static bool atlas_matches_legacy(const AtlasAsset *asset, uint32_t source) {
    uint16_t words[256] __attribute__((aligned(16)));
    unsigned bytes = (unsigned)asset->width * asset->height * 2;
    for (unsigned i = 0; i < bytes; i += sizeof(words)) {
        unsigned size = bytes - i < sizeof(words) ? bytes - i : sizeof(words);
        if (!atlas_read((int)(asset->raw_offset + i), words, (int)size)) return false;
        for (unsigned j = 0; j < size; j += 2) {
            if (words[j / 2] != n64_mem_read_u16(source + i + j))
                return false;
        }
    }
    return true;
}

static bool atlas_bind_slot(const AtlasAsset *asset) {
    int free_slot = -1;
    for (unsigned slot = 0; slot < ACTIVE_ASSETS; ++slot) {
        if (active[slot].asset &&
            active[slot].asset->x == asset->x && active[slot].asset->y == asset->y &&
            active[slot].asset->width == asset->width && active[slot].asset->height == asset->height) {
            active[slot].asset = asset;
            active[slot].materialized = false;
            rebuild_active_masks();
            return true;
        }
        if (!active[slot].asset && free_slot < 0)
            free_slot = (int)slot;
    }
    if (free_slot >= 0) {
        active[free_slot].asset = asset;
        active[free_slot].materialized = false;
        rebuild_active_masks();
        return true;
    }
    return false;
}

bool herc_atlas_bind(uint32_t source, int x, int y, int width, int height, int format) {
    if (!atlas_open()) {
#ifdef HERC_TEXTURE_TRACE
        ++s_bind_misses;
#endif
        return false;
    }
    if (height == 1 && (width == 16 || width == 256) && (x % 16) == 0 && format < 0) {
        if (herc_atlas_bind_clut(source, x, y, width))
            return true;
    }
    if ((format >= 0 && !(s_atlas_fmt_mask & (1u << format))) ||
        !test_y_range(s_atlas_tile_y, y, height)) {
#ifdef HERC_TEXTURE_TRACE
        ++s_bind_misses;
#endif
        return false;
    }
    int16_t idx = asset_buckets[asset_hash_rect(x, y, width, height)];
    bool have_sig = false;
    uint32_t crc = 0, fnv = 0;
    while (idx >= 0) {
        const AtlasAsset *asset = &assets[idx];
        idx = asset_next[idx];
#ifdef HERC_SWAP_RB
        if (asset->format == 2) continue;
#endif
        if (asset->format >= 3 || asset->x != x || asset->y != y ||
            asset->width != width || asset->height != height ||
            (format >= 0 && asset->format != (unsigned)format))
            continue;
        bool match;
        if (is_hta3) {
            if (!have_sig) {
                sig_guest_words(source, (unsigned)width * (unsigned)height, &crc, &fnv);
                have_sig = true;
            }
            match = (asset->sig_crc32 == crc && asset->sig_fnv1a == fnv);
        } else {
            match = atlas_matches_legacy(asset, source);
        }
        if (!match) continue;
        if (atlas_bind_slot(asset)) {
#ifdef HERC_TEXTURE_TRACE
            ++s_bind_hits;
            debugf("[ATLAS] bind fmt=%lu %d %d %d %d\n", (unsigned long)asset->format, x, y, width, height);
#endif
            return true;
        }
        break;
    }
#ifdef HERC_TEXTURE_TRACE
    ++s_bind_misses;
#endif
    return false;
}

bool herc_atlas_bind_clut(uint32_t source, int x, int y, int count) {
#ifdef HERC_SWAP_RB
    (void)source; (void)x; (void)y; (void)count;
    return false;
#else
    if (!atlas_open() || (count != 16 && count != 256) || (x % 16) != 0)
        return false;
    unsigned target_fmt = (count == 16) ? 3u : 4u;
    if (!(s_atlas_fmt_mask & (1u << target_fmt)) || !test_y_bit(s_atlas_pal_y, y))
        return false;
    int16_t idx = asset_buckets[asset_hash_rect(x, y, count, 1)];
    uint32_t crc = 0, fnv = 0;
    bool have_sig = false;
    while (idx >= 0) {
        const AtlasAsset *asset = &assets[idx];
        idx = asset_next[idx];
        if (asset->format != target_fmt || asset->x != x || asset->y != y || asset->width != count)
            continue;
        bool match;
        if (is_hta3) {
            if (!have_sig) {
                sig_guest_words(source, (unsigned)count, &crc, &fnv);
                have_sig = true;
            }
            match = (asset->sig_crc32 == crc && asset->sig_fnv1a == fnv);
        } else {
            match = atlas_matches_legacy(asset, source);
        }
        if (!match) continue;
        int free_slot = -1;
        for (unsigned s = 0; s < ACTIVE_PALS; ++s) {
            if (active_pals[s].valid && active_pals[s].asset &&
                active_pals[s].asset->x == x && active_pals[s].asset->y == y &&
                active_pals[s].asset->format == target_fmt) {
                active_pals[s].asset = asset;
#ifdef HERC_TEXTURE_TRACE
                ++s_bind_hits;
#endif
                return true;
            }
            if (!active_pals[s].valid && free_slot < 0) free_slot = (int)s;
        }
        if (free_slot >= 0) {
            active_pals[free_slot].asset = asset;
            active_pals[free_slot].valid = true;
            rebuild_active_pal_masks();
#ifdef HERC_TEXTURE_TRACE
            ++s_bind_hits;
#endif
            return true;
        }
        return false;
    }
    return false;
#endif
}

bool herc_atlas_read_tile(int x, int y, int format, void *output) {
    if (!s_active_count || !(s_active_fmt_mask & (1u << format)) || !test_y_bit(s_active_tile_y, y)) {
#ifdef HERC_TEXTURE_TRACE
        ++s_tile_misses;
#endif
        return false;
    }
    int bw = 16 << format, bh = 64 >> format;
    uint32_t mask = s_active_slot_mask;
    while (mask) {
        unsigned i = (unsigned)__builtin_ctz(mask);
        mask &= mask - 1u;
        const AtlasAsset *asset = active[i].asset;
        if (!asset || asset->format != (unsigned)format) continue;
        int left = align_tile_start(asset->x, bw);
        int top = align_tile_start(asset->y, bh);
        int right = asset->x + asset->width;
        int bottom = asset->y + asset->height;
        if (x >= left && y >= top && x + bw <= right && y + bh <= bottom) {
            unsigned tile = (unsigned)((y - top) / bh) * (unsigned)((right - left) / bw) + (unsigned)((x - left) / bw);
            bool ok = is_hta3 ? hta3_fetch_tile(asset, tile, output)
                              : atlas_read((int)(asset->tile_offset + tile * TILE_BYTES), output, TILE_BYTES);
#ifdef HERC_TEXTURE_TRACE
            if (ok) {
                ++s_tile_hits;
                debugf("[ATLAS] tile %d %d format=%d\n", x, y, format);
            } else {
                ++s_tile_misses;
            }
#endif
            return ok;
        }
    }
#ifdef HERC_TEXTURE_TRACE
    ++s_tile_misses;
#endif
    return false;
}

static bool fetch_palette_data(const AtlasAsset *asset, uint16_t *output) {
    unsigned expected = (unsigned)asset->width * 6u;
    if (is_hta3)
        return pool_read(&pal_pool[asset->tile_offset], output, expected);
    return atlas_read((int)asset->tile_offset, output, (int)expected);
}

/* Merge requested words from active uploads (and palettes) without requiring raw bytes in ROM. */
void herc_atlas_read_words(int x, int y, unsigned count, uint16_t *output) {
    herc_texture_read_span(x, y, (int)count, output);
    if (__builtin_expect((s_active_count | s_active_pal_count) == 0, 0))
        return;
    x &= 1023;
    y &= 511;
    bool hit_tile = s_active_count && test_y_bit(s_active_tile_y, y);
    bool hit_pal = s_active_pal_count && test_y_bit(s_active_pal_y, y);
    if (!hit_tile && !hit_pal)
        return;

    while (count) {
        unsigned width = count < (unsigned)(1024 - x) ? count : (unsigned)(1024 - x);
        if (hit_tile) {
            uint32_t mask = s_active_slot_mask;
            while (mask) {
                unsigned i = (unsigned)__builtin_ctz(mask);
                mask &= mask - 1u;
                const AtlasAsset *asset = active[i].asset;
                if (!asset || active[i].materialized || y < asset->y || y >= asset->y + asset->height)
                    continue;
                int left = x > asset->x ? x : asset->x;
                int right = x + (int)width < asset->x + asset->width ? x + (int)width : asset->x + asset->width;
                if (left >= right) continue;
                if (!is_hta3) {
                    unsigned offset = (unsigned)(y - asset->y) * asset->width + (unsigned)(left - asset->x);
                    bool read = atlas_read((int)(asset->raw_offset + offset * 2u), output + left - x, (right - left) * 2);
                    assertf(read, "texture atlas: failed to read part of an active upload");
                } else {
                    int bw = 16 << asset->format, bh = 64 >> asset->format;
                    int tleft = align_tile_start(asset->x, bw);
                    int ttop = align_tile_start(asset->y, bh);
                    int tright = tleft + (int)asset->cols * bw;
                    int tbottom = ttop + (int)asset->rows * bh;
                    if (y >= ttop && y < tbottom) {
                        unsigned tr = (unsigned)((y - ttop) / bh);
                        unsigned ry = (unsigned)((y - ttop) % bh);
                        uint16_t tile[TILE_BYTES / 2] __attribute__((aligned(16)));
                        for (int col = left; col < right; ++col) {
                            if (col < tleft || col >= tright) continue;
                            unsigned tc = (unsigned)((col - tleft) / bw);
                            unsigned rx = (unsigned)((col - tleft) % bw);
                            if (hta3_fetch_tile(asset, tr * asset->cols + tc, tile))
                                output[col - x] = uncooked_word(tile[ry * bw + rx], asset->format);
                        }
                    }
                }
            }
        }
        if (hit_pal) {
            for (unsigned i = 0; i < ACTIVE_PALS; ++i) {
                const AtlasAsset *p = active_pals[i].asset;
                if (!active_pals[i].valid || !p || y != p->y) continue;
                int left = x > p->x ? x : p->x;
                int right = x + (int)width < p->x + p->width ? x + (int)width : p->x + p->width;
                if (left >= right) continue;
                uint16_t cooked[256 * 3] __attribute__((aligned(16)));
                if (!fetch_palette_data(p, cooked)) continue;
                int n = p->width;
                for (int col = left; col < right; ++col) {
                    int idx = col - p->x;
                    output[col - x] = uncooked_palette_word(cooked[idx], cooked[2 * n + idx]);
                }
            }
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
            herc_atlas_read_words(x + col, y + row, (unsigned)count, words);
            for (int i = 0; i < count; ++i)
                n64_mem_write_u16(address + (uint32_t)i * 2u, words[i]);
            address += (uint32_t)count * 2u;
            col += count;
        }
    }
}

bool herc_atlas_get_bound_palette(int x, int y, int format, uint16_t *output) {
#ifdef HERC_SWAP_RB
    (void)x; (void)y; (void)format; (void)output;
    return false;
#else
    if (!s_active_pal_count || !test_y_bit(s_active_pal_y, y))
        return false;
    unsigned target_fmt = (unsigned)format + 3u;
    for (unsigned s = 0; s < ACTIVE_PALS; ++s) {
        const AtlasAsset *p = active_pals[s].asset;
        if (!active_pals[s].valid || !p || p->format != target_fmt || p->x != x || p->y != y)
            continue;
        bool loaded = fetch_palette_data(p, output);
#ifdef HERC_TEXTURE_TRACE
        if (loaded) {
            ++s_pal_hits;
            debugf("[ATLAS] bound-palette %d %d format=%d\n", x, y, format);
        }
#endif
        return loaded;
    }
    return false;
#endif
}

bool herc_atlas_read_palette(const uint16_t *row, int x, int y, int format, uint16_t *output) {
#ifdef HERC_SWAP_RB
    (void)row; (void)x; (void)y; (void)format; (void)output;
#else
    if (!atlas_open()) {
#ifdef HERC_TEXTURE_TRACE
        ++s_pal_misses;
#endif
        return false;
    }
    unsigned target_fmt = (unsigned)format + 3u;
    int width = (format == 0) ? 16 : 256;
    if (!(s_atlas_fmt_mask & (1u << target_fmt)) || !test_y_bit(s_atlas_pal_y, y)) {
#ifdef HERC_TEXTURE_TRACE
        ++s_pal_misses;
#endif
        return false;
    }
    int16_t idx = asset_buckets[asset_hash_rect(x, y, width, 1)];
    uint32_t crc = 0, fnv = 0;
    bool have_sig = false;
    while (idx >= 0) {
        const AtlasAsset *asset = &assets[idx];
        idx = asset_next[idx];
        if (asset->format != target_fmt || asset->x != x || asset->y != y)
            continue;
        bool match;
        if (is_hta3) {
            if (!have_sig) {
                sig_host_words(row, asset->width, &crc, &fnv);
                have_sig = true;
            }
            match = (asset->sig_crc32 == crc && asset->sig_fnv1a == fnv);
        } else {
            uint16_t words[256] __attribute__((aligned(16)));
            if (!atlas_read((int)asset->raw_offset, words, asset->width * 2)) continue;
            unsigned color = 0;
            while (color < asset->width && row[color] == words[color])
                ++color;
            match = (color == asset->width);
        }
        if (!match) continue;
        bool loaded = fetch_palette_data(asset, output);
#ifdef HERC_TEXTURE_TRACE
        if (loaded) {
            ++s_pal_hits;
            debugf("[ATLAS] palette %d %d format=%d\n", x, y, format);
        } else {
            ++s_pal_misses;
        }
#endif
        return loaded;
    }
#endif
#ifdef HERC_TEXTURE_TRACE
    ++s_pal_misses;
#endif
    return false;
}
