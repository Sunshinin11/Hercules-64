/* port/n64/src/psyq/libcd.c - PsyQ LIBCD adapter over native herc_fs */
#include <stdio.h>
#include <string.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"
#include "herc_sound.h"
#include "herc_fs.h"

#define CdlStatStandby 0x02
#define CdlComplete    0x02
#define CdlDiskError   0x01

#define TO_BCD(v)   (((uint8_t)((v) / 10) << 4) | (uint8_t)((v) % 10))
#define FROM_BCD(v) ((((v) >> 4) * 10) + ((v) & 0x0F))

static uint32_t s_current_seek_lba = 88;
static uint32_t s_current_read_lba = 88;
static uint32_t s_cd_read_cb = 0;
static uint32_t s_cd_ready_cb = 0;
static uint32_t s_cd_sync_cb = 0;

static uint8_t s_xa_channel;
static bool s_xa_ready;

void herc_CdInit(CPUState* cpu) {
    HLOG("[PSYQ] CdInit()\n");
    bool ok = herc_fs_init();
    cpu->gpr[2] = ok ? 1u : 0u;
}

void herc_CdSetDebug(CPUState* cpu) {
    HLOG("[PSYQ] CdSetDebug(%ld)\n", (long)cpu->gpr[4]);
    cpu->gpr[2] = 0;
}

void herc_CdStatus(CPUState* cpu) {
    cpu->gpr[2] = CdlStatStandby;
}

void herc_CdDiskReady(CPUState* cpu) {
    cpu->gpr[2] = CdlComplete;
}

void herc_CdReadyCallback(CPUState* cpu) {
    uint32_t old = s_cd_ready_cb;
    s_cd_ready_cb = cpu->gpr[4];
    HLOG("[PSYQ] CdReadyCallback(0x%08lX) -> old 0x%08lX\n",
           (unsigned long)s_cd_ready_cb, (unsigned long)old);
    cpu->gpr[2] = old;
}

void herc_CdReadCallback(CPUState* cpu) {
    uint32_t old = s_cd_read_cb;
    s_cd_read_cb = cpu->gpr[4];
    HLOG("[PSYQ] CdReadCallback(0x%08lX) -> old 0x%08lX\n",
           (unsigned long)s_cd_read_cb, (unsigned long)old);
    cpu->gpr[2] = old;
}

void herc_CdSyncCallback(CPUState* cpu) {
    uint32_t old = s_cd_sync_cb;
    s_cd_sync_cb = cpu->gpr[4];
    HLOG("[PSYQ] CdSyncCallback(0x%08lX) -> old 0x%08lX\n",
           (unsigned long)s_cd_sync_cb, (unsigned long)old);
    cpu->gpr[2] = old;
}

static uint32_t cd_position_lba(uint32_t param) {
    uint8_t minute = n64_mem_read_u8(param);
    uint8_t second = n64_mem_read_u8(param + 1);
    uint8_t sector = n64_mem_read_u8(param + 2);
    return (FROM_BCD(minute) * 60u + FROM_BCD(second)) * 75u + FROM_BCD(sector) - 150u;
}

void herc_cd_poll(CPUState *cpu) {
    if (!s_xa_ready) return;
    s_xa_ready = false;
    if (s_cd_ready_cb) {
        CPUState saved = *cpu;
        cpu->gpr[4] = 1; /* Data ready after the native stream was accepted. */
        cpu->gpr[5] = 0;
        call_by_address(cpu, s_cd_ready_cb);
        *cpu = saved;
    }
}

void herc_CdControl(CPUState* cpu) {
    uint8_t command = (uint8_t)cpu->gpr[4];
    uint32_t param = cpu->gpr[5];
    uint32_t result = cpu->gpr[6];
    switch (command) {
        case 2: /* CdlSetloc */
            if (param) s_current_seek_lba = cd_position_lba(param);
            break;
        case 6:  /* CdlReadN */
        case 27: /* CdlReadS */
            if (param) s_current_seek_lba = cd_position_lba(param);
            herc_fs_init();
            if (herc_fs_find_xa_by_lba(s_current_seek_lba) >= 0) {
                s_xa_ready = herc_xa_play(s_current_seek_lba, s_xa_channel);
            }
            break;
        case 8: /* CdlStop */
        case 9: /* CdlPause */
            s_xa_ready = false;
            herc_xa_stop();
            break;
        case 13: /* CdlSetfilter */
            if (param) s_xa_channel = n64_mem_read_u8(param + 1);
            break;
    }
    if (result) n64_mem_write_u8(result, CdlStatStandby);
    cpu->gpr[2] = 1;
}

void herc_CdControlB(CPUState* cpu) { herc_CdControl(cpu); }
void herc_CdControlF(CPUState* cpu) { herc_CdControl(cpu); }

void herc_CdIntToPos(CPUState* cpu) {
    uint32_t lba = cpu->gpr[4];
    uint32_t pos = cpu->gpr[5];
    uint32_t sec = lba + 150u;
    uint8_t m = (uint8_t)(sec / (60 * 75));
    uint8_t s = (uint8_t)((sec / 75) % 60);
    uint8_t f = (uint8_t)(sec % 75);

    uint8_t bcd_m = TO_BCD(m);
    uint8_t bcd_s = TO_BCD(s);
    uint8_t bcd_f = TO_BCD(f);

    if (pos) {
        n64_mem_write_u8(pos + 0, bcd_m);
        n64_mem_write_u8(pos + 1, bcd_s);
        n64_mem_write_u8(pos + 2, bcd_f);
        n64_mem_write_u8(pos + 3, 0);
    }
    HLOG("[PSYQ] CdIntToPos(lba=%lu) -> MSF=%02x:%02x:%02x\n",
           (unsigned long)lba, bcd_m, bcd_s, bcd_f);
    cpu->gpr[2] = pos;
}

void herc_CdPosToInt(CPUState* cpu) {
    uint32_t pos = cpu->gpr[4];
    uint32_t lba = 0;
    if (pos) {
        uint8_t bcd_m = n64_mem_read_u8(pos + 0);
        uint8_t bcd_s = n64_mem_read_u8(pos + 1);
        uint8_t bcd_f = n64_mem_read_u8(pos + 2);
        uint32_t m = FROM_BCD(bcd_m);
        uint32_t s = FROM_BCD(bcd_s);
        uint32_t f = FROM_BCD(bcd_f);
        lba = (m * 60u + s) * 75u + f - 150u;
    }
    HLOG("[PSYQ] CdPosToInt(0x%08lX) -> lba=%lu\n", (unsigned long)pos, (unsigned long)lba);
    cpu->gpr[2] = lba;
}

void herc_CdSync(CPUState* cpu) {
    int mode = (int)cpu->gpr[4];
    uint32_t res = cpu->gpr[5];
    HLOG("[PSYQ] CdSync(mode=%d, res=0x%08lX)\n", mode, (unsigned long)res);
    (void)mode;
    if (res) {
        n64_mem_write_u8(res, CdlStatStandby);
    }
    cpu->gpr[2] = CdlComplete;
}

void herc_CdReadSync(CPUState* cpu) {
    int mode = (int)cpu->gpr[4];
    uint32_t res = cpu->gpr[5];
    HLOG("[PSYQ] CdReadSync(mode=%d, res=0x%08lX)\n", mode, (unsigned long)res);
    (void)mode;
    if (res) {
        n64_mem_write_u8(res, CdlStatStandby);
    }
    cpu->gpr[2] = 0; /* 0 = read completed */
}

#ifdef HERC_SHOT_FRAMES
uint32_t g_herc_cdhist[8][4];
uint32_t g_herc_cdhist_i = 0;
#endif

void herc_CdRead(CPUState* cpu) {
    uint32_t sectors = cpu->gpr[4];
    uint32_t buf = cpu->gpr[5];
    uint32_t mode = cpu->gpr[6];
#ifdef HERC_SHOT_FRAMES
    {
        uint32_t *h = g_herc_cdhist[g_herc_cdhist_i++ & 7];
        h[0] = sectors; h[1] = buf; h[2] = s_current_seek_lba; h[3] = mode;
        debugf("[CDREAD sec=%lu buf=%08lX lba=%lu mode=%lX]\n",
               (unsigned long)sectors, (unsigned long)buf,
               (unsigned long)s_current_seek_lba, (unsigned long)mode);
    }
#endif

    HLOG("[PSYQ] CdRead(sectors=%lu, buf=0x%08lX, mode=0x%08lX) seek_lba=%lu\n",
           (unsigned long)sectors, (unsigned long)buf, (unsigned long)mode,
           (unsigned long)s_current_seek_lba);
    (void)mode;

    if (!herc_fs_init()) {
        cpu->gpr[2] = 0;
        return;
    }

    uint32_t t_start = TICKS_READ();
    HercFsStats st_before, st_after;
    herc_fs_get_stats(&st_before);

    uint32_t lba = s_current_seek_lba;
    uint32_t transferred = 0;
    bool started_in_file = false;
    static const uint8_t s_zero[HERC_FS_SECTOR_SIZE] = {0};
    static int s_last_skipped_mv = -1;
    static int s_last_skipped_xa = -1;

    /* Invalidate any prior staged image overlapping the destination buffer BEFORE reading,
     * so herc_loader_stage_image() triggered during this read is NOT wiped afterwards. */
    if (sectors) {
        herc_loader_on_mem_write(buf, sectors * HERC_FS_SECTOR_SIZE);
    }

    while (transferred < sectors) {
        uint32_t cur_lba = lba + transferred;
        uint32_t dst = buf + transferred * HERC_FS_SECTOR_SIZE;
        uint32_t sec_off = 0;
        int file_id = herc_fs_find_by_lba(cur_lba, &sec_off);

        if (file_id >= 0) {
            if (transferred == 0) started_in_file = true;
            const HercFileInfo *fi = herc_fs_file_info(file_id);
            uint32_t rem_file = fi->sector_count - sec_off;
            uint32_t rem_req = sectors - transferred;
            uint32_t want = rem_req < rem_file ? rem_req : rem_file;
            uint32_t got = herc_fs_read_file_sectors(file_id, sec_off, want, dst);
            if (!got) break;
            transferred += got;
            continue;
        }

        /* Trailing ISO9660 directory/padding sector inside the packed Form 1 range,
         * encountered while finishing a read that started on a valid file_id
         * (e.g. LD/LD.0 reading 17 sectors across gap LBA 5656 before LV/L0.1). */
        if (started_in_file && herc_fs_is_packed_gap(cur_lba)) {
            static uint32_t s_last_gap_lba = 0;
            if (cur_lba != s_last_gap_lba) {
                HERR("[FS] trailing ISO gap LBA %lu read from pack\n", (unsigned long)cur_lba);
                s_last_gap_lba = cur_lba;
            }
            if (!herc_fs_read_gap_sector(cur_lba, dst)) break;
            transferred += 1;
            continue;
        }

        /* Non-packed media files resolved by file_id from cd_index.bin v2 */
        int mv_id = herc_fs_find_movie_by_lba(cur_lba);
        if (mv_id >= 0) {
            if (mv_id != s_last_skipped_mv) {
                const HercFileInfo *mf = herc_fs_file_info(mv_id);
                HLOG("[TEMP] filme pulado: file_id=%d (%s) LBA %lu\n",
                     mv_id, mf ? mf->name : "?", (unsigned long)cur_lba);
                (void)mf;
                s_last_skipped_mv = mv_id;
            }
            n64_copy_guest_disk_data(dst, s_zero, HERC_FS_SECTOR_SIZE);
            transferred += 1;
            continue;
        }

        int xa_id = herc_fs_find_xa_by_lba(cur_lba);
        if (xa_id >= 0) {
            if (xa_id != s_last_skipped_xa) {
                const HercFileInfo *xf = herc_fs_file_info(xa_id);
                HLOG("[TEMP] XA pulado: file_id=%d (%s) LBA %lu\n",
                     xa_id, xf ? xf->name : "?", (unsigned long)cur_lba);
                (void)xf;
                s_last_skipped_xa = xa_id;
            }
            n64_copy_guest_disk_data(dst, s_zero, HERC_FS_SECTOR_SIZE);
            transferred += 1;
            continue;
        }

#ifdef HERC_NO_LBA_ASSERT
        HERR("FATAL [FS ASSERT]: Unmapped raw LBA %lu requested by CdRead (sec=%lu buf=0x%08lX)!\n",
             (unsigned long)cur_lba, (unsigned long)sectors, (unsigned long)buf);
        for (int k = 0; k < 48; k++) {
            HERR("[pad ..............................................................................................]\n");
        }
        n64_trap_bad_pc(cpu->pc);
        cpu->gpr[2] = 0;
        return;
#else
        HLOG("[FS WARN] Unmapped gap LBA %lu -> zero sector\n", (unsigned long)cur_lba);
        n64_copy_guest_disk_data(dst, s_zero, HERC_FS_SECTOR_SIZE);
        transferred += 1;
#endif
    }

    s_current_read_lba = lba + transferred;
    s_current_seek_lba = s_current_read_lba;

#ifndef HERC_NO_LEGACY_SIGNATURES
    if (transferred) {
        n64_notify_mem_write(buf, transferred * HERC_FS_SECTOR_SIZE);
    }
#endif
    if (transferred != sectors) {
        cpu->gpr[2] = 0;
        return;
    }

#ifndef HERC_NO_LEGACY_SIGNATURES
    n64_record_cart_image(lba, buf, transferred * HERC_FS_SECTOR_SIZE);
#endif

    herc_fs_get_stats(&st_after);
    uint32_t total_us = TICKS_TO_US(TICKS_READ() - t_start);
    uint32_t new_chunks = st_after.chunks_decompressed - st_before.chunks_decompressed;
    uint32_t new_decomp_us = st_after.decomp_time_us - st_before.decomp_time_us;
    uint32_t new_copy_us = st_after.copy_time_us - st_before.copy_time_us;
    uint32_t new_seek_us = st_after.seek_time_us - st_before.seek_time_us;
    (void)total_us; (void)new_decomp_us; (void)new_copy_us; (void)new_seek_us;
    if (new_chunks > 0) {
        HLOG("[CD STATS] Read %lu sectors in %lu us (%lu chunks decomp=%lu us copy=%lu us seek=%lu us)\n",
             (unsigned long)sectors, (unsigned long)total_us, (unsigned long)new_chunks,
             (unsigned long)new_decomp_us, (unsigned long)new_copy_us, (unsigned long)new_seek_us);
    } else {
        HLOG("[CD STATS] Read %lu sectors in %lu us (cached)\n",
             (unsigned long)sectors, (unsigned long)total_us);
    }

    if (s_cd_read_cb) {
        HLOG("[PSYQ] Calling CdRead callback 0x%08lX\n", (unsigned long)s_cd_read_cb);
        call_by_address(cpu, s_cd_read_cb);
    }
    if (s_cd_ready_cb) {
        HLOG("[PSYQ] Calling CdReady callback 0x%08lX\n", (unsigned long)s_cd_ready_cb);
        call_by_address(cpu, s_cd_ready_cb);
    }

    cpu->gpr[2] = 1; /* Success */
}

void herc_CdRead2(CPUState* cpu) {
    uint32_t mode = cpu->gpr[4];
#ifdef HERC_FMV_AUDIT
    debugf("[FMV] CdRead2 seek=%lu mode=%lu\n", (unsigned long)s_current_seek_lba, (unsigned long)mode);
#else
    (void)mode;
#endif
    HLOG("[CD] Filme sem arquivo nativo: LBA %lu\n", (unsigned long)s_current_seek_lba);
    cpu->gpr[2] = 1;
}

/* Movie streaming stubs */
void herc_StSetStream(CPUState* cpu) {
    long mode = (long)cpu->gpr[4];
    long start = (long)cpu->gpr[5];
    long end = (long)cpu->gpr[6];
    HLOG("[FMV] StSetStream(mode=%ld, start=%ld, end=%ld)\n", mode, start, end);
    (void)mode; (void)start; (void)end;
    cpu->gpr[2] = 1;
}

void herc_StGetNext(CPUState* cpu) {
    HLOG("[TEMP] filme pulado: StGetNext\n");
    cpu->gpr[2] = 1;
}

void herc_StFreeRing(CPUState* cpu) {
    HLOG("[TEMP] StFreeRing\n");
    cpu->gpr[2] = 0;
}
