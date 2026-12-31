// 小按钮上的字太小，放大后笔画会糊：抹掉原字，用清晰字体按原来的位置、颜色和立体感重写
#include "sys.h"
#include "cpu.h"
#include "pak.h"
#include "img.h"
#include "../third_party/stb/stb_image.h"
u8 *hd_idx(int id, int *w, int *h);  // hdmake.c：按钮图的颜色编号
void hd_pal(int id, u8 pal[256][3]);
typedef struct {
    int id, two;  // two：只有“红、按下”两种状态，其余为“灰、红、按下”三种
    const char *s;
} Btn;
static const Btn B[] = { { 900600, 0, "读取进度" }, { 900604, 0, "存储进度" }, { 900609, 1, "选项" },
                         { 900612, 0, "重新开始" }, { 900617, 1, "返回游戏" }, { 900621, 1, "主界面" },
                         { 900625, 1, "删除进度" }, { 901500, 0, "确定" },     { 901510, 0, "取消" },
                         { 901600, 0, "菜单" },     { 902603, 1, "确定" },     { 902605, 1, "取消" },
                         { 504100, 0, "取消" },     { 504110, 0, "创建游戏" }, { 504120, 0, "加入游戏" },
                         { 504130, 0, "开始游戏" }, { 504140, 0, "退出游戏" }, { 504145, 0, "显示游戏" } };
// 原图里红色的字：红色像素 → 去掉零星小点
static u8 *red_text(int id, int *w, int *h) {
    u8 pal[256][3], *p = hd_idx(id, w, h);
    if (!p)
        return NULL;
    int W = *w, H = *h;
    hd_pal(2, pal);
    u8 *r = calloc(W * H, 1), *d = calloc(W * H, 1);
    for (int y = 3; y < H - 3; y++)
        for (int x = 4; x < W - 4; x++) {
            const u8 *c = pal[p[y * W + x]];
            r[y * W + x] = c[0] - c[1] > 38 && c[0] - c[2] > 38 && c[0] > 95;
        }
    for (int pass = 0; pass < 2; pass++) {  // 闭运算 3×3
        memcpy(d, r, W * H);
        for (int y = 1; y < H - 1; y++)
            for (int x = 1; x < W - 1; x++) {
                int s = 0;
                for (int k = 0; k < 9; k++)
                    s += d[(y + k / 3 - 1) * W + x + k % 3 - 1];
                r[y * W + x] = pass ? s == 9 : s > 0;
            }
    }
    int *st = malloc(sizeof(int) * W * H);
    memset(d, 0, W * H);
    for (int i = 0; i < W * H; i++) {
        if (!r[i] || d[i])
            continue;
        int n = 0, k = 0;
        st[n++] = i;
        d[i] = 1;
        while (k < n) {
            int q = st[k++], x = q % W, y = q / W;
            for (int v = -1; v <= 1; v++)
                for (int u = -1; u <= 1; u++)
                    if (x + u >= 0 && y + v >= 0 && x + u < W && y + v < H && r[(y + v) * W + x + u] && !d[(y + v) * W + x + u]) {
                        d[(y + v) * W + x + u] = 1;
                        st[n++] = (y + v) * W + x + u;
                    }
        }
        if (n < 4)
            while (n)
                r[st[--n]] = 0;
    }
    free(st);
    free(d);
    free(p);
    return r;
}
static const u8 *glyph(int code, int *N) {
    static u8 *z, *px;
    static int n, bad;
    if (!px && !bad) {
        long len;
        int w, h, c;
        z = pak_get("x/labels", &len);
        if (!z) {
            bad = 1;
            return NULL;
        }
        n = *(int *)z;
        *N = *(int *)(z + 4);
        px = stbi_load_from_memory(z + 8 + 2 * n, len - 8 - 2 * n, &w, &h, &c, 1);
    }
    if (!px)
        return NULL;
    *N = *(int *)(z + 4);
    for (int i = 0; i < n; i++)
        if (*(u16 *)(z + 8 + 2 * i) == code)
            return px + (long)i * *N * *N;
    return NULL;
}
void hd_button_init(void) {  // 在工作线程开始之前先把字形读进来
    int n;
    glyph(0, &n);
}
static float rnd(u32 *s) {  // 近似正态分布
    float t = 0;
    for (int i = 0; i < 12; i++) {
        *s = *s * 1664525u + 1013904223u;
        t += (*s >> 8) / 16777216.f;
    }
    return t - 6;
}
static float at(const float *a, int W, int H, int x, int y) {
    return x < 0 || y < 0 || x >= W || y >= H ? 0 : a[y * W + x];
}
void hd_button(int id, u8 *rgb, int W, int H, float k, float ox, float oy, const u8 *px, int pw, int ph) {
    const Btn *b = NULL;
    int st = 0;
    for (unsigned i = 0; i < sizeof B / sizeof B[0]; i++)
        if (id >= B[i].id && id < B[i].id + (B[i].two ? 2 : 3)) {
            b = &B[i];
            st = id - b->id;
        }
    if (!b)
        return;
    int grey = !b->two && !st, w, h, N, x0 = 9999, y0 = 9999, x1 = 0, y1 = 0, n = W * H;
    u8 *r = red_text(grey ? id + 1 : id, &w, &h);
    if (!r)
        return;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (r[y * w + x]) {
                x0 = x < x0 ? x : x0;
                x1 = x >= x1 ? x + 1 : x1;
                y0 = y < y0 ? y : y0;
                y1 = y >= y1 ? y + 1 : y1;
            }
    if (x1 <= x0 || !glyph(0x83dc, &N)) {
        free(r);
        return;
    }
    // 要抹掉的范围：字加粗一圈，再加上右下方的影子
    float *t = calloc(w * h, sizeof(float)), *f = malloc(sizeof(float) * n * 3), *hole = malloc(sizeof(float) * n);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            for (int s = 0; s < 3; s++)
                for (int v = -1; v <= 1; v++)
                    for (int u = -1; u <= 1; u++) {
                        int X = x - s + u, Y = y - s + v;
                        if (X >= 0 && Y >= 0 && X < w && Y < h && r[Y * w + X])
                            t[y * w + x] = 1;
                    }
    u8 *m = malloc(n), *bg = malloc(3 * n);
    memcpy(bg, rgb, 3 * n);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float X = im_clip(ox + (x + .5f) / k - .5f, 0, w - 1.001f), Y = im_clip(oy + (y + .5f) / k - .5f, 0, h - 1.001f);
            int i = (int)X, j = (int)Y;
            X -= i;
            Y -= j;
            float v = (at(t, w, h, i, j) * (1 - X) + at(t, w, h, i + 1, j) * X) * (1 - Y) +
                      (at(t, w, h, i, j + 1) * (1 - X) + at(t, w, h, i + 1, j + 1) * X) * Y;
            m[y * W + x] = v <= .25f;
            hole[y * W + x] = v > .25f;
        }
    // 用周围的颜色填平，再加一点与按钮底纹相似的颗粒
    im_fill(bg, m, W, H);
    for (int i = 0; i < 3 * n; i++)
        f[i] = bg[i];
    for (int it = 0; it < 160; it++)
        for (int y = 1; y < H - 1; y++)
            for (int x = 1; x < W - 1; x++)
                if (!m[y * W + x])
                    for (int c = 0; c < 3; c++)
                        f[3 * (y * W + x) + c] = (f[3 * (y * W + x - 1) + c] + f[3 * (y * W + x + 1) + c] +
                                                  f[3 * ((y - 1) * W + x) + c] + f[3 * ((y + 1) * W + x) + c]) *
                                                 .25f;
    float *n1 = malloc(sizeof(float) * n), *n2 = malloc(sizeof(float) * n), *M = calloc(n, sizeof(float));
    u32 seed = id;
    for (int i = 0; i < n; i++)
        n1[i] = rnd(&seed);
    for (int i = 0; i < n; i++)
        n2[i] = rnd(&seed);
    im_gauss(n1, W, H, 1, 1, 1);
    im_gauss(n2, W, H, 1, 6, .8f);
    im_gauss(hole, W, H, 1, 2, 2);
    for (int i = 0; i < n; i++)
        for (int c = 0; c < 3; c++)
            f[3 * i + c] += (n1[i] * 9 + n2[i] * 14) * hole[i];
    // 新的字
    int code[8], len = 0;
    for (const u8 *s = (const u8 *)b->s; *s && len < 8; s += 3)
        code[len++] = (s[0] & 15) << 12 | (s[1] & 63) << 6 | (s[2] & 63);
    float fh = y1 - y0 + .6f, cw, wd = x1 - x0;
    if (len > 2)
        cw = wd / len < fh * 1.32f ? wd / len : fh * 1.32f;
    else {
        float q = fh * (b->id == 900609 ? 1.28f : 1.02f);
        cw = wd / 2 * .98f < q ? wd / 2 * .98f : q;
    }
    float pit = (wd - cw) / (len - 1);
    int gw = (int)lrintf(cw * k), gh = (int)lrintf(fh * k);
    float *ga = malloc(sizeof(float) * gw * gh), *gb = malloc(sizeof(float) * N * N);
    for (int j = 0; j < len; j++) {
        const u8 *g = glyph(code[j], &N);
        int X = (int)lrintf((x0 + pit * j - ox) * k), Y = (int)lrintf((y0 - .3f - oy) * k);
        if (!g)
            continue;
        for (int i = 0; i < N * N; i++)
            gb[i] = g[i] / 255.f;
        im_area(gb, N, N, 1, ga, gw, gh);
        X = X > W - gw ? W - gw : X;
        Y = Y > H - gh ? H - gh : Y;
        X = X < 0 ? 0 : X;
        Y = Y < 0 ? 0 : Y;
        for (int y = 0; y < gh && Y + y < H; y++)
            for (int x = 0; x < gw && X + x < W; x++)
                if (ga[y * gw + x] > M[(Y + y) * W + X + x])
                    M[(Y + y) * W + X + x] = ga[y * gw + x];
    }
    float u = k / 4, *sh = malloc(sizeof(float) * n), *dl = malloc(sizeof(float) * n);
    im_gauss(M, W, H, 1, .55f * u, .55f * u);
    for (int i = 0; i < n; i++)
        M[i] = im_clip(M[i] * 1.25f, 0, 1);
    int s1 = (int)lrintf(1.6f * u), s2 = (int)lrintf(2.2f * u), s3 = (int)lrintf(3 * u);
    s1 = s1 < 1 ? 1 : s1;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float d = 0;
            sh[y * W + x] = at(M, W, H, x - s3, y - s3);
            for (int v = -1; v <= 1; v++)
                for (int q = -1; q <= 1; q++)
                    d = at(M, W, H, x + q, y + v) > d ? at(M, W, H, x + q, y + v) : d;
            dl[y * W + x] = d;
        }
    im_gauss(sh, W, H, 1, 1.5f * u, 1.5f * u);
    im_gauss(dl, W, H, 1, .9f * u, .9f * u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int i = y * W + x;
            float *o = f + 3 * i, a = M[i];
            if (grey) {
                static const float C[3] = { 40, 35, 30 }, L[3] = { 92, 86, 76 };
                float li = im_clip(at(M, W, H, x - s2, y - s2) - a, 0, 1), da = im_clip(a - at(M, W, H, x - s2, y - s2), 0, 1);
                for (int c = 0; c < 3; c++)
                    o[c] = ((o[c] + li * L[c]) * (1 - a * .8f) + a * .8f * C[c]) * (1 - da * .6f);
            } else {
                static const float C[3] = { 14, 6, 5 }, A[3] = { 238, 46, 24 }, Z[3] = { 158, 12, 8 }, L[3] = { 60, 62, 44 };
                float e = im_clip(dl[i] * 1.3f, 0, 1) * .88f, g = im_clip((y / k + oy - y0) / fh, 0, 1),
                      dk = id == b->id + (b->two ? 1 : 2) ? .86f : 1, hi = im_clip(a - at(M, W, H, x - s1, y - s1), 0, 1),
                      lo = im_clip(a - at(M, W, H, x + s1, y + s1), 0, 1);
                for (int c = 0; c < 3; c++) {
                    float v = o[c] * (1 - .85f * sh[i]);
                    v = v * (1 - e) + e * C[c];
                    v = v * (1 - a) + (A[c] * (1 - g) + Z[c] * g) * dk * a;
                    o[c] = (v + hi * L[c]) * (1 - lo * .42f);
                }
            }
            for (int c = 0; c < 3; c++)
                rgb[3 * i + c] = (u8)im_clip(o[c], 0, 255);
        }
    free(r);
    free(t);
    free(f);
    free(hole);
    free(m);
    free(bg);
    free(n1);
    free(n2);
    free(M);
    free(ga);
    free(gb);
    free(sh);
    free(dl);
}
