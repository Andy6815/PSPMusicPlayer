#include <pspkernel.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include <psppower.h>
#include "metadata_art.h"
#include "audio_engine.h"
#include "lyrics.h"
#include "ui_apple.h"

PSP_MODULE_INFO("AppleMusicLocalPSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_MAX();

static int g_exit = 0;

static int exit_callback(int arg1, int arg2, void *common) {
    (void)arg1; (void)arg2; (void)common;
    g_exit = 1;
    return 0;
}

static int callback_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

int main(void) {
    int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, NULL);
    if (thid >= 0) sceKernelStartThread(thid, 0, NULL);

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    static TrackInfo tracks[256];
    int track_count = library_scan(tracks, 256);
    int selected = 0;
    int playing = -1;
    UIViewMode mode = VIEW_LIBRARY;

    AlbumArt current_art = {0};
    LyricsData current_lyrics = {0};

    ui_init();
    audio_engine_init();

    SceCtrlData pad, old_pad = {0};
    int screen_off = 0;

    while (!g_exit) {
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int pressed = pad.Buttons & ~old_pad.Buttons;
        old_pad = pad;

        if (pressed & PSP_CTRL_DOWN && selected + 1 < track_count) selected++;
        if (pressed & PSP_CTRL_UP && selected > 0) selected--;

        if (pressed & PSP_CTRL_CROSS && track_count > 0) {
            playing = selected;
            album_art_free(&current_art);
            album_art_load_for_track(&tracks[playing], &current_art, 256);
            lyrics_load_lrc(tracks[playing].lrc_path, &current_lyrics);
            audio_engine_play(&tracks[playing]);
            mode = VIEW_NOW_PLAYING;
        }

        if (pressed & PSP_CTRL_SQUARE) {
            audio_engine_toggle_pause();
        }

        if (pressed & PSP_CTRL_TRIANGLE) {
            mode = (mode == VIEW_LIBRARY) ? VIEW_NOW_PLAYING : VIEW_LIBRARY;
        }

        if (pressed & PSP_CTRL_RTRIGGER && track_count > 0) {
            playing = (playing + 1) % track_count;
            selected = playing;
            album_art_free(&current_art);
            album_art_load_for_track(&tracks[playing], &current_art, 256);
            lyrics_load_lrc(tracks[playing].lrc_path, &current_lyrics);
            audio_engine_play(&tracks[playing]);
        }

        if (pressed & PSP_CTRL_LTRIGGER && track_count > 0) {
            playing = (playing - 1 + track_count) % track_count;
            selected = playing;
            album_art_free(&current_art);
            album_art_load_for_track(&tracks[playing], &current_art, 256);
            lyrics_load_lrc(tracks[playing].lrc_path, &current_lyrics);
            audio_engine_play(&tracks[playing]);
        }

        if (pressed & PSP_CTRL_SELECT) {
            screen_off = !screen_off;
            scePowerSetClockFrequency(screen_off ? 133 : 222, screen_off ? 133 : 222, screen_off ? 66 : 111);
        }

        if (!screen_off) {
            ui_render(tracks, track_count, selected, playing, mode, &current_art,
                      &current_lyrics, audio_engine_get_position_ms(),
                      audio_engine_get_duration_ms(), audio_engine_get_state());
        } else {
            sceDisplayWaitVblankStart();
        }
    }

    album_art_free(&current_art);
    audio_engine_shutdown();
    ui_shutdown();
    sceKernelExitGame();
    return 0;
}
