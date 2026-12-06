#ifndef LYRICS_H
#define LYRICS_H

#include <stdint.h>

#define MAX_LYRIC_LINES 256

typedef struct {
    uint32_t time_ms;
    char text[192];
} LyricLine;

typedef struct {
    LyricLine lines[MAX_LYRIC_LINES];
    int count;
} LyricsData;

int lyrics_load_lrc(const char *lrc_path, LyricsData *out);
int lyrics_find_active_index(const LyricsData *data, uint32_t current_ms);

#endif
