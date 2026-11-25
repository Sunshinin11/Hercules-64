#ifndef HERC_MOVIES_H
#define HERC_MOVIES_H

#include <stdbool.h>
#include <stdint.h>

int herc_play_movie(uint32_t movie_id, uint32_t flags);
void herc_before_movie(void);
void herc_after_movie(void);

#endif
