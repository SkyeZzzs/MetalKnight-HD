// 图片放大网络：34 层 3×3 卷积，64 个通道，最后每个像素排成 4×4。用 Winograd 算法把乘法减到四分之一
#include "up.h"
#include "sys.h"
#include "sdlmin.h"
#if defined(__x86_64__)
#include <cpuid.h>
#endif
typedef float v8 __attribute__((vector_size(32), aligned(16), may_alias));
typedef int32_t v8i __attribute__((vector_size(32), aligned(16), may_alias));
enum { UPT = 44, NL = 34, TILE = 160, PAD = 10, MW = TILE + 2 * PAD + 4 };
#pragma GCC diagnostic ignored "-Wpsabi"
#if defined(__x86_64__)
#define KT __attribute__((target("avx2,fma")))
#define KN _avx2
#define KR 6
#define KV 2
#include "upk.h"
#define KT __attribute__((target("avx")))
#define KN _avx
#define KR 4
#define KV 2
#include "upk.h"
#define KT
#define KN _base
#define KR 4
#define KV 1
#include "upk.h"
#else
#define KT
#define KN _base
#define KR 6
#define KV 2
#include "upk.h"
#endif
static float *wt, bias[NL][64], slope[NL][64];  // wt：每层 36 个频率 × 64 × 64
static int kvec;
static void (*layer)(const float *restrict, float *restrict, int, int, const float *, const float *, const float *,
                     float *restrict, float *restrict);
static const char *kind = "none";
volatile int up_stop;
const char *up_kind(void) {
    return kind;
}
static float half(uint16_t h) {
    uint32_t s = (h & 0x8000u) << 16, e = (h >> 10) & 31, m = h & 1023;
    union {
        uint32_t u;
        float f;
    } v;
    if (!e) {
        v.f = m / 16777216.f;
        v.u |= s;
    } else
        v.u = s | (e == 31 ? 255 : e + 112) << 23 | m << 13;
    return v.f;
}
static void *big(size_t n) {  // 32 字节对齐、清零
    char *p = calloc(1, n + 64);
    char *q = (char *)(((uintptr_t)p + 64) & ~(uintptr_t)63);
    ((void **)q)[-1] = p;
    return q;
}
static void big_free(void *q) {
    if (q)
        free(((void **)q)[-1]);
}
int up_load(const uint8_t *d, long len) {
    if (wt)
        return 1;
    if (!d || len != 16 + 2 * 1213296 || memcmp(d, "UPS4", 4))
        return 0;
    kvec = 2;
    layer = layer_base;
#if defined(__x86_64__)
    unsigned a = 0, b = 0, c = 0, e = 0;
    __get_cpuid(1, &a, &b, &c, &e);
    if (SDL_HasAVX2() && (c >> 12 & 1))  // 第 12 位：FMA
        layer = layer_avx2, kind = "AVX2";
    else if (SDL_HasAVX())
        layer = layer_avx, kind = "AVX";
    else
        kvec = 1, kind = "SSE2";
#else
    kind = "NEON";
#endif
    static const float G[6][3] = { { 1 / 4.f, 0, 0 },
                                   { -1 / 6.f, -1 / 6.f, -1 / 6.f },
                                   { -1 / 6.f, 1 / 6.f, -1 / 6.f },
                                   { 1 / 24.f, 1 / 12.f, 1 / 6.f },
                                   { 1 / 24.f, -1 / 12.f, 1 / 6.f },
                                   { 0, 0, 1 } };
    float *w = big(sizeof(float) * NL * 36 * 4096);
    const uint8_t *p = d + 16;
#define NEXT (p += 2, half((uint16_t)(p[-2] | p[-1] << 8)))
    int cols = kvec * 8;
    for (int l = 0; l < NL; l++) {
        int ni = l ? 64 : 3, no = l == NL - 1 ? 48 : 64;
        for (int o = 0; o < no; o++)
            for (int i = 0; i < ni; i++) {
                float k[3][3], t[6][3];
                for (int a = 0; a < 9; a++)
                    k[a / 3][a % 3] = NEXT;
                for (int a = 0; a < 6; a++)
                    for (int b = 0; b < 3; b++)
                        t[a][b] = G[a][0] * k[0][b] + G[a][1] * k[1][b] + G[a][2] * k[2][b];
                for (int a = 0; a < 6; a++)
                    for (int b = 0; b < 6; b++) {
                        float v = t[a][0] * G[b][0] + t[a][1] * G[b][1] + t[a][2] * G[b][2];
                        w[(long)(l * 36 + a * 6 + b) * 4096 + (o / cols * cols) * 64 + i * cols + o % cols] = v;
                    }
            }
        for (int o = 0; o < no; o++)
            bias[l][o] = NEXT;
        if (l < NL - 1)
            for (int o = 0; o < no; o++)
                slope[l][o] = NEXT;
    }
    wt = w;
    return 1;
}
typedef struct {
    float *a, *b, *v, *y;
} Ctx;
void *up_new(void) {
    Ctx *c = calloc(1, sizeof *c);
    c->a = big(sizeof(float) * (MW + 2) * (MW + 2) * 64);
    c->b = big(sizeof(float) * (MW + 2) * (MW + 2) * 64);
    c->v = big(sizeof(float) * 36 * UPT * 64);
    c->y = big(sizeof(float) * 36 * UPT * 64);
    return c;
}
void up_free(void *q) {
    Ctx *c = q;
    if (!c)
        return;
    big_free(c->a);
    big_free(c->b);
    big_free(c->v);
    big_free(c->y);
    free(c);
}
static int mirror(int x, int n) {
    if (x < 0)
        x = -x;
    if (x >= n)
        x = 2 * n - 2 - x;
    return x < 0 ? 0 : x >= n ? n - 1 : x;
}
int up_run(void *q, const uint8_t *rgb, int w, int h, uint8_t *out) {
    Ctx *c = q;
    for (int y0 = 0; y0 < h; y0 += TILE)
        for (int x0 = 0; x0 < w; x0 += TILE) {
            int tw = w - x0 < TILE ? w - x0 : TILE, th = h - y0 < TILE ? h - y0 : TILE;
            int W = (tw + 2 * PAD + 3) & ~3, H = (th + 2 * PAD + 3) & ~3;
            long st = (W + 2) * 64;
            memset(c->a, 0, sizeof(float) * st * (H + 2));
            memset(c->b, 0, sizeof(float) * st * (H + 2));
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++) {
                    const uint8_t *s = rgb + 3 * (mirror(y0 - PAD + y, h) * (long)w + mirror(x0 - PAD + x, w));
                    float *d = c->a + (y + 1) * st + (x + 1) * 64;
                    for (int k = 0; k < 3; k++)
                        d[k] = s[k] / 255.f;
                }
            float *a = c->a, *b = c->b;
            for (int l = 0; l < NL; l++) {
                if (up_stop)
                    return 0;
                layer(a, b, W, H, wt + (long)l * 36 * 4096, bias[l], l < NL - 1 ? slope[l] : NULL, c->v, c->y);
                float *t = a;
                a = b;
                b = t;
                if (!l)
                    memset(b, 0, sizeof(float) * st * (H + 2));
            }
            for (int y = 0; y < th; y++)
                for (int x = 0; x < tw; x++) {
                    const uint8_t *s = rgb + 3 * ((y0 + y) * (long)w + x0 + x);
                    const float *f = a + (y + PAD + 1) * st + (x + PAD + 1) * 64;
                    for (int k = 0; k < 3; k++)
                        for (int i = 0; i < 16; i++) {
                            float v = f[k * 16 + i] * 255.f + s[k] + .5f;
                            out[3 * (((long)(y0 + y) * 4 + i / 4) * w * 4 + (x0 + x) * 4 + i % 4) + k] = v < 0     ? 0
                                                                                                         : v > 255 ? 255
                                                                                                                   : (uint8_t)v;
                        }
                }
        }
    return 1;
}
