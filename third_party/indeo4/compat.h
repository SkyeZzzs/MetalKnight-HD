/*
 * Small replacements for the parts of FFmpeg that the Indeo 4 decoder uses:
 * bit reader (little endian), code tables, pictures and helper macros.
 * Written for DarkFront HD; same licence as the decoder (LGPL 2.1 or later).
 */
#pragma once
#include <inttypes.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define av_cold
#define av_always_inline inline
#define av_unused __attribute__((unused))
#define AVERROR_INVALIDDATA (-1001)
#define AVERROR_PATCHWELCOME (-1002)
#define AVERROR(e) (-(e))
#ifndef ENOMEM
#define ENOMEM 12
#define EINVAL 22
#endif
enum { AV_LOG_ERROR, AV_LOG_WARNING, AV_LOG_DEBUG };
#define av_log(...) ((void)0)
#define ff_dlog(...) ((void)0)
#define avpriv_report_missing_feature(...) ((void)0)
#define avpriv_request_sample(...) ((void)0)
#define FF_ARRAY_ELEMS(a) (sizeof(a) / sizeof((a)[0]))
#define av_assert0(x) do { if (!(x)) abort(); } while (0)
#define FFMIN(a, b) ((a) < (b) ? (a) : (b))
#define FFMAX(a, b) ((a) > (b) ? (a) : (b))
#define FFSIGN(a) ((a) > 0 ? 1 : -1)
#define FFALIGN(x, a) (((x) + (a) - 1) & ~((a) - 1))
#define FFSWAP(t, a, b) do { t swap_tmp_ = b; b = a; a = swap_tmp_; } while (0)

static inline int av_clip(int a, int lo, int hi) { return a < lo ? lo : a > hi ? hi : a; }
static inline uint8_t av_clip_uint8(int a) { return a < 0 ? 0 : a > 255 ? 255 : a; }
static inline unsigned av_clip_uintp2(int a, int p) { return a < 0 ? 0 : a > (1 << p) - 1 ? (1 << p) - 1 : a; }

/* zeroed memory with 32 bytes of slack behind it */
static inline void *av_mallocz(size_t n) { return calloc(1, n + 32); }
static inline void *av_calloc(size_t n, size_t s) { return calloc(n + 32 / (s ? s : 1) + 1, s); }
static inline void av_freep(void *p) { void **q = p; free(*q); *q = NULL; }

/* pictures */
enum { AV_PIX_FMT_YUV410P = 6 };
typedef struct AVFrame { uint8_t *data[3]; int linesize[3]; int w, h; } AVFrame;
typedef struct AVPacket { const uint8_t *data; int size; } AVPacket;
typedef struct AVCodecContext { void *priv_data; int width, height, pix_fmt, codec_id; int64_t max_pixels; } AVCodecContext;
enum { AV_CODEC_ID_INDEO5, AV_CODEC_ID_INDEO4 };
static inline AVFrame *av_frame_alloc(void) { return calloc(1, sizeof(AVFrame)); }
static inline void av_frame_unref(AVFrame *f) { for (int i = 0; i < 3; i++) free(f->data[i]); memset(f, 0, sizeof *f); }
static inline void av_frame_free(AVFrame **f) { if (*f) { av_frame_unref(*f); free(*f); *f = NULL; } }
static inline void av_frame_move_ref(AVFrame *d, AVFrame *s) { av_frame_unref(d); *d = *s; memset(s, 0, sizeof *s); }
static inline int av_image_check_size2(unsigned w, unsigned h, int64_t max, int fmt, int off, void *log)
{ (void)max; (void)fmt; (void)off; (void)log; return w && h && w <= 4096 && h <= 4096 ? 0 : AVERROR(EINVAL); }
static inline int ff_set_dimensions(AVCodecContext *c, int w, int h)
{ if (av_image_check_size2(w, h, 0, 0, 0, NULL) < 0) return AVERROR(EINVAL); c->width = w; c->height = h; return 0; }
static inline int ff_get_buffer(AVCodecContext *c, AVFrame *f, int flags)
{
    (void)flags;
    av_frame_unref(f);
    f->w = c->width;
    f->h = c->height;
    for (int i = 0; i < 3; i++) {
        int w = i ? (f->w + 3) >> 2 : f->w, h = i ? (f->h + 3) >> 2 : f->h;
        f->linesize[i] = FFALIGN(w, 32);
        if (!(f->data[i] = calloc(FFALIGN(h, 32), f->linesize[i])))
            return AVERROR(ENOMEM);
    }
    return 0;
}

/* run once */
typedef int AVOnce;
#define AV_ONCE_INIT 0
static inline void ff_thread_once(AVOnce *o, void (*f)(void)) { if (!*o) { *o = 1; f(); } }

/* bit reader: least significant bit first */
typedef struct GetBitContext { const uint8_t *buffer; int index, size_in_bits; } GetBitContext;
static inline int init_get_bits8(GetBitContext *g, const uint8_t *b, int n)
{ if (n < 0 || n > INT_MAX / 8 || !b) return AVERROR_INVALIDDATA; g->buffer = b; g->index = 0; g->size_in_bits = n * 8; return 0; }
static inline uint32_t peek32(const GetBitContext *g)
{
    int p = g->index >> 3, n = g->size_in_bits >> 3;
    uint64_t v = 0;
    for (int i = 0; i < 5; i++)
        if (p + i < n)
            v |= (uint64_t)g->buffer[p + i] << (8 * i);
    return (uint32_t)(v >> (g->index & 7));
}
static inline void skip_bits_long(GetBitContext *g, int n)
{ g->index = av_clip(g->index + n, 0, g->size_in_bits + 64); }
static inline void skip_bits(GetBitContext *g, int n) { skip_bits_long(g, n); }
static inline unsigned show_bits(GetBitContext *g, int n) { return peek32(g) & (n >= 32 ? ~0u : (1u << n) - 1); }
static inline unsigned get_bits(GetBitContext *g, int n) { unsigned v = show_bits(g, n); skip_bits_long(g, n); return v; }
static inline unsigned get_bits1(GetBitContext *g) { return get_bits(g, 1); }
static inline int get_bits_count(const GetBitContext *g) { return g->index; }
static inline int get_bits_left(GetBitContext *g) { return g->size_in_bits - g->index; }
static inline const uint8_t *align_get_bits(GetBitContext *g)
{ int n = -g->index & 7; if (n) skip_bits_long(g, n); return g->buffer + (g->index >> 3); }

/* code tables: one level, 13 bits wide (no code of the format is longer) */
typedef struct VLCElem { int16_t sym, len; } VLCElem;
typedef struct VLC { int bits; VLCElem *table; int table_size, table_allocated; } VLC;
enum { VLC_INIT_USE_STATIC = 1, VLC_INIT_OUTPUT_LE = 2 };
static inline int vlc_init(VLC *v, int bits, int n, const uint8_t *len, int a, int b, const uint16_t *code, int c, int d, int flags)
{
    (void)a; (void)b; (void)c; (void)d; (void)flags;
    if (!(v->table = calloc((size_t)1 << bits, sizeof(VLCElem))))
        return AVERROR(ENOMEM);
    v->bits = bits;
    v->table_size = v->table_allocated = 1 << bits;
    for (int i = 0; i < n; i++) {
        unsigned rev = 0;
        for (int k = 0; k < len[i]; k++)
            rev |= ((code[i] >> (len[i] - 1 - k)) & 1u) << k;
        for (unsigned x = rev; x < 1u << bits; x += 1u << len[i])
            v->table[x] = (VLCElem){ (int16_t)i, len[i] };
    }
    return 0;
}
static inline void ff_vlc_free(VLC *v) { free(v->table); v->table = NULL; }
static inline int get_vlc2(GetBitContext *g, const VLCElem *t, int bits, int depth)
{ (void)depth; VLCElem e = t[show_bits(g, bits)]; skip_bits_long(g, e.len ? e.len : 1); return e.len ? e.sym : -1; }

extern const uint8_t ff_zigzag_direct[64];
