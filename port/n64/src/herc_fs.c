/* port/n64/src/herc_fs.c - Native file-ID disc archive implementation */
#include <stdio.h>
#include <string.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_fs.h"
#include "image_signatures.h"

typedef struct {
    uint32_t comp_offset;
    uint16_t comp_size;
    uint16_t uncomp_size;
} FsChunkEntry;

#define HERC_FS_STRPOOL_MAX 3072u

static bool s_fs_ready = false;
static uint32_t s_total_sectors = 0;
static uint32_t s_chunk_sectors = 16;
static uint32_t s_chunk_count = 0;
static uint32_t s_file_count = 0;
static uint32_t s_packed_count = 0;
static uint32_t s_packed_base_lba = 0;

static FsChunkEntry s_chunks[HERC_FS_MAX_CHUNKS];
static HercFileInfo s_files[HERC_FS_MAX_FILES];
static char s_strpool[HERC_FS_STRPOOL_MAX];
static uint32_t s_strpool_size = 0;

static FILE *s_pack_file = NULL;
static uint8_t s_chunk_cache[64 * 1024] __attribute__((aligned(16)));
static int s_cached_chunk = -1;

static HercFsStats s_stats;

static inline uint32_t fs_rd_u32_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static inline uint16_t fs_rd_u16_be(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

bool herc_fs_init(void) {
    if (s_fs_ready) return true;

    FILE *f_idx = fopen("rom:/cd_index.bin", "rb");
    if (!f_idx) {
        HERR("[FS] Cannot open rom:/cd_index.bin!\n");
        return false;
    }

    uint8_t hdr[64];
    if (fread(hdr, 1, sizeof(hdr), f_idx) != sizeof(hdr)) {
        HERR("[FS] Failed to read cd_index.bin header!\n");
        fclose(f_idx);
        return false;
    }

    uint32_t magic       = fs_rd_u32_be(hdr + 0x00);
    uint32_t version     = fs_rd_u32_be(hdr + 0x04);
    uint32_t base_lba    = fs_rd_u32_be(hdr + 0x08);
    uint32_t total_sec   = fs_rd_u32_be(hdr + 0x0C);
    uint32_t chunk_sec   = fs_rd_u32_be(hdr + 0x10);
    uint32_t chunk_cnt   = fs_rd_u32_be(hdr + 0x14);
    uint32_t file_cnt    = fs_rd_u32_be(hdr + 0x18);
    uint32_t ftab_off    = fs_rd_u32_be(hdr + 0x1C);
    uint32_t spool_off   = fs_rd_u32_be(hdr + 0x20);
    uint32_t spool_sz    = fs_rd_u32_be(hdr + 0x24);

    if (magic != HERC_FS_MAGIC || version != HERC_FS_VERSION) {
        HERR("[FS] Invalid cd_index.bin magic/version: 0x%08lX v%lu (expected v%u)\n",
             (unsigned long)magic, (unsigned long)version, (unsigned)HERC_FS_VERSION);
        fclose(f_idx);
        return false;
    }

    if (chunk_sec == 0 || chunk_sec > 16 ||
        chunk_cnt == 0 || chunk_cnt > HERC_FS_MAX_CHUNKS ||
        total_sec > chunk_sec * chunk_cnt ||
        total_sec <= chunk_sec * (chunk_cnt - 1) ||
        base_lba > UINT32_MAX - total_sec ||
        file_cnt == 0 || file_cnt > HERC_FS_MAX_FILES ||
        ftab_off != 64u + chunk_cnt * 8u ||
        spool_off != ftab_off + file_cnt * 24u ||
        spool_sz == 0 || spool_sz > HERC_FS_STRPOOL_MAX) {
        HERR("[FS] Corrupt cd_index.bin header bounds!\n");
        fclose(f_idx);
        return false;
    }

    int pack_size = dfs_rom_size("/cd_pack.bin");
    if (pack_size <= 0) {
        HERR("[FS] Missing or empty rom:/cd_pack.bin!\n");
        fclose(f_idx);
        return false;
    }

    uint32_t prev_end = 0;
    for (uint32_t i = 0; i < chunk_cnt; i++) {
        uint8_t raw[8];
        if (fread(raw, 1, sizeof(raw), f_idx) != sizeof(raw)) {
            HERR("[FS] Truncated chunk table at %lu\n", (unsigned long)i);
            fclose(f_idx);
            return false;
        }
        FsChunkEntry *ce = &s_chunks[i];
        ce->comp_offset = fs_rd_u32_be(raw + 0);
        ce->comp_size   = fs_rd_u16_be(raw + 4);
        ce->uncomp_size = fs_rd_u16_be(raw + 6);

        uint32_t rem = total_sec - i * chunk_sec;
        uint32_t sec = rem < chunk_sec ? rem : chunk_sec;
        if (!ce->comp_size || ce->uncomp_size != sec * HERC_FS_SECTOR_SIZE ||
            ce->comp_offset < prev_end || ce->comp_offset > (uint32_t)pack_size ||
            ce->comp_size > (uint32_t)pack_size - ce->comp_offset) {
            HERR("[FS] Invalid chunk entry %lu\n", (unsigned long)i);
            fclose(f_idx);
            return false;
        }
        prev_end = ce->comp_offset + ce->comp_size;
    }

    uint16_t name_offs[HERC_FS_MAX_FILES];
    uint32_t packed_count = 0;
    uint32_t prev_packed_end = base_lba;
    bool seen_unpacked = false;
    uint32_t n_eng = 0, n_ov = 0, n_mv = 0, n_xa = 0;
    for (uint32_t i = 0; i < file_cnt; i++) {
        uint8_t raw[24];
        if (fread(raw, 1, sizeof(raw), f_idx) != sizeof(raw)) {
            HERR("[FS] Truncated file table at %lu\n", (unsigned long)i);
            fclose(f_idx);
            return false;
        }
        HercFileInfo *fi = &s_files[i];
        fi->lba                = fs_rd_u32_be(raw + 0x00);
        fi->sector_count       = fs_rd_u32_be(raw + 0x04);
        fi->byte_size          = fs_rd_u32_be(raw + 0x08);
        fi->pack_sector_offset = fs_rd_u32_be(raw + 0x0C);
        name_offs[i]           = fs_rd_u16_be(raw + 0x10);
        fi->file_kind          = raw[0x12];
        fi->engine_id          = raw[0x13];
        fi->level_id           = raw[0x14];
        fi->reserved           = 0;
        fi->name               = NULL;

        if (name_offs[i] >= spool_sz) {
            HERR("[FS] File %lu name_offset out of bounds\n", (unsigned long)i);
            fclose(f_idx);
            return false;
        }
        if (fi->pack_sector_offset != HERC_FS_NO_PACK_OFF) {
            if (seen_unpacked ||
                fi->pack_sector_offset > total_sec ||
                fi->sector_count > total_sec - fi->pack_sector_offset ||
                fi->lba != base_lba + fi->pack_sector_offset ||
                fi->lba < prev_packed_end) {
                HERR("[FS] File %lu out-of-order or invalid pack range (lba=%lu prev_end=%lu)\n",
                     (unsigned long)i, (unsigned long)fi->lba, (unsigned long)prev_packed_end);
                fclose(f_idx);
                return false;
            }
            prev_packed_end = fi->lba + fi->sector_count;
            packed_count++;
        } else {
            seen_unpacked = true;
        }
        if (fi->file_kind == HERC_FILE_ENGINE) n_eng++;
        else if (fi->file_kind == HERC_FILE_OVERLAY) n_ov++;
        else if (fi->file_kind == HERC_FILE_MOVIE) n_mv++;
        else if (fi->file_kind == HERC_FILE_XA) n_xa++;
    }

    if (fread(s_strpool, 1, spool_sz, f_idx) != spool_sz) {
        HERR("[FS] Truncated string pool!\n");
        fclose(f_idx);
        return false;
    }
    fclose(f_idx);

    s_strpool[spool_sz - 1] = '\0';
    for (uint32_t i = 0; i < file_cnt; i++) {
        s_files[i].name = s_strpool + name_offs[i];
    }

    s_pack_file = fopen("rom:/cd_pack.bin", "rb");
    if (!s_pack_file) {
        HERR("[FS] Cannot open rom:/cd_pack.bin!\n");
        return false;
    }

    s_packed_base_lba = base_lba;
    s_total_sectors = total_sec;
    s_chunk_sectors = chunk_sec;
    s_chunk_count = chunk_cnt;
    s_file_count = file_cnt;
    s_packed_count = packed_count;
    s_strpool_size = spool_sz;
    s_cached_chunk = -1;
    memset(&s_stats, 0, sizeof(s_stats));
    s_fs_ready = true;

    HERR("[FS] Index v2 ready: files=%lu (packed=%lu, eng=%lu, ov=%lu, mv=%lu, xa=%lu) chunks=%lu\n",
         (unsigned long)s_file_count, (unsigned long)s_packed_count,
         (unsigned long)n_eng, (unsigned long)n_ov,
         (unsigned long)n_mv, (unsigned long)n_xa,
         (unsigned long)s_chunk_count);
    (void)n_eng; (void)n_ov; (void)n_mv; (void)n_xa;
    return true;
}

bool herc_fs_is_ready(void) {
    return s_fs_ready;
}

int herc_fs_file_count(void) {
    return (int)s_file_count;
}

const HercFileInfo *herc_fs_file_info(int file_id) {
    if (!s_fs_ready || file_id < 0 || (uint32_t)file_id >= s_file_count)
        return NULL;
    return &s_files[file_id];
}

int herc_fs_find_by_path(const char *path) {
    if (!s_fs_ready || !path) return -1;
    for (uint32_t i = 0; i < s_file_count; i++) {
        if (s_files[i].name && strcmp(s_files[i].name, path) == 0)
            return (int)i;
    }
    return -1;
}

int herc_fs_find_by_image(uint32_t engine_id, uint32_t level_id) {
    if (!s_fs_ready) return -1;
    for (uint32_t i = 0; i < s_file_count; i++) {
        if (engine_id != 0 && s_files[i].file_kind == HERC_FILE_ENGINE &&
            s_files[i].engine_id == engine_id)
            return (int)i;
        if (level_id != 0 && s_files[i].file_kind == HERC_FILE_OVERLAY &&
            s_files[i].level_id == level_id)
            return (int)i;
    }
    return -1;
}

int herc_fs_find_by_lba(uint32_t lba, uint32_t *out_sector_offset) {
    if (!s_fs_ready) return -1;
    s_stats.lba_lookups++;
    /* Binary search over packed Form 1 entries (strictly sorted by LBA) */
    uint32_t lo = 0, hi = s_packed_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        const HercFileInfo *fi = &s_files[mid];
        if (lba < fi->lba) {
            hi = mid;
        } else if (lba >= fi->lba + fi->sector_count) {
            lo = mid + 1u;
        } else {
            if (out_sector_offset) *out_sector_offset = lba - fi->lba;
            return (int)mid;
        }
    }
    s_stats.lba_misses++;
    return -1;
}

bool herc_fs_is_packed_gap(uint32_t lba) {
    if (!s_fs_ready || s_packed_count == 0) return false;
    if (lba < s_packed_base_lba || lba >= s_packed_base_lba + s_total_sectors)
        return false;
    /* Only sectors strictly between packed files (ISO9660 directory/padding sectors) */
    uint32_t lo = 0, hi = s_packed_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        const HercFileInfo *fi = &s_files[mid];
        if (lba < fi->lba) {
            hi = mid;
        } else if (lba >= fi->lba + fi->sector_count) {
            lo = mid + 1u;
        } else {
            return false; /* Belongs to a real file */
        }
    }
    return true;
}

static int fs_find_kind_by_lba(uint32_t lba, uint8_t kind) {
    if (!s_fs_ready) return -1;
    for (uint32_t i = s_packed_count; i < s_file_count; i++) {
        const HercFileInfo *fi = &s_files[i];
        if (fi->file_kind != kind) continue;
        if (lba >= fi->lba && lba < fi->lba + fi->sector_count)
            return (int)i;
    }
    return -1;
}

int herc_fs_find_movie_by_lba(uint32_t lba) {
    return fs_find_kind_by_lba(lba, HERC_FILE_MOVIE);
}

int herc_fs_find_xa_by_lba(uint32_t lba) {
    return fs_find_kind_by_lba(lba, HERC_FILE_XA);
}

static uint32_t fs_read_pack_chunk(uint32_t pack_sec, uint32_t remaining,
                                   uint32_t guest_buf, uint8_t *host_buf) {
    uint32_t chunk_idx = pack_sec / s_chunk_sectors;
    uint32_t in_chunk  = pack_sec % s_chunk_sectors;
    if (chunk_idx >= s_chunk_count) return 0;

    if (s_cached_chunk != (int)chunk_idx) {
        if (!s_pack_file) return 0;
        uint32_t ts0 = TICKS_READ();
        if (fseek(s_pack_file, (long)s_chunks[chunk_idx].comp_offset, SEEK_SET) != 0)
            return 0;
        uint32_t ts1 = TICKS_READ();
        s_stats.seek_time_us += TICKS_TO_US(ts1 - ts0);

        int comp_sz = s_chunks[chunk_idx].comp_size;
        int buf_sz  = (int)sizeof(s_chunk_cache);
        uint32_t t0 = TICKS_READ();
        s_cached_chunk = -1;
        bool ok = asset_loadf_into(s_pack_file, &comp_sz, s_chunk_cache, &buf_sz);
        uint32_t t1 = TICKS_READ();
        s_stats.decomp_time_us += TICKS_TO_US(t1 - t0);
        s_stats.decomp_bytes   += s_chunks[chunk_idx].uncomp_size;
        s_stats.chunks_decompressed++;

        if (!ok || comp_sz != s_chunks[chunk_idx].uncomp_size) {
            HERR("[FS] Decompression failed for chunk %lu (got %d expected %u)\n",
                 (unsigned long)chunk_idx, comp_sz, (unsigned)s_chunks[chunk_idx].uncomp_size);
            return 0;
        }
        s_cached_chunk = (int)chunk_idx;
    }

    uint32_t avail = (s_chunks[chunk_idx].uncomp_size / HERC_FS_SECTOR_SIZE) - in_chunk;
    uint32_t count = remaining < avail ? remaining : avail;
    const uint8_t *src = s_chunk_cache + (in_chunk * HERC_FS_SECTOR_SIZE);

    uint32_t tc0 = TICKS_READ();
    if (host_buf) {
        memcpy(host_buf, src, count * HERC_FS_SECTOR_SIZE);
    } else {
        n64_copy_guest_disk_data(guest_buf, src, count * HERC_FS_SECTOR_SIZE);
    }
    uint32_t tc1 = TICKS_READ();
    s_stats.copy_time_us += TICKS_TO_US(tc1 - tc0);
    return count;
}

uint32_t herc_fs_read_gap_sector(uint32_t lba, uint32_t guest_buf) {
    if (!herc_fs_is_packed_gap(lba)) return 0;
    return fs_read_pack_chunk(lba - s_packed_base_lba, 1u, guest_buf, NULL);
}

static uint32_t lookup_overlay_vram_base(uint32_t level_id) {
    for (unsigned i = 0; i < NUM_OVERLAY_DESCRIPTORS; i++) {
        if (k_overlay_descriptors[i].level_id == level_id)
            return k_overlay_descriptors[i].vram_base;
    }
    return 0;
}

static void fs_notify_image_loaded(int file_id, const HercFileInfo *fi,
                                   uint32_t guest_buf, uint32_t bytes_read) {
    if (fi->file_kind == HERC_FILE_ENGINE) {
        if (bytes_read <= HERC_FS_SECTOR_SIZE) return;
        if (n64_mem_read_u32(guest_buf + 0) != 0x582D5350u || /* "PS-X" */
            n64_mem_read_u32(guest_buf + 4) != 0x45584520u)   /* "EXE " */
            return;
        uint32_t vram_base = n64_mem_read_u32(guest_buf + 24);
        uint32_t text_size = n64_mem_read_u32(guest_buf + 28);
        if (!text_size || text_size > bytes_read - HERC_FS_SECTOR_SIZE) return;
        herc_loader_stage_image(file_id, fi->engine_id, 0, fi->name,
                                vram_base, guest_buf + HERC_FS_SECTOR_SIZE, text_size);
    } else if (fi->file_kind == HERC_FILE_OVERLAY) {
        uint32_t vram_base = lookup_overlay_vram_base(fi->level_id);
        if (!vram_base || bytes_read < fi->byte_size) return;
        herc_loader_stage_image(file_id, 0, fi->level_id, fi->name,
                                vram_base, guest_buf, fi->byte_size);
    }
}

uint32_t herc_fs_read_file_sectors(int file_id, uint32_t sector_offset,
                                   uint32_t sector_count, uint32_t guest_buf) {
    const HercFileInfo *fi = herc_fs_file_info(file_id);
    if (!fi || fi->pack_sector_offset == HERC_FS_NO_PACK_OFF) return 0;
    if (sector_offset >= fi->sector_count) return 0;

    uint32_t max_sec = fi->sector_count - sector_offset;
    uint32_t to_read = sector_count < max_sec ? sector_count : max_sec;
    uint32_t transferred = 0;

    while (transferred < to_read) {
        uint32_t pack_sec = fi->pack_sector_offset + sector_offset + transferred;
        uint32_t count = fs_read_pack_chunk(pack_sec, to_read - transferred,
                                            guest_buf + transferred * HERC_FS_SECTOR_SIZE,
                                            NULL);
        if (!count) break;
        transferred += count;
    }

    if (transferred && sector_offset == 0) {
        fs_notify_image_loaded(file_id, fi, guest_buf, transferred * HERC_FS_SECTOR_SIZE);
    }
    return transferred;
}

uint32_t herc_fs_read_file_bytes(int file_id, uint32_t guest_buf, uint32_t max_bytes) {
    const HercFileInfo *fi = herc_fs_file_info(file_id);
    if (!fi || fi->pack_sector_offset == HERC_FS_NO_PACK_OFF) return 0;
    uint32_t sectors = (fi->byte_size + HERC_FS_SECTOR_SIZE - 1u) / HERC_FS_SECTOR_SIZE;
    uint32_t max_sec = max_bytes / HERC_FS_SECTOR_SIZE;
    if (sectors > max_sec) sectors = max_sec;
    uint32_t done = herc_fs_read_file_sectors(file_id, 0, sectors, guest_buf);
    uint32_t bytes = done * HERC_FS_SECTOR_SIZE;
    return bytes > fi->byte_size ? fi->byte_size : bytes;
}

uint32_t herc_fs_read_host(int file_id, uint32_t sector_offset,
                           uint32_t sector_count, uint8_t *host_buf) {
    const HercFileInfo *fi = herc_fs_file_info(file_id);
    if (!fi || !host_buf || fi->pack_sector_offset == HERC_FS_NO_PACK_OFF) return 0;
    if (sector_offset >= fi->sector_count) return 0;

    uint32_t max_sec = fi->sector_count - sector_offset;
    uint32_t to_read = sector_count < max_sec ? sector_count : max_sec;
    uint32_t transferred = 0;

    while (transferred < to_read) {
        uint32_t pack_sec = fi->pack_sector_offset + sector_offset + transferred;
        uint32_t count = fs_read_pack_chunk(pack_sec, to_read - transferred, 0,
                                            host_buf + transferred * HERC_FS_SECTOR_SIZE);
        if (!count) break;
        transferred += count;
    }
    return transferred;
}

void herc_fs_get_stats(HercFsStats *out) {
    if (out) *out = s_stats;
}
