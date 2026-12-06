#ifndef METADATA_ART_H
#define METADATA_ART_H

#include <stdint.h>
#include <stddef.h>

typedef enum {
    FMT_UNKNOWN = 0,
    FMT_MP3,
    FMT_FLAC,
    FMT_WAV,
    FMT_OGG,
    FMT_M4A_AAC,
    FMT_OPUS
} AudioFormat;

typedef struct {
    char path[256];
    char title[128];
    char artist[128];
    char album[128];
    char lrc_path[256];
    AudioFormat format;
    uint32_t duration_ms;
} TrackInfo;

typedef struct {
    uint32_t *rgba;
    int width;
    int height;
    uint32_t dominant_color;
} AlbumArt;

int library_scan(TrackInfo *tracks, int max_tracks);
int album_art_load_for_track(const TrackInfo *track, AlbumArt *out_art, int target_size);
void album_art_free(AlbumArt *art);
const char *audio_format_name(AudioFormat fmt);

#endif
