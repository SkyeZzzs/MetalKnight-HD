#include "img.h"
#include "sys.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "../third_party/stb/stb_image_write.h"
float im_clip(float v, float a, float b) {
    return v < a ? a : v > b ? b : v;
}
static int refl(int x, int n) {
    if (n == 1)
        return 0;
    while (x < 0 || x >= n)
        x = x < 0 ? -x : 2 * n - 2 - x;
    return x;
}
static int kernel(float s, float *k) {
    int n = (int)lrintf(s * 8 + 1) | 1, r = n / 2;
    float t = 0;
    for (int i = 0; i < n; i++)
        t += k[i] = expf(-(i - r) * (i - r) / (2 * s * s));
    for (int i = 0; i < n; i++)
        k[i] /= t;
    return r;
}
void im_gauss(float *a, int w, int h, int c, float sx, float sy) {
    float k[260];
    int r = kernel(sx, k), m = w > h ? w : h;
    float *t = malloc(sizeof(float) * c * (m > w * c ? m : w * c + 1));
    for (int y = 0; y < h; y++) {
        float *p = a + (long)y * w * c;
        memcpy(t, p, sizeof(float) * w * c);
        for (int x = 0; x < w; x++)
            for (int i = 0; i < c; i++) {
                float v = 0;
                if (x >= r && x + r < w)
                    for (int j = -r; j <= r; j++)
                        v += k[j + r] * t[(x + j) * c + i];
                else
                    for (int j = -r; j <= r; j++)
                        v += k[j + r] * t[refl(x + j, w) * c + i];
                p[x * c + i] = v;
            }
    }
    r = kernel(sy, k);
    long st = (long)w * c;
    float *b = malloc(sizeof(float) * st * h);
    memcpy(b, a, sizeof(float) * st * h);
    for (int y = 0; y < h; y++) {
        float *p = a + y * st;
        memset(p, 0, sizeof(float) * st);
        for (int j = -r; j <= r; j++) {
            const float *q = b + refl(y + j, h) * st;
            float g = k[j + r];
            for (long x = 0; x < st; x++)
                p[x] += g * q[x];
        }
    }
    free(b);
    free(t);
}
static void cub(float t, float *w) {
    const float A = -.75f;
    float u = t + 1, v = 1 - t;
    w[0] = ((A * u - 5 * A) * u + 8 * A) * u - 4 * A;
    w[1] = ((A + 2) * t - (A + 3)) * t * t + 1;
    w[2] = ((A + 2) * v - (A + 3)) * v * v + 1;
    w[3] = 1 - w[0] - w[1] - w[2];
}
static int cl(int x, int n) {
    return x < 0 ? 0 : x >= n ? n - 1 : x;
}
void im_cubic4(const float *a, int w, int h, float *o) {
    int W = w * 4, H = h * 4;
    float *t = malloc(sizeof(float) * W * h), k[4][4];
    for (int i = 0; i < 4; i++) {
        float f = (i + .5f) / 4 - .5f;
        cub(f < 0 ? f + 1 : f, k[i]);
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < W; x++) {
            int s = x / 4 - (x % 4 < 2) - 1;
            const float *p = a + y * w, *q = k[x % 4];
            t[y * W + x] = p[cl(s, w)] * q[0] + p[cl(s + 1, w)] * q[1] + p[cl(s + 2, w)] * q[2] + p[cl(s + 3, w)] * q[3];
        }
    for (int y = 0; y < H; y++) {
        int s = y / 4 - (y % 4 < 2) - 1;
        const float *p0 = t + cl(s, h) * W, *p1 = t + cl(s + 1, h) * W, *p2 = t + cl(s + 2, h) * W, *p3 = t + cl(s + 3, h) * W,
                    *q = k[y % 4];
        for (int x = 0; x < W; x++)
            o[y * W + x] = p0[x] * q[0] + p1[x] * q[1] + p2[x] * q[2] + p3[x] * q[3];
    }
    free(t);
}
void im_linear(const float *a, int w, int h, float *o, int W, int H) {
    for (int y = 0; y < H; y++) {
        float fy = (y + .5f) * h / H - .5f;
        int y0 = (int)floorf(fy);
        fy -= y0;
        const float *p = a + cl(y0, h) * w, *q = a + cl(y0 + 1, h) * w;
        for (int x = 0; x < W; x++) {
            float fx = (x + .5f) * w / W - .5f;
            int x0 = (int)floorf(fx);
            fx -= x0;
            int i = cl(x0, w), j = cl(x0 + 1, w);
            o[y * W + x] = (p[i] * (1 - fx) + p[j] * fx) * (1 - fy) + (q[i] * (1 - fx) + q[j] * fx) * fy;
        }
    }
}
void im_area(const float *a, int w, int h, int c, float *o, int W, int H) {
    float *t = calloc((long)W * h * c, sizeof(float));
    for (int pass = 0; pass < 2; pass++) {
        int n = pass ? h : w, N = pass ? H : W;
        double r = (double)n / N;
        for (int d = 0; d < N; d++) {
            double s0 = d * r, s1 = (d + 1) * r;
            for (int s = (int)s0; s < n && s < s1 - 1e-6; s++) {
                float g = (float)(((s + 1 < s1 ? s + 1 : s1) - (s > s0 ? s : s0)) / r);
                if (!pass)
                    for (int y = 0; y < h; y++)
                        for (int i = 0; i < c; i++)
                            t[((long)y * W + d) * c + i] += g * a[((long)y * w + s) * c + i];
                else {
                    float *q = o + (long)d * W * c, *p = t + (long)s * W * c;
                    if (s == (int)s0)
                        memset(q, 0, sizeof(float) * W * c);
                    for (int i = 0; i < W * c; i++)
                        q[i] += g * p[i];
                }
            }
        }
    }
    free(t);
}
void im_fill(u8 *rgb, const u8 *m, int w, int h) {
    int n = w * h, cnt = 0;
    double av[3] = { 0 };
    for (int i = 0; i < n; i++)
        if (m[i]) {
            cnt++;
            for (int k = 0; k < 3; k++)
                av[k] += rgb[3 * i + k];
        }
    if (cnt == n)
        return;
    if (!cnt) {
        memset(rgb, 96, 3 * n);
        return;
    }
    // 每个透明像素最近的实色像素：来回各扫一遍，传播位移
    short(*v)[2] = malloc(sizeof(short[2]) * n);
    for (int i = 0; i < n; i++)
        v[i][0] = v[i][1] = m[i] ? 0 : 9999;
#define TRY(X, Y, dx, dy)                                                                                                        \
    if ((X) >= 0 && (Y) >= 0 && (X) < w && (Y) < h) {                                                                            \
        short *q = v[(Y) * w + (X)];                                                                                             \
        int a = q[0] + (dx), b = q[1] + (dy);                                                                                    \
        if (q[0] != 9999 && (p[0] == 9999 || a * a + b * b < p[0] * p[0] + p[1] * p[1]))                                         \
            p[0] = a, p[1] = b;                                                                                                  \
    }
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                short *p = v[y * w + x];
                TRY(x - 1, y, -1, 0) TRY(x, y - 1, 0, -1) TRY(x - 1, y - 1, -1, -1) TRY(x + 1, y - 1, 1, -1)
            }
            for (int x = w - 1; x >= 0; x--) {
                short *p = v[y * w + x];
                TRY(x + 1, y, 1, 0)
            }
        }
        for (int y = h - 1; y >= 0; y--) {
            for (int x = w - 1; x >= 0; x--) {
                short *p = v[y * w + x];
                TRY(x + 1, y, 1, 0) TRY(x, y + 1, 0, 1) TRY(x + 1, y + 1, 1, 1) TRY(x - 1, y + 1, -1, 1)
            }
            for (int x = 0; x < w; x++) {
                short *p = v[y * w + x];
                TRY(x - 1, y, -1, 0)
            }
        }
    }
    float *f = malloc(sizeof(float) * 3 * n), *g = malloc(sizeof(float) * 3 * n);
    for (int i = 0; i < n; i++) {
        int s = i + v[i][1] * w + v[i][0];
        for (int k = 0; k < 3; k++)
            g[3 * i + k] = f[3 * i + k] = rgb[3 * s + k];
    }
    im_gauss(g, w, h, 3, 1.5f, 1.5f);
    for (int i = 0; i < n; i++)
        if (!m[i]) {
            float d = sqrtf(v[i][0] * v[i][0] + v[i][1] * v[i][1]), a = im_clip((d - 1) / 6, 0, 1) * .5f;
            for (int k = 0; k < 3; k++)
                rgb[3 * i + k] = (u8)im_clip((d > 1.5f ? g : f)[3 * i + k] * (1 - a) + (float)(av[k] / cnt) * a, 0, 255);
        }
    free(f);
    free(g);
    free(v);
}
typedef struct {
    u8 *d;
    u32 n, cap;
} Buf;
static void put(void *u, void *d, int n) {
    Buf *b = u;
    if (b->n + n > b->cap)
        b->d = realloc(b->d, b->cap = (b->n + n) * 2 + 4096);
    memcpy(b->d + b->n, d, n);
    b->n += n;
}
u8 *im_jpeg(const u8 *rgb, int w, int h, int quality, u32 *n) {
    Buf b = { 0 };
    stbi_write_jpg_to_func(put, &b, w, h, 3, rgb, quality);
    *n = b.n;
    return b.d;
}
u8 *im_png2(const u8 *la, int w, int h, u32 *n) {
    int k = 0;
    u8 *d = stbi_write_png_to_mem(la, w * 2, w, h, 2, &k);
    *n = k;
    return d;
}
