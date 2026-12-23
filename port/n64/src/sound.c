#include "herc_sound.h"
#include "n64_rt.h"
#include <math.h>
#include <stdlib.h>

enum {
    SOUND_RATE = 32000,
    SOUND_BANKS = 32,
    SOUND_VOICES = 16,
    BANK_PROGRAMS = 128,
    PROGRAM_BYTES = 16,
    PROGRAM_TONES = 16,
    TONE_BYTES = 32,
    CART_PROGRAM_BYTES = 20,
    CART_TONES_START = 4 + BANK_PROGRAMS * CART_PROGRAM_BYTES,
    MUSIC_CHANNELS = 15,
    MUSIC_TRACKS = 8,
    XA_CHANNEL = 31,
};

typedef struct {
    uint32_t header_hash;
    uint32_t asset_id;
    uint32_t body_size;
    FILE *tones;
    uint8_t *attributes;
    unsigned program_count;
    pi_addr_t rom_attributes;
    unsigned rom_attribute_bytes;
} SoundBank;

typedef struct {
    wav64_t sample;
    bool open;
    uint8_t bank, program, tone, note;
    int left, right;
    float gain_left, gain_right;
    uint32_t start_seq;
} SoundVoice;

typedef struct {
    uint32_t sequence;
    unsigned bank;
    uint8_t vol_left, vol_right;
    bool loop;
    bool paused;
} MusicTrack;

typedef enum {
    SEQ_EV_NONE = 0,
    SEQ_EV_NOTE_ON,
    SEQ_EV_NOTE_OFF,
    SEQ_EV_CC,
    SEQ_EV_PROGRAM,
    SEQ_EV_PITCH_BEND,
    SEQ_EV_POLY_PRESSURE,
    SEQ_EV_CH_PRESSURE,
    SEQ_EV_SYS_RESET,
} SeqEventKind;

typedef struct {
    SeqEventKind kind;
    int ch;
    int a;
    int b;
    uint32_t tick;
} SeqEvent;

typedef struct {
    midi_target_t base;
    SeqEvent ev;
    bool captured;
} SeqCaptureTarget;

static SoundBank banks[SOUND_BANKS];
static SoundVoice voices[SOUND_VOICES];
static uint32_t voice_start_counter;
static bool sound_active;
static int master_left = 127, master_right = 127;

static MusicTrack music_tracks[MUSIC_TRACKS];
static int current_track = -1;
static sf64_bank_t *music_bank;
static sf64_synth_t *music_synth;
static mid64player_t *music_player;
static bool music_paused;
static bool music_finished;
static bool music_event_registered;
static bool music_soft_registered;
static bool synth_event_registered;
static SeqEvent seq_pending;
static uint16_t seq_ppqn = 384;
static uint32_t seq_tempo = 500000;
static uint32_t seq_next_tempo = 500000;
static uint32_t seq_prev_tick;
static uint64_t seq_sample_rem;
static int64_t seq_now_samples;
static int64_t seq_last_proc_sample;
static int64_t seq_next_event_sample;
static int64_t synth_next_sample = INT64_MAX;
static int64_t seq_paused_delay;
#ifdef HERC_SOUND_AUDIT
static int64_t seq_song_samples;
#endif

static uint32_t hash_guest_bytes(uint32_t hash, uint32_t address, uint32_t size) {
    for (unsigned byte = 0; byte < size; byte++)
        hash = (hash ^ n64_mem_read_u8(address + byte)) * 16777619u;
    return hash;
}

static float sound_volume(int volume) {
    return volume <= 0 ? 0.0f : volume >= 127 ? 1.0f : volume * (1.0f / 127.0f);
}

static int clamp_vol(int volume) {
    return volume < 0 ? 0 : volume > 127 ? 127 : volume;
}

#ifdef HERC_SOUND_AUDIT
static uint32_t music_tell_ms(void) {
    return (uint32_t)((seq_song_samples * 1000) / SOUND_RATE);
}
#endif

static void capture_note_on(midi_target_t *t, int ch, int key, int vel, int64_t now) {
    SeqCaptureTarget *c = (SeqCaptureTarget *)t;
    c->ev = (SeqEvent){ .kind = SEQ_EV_NOTE_ON, .ch = ch, .a = key, .b = vel, .tick = (uint32_t)now };
    c->captured = true;
}

static void capture_note_off(midi_target_t *t, int ch, int key, int vel, int64_t now) {
    SeqCaptureTarget *c = (SeqCaptureTarget *)t;
    c->ev = (SeqEvent){ .kind = SEQ_EV_NOTE_OFF, .ch = ch, .a = key, .b = vel, .tick = (uint32_t)now };
    c->captured = true;
}

static void capture_cc(midi_target_t *t, int ch, int cc, int val, int64_t now) {
    SeqCaptureTarget *c = (SeqCaptureTarget *)t;
    c->ev = (SeqEvent){ .kind = SEQ_EV_CC, .ch = ch, .a = cc, .b = val, .tick = (uint32_t)now };
    c->captured = true;
}

static void capture_program(midi_target_t *t, int ch, int program, int64_t now) {
    SeqCaptureTarget *c = (SeqCaptureTarget *)t;
    c->ev = (SeqEvent){ .kind = SEQ_EV_PROGRAM, .ch = ch, .a = program, .b = 0, .tick = (uint32_t)now };
    c->captured = true;
}

static void capture_pitch_bend(midi_target_t *t, int ch, int value, int64_t now) {
    SeqCaptureTarget *c = (SeqCaptureTarget *)t;
    c->ev = (SeqEvent){ .kind = SEQ_EV_PITCH_BEND, .ch = ch, .a = value, .b = 0, .tick = (uint32_t)now };
    c->captured = true;
}

static void capture_poly_pressure(midi_target_t *t, int ch, int key, int pressure, int64_t now) {
    SeqCaptureTarget *c = (SeqCaptureTarget *)t;
    c->ev = (SeqEvent){ .kind = SEQ_EV_POLY_PRESSURE, .ch = ch, .a = key, .b = pressure, .tick = (uint32_t)now };
    c->captured = true;
}

static void capture_ch_pressure(midi_target_t *t, int ch, int pressure, int64_t now) {
    SeqCaptureTarget *c = (SeqCaptureTarget *)t;
    c->ev = (SeqEvent){ .kind = SEQ_EV_CH_PRESSURE, .ch = ch, .a = pressure, .b = 0, .tick = (uint32_t)now };
    c->captured = true;
}

static void capture_system_reset(midi_target_t *t, midi_system_t sys, int64_t now) {
    SeqCaptureTarget *c = (SeqCaptureTarget *)t;
    c->ev = (SeqEvent){ .kind = SEQ_EV_SYS_RESET, .ch = 0, .a = (int)sys, .b = 0, .tick = (uint32_t)now };
    c->captured = true;
}

static const midi_target_ops_t capture_ops = {
    .note_on = capture_note_on,
    .note_off = capture_note_off,
    .control_change = capture_cc,
    .program_change = capture_program,
    .pitch_bend = capture_pitch_bend,
    .poly_pressure = capture_poly_pressure,
    .channel_pressure = capture_ch_pressure,
    .system_reset = capture_system_reset,
};

static int64_t synth_advance_to(int64_t target_sample) {
    if (!music_synth) return INT64_MAX;
    if (target_sample <= seq_last_proc_sample) return synth_next_sample;
    midi_target_t *target = sf64_synth_midi_target(music_synth);
    int64_t next = INT64_MAX;
    if (target && target->ops && target->ops->process) {
        next = target->ops->process(target, target_sample);
    } else {
        int delta = sf64_synth_process(music_synth, (int)(target_sample - seq_last_proc_sample));
        if (delta >= 0) next = target_sample + delta;
    }
    seq_last_proc_sample = target_sample;
    return next;
}

static int synth_event_cb(void *ctx) {
    (void)ctx;
    if (!music_synth || music_paused) {
        synth_event_registered = false;
        synth_next_sample = INT64_MAX;
        return 0;
    }
    int64_t now = synth_next_sample;
    if (now == INT64_MAX || now < seq_last_proc_sample) now = seq_last_proc_sample;
    int64_t next = synth_advance_to(now);
    if (next == INT64_MAX) {
        synth_event_registered = false;
        synth_next_sample = INT64_MAX;
        return 0;
    }
    int64_t delay = next - now;
    if (delay < 1) delay = 1;
    if (delay > 0x7FFFFFFF) delay = 0x7FFFFFFF;
    synth_next_sample = now + delay;
    return (int)delay;
}

static void synth_schedule_deadline(int64_t now) {
    if (!music_synth || music_paused) return;
    if (now < seq_last_proc_sample) now = seq_last_proc_sample;
    /* Always query fresh deadline even when now == seq_last_proc_sample:
     * note_on/note_off/cc just dispatched at `now` may shorten the deadline. */
    midi_target_t *target = sf64_synth_midi_target(music_synth);
    int64_t next = INT64_MAX;
    if (target && target->ops && target->ops->process) {
        next = target->ops->process(target, now);
    } else {
        int delta = sf64_synth_process(music_synth, (int)(now - seq_last_proc_sample));
        if (delta >= 0) next = now + delta;
    }
    seq_last_proc_sample = now;
    if (next == INT64_MAX) {
        if (synth_event_registered) {
            mixer_remove_event(synth_event_cb, NULL);
            synth_event_registered = false;
        }
        synth_next_sample = INT64_MAX;
        return;
    }
    int64_t delay = next - now;
    if (delay < 1) delay = 1;
    if (delay > 0x7FFFFFFF) delay = 0x7FFFFFFF;
    int64_t deadline = now + delay;
    if (synth_event_registered && deadline == synth_next_sample) return;
    if (synth_event_registered) {
        mixer_remove_event(synth_event_cb, NULL);
        synth_event_registered = false;
    }
    synth_next_sample = deadline;
    mixer_add_event((int)delay, synth_event_cb, NULL);
    synth_event_registered = true;
}

static void music_apply_volume(void) {
    if (!music_synth || current_track < 0 || current_track >= MUSIC_TRACKS) return;
    const MusicTrack *source = &music_tracks[current_track];
    int track_vol = (source->vol_left + source->vol_right) / 2;
    int m_vol = (clamp_vol(master_left) + clamp_vol(master_right)) / 2;
    int expr = (track_vol * m_vol + 63) / 127;
    if (expr < 0) expr = 0;
    if (expr > 127) expr = 127;
    /* Use CC11 expression instead of mixer_ch_set_gain so SF64 ADSR ramps and SEQ CC7 stay intact. */
    for (int ch = 0; ch < SF64_MIDI_CHANNELS; ch++)
        sf64_synth_set_expression(music_synth, ch, expr);
}

static void music_silence_voices(int64_t now) {
    if (!music_synth) return;
    synth_advance_to(now);
    midi_target_t *target = sf64_synth_midi_target(music_synth);
    if (target && target->ops && target->ops->control_change) {
        /* CC120 All Sound Off silences sounding voices while preserving all channel controllers. */
        for (int ch = 0; ch < SF64_MIDI_CHANNELS; ch++)
            target->ops->control_change(target, ch, 120, 0, now);
    }
}

static void seq_dispatch_event(const SeqEvent *ev, int64_t now) {
    if (!music_synth) return;
    midi_target_t *target = sf64_synth_midi_target(music_synth);
    if (!target || !target->ops) return;
    synth_advance_to(now);
    switch (ev->kind) {
        case SEQ_EV_NOTE_ON:
            if (target->ops->note_on) target->ops->note_on(target, ev->ch, ev->a, ev->b, now);
            break;
        case SEQ_EV_NOTE_OFF:
            if (target->ops->note_off) target->ops->note_off(target, ev->ch, ev->a, ev->b, now);
            break;
        case SEQ_EV_CC:
            /* Keep CC11 under port master/track volume control; none of the 17 SEQs emit CC11. */
            if (ev->a == 11) break;
            if (target->ops->control_change) target->ops->control_change(target, ev->ch, ev->a, ev->b, now);
            break;
        case SEQ_EV_PROGRAM:
            if (target->ops->program_change) target->ops->program_change(target, ev->ch, ev->a, now);
            break;
        case SEQ_EV_PITCH_BEND:
            if (target->ops->pitch_bend) target->ops->pitch_bend(target, ev->ch, ev->a, now);
            break;
        case SEQ_EV_POLY_PRESSURE:
            if (target->ops->poly_pressure) target->ops->poly_pressure(target, ev->ch, ev->a, ev->b, now);
            break;
        case SEQ_EV_CH_PRESSURE:
            if (target->ops->channel_pressure) target->ops->channel_pressure(target, ev->ch, ev->a, now);
            break;
        case SEQ_EV_SYS_RESET:
            if (target->ops->system_reset) target->ops->system_reset(target, (midi_system_t)ev->a, now);
            music_apply_volume();
            break;
        default:
            break;
    }
}

static bool seq_decode_next_event(SeqEvent *out, uint32_t *out_next_tempo) {
    SeqCaptureTarget cap = { .base.ops = &capture_ops, .captured = false };
    uint32_t next_tempo = seq_next_tempo;
    while (mid64player_decode_next(music_player, &cap.base)) {
        if (cap.captured) {
            *out = cap.ev;
            *out_next_tempo = next_tempo;
            return true;
        }
        /* Tempo meta-event: keep segment tempo for the gap leading here, switch afterwards. */
        next_tempo = mid64player_get_tempo(music_player);
    }
    *out_next_tempo = next_tempo;
    return false;
}

static uint64_t seq_ticks_to_samples(uint32_t dt_ticks, uint32_t tempo_us) {
    _Static_assert(SOUND_RATE == 32000, "update SOUND_RATE/1000000 ratio");
    if (!dt_ticks || !seq_ppqn) return 0;
    /* Exact rational: SOUND_RATE / 1000000 == 32000 / 1000000 == 4 / 125. */
    uint64_t denom = (uint64_t)seq_ppqn * 125u;
    uint64_t numer = (uint64_t)dt_ticks * (uint64_t)tempo_us * 4u + seq_sample_rem;
    uint64_t whole = numer / denom;
    seq_sample_rem = numer - whole * denom;
    return whole;
}

static int seq_pump_until_wait(int64_t event_time, bool did_dispatch) {
    int empty_loops = 0;
    bool dispatched_in_loop = false;
    for (;;) {
        SeqEvent next_ev;
        uint32_t after_tempo = seq_next_tempo;
        if (!seq_decode_next_event(&next_ev, &after_tempo)) {
            if (current_track >= 0 && music_tracks[current_track].loop) {
                if (!dispatched_in_loop && ++empty_loops > 1) {
                    music_finished = true;
                    if (did_dispatch) synth_schedule_deadline(event_time);
                    return 0;
                }
                dispatched_in_loop = false;
                mid64player_rewind(music_player);
                seq_prev_tick = 0;
                seq_sample_rem = 0;
#ifdef HERC_SOUND_AUDIT
                seq_song_samples = 0;
#endif
                seq_tempo = mid64player_get_tempo(music_player);
                seq_next_tempo = seq_tempo;
                midi_target_t *target = sf64_synth_midi_target(music_synth);
                if (target && target->ops && target->ops->reset) {
                    synth_advance_to(event_time);
                    target->ops->reset(target, event_time);
                    did_dispatch = true;
                }
                music_apply_volume();
#ifdef HERC_SOUND_AUDIT
                debugf("[MUSIC] loop track=%d\n", current_track);
#endif
                continue;
            }
            midi_target_t *target = sf64_synth_midi_target(music_synth);
            if (target && target->ops && target->ops->finish) {
                synth_advance_to(event_time);
                target->ops->finish(target, event_time);
                did_dispatch = true;
            }
            music_finished = true;
            if (did_dispatch) synth_schedule_deadline(event_time);
#ifdef HERC_SOUND_AUDIT
            debugf("[MUSIC] ended track=%d pos=%lu ms\n", current_track, (unsigned long)music_tell_ms());
#endif
            return 0;
        }
        uint32_t dt = next_ev.tick >= seq_prev_tick ? (next_ev.tick - seq_prev_tick) : 0;
        uint64_t delay = seq_ticks_to_samples(dt, seq_tempo);
        seq_prev_tick = next_ev.tick;
        seq_tempo = after_tempo;
        seq_next_tempo = after_tempo;
        if (delay == 0) {
            seq_dispatch_event(&next_ev, event_time);
            did_dispatch = true;
            dispatched_in_loop = true;
            continue;
        }
        if (did_dispatch) synth_schedule_deadline(event_time);
        seq_pending = next_ev;
        seq_next_event_sample = event_time + (int64_t)delay;
        return delay > 0x7FFFFFFFu ? 0x7FFFFFFF : (int)delay;
    }
}

static int music_event_cb(void *ctx) {
    (void)ctx;
    if (!music_player || !music_synth || music_paused || music_finished) {
        music_event_registered = false;
        return 0;
    }
    int64_t event_time = seq_next_event_sample;
    bool did_dispatch = false;
    if (seq_pending.kind != SEQ_EV_NONE) {
        SeqEvent ev = seq_pending;
        seq_pending.kind = SEQ_EV_NONE;
        seq_dispatch_event(&ev, event_time);
        did_dispatch = true;
    }
    int next_delay = seq_pump_until_wait(event_time, did_dispatch);
    if (next_delay <= 0) music_event_registered = false;
    return next_delay;
}

static void music_soft_cb(void *ctx, int round_ns) {
    (void)ctx;
    if (round_ns <= 0) return;
    seq_now_samples += round_ns;
#ifdef HERC_SOUND_AUDIT
    if (music_synth && !music_paused && !music_finished) {
        seq_song_samples += round_ns;
    }
#endif
}

static void sound_init(void) {
    if (sound_active) return;
    audio_init(SOUND_RATE, 6);
    mixer_init(MIXER_MAX_CHANNELS);
    for (int voice = 0; voice < SOUND_VOICES; voice++)
        mixer_ch_set_limits(voice, 16, 88200.0f, 0);
    for (int voice = SOUND_VOICES; voice < SOUND_VOICES + MUSIC_CHANNELS; voice++)
        mixer_ch_set_limits(voice, 16, 176400.0f, 0);
    sound_active = true;
}

static void music_unregister_events(void) {
    if (music_event_registered) {
        mixer_remove_event(music_event_cb, NULL);
        music_event_registered = false;
    }
    if (synth_event_registered) {
        mixer_remove_event(synth_event_cb, NULL);
        synth_event_registered = false;
    }
    if (music_soft_registered) {
        mixer_remove_soft_event(music_soft_cb, NULL);
        music_soft_registered = false;
    }
    synth_next_sample = INT64_MAX;
}

static void music_close_player(void) {
    if (current_track >= 0 && current_track < MUSIC_TRACKS)
        music_tracks[current_track].paused = false;
    music_unregister_events();
    if (music_player) {
        mid64player_stop(music_player);
        mid64player_close(music_player);
        music_player = NULL;
    }
    if (music_synth) {
        sf64_synth_close(music_synth);
        music_synth = NULL;
    }
    if (music_bank) {
        sf64_close(music_bank);
        music_bank = NULL;
    }
    current_track = -1;
    music_paused = false;
    music_finished = false;
    seq_pending.kind = SEQ_EV_NONE;
    seq_paused_delay = 0;
#ifdef HERC_SOUND_AUDIT
    seq_song_samples = 0;
#endif
}

static void music_start_from_zero(int track) {
    if (!music_player || !music_synth) return;
    if (music_event_registered) {
        mixer_remove_event(music_event_cb, NULL);
        music_event_registered = false;
    }
    if (synth_event_registered) {
        mixer_remove_event(synth_event_cb, NULL);
        synth_event_registered = false;
    }
    synth_next_sample = INT64_MAX;
    mid64player_rewind(music_player);
    midi_target_t *target = sf64_synth_midi_target(music_synth);
    if (target && target->ops && target->ops->reset) {
        synth_advance_to(seq_now_samples);
        target->ops->reset(target, seq_now_samples);
    }
    seq_ppqn = mid64player_get_ppqn(music_player);
    seq_tempo = mid64player_get_tempo(music_player);
    seq_next_tempo = seq_tempo;
    seq_prev_tick = 0;
    seq_sample_rem = 0;
#ifdef HERC_SOUND_AUDIT
    seq_song_samples = 0;
#endif
    seq_pending.kind = SEQ_EV_NONE;
    seq_paused_delay = 0;
    music_paused = false;
    music_finished = false;
    music_tracks[track].paused = false;
    music_apply_volume();
    if (!music_soft_registered) {
        mixer_add_soft_event(music_soft_cb, NULL);
        music_soft_registered = true;
    }
    int delay = seq_pump_until_wait(seq_now_samples, true);
    if (delay > 0) {
        mixer_add_event(delay, music_event_cb, NULL);
        music_event_registered = true;
    }
}

int herc_music_open(uint32_t address, unsigned bank) {
    if (!address || bank >= SOUND_BANKS || n64_mem_read_u32(address) != 0x53455170u) {
#ifdef HERC_SOUND_AUDIT
        debugf("[MUSIC] open failed addr=%08lx bank=%u\n", (unsigned long)address, bank);
#endif
        return -1;
    }
    uint32_t key = hash_guest_bytes(2166136261u, address, 64);
    for (int track = 0; track < MUSIC_TRACKS; track++) {
        if (!music_tracks[track].sequence) {
            music_tracks[track] = (MusicTrack){
                .sequence = key,
                .bank = bank,
                .vol_left = 127,
                .vol_right = 127,
                .loop = false,
                .paused = false,
            };
#ifdef HERC_SOUND_AUDIT
            debugf("[MUSIC] open track=%d seq=%08lx bank=%u\n", track, (unsigned long)key, bank);
#endif
            return track;
        }
    }
#ifdef HERC_SOUND_AUDIT
    debugf("[MUSIC] open table full seq=%08lx bank=%u\n", (unsigned long)key, bank);
#endif
    return -1;
}

void herc_music_stop(int track) {
    if (track < 0 || track >= MUSIC_TRACKS || track != current_track) return;
#ifdef HERC_SOUND_AUDIT
    debugf("[MUSIC] stop track=%d pos=%lu ms paused=%d\n", track, (unsigned long)music_tell_ms(), music_paused);
#endif
    music_close_player();
}

void herc_music_close(int track) {
    if (track < 0 || track >= MUSIC_TRACKS || !music_tracks[track].sequence) return;
#ifdef HERC_SOUND_AUDIT
    debugf("[MUSIC] close track=%d seq=%08lx\n", track, (unsigned long)music_tracks[track].sequence);
#endif
    herc_music_stop(track);
    music_tracks[track] = (MusicTrack){0};
}

void herc_music_volume(int track, unsigned left, unsigned right) {
    if (track < 0 || track >= MUSIC_TRACKS) return;
    if (left > 127) left = 127;
    if (right > 127) right = 127;
    music_tracks[track].vol_left = (uint8_t)left;
    music_tracks[track].vol_right = (uint8_t)right;
    if (track == current_track) music_apply_volume();
#ifdef HERC_SOUND_AUDIT
    debugf("[MUSIC] vol track=%d L=%u R=%u master=%d/%d\n",
           track, left, right, master_left, master_right);
#endif
}

bool herc_music_get_volume(int track, unsigned *left, unsigned *right) {
    if (track < 0 || track >= MUSIC_TRACKS || !music_tracks[track].sequence) {
        if (left) *left = 0;
        if (right) *right = 0;
        return false;
    }
    if (left) *left = music_tracks[track].vol_left;
    if (right) *right = music_tracks[track].vol_right;
    return true;
}

void herc_music_pause(int track) {
    if (track < 0 || track >= MUSIC_TRACKS || track != current_track) return;
    if (!music_player || !music_synth || music_paused || music_finished) return;
    int64_t remaining = seq_next_event_sample - seq_now_samples;
    if (remaining < 1) remaining = 1;
    seq_paused_delay = remaining;
    /* Stop all music and synth mixer callbacks while paused (zero idle CPU). */
    music_unregister_events();
    music_paused = true;
    music_tracks[track].paused = true;
    int64_t pause_now = seq_now_samples >= seq_last_proc_sample ? seq_now_samples : seq_last_proc_sample;
    music_silence_voices(pause_now);
    synth_advance_to(pause_now);
    seq_now_samples = pause_now;
#ifdef HERC_SOUND_AUDIT
    debugf("[MUSIC] pause track=%d pos=%lu ms remaining_samples=%ld\n",
           track, (unsigned long)music_tell_ms(), (long)seq_paused_delay);
#endif
}

void herc_music_play(int track, bool loop) {
    if (track < 0 || track >= MUSIC_TRACKS || !music_tracks[track].sequence) return;
    MusicTrack *source = &music_tracks[track];
    if (current_track >= 0 && music_player && music_synth &&
        music_tracks[current_track].sequence == source->sequence &&
        music_tracks[current_track].bank == source->bank) {
        current_track = track;
        source->loop = loop;
        if (music_paused || music_finished) {
            music_start_from_zero(track);
        } else {
            music_apply_volume();
        }
#ifdef HERC_SOUND_AUDIT
        debugf("[MUSIC] play(same) track=%d loop=%d pos=%lu ms\n",
               track, loop, (unsigned long)music_tell_ms());
#endif
        return;
    }
    uint32_t bank_id = banks[source->bank].asset_id;
    if (!bank_id) {
#ifdef HERC_SOUND_AUDIT
        debugf("[MUSIC] play failed track=%d bank=%u not loaded\n", track, source->bank);
#endif
        return;
    }
    char seq_path[35], sf_path[35];
    snprintf(seq_path, sizeof(seq_path), "rom:/music/%08lx.mid64", (unsigned long)source->sequence);
    snprintf(sf_path, sizeof(sf_path), "rom:/music/%08lx.sf64", (unsigned long)bank_id);
    if (dfs_rom_size(seq_path + 4) <= 0 || dfs_rom_size(sf_path + 4) <= 0) {
#ifdef HERC_SOUND_AUDIT
        debugf("[MUSIC] missing %s or %s\n", seq_path, sf_path);
#endif
        return;
    }
    music_close_player();
    sound_init();
    music_bank = sf64_load(sf_path);
    music_synth = sf64_synth_create(music_bank);
    sf64_synth_set_channels(music_synth, SOUND_VOICES, MUSIC_CHANNELS, MIXER_PRIORITY_MUSIC);
    music_player = mid64player_load(seq_path);
    current_track = track;
    source->loop = loop;
    seq_now_samples = 0;
    seq_last_proc_sample = 0;
    music_start_from_zero(track);
#ifdef HERC_SOUND_AUDIT
    debugf("[MUSIC] play %s bank=%08lx duration=%lu ms ppqn=%u tempo=%lu loop=%d vol=%u/%u\n",
           seq_path, (unsigned long)bank_id,
           (unsigned long)mid64player_get_duration_ms(music_player),
           (unsigned)seq_ppqn, (unsigned long)seq_tempo, loop,
           source->vol_left, source->vol_right);
#endif
}

void herc_music_replay(int track) {
    if (track < 0 || track >= MUSIC_TRACKS || !music_tracks[track].sequence) return;
    if (track == current_track && music_player && music_synth && music_paused) {
        int64_t delay = seq_paused_delay > 0 ? seq_paused_delay : 1;
        music_paused = false;
        music_tracks[track].paused = false;
        music_apply_volume();
        seq_next_event_sample = seq_now_samples + delay;
        if (!music_soft_registered) {
            mixer_add_soft_event(music_soft_cb, NULL);
            music_soft_registered = true;
        }
        mixer_add_event(delay > 0x7FFFFFFF ? 0x7FFFFFFF : (int)delay, music_event_cb, NULL);
        music_event_registered = true;
        synth_schedule_deadline(seq_now_samples);
#ifdef HERC_SOUND_AUDIT
        debugf("[MUSIC] replay(resume) track=%d pos=%lu ms delay_samples=%ld\n",
               track, (unsigned long)music_tell_ms(), (long)delay);
#endif
        return;
    }
    herc_music_play(track, music_tracks[track].loop);
}


static wav64_t xa_voice;
static bool xa_open;
static uint32_t xa_lba;
static unsigned xa_channel;

void herc_xa_stop(void) {
    if (!xa_open) return;
#ifdef HERC_SOUND_AUDIT
    debugf("[XA] stop LBA=%lu channel=%u\n", (unsigned long)xa_lba, xa_channel);
#endif
    mixer_ch_stop(XA_CHANNEL);
    wav64_close(&xa_voice);
    xa_open = false;
}

bool herc_xa_play(uint32_t lba, unsigned channel) {
    if (channel >= 32) {
#ifdef HERC_SOUND_AUDIT
        debugf("[XA] invalid channel=%u LBA=%lu\n", channel, (unsigned long)lba);
#endif
        return false;
    }
    FILE *index = fopen("rom:/xa/index.bin", "rb");
    if (!index) {
#ifdef HERC_SOUND_AUDIT
        debugf("[XA] missing rom:/xa/index.bin\n");
#endif
        return false;
    }
    uint32_t header[2];
    uint32_t id = 0;
    bool found = false;
    if (fread(header, sizeof(header), 1, index) == 1 && header[0] == 0x48584131u && header[1] <= 16) {
        for (unsigned i = 0; i < header[1]; i++) {
            uint32_t track[34];
            if (fread(track, sizeof(track), 1, index) != 1) break;
            if (lba >= track[0] && lba < track[1]) {
                id = track[channel + 2];
                found = true;
                break;
            }
        }
    }
    fclose(index);
    if (!found) {
#ifdef HERC_SOUND_AUDIT
        debugf("[XA] no entry LBA=%lu channel=%u\n", (unsigned long)lba, channel);
#endif
        return false;
    }
    herc_xa_stop();
    if (!id) {
#ifdef HERC_SOUND_AUDIT
        debugf("[XA] silent slot LBA=%lu channel=%u\n", (unsigned long)lba, channel);
#endif
        return true;
    }
    char path[32];
    snprintf(path, sizeof(path), "rom:/xa/%08lx.wav64", (unsigned long)id);
    if (dfs_rom_size(path + 4) <= 0) {
#ifdef HERC_SOUND_AUDIT
        debugf("[XA] missing %s LBA=%lu channel=%u\n", path, (unsigned long)lba, channel);
#endif
        return false;
    }
    sound_init();
    static bool opus_registered;
    if (!opus_registered) {
        wav64_init_compression(3);
        opus_registered = true;
    }
    wav64_open(&xa_voice, path);
    mixer_ch_set_limits(XA_CHANNEL, xa_voice.wave.bits, xa_voice.wave.frequency, 0);
    xa_open = true;
    xa_lba = lba;
    xa_channel = channel;
    wav64_play(&xa_voice, XA_CHANNEL);
    mixer_ch_set_vol(XA_CHANNEL, sound_volume(master_left), sound_volume(master_right));
#ifdef HERC_SOUND_AUDIT
    debugf("[XA] play %s LBA=%lu channel=%u rate=%d bits=%d length=%d master=%d/%d\n", path,
           (unsigned long)lba, channel, (int)xa_voice.wave.frequency,
           (int)xa_voice.wave.bits, (int)xa_voice.wave.len, master_left, master_right);
#endif
    return true;
}

static void sound_apply_volume(unsigned voice) {
    const SoundVoice *current = &voices[voice];
    mixer_ch_set_vol(voice, current->gain_left * sound_volume(current->left) * sound_volume(master_left),
                     current->gain_right * sound_volume(current->right) * sound_volume(master_right));
}

void herc_sound_stop_voice(int voice) {
    if (voice < 0 || voice >= SOUND_VOICES || !voices[voice].open) return;
    mixer_ch_stop(voice);
    wav64_close(&voices[voice].sample);
    voices[voice].open = false;
}

bool herc_sound_voice_playing(int voice) {
    return voice >= 0 && voice < SOUND_VOICES && voices[voice].open && mixer_ch_playing(voice);
}

void herc_sound_close_bank(unsigned bank) {
    if (bank >= SOUND_BANKS) return;
    for (unsigned voice = 0; voice < SOUND_VOICES; voice++)
        if (voices[voice].open && voices[voice].bank == bank)
            herc_sound_stop_voice(voice);
    if (banks[bank].tones) fclose(banks[bank].tones);
    free(banks[bank].attributes);
    banks[bank] = (SoundBank){0};
}

void herc_sound_open_bank(unsigned bank, uint32_t header) {
    if (bank >= SOUND_BANKS || !header) return;
    herc_sound_close_bank(bank);
    if (n64_mem_read_u32(header) != 0x56414270u) return;
    unsigned programs = n64_mem_read_u16(header + 18);
    uint32_t attributes_size = BANK_PROGRAMS * PROGRAM_BYTES + programs * PROGRAM_TONES * TONE_BYTES;
    uint32_t header_size = 32 + attributes_size + 512;
    uint32_t size = n64_mem_read_u32(header + 12);
    if (programs > BANK_PROGRAMS || size < header_size || size > 0x80000) return;
    SoundBank *current = &banks[bank];
    current->body_size = size - header_size;
    current->header_hash = hash_guest_bytes(2166136261u, header, header_size);
    char path[28];
    snprintf(path, sizeof(path), "/sfxattr/%08lx.bin", (unsigned long)current->header_hash);
    int bytes = dfs_rom_size(path);
#ifdef HERC_SOUND_AUDIT
    debugf("[SFX] attributes bank=%u header=%08lx bytes=%d\n",
           bank, (unsigned long)current->header_hash, bytes);
#endif
    if (bytes >= CART_TONES_START) {
        pi_addr_t rom = dfs_rom_addr(path);
        uint32_t signature __attribute__((aligned(16)));
        data_cache_hit_writeback_invalidate(&signature, sizeof(signature));
        dma_read(&signature, rom, sizeof(signature));
#ifdef HERC_SOUND_AUDIT
        debugf("[SFX] ROM attributes addr=%08lx signature=%08lx\n",
               (unsigned long)rom, (unsigned long)signature);
#endif
        if (signature == 0x48415431u) {
            current->rom_attributes = rom;
            current->rom_attribute_bytes = bytes;
#ifdef HERC_SOUND_AUDIT
            debugf("[SFX] bank=%u attributes from cartridge\n", bank);
#endif
            return;
        }
    }
    current->attributes = malloc(attributes_size);
    if (current->attributes) {
        for (uint32_t i = 0; i < attributes_size; ++i)
            current->attributes[i] = n64_mem_read_u8(header + 32 + i);
        current->program_count = programs;
    }
}

bool herc_sound_get_attribute(unsigned bank, unsigned program, int tone, uint32_t output) {
    if (!output) return false;
    bool tone_requested = tone >= 0;
    unsigned size = tone_requested ? TONE_BYTES : PROGRAM_BYTES;
    const uint8_t *record = NULL;
    uint8_t cart_record[TONE_BYTES] __attribute__((aligned(16)));
    if (bank < SOUND_BANKS && program < BANK_PROGRAMS && banks[bank].rom_attributes) {
        const SoundBank *source = &banks[bank];
        pi_addr_t rom = source->rom_attributes;
        data_cache_hit_invalidate(cart_record, sizeof(cart_record));
        dma_read(cart_record, rom + 4 + program * CART_PROGRAM_BYTES, CART_PROGRAM_BYTES);
        if (!tone_requested) {
            record = cart_record;
        } else if (tone < PROGRAM_TONES && tone < cart_record[0]) {
            unsigned first_tone = (cart_record[16] << 8) | cart_record[17];
            unsigned offset = CART_TONES_START + (first_tone + tone) * TONE_BYTES;
            if (offset <= source->rom_attribute_bytes - TONE_BYTES) {
                data_cache_hit_invalidate(cart_record, sizeof(cart_record));
                dma_read(cart_record, rom + offset, TONE_BYTES);
                record = cart_record;
            }
        }
    } else if (bank < SOUND_BANKS && program < BANK_PROGRAMS && banks[bank].attributes) {
        const uint8_t *table = banks[bank].attributes;
        const uint8_t *attributes = table + program * PROGRAM_BYTES;
        if (!tone_requested) {
            record = attributes;
        } else if (tone < PROGRAM_TONES && tone < attributes[0]) {
            unsigned index = 0;
            for (unsigned i = 0; i < program; ++i)
                index += table[i * PROGRAM_BYTES] != 0;
            if (index < banks[bank].program_count)
                record = table + BANK_PROGRAMS * PROGRAM_BYTES + (index * PROGRAM_TONES + tone) * TONE_BYTES;
        }
    }
    for (unsigned i = 0; i < size; ++i)
        n64_mem_write_u8(output + i, record ? record[i] : 0);
    return record != NULL;
}

void herc_sound_load_bank(unsigned bank, uint32_t body) {
    if (bank >= SOUND_BANKS || !body || !banks[bank].header_hash) return;
    SoundBank *current = &banks[bank];
    uint32_t id = hash_guest_bytes(current->header_hash, body, current->body_size);
    if (current->tones && current->asset_id == id) return;
    if (current->tones) fclose(current->tones);
    char path[30];
    snprintf(path, sizeof(path), "rom:/sfx/%08lx.bin", (unsigned long)id);
    current->tones = fopen(path, "rb");
    current->asset_id = id;
    if (current->tones) {
        char version[4];
        if (fread(version, 1, sizeof(version), current->tones) != sizeof(version) ||
            memcmp(version, "HSB1", sizeof(version)) != 0) {
            fclose(current->tones);
            current->tones = NULL;
        }
    }
#ifdef HERC_SOUND_AUDIT
    debugf("[SFX] bank=%u key=%08lx found=%d\n", bank, (unsigned long)id, !!current->tones);
#endif
}

static int sound_choose_voice(int requested) {
    if (requested >= 0) return requested < SOUND_VOICES ? requested : -1;
    int oldest = 0;
    uint32_t oldest_seq = UINT32_MAX;
    for (int voice = 0; voice < SOUND_VOICES; voice++) {
        if (!herc_sound_voice_playing(voice)) return voice;
        if (voices[voice].start_seq < oldest_seq) {
            oldest_seq = voices[voice].start_seq;
            oldest = voice;
        }
    }
#ifdef HERC_SOUND_AUDIT
    debugf("[SFX] steal voice=%d (was b=%u p=%u t=%u n=%u)\n",
           oldest, voices[oldest].bank, voices[oldest].program,
           voices[oldest].tone, voices[oldest].note);
#endif
    return oldest;
}

int herc_sound_key_on(unsigned bank, unsigned program, unsigned tone, int note,
                      int fine, int left, int right, int requested_voice) {
    if (bank >= SOUND_BANKS || program >= 128 || tone >= 16) {
#ifdef HERC_SOUND_AUDIT
        debugf("[SFX] keyon bad args b=%u p=%u t=%u n=%d\n", bank, program, tone, note);
#endif
        return -1;
    }
    SoundBank *current = &banks[bank];
    if (!current->tones) {
#ifdef HERC_SOUND_AUDIT
        static int missing_logged;
        if (missing_logged++ < 16)
            debugf("[SFX] keyon unloaded bank=%u p=%u t=%u\n", bank, program, tone);
#endif
        return 0; /* Keep existing behavior when bank assets are not packed. */
    }
    uint8_t program_data[4], tone_data[8];
    if (fseek(current->tones, 4 + program * sizeof(program_data), SEEK_SET) != 0 ||
        fread(program_data, 1, sizeof(program_data), current->tones) != sizeof(program_data) ||
        tone >= program_data[2]) {
#ifdef HERC_SOUND_AUDIT
        debugf("[SFX] keyon missing prog/tone b=%u p=%u t=%u\n", bank, program, tone);
#endif
        return -1;
    }
    unsigned first_tone = (program_data[0] << 8) | program_data[1];
    if (fseek(current->tones, 4 + 128 * sizeof(program_data) + (first_tone + tone) * sizeof(tone_data), SEEK_SET) != 0 ||
        fread(tone_data, 1, sizeof(tone_data), current->tones) != sizeof(tone_data) || !tone_data[0]) {
#ifdef HERC_SOUND_AUDIT
        debugf("[SFX] keyon empty tone b=%u p=%u t=%u\n", bank, program, tone);
#endif
        return -1;
    }
    char path[32];
    snprintf(path, sizeof(path), "/sfx/%08lx-%02x.wav64", (unsigned long)current->asset_id, tone_data[0]);
    if (dfs_rom_size(path) <= 0) {
#ifdef HERC_SOUND_AUDIT
        debugf("[SFX] keyon missing wav64 %s\n", path);
#endif
        return -1;
    }
    int voice = sound_choose_voice(requested_voice);
    if (voice < 0) {
#ifdef HERC_SOUND_AUDIT
        debugf("[SFX] keyon invalid voice=%d b=%u p=%u t=%u\n", requested_voice, bank, program, tone);
#endif
        return -1;
    }
    sound_init();
    herc_sound_stop_voice(voice);
    SoundVoice *playing = &voices[voice];
    char rom[37];
    snprintf(rom, sizeof(rom), "rom:%s", path);
    wav64_open(&playing->sample, rom);
    playing->open = true;
    playing->bank = (uint8_t)bank;
    playing->program = (uint8_t)program;
    playing->tone = (uint8_t)tone;
    playing->note = (uint8_t)note;
    playing->left = left;
    playing->right = right;
    playing->start_seq = ++voice_start_counter;
    float tone_gain = sound_volume(program_data[3]) * sound_volume(tone_data[3]);
    float pan = tone_data[4] * (1.0f / 64.0f);
    playing->gain_left = tone_gain * fminf(1.0f, 2.0f - pan);
    playing->gain_right = tone_gain * fminf(1.0f, pan);
    float pitch = (note - (int)tone_data[1] + (fine - (int)tone_data[2]) / 128.0f) / 12.0f;
    float rate = 44100.0f * exp2f(pitch);
    if (rate < 100.0f) rate = 100.0f;
    if (rate > 88200.0f) rate = 88200.0f;
    wav64_play(&playing->sample, voice);
    mixer_ch_set_freq(voice, rate);
    sound_apply_volume(voice);
#ifdef HERC_SOUND_AUDIT
    static int logged;
    if (logged++ < 64)
        debugf("[SFX] keyon b=%u p=%u t=%u n=%d f=%d v=%d rate=%d vol=%d/%d\n",
               bank, program, tone, note, fine, voice, (int)rate, left, right);
#endif
    return voice;
}

bool herc_sound_key_off(int voice, unsigned bank, unsigned program, unsigned tone, int note) {
    if (!herc_sound_voice_playing(voice)) return false;
    const SoundVoice *current = &voices[voice];
    if (current->bank != bank || current->program != program ||
        current->tone != tone || current->note != note) {
#ifdef HERC_SOUND_AUDIT
        debugf("[SFX] keyoff mismatch v=%d req=(%u,%u,%u,%d) act=(%u,%u,%u,%u)\n",
               voice, bank, program, tone, note,
               current->bank, current->program, current->tone, current->note);
#endif
        return false;
    }
#ifdef HERC_SOUND_AUDIT
    static int logged;
    if (logged++ < 32)
        debugf("[SFX] keyoff v=%d b=%u p=%u t=%u n=%d\n", voice, bank, program, tone, note);
#endif
    herc_sound_stop_voice(voice);
    return true;
}

void herc_sound_set_voice_volume(int voice, int left, int right) {
    if (!herc_sound_voice_playing(voice)) return;
#ifdef HERC_SOUND_AUDIT
    if (left > 127 || right > 127 || left < 0 || right < 0) {
        static int warned;
        if (warned++ < 8)
            debugf("[SFX] vvol out of 0..127 range v=%d L=%d R=%d\n", voice, left, right);
    }
#endif
    voices[voice].left = left;
    voices[voice].right = right;
    sound_apply_volume(voice);
}

bool herc_sound_get_voice_volume(int voice, int *left, int *right) {
    if (!herc_sound_voice_playing(voice)) {
        if (left) *left = 0;
        if (right) *right = 0;
        return false;
    }
    if (left) *left = voices[voice].left;
    if (right) *right = voices[voice].right;
    return true;
}

void herc_sound_set_volume(int left, int right) {
    master_left = left;
    master_right = right;
    for (int voice = 0; voice < SOUND_VOICES; voice++)
        if (herc_sound_voice_playing(voice)) sound_apply_volume(voice);
    if (xa_open)
        mixer_ch_set_vol(XA_CHANNEL, sound_volume(master_left), sound_volume(master_right));
    music_apply_volume();
#ifdef HERC_SOUND_AUDIT
    debugf("[AUDIO] master vol L=%d R=%d\n", left, right);
#endif
}

void herc_sound_suspend(void) {
    if (!sound_active) return;
    music_close_player();
    herc_xa_stop();
    for (int voice = 0; voice < SOUND_VOICES; voice++)
        herc_sound_stop_voice(voice);
    mixer_close();
    audio_close();
    sound_active = false;
}

void herc_sound_poll(void) {
    if (!sound_active) return;
    if (xa_open && !mixer_ch_playing(XA_CHANNEL)) {
#ifdef HERC_SOUND_AUDIT
        debugf("[XA] ended LBA=%lu channel=%u\n", (unsigned long)xa_lba, xa_channel);
#endif
        herc_xa_stop();
    }
#ifdef HERC_SOUND_AUDIT
    static int logged;
    if (!audio_can_write()) return;
    int16_t *buffer = audio_write_begin();
    int samples = audio_get_buffer_length();
    mixer_poll(buffer, samples);
    if (logged < 8) {
        int peak = 0;
        for (int sample = 0; sample < 2 * samples; sample++) {
            int magnitude = abs(buffer[sample]);
            if (magnitude > peak) peak = magnitude;
        }
        if (peak) {
            debugf("[AUDIO] PCM submitted, samples=%d peak=%d music_ms=%lu paused=%d\n",
                   samples, peak, (unsigned long)music_tell_ms(), music_paused);
            logged++;
        }
    }
    audio_write_end();
#else
    mixer_try_play();
#endif
}
