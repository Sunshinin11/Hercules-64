/* port/n64/include/herc_fs.h - Native file-ID filesystem and loader state API */
#ifndef HERC_FS_H
#define HERC_FS_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HERC_FS_MAGIC         0x4344504Bu /* "CDPK" */
#define HERC_FS_VERSION       2u
#define HERC_FS_SECTOR_SIZE   2048u
#define HERC_FS_MAX_CHUNKS    1350u
#define HERC_FS_MAX_FILES     312u
#define HERC_FS_NO_PACK_OFF   0xFFFFFFFFu

typedef enum {
    HERC_FILE_DATA    = 0,
    HERC_FILE_ENGINE  = 1,
    HERC_FILE_OVERLAY = 2,
    HERC_FILE_MOVIE   = 3,
    HERC_FILE_XA      = 4,
    HERC_FILE_SYSTEM  = 5,
} HercFileKind;

typedef struct {
    uint32_t lba;                /* Original disc LBA (adapter boundary only) */
    uint32_t sector_count;       /* Number of 2048-byte sectors */
    uint32_t byte_size;          /* Exact file byte length */
    uint32_t pack_sector_offset; /* Sector offset in cd_pack.bin, or HERC_FS_NO_PACK_OFF */
    uint8_t  file_kind;          /* HercFileKind */
    uint8_t  engine_id;          /* 0 = none, 1 = ENGINE1, 2 = ENGINE3, 3 = TITLE */
    uint8_t  level_id;           /* 0 = none, 1..11 = OV1..OV11 */
    uint8_t  reserved;
    const char *name;            /* Resolved NUL-terminated ISO path */
} HercFileInfo;

typedef struct {
    uint32_t chunks_decompressed;
    uint32_t decomp_bytes;
    uint32_t decomp_time_us;
    uint32_t copy_time_us;
    uint32_t seek_time_us;
    uint32_t lba_lookups;
    uint32_t lba_misses;
} HercFsStats;

/* Initialize filesystem from rom:/cd_index.bin (v2) and rom:/cd_pack.bin */
bool herc_fs_init(void);
bool herc_fs_is_ready(void);

/* File table queries (indexed by file_id: 0 .. herc_fs_file_count()-1) */
int herc_fs_file_count(void);
const HercFileInfo *herc_fs_file_info(int file_id);
int herc_fs_find_by_path(const char *path);
int herc_fs_find_by_image(uint32_t engine_id, uint32_t level_id);

/* Legacy PsyQ boundary translators (LBA -> file_id + sector_offset) */
int herc_fs_find_by_lba(uint32_t lba, uint32_t *out_sector_offset);
bool herc_fs_is_packed_gap(uint32_t lba);
uint32_t herc_fs_read_gap_sector(uint32_t lba, uint32_t guest_buf);
int herc_fs_find_movie_by_lba(uint32_t lba);
int herc_fs_find_xa_by_lba(uint32_t lba);

/* Native reads strictly by file_id (no raw LBA arithmetic) */
uint32_t herc_fs_read_file_sectors(int file_id, uint32_t sector_offset,
                                   uint32_t sector_count, uint32_t guest_buf);
uint32_t herc_fs_read_file_bytes(int file_id, uint32_t guest_buf, uint32_t max_bytes);
uint32_t herc_fs_read_host(int file_id, uint32_t sector_offset,
                           uint32_t sector_count, uint8_t *host_buf);

/* Telemetry */
void herc_fs_get_stats(HercFsStats *out);

/* --- Loader-decided active image API (implemented in overlays.c) --- */
void herc_loader_stage_image(int file_id, uint32_t engine_id, uint32_t level_id,
                             const char *name, uint32_t vram_base,
                             uint32_t src_addr, uint32_t byte_size);
bool herc_loader_commit_relocation(uint32_t dst, uint32_t src, uint32_t bytes);
void herc_loader_on_mem_write(uint32_t dst, uint32_t len);
bool herc_loader_activate_engine(uint32_t engine_id, uint32_t pc);
bool herc_loader_activate_overlay(uint32_t level_id, uint32_t pc);
bool herc_loader_sync_pending(uint32_t pc);
uint32_t herc_loader_pending_engine(void);
uint32_t herc_loader_pending_overlay(void);

#ifdef __cplusplus
}
#endif

#endif /* HERC_FS_H */
