/* port/n64/src/herc_sram.c - Persistent PS1 Memory Card filesystem on N64 SRAM (32 KiB) */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>

#ifdef HERC_SRAM_HOST_TEST
static uint8_t s_host_sram[32768];
static bool s_host_sram_present = true;
static bool s_host_sram_inited = false;
static void sram_init(void) { s_host_sram_inited = true; }
static int sram_detect(void) { return s_host_sram_inited && s_host_sram_present ? 32768 : -1; }
static int sram_read(void *dst, size_t offset, size_t len) {
    if (!s_host_sram_inited || offset + len > sizeof(s_host_sram)) return -1;
    memcpy(dst, s_host_sram + offset, len);
    return (int)len;
}
static int sram_write(const void *src, size_t offset, size_t len) {
    if (!s_host_sram_inited || offset + len > sizeof(s_host_sram)) return -1;
    memcpy(s_host_sram + offset, src, len);
    return (int)len;
}
#define CARD_LOG(...) printf(__VA_ARGS__)
#else
#include <libdragon.h>
#include <sram.h>
#include "n64_rt.h"
#ifdef HERC_CARD_AUDIT
#define CARD_LOG(...) debugf(__VA_ARGS__)
#else
#define CARD_LOG(...) HLOG(__VA_ARGS__)
#endif
#endif

#define HERC_SRAM_SIZE         32768u
#define HERC_SRAM_MAGIC        0x48435356u /* "HCSV" */
#define HERC_SRAM_VERSION      1u
#define HERC_SRAM_HDR_OFFSET   0x0000u
#define HERC_SRAM_HDR_SIZE     0x0040u /* 64 bytes */
#define HERC_SRAM_DIR_OFFSET   0x0040u
#define HERC_SRAM_ENTRY_SIZE   0x0040u /* 64 bytes */
#define HERC_SRAM_MAX_FILES    15u     /* PS1 Memory Card slot count */
#define HERC_SRAM_DATA_OFFSET  0x0400u /* 64 + 15*64 = 1024 */
#define HERC_SRAM_CHUNK_SIZE   1024u
#define HERC_SRAM_CHUNK_COUNT  31u     /* (32768 - 1024) / 1024 */
#define HERC_SRAM_NAME_MAX     24u
#define HERC_SRAM_MAX_FDS      8

#define PSX_O_RDONLY  0x0001u
#define PSX_O_WRONLY  0x0002u
#define PSX_O_CREAT   0x0200u

typedef struct {
    bool in_use;
    int entry_idx;
    uint32_t flags;
    uint32_t offset;
    bool dirty;
} HercSramFd;

typedef struct {
    char name[20];
    uint32_t attr;
    uint32_t size;
    uint32_t head;
} HercSramDirEntry;

static uint8_t s_img[HERC_SRAM_SIZE] __attribute__((aligned(16)));
static bool s_inited = false;
static bool s_present = false;
static HercSramFd s_fds[HERC_SRAM_MAX_FDS];
static char s_find_pattern[HERC_SRAM_NAME_MAX];
static int s_find_cursor = -1;

/* --- Portable big-endian serialization helpers --- */
static inline uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static inline void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v);
}

/* --- IEEE 802.3 CRC32 --- */
static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc;
}

static uint32_t crc32_calc(const uint8_t *data, size_t len) {
    return ~crc32_update(0xFFFFFFFFu, data, len);
}

static uint32_t compute_metadata_crc(void) {
    uint32_t crc = 0xFFFFFFFFu;
    crc = crc32_update(crc, s_img + HERC_SRAM_HDR_OFFSET, HERC_SRAM_HDR_SIZE - 4u);
    crc = crc32_update(crc, s_img + HERC_SRAM_DIR_OFFSET, HERC_SRAM_MAX_FILES * HERC_SRAM_ENTRY_SIZE);
    return ~crc;
}

static inline uint8_t *entry_ptr(int idx) {
    return s_img + HERC_SRAM_DIR_OFFSET + (size_t)idx * HERC_SRAM_ENTRY_SIZE;
}

static inline uint8_t *chunk_ptr(uint32_t chunk_idx) {
    return s_img + HERC_SRAM_DATA_OFFSET + (size_t)chunk_idx * HERC_SRAM_CHUNK_SIZE;
}

static bool commit_metadata(void) {
    if (!s_present) return false;
    uint32_t seq = rd_be32(s_img + 0x20) + 1u;
    wr_be32(s_img + 0x20, seq);
    uint32_t crc = compute_metadata_crc();
    wr_be32(s_img + 0x3C, crc);
    int wr = sram_write(s_img, 0, HERC_SRAM_DATA_OFFSET);
    if (wr != (int)HERC_SRAM_DATA_OFFSET) {
        CARD_LOG("[CARD] ERROR: sram_write metadata failed (%d)\n", wr);
        return false;
    }
    CARD_LOG("[CARD] metadata committed seq=%lu crc=0x%08lX\n",
             (unsigned long)seq, (unsigned long)crc);
    return true;
}

static bool commit_data_range(uint32_t start_chunk, uint32_t chunk_count) {
    if (!s_present || start_chunk >= HERC_SRAM_CHUNK_COUNT ||
        chunk_count == 0 || start_chunk + chunk_count > HERC_SRAM_CHUNK_COUNT) {
        return false;
    }
    size_t off = HERC_SRAM_DATA_OFFSET + (size_t)start_chunk * HERC_SRAM_CHUNK_SIZE;
    size_t len = (size_t)chunk_count * HERC_SRAM_CHUNK_SIZE;
    int wr = sram_write(s_img + off, off, len);
    if (wr != (int)len) {
        CARD_LOG("[CARD] ERROR: sram_write data failed off=0x%lX len=%lu (%d)\n",
                 (unsigned long)off, (unsigned long)len, wr);
        return false;
    }
    return true;
}

static bool validate_mounted_image(void) {
    if (rd_be32(s_img + 0x00) != HERC_SRAM_MAGIC) return false;
    if (rd_be32(s_img + 0x04) != HERC_SRAM_VERSION) return false;
    if (rd_be32(s_img + 0x08) != HERC_SRAM_SIZE) return false;
    if (rd_be32(s_img + 0x0C) != HERC_SRAM_MAX_FILES) return false;
    if (rd_be32(s_img + 0x10) != HERC_SRAM_CHUNK_SIZE) return false;
    if (rd_be32(s_img + 0x14) != HERC_SRAM_CHUNK_COUNT) return false;

    uint32_t stored_crc = rd_be32(s_img + 0x3C);
    uint32_t calc_crc = compute_metadata_crc();
    if (stored_crc != calc_crc) {
        CARD_LOG("[CARD] header CRC mismatch: stored=0x%08lX calc=0x%08lX\n",
                 (unsigned long)stored_crc, (unsigned long)calc_crc);
        return false;
    }
    /* Verify directory entry bounds and bitmap consistency */
    uint32_t seen_files = 0;
    uint32_t used_mask = 0;
    for (int i = 0; i < (int)HERC_SRAM_MAX_FILES; i++) {
        const uint8_t *e = entry_ptr(i);
        if (e[0] == 0) continue;
        if (e[0] != 1) return false;
        uint8_t sc = e[1];
        uint8_t cc = e[2];
        if (sc >= HERC_SRAM_CHUNK_COUNT || cc == 0 || sc + cc > HERC_SRAM_CHUNK_COUNT)
            return false;
        uint32_t cap = rd_be32(e + 0x0C);
        uint32_t bsz = rd_be32(e + 0x08);
        if (cap != (uint32_t)cc * HERC_SRAM_CHUNK_SIZE || bsz > cap) return false;
        for (uint32_t k = 0; k < cc; k++) {
            uint32_t bit = 1u << (sc + k);
            if (used_mask & bit) return false;
            used_mask |= bit;
        }
        seen_files++;
    }
    if (seen_files != rd_be32(s_img + 0x18)) return false;
    if (used_mask != rd_be32(s_img + 0x24)) return false;
    return true;
}

bool herc_sram_format(void);

bool herc_sram_init(void) {
    if (s_inited) return s_present;
    s_inited = true;
    memset(s_fds, 0, sizeof(s_fds));
    s_find_cursor = -1;

    sram_init();
    int det = sram_detect();
    if (det < (int)HERC_SRAM_SIZE) {
        s_present = false;
        CARD_LOG("[CARD] SRAM not detected (ret=%d)\n", det);
        return false;
    }
    s_present = true;

    int rd = sram_read(s_img, 0, HERC_SRAM_SIZE);
    if (rd != (int)HERC_SRAM_SIZE) {
        CARD_LOG("[CARD] ERROR: sram_read failed (%d)\n", rd);
        s_present = false;
        return false;
    }

    if (!validate_mounted_image()) {
        CARD_LOG("[CARD] Virgin or corrupt SRAM detected -> auto-formatting\n");
        return herc_sram_format();
    }

    CARD_LOG("[CARD] SRAM mounted OK: files=%lu fmt=%lu seq=%lu crc=0x%08lX\n",
             (unsigned long)rd_be32(s_img + 0x18),
             (unsigned long)rd_be32(s_img + 0x1C),
             (unsigned long)rd_be32(s_img + 0x20),
             (unsigned long)rd_be32(s_img + 0x3C));
    return true;
}

bool herc_sram_present(void) {
    if (!s_inited) herc_sram_init();
    return s_present;
}

bool herc_sram_format(void) {
    if (!herc_sram_present()) return false;
    uint32_t prev_fmt = (rd_be32(s_img + 0x00) == HERC_SRAM_MAGIC) ? rd_be32(s_img + 0x1C) : 0u;
    memset(s_img, 0, sizeof(s_img));
    memset(s_fds, 0, sizeof(s_fds));
    s_find_cursor = -1;

    wr_be32(s_img + 0x00, HERC_SRAM_MAGIC);
    wr_be32(s_img + 0x04, HERC_SRAM_VERSION);
    wr_be32(s_img + 0x08, HERC_SRAM_SIZE);
    wr_be32(s_img + 0x0C, HERC_SRAM_MAX_FILES);
    wr_be32(s_img + 0x10, HERC_SRAM_CHUNK_SIZE);
    wr_be32(s_img + 0x14, HERC_SRAM_CHUNK_COUNT);
    wr_be32(s_img + 0x18, 0u);
    wr_be32(s_img + 0x1C, prev_fmt + 1u);
    wr_be32(s_img + 0x20, 0u);
    wr_be32(s_img + 0x24, 0u);

    /* Clear data pool on SRAM and commit header+directory */
    uint32_t crc = compute_metadata_crc();
    wr_be32(s_img + 0x3C, crc);
    wr_be32(s_img + 0x20, 1u);
    wr_be32(s_img + 0x3C, compute_metadata_crc());
    int wr = sram_write(s_img, 0, HERC_SRAM_SIZE);
    if (wr != (int)HERC_SRAM_SIZE) {
        CARD_LOG("[CARD] ERROR: format sram_write failed (%d)\n", wr);
        return false;
    }
    CARD_LOG("[CARD] SRAM formatted (fmt=%lu, crc=0x%08lX)\n",
             (unsigned long)(prev_fmt + 1u), (unsigned long)rd_be32(s_img + 0x3C));
    return true;
}

static const char *strip_bu00(const char *path) {
    if (!path) return NULL;
    if (strncmp(path, "bu00:", 5) == 0 || strncmp(path, "BU00:", 5) == 0)
        return path + 5;
    /* Reject bu10: (slot 2) and unknown device prefixes */
    return NULL;
}

static int find_entry_by_name(const char *name) {
    for (int i = 0; i < (int)HERC_SRAM_MAX_FILES; i++) {
        const uint8_t *e = entry_ptr(i);
        if (e[0] == 1 && strncmp((const char *)(e + 0x18), name, HERC_SRAM_NAME_MAX - 1) == 0)
            return i;
    }
    return -1;
}

static int find_free_entry(void) {
    for (int i = 0; i < (int)HERC_SRAM_MAX_FILES; i++) {
        if (entry_ptr(i)[0] == 0) return i;
    }
    return -1;
}

static int alloc_chunks(uint32_t need) {
    if (need == 0 || need > HERC_SRAM_CHUNK_COUNT) return -1;
    uint32_t bitmap = rd_be32(s_img + 0x24);
    uint32_t run = 0;
    for (uint32_t i = 0; i < HERC_SRAM_CHUNK_COUNT; i++) {
        if ((bitmap & (1u << i)) == 0) {
            run++;
            if (run == need) {
                uint32_t start = i + 1u - need;
                for (uint32_t k = 0; k < need; k++) bitmap |= (1u << (start + k));
                wr_be32(s_img + 0x24, bitmap);
                return (int)start;
            }
        } else {
            run = 0;
        }
    }
    return -1;
}

static void free_chunks(uint32_t start, uint32_t count) {
    uint32_t bitmap = rd_be32(s_img + 0x24);
    for (uint32_t k = 0; k < count && (start + k) < HERC_SRAM_CHUNK_COUNT; k++) {
        bitmap &= ~(1u << (start + k));
    }
    wr_be32(s_img + 0x24, bitmap);
}

static bool match_pattern(const char *pattern, const char *name) {
    if (!pattern || pattern[0] == '\0') return false;
    while (*pattern && *name) {
        if (*pattern == '*') {
            pattern++;
            if (!*pattern) return true;
            while (*name) {
                if (match_pattern(pattern, name)) return true;
                name++;
            }
            return false;
        }
        if (*pattern != '?' && *pattern != *name) return false;
        pattern++;
        name++;
    }
    while (*pattern == '*') pattern++;
    return (*pattern == '\0' && *name == '\0');
}

static bool verify_entry_crc(int idx) {
    const uint8_t *e = entry_ptr(idx);
    uint32_t bsz = rd_be32(e + 0x08);
    uint32_t stored = rd_be32(e + 0x10);
    uint32_t calc = crc32_calc(chunk_ptr(e[1]), bsz);
    if (stored != calc) {
        CARD_LOG("[CARD] ERROR: payload CRC mismatch on '%s': stored=0x%08lX calc=0x%08lX\n",
                 (const char *)(e + 0x18), (unsigned long)stored, (unsigned long)calc);
        return false;
    }
    return true;
}

int herc_sram_open(const char *path, uint32_t flags) {
    if (!herc_sram_present()) return -1;
    const char *name = strip_bu00(path);
    if (!name || name[0] == '\0') {
        CARD_LOG("[CARD] open('%s', 0x%lX) -> invalid device/name\n", path ? path : "NULL", (unsigned long)flags);
        return -1;
    }

    int fd = -1;
    for (int i = 0; i < HERC_SRAM_MAX_FDS; i++) {
        if (!s_fds[i].in_use) { fd = i; break; }
    }
    if (fd < 0) return -1;

    int idx = find_entry_by_name(name);
    if (flags & PSX_O_CREAT) {
        if (idx >= 0) {
            /* Match PS1 BIOS: creating an existing file fails with -1 */
            CARD_LOG("[CARD] open('%s', CREAT 0x%lX) -> already exists (-1)\n", path, (unsigned long)flags);
            return -1;
        }
        idx = find_free_entry();
        if (idx < 0) {
            CARD_LOG("[CARD] open('%s', CREAT) -> directory full (-1)\n", path);
            return -1;
        }
        uint32_t blocks = (flags >> 16) & 0xFFFFu;
        if (blocks == 0) blocks = 1u;
        /* Initial allocation: 1 chunk (1024 B); grows dynamically up to 31 KB on write. */
        int sc = alloc_chunks(1u);
        if (sc < 0) {
            CARD_LOG("[CARD] open('%s', CREAT) -> out of SRAM space (-1)\n", path);
            return -1;
        }
        uint8_t *e = entry_ptr(idx);
        memset(e, 0, HERC_SRAM_ENTRY_SIZE);
        e[0] = 1u;
        e[1] = (uint8_t)sc;
        e[2] = 1u;
        e[3] = (uint8_t)(blocks > 15u ? 15u : blocks);
        wr_be32(e + 0x04, 0x51u); /* PS1 normal file attribute */
        wr_be32(e + 0x08, 0u);    /* byte_size = 0 until written */
        wr_be32(e + 0x0C, HERC_SRAM_CHUNK_SIZE);
        wr_be32(e + 0x10, crc32_calc(NULL, 0));
        strncpy((char *)(e + 0x18), name, HERC_SRAM_NAME_MAX - 1);
        memset(chunk_ptr((uint32_t)sc), 0, HERC_SRAM_CHUNK_SIZE);
        wr_be32(s_img + 0x18, rd_be32(s_img + 0x18) + 1u);
        if (!commit_data_range((uint32_t)sc, 1u) || !commit_metadata()) {
            return -1;
        }
        CARD_LOG("[CARD] open('%s', CREAT blocks=%lu) -> fd=%d slot=%d chunk=%d\n",
                 path, (unsigned long)blocks, fd, idx, sc);
    } else {
        if (idx < 0) {
            CARD_LOG("[CARD] open('%s', 0x%lX) -> not found (-1)\n", path, (unsigned long)flags);
            return -1;
        }
        if ((flags & PSX_O_RDONLY) && !verify_entry_crc(idx)) {
            return -1;
        }
        CARD_LOG("[CARD] open('%s', 0x%lX) -> fd=%d slot=%d size=%lu\n",
                 path, (unsigned long)flags, fd, idx, (unsigned long)rd_be32(entry_ptr(idx) + 0x08));
    }

    s_fds[fd].in_use = true;
    s_fds[fd].entry_idx = idx;
    s_fds[fd].flags = flags;
    s_fds[fd].offset = 0;
    s_fds[fd].dirty = false;
    return fd;
}

int herc_sram_close(int fd) {
    if (fd < 0 || fd >= HERC_SRAM_MAX_FDS || !s_fds[fd].in_use) return -1;
    int idx = s_fds[fd].entry_idx;
    if (s_fds[fd].dirty && idx >= 0) {
        uint8_t *e = entry_ptr(idx);
        uint32_t bsz = rd_be32(e + 0x08);
        uint32_t crc = crc32_calc(chunk_ptr(e[1]), bsz);
        wr_be32(e + 0x10, crc);
        commit_data_range(e[1], e[2]);
        commit_metadata();
    }
    CARD_LOG("[CARD] close(fd=%d)\n", fd);
    s_fds[fd].in_use = false;
    s_fds[fd].dirty = false;
    return fd;
}

int herc_sram_lseek(int fd, int32_t offset, int whence) {
    if (fd < 0 || fd >= HERC_SRAM_MAX_FDS || !s_fds[fd].in_use) return -1;
    uint8_t *e = entry_ptr(s_fds[fd].entry_idx);
    int32_t cur = (int32_t)s_fds[fd].offset;
    int32_t size = (int32_t)rd_be32(e + 0x08);
    int32_t target = 0;
    if (whence == 0) target = offset;
    else if (whence == 1) target = cur + offset;
    else if (whence == 2) target = size + offset;
    else return -1;
    if (target < 0) return -1;
    s_fds[fd].offset = (uint32_t)target;
    return target;
}

int herc_sram_read(int fd, uint8_t *dst, uint32_t len) {
    if (!herc_sram_present() || fd < 0 || fd >= HERC_SRAM_MAX_FDS || !s_fds[fd].in_use || !dst)
        return -1;
    uint8_t *e = entry_ptr(s_fds[fd].entry_idx);
    if (!verify_entry_crc(s_fds[fd].entry_idx)) return -1;
    uint32_t bsz = rd_be32(e + 0x08);
    if (s_fds[fd].offset >= bsz) return 0;
    uint32_t avail = bsz - s_fds[fd].offset;
    uint32_t n = len < avail ? len : avail;
    memcpy(dst, chunk_ptr(e[1]) + s_fds[fd].offset, n);
    s_fds[fd].offset += n;
    CARD_LOG("[CARD] read(fd=%d, len=%lu) -> %lu bytes crc=0x%08lX\n",
             fd, (unsigned long)len, (unsigned long)n, (unsigned long)rd_be32(e + 0x10));
    return (int)n;
}

static bool grow_entry(uint8_t *e, uint32_t need_bytes) {
    uint32_t old_sc = e[1];
    uint32_t old_cc = e[2];
    uint32_t old_cap = old_cc * HERC_SRAM_CHUNK_SIZE;
    if (need_bytes <= old_cap) return true;

    uint32_t need_cc = (need_bytes + HERC_SRAM_CHUNK_SIZE - 1u) / HERC_SRAM_CHUNK_SIZE;
    if (need_cc > HERC_SRAM_CHUNK_COUNT) return false;

    uint32_t old_bitmap = rd_be32(s_img + 0x24);
    free_chunks(old_sc, old_cc);
    int new_sc = alloc_chunks(need_cc);
    if (new_sc < 0) {
        wr_be32(s_img + 0x24, old_bitmap);
        return false;
    }

    if ((uint32_t)new_sc != old_sc) {
        memmove(chunk_ptr((uint32_t)new_sc), chunk_ptr(old_sc), old_cap);
    }
    memset(chunk_ptr((uint32_t)new_sc) + old_cap, 0,
           (need_cc - old_cc) * HERC_SRAM_CHUNK_SIZE);
    e[1] = (uint8_t)new_sc;
    e[2] = (uint8_t)need_cc;
    wr_be32(e + 0x0C, need_cc * HERC_SRAM_CHUNK_SIZE);
    return true;
}

int herc_sram_write(int fd, const uint8_t *src, uint32_t len) {
    if (!herc_sram_present() || fd < 0 || fd >= HERC_SRAM_MAX_FDS || !s_fds[fd].in_use || !src)
        return -1;
    uint8_t *e = entry_ptr(s_fds[fd].entry_idx);
    uint32_t end = s_fds[fd].offset + len;
    if (end < s_fds[fd].offset) return -1;
    if (!grow_entry(e, end)) {
        CARD_LOG("[CARD] write(fd=%d, len=%lu) -> out of space\n", fd, (unsigned long)len);
        return -1;
    }

    memcpy(chunk_ptr(e[1]) + s_fds[fd].offset, src, len);
    s_fds[fd].offset = end;
    uint32_t bsz = rd_be32(e + 0x08);
    if (end > bsz) {
        bsz = end;
        wr_be32(e + 0x08, bsz);
    }
    uint32_t crc = crc32_calc(chunk_ptr(e[1]), bsz);
    wr_be32(e + 0x10, crc);
    s_fds[fd].dirty = false;

    if (!commit_data_range(e[1], e[2]) || !commit_metadata()) {
        return -1;
    }
    CARD_LOG("[CARD] write(fd=%d, '%s', len=%lu) -> size=%lu crc=0x%08lX\n",
             fd, (const char *)(e + 0x18), (unsigned long)len,
             (unsigned long)bsz, (unsigned long)crc);
    return (int)len;
}

bool herc_sram_erase(const char *path) {
    if (!herc_sram_present()) return false;
    const char *name = strip_bu00(path);
    if (!name || name[0] == '\0') return false;
    int idx = find_entry_by_name(name);
    if (idx < 0) {
        CARD_LOG("[CARD] erase('%s') -> not found\n", path);
        return false;
    }
    for (int i = 0; i < HERC_SRAM_MAX_FDS; i++) {
        if (s_fds[i].in_use && s_fds[i].entry_idx == idx) {
            s_fds[i].in_use = false;
        }
    }
    uint8_t *e = entry_ptr(idx);
    free_chunks(e[1], e[2]);
    memset(e, 0, HERC_SRAM_ENTRY_SIZE);
    uint32_t fc = rd_be32(s_img + 0x18);
    if (fc > 0) wr_be32(s_img + 0x18, fc - 1u);
    bool ok = commit_metadata();
    CARD_LOG("[CARD] erase('%s') -> %s\n", path, ok ? "OK" : "FAIL");
    return ok;
}

static bool fill_next_dirent(HercSramDirEntry *out) {
    while (s_find_cursor < (int)HERC_SRAM_MAX_FILES) {
        int idx = s_find_cursor++;
        const uint8_t *e = entry_ptr(idx);
        if (e[0] != 1) continue;
        const char *name = (const char *)(e + 0x18);
        if (!match_pattern(s_find_pattern, name)) continue;
        memset(out, 0, sizeof(*out));
        strncpy(out->name, name, sizeof(out->name));
        out->attr = rd_be32(e + 0x04);
        uint32_t blocks = e[3] ? e[3] : 1u;
        out->size = blocks * 8192u;
        out->head = e[1];
        return true;
    }
    return false;
}

bool herc_sram_firstfile(const char *path, HercSramDirEntry *out) {
    if (!herc_sram_present() || !path || !out) return false;
    const char *pat = strip_bu00(path);
    if (!pat) {
        s_find_cursor = (int)HERC_SRAM_MAX_FILES;
        return false;
    }
    strncpy(s_find_pattern, pat[0] ? pat : "*", sizeof(s_find_pattern) - 1);
    s_find_pattern[sizeof(s_find_pattern) - 1] = '\0';
    s_find_cursor = 0;
    bool found = fill_next_dirent(out);
    CARD_LOG("[CARD] firstfile('%s') -> %.20s\n", path, found ? out->name : "(none)");
    return found;
}

bool herc_sram_nextfile(HercSramDirEntry *out) {
    if (!herc_sram_present() || !out || s_find_cursor < 0) return false;
    bool found = fill_next_dirent(out);
    CARD_LOG("[CARD] nextfile() -> %.20s\n", found ? out->name : "(end)");
    return found;
}

#ifdef HERC_SRAM_HOST_TEST
uint8_t *herc_sram_host_backing(void) { return s_host_sram; }
void herc_sram_host_set_present(bool present) { s_host_sram_present = present; }
void herc_sram_host_reset_ram_state(void) {
    s_inited = false;
    s_present = false;
    s_host_sram_inited = false;
    memset(s_img, 0xAA, sizeof(s_img));
    memset(s_fds, 0, sizeof(s_fds));
    s_find_cursor = -1;
}
#endif
