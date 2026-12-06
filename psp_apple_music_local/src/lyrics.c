#include "lyrics.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_lyric(const void *a, const void *b) {
    const LyricLine *la = (const LyricLine *)a;
    const LyricLine *lb = (const LyricLine *)b;
    if (la->time_ms < lb->time_ms) return -1;
    if (la->time_ms > lb->time_ms) return 1;
    return 0;
}

int lyrics_load_lrc(const char *lrc_path, LyricsData *out) {
    out->count = 0;
    FILE *fp = fopen(lrc_path, "r");
    if (!fp) return -1;

    char line[320];
    while (fgets(line, sizeof(line), fp) && out->count < MAX_LYRIC_LINES) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        int min = 0, sec = 0, frac = 0;
        char *rb = strchr(line, ']');
        if (line[0] == '[' && rb && sscanf(line, "[%d:%d.%d]", &min, &sec, &frac) >= 2) {
            uint32_t ms = (uint32_t)(min * 60000 + sec * 1000 + (frac < 100 ? frac * 10 : frac));
            const char *txt = rb + 1;
            while (*txt == ' ') txt++;
            if (*txt != '\0') {
                out->lines[out->count].time_ms = ms;
                snprintf(out->lines[out->count].text, sizeof(out->lines[out->count].text), "%s", txt);
                out->count++;
            }
        }
    }
    fclose(fp);
    if (out->count > 1) {
        qsort(out->lines, (size_t)out->count, sizeof(LyricLine), cmp_lyric);
    }
    return 0;
}

int lyrics_find_active_index(const LyricsData *data, uint32_t current_ms) {
    if (data->count == 0) return -1;
    int active = 0;
    for (int i = 0; i < data->count; i++) {
        if (data->lines[i].time_ms <= current_ms) {
            active = i;
        } else {
            break;
        }
    }
    return active;
}
