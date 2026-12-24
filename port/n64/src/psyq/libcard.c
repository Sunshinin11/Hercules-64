/* port/n64/src/psyq/libcard.c - PsyQ LIBCARD / BIOS Memory Card backed by N64 SRAM */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"

#define CARD_CLASS_HW   0xF0000011u
#define CARD_CLASS_SW   0xF4000001u

#define CARD_EV_IOE     0x0004u
#define CARD_EV_TIMOUT  0x0100u
#define CARD_EV_NEW     0x2000u
#define CARD_EV_ERROR   0x8000u

#ifdef HERC_CARD_AUDIT
#define CARD_LOG(...) debugf(__VA_ARGS__)
#else
#define CARD_LOG(...) HLOG(__VA_ARGS__)
#endif

typedef struct {
    char name[20];
    uint32_t attr;
    uint32_t size;
    uint32_t head;
} HercSramDirEntry;

extern void herc_event_clear_class(uint32_t class_desc);
extern void herc_event_post(uint32_t class_desc, uint32_t spec);

extern bool herc_sram_init(void);
extern bool herc_sram_present(void);
extern bool herc_sram_format(void);
extern int  herc_sram_open(const char *path, uint32_t flags);
extern int  herc_sram_close(int fd);
extern int  herc_sram_lseek(int fd, int32_t offset, int whence);
extern int  herc_sram_read(int fd, uint8_t *dst, uint32_t len);
extern int  herc_sram_write(int fd, const uint8_t *src, uint32_t len);
extern bool herc_sram_erase(const char *path);
extern bool herc_sram_firstfile(const char *path, HercSramDirEntry *out);
extern bool herc_sram_nextfile(HercSramDirEntry *out);

#define CARD_MAX_WRITE_LEN 32768u

static uint8_t s_io_buf[1024];

static void guest_read_cstr(uint32_t addr, char *out, size_t max_len) {
    if (!addr || max_len == 0) {
        if (max_len > 0) out[0] = '\0';
        return;
    }
    size_t i = 0;
    while (i + 1 < max_len) {
        uint8_t c = n64_mem_read_u8(addr + (uint32_t)i);
        out[i] = (char)c;
        if (c == 0) return;
        i++;
    }
    out[i] = '\0';
}

static void guest_write_bytes(uint32_t addr, const uint8_t *src, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) {
        n64_mem_write_u8(addr + i, src[i]);
    }
}

static void guest_read_bytes(uint32_t addr, uint8_t *dst, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) {
        dst[i] = n64_mem_read_u8(addr + i);
    }
}

static void guest_write_dirent(uint32_t addr, const HercSramDirEntry *ent) {
    /* PS1 struct DIRENTRY (40 bytes):
     *   0x00: char name[20]
     *   0x14: long attr
     *   0x18: long size
     *   0x1C: struct DIRENTRY *next (0)
     *   0x20: long head
     *   0x24: char system[4] (0)
     */
    for (uint32_t i = 0; i < 20; i++) {
        n64_mem_write_u8(addr + i, (uint8_t)ent->name[i]);
    }
    n64_mem_write_u32(addr + 0x14u, ent->attr);
    n64_mem_write_u32(addr + 0x18u, ent->size);
    n64_mem_write_u32(addr + 0x1Cu, 0u);
    n64_mem_write_u32(addr + 0x20u, ent->head);
    n64_mem_write_u32(addr + 0x24u, 0u);
}

static void post_card_event(uint32_t ev_class, uint32_t spec) {
    herc_event_clear_class(ev_class);
    herc_event_post(ev_class, spec);
}

void herc_InitCARD(CPUState* cpu) {
    CARD_LOG("[PSYQ] InitCARD(%ld)\n", (long)cpu->gpr[4]);
    herc_sram_init();
    cpu->gpr[2] = 1;
}

void herc_InitCARD2(CPUState* cpu) {
    CARD_LOG("[PSYQ] InitCARD2(%ld)\n", (long)cpu->gpr[4]);
    herc_sram_init();
    cpu->gpr[2] = 1;
}

void herc_StartCARD(CPUState* cpu) {
    CARD_LOG("[PSYQ] StartCARD()\n");
    cpu->gpr[2] = 1;
}

void herc_StartCARD2(CPUState* cpu) {
    CARD_LOG("[PSYQ] StartCARD2()\n");
    cpu->gpr[2] = 1;
}

void herc_StopCARD(CPUState* cpu) {
    CARD_LOG("[PSYQ] StopCARD()\n");
    cpu->gpr[2] = 1;
}

void herc_StopCARD2(CPUState* cpu) {
    CARD_LOG("[PSYQ] StopCARD2()\n");
    cpu->gpr[2] = 1;
}

void herc__bu_init(CPUState* cpu) {
    CARD_LOG("[PSYQ] _bu_init()\n");
    herc_sram_init();
    cpu->gpr[2] = 1;
}

void herc__card_info(CPUState* cpu) {
    uint32_t chan = cpu->gpr[4];
    bool ok = (chan == 0) && herc_sram_present();
    CARD_LOG("[PSYQ] _card_info(chan=%lu) -> %s\n", (unsigned long)chan, ok ? "IOE" : "TIMOUT");
    post_card_event(CARD_CLASS_SW, ok ? CARD_EV_IOE : CARD_EV_TIMOUT);
    cpu->gpr[2] = 1;
}

void herc__card_load(CPUState* cpu) {
    uint32_t chan = cpu->gpr[4];
    bool ok = (chan == 0) && herc_sram_present();
    CARD_LOG("[PSYQ] _card_load(chan=%lu) -> %s\n", (unsigned long)chan, ok ? "IOE" : "TIMOUT");
    post_card_event(CARD_CLASS_SW, ok ? CARD_EV_IOE : CARD_EV_TIMOUT);
    cpu->gpr[2] = 1;
}

void herc__card_read(CPUState* cpu) {
    uint32_t chan = cpu->gpr[4];
    uint32_t block = cpu->gpr[5];
    uint32_t buf = cpu->gpr[6];
    bool ok = (chan == 0) && herc_sram_present();
    if (ok && buf != 0) {
        uint8_t sec[128];
        memset(sec, 0, sizeof(sec));
        if (block == 0) {
            /* Standard PS1 Memory Card header frame magic ("MC" + XOR checksum). */
            sec[0] = 'M';
            sec[1] = 'C';
            sec[127] = (uint8_t)(sec[0] ^ sec[1]);
        }
        guest_write_bytes(buf, sec, sizeof(sec));
    }
    CARD_LOG("[PSYQ] _card_read(chan=%lu, block=%lu, buf=0x%08lX) -> %s\n",
             (unsigned long)chan, (unsigned long)block, (unsigned long)buf, ok ? "IOE" : "TIMOUT");
    post_card_event(CARD_CLASS_HW, ok ? CARD_EV_IOE : CARD_EV_TIMOUT);
    cpu->gpr[2] = 1;
}

void herc__card_write(CPUState* cpu) {
    uint32_t chan = cpu->gpr[4];
    uint32_t block = cpu->gpr[5];
    bool ok = (chan == 0) && herc_sram_present();
    CARD_LOG("[PSYQ] _card_write(chan=%lu, block=%lu) -> %s\n",
             (unsigned long)chan, (unsigned long)block, ok ? "IOE" : "TIMOUT");
    (void)block;
    post_card_event(CARD_CLASS_HW, ok ? CARD_EV_IOE : CARD_EV_TIMOUT);
    cpu->gpr[2] = 1;
}

void herc__card_clear(CPUState* cpu) {
    uint32_t chan = cpu->gpr[4];
    bool ok = (chan == 0) && herc_sram_present();
    CARD_LOG("[PSYQ] _card_clear(chan=%lu) -> %s\n", (unsigned long)chan, ok ? "IOE" : "TIMOUT");
    post_card_event(CARD_CLASS_HW, ok ? CARD_EV_IOE : CARD_EV_TIMOUT);
    cpu->gpr[2] = 1;
}

void herc__new_card(CPUState* cpu) {
    CARD_LOG("[PSYQ] _new_card() -> 0\n");
    cpu->gpr[2] = 0;
}

void herc_open(CPUState* cpu) {
    char path[64];
    guest_read_cstr(cpu->gpr[4], path, sizeof(path));
    uint32_t flags = cpu->gpr[5];
    int fd = herc_sram_open(path, flags);
    CARD_LOG("[PSYQ] open('%s', 0x%08lX) -> %d\n", path, (unsigned long)flags, fd);
    cpu->gpr[2] = (uint32_t)fd;
}

void herc_close(CPUState* cpu) {
    int fd = (int)cpu->gpr[4];
    int res = herc_sram_close(fd);
    CARD_LOG("[PSYQ] close(%d) -> %d\n", fd, res);
    cpu->gpr[2] = (uint32_t)res;
}

void herc_read(CPUState* cpu) {
    int fd = (int)cpu->gpr[4];
    uint32_t dst = cpu->gpr[5];
    uint32_t len = cpu->gpr[6];
    if (!dst || len == 0) {
        cpu->gpr[2] = (uint32_t)(dst ? 0 : -1);
        return;
    }

    uint32_t total = 0;
    while (total < len) {
        uint32_t chunk = len - total;
        if (chunk > sizeof(s_io_buf)) chunk = sizeof(s_io_buf);
        int got = herc_sram_read(fd, s_io_buf, chunk);
        if (got < 0) {
            CARD_LOG("[PSYQ] read(%d, 0x%08lX, %lu) -> -1\n", fd, (unsigned long)dst, (unsigned long)len);
            cpu->gpr[2] = (uint32_t)-1;
            return;
        }
        if (got == 0) break;
        guest_write_bytes(dst + total, s_io_buf, (uint32_t)got);
        total += (uint32_t)got;
        if ((uint32_t)got < chunk) break;
    }
    CARD_LOG("[PSYQ] read(%d, 0x%08lX, %lu) -> %lu\n",
             fd, (unsigned long)dst, (unsigned long)len, (unsigned long)total);
    cpu->gpr[2] = total;
}

void herc_write(CPUState* cpu) {
    int fd = (int)cpu->gpr[4];
    uint32_t src = cpu->gpr[5];
    uint32_t len = cpu->gpr[6];
    if (!src || len == 0 || len > CARD_MAX_WRITE_LEN) {
        cpu->gpr[2] = (uint32_t)(src && len == 0 ? 0 : -1);
        return;
    }

    uint8_t *buf = s_io_buf;
    bool heap = false;
    if (len > sizeof(s_io_buf)) {
        buf = (uint8_t *)malloc(len);
        if (!buf) {
            cpu->gpr[2] = (uint32_t)-1;
            return;
        }
        heap = true;
    }
    guest_read_bytes(src, buf, len);
    int res = herc_sram_write(fd, buf, len);
    if (heap) free(buf);

    CARD_LOG("[PSYQ] write(%d, 0x%08lX, %lu) -> %d\n",
             fd, (unsigned long)src, (unsigned long)len, res);
    cpu->gpr[2] = (uint32_t)res;
}

void herc_lseek(CPUState* cpu) {
    int fd = (int)cpu->gpr[4];
    int32_t off = (int32_t)cpu->gpr[5];
    int whence = (int)cpu->gpr[6];
    int res = herc_sram_lseek(fd, off, whence);
    CARD_LOG("[PSYQ] lseek(%d, %ld, %d) -> %d\n", fd, (long)off, whence, res);
    cpu->gpr[2] = (uint32_t)res;
}

void herc_format(CPUState* cpu) {
    char dev[32];
    guest_read_cstr(cpu->gpr[4], dev, sizeof(dev));
    bool ok = false;
    if (strncmp(dev, "bu00:", 5) == 0 || strncmp(dev, "BU00:", 5) == 0) {
        ok = herc_sram_format();
    }
    CARD_LOG("[PSYQ] format('%s') -> %d\n", dev, ok ? 1 : 0);
    cpu->gpr[2] = ok ? 1u : 0u;
}

void herc_erase(CPUState* cpu) {
    char path[64];
    guest_read_cstr(cpu->gpr[4], path, sizeof(path));
    bool ok = herc_sram_erase(path);
    CARD_LOG("[PSYQ] erase('%s') -> %d\n", path, ok ? 1 : 0);
    cpu->gpr[2] = ok ? 1u : 0u;
}

void herc_firstfile(CPUState* cpu) {
    char path[64];
    guest_read_cstr(cpu->gpr[4], path, sizeof(path));
    uint32_t dirent_addr = cpu->gpr[5];
    HercSramDirEntry ent;
    if (dirent_addr && herc_sram_firstfile(path, &ent)) {
        guest_write_dirent(dirent_addr, &ent);
        CARD_LOG("[PSYQ] firstfile('%s') -> '%.20s' (size=%lu)\n",
                 path, ent.name, (unsigned long)ent.size);
        cpu->gpr[2] = dirent_addr;
    } else {
        CARD_LOG("[PSYQ] firstfile('%s') -> 0\n", path);
        cpu->gpr[2] = 0u;
    }
}

void herc_nextfile(CPUState* cpu) {
    uint32_t dirent_addr = cpu->gpr[4];
    HercSramDirEntry ent;
    if (dirent_addr && herc_sram_nextfile(&ent)) {
        guest_write_dirent(dirent_addr, &ent);
        CARD_LOG("[PSYQ] nextfile() -> '%.20s' (size=%lu)\n",
                 ent.name, (unsigned long)ent.size);
        cpu->gpr[2] = dirent_addr;
    } else {
        CARD_LOG("[PSYQ] nextfile() -> 0\n");
        cpu->gpr[2] = 0u;
    }
}
