#include "herc_movies.h"
#include "herc_sound.h"
#include "n64_rt.h"
#include <h264.h>
#include <video.h>
#include <yuv.h>
#include <vi.h>
#ifdef HERC_FMV_LEGACY
#include <fmv.h>
#endif

#ifndef HERC_FMV_MIN_HEAP_BYTES
/* Measured peak dynamic heap across intro movies (mv21538/mv22625/mv24992): 641000 B.
 * Reserve 768 KiB (786432 B) = 145432 B safety margin above observed peak. */
#define HERC_FMV_MIN_HEAP_BYTES (768 * 1024)
#endif

#define HERC_MOVIE_W 320
#define HERC_MOVIE_H 240

typedef struct {
    uint32_t flags;
    uint16_t pressed;
#ifdef HERC_FMV_AUDIT
    int frames;
    float last_time;
    bool has_audio;
#endif
} MovieControls;

static uint16_t movie_read_skip_keys(uint32_t flags) {
    joypad_poll();
    joypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);
    uint16_t keys = (pressed.start ? 0x0008 : 0) | (pressed.a ? 0x4000 : 0) |
                    (pressed.b ? 0x8000 : 0) | (pressed.c_left ? 0x1000 : 0) |
                    (pressed.c_down ? 0x2000 : 0) | (pressed.l ? 0x0400 : 0) |
                    (pressed.r ? 0x0800 : 0) | (pressed.z ? 0x0100 : 0) |
                    (pressed.c_right ? 0x0200 : 0) | (pressed.d_up ? 0x0010 : 0) |
                    (pressed.d_right ? 0x0020 : 0) | (pressed.d_down ? 0x0040 : 0) |
                    (pressed.d_left ? 0x0080 : 0);
    if (((flags & 0x4000) && (keys & 0x5000)) ||
        ((flags & 0x8000) && keys) ||
        ((flags & 0x20000) && (keys & 0x4008))) {
        return keys;
    }
    return 0;
}

#ifdef HERC_FMV_LEGACY
static void movie_controls(void *context, int frame, float time, fmv_control_t *control) {
    MovieControls *input = context;
#ifdef HERC_FMV_AUDIT
    input->frames = frame;
    input->last_time = time;
    if (frame == 1) {
        input->has_audio = control->audio != NULL;
        heap_stats_t hs;
        sys_get_heap_stats(&hs);
        debugf("[FMV] rendered frame 1, sound track=%s heap_free=%d\n",
               input->has_audio ? "present" : "absent", hs.free);
    }
#else
    (void)frame;
    (void)time;
#endif
#ifdef HERC_FMV_FAST_TEST
    if (frame >= 15) {
        control->stop(control);
        return;
    }
#endif
    uint16_t skip = movie_read_skip_keys(input->flags);
    if (skip) {
        input->pressed = skip;
        control->stop(control);
    }
}
#endif

static void movie_ensure_codec(void) {
    static bool codec_registered;
    if (!codec_registered) {
        video_register_codec(&h264_codec);
        codec_registered = true;
    }
}

int herc_play_movie(uint32_t movie_id, uint32_t flags) {
    char path[24], rom[29];
    snprintf(path, sizeof(path), "/mv%05lu.h264", (unsigned long)movie_id);
    int video_bytes = dfs_rom_size(path);
    if (video_bytes <= 0) {
#ifdef HERC_FMV_AUDIT
        debugf("[FMV] missing %s (id=%lu flags=0x%lx)\n", path,
               (unsigned long)movie_id, (unsigned long)flags);
#endif
        return -1;
    }
    snprintf(rom, sizeof(rom), "rom:%s", path);

    char audio_path[25];
    snprintf(audio_path, sizeof(audio_path), "/mv%05lu.wav64", (unsigned long)movie_id);
    int audio_bytes = dfs_rom_size(audio_path);

#ifdef HERC_FMV_LEGACY
    movie_ensure_codec();
    MovieControls input = { .flags = flags };
    const fmv_parms_t options = {
        .disable_subtitles = true,
        .disable_display_init = true,
        .decode_ahead_pics = 1,
        .osd_callback = movie_controls,
        .osd_ctx = &input,
    };
#ifdef HERC_FMV_AUDIT
    heap_stats_t hs_before, hs_after;
    sys_get_heap_stats(&hs_before);
    debugf("[FMV] play(legacy) %s id=%lu flags=0x%lx video_bytes=%d audio_bytes=%d heap_before=%d\n",
           rom, (unsigned long)movie_id, (unsigned long)flags, video_bytes, audio_bytes, hs_before.free);
#endif
    herc_before_movie();
    herc_sound_suspend();
    audio_init(32000, 4);
    mixer_init(1);
    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 2, GAMMA_NONE, FILTERS_RESAMPLE_ANTIALIAS_DEDITHER);
    fmv_play(rom, &options);
    display_close();
    mixer_close();
    audio_close();
    herc_after_movie();
#ifdef HERC_FMV_AUDIT
    sys_get_heap_stats(&hs_after);
    debugf("[FMV] returned(legacy) id=%lu frames=%d time=%.2fs audio=%d skip_keys=0x%04x heap_after=%d delta=%d\n",
           (unsigned long)movie_id, input.frames, (double)input.last_time,
           input.has_audio ? 1 : 0, (unsigned)input.pressed,
           hs_after.free, hs_after.free - hs_before.free);
#endif
    return input.pressed;
#else
    heap_stats_t hs_before;
    sys_get_heap_stats(&hs_before);
    if (!is_memory_expanded() || hs_before.free < HERC_FMV_MIN_HEAP_BYTES) {
#ifdef HERC_FMV_AUDIT
        debugf("[FMV] skip low heap id=%lu expanded=%d heap_free=%d min=%d\n",
               (unsigned long)movie_id, is_memory_expanded() ? 1 : 0,
               hs_before.free, (int)HERC_FMV_MIN_HEAP_BYTES);
#endif
        return 0;
    }

    movie_ensure_codec();
    MovieControls input = { .flags = flags };
#ifdef HERC_FMV_AUDIT
    int heap_min = hs_before.free;
    int heap_after_audio = hs_before.free;
    int heap_after_open = hs_before.free;
    int heap_after_blit = hs_before.free;
    int heap_after_f1 = hs_before.free;
    int skipped = 0;
    debugf("[FMV] play %s id=%lu flags=0x%lx video_bytes=%d audio_bytes=%d heap_before=%d\n",
           rom, (unsigned long)movie_id, (unsigned long)flags, video_bytes, audio_bytes, hs_before.free);
#endif

    herc_before_movie();
    herc_sound_suspend();

    bool prev_dedither = vi_get_dedither();
    vi_aa_mode_t prev_aa = vi_get_aa_mode();
    vi_set_yscale((float)HERC_MOVIE_H);
    vi_set_aa_mode(VI_AA_MODE_RESAMPLE_FETCH_ALWAYS);
    vi_set_dedither(true);

    bool has_audio = false;
    wav64_t audio;
    if (audio_bytes > 0) {
        char audio_rom[30];
        snprintf(audio_rom, sizeof(audio_rom), "rom:%s", audio_path);
        wav64_open(&audio, audio_rom);
        has_audio = true;
    }
    int audio_freq = has_audio ? (int)audio.wave.frequency : 18900;
    audio_init(audio_freq, 4);
    mixer_init(1);
    if (has_audio) {
        mixer_ch_play(0, &audio.wave);
    }
#ifdef HERC_FMV_AUDIT
    {
        heap_stats_t hs;
        sys_get_heap_stats(&hs);
        heap_after_audio = hs.free;
        if (hs.free < heap_min) heap_min = hs.free;
        input.has_audio = has_audio;
    }
#endif

    video_t *video = video_open(rom, &(video_parms_t){ .buffered_pics = 0 });
    yuv_blitter_t blitter = { 0 };
    bool yuv_ok = false;
    bool blitter_ok = false;
    int frame = 0;
    float last_time = 0.0f;

    if (video) {
        video_info_t info = video_get_info(video);
#ifdef HERC_FMV_AUDIT
        {
            heap_stats_t hs;
            sys_get_heap_stats(&hs);
            heap_after_open = hs.free;
            if (hs.free < heap_min) heap_min = hs.free;
            debugf("[FMV] info id=%lu %dx%d fps=%.3f ar=%.3f audio_freq=%d heap_open=%d\n",
                   (unsigned long)movie_id, info.width, info.height,
                   (double)info.framerate, (double)info.aspect_ratio,
                   audio_freq, heap_after_open);
        }
#endif
        yuv_init();
        yuv_ok = true;
        yuv_fmv_parms_t yuv_parms = {
            .cs = &info.colorspace,
            .halign = YUV_ALIGN_CENTER,
            .valign = YUV_ALIGN_CENTER,
            .zoom = YUV_ZOOM_KEEP_ASPECT,
            .bkg_color = RGBA32(0, 0, 0, 255),
            .video_aspect_ratio = info.aspect_ratio,
            .display_aspect_ratio = vi_get_aspect_ratio(),
            .enable_dithering = true,
        };
        blitter = yuv_blitter_new_fmv(info.width, info.height, HERC_MOVIE_W, HERC_MOVIE_H, &yuv_parms);
        blitter_ok = true;
#ifdef HERC_FMV_AUDIT
        {
            heap_stats_t hs;
            sys_get_heap_stats(&hs);
            heap_after_blit = hs.free;
            if (hs.free < heap_min) heap_min = hs.free;
        }
#endif
        double fps = (info.framerate > 0.0f) ? (double)info.framerate : 15.0;
        uint64_t frame_ticks = (uint64_t)((double)TICKS_PER_SECOND / fps);
        uint64_t t0 = get_ticks();
        int fb_idx = 0;

        while (video_next_frame(video)) {
            if (has_audio) mixer_try_play();
            frame++;
            last_time = (float)((double)frame / fps);
#ifdef HERC_FMV_AUDIT
            {
                heap_stats_t hs;
                sys_get_heap_stats(&hs);
                if (hs.free < heap_min) heap_min = hs.free;
                if (frame == 1) {
                    heap_after_f1 = hs.free;
                    debugf("[FMV] rendered frame 1, sound track=%s heap_f1=%d\n",
                           has_audio ? "present" : "absent", heap_after_f1);
                }
            }
#endif
            uint64_t target = t0 + (uint64_t)(frame - 1) * frame_ticks;
            uint64_t now = get_ticks();
            bool skip_render = (frame > 1) && (now > target + frame_ticks);
            if (!skip_render) {
                while (now < target) {
                    if (has_audio) mixer_try_play();
                    now = get_ticks();
                }
                yuv_frame_t yf = video_get_frame(video);
                rdpq_attach(herc_movie_fb(fb_idx), NULL);
                yuv_blitter_run(&blitter, &yf);
                rdpq_detach_wait();
                herc_movie_show_fb(fb_idx);
                fb_idx ^= 1;
            }
#ifdef HERC_FMV_AUDIT
            else {
                skipped++;
            }
#endif
            if (has_audio) mixer_try_play();
#ifdef HERC_FMV_FAST_TEST
            if (frame >= 15) break;
#endif
            uint16_t skip = movie_read_skip_keys(flags);
            if (skip) {
                input.pressed = skip;
                break;
            }
        }
    }

    if (blitter_ok) yuv_blitter_free(&blitter);
    if (yuv_ok) yuv_close();
    if (video) video_close(video);
    if (has_audio) {
        mixer_ch_stop(0);
        wav64_close(&audio);
    }
    mixer_close();
    audio_close();
    vi_set_dedither(prev_dedither);
    vi_set_aa_mode(prev_aa);
    herc_after_movie();

#ifdef HERC_FMV_AUDIT
    heap_stats_t hs_after;
    sys_get_heap_stats(&hs_after);
    debugf("[FMV] returned id=%lu frames=%d skipped=%d time=%.2fs audio=%d skip_keys=0x%04x "
           "heap_before=%d heap_audio=%d heap_open=%d heap_blit=%d heap_f1=%d heap_min=%d heap_after=%d delta=%d\n",
           (unsigned long)movie_id, frame, skipped, (double)last_time,
           has_audio ? 1 : 0, (unsigned)input.pressed,
           hs_before.free, heap_after_audio, heap_after_open, heap_after_blit,
           heap_after_f1, heap_min, hs_after.free, hs_after.free - hs_before.free);
#else
    (void)last_time;
#endif
    return input.pressed;
#endif
}
