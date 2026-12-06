#include "ui_apple.h"
#include <pspkernel.h>
#include <pspgu.h>
#include <pspdisplay.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#define SCR_W 480
#define SCR_H 272
#define BUF_W 512

#define ATLAS_SIZE 512
#define GLYPH_CACHE_MAX 512

static unsigned int __attribute__((aligned(16))) g_list[262144];

typedef struct {
    float u, v;
    uint32_t color;
    float x, y, z;
} TexVertex;

typedef struct {
    uint32_t color;
    float x, y, z;
} ColorVertex;

typedef struct {
    uint32_t codepoint;
    uint8_t px_size;
    uint16_t ax, ay;
    uint8_t gw, gh;
    int8_t xoff, yoff;
    int16_t advance;
    uint8_t used;
} CachedGlyph;

static uint8_t *g_ttf_buf = NULL;
static stbtt_fontinfo g_font;
static int g_font_ready = 0;

static uint32_t *g_atlas = NULL;
static CachedGlyph g_glyphs[GLYPH_CACHE_MAX];
static int g_atlas_x = 1;
static int g_atlas_y = 1;
static int g_atlas_row_h = 0;
static int g_atlas_dirty = 0;

static void font_reset_atlas(void) {
    memset(g_glyphs, 0, sizeof(g_glyphs));
    if (g_atlas) memset(g_atlas, 0, ATLAS_SIZE * ATLAS_SIZE * 4);
    g_atlas_x = 1;
    g_atlas_y = 1;
    g_atlas_row_h = 0;
    g_atlas_dirty = 1;
}

static void font_init(void) {
    g_atlas = (uint32_t *)memalign(16, ATLAS_SIZE * ATLAS_SIZE * 4);
    if (!g_atlas) return;
    font_reset_atlas();

    const char *paths[] = {
        "ms0:/PSP/GAME/AppleMusicPSP/font.ttf",
        "ef0:/PSP/GAME/AppleMusicPSP/font.ttf",
        "font.ttf"
    };
    FILE *fp = NULL;
    for (int i = 0; i < 3 && !fp; i++) {
        fp = fopen(paths[i], "rb");
    }
    if (!fp) return;

    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz > 0 && sz <= 16 * 1024 * 1024) {
        g_ttf_buf = (uint8_t *)malloc((size_t)sz);
        if (g_ttf_buf && fread(g_ttf_buf, 1, (size_t)sz, fp) == (size_t)sz) {
            int offset = stbtt_GetFontOffsetForIndex(g_ttf_buf, 0);
            if (stbtt_InitFont(&g_font, g_ttf_buf, offset)) {
                g_font_ready = 1;
            }
        }
    }
    fclose(fp);
}

static void font_shutdown(void) {
    if (g_ttf_buf) { free(g_ttf_buf); g_ttf_buf = NULL; }
    if (g_atlas) { free(g_atlas); g_atlas = NULL; }
    g_font_ready = 0;
}

static uint32_t next_utf8(const char **p) {
    const uint8_t *s = (const uint8_t *)(*p);
    if (*s == 0) return 0;
    uint32_t cp = '?';
    if (s[0] < 0x80) {
        cp = s[0];
        *p += 1;
    } else if ((s[0] & 0xE0) == 0xC0 && s[1]) {
        cp = ((uint32_t)(s[0] & 0x1F) << 6) | (s[1] & 0x3F);
        *p += 2;
    } else if ((s[0] & 0xF0) == 0xE0 && s[1] && s[2]) {
        cp = ((uint32_t)(s[0] & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        *p += 3;
    } else if ((s[0] & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
        cp = ((uint32_t)(s[0] & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
             ((uint32_t)(s[2] & 0x3F) << 6)  | (s[3] & 0x3F);
        *p += 4;
    } else {
        *p += 1;
    }
    return cp;
}

static const CachedGlyph *get_glyph(uint32_t cp, uint8_t px_size) {
    if (!g_font_ready || !g_atlas) return NULL;
    int free_slot = -1;
    for (int i = 0; i < GLYPH_CACHE_MAX; i++) {
        if (g_glyphs[i].used) {
            if (g_glyphs[i].codepoint == cp && g_glyphs[i].px_size == px_size) {
                return &g_glyphs[i];
            }
        } else if (free_slot < 0) {
            free_slot = i;
        }
    }
    if (free_slot < 0) {
        font_reset_atlas();
        free_slot = 0;
    }

    float scale = stbtt_ScaleForPixelHeight(&g_font, (float)px_size);
    int adv = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(&g_font, (int)cp, &adv, &lsb);

    int w = 0, h = 0, xoff = 0, yoff = 0;
    uint8_t *bmp = stbtt_GetCodepointBitmap(&g_font, 0, scale, (int)cp, &w, &h, &xoff, &yoff);

    if (g_atlas_x + w + 2 >= ATLAS_SIZE) {
        g_atlas_x = 1;
        g_atlas_y += g_atlas_row_h + 2;
        g_atlas_row_h = 0;
    }
    if (g_atlas_y + h + 2 >= ATLAS_SIZE) {
        font_reset_atlas();
        free_slot = 0;
    }

    CachedGlyph *g = &g_glyphs[free_slot];
    g->codepoint = cp;
    g->px_size = px_size;
    g->ax = (uint16_t)g_atlas_x;
    g->ay = (uint16_t)g_atlas_y;
    g->gw = (uint8_t)(w > 255 ? 255 : w);
    g->gh = (uint8_t)(h > 255 ? 255 : h);
    g->xoff = (int8_t)xoff;
    g->yoff = (int8_t)yoff;
    g->advance = (int16_t)(adv * scale);
    g->used = 1;

    if (bmp && w > 0 && h > 0) {
        for (int row = 0; row < h; row++) {
            for (int col = 0; col < w; col++) {
                uint8_t a = bmp[row * w + col];
                g_atlas[(g_atlas_y + row) * ATLAS_SIZE + (g_atlas_x + col)] =
                    ((uint32_t)a << 24) | 0x00FFFFFF;
            }
        }
        g_atlas_x += w + 2;
        if (h > g_atlas_row_h) g_atlas_row_h = h;
        g_atlas_dirty = 1;
    }
    if (bmp) stbtt_FreeBitmap(bmp, NULL);
    return g;
}

static void draw_text_utf8(const char *str, float x, float y, float max_w, uint8_t px_size, uint32_t abgr) {
    if (!g_font_ready || !g_atlas || !str || !*str) return;

    float scale = stbtt_ScaleForPixelHeight(&g_font, (float)px_size);
    int ascent = 0, descent = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&g_font, &ascent, &descent, &line_gap);
    float baseline = y + ascent * scale;

    float pen_x = x;
    const char *p = str;
    const CachedGlyph *batch[128];
    float bx[128], by[128];
    int bcount = 0;

    while (*p && bcount < 128) {
        uint32_t cp = next_utf8(&p);
        if (cp == 0) break;
        const CachedGlyph *g = get_glyph(cp, px_size);
        if (!g) continue;
        if (max_w > 0 && (pen_x + g->advance - x) > max_w) break;
        if (g->gw > 0 && g->gh > 0) {
            batch[bcount] = g;
            bx[bcount] = pen_x + g->xoff;
            by[bcount] = baseline + g->yoff;
            bcount++;
        }
        pen_x += g->advance;
    }

    if (bcount == 0) return;
    if (g_atlas_dirty) {
        sceKernelDcacheWritebackAll();
        g_atlas_dirty = 0;
    }

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, ATLAS_SIZE, ATLAS_SIZE, ATLAS_SIZE, g_atlas);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);

    TexVertex *v = (TexVertex *)sceGuGetMemory((size_t)bcount * 2 * sizeof(TexVertex));
    for (int i = 0; i < bcount; i++) {
        const CachedGlyph *g = batch[i];
        v[i * 2].u = (float)g->ax;
        v[i * 2].v = (float)g->ay;
        v[i * 2].color = abgr;
        v[i * 2].x = bx[i];
        v[i * 2].y = by[i];
        v[i * 2].z = 0;

        v[i * 2 + 1].u = (float)(g->ax + g->gw);
        v[i * 2 + 1].v = (float)(g->ay + g->gh);
        v[i * 2 + 1].color = abgr;
        v[i * 2 + 1].x = bx[i] + g->gw;
        v[i * 2 + 1].y = by[i] + g->gh;
        v[i * 2 + 1].z = 0;
    }
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                   bcount * 2, 0, v);
}

static void draw_rect(float x, float y, float w, float h, uint32_t abgr) {
    ColorVertex *v = (ColorVertex *)sceGuGetMemory(2 * sizeof(ColorVertex));
    v[0].color = abgr; v[0].x = x;     v[0].y = y;     v[0].z = 0;
    v[1].color = abgr; v[1].x = x + w; v[1].y = y + h; v[1].z = 0;
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, v);
}

static void draw_art_texture(const AlbumArt *art, float x, float y, float w, float h) {
    if (!art || !art->rgba) {
        draw_rect(x, y, w, h, 0xFF3A3A3C);
        return;
    }
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, art->width, art->height, art->width, art->rgba);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);

    TexVertex *v = (TexVertex *)sceGuGetMemory(2 * sizeof(TexVertex));
    v[0].u = 0; v[0].v = 0; v[0].color = 0xFFFFFFFF; v[0].x = x;     v[0].y = y;     v[0].z = 0;
    v[1].u = (float)art->width; v[1].v = (float)art->height; v[1].color = 0xFFFFFFFF; v[1].x = x + w; v[1].y = y + h; v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, 0, v);
}

static void format_time(uint32_t ms, char *out, size_t len) {
    uint32_t sec = ms / 1000;
    snprintf(out, len, "%02u:%02u", (unsigned)(sec / 60), (unsigned)(sec % 60));
}

void ui_init(void) {
    font_init();
    sceGuInit();
    sceGuStart(GU_DIRECT, g_list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BUF_W);
    sceGuDispBuffer(SCR_W, SCR_H, (void *)(BUF_W * SCR_H * 4), BUF_W);
    sceGuOffset(2048 - (SCR_W / 2), 2048 - (SCR_H / 2));
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

void ui_shutdown(void) {
    sceGuTerm();
    font_shutdown();
}

void ui_render(const TrackInfo *tracks, int track_count, int selected_idx,
               int playing_idx, UIViewMode mode, const AlbumArt *art,
               const LyricsData *lyrics, uint32_t pos_ms, uint32_t dur_ms,
               PlayState state) {
    sceGuStart(GU_DIRECT, g_list);

    uint32_t bg = (mode == VIEW_NOW_PLAYING && art && art->rgba) ? art->dominant_color : 0xFF1C1C1E;
    sceGuClearColor(bg);
    sceGuClear(GU_COLOR_BUFFER_BIT);

    if (mode == VIEW_LIBRARY) {
        draw_rect(0, 0, 112, SCR_H - 42, 0xFF262629);
        draw_rect(10, 18, 92, 24, 0xFF3C23FA);
        draw_text_utf8("全部歌曲", 18, 22, 80, 14, 0xFFFFFFFF);

        char count_str[32];
        snprintf(count_str, sizeof(count_str), "共 %d 首", track_count);
        draw_text_utf8(count_str, 18, 52, 84, 12, 0xFFAEAEB2);
        draw_text_utf8("△ 歌词界面", 14, 204, 88, 12, 0xFF8E8E93);

        if (track_count == 0) {
            draw_text_utf8("未在 ms0:/MUSIC/ 找到音乐", 136, 108, 320, 15, 0xFFAEAEB2);
        } else {
            int start = (selected_idx > 4) ? selected_idx - 4 : 0;
            for (int i = 0; i < 6 && (start + i) < track_count; i++) {
                int idx = start + i;
                float ry = 18.0f + i * 34.0f;
                if (idx == selected_idx) {
                    draw_rect(124, ry, 344, 30, 0xFF3A3A3E);
                }
                if (idx == playing_idx) {
                    draw_rect(124, ry, 4, 30, 0xFF3C23FA);
                }
                draw_text_utf8(tracks[idx].title, 134, ry + 7, 260, 14,
                               (idx == playing_idx) ? 0xFF5E5EFF : 0xFFFFFFFF);
                draw_text_utf8(audio_format_name(tracks[idx].format), 416, ry + 8, 46, 12, 0xFF98989D);
            }
        }
    } else {
        draw_art_texture(art, 24, 18, 152, 152);
        if (playing_idx >= 0 && playing_idx < track_count) {
            draw_text_utf8(tracks[playing_idx].title, 24, 174, 154, 13, 0xFFFFFFFF);
        }

        draw_rect(24, 196, 152, 4, 0x55FFFFFF);
        float ratio = (dur_ms > 0) ? ((float)pos_ms / (float)dur_ms) : 0.0f;
        if (ratio > 1.0f) ratio = 1.0f;
        draw_rect(24, 196, 152.0f * ratio, 4, 0xFFFFFFFF);

        char t_pos[16], t_dur[16];
        format_time(pos_ms, t_pos, sizeof(t_pos));
        format_time(dur_ms, t_dur, sizeof(t_dur));
        draw_text_utf8(t_pos, 24, 204, 60, 11, 0xCCFFFFFF);
        draw_text_utf8(t_dur, 142, 204, 40, 11, 0xCCFFFFFF);

        /* 右侧同步歌词栏 */
        draw_rect(196, 16, 266, 202, 0x33000000);
        if (!lyrics || lyrics->count == 0) {
            draw_text_utf8("暂无同步歌词", 272, 98, 160, 14, 0x99FFFFFF);
            draw_text_utf8("请放置同名 .lrc 文件", 252, 120, 190, 12, 0x66FFFFFF);
        } else {
            int active = lyrics_find_active_index(lyrics, pos_ms);
            for (int offset = -2; offset <= 2; offset++) {
                int li = active + offset;
                if (li < 0 || li >= lyrics->count) continue;
                float ly = 104.0f + offset * 34.0f;
                if (offset == 0) {
                    draw_rect(202, ly - 4, 254, 28, 0x33FFFFFF);
                    draw_text_utf8(lyrics->lines[li].text, 208, ly + 1, 242, 14, 0xFFFFFFFF);
                } else {
                    draw_text_utf8(lyrics->lines[li].text, 208, ly + 2, 242, 13, 0x88FFFFFF);
                }
            }
        }
    }

    /* 底部迷你控制栏 */
    draw_rect(0, SCR_H - 42, SCR_W, 42, 0xEE2C2C2E);
    draw_art_texture(art, 10, SCR_H - 36, 30, 30);
    if (playing_idx >= 0 && playing_idx < track_count) {
        draw_text_utf8(tracks[playing_idx].title, 48, SCR_H - 34, 300, 13, 0xFFFFFFFF);
    } else {
        draw_text_utf8("未播放", 48, SCR_H - 34, 200, 13, 0xFFAEAEB2);
    }
    const char *st_txt = (state == PLAY_PLAYING) ? "播放中" : (state == PLAY_PAUSED ? "已暂停" : "已停止");
    draw_text_utf8(st_txt, 418, SCR_H - 33, 52, 12, 0xFFAEAEB2);

    draw_rect(48, SCR_H - 12, 420, 3, 0x44FFFFFF);
    float mini_ratio = (dur_ms > 0) ? ((float)pos_ms / (float)dur_ms) : 0.0f;
    if (mini_ratio > 1.0f) mini_ratio = 1.0f;
    draw_rect(48, SCR_H - 12, 420.0f * mini_ratio, 3, 0xFF3C23FA);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}
