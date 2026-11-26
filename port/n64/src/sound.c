#include "herc_sound.h"
#include "n64_rt.h"
#include <math.h>
#include <stdlib.h>

enum { SOUND_BANKS = 32, SOUND_VOICES = 16, BANK_PROGRAMS = 128,
       PROGRAM_BYTES = 16, PROGRAM_TONES = 16, TONE_BYTES = 32,
       CART_PROGRAM_BYTES = 20, CART_TONES_START = 4 + BANK_PROGRAMS * CART_PROGRAM_BYTES };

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
} SoundVoice;

static SoundBank banks[SOUND_BANKS];
static SoundVoice voices[SOUND_VOICES];
static bool sound_active;
static int master_left = 127, master_right = 127;

static uint32_t hash_guest_bytes(uint32_t hash, uint32_t address, uint32_t size) {
    for (unsigned byte = 0; byte < size; byte++)
        hash = (hash ^ n64_mem_read_u8(address + byte)) * 16777619u;
    return hash;
}

static float sound_volume(int volume) {
    return volume <= 0 ? 0.0f : volume >= 127 ? 1.0f : volume * (1.0f / 127.0f);
}

enum { MUSIC_CHANNELS = 15, MUSIC_TRACKS = 8, XA_CHANNEL = 31 };

typedef struct {
    uint32_t sequence;
    unsigned bank;
    uint8_t volume;
    bool loop;
} MusicTrack;

static MusicTrack music_tracks[MUSIC_TRACKS];
static int current_track = -1;
static sf64_bank_t *music_bank;
static sf64_synth_t *music_synth;
static mid64player_t *music_player;

static void sound_init(void) {
    if (sound_active) return;
    audio_init(32000, 6);
    mixer_init(MIXER_MAX_CHANNELS);
    for (int voice = SOUND_VOICES; voice < SOUND_VOICES + MUSIC_CHANNELS; voice++)
        mixer_ch_set_limits(voice, 16, 176400.0f, 0);
    sound_active = true;
}

static void music_close_player(void) {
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
}

int herc_music_open(uint32_t address, unsigned bank) {
    if (!address || bank >= SOUND_BANKS || n64_mem_read_u32(address) != 0x53455170u) return 0;
    uint32_t key = hash_guest_bytes(2166136261u, address, 64);
    for (int track = 0; track < MUSIC_TRACKS; track++) {
        if (!music_tracks[track].sequence) {
            music_tracks[track] = (MusicTrack){ .sequence = key, .bank = bank, .volume = 127 };
            return track;
        }
    }
    return -1;
}

void herc_music_stop(int track) {
    if (track >= 0 && track == current_track) music_close_player();
}

void herc_music_close(int track) {
    if (track < 0 || track >= MUSIC_TRACKS) return;
    herc_music_stop(track);
    music_tracks[track] = (MusicTrack){0};
}

void herc_music_volume(int track, unsigned left, unsigned right) {
    if (track < 0 || track >= MUSIC_TRACKS) return;
    if (left > 127) left = 127;
    if (right > 127) right = 127;
    music_tracks[track].volume = (left + right) / 2;
    if (track == current_track) {
        for (int voice = SOUND_VOICES; voice < SOUND_VOICES + MUSIC_CHANNELS; voice++)
            mixer_ch_set_gain(voice, sound_volume(music_tracks[track].volume));
    }
}

void herc_music_play(int track, bool loop) {
    if (track < 0 || track >= MUSIC_TRACKS || !music_tracks[track].sequence) return;
    MusicTrack *source = &music_tracks[track];
    if (current_track >= 0 && music_tracks[current_track].sequence == source->sequence &&
        music_tracks[current_track].bank == source->bank) {
        current_track = track;
        source->loop = loop;
        mid64player_set_loop(music_player, loop);
        mid64player_play(music_player, sf64_synth_midi_target(music_synth));
        herc_music_volume(track, source->volume, source->volume);
        return;
    }
    uint32_t bank_id = banks[source->bank].asset_id;
    if (!bank_id) return;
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
    mid64player_set_loop(music_player, loop);
    mid64player_play(music_player, sf64_synth_midi_target(music_synth));
    herc_music_volume(track, source->volume, source->volume);
#ifdef HERC_SOUND_AUDIT
    debugf("[MUSIC] play %s bank=%08lx duration=%lu ms loop=%d\n", seq_path,
           (unsigned long)bank_id, (unsigned long)mid64player_get_duration_ms(music_player), loop);
#endif
}

void herc_music_replay(int track) {
    if (track >= 0 && track < MUSIC_TRACKS)
        herc_music_play(track, music_tracks[track].loop);
}


static wav64_t xa_voice;
static bool xa_open;

void herc_xa_stop(void) {
    if (!xa_open) return;
    mixer_ch_stop(XA_CHANNEL);
    wav64_close(&xa_voice);
    xa_open = false;
}

bool herc_xa_play(uint32_t lba, unsigned channel) {
    if (channel >= 32) return false;
    FILE *index = fopen("rom:/xa/index.bin", "rb");
    if (!index) return false;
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
    if (!found) return false;
    herc_xa_stop();
    if (!id) return true;
    char path[32];
    snprintf(path, sizeof(path), "rom:/xa/%08lx.wav64", (unsigned long)id);
    if (dfs_rom_size(path + 4) <= 0) return false;
    sound_init();
    static bool opus_registered;
    if (!opus_registered) {
        wav64_init_compression(3);
        opus_registered = true;
    }
    wav64_open(&xa_voice, path);
    mixer_ch_set_limits(XA_CHANNEL, xa_voice.wave.bits, xa_voice.wave.frequency, 0);
    xa_open = true;
    wav64_play(&xa_voice, XA_CHANNEL);
    mixer_ch_set_vol(XA_CHANNEL, sound_volume(master_left), sound_volume(master_right));
#ifdef HERC_SOUND_AUDIT
    debugf("[XA] play %s LBA=%lu channel=%u rate=%d length=%d\n", path,
           (unsigned long)lba, channel, (int)xa_voice.wave.frequency, (int)xa_voice.wave.len);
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
    for (int voice = 0; voice < SOUND_VOICES; voice++)
        if (!herc_sound_voice_playing(voice)) return voice;
    return -1;
}

int herc_sound_key_on(unsigned bank, unsigned program, unsigned tone, int note,
                      int fine, int left, int right, int requested_voice) {
#ifdef HERC_SOUND_AUDIT
    static int requests;
    if (requests++ < 15)
        debugf("[SFX] request bank=%u program=%u tone=%u note=%d\n", bank, program, tone, note);
#endif
    if (bank >= SOUND_BANKS || program >= 128 || tone >= 16) return -1;
    SoundBank *current = &banks[bank];
    if (!current->tones) return 0; /* Keep the existing behavior for unpacked assets. */
    uint8_t program_data[4], tone_data[8];
    if (fseek(current->tones, 4 + program * sizeof(program_data), SEEK_SET) != 0 ||
        fread(program_data, 1, sizeof(program_data), current->tones) != sizeof(program_data) ||
        tone >= program_data[2])
        return -1;
    unsigned first_tone = (program_data[0] << 8) | program_data[1];
    if (fseek(current->tones, 4 + 128 * sizeof(program_data) + (first_tone + tone) * sizeof(tone_data), SEEK_SET) != 0 ||
        fread(tone_data, 1, sizeof(tone_data), current->tones) != sizeof(tone_data) || !tone_data[0])
        return -1;
    char path[32];
    snprintf(path, sizeof(path), "/sfx/%08lx-%02x.wav64", (unsigned long)current->asset_id, tone_data[0]);
    if (dfs_rom_size(path) <= 0) return -1;
    int voice = sound_choose_voice(requested_voice);
    if (voice < 0) return -1;
    sound_init();
    herc_sound_stop_voice(voice);
    SoundVoice *playing = &voices[voice];
    char rom[37];
    snprintf(rom, sizeof(rom), "rom:%s", path);
    wav64_open(&playing->sample, rom);
    playing->open = true;
    playing->bank = bank;
    playing->program = program;
    playing->tone = tone;
    playing->note = note;
    playing->left = left;
    playing->right = right;
    float tone_gain = sound_volume(program_data[3]) * sound_volume(tone_data[3]);
    float pan = tone_data[4] * (1.0f / 64.0f);
    playing->gain_left = tone_gain * fminf(1.0f, 2.0f - pan);
    playing->gain_right = tone_gain * fminf(1.0f, pan);
    float pitch = (note - (int)tone_data[1] + (fine - (int)tone_data[2]) / 128.0f) / 12.0f;
    float rate = fminf(44100.0f * exp2f(pitch), 88200.0f);
    mixer_ch_set_limits(voice, 16, 88200.0f, 0);
    wav64_play(&playing->sample, voice);
    mixer_ch_set_freq(voice, rate);
    sound_apply_volume(voice);
#ifdef HERC_SOUND_AUDIT
    static int logged;
    if (logged++ < 32)
        debugf("[SFX] play bank=%u program=%u tone=%u voice=%d rate=%d vol=%d/%d\n",
               bank, program, tone, voice, (int)rate, left, right);
#endif
    return voice;
}

bool herc_sound_key_off(int voice, unsigned bank, unsigned program, unsigned tone, int note) {
    if (!herc_sound_voice_playing(voice)) return false;
    const SoundVoice *current = &voices[voice];
    if (current->bank != bank || current->program != program ||
        current->tone != tone || current->note != note)
        return false;
    herc_sound_stop_voice(voice);
    return true;
}

void herc_sound_set_voice_volume(int voice, int left, int right) {
    if (!herc_sound_voice_playing(voice)) return;
    voices[voice].left = left;
    voices[voice].right = right;
    sound_apply_volume(voice);
}

void herc_sound_set_volume(int left, int right) {
    master_left = left;
    master_right = right;
    for (int voice = 0; voice < SOUND_VOICES; voice++)
        if (herc_sound_voice_playing(voice)) sound_apply_volume(voice);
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
    if (xa_open && !mixer_ch_playing(XA_CHANNEL)) herc_xa_stop();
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
            debugf("[AUDIO] PCM submitted, samples=%d peak=%d music_ms=%lu\n",
                   samples, peak, music_player ? (unsigned long)mid64player_tell_ms(music_player) : 0ul);
            logged++;
        }
    }
    audio_write_end();
#else
    mixer_try_play();
#endif
}
