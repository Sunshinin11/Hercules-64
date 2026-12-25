#ifndef HERC_MOVIES_H
#define HERC_MOVIES_H

#include <stdbool.h>
#include <stdint.h>

typedef struct surface_s surface_t;

int herc_play_movie(uint32_t movie_id, uint32_t flags);
void herc_before_movie(void);
void herc_after_movie(void);
surface_t *herc_movie_fb(int idx);
void herc_movie_show_fb(int idx);

#endif
