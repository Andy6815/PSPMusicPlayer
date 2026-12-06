#include "metadata_art.h"
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <malloc.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_THREAD_LOCALS
#include "stb_image.h"

static AudioFormat detect_format(const char *name) {
    const char *ext = strrchr(name, '.');
    if (!ext) return FMT_UNKNOWN;
    if (strcasecmp(ext, ".mp3") == 0) return FMT_MP3;
    if (strcasecmp(ext, ".flac") == 0) return FMT_FLAC;
    if (strcasecmp(ext, ".wav") == 0) return FMT_WAV;
    if (strcasecmp(ext, ".ogg") == 0) return FMT_OGG;
    if (strcasecmp(ext, ".m4a") == 0 || strcasecmp(ext, ".aac") == 0) return FMT_M4A_AAC;
    if (strcasecmp(ext, ".opus") == 0) return FMT_OPUS;
    return FMT_UNKNOWN;
}

const char *audio_format_name(AudioFormat fmt) {
    switch (fmt) {
        case FMT_MP3: return "MP3";
        case FMT_FLAC: return "FLAC";
        case FMT_WAV: return "WAV";
        case FMT_OGG: return "OGG";
        case FMT_M4A_AAC: return "AAC";
        case FMT_OPUS: return "OPUS";
        default: return "AUDIO";
    }
}

static void build_lrc_path(const char *audio_path, char *lrc_out, size_t max_len) {
    strncpy(lrc_out, audio_path, max_len - 1);
    lrc_out[max_len - 1] = '\0';
    char *dot = strrchr(lrc_out, '.');
    if (dot) {
        snprintf(dot, max_len - (size_t)(dot - lrc_out), ".lrc");
    }
}

static void extract_fallback_title(const char *filename, char *title_out, size_t max_len) {
    strncpy(title_out, filename, max_len - 1);
    title_out[max_len - 1] = '\0';
    char *dot = strrchr(title_out, '.');
    if (dot) *dot = '\0';
}

static void scan_dir_recursive(const char *dir_path, TrackInfo *tracks, int *count, int max_tracks, int depth) {
    if (*count >= max_tracks || depth > 4) return;
    SceUID dfd = sceIoDopen(dir_path);
    if (dfd < 0) return;

    SceIoDirent entry;
    memset(&entry, 0, sizeof(entry));
    while (sceIoDread(dfd, &entry) > 0 && *count < max_tracks) {
        if (entry.d_name[0] == '.') {
            memset(&entry, 0, sizeof(entry));
            continue;
        }
        char full[256];
        snprintf(full, sizeof(full), "%s/%s", dir_path, entry.d_name);

        if (FIO_S_ISDIR(entry.d_stat.st_mode)) {
            scan_dir_recursive(full, tracks, count, max_tracks, depth + 1);
        } else {
            AudioFormat fmt = detect_format(entry.d_name);
            if (fmt != FMT_UNKNOWN) {
                TrackInfo *t = &tracks[*count];
                memset(t, 0, sizeof(TrackInfo));
                snprintf(t->path, sizeof(t->path), "%s", full);
                extract_fallback_title(entry.d_name, t->title, sizeof(t->title));
                snprintf(t->artist, sizeof(t->artist), "本地资料库");
                snprintf(t->album, sizeof(t->album), "MUSIC");
                build_lrc_path(full, t->lrc_path, sizeof(t->lrc_path));
                t->format = fmt;
                (*count)++;
            }
        }
        memset(&entry, 0, sizeof(entry));
    }
    sceIoDclose(dfd);
}

int library_scan(TrackInfo *tracks, int max_tracks) {
    int count = 0;
    scan_dir_recursive("ms0:/MUSIC", tracks, &count, max_tracks, 0);
    scan_dir_recursive("ef0:/MUSIC", tracks, &count, max_tracks, 0);
    return count;
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint32_t read_synchsafe(const uint8_t *p) {
    return ((uint32_t)(p[0] & 0x7F) << 21) | ((uint32_t)(p[1] & 0x7F) << 14) |
           ((uint32_t)(p[2] & 0x7F) << 7)  | ((uint32_t)(p[3] & 0x7F));
}

static uint8_t *extract_id3v2_apic(const char *path, size_t *out_size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    uint8_t hdr[10];
    if (fread(hdr, 1, 10, fp) != 10 || memcmp(hdr, "ID3", 3) != 0) {
        fclose(fp);
        return NULL;
    }
    uint8_t ver = hdr[3];
    uint32_t tag_size = read_synchsafe(hdr + 6);
    if (tag_size > 4 * 1024 * 1024) tag_size = 4 * 1024 * 1024;

    uint8_t *buf = (uint8_t *)malloc(tag_size);
    if (!buf) { fclose(fp); return NULL; }
    size_t n = fread(buf, 1, tag_size, fp);
    fclose(fp);

    size_t pos = 0;
    while (pos + 10 <= n) {
        if (buf[pos] == 0) break;
        char id[5] = { (char)buf[pos], (char)buf[pos+1], (char)buf[pos+2], (char)buf[pos+3], 0 };
        uint32_t fsize = (ver >= 4) ? read_synchsafe(buf + pos + 4) : read_be32(buf + pos + 4);
        pos += 10;
        if (fsize == 0 || pos + fsize > n) break;

        if (strcmp(id, "APIC") == 0 && fsize > 4) {
            uint8_t enc = buf[pos];
            size_t i = pos + 1;
            while (i < pos + fsize && buf[i] != 0) i++;
            i++;
            if (i < pos + fsize) i++;
            if (enc == 1 || enc == 2) {
                while (i + 1 < pos + fsize && !(buf[i] == 0 && buf[i+1] == 0)) i += 2;
                i += 2;
            } else {
                while (i < pos + fsize && buf[i] != 0) i++;
                i++;
            }
            if (i < pos + fsize) {
                size_t img_len = (pos + fsize) - i;
                uint8_t *img = (uint8_t *)malloc(img_len);
                if (img) {
                    memcpy(img, buf + i, img_len);
                    *out_size = img_len;
                    free(buf);
                    return img;
                }
            }
        }
        pos += fsize;
    }
    free(buf);
    return NULL;
}

static uint8_t *extract_flac_picture(const char *path, size_t *out_size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    uint8_t sig[4];
    if (fread(sig, 1, 4, fp) != 4 || memcmp(sig, "fLaC", 4) != 0) {
        fclose(fp);
        return NULL;
    }
    int is_last = 0;
    while (!is_last) {
        uint8_t bh[4];
        if (fread(bh, 1, 4, fp) != 4) break;
        is_last = (bh[0] & 0x80) != 0;
        uint8_t btype = bh[0] & 0x7F;
        uint32_t blen = ((uint32_t)bh[1] << 16) | ((uint32_t)bh[2] << 8) | bh[3];
        if (btype == 6 && blen > 32 && blen <= 4 * 1024 * 1024) {
            uint8_t *blk = (uint8_t *)malloc(blen);
            if (!blk) break;
            if (fread(blk, 1, blen, fp) == blen) {
                size_t p = 4;
                if (p + 4 <= blen) {
                    uint32_t mime_len = read_be32(blk + p); p += 4 + mime_len;
                    if (p + 4 <= blen) {
                        uint32_t desc_len = read_be32(blk + p); p += 4 + desc_len + 16;
                        if (p + 4 <= blen) {
                            uint32_t pic_len = read_be32(blk + p); p += 4;
                            if (p + pic_len <= blen) {
                                uint8_t *img = (uint8_t *)malloc(pic_len);
                                if (img) {
                                    memcpy(img, blk + p, pic_len);
                                    *out_size = pic_len;
                                    free(blk);
                                    fclose(fp);
                                    return img;
                                }
                            }
                        }
                    }
                }
            }
            free(blk);
            break;
        } else {
            fseek(fp, (long)blen, SEEK_CUR);
        }
    }
    fclose(fp);
    return NULL;
}

static uint32_t compute_dominant_color(const uint32_t *rgba, int w, int h) {
    uint64_t r = 0, g = 0, b = 0, cnt = 0;
    for (int y = 0; y < h; y += 4) {
        for (int x = 0; x < w; x += 4) {
            uint32_t px = rgba[y * w + x];
            r += px & 0xFF;
            g += (px >> 8) & 0xFF;
            b += (px >> 16) & 0xFF;
            cnt++;
        }
    }
    if (cnt == 0) return 0xFF281E1E;
    uint8_t dr = (uint8_t)((r / cnt) * 45 / 100);
    uint8_t dg = (uint8_t)((g / cnt) * 45 / 100);
    uint8_t db = (uint8_t)((b / cnt) * 45 / 100);
    return 0xFF000000 | ((uint32_t)db << 16) | ((uint32_t)dg << 8) | dr;
}

static void bilinear_resize(const uint8_t *src, int sw, int sh, uint32_t *dst, int dw, int dh) {
    for (int y = 0; y < dh; y++) {
        float fy = ((float)y + 0.5f) * sh / dh - 0.5f;
        int y0 = (int)fy; if (y0 < 0) y0 = 0;
        int y1 = (y0 + 1 < sh) ? y0 + 1 : y0;
        float wy = fy - y0; if (wy < 0) wy = 0;
        for (int x = 0; x < dw; x++) {
            float fx = ((float)x + 0.5f) * sw / dw - 0.5f;
            int x0 = (int)fx; if (x0 < 0) x0 = 0;
            int x1 = (x0 + 1 < sw) ? x0 + 1 : x0;
            float wx = fx - x0; if (wx < 0) wx = 0;

            const uint8_t *p00 = src + (y0 * sw + x0) * 4;
            const uint8_t *p10 = src + (y0 * sw + x1) * 4;
            const uint8_t *p01 = src + (y1 * sw + x0) * 4;
            const uint8_t *p11 = src + (y1 * sw + x1) * 4;

            uint8_t c[4];
            for (int k = 0; k < 4; k++) {
                float v0 = p00[k] * (1.0f - wx) + p10[k] * wx;
                float v1 = p01[k] * (1.0f - wx) + p11[k] * wx;
                c[k] = (uint8_t)(v0 * (1.0f - wy) + v1 * wy);
            }
            dst[y * dw + x] = ((uint32_t)c[3] << 24) | ((uint32_t)c[2] << 16) | ((uint32_t)c[1] << 8) | c[0];
        }
    }
}

int album_art_load_for_track(const TrackInfo *track, AlbumArt *out_art, int target_size) {
    memset(out_art, 0, sizeof(AlbumArt));
    size_t raw_size = 0;
    uint8_t *raw = NULL;

    if (track->format == FMT_MP3) raw = extract_id3v2_apic(track->path, &raw_size);
    else if (track->format == FMT_FLAC) raw = extract_flac_picture(track->path, &raw_size);

    int sw = 0, sh = 0, ch = 0;
    uint8_t *decoded = NULL;
    if (raw) {
        decoded = stbi_load_from_memory(raw, (int)raw_size, &sw, &sh, &ch, 4);
        free(raw);
    }

    if (!decoded) {
        char dir[256];
        strncpy(dir, track->path, sizeof(dir) - 1);
        dir[sizeof(dir) - 1] = '\0';
        char *slash = strrchr(dir, '/');
        if (slash) {
            *slash = '\0';
            const char *names[] = {"cover.jpg", "cover.png", "folder.jpg", "album.jpg"};
            for (int i = 0; i < 4 && !decoded; i++) {
                char img_path[280];
                snprintf(img_path, sizeof(img_path), "%s/%s", dir, names[i]);
                decoded = stbi_load(img_path, &sw, &sh, &ch, 4);
            }
        }
    }

    if (!decoded) return -1;

    out_art->width = target_size;
    out_art->height = target_size;
    out_art->rgba = (uint32_t *)memalign(16, (size_t)target_size * target_size * 4);
    if (!out_art->rgba) {
        stbi_image_free(decoded);
        return -1;
    }

    bilinear_resize(decoded, sw, sh, out_art->rgba, target_size, target_size);
    stbi_image_free(decoded);
    out_art->dominant_color = compute_dominant_color(out_art->rgba, target_size, target_size);
    return 0;
}

void album_art_free(AlbumArt *art) {
    if (art->rgba) {
        free(art->rgba);
        art->rgba = NULL;
    }
    art->width = 0;
    art->height = 0;
}
