#include "herc_movies.h"
#include "herc_sound.h"
#include "n64_rt.h"
#include <fmv.h>
#include <h264.h>
#include <video.h>

typedef struct {
    uint32_t flags;
    uint16_t pressed;
} MovieControls;

static void movie_controls(void *context, int frame, float time, fmv_control_t *control) {
    MovieControls *input = context;
    (void)frame;
    (void)time;
#ifdef HERC_FMV_AUDIT
    if (frame == 1)
        debugf("[FMV] rendered frame 1, sound track=%s\n", control->audio ? "present" : "absent");
#endif
#ifdef HERC_FMV_FAST_TEST
    if (frame >= 15) {
        control->stop(control);
        return;
    }
#endif
    joypad_poll();
    joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);
    uint16_t keys = (pressed.start ? 0x0008 : 0) | (pressed.a ? 0x4000 : 0) |
                    (pressed.b ? 0x8000 : 0) | (pressed.c_left ? 0x1000 : 0) |
                    (pressed.c_down ? 0x2000 : 0) | (pressed.l ? 0x0400 : 0) |
                    (pressed.r ? 0x0800 : 0) | (pressed.z ? 0x0100 : 0) |
                    (pressed.c_right ? 0x0200 : 0) | (pressed.d_up ? 0x0010 : 0) |
                    (pressed.d_right ? 0x0020 : 0) | (pressed.d_down ? 0x0040 : 0) |
                    (pressed.d_left ? 0x0080 : 0);
    if (((input->flags & 0x4000) && (keys & 0x5000)) ||
        ((input->flags & 0x8000) && keys) ||
        ((input->flags & 0x20000) && (keys & 0x4008))) {
        input->pressed = keys;
        control->stop(control);
    }
}

int herc_play_movie(uint32_t movie_id, uint32_t flags) {


    char path[24], rom[29];
    snprintf(path, sizeof(path), "/mv%05lu.h264", (unsigned long)movie_id);
    if (dfs_rom_size(path) <= 0) return -1;
    snprintf(rom, sizeof(rom), "rom:%s", path);

    static bool codec_registered;
    if (!codec_registered) {
        video_register_codec(&h264_codec);
        codec_registered = true;
    }
    MovieControls input = { .flags = flags };
    const fmv_parms_t options = {
        .disable_subtitles = true,
        .disable_display_init = true,
        .decode_ahead_pics = 1,
        .osd_callback = movie_controls,
        .osd_ctx = &input,
    };
    herc_before_movie();
    herc_sound_suspend();
    audio_init(32000, 4);
    mixer_init(1);
    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 2, GAMMA_NONE, FILTERS_RESAMPLE_ANTIALIAS_DEDITHER);
#ifdef HERC_FMV_AUDIT
    debugf("[FMV] play %s\n", rom);
#endif
    fmv_play(rom, &options);
    display_close();
    mixer_close();
    audio_close();
    herc_after_movie();
#ifdef HERC_FMV_AUDIT
    debugf("[FMV] returned %lu\n", (unsigned long)movie_id);
#endif
    return input.pressed;
}
