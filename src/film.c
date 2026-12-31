// 影片解码：AVI 容器 + Indeo 4（third_party/indeo4），或 MPEG-1（third_party/pl_mpeg）
#include "film.h"
#include "sys.h"
#include "os.h"
#include "../third_party/indeo4/iv4.h"
#define PL_MPEG_IMPLEMENTATION
#include "../third_party/pl_mpeg/pl_mpeg.h"
static u32 le32(const u8 *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
}
static void push(u32 **a, int *n, u32 v) {
    if (!(*n & 1023))
        *a = realloc(*a, (*n + 1024) * sizeof(u32));
    (*a)[(*n)++] = v;
}
// ---------- AVI ----------
static int avi_open(Film *f) {
    const u8 *d = f->d;
    long long p = 12, e = f->n;
    if (e < 32 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "AVI ", 4))
        return 0;
    int kind = 0;
    double rate = 15, scale = 1;
    while (p + 8 <= e) {
        const u8 *c = d + p, *b = c + 8;
        u32 k = le32(c + 4);
        if (!memcmp(c, "LIST", 4)) {  // 进入列表内部（画面和声音放在一层层的 rec 列表里）
            p += 12;
            continue;
        }
        if (k > (u32)(e - p - 8))
            k = (u32)(e - p - 8);
        if (!memcmp(c, "strh", 4) && k >= 48) {
            kind = !memcmp(b, "vids", 4) ? 1 : !memcmp(b, "auds", 4) ? 2 : 0;
            if (kind == 1) {
                if (memcmp(b + 4, "IV41", 4) && memcmp(b + 4, "iv41", 4))
                    return 0;
                scale = le32(b + 20);
                rate = le32(b + 24);
            }
        } else if (!memcmp(c, "strf", 4) && k >= 16) {
            if (kind == 1) {
                f->w = le32(b + 4);
                f->h = abs((int)le32(b + 8));
            } else if (kind == 2 && b[0] == 1) {
                f->ch = b[2];
                f->rate = le32(b + 4);
                f->bits = b[14];
            }
        } else if (c[0] == '0' && c[2] == 'd' && (c[3] == 'c' || c[3] == 'b'))
            push(&f->vi, &f->nv, (u32)p);
        else if (c[0] == '0' && c[2] == 'w' && c[3] == 'b' && k)
            push(&f->ai, &f->na, (u32)p);
        p += 8 + (long long)k + (k & 1);
    }
    if (f->w < 16 || f->h < 16 || f->w > 2048 || f->h > 2048 || !f->nv || scale < 1 || rate < 1)
        return 0;
    f->fps = rate / scale;
    f->len = f->nv / f->fps;
    if ((f->bits != 16 && f->bits != 8) || f->ch < 1 || f->ch > 2)
        f->rate = 0;
    f->dec = iv4_open();
    f->line = malloc(f->w * 2 + 64);
    return f->dec != NULL;
}
static u8 clip8(int v) {
    return v < 0 ? 0 : v > 255 ? 255 : (u8)v;
}
// YUV 4:1:0 → RGB；色度每 4×4 像素才有一个值，用双线性插值放大
static void avi_rgb(Film *f, const Iv4Pic *q, u8 *o) {
    int cw = (q->w + 3) / 4, chh = (q->h + 3) / 4;
    for (int y = 0; y < q->h && y < f->h; y++) {
        int fy = y * 4 - 6, y0 = fy < 0 ? 0 : fy >> 4, wy = fy < 0 ? 0 : fy & 15, y1 = y0 + 1 < chh ? y0 + 1 : chh - 1;
        const u8 *Y = q->y + y * q->ys, *ua = q->u + y0 * q->uvs, *ub = q->u + y1 * q->uvs, *va = q->v + y0 * q->uvs,
                 *vb = q->v + y1 * q->uvs;
        for (int x = 0; x < q->w && x < f->w; x++, o += 4) {
            int fx = x * 4 - 6, x0 = fx < 0 ? 0 : fx >> 4, wx = fx < 0 ? 0 : fx & 15, x1 = x0 + 1 < cw ? x0 + 1 : cw - 1;
            int u = (ua[x0] * (16 - wx) + ua[x1] * wx) * (16 - wy) + (ub[x0] * (16 - wx) + ub[x1] * wx) * wy - 32768;
            int v = (va[x0] * (16 - wx) + va[x1] * wx) * (16 - wy) + (vb[x0] * (16 - wx) + vb[x1] * wx) * wy - 32768;
            int l = (Y[x] - 16) * 298 * 256;
            o[0] = clip8((l + 409 * v + 32768) >> 16);
            o[1] = clip8((l - 100 * u - 208 * v + 32768) >> 16);
            o[2] = clip8((l + 516 * u + 32768) >> 16);
            o[3] = 255;
        }
        if (q->w < f->w)
            o += 4 * (f->w - q->w);
    }
}
static int avi_picture(Film *f, double t, u8 *rgba) {
    int want = (int)(t * f->fps) + 1, got = 0;
    Iv4Pic q;
    if (f->cv >= f->nv && t > f->len)
        return -1;
    while (f->cv < f->nv && f->cv < want) {
        const u8 *c = f->d + f->vi[f->cv++];
        u32 k = le32(c + 4);
        if (k && iv4_decode(f->dec, c + 8, k, &q) > 0)
            got = 1;
    }
    if (got)
        avi_rgb(f, &q, rgba);
    return got;
}
static int avi_sound(Film *f, float (*out)[2], int max) {
    int n = 0, fr = f->ch * f->bits / 8;
    while (n < max && f->ca < f->na) {
        const u8 *c = f->d + f->ai[f->ca], *s = c + 8 + f->cpos;
        u32 k = le32(c + 4);
        if (f->cpos + fr > k) {
            f->ca++;
            f->cpos = 0;
            continue;
        }
        for (int i = 0; i < 2; i++) {
            int j = f->ch == 2 ? i : 0;
            out[n][i] = f->bits == 16 ? (int16_t)(s[2 * j] | s[2 * j + 1] << 8) / 32768.f : (s[j] - 128) / 128.f;
        }
        n++;
        f->cpos += fr;
    }
    return n;
}
// ---------- 对外 ----------
Film *film_open(const char *path) {
    Film *f = calloc(1, sizeof *f);
    size_t l = strlen(path);
    if (l > 4 && !strcmp(path + l - 4, ".mpg")) {
        FILE *h = os_fopen(path, "rb");
        plm_t *m = h ? plm_create_with_file(h, 1) : NULL;
        if (!m) {
            free(f);
            return NULL;
        }
        plm_set_audio_enabled(m, 1);
        f->mpg = m;
        f->w = plm_get_width(m);
        f->h = plm_get_height(m);
        f->rate = plm_get_samplerate(m);
        f->fps = plm_get_framerate(m);
        f->len = plm_get_duration(m);
        return f;
    }
    f->d = os_map(path, &f->n);
    if (!f->d || !avi_open(f)) {
        film_close(f);
        return NULL;
    }
    return f;
}
int film_picture(Film *f, double t, u8 *rgba) {
    if (!f->mpg)
        return avi_picture(f, t, rgba);
    plm_frame_t *g = f->pend ? f->pend : plm_decode_video(f->mpg), *show = NULL;
    while (g && g->time <= t) {
        show = g;
        plm_frame_to_rgba(show, rgba, f->w * 4);  // 解码下一帧会覆盖这一帧，先取出来
        g = plm_decode_video(f->mpg);
    }
    f->pend = g;
    if (show)
        for (int i = 0; i < f->w * f->h; i++)
            rgba[4 * i + 3] = 255;
    return show ? 1 : g ? 0 : -1;
}
int film_sound(Film *f, float (*out)[2], int max) {
    if (!f->mpg)
        return f->rate ? avi_sound(f, out, max) : 0;
    if (max < PLM_AUDIO_SAMPLES_PER_FRAME)
        return 0;
    plm_samples_t *s = plm_decode_audio(f->mpg);
    if (!s)
        return 0;
    memcpy(out, s->interleaved, s->count * 8);
    return s->count;
}
void film_close(Film *f) {
    if (!f)
        return;
    if (f->mpg)
        plm_destroy(f->mpg);
    iv4_close(f->dec);
    free(f->vi);
    free(f->ai);
    free(f->line);
    free(f);
}
