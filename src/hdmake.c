// 每张图的步骤：解码 → 去掉点阵影子和黑边 → 透明处补色 → 拼成大图放大 → 裁开 → 平滑的透明边、阵营色遮罩 → JPEG + PNG
#include "hdmake.h"
#include "sys.h"
#include "host.h"
#include "gfx.h"
#include "os.h"
#include "pak.h"
#include "img.h"
#include "up.h"
#include "sdlmin.h"
Make mk;
enum { SHEET = 560, EDGE = 4, TQ = 48, TN = 12 };  // 拼图边长、图间留边；地面图块连同四周 8 像素 = 48，每张拼 12×12 块
// ---------- 游戏资源：直接读 dll 文件 ----------
typedef struct {
    int id;
    const u8 *d;
    u32 n;
} Res;
static Res *res;
static int nres, cres;
static u8 *files[16];
static int nfiles;
static u8 *load(const char *n, long *len) {
    u8 *d = fs_read(n, len);
    if (d && nfiles < 16)
        files[nfiles++] = d;
    return d;
}
static u32 rva(const u8 *d, u32 v) {
    u32 pe = *(u32 *)(d + 0x3c), o = pe + 24 + *(u16 *)(d + pe + 20);
    for (int i = 0; i < *(u16 *)(d + pe + 6); i++, o += 40)
        if (v >= *(u32 *)(d + o + 12) && v < *(u32 *)(d + o + 12) + *(u32 *)(d + o + 16))
            return *(u32 *)(d + o + 20) + v - *(u32 *)(d + o + 12);
    return 0;
}
static int res_load(const char *name, int base) {
    long len;
    u8 *d = load(name, &len);
    if (!d || len < 1024)
        return 0;
    u32 pe = *(u32 *)(d + 0x3c), b = rva(d, *(u32 *)(d + pe + 24 + 112));
    if (!b)
        return 0;
    for (int t = 0; t < *(u16 *)(d + b + 12) + *(u16 *)(d + b + 14); t++) {
        u32 v = *(u32 *)(d + b + 20 + 8 * t), e = b + (v & 0x7fffffff);
        if (!(v >> 31))
            continue;
        for (int i = 0; i < *(u16 *)(d + e + 12) + *(u16 *)(d + e + 14); i++) {
            u32 id = *(u32 *)(d + e + 16 + 8 * i), w = *(u32 *)(d + e + 20 + 8 * i), q;
            if (id >> 31 || !(w >> 31) || (q = *(u32 *)(d + b + (w & 0x7fffffff) + 20)) >> 31)
                continue;
            u32 o = rva(d, *(u32 *)(d + b + q)), n = *(u32 *)(d + b + q + 4);
            if (!o || o + n > (u32)len)
                continue;
            if (nres == cres)
                res = realloc(res, (cres = cres ? cres * 2 : 4096) * sizeof(Res));
            res[nres++] = (Res){ base + (int)id, d + o, n };
        }
    }
    return 1;
}
static int by_id(const void *a, const void *b) {
    return ((const Res *)a)->id - ((const Res *)b)->id;
}
static const Res *get(int id) {
    int lo = 0, hi = nres - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (res[m].id == id)
            return &res[m];
        if (res[m].id < id)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return NULL;
}
static void palette(int id, u8 p[256][3]) {
    const Res *r = get(id);
    if (!r || r->n < 1024)
        r = get(2);
    for (int i = 0; i < 256; i++)
        for (int k = 0; k < 3; k++)
            p[i][k] = r->d[4 * i + 2 - k];
}
// 图片 → 颜色编号 + 不透明遮罩。返回 0 = 不是图片，1 = 整块图，2 = 带透明的精灵
static int decode(int id, int *W, int *H, u8 **px, u8 **mask) {
    const Res *r = get(id);
    if (!r || r->n < 10)
        return 0;
    const u8 *b = r->d;
    int w = *(u16 *)b, h = *(u16 *)(b + 2), n = w * h, zero = 0;
    if (!w || !h || w > 2048 || h > 2048)
        return 0;
    if (r->n != 6u + n && (r->n < 10u + 4 * h || *(u32 *)(b + 6) != 6u + 4 * h))
        return 0;
    u8 *p = calloc(n, 1), *m = calloc(n, 1);
    *W = w;
    *H = h;
    *px = p;
    *mask = m;
    if (r->n == 6u + n && *(u32 *)(b + 6) != 6u + 4 * h) {
        memcpy(p, b + 6, n);
        for (int i = 0; i < n; i++)
            zero += !p[i];
        int key = zero > .003 * n && zero < n && !(id >= 902500 && id <= 902502);
        for (int i = 0; i < n; i++)
            m[i] = !key || p[i];
        return 1;
    }
    for (int y = 0; y < h; y++) {
        u32 q = *(u32 *)(b + 6 + 4 * y);
        int x = 0;
        while (x < w && q + 2 <= r->n) {
            x += *(u16 *)(b + q);
            q += 2;
            if (x >= w || q + 2 > r->n)
                break;
            int c = *(u16 *)(b + q);
            q += 2;
            for (int i = 0; i < c && x + i < w && q + i < r->n; i++) {
                p[y * w + x + i] = b[q + i];
                m[y * w + x + i] = 1;
            }
            q += c;
            x += c;
        }
    }
    return 2;
}
// 界面图片各有自己的调色板（对应关系从游戏代码读出）
static int home_pal(int i) {
    static const int T[] = { 900121, 900122, 900123, 900124, 900125, 900127, 900127 };
    if (i == 361)
        return 900112;
    if (i == 362)
        return 900113;
    if (i >= 505800 && i <= 505811)
        return 505812;
    if (i >= 505000 && i <= 505008)
        return 900121 + (i - 505000 < 7 ? i - 505000 : 7);
    if (i >= 505100 && i <= 505700)
        return T[i / 100 - 5051];
    if (i >= 902500 && i <= 902502)
        return 900113 + i - 902500;
    if (i >= 902510 && i <= 902512)
        return 900113 + i - 902510;
    if (i == 902600)
        return 900130;
    if (i == 503402)
        return 900110;
    if (i == 503403)
        return 900111;
    if (i >= 503000 && i <= 503404)
        return 900112;
    if (i >= 602500 && i <= 602612)
        return 900021;
    if ((i >= 480 && i <= 484) || (i >= 600 && i <= 624))
        return 900023;  // 草地地图的树木与残骸
    if (i >= 650 && i <= 673)
        return 900022;  // 雪地地图的树木
    return 2;
}
u8 *hd_idx(int id, int *w, int *h) {
    u8 *p = NULL, *m = NULL;
    if (!decode(id, w, h, &p, &m))
        return NULL;
    free(m);
    return p;
}
void hd_pal(int id, u8 pal[256][3]) {
    palette(id, pal);
}
static int skip(int i) {  // 不用放大的图：机甲部件（改用三维模型）、战争迷雾等
    if (labels_card(i, 0))
        return 1;  // 中英文都重绘的题卡无需生成本地缓存，中文胜负动画仍要保留。
    static const int R[][2] = { { 550, 550 },     { 566, 581 },     { 8000, 10515 },  { 20200, 20200 },   { 22200, 22200 },
                                { 24300, 24300 }, { 24800, 24800 }, { 27219, 27219 }, { 103000, 107016 }, { 122574, 122575 } };
    for (unsigned k = 0; k < sizeof R / sizeof R[0]; k++)
        if (i >= R[k][0] && i <= R[k][1])
            return 1;
    return 0;
}
// 去掉黑色棋盘点阵影子，再去掉亮边外侧的一圈黑点（原图抗锯齿留下的黑边）
static void undither(const u8 *p, u8 *m, int w, int h, u8 pal[256][3]) {
    int W = w + 2, n = W * (h + 2);
    u8 *q = calloc(n * 3, 1), *dk = q + n, *pd = dk + n;
    float *L = calloc(n, sizeof(float));
#define AT(a, x, y) a[((y) + 1) * W + (x) + 1]
#define AROUND(a) (AT(a, x, y - 1) + AT(a, x, y + 1) + AT(a, x - 1, y) + AT(a, x + 1, y))
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const u8 *c = pal[p[y * w + x]];
            AT(q, x, y) = m[y * w + x];
            AT(dk, x, y) = m[y * w + x] && c[0] + c[1] + c[2] < 60;
        }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            AT(pd, x, y) = AT(dk, x, y) && AROUND(q) <= 1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int d = AT(pd, x - 1, y - 1) + AT(pd, x + 1, y - 1) + AT(pd, x - 1, y + 1) + AT(pd, x + 1, y + 1);
            if (AT(dk, x, y) && (AROUND(q) <= 1 || (AROUND(q) <= 2 && d >= 2)))
                m[y * w + x] = 0;
        }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const u8 *c = pal[p[y * w + x]];
            AT(q, x, y) = m[y * w + x];
            AT(L, x, y) = m[y * w + x] ? c[0] * .3f + c[1] * .59f + c[2] * .11f : 0;
        }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float hi = 0, l = AT(L, x, y);
            if (!m[y * w + x] || AROUND(q) >= 4 || l >= 30)
                continue;
            for (int v = -1; v <= 1; v++)
                for (int u = -1; u <= 1; u++)
                    if (AT(L, x + u, y + v) > hi)
                        hi = AT(L, x + u, y + v);
            if (hi > l * 3 + 38)
                m[y * w + x] = 0;
        }
    free(q);
    free(L);
}
// ---------- 写入 ----------
static SDL_mutex *mx;
static void store(const char *name, float k, float ox, float oy, int pal, int team, const u8 *rgb, const u8 *la, int w, int h,
                  int quality) {
    u32 hd[6], nj, np = 0;
    u8 *j = im_jpeg(rgb, w, h, quality, &nj), *z = la ? im_png2(la, w, h, &np) : NULL, *a = malloc(24 + nj);
    float f[3] = { k, ox, oy };
    memcpy(hd, f, 12);
    hd[3] = nj;
    hd[4] = pal;
    hd[5] = team;
    memcpy(a, hd, 24);
    memcpy(a + 24, j, nj);
    SDL_LockMutex(mx);
    pak_add(name, a, 24 + nj, z, np);
    mk.pictures++;
    SDL_UnlockMutex(mx);
    free(a);
    free(j);
    free(z);
}
void hd_store(const char *name, float k, float ox, float oy, int pal, const u8 *rgb, const u8 *la, int w, int h) {
    store(name, k, ox, oy, pal, 0, rgb, la, w, h, 93);
}
int hd_box(int id, float *cx, float *cy) {
    int w, h, x0 = 9999, y0 = 9999, x1 = -1, y1 = -1;
    u8 *p, *m;
    if (!decode(id, &w, &h, &p, &m))
        return 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (m[y * w + x]) {
                x0 = x < x0 ? x : x0;
                x1 = x > x1 ? x : x1;
                y0 = y < y0 ? y : y0;
                y1 = y > y1 ? y : y1;
            }
    free(p);
    free(m);
    *cx = (x0 + x1 + 1) * .5f;
    *cy = (y0 + y1 + 1) * .5f;
    return x1 >= 0;
}
static int line_art(int i) {
    return (i >= 601700 && i <= 601749) || (i >= 602000 && i <= 602280 && i % 10 == 6) || (i >= 602500 && i <= 602610);
}
// 硬边遮罩 → 4 倍大小的平滑遮罩（0..1）
static float *smooth(const u8 *m, int w, int h, int edge, float s, float lo, float div) {
    int W = w + 4, H = h + 4;
    float *a = calloc(W * H, sizeof(float)), *b = malloc(sizeof(float) * W * H * 16), *o = malloc(sizeof(float) * w * h * 16);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int X = x - 2, Y = y - 2, in = X >= 0 && Y >= 0 && X < w && Y < h;
            X = X < 0 ? 0 : X >= w ? w - 1 : X;
            Y = Y < 0 ? 0 : Y >= h ? h - 1 : Y;
            a[y * W + x] = in || edge ? m[Y * w + X] : 0;
        }
    im_gauss(a, W, H, 1, s, s);
    im_cubic4(a, W, H, b);
    for (int y = 0; y < h * 4; y++)
        for (int x = 0; x < w * 4; x++)
            o[y * w * 4 + x] = im_clip((b[(y + 8) * W * 4 + x + 8] - lo) / div, 0, 1);
    free(a);
    free(b);
    return o;
}
void hd_button_init(void);  // relabel.c
void hd_button(int id, u8 *rgb, int w, int h, float k, float ox, float oy, const u8 *px, int pw, int ph);
static void flag_pole(u8 *rgb, u8 *la, int w, int h);
// big：放大 4 倍后的画面（含这张图），st：每行字节数
static void finish(int id, const u8 *big, long st) {
    int w, h, kind;
    u8 *p, *m, pal[256][3];
    char name[32];
    if (!(kind = decode(id, &w, &h, &p, &m)))
        return;
    palette(home_pal(id), pal);
    if (kind == 2)
        undither(p, m, w, h, pal);
    int x0 = w, y0 = h, x1 = 0, y1 = 0, full = 1, team = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (m[y * w + x]) {
                x0 = x < x0 ? x : x0;
                x1 = x >= x1 ? x + 1 : x1;
                y0 = y < y0 ? y : y0;
                y1 = y >= y1 ? y + 1 : y1;
            }
    x0 = x0 > 0 ? x0 - 1 : 0;
    y0 = y0 > 0 ? y0 - 1 : 0;
    x1 = x1 < w ? x1 + 1 : w;
    y1 = y1 < h ? y1 + 1 : h;
    int cw = x1 - x0, ch = y1 - y0, W = cw * 4, H = ch * 4, K = w < 400 && h < 400 ? 4 : 3;
    u8 *cm = malloc(cw * ch), *rgb = malloc(3l * W * H), *la = NULL;
    float *tm = calloc(cw * ch, sizeof(float)), *A = NULL, *T = NULL;
    for (int y = 0; y < ch; y++)
        for (int x = 0; x < cw; x++) {
            int i = (y + y0) * w + x + x0;
            cm[y * cw + x] = m[i];
            full &= m[i];
            if (id >= 100000 && id < 200000 && m[i] && p[i] >= 128 && p[i] <= 135)
                tm[y * cw + x] = team = 1;
        }
    for (int y = 0; y < H; y++)
        memcpy(rgb + 3l * y * W, big + (y0 * 4 + y) * st + x0 * 12, 3 * W);
    if (!full)
        A = line_art(id) ? smooth(cm, cw, ch, 1, .62f, .17f, .26f) : smooth(cm, cw, ch, 1, .62f, .36f, .28f);
    if (team) {
        T = malloc(sizeof(float) * W * H);
        im_gauss(tm, cw, ch, 1, .5f, .5f);
        im_linear(tm, cw, ch, T, W, H);
    }
    if (K != 4) {
        int w2 = (W * K + 2) / 4, h2 = (H * K + 2) / 4;
        u8 *small = malloc(3l * w2 * h2);
        float *a = malloc(sizeof(float) * W * H), *b = malloc(sizeof(float) * w2 * h2);
        for (int c = 0; c < 3; c++) {  // 逐个颜色通道缩小，省内存
            for (long i = 0; i < (long)W * H; i++)
                a[i] = rgb[3 * i + c];
            im_area(a, W, H, 1, b, w2, h2);
            for (long i = 0; i < (long)w2 * h2; i++)
                small[3 * i + c] = (u8)(im_clip(b[i], 0, 255) + .5f);
        }
        free(rgb);
        rgb = small;
        free(a);
        free(b);
        for (int t = 0; t < 2; t++) {
            float **q = t ? &T : &A, *n;
            if (!*q)
                continue;
            n = malloc(sizeof(float) * w2 * h2);
            im_area(*q, W, H, 1, n, w2, h2);
            free(*q);
            *q = n;
        }
        W = w2;
        H = h2;
    }
    if (A || T) {
        la = malloc(2l * W * H);
        for (int i = 0; i < W * H; i++) {
            la[2 * i] = A ? (u8)(A[i] * 255) : 255;
            la[2 * i + 1] = T ? (u8)(im_clip(T[i], 0, 1) * 255) : 0;
        }
    }
    if ((id >= 26800 && id < 26850) || (id >= 28200 && id < 28230))
        flag_pole(rgb, la, W, H);
    hd_button(id, rgb, W, H, K, x0, y0, p, w, h);
    snprintf(name, sizeof name, "s/%d", id);
    store(name, K, x0, y0, home_pal(id), team, rgb, la, W, H, 93);
    free(p);
    free(m);
    free(cm);
    free(rgb);
    free(la);
    free(tm);
    free(A);
    free(T);
}
// 旗帜：原图旗杆是一串点，放大后成了花纹；重画成光滑的金属旗杆，旗面不动
static void flag_pole(u8 *j, u8 *la, int W, int H) {
    enum { w = 8 };
    if (!la || W < w + 2)
        return;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < w; x++) {
            float t = (x + .5f) / w, q = 1 - (2 * t - 1) * (2 * t - 1), e = (t - .34f) / .17f;
            float s = im_clip(sqrtf(q > 0 ? q : 0) * .55f + expf(-e * e) * .55f, 0, 1), g = 1 - .18f * y / H;
            u8 *o = j + 3 * (y * W + x);
            o[0] = (u8)((38 + s * 180) * g);
            o[1] = (u8)((41 + s * 182) * g);
            o[2] = (u8)((48 + s * 184) * g);
            la[2 * (y * W + x)] = x ? 255 : 150;
            la[2 * (y * W + x) + 1] = 0;
        }
    float c = w * .5f, r = w * .62f;  // 顶端小铜球
    for (int y = 0; y <= (int)(2 * r) && y < H; y++)
        for (int x = 0; x <= w; x++)
            if (hypotf(x + .5f - c, y + .5f - c) < r) {
                float g = im_clip(1 - hypotf(x + .5f - c * .75f, y + .5f - c * .7f) / r, 0, 1);
                u8 *o = j + 3 * (y * W + x);
                o[0] = (u8)(150 + g * 105);
                o[1] = (u8)(112 + g * 118);
                o[2] = (u8)(40 + g * 120);
            }
}
// 点阵图（棋盘格透明、影子）→ 真正的半透明高清图
static void dither_pics(void) {
    for (int n = 0; n < 4 + 33 + 32; n++) {
        static const int G[4] = { 380, 381, 13143, 13144 };
        int grid = n < 4, id = grid     ? G[n]
                               : n == 4 ? 28459
                               : n < 37 ? 28600 + n - 5
                                        : 13270 + (n - 37) / 2 * 10 + 1 + (n - 37) % 2;
        float a = grid ? .4f : n < 37 ? 1 : .6f;
        int w, h, W, H, cnt = 0;
        u8 *p, *m, pal[256][3];
        double c[3] = { 0 };
        char name[32];
        snprintf(name, sizeof name, "s/%d", id);
        if (pak_ready(name) || !decode(id, &w, &h, &p, &m))
            continue;
        palette(2, pal);
        W = w * 4;
        H = h * 4;
        u8 *m2 = calloc(w * h, 1);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float f = 0;
                for (int v = -1; v <= 1; v++)
                    for (int u = -1; u <= 1; u++)
                        if (x + u >= 0 && y + v >= 0 && x + u < w && y + v < h && m[(y + v) * w + x + u])
                            f += (u ? 1 : 2) * (v ? 1 : 2) / 16.f;
                m2[y * w + x] = f > .22f;
                if (m[y * w + x]) {
                    cnt++;
                    for (int k = 0; k < 3; k++)
                        c[k] += pal[p[y * w + x]][k];
                }
            }
        float *s = smooth(m2, w, h, 0, .8f, .34f, .32f);
        u8 *rgb = malloc(3 * W * H), *la = calloc(W * H, 2);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                int i = y * W + x, rim = y < 3 || x < 3 || y >= H - 3 || x >= W - 3;
                for (int k = 0; k < 3; k++)
                    rgb[3 * i + k] = (u8)im_clip((float)(c[k] / (cnt ? cnt : 1)) * (grid ? 1.25f : 1), 0, 255);
                la[2 * i] = (u8)((grid ? rim ? .8f : a : s[i] * a) * 255);  // 占地格：淡色底 + 亮边框
            }
        store(name, 4, 0, 0, -1, 0, rgb, la, W, H, 92);
        free(p);
        free(m);
        free(m2);
        free(s);
        free(rgb);
        free(la);
    }
}
// ---------- 地面 ----------
static const char *SET[4] = { "soil", "grass", "sand", "snow" };
static const int SPAL[4] = { 900021, 900023, 900020, 900022 };
typedef struct {
    u8 *lib;
    u32 *off;
    int n;
    u8 pal[256][3];
    u8 *ctx;      // 每个图块连同它在真实地图里的邻居（四周 8 像素），48×48 颜色编号
    float *cost;  // 目前选中的位置有多平顺
    u8 *atlas;    // 每行 128 块，每块 64×64
    int left;     // 还剩几张大图没处理
} Soil;
static Soil so[4];
static const u8 *tile(const Soil *s, int i) {
    return s->lib + s->off[i < 0 ? 0 : i >= s->n ? s->n - 1 : i] + 8;
}
static void edge_cost(const Soil *s, const int *m, int w, int h, int vert, float *rd) {  // 相邻图块接缝处的颜色差
    int n = vert ? h : w, l = vert ? w : h, L = n * 32;
    float *a = malloc(sizeof(float) * 3 * (L + 7) * 2);
    memset(rd, 0, sizeof(float) * (l + 1) * n);
    for (int e = 1; e < l; e++) {
        for (int side = 0; side < 2; side++)
            for (int i = 0; i < L; i++) {
                int c = i / 32, r = e - 1 + side;
                const u8 *t = tile(s, vert ? m[c * w + r] : m[r * w + c]);
                int v = t[vert ? (i % 32) * 32 + (side ? 0 : 31) : (side ? 0 : 31) * 32 + i % 32];
                for (int k = 0; k < 3; k++)
                    a[(side * L + i) * 3 + k] = s->pal[v][k];
            }
        for (int c = 0; c < n; c++) {
            float d = 0;
            for (int i = c * 32; i < c * 32 + 32; i++)
                for (int k = 0; k < 3; k++) {
                    float q = 0;
                    for (int j = -3; j <= 3; j++) {
                        int x = i + j;
                        x = x < 0 ? -x : x >= L ? 2 * L - 2 - x : x;
                        q += a[(L + x) * 3 + k] - a[x * 3 + k];
                    }
                    d += fabsf(q) / 7;
                }
            rd[e * n + c] = d / 96;
        }
    }
    free(a);
}
static void soil_map(const char *file) {
    long len;
    char q[300];
    snprintf(q, sizeof q, "levs/%s", file);
    u8 *b = fs_read(q, &len);
    if (!b || len < 81298) {
        free(b);
        return;
    }
    int ty = *(int *)(b + 10), w = *(u16 *)(b + 0x16), h = *(u16 *)(b + 0x18);
    if (ty < 0 || ty > 3 || w < 2 || h < 2 || w > 512 || h > 512 || 81298l + w * h * 21l > len || !so[ty].n) {
        free(b);
        return;
    }
    Soil *s = &so[ty];
    int *m = malloc(sizeof(int) * w * h);
    for (int i = 0; i < w * h; i++)
        m[i] = *(u16 *)(b + 81298 + i * 21);
    free(b);
    float *rd = malloc(sizeof(float) * (h + 1) * w), *cd = malloc(sizeof(float) * (w + 1) * h);
    edge_cost(s, m, w, h, 0, rd);
    edge_cost(s, m, w, h, 1, cd);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int v = m[y * w + x];
            if (v >= s->n)
                continue;
            float c = rd[y * w + x] + rd[(y + 1) * w + x] + cd[x * h + y] + cd[(x + 1) * h + y];
            int bad = !x || !y || x == w - 1 || y == h - 1;
            if (!bad && s->cost[v] < 400 && c >= s->cost[v])
                continue;
            if (!bad) {  // 旁边是单色图块（悬崖外、水面以外的空白）也不合适
                const u8 *me = tile(s, v);
                int same = 0;
                for (int i = 0; i < 1024; i++)
                    same += me[i] == me[0];
                const u8 *c0 = s->pal[me[0]];
                int meflat = same > 993 && !(c0[0] > 150 && c0[1] > 150 && c0[2] > 150);
                for (int k = 0; k < 9 && !meflat && !bad; k++) {
                    const u8 *t = tile(s, m[(y + k / 3 - 1) * w + x + k % 3 - 1]), *c1 = s->pal[t[0]];
                    same = 0;
                    for (int i = 0; i < 1024; i++)
                        same += t[i] == t[0];
                    bad = same > 993 && !(c1[0] > 150 && c1[1] > 150 && c1[2] > 150);
                }
            }
            c += bad ? 400 : 0;
            if (c >= s->cost[v])
                continue;
            s->cost[v] = c;
            u8 *o = s->ctx + (long)v * TQ * TQ;
            for (int j = 0; j < TQ; j++)
                for (int i = 0; i < TQ; i++) {
                    int X = x * 32 + i - 8, Y = y * 32 + j - 8;
                    X = X < 0 ? -1 - X : X >= w * 32 ? w * 64 - 1 - X : X;
                    Y = Y < 0 ? -1 - Y : Y >= h * 32 ? h * 64 - 1 - Y : Y;
                    o[j * TQ + i] = tile(s, m[Y / 32 * w + X / 32])[Y % 32 * 32 + X % 32];
                }
        }
    free(m);
    free(rd);
    free(cd);
}
static int soil_prepare(void) {
    int any = 0;
    for (int t = 0; t < 4; t++) {
        char n[64];
        long len;
        Soil *s = &so[t];
        memset(s, 0, sizeof *s);
        snprintf(n, sizeof n, "t/%s", SET[t]);
        if (pak_ready(n))
            continue;
        snprintf(n, sizeof n, "blk%s.lib", SET[t]);
        s->lib = load(n, &len);
        if (!s->lib || len < 8)
            continue;
        s->n = *(int *)s->lib;
        s->off = (u32 *)(s->lib + 4);
        if (s->n < 1 || s->n > 20000 || 4 + 4l * s->n > len || s->off[s->n - 1] + 1032l > len) {
            s->n = 0;
            continue;
        }
        palette(SPAL[t], s->pal);
        s->ctx = malloc((long)s->n * TQ * TQ);
        s->cost = malloc(sizeof(float) * s->n);
        s->atlas = calloc((long)((s->n + 127) / 128) * 64 * 128 * 64 * 3, 1);
        for (int v = 0; v < s->n; v++) {  // 地图上没出现过的图块：四周用自己的镜像
            const u8 *b = tile(s, v);
            s->cost[v] = 1e9f;
            for (int j = 0; j < TQ; j++)
                for (int i = 0; i < TQ; i++) {
                    int X = i - 8, Y = j - 8;
                    X = X < 0 ? -1 - X : X > 31 ? 63 - X : X;
                    Y = Y < 0 ? -1 - Y : Y > 31 ? 63 - Y : Y;
                    s->ctx[((long)v * TQ + j) * TQ + i] = b[Y * 32 + X];
                }
        }
        s->left = (s->n + TN * TN - 1) / (TN * TN);
        any = 1;
    }
    if (any) {
        char dir[300];
        int n;
        char **L = fs_glob("levs/*.map", &n, dir);
        for (int i = 0; i < n; i++) {
            soil_map(L[i]);
            free(L[i]);
        }
        free(L);
    }
    return any;
}
static void soil_job(void *up, int t, int k) {
    Soil *s = &so[t];
    enum { S = TN * TQ };
    u8 *in = calloc(S * S, 3), *out = malloc(3l * S * S * 16);
    int n = s->n - k * TN * TN < TN * TN ? s->n - k * TN * TN : TN * TN, rows = (n + TN - 1) / TN * TQ;
    for (int j = 0; j < n; j++)
        for (int y = 0; y < TQ; y++)
            for (int x = 0; x < TQ; x++)
                memcpy(in + 3 * ((j / TN * TQ + y) * S + j % TN * TQ + x),
                       s->pal[s->ctx[((long)(k * TN * TN + j) * TQ + y) * TQ + x]], 3);
    if (!up_run(up, in, S, rows, out)) {
        free(in);
        free(out);
        return;
    }
    enum { Q = TQ * 2, N = Q * Q };
    float *ai = malloc(sizeof(float) * N * 3 * 4), *og = ai + 3 * N, *la = og + 3 * N, *lo = la + 3 * N;
    float *ea = malloc(sizeof(float) * N * 2), *eo = ea + N, c1[TQ * TQ], c4[TQ * TQ * 16];
    for (int j = 0; j < n; j++) {
        for (int y = 0; y < Q; y++)
            for (int x = 0; x < Q; x++)
                for (int c = 0; c < 3; c++) {
                    long p = 3 * ((j / TN * TQ * 4l + y * 2) * S * 4 + j % TN * TQ * 4 + x * 2) + c;
                    ai[3 * (y * Q + x) + c] = (out[p] + out[p + 3] + out[p + 12 * S] + out[p + 12 * S + 3]) * .25f;
                }
        for (int c = 0; c < 3; c++) {  // 原图放大 2 倍（三次插值：4 倍后取平均）
            for (int i = 0; i < TQ * TQ; i++)
                c1[i] = in[3 * ((j / TN * TQ + i / TQ) * S + j % TN * TQ + i % TQ) + c];
            im_cubic4(c1, TQ, TQ, c4);
            for (int y = 0; y < Q; y++)
                for (int x = 0; x < Q; x++) {
                    float *q = c4 + (y * 2 * TQ * 4 + x * 2);
                    og[3 * (y * Q + x) + c] = (q[0] + q[1] + q[TQ * 4] + q[TQ * 4 + 1]) * .25f;
                }
        }
        memcpy(la, ai, sizeof(float) * N * 3);
        memcpy(lo, og, sizeof(float) * N * 3);
        im_gauss(la, Q, Q, 3, 5, 5);
        im_gauss(lo, Q, Q, 3, 5, 5);
        for (int i = 0; i < 3 * N; i++) {
            ai[i] -= la[i];
            og[i] -= lo[i];
        }
        for (int i = 0; i < N; i++) {
            float a = (ai[3 * i] + ai[3 * i + 1] + ai[3 * i + 2]) / 3, b = (og[3 * i] + og[3 * i + 1] + og[3 * i + 2]) / 3;
            ea[i] = a * a;
            eo[i] = b * b;
        }
        im_gauss(ea, Q, Q, 1, 7, 7);
        im_gauss(eo, Q, Q, 1, 7, 7);
        im_gauss(og, Q, Q, 3, .9f, .9f);
        int v = k * TN * TN + j;
        // 低频用原图（保证相邻图块颜色连续），被抹平的细纹部分补回
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 64; x++) {
                int i = (y + 16) * Q + x + 16;
                float f = im_clip(1 - sqrtf(ea[i] + 1) / sqrtf(eo[i] + 1), 0, 1);
                u8 *o = s->atlas + 3 * (((long)(v / 128) * 64 + y) * 128 * 64 + v % 128 * 64 + x);
                for (int c = 0; c < 3; c++)
                    o[c] = (u8)im_clip(lo[3 * i + c] + ai[3 * i + c] * (1 + .25f * f) + og[3 * i + c] * f * .42f, 0, 255);
            }
    }
    free(ai);
    free(ea);
    free(in);
    free(out);
    SDL_LockMutex(mx);
    int last = --s->left == 0;
    SDL_UnlockMutex(mx);
    if (last) {
        u32 nj;
        char name[32];
        u8 *j = im_jpeg(s->atlas, 128 * 64, (s->n + 127) / 128 * 64, 90, &nj);
        snprintf(name, sizeof name, "t/%s", SET[t]);
        SDL_LockMutex(mx);
        pak_add(name, j, nj, NULL, 0);
        SDL_UnlockMutex(mx);
        free(j);
    }
}
// ---------- 任务 ----------
typedef struct {
    int id, x, y, w, h;
} Spot;
typedef struct {
    int soil, k;  // soil >= 0：第几种地面的第 k 张
    Spot *s;
    int n, w, h;
} Job;
static Job *job;
static int njob, next, stop_;
static volatile int alive;
static SDL_Thread *th[64];
static void sheet_job(void *up, Job *q) {
    int S = q->w;
    u8 *in = malloc(3l * S * q->h), *out = malloc(48l * S * q->h);
    memset(in, 96, 3l * S * q->h);
    for (int i = 0; i < q->n; i++) {
        Spot *s = &q->s[i];
        int w, h;
        u8 *p, *m, pal[256][3];
        int kind = decode(s->id, &w, &h, &p, &m);
        palette(home_pal(s->id), pal);
        if (kind == 2)
            undither(p, m, w, h, pal);
        u8 *c = malloc(3 * w * h);
        for (int k = 0; k < w * h; k++)
            memcpy(c + 3 * k, pal[p[k]], 3);
        im_fill(c, m, w, h);
        for (int y = -EDGE; y < h + EDGE; y++)
            for (int x = -EDGE; x < w + EDGE; x++) {
                int X = x < 0 ? 0 : x >= w ? w - 1 : x, Y = y < 0 ? 0 : y >= h ? h - 1 : y;
                memcpy(in + 3 * ((s->y + y) * (long)S + s->x + x), c + 3 * (Y * w + X), 3);
            }
        free(c);
        free(p);
        free(m);
    }
    int ok = up_run(up, in, S, q->h, out);
    for (int i = 0; i < q->n && ok; i++)
        finish(q->s[i].id, out + 12l * S * (4l * q->s[i].y) + 12l * q->s[i].x, 12l * S);
    free(in);
    free(out);
}
static int worker(void *u) {
    SDL_SetThreadPriority(0);
    void *up = up_new();
    for (;;) {
        SDL_LockMutex(mx);
        Job *q = stop_ || next >= njob ? NULL : &job[next++];
        SDL_UnlockMutex(mx);
        if (!q)
            break;
        if (q->soil >= 0)
            soil_job(up, q->soil, q->k);
        else
            sheet_job(up, q);
        SDL_LockMutex(mx);
        mk.done += (double)q->w * q->h;
        SDL_UnlockMutex(mx);
    }
    up_free(up);
    SDL_LockMutex(mx);
    alive--;
    SDL_UnlockMutex(mx);
    return 0;
}
static Job *new_job(void) {
    if (!(njob & 63))
        job = realloc(job, (njob + 64) * sizeof(Job));
    memset(&job[njob], 0, sizeof(Job));
    job[njob].soil = -1;
    return &job[njob++];
}
typedef struct {
    int id, w, h;
} Pic;
static int tall(const void *a, const void *b) {
    const Pic *x = a, *y = b;
    return x->h != y->h ? y->h - x->h : x->id - y->id;
}
static void plan(int lo, int hi) {  // 把编号在 lo..hi 的图拼进若干张大图
    Pic *p = malloc(sizeof(Pic) * nres);
    int n = 0;
    for (int i = 0; i < nres; i++) {
        int id = res[i].id, w, h, any = 0;
        char name[32];
        u8 *px, *m, pal[256][3];
        if (id < lo || id > hi || skip(id) || (i && res[i - 1].id == id))
            continue;
        snprintf(name, sizeof name, "s/%d", id);
        if (pak_ready(name))
            continue;
        if (id == 28459 || (id >= 28600 && id < 28632) || id == 380 || id == 381 || id == 13143 || id == 13144 ||
            (id > 13270 && id < 13423 && (id % 10 == 1 || id % 10 == 2)))
            continue;  // 点阵图另做
        int kind = decode(id, &w, &h, &px, &m);
        if (!kind)
            continue;
        palette(home_pal(id), pal);
        if (kind == 2)
            undither(px, m, w, h, pal);
        for (int k = 0; k < w * h && !any; k++)
            any = m[k];
        free(px);
        free(m);
        if (any)
            p[n++] = (Pic){ id, w, h };
    }
    mk.all += n;
    qsort(p, n, sizeof *p, tall);
    int cur = -1, x = 0, y = 0, row = 0;
    for (int i = 0; i < n; i++) {
        int W = p[i].w + 2 * EDGE, H = p[i].h + 2 * EDGE;
        Job *q;
        if (W > SHEET || H > SHEET) {
            q = new_job();
            q->w = W;
            q->h = H;
            q->s = malloc(sizeof(Spot));
            q->s[q->n++] = (Spot){ p[i].id, EDGE, EDGE, p[i].w, p[i].h };
            continue;
        }
        if (cur >= 0 && x + W > SHEET) {
            x = 0;
            y += row;
            row = 0;
        }
        if (cur < 0 || y + H > SHEET) {
            cur = (int)(new_job() - job);
            job[cur].w = SHEET;
            x = y = row = 0;
        }
        q = &job[cur];
        if (!(q->n & 31))
            q->s = realloc(q->s, (q->n + 32) * sizeof(Spot));
        q->s[q->n++] = (Spot){ p[i].id, x + EDGE, y + EDGE, p[i].w, p[i].h };
        x += W;
        row = H > row ? H : row;
        q->h = y + row;
    }
    free(p);
}
static int begin(void *u) {  // 准备工作也放在后台，界面不会停住
    static const struct {
        const char *f;
        int base;
    } D[] = {
        { "Res00.dll", 0 }, { "res05.dll", 500000 }, { "res06.dll", 600000 }, { "res09.dll", 900000 }, { "color00.dll", 100000 }
    };
    long n;
    u8 *w = pak_get("x/upscaler", &n);
    if (!up_load(w, n)) {
        h_log("pictures: no network data\n");
        mk.state = 4;
        return 0;
    }
    nres = njob = next = 0;
    for (int i = 0; i < 5; i++)
        if (!res_load(D[i].f, D[i].base)) {
            h_log("pictures: cannot read %s\n", D[i].f);
            mk.state = 4;
            return 0;
        }
    qsort(res, nres, sizeof *res, by_id);
    hd_button_init();
    dither_pics();
    soil_prepare();
    for (int t = 0; t < 4; t++)
        for (int k = 0; k < so[t].left; k++) {
            Job *q = new_job();
            q->soil = t;
            q->k = k;
            q->w = TN * TQ;
            int m = so[t].n - k * TN * TN;
            q->h = (m < TN * TN ? (m + TN - 1) / TN : TN) * TQ;
        }
    plan(100000, 499999);  // 建筑
    plan(0, 99999);        // 战场物体、爆炸
    plan(500000, 999999);  // 界面
    double t = 0;
    for (int i = 0; i < njob; i++)
        t += (double)job[i].w * job[i].h;
    mk.total = t;
    int c = os_cores();
    mk.threads = c > 13 ? 12 : c > 2 ? c - 1 : c;
    h_log("pictures: %d to make, %d sheets, %.1f million pixels, %d threads, %s\n", mk.all, njob, t / 1e6, mk.threads, up_kind());
    alive = mk.threads;
    mk.t0 = host_time();
    for (int i = 0; i < mk.threads; i++)
        th[i] = SDL_CreateThread(worker, "pictures", NULL);
    mk.state = 1;
    return 0;
}
static SDL_Thread *bt;
int make_start(void) {
    char p[1200];
    memset(&mk, 0, sizeof mk);
    stop_ = up_stop = 0;
    snprintf(p, sizeof p, "%s/pictures.dat", save_dir);
    pak_open();
    if (pak_complete() || !pak_writer(p))
        return 0;
    if (!mx)
        mx = SDL_CreateMutex();
    bt = SDL_CreateThread(begin, "prepare", NULL);
    return 1;
}
void make_stop(void) {
    stop_ = up_stop = 1;
}
int make_over(int portraits) {  // 线程都停了（做完，或被叫停）
    return !alive && (stop_ || !portraits);
}
int make_finish(void) {
    if (bt)
        SDL_WaitThread(bt, NULL);
    bt = NULL;
    for (int i = 0; i < mk.threads; i++)
        if (th[i])
            SDL_WaitThread(th[i], NULL);
    memset(th, 0, sizeof th);
    int ok = mk.state == 1 && !stop_;
    pak_writer_end(ok);
    h_log("pictures: %d made in %.0f s, %s\n", mk.pictures, host_time() - mk.t0, ok ? "complete" : "stopped");
    for (int t = 0; t < 4; t++) {
        free(so[t].ctx);
        free(so[t].cost);
        free(so[t].atlas);
        memset(&so[t], 0, sizeof so[t]);
    }
    for (int i = 0; i < njob; i++)
        free(job[i].s);
    free(job);
    job = NULL;
    for (int i = 0; i < nfiles; i++)
        free(files[i]);
    free(res);
    res = NULL;
    nfiles = nres = cres = njob = 0;
    mk.state = ok ? 2 : 3;
    return ok;
}
