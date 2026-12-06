#include "audio_engine.h"
#include <pspkernel.h>
#include <pspaudio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"
#include "stb_vorbis.c"

#define AUDIO_SAMPLES 1024

static SceUID g_thread_id = -1;
static int g_audio_ch = -1;
static volatile int g_running = 0;
static volatile PlayState g_state = PLAY_STOPPED;
static volatile uint32_t g_pos_ms = 0;
static volatile uint32_t g_dur_ms = 0;
static volatile int g_load_req = 0;
static TrackInfo g_pending_track;

static int16_t g_pcm_buf[2][AUDIO_SAMPLES * 2] __attribute__((aligned(64)));

static int audio_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    drmp3 mp3;
    drflac *flac = NULL;
    drwav wav;
    stb_vorbis *ogg = NULL;
    AudioFormat active_fmt = FMT_UNKNOWN;
    uint32_t sample_rate = 44100;
    uint32_t channels = 2;
    uint64_t played_frames = 0;
    int buf_idx = 0;

    while (g_running) {
        if (g_load_req) {
            if (active_fmt == FMT_MP3) drmp3_uninit(&mp3);
            if (active_fmt == FMT_FLAC && flac) { drflac_close(flac); flac = NULL; }
            if (active_fmt == FMT_WAV) drwav_uninit(&wav);
            if (active_fmt == FMT_OGG && ogg) { stb_vorbis_close(ogg); ogg = NULL; }
            active_fmt = FMT_UNKNOWN;
            played_frames = 0;
            g_pos_ms = 0;
            g_dur_ms = 0;

            TrackInfo t = g_pending_track;
            g_load_req = 0;

            if (t.format == FMT_MP3 && drmp3_init_file(&mp3, t.path, NULL)) {
                active_fmt = FMT_MP3;
                sample_rate = mp3.sampleRate;
                channels = mp3.channels;
                g_dur_ms = (uint32_t)(drmp3_get_pcm_frame_count(&mp3) * 1000ULL / sample_rate);
                g_state = PLAY_PLAYING;
            } else if (t.format == FMT_FLAC && (flac = drflac_open_file(t.path, NULL)) != NULL) {
                active_fmt = FMT_FLAC;
                sample_rate = flac->sampleRate;
                channels = flac->channels;
                g_dur_ms = (uint32_t)(flac->totalPCMFrameCount * 1000ULL / sample_rate);
                g_state = PLAY_PLAYING;
            } else if (t.format == FMT_WAV && drwav_init_file(&wav, t.path, NULL)) {
                active_fmt = FMT_WAV;
                sample_rate = wav.sampleRate;
                channels = wav.channels;
                g_dur_ms = (uint32_t)(wav.totalPCMFrameCount * 1000ULL / sample_rate);
                g_state = PLAY_PLAYING;
            } else if (t.format == FMT_OGG) {
                int err = 0;
                ogg = stb_vorbis_open_filename(t.path, &err, NULL);
                if (ogg) {
                    stb_vorbis_info info = stb_vorbis_get_info(ogg);
                    active_fmt = FMT_OGG;
                    sample_rate = info.sample_rate;
                    channels = (uint32_t)info.channels;
                    g_dur_ms = (uint32_t)(stb_vorbis_stream_length_in_seconds(ogg) * 1000.0f);
                    g_state = PLAY_PLAYING;
                }
            } else {
                g_state = PLAY_STOPPED;
            }
        }

        if (g_state != PLAY_PLAYING || active_fmt == FMT_UNKNOWN) {
            sceKernelDelayThread(15000);
            continue;
        }

        int16_t *out = g_pcm_buf[buf_idx];
        uint64_t frames_read = 0;

        if (active_fmt == FMT_MP3) {
            frames_read = drmp3_read_pcm_frames_s16(&mp3, AUDIO_SAMPLES, out);
        } else if (active_fmt == FMT_FLAC) {
            frames_read = drflac_read_pcm_frames_s16(flac, AUDIO_SAMPLES, out);
        } else if (active_fmt == FMT_WAV) {
            frames_read = drwav_read_pcm_frames_s16(&wav, AUDIO_SAMPLES, out);
        } else if (active_fmt == FMT_OGG) {
            int n = stb_vorbis_get_samples_short_interleaved(ogg, 2, out, AUDIO_SAMPLES * 2);
            frames_read = (n > 0) ? (uint64_t)n : 0;
        }

        if (frames_read == 0) {
            g_state = PLAY_STOPPED;
            continue;
        }

        if (channels == 1 && active_fmt != FMT_OGG) {
            for (int i = (int)frames_read - 1; i >= 0; i--) {
                int16_t s = out[i];
                out[i * 2] = s;
                out[i * 2 + 1] = s;
            }
        }
        if (frames_read < AUDIO_SAMPLES) {
            memset(out + frames_read * 2, 0, (AUDIO_SAMPLES - frames_read) * 4);
        }

        played_frames += frames_read;
        g_pos_ms = (uint32_t)(played_frames * 1000ULL / (sample_rate ? sample_rate : 44100));

        sceAudioOutputBlocking(g_audio_ch, PSP_AUDIO_VOLUME_MAX, out);
        buf_idx ^= 1;
    }

    if (active_fmt == FMT_MP3) drmp3_uninit(&mp3);
    if (active_fmt == FMT_FLAC && flac) drflac_close(flac);
    if (active_fmt == FMT_WAV) drwav_uninit(&wav);
    if (active_fmt == FMT_OGG && ogg) stb_vorbis_close(ogg);
    return 0;
}

int audio_engine_init(void) {
    g_audio_ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, AUDIO_SAMPLES, PSP_AUDIO_FORMAT_STEREO);
    if (g_audio_ch < 0) return -1;
    g_running = 1;
    g_thread_id = sceKernelCreateThread("AudioDecodeThread", audio_thread, 0x12, 0x10000, 0, NULL);
    if (g_thread_id < 0) return -1;
    sceKernelStartThread(g_thread_id, 0, NULL);
    return 0;
}

void audio_engine_shutdown(void) {
    g_running = 0;
    if (g_thread_id >= 0) {
        sceKernelWaitThreadEnd(g_thread_id, NULL);
        sceKernelDeleteThread(g_thread_id);
        g_thread_id = -1;
    }
    if (g_audio_ch >= 0) {
        sceAudioChRelease(g_audio_ch);
        g_audio_ch = -1;
    }
}

int audio_engine_play(const TrackInfo *track) {
    g_pending_track = *track;
    g_load_req = 1;
    return 0;
}

void audio_engine_toggle_pause(void) {
    if (g_state == PLAY_PLAYING) g_state = PLAY_PAUSED;
    else if (g_state == PLAY_PAUSED) g_state = PLAY_PLAYING;
}

void audio_engine_stop(void) {
    g_state = PLAY_STOPPED;
}

PlayState audio_engine_get_state(void) { return g_state; }
uint32_t audio_engine_get_position_ms(void) { return g_pos_ms; }
uint32_t audio_engine_get_duration_ms(void) { return g_dur_ms; }
