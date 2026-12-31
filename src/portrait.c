// 面板和设计室里的部件图：用三维模型按原图的朝向与外框画出来（原图大小的 5 倍）
#include "cpu.h"
#include "sys.h"
#include "gfx.h"
#include "img.h"
#include "pak.h"
#include "hdmake.h"
void mech_begin(float sx, float sy, float vw, float vh);
void mech_one(const Mech *m, int k, int n);
enum { C = 120, K = 5, DIR = 10 };  // 画布 120 个原版像素见方；朝向第 10 格（共 16 格）
static const float SC = 1.72f;      // 面板图比战场上的机甲大这么多
static GLuint fb, cb, db, rf, rt;
static int N;  // 画布边长（实际像素）
static void target(int n) {
    if (fb && N == n)
        return;
    if (fb) {
        glDeleteFramebuffers(1, &fb);
        glDeleteFramebuffers(1, &rf);
        glDeleteRenderbuffers(1, &cb);
        glDeleteRenderbuffers(1, &db);
        glDeleteTextures(1, &rt);
    }
    N = n;
    glGenRenderbuffers(1, &cb);
    glBindRenderbuffer(GL_RENDERBUFFER, cb);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, N, N);
    glGenRenderbuffers(1, &db);
    glBindRenderbuffer(GL_RENDERBUFFER, db);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, N, N);
    glGenFramebuffers(1, &fb);
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, cb);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, db);
    rt = tex_make(N, N, NULL, 0, 1);
    glGenFramebuffers(1, &rf);
    glBindFramebuffer(GL_FRAMEBUFFER, rf);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt, 0);
}
static void render(const Mech *m) {
    mech_depth(m, 1, 0, 0, C, C);
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glViewport(0, 0, N, N);
    glDepthMask(1);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    q_begin(fb, N, N, 0, C, C, 0);
    q_flush();
    q_begin(fb, N, N, 0, C, C, 0);
    glEnable(GL_DEPTH_TEST);
    mech_begin(0, 0, C, C);
    mech_one(m, 0, 1);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fb);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, rf);
    glBlitFramebuffer(0, 0, N, N, 0, 0, N, N, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}
// 画一个部件，得到 N×N 的透明图，自下而上
static void draw(int leg, int body, int weap, int col, u8 *px) {
    Mech m;
    memset(&m, 0, sizeof m);
    m.leg = leg;
    m.body = body;
    m.weap = weap;
    m.col = col;
    m.x = C * .5f;
    m.y = 60;
    m.yaw = m.byaw = m.wyaw = DIR * .39269908f;
    render(&m);
    glBindFramebuffer(GL_FRAMEBUFFER, rf);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, N, N, GL_RGBA, GL_UNSIGNED_BYTE, px);
    gfx_untarget();
}
// 启动画面上的机甲：画到一张透明贴图上（n×n 像素，对应 120×120 个原版像素）
GLuint portrait_tex(const Mech *m, int n) {
    target(n);
    render(m);
    gfx_untarget();
    return rt;
}
static const int P[][2] = {
    { 5400, 103000 }, { 5401, 103100 }, { 5402, 103200 }, { 5403, 103400 }, { 5404, 103300 }, { 5500, 103500 }, { 5501, 103600 },
    { 5502, 103700 }, { 5503, 103800 }, { 5504, 104100 }, { 5505, 104000 }, { 5600, 104200 }, { 5601, 104300 }, { 5602, 104400 },
    { 5603, 104500 }, { 5604, 104580 }, { 5605, 103450 }, { 7200, 106000 }, { 7201, 106100 }, { 7202, 106200 }, { 7203, 106300 },
    { 7204, 106400 }, { 7205, 106500 }, { 7206, 106600 }, { 7207, 106700 }, { 7208, 106800 }, { 7209, 106900 }, { 7210, 107000 },
    { 11100, 9900 },  { 11101, 10000 }, { 11102, 10200 }, { 11103, 9100 },  { 11104, 9400 },  { 11105, 10100 }, { 11107, 8100 },
    { 11108, 8500 },  { 11109, 8600 },  { 11110, 8700 },  { 11111, 9200 },  { 11112, 8200 },  { 11113, 8900 },  { 11114, 9300 },
    { 11115, 8400 },  { 11116, 8800 },  { 11117, 8000 },  { 11119, 8300 },  { 11120, 9000 },  { 11121, 9500 },  { 11122, 9600 }
};
enum { NP = sizeof P / sizeof P[0] };
void hd_store(const char *name, float k, float ox, float oy, int pal, const u8 *rgb, const u8 *la, int w, int h);
int hd_box(int id, float *cx, float *cy);  // 原图里实色部分的中心
static void one(int part, int pic, int col, const char *name) {
    int n = 0, h, x0 = 1 << 20, y0 = 1 << 20, x1 = 0, y1 = 0, a0 = 1 << 20, b0 = 1 << 20, a1 = 0, b1 = 0;
    float cx, cy;
    if (!hd_box(pic, &cx, &cy))
        return;
    static u8 *px;
    static float *f;
    target((int)(C * SC * K * 2));
    h = N / 2;
    if (!px) {
        px = malloc(4l * N * N);
        f = malloc(sizeof(float) * 4 * h * h);
    }
    draw(part < 7000 ? part : 0, part >= 7000 && part < 8000 ? part : 0, part > 8000 ? part : 0, col, px);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < h; x++)
            for (int c = 0; c < 4; c++) {
                const u8 *q = px + 4l * ((long)(N - 1 - 2 * y) * N + 2 * x) + c;
                f[4 * (y * h + x) + c] = (q[0] + q[4] + q[-4l * N] + q[4 - 4l * N]) * .25f;
            }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < h; x++) {
            float a = f[4 * (y * h + x) + 3];
            if (a > 6) {
                x0 = x < x0 ? x : x0;
                x1 = x > x1 ? x : x1;
                y0 = y < y0 ? y : y0;
                y1 = y > y1 ? y : y1;
                n++;
            }
            if (a > 128) {
                a0 = x < a0 ? x : a0;
                a1 = x > a1 ? x : a1;
                b0 = y < b0 ? y : b0;
                b1 = y > b1 ? y : b1;
            }
        }
    if (!n || a1 < a0)
        return;
    x0 = x0 > 2 ? x0 - 2 : 0;
    y0 = y0 > 2 ? y0 - 2 : 0;
    x1 = x1 + 3 < h ? x1 + 3 : h;
    y1 = y1 + 3 < h ? y1 + 3 : h;
    int W = x1 - x0, H = y1 - y0;
    u8 *rgb = calloc(W * H, 3), *la = calloc(W * H, 2);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const float *q = f + 4 * ((y + y0) * h + x + x0);
            int i = y * W + x;
            la[2 * i] = (u8)q[3];
            for (int c = 0; c < 3; c++)
                rgb[3 * i + c] = q[3] > .3f ? (u8)im_clip(q[c] * 255 / q[3], 0, 255) : 0;
        }
    u8 *m = malloc(W * H);
    for (int i = 0; i < W * H; i++)
        m[i] = la[2 * i] > 0;
    im_fill(rgb, m, W, H);
    hd_store(name, K, cx + (x0 - (a0 + a1 + 1) * .5f) / K, cy + (y0 - (b0 + b1 + 1) * .5f) / K, -1, rgb, la, W, H);
    free(m);
    free(rgb);
    free(la);
}
int make_portraits(void) {
    static int k, c;
    char name[32];
    while (k < NP) {
        int part = P[k][0], pic = P[k][1], col = c;
        int cols = part < 11000 ? 8 : 1;
        if (++c >= cols) {
            c = 0;
            k++;
        }
        if (cols == 8)
            snprintf(name, sizeof name, "s/%d_%d", pic, col);
        else
            snprintf(name, sizeof name, "s/%d", pic);
        if (pak_ready(name))
            continue;
        one(part, pic, col, name);
        break;
    }
    int left = 0;
    for (int i = k; i < NP; i++)
        left += (P[i][0] < 11000 ? 8 : 1) - (i == k ? c : 0);
    return left;
}
