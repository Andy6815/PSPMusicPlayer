#ifndef UI_APPLE_H
#define UI_APPLE_H

#include "metadata_art.h"
#include "lyrics.h"
#include "audio_engine.h"

typedef enum {
    VIEW_LIBRARY = 0,
    VIEW_NOW_PLAYING
} UIViewMode;

void ui_init(void);
void ui_shutdown(void);
void ui_render(const TrackInfo *tracks, int track_count, int selected_idx,
               int playing_idx, UIViewMode mode, const AlbumArt *art,
               const LyricsData *lyrics, uint32_t pos_ms, uint32_t dur_ms,
               PlayState state);

#endif
