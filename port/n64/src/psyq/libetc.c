/* port/n64/src/psyq/libetc.c - PsyQ LIBETC implementation for N64 */
#include <stdio.h>
#include <libdragon.h>
#include "n64_rt.h"
#include "herc_psyq.h"
#include "herc_sound.h"
#include "herc_osd_prof.h"

extern void call_by_address(CPUState* cpu, uint32_t addr);

/* Video Mode: 0 = NTSC, 1 = PAL */
static uint32_t s_video_mode = 0;
static uint32_t s_vsync_count = 0;
static uint32_t s_vsync_callback = 0;
static uint32_t s_drawsync_callback = 0;

/* PAD state and buffers */
static uint32_t s_pad1_buf = 0;
static uint32_t s_pad1_len = 0;
static uint32_t s_pad2_buf = 0;
static uint32_t s_pad2_len = 0;
static int s_pad_active = 0;
static int s_joypad_initialized = 0;

/*
 * PS1 Standard Digital Controller Packet:
 *   Byte 0: Status (0x00 = Controller connected and transmission success)
 *   Byte 1: ID (0x41: upper nibble 4 = 16-bit word data follows, lower nibble 1 = Digital Pad)
 *   Byte 2: Buttons Low Byte (active-LOW, 0 = pressed, 1 = released):
 *             Bit 0 (0x01): Select
 *             Bit 1 (0x02): L3
 *             Bit 2 (0x04): R3
 *             Bit 3 (0x08): Start
 *             Bit 4 (0x10): D-Pad Up
 *             Bit 5 (0x20): D-Pad Right
 *             Bit 6 (0x40): D-Pad Down
 *             Bit 7 (0x80): D-Pad Left
 *   Byte 3: Buttons High Byte (active-LOW, 0 = pressed, 1 = released):
 *             Bit 0 (0x01): L2
 *             Bit 1 (0x02): R2
 *             Bit 2 (0x04): L1
 *             Bit 3 (0x08): R1
 *             Bit 4 (0x10): Triangle
 *             Bit 5 (0x20): Circle
 *             Bit 6 (0x40): Cross
 *             Bit 7 (0x80): Square
 *
 * N64 to PS1 Digital Pad Mapping (as required by supervisor):
 *   N64 A             -> PS1 Cross     (Byte 3, bit 6: 0x40)
 *   N64 B             -> PS1 Square    (Byte 3, bit 7: 0x80)
 *   N64 C-Down        -> PS1 Circle    (Byte 3, bit 5: 0x20)
 *   N64 C-Left        -> PS1 Triangle  (Byte 3, bit 4: 0x10)
 *   N64 L             -> PS1 L1        (Byte 3, bit 2: 0x04)
 *   N64 R             -> PS1 R1        (Byte 3, bit 3: 0x08)
 *   N64 Z             -> PS1 L2        (Byte 3, bit 0: 0x01)
 *   N64 C-Right       -> PS1 R2        (Byte 3, bit 1: 0x02)
 *   N64 Start         -> PS1 Start     (Byte 2, bit 3: 0x08)
 *   N64 D-Pad / Stick -> PS1 D-Pad     (Byte 2, bits 4-7: Up=0x10, Right=0x20, Down=0x40, Left=0x80)
 */
static void update_pad_buffer(uint32_t buf, joypad_port_t port) {
    if (!buf) return;

    uint16_t btn = 0xFFFF; /* Active-low: 1 = released */

    if (s_joypad_initialized) {
        joypad_poll();
        joypad_buttons_t j = joypad_get_buttons(port);
        joypad_inputs_t in = joypad_get_inputs(port);

        /* PS1 Low Byte Buttons (Start and D-Pad) */
        if (j.start)           btn &= ~(1u << 3);  /* Start (0x08) */
        if (j.d_up || in.stick_y > 30)    btn &= ~(1u << 4);  /* Up (0x10) */
        if (j.d_right || in.stick_x > 30) btn &= ~(1u << 5);  /* Right (0x20) */
        if (j.d_down || in.stick_y < -30) btn &= ~(1u << 6);  /* Down (0x40) */
        if (j.d_left || in.stick_x < -30) btn &= ~(1u << 7);  /* Left (0x80) */

        /* PS1 High Byte Buttons (Actions, Triggers) */
        if (j.z)               btn &= ~(1u << 8);  /* L2 (0x01 << 8) */
        if (j.c_right)         btn &= ~(1u << 9);  /* R2 (0x02 << 8) */
        if (j.l)               btn &= ~(1u << 10); /* L1 (0x04 << 8) */
        if (j.r)               btn &= ~(1u << 11); /* R1 (0x08 << 8) */
        if (j.c_left)          btn &= ~(1u << 12); /* Triangle (0x10 << 8) */
        if (j.c_down)          btn &= ~(1u << 13); /* Circle (0x20 << 8) */
        if (j.a)               btn &= ~(1u << 14); /* Cross (0x40 << 8) */
        if (j.b)               btn &= ~(1u << 15); /* Square (0x80 << 8) */
    }

#ifdef HERC_AUTOSTART
    {   /* teste (so com -D): pulsos de Start+Cross por numero de QUADRO apresentado, independente da velocidade */
        extern uint32_t psyq_get_frame_counter(void);
        uint32_t fr = psyq_get_frame_counter();
#ifdef HERC_TEST_LEVEL
        if (g_n64_engine == 3)
#endif
        if (fr >= 60 && (fr % 50) < 6) btn &= ~((1u << 3) | (1u << 14));
    }
#endif
#ifdef HERC_GAMEPLAY_AUDIT
    if (port == JOYPAD_PORT_1 && g_n64_engine == 1) {
        extern uint32_t psyq_get_frame_counter(void);
        uint32_t frame = psyq_get_frame_counter();
        if (frame >= 1850 && frame < 2450) {
            btn &= ~(1u << 5);
            if (frame % 100 < 7) btn &= ~(1u << 15);
            if (frame % 150 < 7) btn &= ~(1u << 14);
        }
    }
#endif
    n64_mem_write_u8(buf + 0, 0x00);                         /* Status: OK */
    n64_mem_write_u8(buf + 1, 0x41);                         /* Terminal type: Digital Pad */
    n64_mem_write_u8(buf + 2, (uint8_t)(btn & 0xFF));        /* Buttons low byte */
    n64_mem_write_u8(buf + 3, (uint8_t)((btn >> 8) & 0xFF)); /* Buttons high byte */
}

static void poll_and_update_all_pads(void) {
    if (!s_pad_active) return;
    if (s_pad1_buf) update_pad_buffer(s_pad1_buf, JOYPAD_PORT_1);
    if (s_pad2_buf) update_pad_buffer(s_pad2_buf, JOYPAD_PORT_2);
}

void herc___main(CPUState* cpu) {
    (void)cpu;
    HLOG("[PSYQ] __main\n");
}

void herc_ResetCallback(CPUState* cpu) {
    s_vsync_callback = 0;
    s_drawsync_callback = 0;
    cpu->gpr[2] = 0;
    HLOG("[PSYQ] ResetCallback\n");
}

void herc_SetVideoMode(CPUState* cpu) {
    s_video_mode = cpu->gpr[4];
    HLOG("[PSYQ] SetVideoMode(%ld) -> %s (VI locked to 60Hz NTSC, 30 ticks/s)\n",
           (long)s_video_mode, s_video_mode == 1 ? "PAL" : "NTSC");
    cpu->gpr[2] = s_video_mode;
}

void herc_GetVideoMode(CPUState* cpu) {
    HLOG("[PSYQ] GetVideoMode() -> %ld\n", (long)s_video_mode);
    cpu->gpr[2] = s_video_mode;
}

extern void psyq_present_frame(void);
extern uint32_t psyq_get_frame_counter(void);

static volatile int s_vbl_count = 0;
int herc_vbl_count(void) { return s_vbl_count; }
#ifdef HERC_FIXED_VBL
/* Test mode: the game sees a fixed number of VBlanks per VSync, so its state at a
 * given frame does not depend on how fast the build runs. Used to compare images
 * between builds. */
static uint32_t s_game_vbl = 0;
#define GAME_VBL() (s_game_vbl)
#else
#define GAME_VBL() ((uint32_t)s_vbl_count)
#endif
#ifdef HERC_SHOT_FRAMES
/* diagnostico: valida a cadeia de blocos do heap do PsyQ (cabecalho: bit31=usado, bits 0-29=tamanho em palavras) */
static void herc_heap_check(void) {
    static bool s_heap_bad = false;
    if (s_heap_bad || s_vbl_count < 300) return;   /* antes disso o heap ainda nao foi inicializado */
    uint32_t p = n64_mem_read_u32(0x80035F98), end = n64_mem_read_u32(0x80035FA8), prev = 0, n = 0;
    while (p < end) {
        uint32_t h = n64_mem_read_u32(p), sz = (h & 0x3FFFFFFFu) << 2;
        if (sz == 0 || p + sz > end || n > 200000) {
            extern uint32_t g_herc_cdhist[8][4], g_herc_cdhist_i;
            s_heap_bad = true;
            debugf("[HEAPBAD] bloco #%lu em %08lX hdr=%08lX anterior=%08lX hdr_ant=%08lX end=%08lX vbl=%d\n", (unsigned long)n, (unsigned long)p,
                   (unsigned long)h, (unsigned long)prev, (unsigned long)(prev ? n64_mem_read_u32(prev) : 0), (unsigned long)end, s_vbl_count);
            for (int k = 1; k <= 8; k++) { uint32_t *r = g_herc_cdhist[(g_herc_cdhist_i - k) & 7]; debugf("  cd[-%d] sec=%lu buf=%08lX lba=%lu mode=%lX\n", k, (unsigned long)r[0], (unsigned long)r[1], (unsigned long)r[2], (unsigned long)r[3]); }
            for (int k = 0; k < 40; k++) debugf("[pad ................................................................................................................................]\n");   /* forca o flush do stdout do Ares */
            return;
        }
        prev = p; p += sz; n++;
    }
}
#endif
static void vi_handler(void) {
    s_vbl_count++;
#ifdef HERC_PROF
    if ((s_vbl_count % 120) == 0) {   /* roda mesmo se o jogo travar: mostra onde ele esta */
        extern uint32_t herc_prof_last_pc(void), herc_prof_calls(void); extern volatile int g_herc_stage;
        debugf("[VI] vbl=%d frame=%lu stage=%d ultimo_despacho=%08lX chamadas=%lu\n", s_vbl_count, (unsigned long)psyq_get_frame_counter(), g_herc_stage, (unsigned long)herc_prof_last_pc(), (unsigned long)herc_prof_calls());
        for (int k = 0; k < 4; k++) debugf("[pad ..............................................................................................]\n");
    }
#elif defined(HERC_FPSLOG)
    if ((s_vbl_count % 300) == 0) {   /* pulso independente do jogo: se o [FPS] parar e isto continuar, o jogo travou */
        extern CPUState *g_current_cpu; extern volatile int g_herc_stage;
        debugf("[VI] vbl=%d frame=%lu stage=%d pc=%08lX ra=%08lX\n", s_vbl_count, (unsigned long)psyq_get_frame_counter(), g_herc_stage,
               g_current_cpu ? (unsigned long)g_current_cpu->pc : 0ul, g_current_cpu ? (unsigned long)g_current_cpu->gpr[31] : 0ul);
#ifdef HERC_MEM_AUDIT
        { extern uint32_t g_mem_audit_oob, g_mem_audit_scratch; debugf("[MEM_AUDIT] vbl=%d frame=%lu scratch=%lu oob=%lu\n", s_vbl_count, (unsigned long)psyq_get_frame_counter(), (unsigned long)g_mem_audit_scratch, (unsigned long)g_mem_audit_oob); }
#endif
        for (int k = 0; k < 40; k++) debugf("[pad ..............................................................................................]\n");
    }
#endif
#ifdef HERC_SHOT_FRAMES
    herc_heap_check();
#endif
#ifndef HERC_FIXED_VBL
    n64_mem_write_u32(0x800297E8, (uint32_t)s_vbl_count);
#endif
#ifdef HERC_SHOT_FRAMES
    { extern uint32_t psyq_diag_scan(uint32_t *); uint32_t fr; uint32_t cs = psyq_diag_scan(&fr); if (fr >= 700 && fr < 730) debugf("[S %d %lu]\n", s_vbl_count, (unsigned long)(cs >> 30)); }
    { extern uint32_t g_herc_diag_on; extern volatile uint32_t g_herc_pcring[32], g_herc_pcring_i;
      if (g_herc_diag_on && (s_vbl_count % 240) == 0) { debugf("[RING i=%lu]", (unsigned long)g_herc_pcring_i); for (int k = 16; k >= 1; k--) debugf(" %08lX", (unsigned long)g_herc_pcring[(g_herc_pcring_i - k) & 31]); debugf("\n");
        { extern volatile int g_herc_stage; debugf("[STAGE %d]\n", g_herc_stage); }
        extern CPUState* g_current_cpu; if (g_current_cpu) debugf("[HEAP] a0=%08lX a1=%08lX a2=%08lX a3=%08lX t0=%08lX | 35F98=%08lX 35FA8=%08lX 35FB8=%08lX 35FBC=%08lX 35FC4=%08lX\n", (unsigned long)g_current_cpu->gpr[4], (unsigned long)g_current_cpu->gpr[5], (unsigned long)g_current_cpu->gpr[6], (unsigned long)g_current_cpu->gpr[7], (unsigned long)g_current_cpu->gpr[8], (unsigned long)n64_mem_read_u32(0x80035F98), (unsigned long)n64_mem_read_u32(0x80035FA8), (unsigned long)n64_mem_read_u32(0x80035FB8), (unsigned long)n64_mem_read_u32(0x80035FBC), (unsigned long)n64_mem_read_u32(0x80035FC4)); } }
#endif
}

void herc_sys_init(void) {
    register_VI_handler(vi_handler);
}

void herc_VSync(CPUState* cpu) {
    int32_t mode = (int32_t)cpu->gpr[4];
    if (mode < 0) {
        cpu->gpr[2] = GAME_VBL();
        return;
    }

    if ((s_vbl_count % 60) == 0 || s_vbl_count < 50) {
        HLOG("[PSYQ] VSync(mode=%ld) vbl=%d\n", (long)mode, s_vbl_count);
    }

    /* 1. Present the current rendered frame (if any) before waiting for VBlank */
    psyq_present_frame();
    { extern volatile int g_herc_stage; g_herc_stage = 5; }

    /* 2. Pace according to requested VBlanks */
    static int s_target_vbl = 0;
    int step = (mode == 0 ? 2 : mode * 2);
    if (s_target_vbl == 0 || (s_vbl_count - s_target_vbl) > 8) {
        s_target_vbl = s_vbl_count + step;
    } else {
        s_target_vbl += step;
    }

    uint32_t t0 = timer_ticks();
#ifdef HERC_OSD_PROF
    osd_prof_vbl_begin();
#endif
    while ((s_vbl_count - s_target_vbl) < 0) {
        herc_sound_poll();
        /* Safety timeout: 100ms */
        if ((timer_ticks() - t0) > (TICKS_PER_SECOND / 10)) {
            s_vbl_count = s_target_vbl;
            break;
        }
    }
#ifdef HERC_OSD_PROF
    osd_prof_vbl_end();
#endif

    { extern volatile int g_herc_stage; g_herc_stage = 6; }
    /* Keep PsyQ hardware VSync count in guest RAM up to date */
#ifdef HERC_FIXED_VBL
    s_game_vbl += (uint32_t)step;
#endif
    n64_mem_write_u32(0x800297E8, GAME_VBL());

    herc_sound_poll();
    herc_cd_poll(cpu);
    s_vsync_count += (mode == 0 ? 1 : mode);
    poll_and_update_all_pads();
    {   /* ticks do som: 60/s, 2 por VSync(0) a 30 quadros/s */
        extern uint32_t herc_snd_tick_callback(void);
        static bool in_tick = false;
        uint32_t cb = herc_snd_tick_callback();
        if (cb && !in_tick) { in_tick = true; for (int k = 0; k < step; k++) call_by_address(cpu, cb); in_tick = false; }
    }
    { extern volatile int g_herc_stage; g_herc_stage = 8; }
    if (s_vsync_callback) {
        call_by_address(cpu, s_vsync_callback);
    }
    { extern volatile int g_herc_stage; g_herc_stage = 9; }
    cpu->gpr[2] = s_vsync_count;
}

void herc_VSyncCallback(CPUState* cpu) {
    uint32_t old = s_vsync_callback;
#ifdef HERC_SHOT_FRAMES
    { static uint32_t n = 0; if (n++ >= 200 && n < 206) debugf("[DIAG VSyncCallback cb=%08lX ra=%08lX]\n", (unsigned long)cpu->gpr[4], (unsigned long)cpu->gpr[31]); }
#endif
    s_vsync_callback = cpu->gpr[4];
    cpu->gpr[2] = old;
    HLOG("[PSYQ] VSyncCallback(0x%08lX) -> old 0x%08lX\n",
           (unsigned long)s_vsync_callback, (unsigned long)old);
}

void herc_DrawSyncCallback(CPUState* cpu) {
    uint32_t old = s_drawsync_callback;
    s_drawsync_callback = cpu->gpr[4];
    cpu->gpr[2] = old;
    HLOG("[PSYQ] DrawSyncCallback(0x%08lX) -> old 0x%08lX\n",
           (unsigned long)s_drawsync_callback, (unsigned long)old);
}

void herc_InitPAD(CPUState* cpu) {
    s_pad1_buf = cpu->gpr[4];
    s_pad1_len = cpu->gpr[5];
    s_pad2_buf = cpu->gpr[6];
    s_pad2_len = cpu->gpr[7];

    if (!s_joypad_initialized) {
        joypad_init();
        s_joypad_initialized = 1;
    }

    if (s_pad1_buf) update_pad_buffer(s_pad1_buf, JOYPAD_PORT_1);
    if (s_pad2_buf) update_pad_buffer(s_pad2_buf, JOYPAD_PORT_2);

    HLOG("[PSYQ] InitPAD(buf1=0x%08lX, len1=%lu, buf2=0x%08lX, len2=%lu)\n",
           (unsigned long)s_pad1_buf, (unsigned long)s_pad1_len,
           (unsigned long)s_pad2_buf, (unsigned long)s_pad2_len);
    cpu->gpr[2] = 1;
}

void herc_StartPAD(CPUState* cpu) {
    s_pad_active = 1;
    poll_and_update_all_pads();
    HLOG("[PSYQ] StartPAD()\n");
    cpu->gpr[2] = 1;
}

void herc_StopPAD(CPUState* cpu) {
    s_pad_active = 0;
    HLOG("[PSYQ] StopPAD()\n");
    cpu->gpr[2] = 1;
}
