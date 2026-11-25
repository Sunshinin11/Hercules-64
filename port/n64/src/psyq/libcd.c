/* port/n64/src/psyq/libcd.c - PsyQ LIBCD native implementation for N64 */
#include <stdio.h>
#include <string.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"

#define CdlStatStandby 0x02
#define CdlComplete    0x02
#define CdlDiskError   0x01

#define TO_BCD(v)   (((uint8_t)((v) / 10) << 4) | (uint8_t)((v) % 10))
#define FROM_BCD(v) ((((v) >> 4) * 10) + ((v) & 0x0F))

typedef struct {
    uint32_t comp_offset;
    uint16_t comp_size;
    uint16_t uncomp_size;
} CdChunkInfo;

static bool s_cd_initialized = false;
static uint32_t s_cd_base_lba = 86;
static uint32_t s_cd_total_sectors = 21451;
static uint32_t s_cd_chunk_sectors = 16;
static uint32_t s_cd_chunk_count = 1341;
static CdChunkInfo s_chunks[1350];
static FILE* s_cd_pack_file = NULL;

static uint32_t s_current_seek_lba = 88;
static uint32_t s_current_read_lba = 88;
static uint32_t s_cd_read_cb = 0;
static uint32_t s_cd_ready_cb = 0;
static uint32_t s_cd_sync_cb = 0;
static int s_cd_read_busy = 0;

/* Cache for decompressed 32 KB chunk */
static uint8_t s_chunk_cache[64 * 1024] __attribute__((aligned(16)));
static int s_cached_chunk_idx = -1;

#define CD_VERBOSE_LOGS 0
static uint32_t s_total_decomp_time_us = 0;
static uint32_t s_total_decomp_bytes = 0;
static uint32_t s_total_chunks_decompressed = 0;
static uint32_t s_total_copy_time_us = 0;
static uint32_t s_total_seek_time_us = 0;

static void cd_pack_init(void) {
    if (s_cd_initialized) return;

    FILE* f_idx = fopen("rom:/cd_index.bin", "rb");
    if (!f_idx) {
        HLOG("ERROR: Cannot open rom:/cd_index.bin!\n");
        return;
    }

    uint32_t raw_hdr[16];
    if (fread(raw_hdr, 4, 16, f_idx) != 16) {
        HLOG("ERROR: Failed to read cd_index header!\n");
        fclose(f_idx);
        return;
    }

    if (raw_hdr[0] != 0x4344504bu || raw_hdr[1] != 1 || raw_hdr[4] == 0 ||
        raw_hdr[4] > 16 || raw_hdr[5] == 0 || raw_hdr[5] > 1350 ||
        raw_hdr[3] > raw_hdr[4] * raw_hdr[5]) {
        HERR("[CD] invalid data archive index\n");
        fclose(f_idx);
        return;
    }

    s_cd_base_lba = raw_hdr[2];
    s_cd_total_sectors = raw_hdr[3];
    s_cd_chunk_sectors = raw_hdr[4];
    s_cd_chunk_count = raw_hdr[5];

    HLOG("[LIBCD] Loaded cd_index: base_lba=%lu, total_sectors=%lu, chunks=%lu\n",
           (unsigned long)s_cd_base_lba, (unsigned long)s_cd_total_sectors, (unsigned long)s_cd_chunk_count);

    for (uint32_t i = 0; i < s_cd_chunk_count; i++) {
        CdChunkInfo *entry = &s_chunks[i];
        if (fread(entry, sizeof(*entry), 1, f_idx) != 1 || !entry->comp_size ||
            !entry->uncomp_size || entry->uncomp_size > s_cd_chunk_sectors * 2048) {
            HERR("[CD] invalid data archive chunk %lu\n", (unsigned long)i);
            fclose(f_idx);
            return;
        }
    }
    fclose(f_idx);

    s_cd_pack_file = fopen("rom:/cd_pack.bin", "rb");
    if (!s_cd_pack_file) {
        HLOG("ERROR: Cannot open rom:/cd_pack.bin!\n");
        return;
    }

    s_cached_chunk_idx = -1;
    s_cd_initialized = true;
    HLOG("[LIBCD] CD pack subsystem initialized successfully\n");
}

static uint32_t cd_read_range(uint32_t lba, uint32_t guest_buf, uint32_t remaining) {
    if (lba < s_cd_base_lba || lba >= (s_cd_base_lba + s_cd_total_sectors)) {
        static uint32_t s_last_skipped_movie_lba = 0;
        static uint32_t s_last_skipped_xa_lba = 0;
        if (lba >= 21538 && lba < 148648) {
            if (lba != s_last_skipped_movie_lba + 1) {
                HLOG("[TEMP] filme pulado: LBA %lu\n", (unsigned long)lba);
            }
            s_last_skipped_movie_lba = lba;
        } else if (lba >= 148648 && lba < 158504) {
            if (lba != s_last_skipped_xa_lba + 1) {
                HLOG("[TEMP] XA pulado: LBA %lu\n", (unsigned long)lba);
            }
            s_last_skipped_xa_lba = lba;
        }
        /* Fill sector with 0 */
        static const uint8_t s_zero[2048] = {0};
        uint32_t tc0 = TICKS_READ();
        n64_copy_guest_disk_data(guest_buf, s_zero, 2048);
        uint32_t tc1 = TICKS_READ();
        s_total_copy_time_us += TICKS_TO_US(tc1 - tc0);
        return 1;
    }

    uint32_t sec_offset = lba - s_cd_base_lba;
    uint32_t chunk_idx = sec_offset / s_cd_chunk_sectors;
    uint32_t in_chunk_sec = sec_offset % s_cd_chunk_sectors;

    if (chunk_idx >= s_cd_chunk_count) {
        HLOG("ERROR: chunk_idx %lu out of range!\n", (unsigned long)chunk_idx);
        return 0;
    }

    if (s_cached_chunk_idx != (int)chunk_idx) {
        if (!s_cd_pack_file) {
            HLOG("ERROR: s_cd_pack_file is NULL!\n");
            return 0;
        }
        uint32_t ts0 = TICKS_READ();
        if (fseek(s_cd_pack_file, s_chunks[chunk_idx].comp_offset, SEEK_SET) != 0) return 0;
        uint32_t ts1 = TICKS_READ();
        s_total_seek_time_us += TICKS_TO_US(ts1 - ts0);

        int comp_sz = s_chunks[chunk_idx].comp_size;
        int buf_sz = sizeof(s_chunk_cache);

        uint32_t t0 = TICKS_READ();
        bool ok = asset_loadf_into(s_cd_pack_file, &comp_sz, s_chunk_cache, &buf_sz);
        uint32_t t1 = TICKS_READ();
        uint32_t decomp_us = TICKS_TO_US(t1 - t0);
        s_total_decomp_time_us += decomp_us;
        s_total_decomp_bytes += s_chunks[chunk_idx].uncomp_size;
        s_total_chunks_decompressed++;

        if (!ok || comp_sz != s_chunks[chunk_idx].uncomp_size) {
            HLOG("ERROR: asset_loadf_into failed for chunk %lu (comp_sz=%d)!\n",
                   (unsigned long)chunk_idx, comp_sz);
            return 0;
        }
        s_cached_chunk_idx = (int)chunk_idx;
#if CD_VERBOSE_LOGS
        HLOG("[CD] Chunk %lu decompressed (%d -> %d bytes) in %lu us\n",
               (unsigned long)chunk_idx, (int)s_chunks[chunk_idx].comp_size,
               (int)s_chunks[chunk_idx].uncomp_size, (unsigned long)decomp_us);
#endif
    }

    uint32_t chunk_sectors = s_chunks[chunk_idx].uncomp_size / 2048;
    if (in_chunk_sec >= chunk_sectors) return 0;
    uint32_t available = chunk_sectors - in_chunk_sec;
    uint32_t count = remaining < available ? remaining : available;
    const uint8_t* src = s_chunk_cache + (in_chunk_sec * 2048);
    uint32_t tc0 = TICKS_READ();
    n64_copy_guest_disk_data(guest_buf, src, count * 2048);
    uint32_t tc1 = TICKS_READ();
    s_total_copy_time_us += TICKS_TO_US(tc1 - tc0);
    return count;
}

void herc_CdInit(CPUState* cpu) {
    HLOG("[PSYQ] CdInit()\n");
    cd_pack_init();
    cpu->gpr[2] = 1; /* Success */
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

void herc_CdControl(CPUState* cpu) {
    uint8_t com = (uint8_t)cpu->gpr[4];
    uint32_t param = cpu->gpr[5];
    uint32_t res = cpu->gpr[6];

    if (com == 2 /* CdlSetloc */ && param != 0) {
        uint8_t bcd_m = n64_mem_read_u8(param + 0);
        uint8_t bcd_s = n64_mem_read_u8(param + 1);
        uint8_t bcd_f = n64_mem_read_u8(param + 2);
        uint32_t m = FROM_BCD(bcd_m);
        uint32_t s = FROM_BCD(bcd_s);
        uint32_t f = FROM_BCD(bcd_f);
        s_current_seek_lba = (m * 60 + s) * 75 + f - 150;
        HLOG("[PSYQ] CdControl CdlSetloc -> LBA %lu (%02x:%02x:%02x)\n",
               (unsigned long)s_current_seek_lba, bcd_m, bcd_s, bcd_f);
    } else {
        HLOG("[PSYQ] CdControl(com=%u, param=0x%08lX, res=0x%08lX)\n",
               (unsigned)com, (unsigned long)param, (unsigned long)res);
    }

    if (res) {
        n64_mem_write_u8(res, CdlStatStandby);
    }
    cpu->gpr[2] = 1;
}

void herc_CdControlB(CPUState* cpu) {
    uint8_t com = (uint8_t)cpu->gpr[4];
    uint32_t param = cpu->gpr[5];
    uint32_t res = cpu->gpr[6];

    if (com == 2 /* CdlSetloc */ && param != 0) {
        uint8_t bcd_m = n64_mem_read_u8(param + 0);
        uint8_t bcd_s = n64_mem_read_u8(param + 1);
        uint8_t bcd_f = n64_mem_read_u8(param + 2);
        uint32_t m = FROM_BCD(bcd_m);
        uint32_t s = FROM_BCD(bcd_s);
        uint32_t f = FROM_BCD(bcd_f);
        s_current_seek_lba = (m * 60 + s) * 75 + f - 150;
        HLOG("[PSYQ] CdControlB CdlSetloc -> LBA %lu (%02x:%02x:%02x)\n",
               (unsigned long)s_current_seek_lba, bcd_m, bcd_s, bcd_f);
    } else {
        HLOG("[PSYQ] CdControlB(com=%u, param=0x%08lX, res=0x%08lX)\n",
               (unsigned)com, (unsigned long)param, (unsigned long)res);
    }

    if (res) {
        n64_mem_write_u8(res, CdlStatStandby);
    }
    cpu->gpr[2] = 1;
}

void herc_CdControlF(CPUState* cpu) {
    uint8_t com = (uint8_t)cpu->gpr[4];
    uint32_t param = cpu->gpr[5];
    uint32_t res = cpu->gpr[6];

    if (com == 2 /* CdlSetloc */ && param != 0) {
        uint8_t bcd_m = n64_mem_read_u8(param + 0);
        uint8_t bcd_s = n64_mem_read_u8(param + 1);
        uint8_t bcd_f = n64_mem_read_u8(param + 2);
        uint32_t m = FROM_BCD(bcd_m);
        uint32_t s = FROM_BCD(bcd_s);
        uint32_t f = FROM_BCD(bcd_f);
        s_current_seek_lba = (m * 60 + s) * 75 + f - 150;
        HLOG("[PSYQ] CdControlF CdlSetloc -> LBA %lu (%02x:%02x:%02x)\n",
               (unsigned long)s_current_seek_lba, bcd_m, bcd_s, bcd_f);
    } else {
        HLOG("[PSYQ] CdControlF(com=%u, param=0x%08lX, res=0x%08lX)\n",
               (unsigned)com, (unsigned long)param, (unsigned long)res);
    }

    if (res) {
        n64_mem_write_u8(res, CdlStatStandby);
    }
    cpu->gpr[2] = 1;
}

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
        lba = (m * 60 + s) * 75 + f - 150;
    }
    HLOG("[PSYQ] CdPosToInt(0x%08lX) -> lba=%lu\n", (unsigned long)pos, (unsigned long)lba);
    cpu->gpr[2] = lba;
}

void herc_CdSync(CPUState* cpu) {
    int mode = (int)cpu->gpr[4];
    uint32_t res = cpu->gpr[5];
    HLOG("[PSYQ] CdSync(mode=%d, res=0x%08lX)\n", mode, (unsigned long)res);
    if (res) {
        n64_mem_write_u8(res, CdlStatStandby);
    }
    cpu->gpr[2] = CdlComplete;
}

void herc_CdReadSync(CPUState* cpu) {
    int mode = (int)cpu->gpr[4];
    uint32_t res = cpu->gpr[5];
    HLOG("[PSYQ] CdReadSync(mode=%d, res=0x%08lX)\n", mode, (unsigned long)res);
    if (res) {
        n64_mem_write_u8(res, CdlStatStandby);
    }
    cpu->gpr[2] = 0; /* 0 = read completed */
}

#ifdef HERC_SHOT_FRAMES
uint32_t g_herc_cdhist[8][4]; uint32_t g_herc_cdhist_i = 0;   /* diagnostico: ultimas leituras (setores, buf, lba, mode) */
#endif
void herc_CdRead(CPUState* cpu) {
    uint32_t sectors = cpu->gpr[4];
    uint32_t buf = cpu->gpr[5];
    uint32_t mode = cpu->gpr[6];
#ifdef HERC_SHOT_FRAMES
    { uint32_t *h = g_herc_cdhist[g_herc_cdhist_i++ & 7]; h[0] = sectors; h[1] = buf; h[2] = s_current_seek_lba; h[3] = mode;
      debugf("[CDREAD sec=%lu buf=%08lX lba=%lu mode=%lX]\n", (unsigned long)sectors, (unsigned long)buf, (unsigned long)s_current_seek_lba, (unsigned long)mode); }
#endif

    HLOG("[PSYQ] CdRead(sectors=%lu, buf=0x%08lX, mode=0x%08lX) seek_lba=%lu\n",
           (unsigned long)sectors, (unsigned long)buf, (unsigned long)mode,
           (unsigned long)s_current_seek_lba);

    cd_pack_init();

    uint32_t t_start = TICKS_READ();
    uint32_t start_chunks = s_total_chunks_decompressed;
    uint32_t start_decomp_us = s_total_decomp_time_us;
    uint32_t start_copy_us = s_total_copy_time_us;
    uint32_t start_seek_us = s_total_seek_time_us;

    uint32_t lba = s_current_seek_lba;
    uint32_t transferred = 0;
    if (s_cd_initialized) {
        while (transferred < sectors) {
            uint32_t count = cd_read_range(lba + transferred, buf + transferred * 2048, sectors - transferred);
            if (!count) break;
            transferred += count;
        }
    }
    s_current_read_lba = lba + transferred;
    s_current_seek_lba = s_current_read_lba;
    s_cd_read_busy = 0;

    if (transferred) n64_notify_mem_write(buf, transferred * 2048);
    if (transferred != sectors) {
        cpu->gpr[2] = 0;
        return;
    }

    uint32_t t_end = TICKS_READ();
    uint32_t total_us = TICKS_TO_US(t_end - t_start);
    uint32_t new_chunks = s_total_chunks_decompressed - start_chunks;
    uint32_t new_decomp_us = s_total_decomp_time_us - start_decomp_us;
    uint32_t new_copy_us = s_total_copy_time_us - start_copy_us;
    uint32_t new_seek_us = s_total_seek_time_us - start_seek_us;
    uint32_t other_us = (total_us > (new_decomp_us + new_copy_us + new_seek_us))
                        ? (total_us - new_decomp_us - new_copy_us - new_seek_us) : 0;

    if (new_chunks > 0) {
        uint32_t decomp_kb_s = (new_decomp_us > 0) ? (uint32_t)(((uint64_t)new_chunks * 32768ULL * 1000000ULL) / ((uint64_t)new_decomp_us * 1024ULL)) : 0;
        HLOG("[CD STATS] Read %lu sectors in %lu us (%lu chunks decomp in %lu us, avg %lu us/chunk, %lu KB/s)\n",
               (unsigned long)sectors, (unsigned long)total_us, (unsigned long)new_chunks,
               (unsigned long)new_decomp_us, (unsigned long)(new_decomp_us / new_chunks),
               (unsigned long)decomp_kb_s);
    } else {
        HLOG("[CD STATS] Read %lu sectors in %lu us (cached)\n",
               (unsigned long)sectors, (unsigned long)total_us);
    }
    HLOG("[CD BREAKDOWN] %lu sectors (total=%lu us): decomp=%lu us, copy=%lu us, seek=%lu us, other=%lu us\n",
           (unsigned long)sectors, (unsigned long)total_us,
           (unsigned long)new_decomp_us, (unsigned long)new_copy_us,
           (unsigned long)new_seek_us, (unsigned long)other_us);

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
    /* CdRead2(mode) so inicia a leitura em streaming do filme (sem buffer, sem contagem de setores):
     * nao pode cair em herc_CdRead, que trataria mode como setores e a1 como destino. [TEMP] filme pulado. */
    HLOG("[TEMP] filme pulado: CdRead2(mode=0x%08lX)\n", (unsigned long)mode);
    cpu->gpr[2] = 1; /* sucesso */
}

/* Movie streaming stubs */
void herc_StSetStream(CPUState* cpu) {
    long mode = (long)cpu->gpr[4];
    long start = (long)cpu->gpr[5];
    long end = (long)cpu->gpr[6];
    HLOG("[TEMP] filme pulado: StSetStream(mode=%ld, start=%ld, end=%ld)\n", mode, start, end);
    cpu->gpr[2] = 1;
}

void herc_StGetNext(CPUState* cpu) {
    HLOG("[TEMP] filme pulado: StGetNext\n");
    cpu->gpr[2] = 1; /* PsyQ: 0 = quadro entregue, 1 = falha (sem dados): o player estoura o tempo e encerra o filme */
}

void herc_StFreeRing(CPUState* cpu) {
    HLOG("[TEMP] StFreeRing\n");
    cpu->gpr[2] = 0;
}
