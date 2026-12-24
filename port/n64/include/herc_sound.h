#ifndef HERC_SOUND_H
#define HERC_SOUND_H

#include <stdbool.h>
#include <stdint.h>

void herc_sound_open_bank(unsigned bank, uint32_t header);
void herc_sound_load_bank(unsigned bank, uint32_t body);
void herc_sound_close_bank(unsigned bank);
bool herc_sound_get_attribute(unsigned bank, unsigned program, int tone, uint32_t output);
int herc_sound_key_on(unsigned bank, unsigned program, unsigned tone, int note,
                      int fine, int left, int right, int requested_voice);
bool herc_sound_key_off(int voice, unsigned bank, unsigned program, unsigned tone, int note);
void herc_sound_stop_voice(int voice);
void herc_sound_set_voice_volume(int voice, int left, int right);
bool herc_sound_get_voice_volume(int voice, int *left, int *right);
bool herc_sound_voice_playing(int voice);
void herc_sound_set_volume(int left, int right);
void herc_sound_poll(void);
void herc_sound_suspend(void);

int herc_music_open(uint32_t address, unsigned bank);
void herc_music_play(int track, bool loop);
void herc_music_pause(int track);
void herc_music_stop(int track);
void herc_music_close(int track);
void herc_music_replay(int track);
void herc_music_volume(int track, unsigned left, unsigned right);
bool herc_music_get_volume(int track, unsigned *left, unsigned *right);

bool herc_xa_play(uint32_t lba, unsigned channel);
void herc_xa_stop(void);

#endif
