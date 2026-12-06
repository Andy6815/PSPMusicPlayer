#ifndef AUDIO_ENGINE_H
#define AUDIO_ENGINE_H

#include "metadata_art.h"
#include <stdint.h>

typedef enum {
    PLAY_STOPPED = 0,
    PLAY_PLAYING,
    PLAY_PAUSED
} PlayState;

int audio_engine_init(void);
void audio_engine_shutdown(void);

int audio_engine_play(const TrackInfo *track);
void audio_engine_toggle_pause(void);
void audio_engine_stop(void);

PlayState audio_engine_get_state(void);
uint32_t audio_engine_get_position_ms(void);
uint32_t audio_engine_get_duration_ms(void);

#endif
