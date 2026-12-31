// 高清画面层：贴图、二维批处理、界面镜像（游戏每次往 8 位表面画东西，这里同步在显卡上用高清图画一遍）
#include "cpu.h"
#include "sys.h"
#include "host.h"
#include "dx.h"
#include "gfx.h"
#include "pak.h"
#include "setup.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#ifdef _WIN32
// 解码只在渲染主线程或高清制作线程启动前执行，不用每线程的翻转选项与错误字符串。
// 避免 MinGW 为未调用的图像选项引入 libwinpthread-1.dll。
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#endif
#include "../third_party/stb/stb_image.h"
#define X(r, n, a) r(*gl##n) a;
GL_FUNCS(X)
#undef X
int gl_load(void *(*get)(const char *)) {
    int bad = 0;
#define X(r, n, a)                                                                                                               \
    gl##n = (r(*) a)get("gl" #n);                                                                                                \
    if (!gl##n) {                                                                                                                \
        h_log("no gl" #n "\n");                                                                                                  \
        bad++;                                                                                                                   \
    }
    GL_FUNCS(X)
#undef X
    return bad;
}
static GLuint sh(const char *nm, GLenum t, const char *s) {
    GLuint h = glCreateShader(t);
    const char *p[2] = { "#version 330 core\n", s };
    glShaderSource(h, 2, p, NULL);
    glCompileShader(h);
    GLint ok;
    glGetShaderiv(h, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char l[2000];
        glGetShaderInfoLog(h, 2000, NULL, l);
        die("shader %s: %s", nm, l);
    }
    return h;
}
GLuint gl_prog(const char *nm, const char *vs, const char *fs) {
    GLuint p = glCreateProgram();
    glAttachShader(p, sh(nm, GL_VERTEX_SHADER, vs));
    glAttachShader(p, sh(nm, GL_FRAGMENT_SHADER, fs));
    for (int i = 0; i < 8; i++) {
        char n[4] = { 'a', '0' + i, 0 };
        glBindAttribLocation(p, i, n);
    }
    glLinkProgram(p);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char l[2000];
        glGetProgramInfoLog(p, 2000, NULL, l);
        die("link %s: %s", nm, l);
    }
    return p;
}
// ---------- 贴图 ----------
float base_pal[256][3];
static u32 pal32[256];
GLuint white_tex;
double now_s;
GLuint tex_make(int w, int h, const void *px, int mip, int lin) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : lin ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, lin ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (mip)
        glGenerateMipmap(GL_TEXTURE_2D);
    return t;
}
static void bleed(u8 *d, int w, int h) {  // 透明像素填上邻近颜色，避免缩放时出现黑边
    for (int pass = 0; pass < 3; pass++)
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                u8 *p = d + 4 * (y * w + x);
                if (p[3] || (p[0] | p[1] | p[2]))
                    continue;
                int r = 0, g = 0, b = 0, n = 0;
                for (int k = 0; k < 4; k++) {
                    int X = x + (k == 0) - (k == 1), Y = y + (k == 2) - (k == 3);
                    if (X < 0 || Y < 0 || X >= w || Y >= h)
                        continue;
                    u8 *q = d + 4 * (Y * w + X);
                    if (q[3] || (q[0] | q[1] | q[2])) {
                        r += q[0];
                        g += q[1];
                        b += q[2];
                        n++;
                    }
                }
                if (n) {
                    p[0] = r / n;
                    p[1] = g / n;
                    p[2] = b / n;
                }
            }
}
u8 *res_ptr(int id, u32 *len);
u8 *res_rgba(int id, int *W, int *H, int *isrle) {  // 原始资源 → RGBA（硬边透明）
    u32 len;
    u8 *b = res_ptr(id, &len);
    if (!b || len < 10)
        return NULL;
    int w = *(u16 *)b, h = *(u16 *)(b + 2);
    if (!w || !h || w > 2048 || h > 2048)
        return NULL;
    u8 *o = calloc(w * h, 4);
    int rle = len != 6u + w * h && *(u32 *)(b + 6) == 6u + 4 * h;
    if (isrle)
        *isrle = rle;
    if (!rle) {
        if (len < 6u + w * h) {
            free(o);
            return NULL;
        }
        for (int i = 0; i < w * h; i++) {
            ((u32 *)o)[i] = pal32[b[6 + i]] | 0xff000000u;
            if (!b[6 + i])
                ((u32 *)o)[i] = 0;
        }
    } else
        for (int y = 0; y < h; y++) {
            u32 p = *(u32 *)(b + 6 + 4 * y);
            int x = 0;
            while (x < w && p + 2 <= len) {
                x += *(u16 *)(b + p);
                p += 2;
                if (x >= w)
                    break;
                int n = *(u16 *)(b + p);
                p += 2;
                for (int i = 0; i < n && x + i < w && p + i < len; i++)
                    ((u32 *)o)[y * w + x + i] = pal32[b[p + i]] | 0xff000000u;
                p += n;
                x += n;
            }
        }
    *W = w;
    *H = h;
    return o;
}
const u8 team_ramp[8][8][3] = { { { 240, 220, 212 },
                                  { 232, 188, 164 },
                                  { 220, 156, 116 },
                                  { 212, 124, 72 },
                                  { 200, 88, 24 },
                                  { 148, 64, 16 },
                                  { 96, 40, 8 },
                                  { 44, 16, 4 } },
                                { { 232, 196, 196 },
                                  { 212, 152, 152 },
                                  { 192, 104, 104 },
                                  { 172, 60, 60 },
                                  { 144, 32, 32 },
                                  { 100, 20, 20 },
                                  { 60, 12, 12 },
                                  { 20, 0, 0 } },
                                { { 255, 228, 102 },
                                  { 226, 200, 88 },
                                  { 197, 172, 75 },
                                  { 168, 144, 61 },
                                  { 138, 116, 47 },
                                  { 109, 88, 33 },
                                  { 80, 60, 20 },
                                  { 51, 32, 6 } },
                                { { 212, 216, 224 },
                                  { 168, 176, 196 },
                                  { 128, 140, 164 },
                                  { 84, 100, 136 },
                                  { 44, 64, 104 },
                                  { 20, 36, 76 },
                                  { 8, 24, 44 },
                                  { 0, 8, 16 } },
                                { { 216, 244, 244 },
                                  { 168, 220, 220 },
                                  { 124, 196, 196 },
                                  { 80, 172, 168 },
                                  { 32, 148, 144 },
                                  { 24, 112, 108 },
                                  { 16, 76, 76 },
                                  { 8, 36, 40 } },
                                { { 204, 224, 196 },
                                  { 160, 196, 144 },
                                  { 116, 168, 96 },
                                  { 76, 140, 44 },
                                  { 44, 108, 16 },
                                  { 32, 80, 12 },
                                  { 20, 48, 8 },
                                  { 4, 20, 0 } },
                                { { 236, 216, 244 },
                                  { 208, 176, 224 },
                                  { 180, 136, 208 },
                                  { 156, 92, 188 },
                                  { 128, 52, 172 },
                                  { 100, 40, 136 },
                                  { 60, 24, 80 },
                                  { 28, 12, 40 } },
                                { { 224, 224, 224 },
                                  { 188, 188, 188 },
                                  { 156, 156, 156 },
                                  { 124, 124, 124 },
                                  { 92, 92, 92 },
                                  { 60, 60, 60 },
                                  { 36, 36, 36 },
                                  { 12, 12, 12 } } };
static float lum3(const u8 *p) {
    return p[0] * .3f + p[1] * .59f + p[2] * .11f;
}
static void recolor(u8 *p, int m, int c) {
    float L = lum3(p);
    int i;
    for (i = 0; i < 7; i++)
        if (L >= lum3(team_ramp[0][i + 1]))
            break;
    if (i > 6)
        i = 6;
    float a = lum3(team_ramp[0][i]), b = lum3(team_ramp[0][i + 1]), t = (a - L) / (a - b);
    if (t < 0)
        t = 0;
    if (t > 1)
        t = 1;
    for (int k = 0; k < 3; k++) {
        float v = team_ramp[c][i][k] * (1 - t) + team_ramp[c][i + 1][k] * t;
        p[k] = (u8)(p[k] + (v - p[k]) * m / 255.f);
    }
}
typedef struct {
    int id, pal;
    Tex t;
} TE;
int cur_pal = 2;
static TE *te;
static int tcap, tcnt;
static u64 tex_bytes;
u32 frame_no;
static Tex *te_find(int id, int pal) {
    if (!tcap) {
        tcap = 65536;
        te = calloc(tcap, sizeof(TE));
        for (int i = 0; i < tcap; i++)
            te[i].id = -1;
    }
    u32 h = ((u32)id + (u32)pal * 7919u) * 2654435761u >> 16;
    for (;; h = (h + 1) & (tcap - 1)) {
        if (te[h].id == id && te[h].pal == pal)
            return &te[h].t;
        if (te[h].id == -1) {
            if (++tcnt > tcap * 3 / 4)
                die("texture table full");
            te[h].id = id;
            te[h].pal = pal;
            return &te[h].t;
        }
    }
}
// 显存占用过大时，释放一段时间没用到的贴图
static void tex_sweep(void) {
    static u32 last;
    if (tex_bytes < 1000u << 20 || frame_no - last < 120)
        return;
    last = frame_no;
    int n = 0;
    for (int i = 0; i < tcap; i++) {
        Tex *t = &te[i].t;
        if (te[i].id >= 0 && t->st == 1 && t->id && frame_no - t->used > 900) {
            glDeleteTextures(1, &t->id);
            tex_bytes -= t->bytes;
            memset(t, 0, sizeof *t);
            n++;
        }
    }
    h_log("texture sweep: %d freed, %d MB left\n", n, (int)(tex_bytes >> 20));
}
// 原始图片的颜色编号（0 = 透明）
static u8 *res_idx(int id, int *W, int *H) {
    u32 len;
    u8 *r = res_ptr(id, &len);
    if (!r || len < 10)
        return NULL;
    int w = *(u16 *)r, h = *(u16 *)(r + 2);
    if (!w || !h || w > 2048 || h > 2048)
        return NULL;
    u8 *o = calloc(w * h, 1);
    *W = w;
    *H = h;
    if (len == 6u + w * h) {
        memcpy(o, r + 6, w * h);
        return o;
    }
    if (*(u32 *)(r + 6) != 6u + 4 * h) {
        free(o);
        return NULL;
    }
    for (int y = 0; y < h; y++) {
        u32 q = *(u32 *)(r + 6 + 4 * y);
        int x = 0;
        while (x < w && q + 2 <= len) {
            x += *(u16 *)(r + q);
            q += 2;
            if (x >= w)
                break;
            int c = *(u16 *)(r + q);
            q += 2;
            for (int i = 0; i < c && x + i < w && q + i < len; i++)
                o[y * w + x + i] = r[q + i];
            q += c;
            x += c;
        }
    }
    return o;
}
// 高清图按另一张调色板改色：逐个原始像素算出颜色差，平滑放大后加到高清图上；差别很小时不用改（返回 0）
static int pal_shift(int id, int a, int b, u8 *px, int W, int H, float k, float ox, float oy) {
    if (a == b || a < 0)
        return 0;
    u32 n;
    u8 *p = res_ptr(a, &n), *q = res_ptr(b, &n);
    int w, h;
    u8 *ix;
    if (!p || !q || !(ix = res_idx(id, &w, &h)))
        return 0;
    int d[256][3];
    for (int i = 0; i < 256; i++)
        for (int c = 0; c < 3; c++)
            d[i][c] = i < 10 || i > 245 ? 0 : (int)q[4 * i + 2 - c] - p[4 * i + 2 - c];
    double e = 0, t = 0;
    for (int i = 0; i < w * h; i++)
        if (ix[i]) {
            t++;
            e += abs(d[ix[i]][0]) + abs(d[ix[i]][1]) + abs(d[ix[i]][2]);
        }
    if (!px || t == 0 || e / t < 14) {
        free(ix);
        return t > 0 && e / t >= 14;
    }
    float *f = calloc(w * h, 12);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float s[3] = { 0 }, m = 0;
            for (int v = -1; v <= 1; v++)
                for (int u = -1; u <= 1; u++) {
                    int X = x + u, Y = y + v;
                    if (X < 0 || Y < 0 || X >= w || Y >= h || !ix[Y * w + X])
                        continue;
                    float g = (u ? 1 : 2) * (v ? 1 : 2);
                    int *z = d[ix[Y * w + X]];
                    s[0] += g * z[0];
                    s[1] += g * z[1];
                    s[2] += g * z[2];
                    m += g;
                }
            if (m > 0)
                for (int c = 0; c < 3; c++)
                    f[3 * (y * w + x) + c] = s[c] / m;
        }
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float X = ox + (x + .5f) / k - .5f, Y = oy + (y + .5f) / k - .5f;
            if (X < 0)
                X = 0;
            if (Y < 0)
                Y = 0;
            if (X > w - 1.001f)
                X = w - 1.001f;
            if (Y > h - 1.001f)
                Y = h - 1.001f;
            if (X < 0)
                X = 0;
            if (Y < 0)
                Y = 0;
            int x0 = (int)X, y0 = (int)Y, x1 = x0 + 1 < w ? x0 + 1 : x0, y1 = y0 + 1 < h ? y0 + 1 : y0;
            X -= x0;
            Y -= y0;
            u8 *o = px + 4 * (y * W + x);
            for (int c = 0; c < 3; c++) {
                float v = (f[3 * (y0 * w + x0) + c] * (1 - X) + f[3 * (y0 * w + x1) + c] * X) * (1 - Y) +
                          (f[3 * (y1 * w + x0) + c] * (1 - X) + f[3 * (y1 * w + x1) + c] * X) * Y + o[c];
                o[c] = v < 0 ? 0 : v > 255 ? 255 : (u8)v;
            }
        }
    free(f);
    free(ix);
    return 1;
}
extern int in_battle;
static void tex_load(Tex *t, int id, int pal) {
    memset(t, 0, sizeof *t);
    t->st = 1;
    int w, h, rle;
    char n[64];
    int base = id % 10000000, col = id / 10000000;
    u32 rl;
    u8 *rb = res_ptr(id, &rl);
    if (rb && rl >= 4) {
        t->w = *(u16 *)rb;
        t->h = *(u16 *)(rb + 2);
    }
    if (labels_card(base, game_english)) {
        // 署名和任务结果是透明叠图，其余题卡铺满原始的 640×480 画面。
        if (t->w < 1 || t->h < 1 || t->w > 640 || t->h > 480)
            return;
        t->key = t->w < 640;
        t->k = 3;
        t->aw = t->w * 3;
        t->ah = t->h * 3;
        t->hd = 1;
        u8 *pixels = calloc(t->aw * t->ah, 4);
        if (!pixels)
            die("out of memory drawing title card");
        labels_draw(base, pixels, t->aw, t->ah, t->k, 0);
        t->id = tex_make(t->aw, t->ah, pixels, 1, 1);
        t->bytes = t->aw * t->ah * 16 / 3;
        tex_bytes += t->bytes;
        free(pixels);
        return;
    }
    long len;
    u8 *z = NULL;
    snprintf(n, 64, "s/%d_%d", base, col);
    z = pak_get(n, &len);
    if (!z) {
        snprintf(n, 64, "s/%d", base);
        z = pak_get(n, &len);
    }
    if (z) {
        float *m = (float *)z;
        int home = ((int *)z)[4], base_ = home < 0 ? 2 : home;  // 图片按自己的调色板显示；只有战场上的通用图片才随地形调色板变色
        if (base_ != pal && !(home == 2 && in_battle && pal_shift(id, home, pal, NULL, 0, 0, 1, 0, 0))) {
            t->st = 3;
            t->aw = base_;
            return;
        }
        u32 jl = ((u32 *)z)[3];
        int team = ((int *)z)[5], W, H, c, W2, H2;
        u8 *j = stbi_load_from_memory(z + 24, jl, &W, &H, &c, 4), *a = NULL;
        if (j && len > (long)(24 + jl))
            a = stbi_load_from_memory(z + 24 + jl, len - 24 - jl, &W2, &H2, &c, 2);
        if (j) {
            if (a && W2 == W && H2 == H)
                for (int i = 0; i < W * H; i++) {
                    j[4 * i + 3] = a[2 * i];
                    if (team && a[2 * i + 1] && col)
                        recolor(j + 4 * i, a[2 * i + 1], col);
                }
            if (a) {
                free(a);
                t->key = 1;
            }
            if (home == 2 && pal != 2)
                pal_shift(id, home, pal, j, W, H, m[0], m[1], m[2]);
            t->k = m[0];
            t->ox = m[1];
            t->oy = m[2];
            t->hd = 1;
            t->aw = W;
            t->ah = H;
            labels_draw(base, j, W, H, t->k, t->oy);
            t->id = tex_make(W, H, j, 1, 1);
            t->bytes = W * H * 16 / 3;
            tex_bytes += t->bytes;
            free(j);
            return;
        }
    }
    u8 *d = res_rgba(id, &w, &h, &rle);
    if (!d)
        return;
    for (int i = 0; i < w * h; i++)
        if (!d[4 * i + 3]) {
            d[4 * i] = d[4 * i + 1] = d[4 * i + 2] = 0;
            t->key = 1;
        }
    bleed(d, w, h);
    t->k = 1;
    t->aw = w;
    t->ah = h;
    labels_draw(base, d, w, h, 1, 0);
    t->id = tex_make(w, h, d, 1, 1);
    t->bytes = w * h * 16 / 3;
    tex_bytes += t->bytes;
    free(d);
}
Tex *tex_res(int id) {
    Tex *t = te_find(id, cur_pal);
    if (!t->st)
        tex_load(t, id, cur_pal);
    if (t->st == 3) {
        int home = t->aw;
        t = te_find(id, home);
        if (!t->st)
            tex_load(t, id, home);
    }
    t->used = frame_no;
    return t;
}
// ---------- 二维批处理 ----------
typedef struct {
    float x, y, u, v;
    u32 c;
} V2;
static V2 vb[24576];
static int nv;
static GLuint q_vao, q_vbo, q_pr, cur_tex;
static int cur_bl = -1;
static GLint u_xf, u_sm, u_lb;
float q_bias;  // q_bias：按较低分辨率画战场时，贴图取更清晰的一级
extern int q_shadow;
static float xf[4];
int n_pass, n_draw, no_gl;
void q_flush(void) {
    if (!nv)
        return;
    n_draw++;
    if (no_gl) {
        nv = 0;
        return;
    }
    glUseProgram(q_pr);
    glUniform4f(u_xf, xf[0], xf[1], xf[2], xf[3]);
    glUniform1i(u_sm, cur_bl == BL_SDF ? 2 : q_shadow);
    glUniform1f(u_lb, q_bias);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, cur_tex);
    switch (cur_bl) {
    case BL_SDF:
    case BL_ALPHA:
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        break;
    case BL_ADD:
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
        break;
    case BL_MUL:
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
        break;
    case BL_PREMUL:
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        break;
    case BL_LIT:
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_DST_COLOR, GL_ONE, GL_ZERO, GL_ONE);
        break;
    default:
        glDisable(GL_BLEND);
    }
    glBindVertexArray(q_vao);
    glBindBuffer(GL_ARRAY_BUFFER, q_vbo);
    glBufferData(GL_ARRAY_BUFFER, nv * sizeof(V2), vb, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, nv);
    nv = 0;
}
static void q_state(GLuint t, int bl) {
    if (t != cur_tex || bl != cur_bl || nv > 24000) {
        q_flush();
        cur_tex = t;
        cur_bl = bl;
    }
}
void q_begin(GLuint fbo, int vw, int vh, float x0, float y0, float x1, float y1) {
    q_flush();
    n_pass++;
    if (no_gl)
        return;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, vw, vh);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    xf[0] = 2 / (x1 - x0);
    xf[1] = 2 / (y1 - y0);
    xf[2] = -1 - x0 * xf[0];
    xf[3] = -1 - y0 * xf[1];
}
int q_shadow;
void q_rebind(GLuint f, int w, int h) {
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glViewport(0, 0, w, h);
    cur_bl = -1;
    glDepthFunc(GL_ALWAYS);
    glDepthMask(0);
    glDisable(GL_CULL_FACE);
}
static int vclean, sclean;
static u32 sclean_s;  // 战场上方的文字层（原版视野表面、主屏上的那一块）是不是空的（全透明）
static void vtouch(float x, float y, float w, float h);
void q_quad(GLuint t, float x, float y, float w, float h, float u0, float v0, float u1, float v1, u32 c, int bl) {
    vtouch(x, y, w, h);
    q_state(t, bl);
    V2 a = { x, y, u0, v0, c }, b = { x + w, y, u1, v0, c }, d = { x, y + h, u0, v1, c }, e = { x + w, y + h, u1, v1, c };
    V2 *v = vb + nv;
    v[0] = a;
    v[1] = b;
    v[2] = d;
    v[3] = d;
    v[4] = b;
    v[5] = e;
    nv += 6;
}
void q_tri(GLuint t, const float *p, const u32 *c, int n, int bl) {
    if (vclean | sclean) {
        float a0 = 1e9f, b0 = 1e9f, a1 = -1e9f, b1 = -1e9f;
        for (int i = 0; i < n; i++) {
            float X = p[4 * i], Y = p[4 * i + 1];
            if (X < a0)
                a0 = X;
            if (X > a1)
                a1 = X;
            if (Y < b0)
                b0 = Y;
            if (Y > b1)
                b1 = Y;
        }
        vtouch(a0, b0, a1 - a0, b1 - b0);
    }
    q_state(t, bl);
    for (int i = 0; i < n; i++)
        vb[nv++] = (V2){ p[4 * i], p[4 * i + 1], p[4 * i + 2], p[4 * i + 3], c[i] };
}
// ---------- 界面镜像 ----------
typedef struct {
    u32 s;
    GLuint tex, fbo;
    int w, h, res;
} Mir;
static Mir mir[256];
static int nmir;
int mir_k = 3;
static Mir *prim_m;
static void *cur_target;
static void target(Mir *m);
static void surf_dim(u32 s, int *w, int *h) {
    u32 q = R32(R32(s + 4) + 4);
    *w = R32(q + 0xc + s);
    *h = R32(q + 0x10 + s);
}
static Mir *mir_find(u32 s) {
    for (int i = 0; i < nmir; i++)
        if (mir[i].s == s)
            return &mir[i];
    return NULL;
}
static struct {
    u32 s;
    int id;
} sres[512];
static int nsres;  // 直接指向资源的位图对象
static int surf_res(u32 s) {
    for (int i = nsres - 1; i >= 0; i--)
        if (sres[i].s == s)
            return sres[i].id;
    return -1;
}
static void mir_alloc(Mir *m, int w, int h) {
    if (m->tex && m->w == w && m->h == h)
        return;
    if (m->tex) {
        q_flush();
        glDeleteTextures(1, &m->tex);
        glDeleteFramebuffers(1, &m->fbo);
    }
    m->w = w;
    m->h = h;
    m->tex = tex_make(w * mir_k, h * mir_k, NULL, 0, 1);
    glGenFramebuffers(1, &m->fbo);
    q_flush();
    glBindFramebuffer(GL_FRAMEBUFFER, m->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m->tex, 0);
    glClearColor(0, 0, 0, 0);
    glDisable(GL_SCISSOR_TEST);
    glClear(GL_COLOR_BUFFER_BIT);
    cur_target = NULL;
}
static Mir *mir_get(u32 s) {
    Mir *m = mir_find(s);
    int w, h;
    if (s == 1) {
        w = scr_w;
        h = scr_h;
    } else
        surf_dim(s, &w, &h);
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096)
        return NULL;
    if (!m) {
        if (nmir == 256) {
            h_log("mirror table full\n");
            nmir = 0;
        }
        m = &mir[nmir++];
        memset(m, 0, sizeof *m);
        m->s = s;
    }
    if (!m->tex || m->w != w || m->h != h) {
        mir_alloc(m, w, h);
        int r = surf_res(s);
        if (r >= 0) {
            Tex *t = tex_res(r);
            if (t->id) {
                target(m);
                q_quad(t->id, 0, 0, t->w, t->h, 0, 0, 1, 1, ~0u, BL_ALPHA);
            }
        }
    }
    return m;
}
static void target(Mir *m) {
    if (cur_target == m)
        return;
    q_begin(m->fbo, m->w * mir_k, m->h * mir_k, 0, 0, m->w, m->h);
    cur_target = m;
}
static int cliprect(u32 c, int *x, int *y, int *w, int *h, float *sx, float *sy, int W, int H) {
    int x0 = *x, y0 = *y, x1 = x0 + *w, y1 = y0 + *h, a0 = 0, b0 = 0, a1 = W, b1 = H;
    if (c) {
        int p = RS(c), q = RS(c + 4), r = p + RS(c + 8), t = q + RS(c + 12);
        if (p > a0)
            a0 = p;
        if (q > b0)
            b0 = q;
        if (r < a1)
            a1 = r;
        if (t < b1)
            b1 = t;
    }
    int nx0 = x0 > a0 ? x0 : a0, ny0 = y0 > b0 ? y0 : b0, nx1 = x1 < a1 ? x1 : a1, ny1 = y1 < b1 ? y1 : b1;
    if (nx0 >= nx1 || ny0 >= ny1)
        return 0;
    *sx += nx0 - x0;
    *sy += ny0 - y0;
    *x = nx0;
    *y = ny0;
    *w = nx1 - nx0;
    *h = ny1 - ny0;
    return 1;
}
static void quad_clip(u32 dst, GLuint t, const float *q, u32 clip, u32 col, int bl);
extern int in_battle, view_w, view_h;
extern u32 ov_big;
static void ov_note(u32 dst, int x, int y, int w, int h) {
    extern u32 gfx_cap_surf;
    extern int in_view;
    if (!in_battle || in_view || dst != gfx_cap_surf)
        return;
    int a = view_w - 160, b = view_h - 32, x1 = x + w, y1 = y + h;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    if (x1 > a)
        x1 = a;
    if (y1 > b)
        y1 = b;
    if (x1 > x && y1 > y && (x1 - x) * (y1 - y) > 25000) {
        extern void scene_ov(int, int, int, int);
        ov_big = frame_no;
        scene_ov(x, y, x1 - x, y1 - y);
    }
}
static u32 pc(int c);
static void op_tex(u32 dst, Tex *t, int x, int y, int w, int h, float sx, float sy, u32 clip, u32 col, int bl) {
    if (!t->id)
        return;
    ov_note(dst, x, y, w, h);
    if (bl == BL_NONE && t->key) {
        float q[8] = { x, y, w, h, 0, 0, 1, 1 };
        quad_clip(dst, white_tex, q, clip, pc(0), BL_NONE);
        bl = BL_ALPHA;
    }
    if (t->hd && bl != BL_NONE && sx == 0 && sy == 0 && w >= t->w && h >= t->h) {
        float q[8] = { x + t->ox, y + t->oy, t->aw / t->k, t->ah / t->k, 0, 0, 1, 1 };
        quad_clip(dst, t->id, q, clip, col, bl);
        return;
    }
    Mir *m = mir_get(dst);
    if (!m || !cliprect(clip, &x, &y, &w, &h, &sx, &sy, m->w, m->h))
        return;
    target(m);
    float W = t->aw / t->k, H = t->ah / t->k;
    sx -= t->ox;
    sy -= t->oy;
    q_quad(t->id, x, y, w, h, sx / W, sy / H, (sx + w) / W, (sy + h) / H, col, bl);
}
void scene_add(const Item *i);
void scene_layer(int l);
int gfx_cap;  // 战场抓取模式：不为 0 时绘图调用转交 scene.c
int scene_sprite(int id, int x, int y, int w, int h, int sx, int sy, int mode);
int scene_other(int kind, u32 a, int x, int y, int w, int h);
static u32 pc(int c) {
    return pal32[c & 255] | 0xff000000u;
}
#define CAP(s) (cap_cursor || (gfx_cap && in_view && (s) == gfx_cap_surf))
u32 gfx_cap_surf;
void list_add(const Item *i);
static int rle_dim(u32 th, int *w, int *h) {
    u32 p = R32(th + 8);
    if (!p)
        return -1;
    *w = R16(p);
    *h = R16(p + 2);
    return res_id(p);
}
static int h_rle_full(void) {
    int w, h, id = rle_dim(R[ECX], &w, &h);
    if (id < 0)
        return -1;
    if (CAP(ARG(0))) {
        scene_sprite(id, ARG(1), ARG(2), w, h, 0, 0, 0);
        R[EAX] = 1;
        return 4;
    }
    op_tex(ARG(0), tex_res(id), ARG(1), ARG(2), w, h, 0, 0, 0, ~0u, BL_ALPHA);
    return -1;
}
static int h_rle_part(void) {
    int w, h, id = rle_dim(R[ECX], &w, &h);
    if (id < 0)
        return -1;
    if (CAP(ARG(0))) {
        scene_sprite(id, ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7));
        R[EAX] = 1;
        return 9;
    }
    op_tex(ARG(0), tex_res(id), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(8), ~0u, BL_ALPHA);
    return -1;
}
static int h_rle_clip(void) {
    int w, h, id = rle_dim(R[ECX], &w, &h);
    if (id < 0)
        return -1;
    if (CAP(ARG(0))) {
        scene_sprite(id, ARG(1), ARG(2), w, h, 0, 0, ARG(3));
        R[EAX] = 1;
        return 5;
    }
    op_tex(ARG(0), tex_res(id), ARG(1), ARG(2), w, h, 0, 0, ARG(4), ~0u, BL_ALPHA);
    return -1;
}
// B 类图形：形状内的画面按查色表变暗（半透明窗口、影子、置灰） → 换成真正的半透明黑
static u32 lut_col(u32 th) {
    u32 l = R32(th + 0xc);
    static struct {
        u32 l, c;
        int p;
    } C[64];
    static int n;
    for (int i = 0; i < n; i++)
        if (C[i].l == l && C[i].p == cur_pal)
            return C[i].c;
    double a = 1, b = 0;
    for (int i = 12; i < 240; i++) {
        int j = R8(l + i);
        for (int k = 0; k < 3; k++) {
            a += base_pal[i][k];
            b += base_pal[j][k];
        }
    }
    float f = (float)(b / a);
    if (f > 1)
        f = 1;
    u32 c = RGBA(0, 0, 0, (int)(255 * (1 - f)));
    if (n == 64)
        n = 0;
    C[n].l = l;
    C[n].p = cur_pal;
    C[n++].c = c;
    return c;
}
static void scene_dark(int id, int x, int y, int w, int h, int sx, int sy, int mode, u32 c) {
    Item i = { .kind = 0, .id = id, .x = x, .y = y, .w = w, .h = h, .sx = sx, .sy = sy, .mode = (mode & 0xff) | 0x100, .col = c };
    list_add(&i);
}
static int h_drk_full(void) {
    int w, h, id = rle_dim(R[ECX], &w, &h);
    if (id < 0)
        return -1;
    u32 c = lut_col(R[ECX]);
    if (CAP(ARG(0))) {
        scene_dark(id, ARG(1), ARG(2), w, h, 0, 0, 0, c);
        R[EAX] = 1;
        return 4;
    }
    op_tex(ARG(0), tex_res(id), ARG(1), ARG(2), w, h, 0, 0, 0, c, BL_ALPHA);
    return -1;
}
static int h_drk_part(void) {
    int w, h, id = rle_dim(R[ECX], &w, &h);
    if (id < 0)
        return -1;
    u32 c = lut_col(R[ECX]);
    if (CAP(ARG(0))) {
        scene_dark(id, ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), c);
        R[EAX] = 1;
        return 9;
    }
    op_tex(ARG(0), tex_res(id), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(8), c, BL_ALPHA);
    return -1;
}
static int h_drk_clip(void) {
    int w, h, id = rle_dim(R[ECX], &w, &h);
    if (id < 0)
        return -1;
    u32 c = lut_col(R[ECX]);
    if (CAP(ARG(0))) {
        scene_dark(id, ARG(1), ARG(2), w, h, 0, 0, ARG(3), c);
        R[EAX] = 1;
        return 5;
    }
    op_tex(ARG(0), tex_res(id), ARG(1), ARG(2), w, h, 0, 0, ARG(4), c, BL_ALPHA);
    return -1;
}
static int raw_id(u32 th, int *w, int *h) {
    u32 p = R32(th + 0x24);
    u32 q = R32(R32(th + 4) + 4);
    *w = R32(q + 0xc + th);
    *h = R32(q + 0x10 + th);
    return p ? res_id(p - 6) : -1;
}
static int h_raw_clip(void) {
    int w, h, id = raw_id(R[ECX], &w, &h);
    if (id < 0) {
        u32 s = R[ECX] + 8;
        if (surf_res(s) >= 0)
            id = surf_res(s);
    }
    if (id < 0)
        return -1;
    if (CAP(ARG(0))) {
        scene_sprite(id, ARG(1), ARG(2), w, h, 0, 0, ARG(3));
        R[EAX] = 1;
        return 5;
    }
    op_tex(ARG(0), tex_res(id), ARG(1), ARG(2), w, h, 0, 0, ARG(4), ~0u, BL_ALPHA);
    return -1;
}
static int h_raw_full(void) {
    int w, h, id = raw_id(R[ECX], &w, &h);
    if (id >= 0)
        op_tex(ARG(0), tex_res(id), ARG(1), ARG(2), w, h, 0, 0, 0, ~0u, BL_ALPHA);
    return -1;
}
static u32 surf_bits(u32 s, int *pitch) {
    int w, h;
    surf_dim(s, &w, &h);
    *pitch = (s16)R16(s + 0x11) * RS(s + 0x13);
    return 0;
}
static void op_blit(u32 src, u32 dst, int x, int y, int w, int h, int sx, int sy, int mode, u32 clip) {
    ov_note(dst, x, y, w, h);
    Mir *d = mir_get(dst);
    if (!d)
        return;
    int r = surf_res(src);
    Mir *s = mir_find(src);
    if (!s && r >= 0) {
        Tex *t = tex_res(r);
        if (w > t->w - sx)
            w = t->w - sx;
        op_tex(dst, t, x, y, w, h, sx, sy, clip, ~0u, mode ? BL_NONE : BL_ALPHA);
        return;
    }
    if (!s)
        return;
    if (w > s->w - sx)
        w = s->w - sx;
    if (h > s->h - sy)
        h = s->h - sy;
    float fx = sx, fy = sy;
    if (!cliprect(clip, &x, &y, &w, &h, &fx, &fy, d->w, d->h))
        return;
    if (s == d)
        return;
    target(d);
    q_state(0xffffffff, -2);
    q_quad(s->tex, x, y, w, h, fx / s->w, fy / s->h, (fx + w) / s->w, (fy + h) / s->h, ~0u, mode ? BL_NONE : BL_PREMUL);
    q_flush();
}
int mm_is(u32 surf), scene_minimap(int sx, int sy, int w, int h, GLuint *terr, GLuint *dark, float *uv);
int mm_rect(int *r);
static int h_sur_blit(void) {
    if (CAP(ARG(0))) {
        R[EAX] = 1;
        return 9;
    }
    if (mm_is(ARG(0)))
        return -1;
    if (mm_is(R[ECX])) {  // 小地图底图：原版的整块侧栏也从这张图重画，所以先照常贴侧栏，再在小地图的位置放高清缩图
        extern int ov_off;
        int x = ARG(1), y = ARG(2), w = ARG(3), h = ARG(4), sx = ARG(5), sy = ARG(6), r[4];
        GLuint a, b;
        float uv[4];
        if (!mm_rect(r)) {
            op_blit(R[ECX], ARG(0), x, y, w, h, sx, sy, ARG(7), ARG(8));
            return -1;
        }
        if (sx != r[0] || sy != r[1] || w != r[2] || h != r[3]) {
            op_blit(R[ECX], ARG(0), x, y, w, h, sx, sy, ARG(7), ARG(8));
            if (sx > r[0] || sy > r[1] || sx + w < r[0] + r[2] || sy + h < r[1] + r[3])
                return -1;
            x += r[0] - sx;
            y += r[1] - sy;
        }
        if (!ov_off && scene_minimap(r[0], r[1], r[2], r[3], &a, &b, uv)) {
            Mir *m = mir_get(ARG(0));
            if (m) {
                q_flush();
                target(m);
                q_quad(a, x, y, r[2], r[3], uv[0], uv[1], uv[2], uv[3], ~0u, BL_NONE);
                q_quad(b, x, y, r[2], r[3], uv[0], uv[1], uv[2], uv[3], ~0u, BL_ALPHA);
            }
        }
        return -1;
    }
    if (ARG(3) == 1 && ARG(4) == 1 && !mir_find(R[ECX])) {
        u32 s = R[ECX], bits = R32(s + 0x1c);
        int pit;
        surf_bits(s, &pit);
        Mir *m = mir_get(ARG(0));
        if (m && bits) {
            target(m);
            q_quad(white_tex, RS(R[ESP] + 8), RS(R[ESP] + 12), 1, 1, 0, 0, 1, 1, pc(R8(bits + ARG(6) * pit + ARG(5))), BL_NONE);
        }
        return -1;
    }
    op_blit(R[ECX], ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8));
    return -1;
}
u32 gfx_col(int i) {
    return pc(i);
}
static int h_fill(void) {
    u32 s = R[ECX];
    if (CAP(s)) {
        scene_other(0, pc(ARG(0)), ARG(1), ARG(2), ARG(3), ARG(4));
        return 5;
    }
    Mir *m = mir_get(s);
    int x = ARG(1), y = ARG(2), w = ARG(3), h = ARG(4);
    float a = 0, b = 0;
    if (m && cliprect(0, &x, &y, &w, &h, &a, &b, m->w, m->h)) {
        target(m);
        q_quad(white_tex, x, y, w, h, 0, 0, 1, 1, pc(ARG(0)), BL_NONE);
    }
    return -1;
}
// 小地图上的视野框：位置精确到三分之一像素，线宽一个原版像素
void gfx_box(u32 s, const float *b, const float *cl, int c) {
    Mir *m = mir_get(s);
    if (!m)
        return;
    float x0 = floorf(b[0] * 3 + .5f) / 3, y0 = floorf(b[1] * 3 + .5f) / 3, x1 = floorf((b[0] + b[2]) * 3 + .5f) / 3,
          y1 = floorf((b[1] + b[3]) * 3 + .5f) / 3;
    if (x0 < cl[0])
        x0 = cl[0];
    if (y0 < cl[1])
        y0 = cl[1];
    if (x1 > cl[0] + cl[2])
        x1 = cl[0] + cl[2];
    if (y1 > cl[1] + cl[3])
        y1 = cl[1] + cl[3];
    if (x1 - x0 < 2 || y1 - y0 < 2)
        return;
    target(m);
    u32 k = pc(c);
    q_quad(white_tex, x0, y0, x1 - x0, 1, 0, 0, 1, 1, k, BL_NONE);
    q_quad(white_tex, x0, y1 - 1, x1 - x0, 1, 0, 0, 1, 1, k, BL_NONE);
    q_quad(white_tex, x0, y0, 1, y1 - y0, 0, 0, 1, 1, k, BL_NONE);
    q_quad(white_tex, x1 - 1, y0, 1, y1 - y0, 0, 0, 1, 1, k, BL_NONE);
}
static int h_clear(void) {
    u32 s = R[ECX];
    Mir *m = mir_get(s);
    if (m) {
        target(m);
        q_quad(white_tex, 0, 0, m->w, m->h, 0, 0, 1, 1, pc(ARG(0)), BL_NONE);
    }
    return -1;
}
static int h_line(void) {
    u32 s = R[ECX];
    int x0 = ARG(1), y0 = ARG(2), x1 = ARG(3), y1 = ARG(4);
    if (CAP(s)) {
        scene_other(1, pc(ARG(0)), x0, y0, x1, y1);
        return 6;
    }
    Mir *m = mir_get(s);
    if (m) {
        target(m);
        float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
        if (l < 1)
            l = 1;
        float nx = -dy / l * .5f, ny = dx / l * .5f;
        float p[24] = { x0 + .5f + nx, y0 + .5f + ny, 0, 0, x1 + .5f + nx, y1 + .5f + ny, 0, 0,
                        x0 + .5f - nx, y0 + .5f - ny, 0, 0, x0 + .5f - nx, y0 + .5f - ny, 0, 0,
                        x1 + .5f + nx, y1 + .5f + ny, 0, 0, x1 + .5f - nx, y1 + .5f - ny, 0, 0 };
        u32 c[6];
        for (int i = 0; i < 6; i++)
            c[i] = pc(ARG(0));
        q_tri(white_tex, p, c, 6, BL_ALPHA);
    }
    return -1;
}
static int h_pixel(void) {
    u32 s = R[ECX];
    if (CAP(s)) {
        scene_other(0, pc(ARG(0)), ARG(1), ARG(2), 1, 1);
        return 3;
    }
    if (mm_is(s))
        return -1;
    Mir *m = mir_get(s);
    if (m) {
        target(m);
        q_quad(white_tex, (s32)ARG(1), (s32)ARG(2), 1, 1, 0, 0, 1, 1, pc(ARG(0)), BL_NONE);
    }
    return -1;
}
static int h_screen(void) {
    if (cap_cursor)
        return -1;
    op_blit(R[ECX], 1, ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), 1, 0);
    return -1;
}
static int h_load(void) {
    u32 s = R[ECX] + 8;
    int id = res_id(ARG(0));
    int k;
    for (k = 0; k < nsres; k++)
        if (sres[k].s == s)
            break;
    if (k == nsres) {
        if (nsres == 512) {
            memmove(sres, sres + 256, 256 * sizeof sres[0]);
            nsres = 256;
            k = 256;
        }
        nsres++;
    }
    sres[k].s = s;
    sres[k].id = id;
    Mir *m = mir_find(s);
    if (m) {
        if (m->tex) {
            q_flush();
            glDeleteTextures(1, &m->tex);
            glDeleteFramebuffers(1, &m->fbo);
        }
        cur_target = NULL;
        *m = mir[--nmir];
    }
    return -1;
}
// 文字：按原版字模的位置与大小，换成高清字
GLuint font_tex;
static int f_cell, f_em, f_pad, f_cols, f_n, f_rows;
static float f_adv[95], f_bb[95][4];
static u32 tx_ch;
static int tx_font;
static void font_load(void) {
    long l;
    u8 *z = pak_get("x/font", &l);
    if (!z)
        return;
    u32 *h = (u32 *)z;
    f_cell = h[0];
    f_em = h[1];
    f_pad = h[2];
    f_cols = h[3];
    f_n = h[4];
    f_rows = h[5];
    memcpy(f_adv, z + 32, 380);
    memcpy(f_bb, z + 412, 1520);
    int w, H, c;
    u8 *d = stbi_load_from_memory(z + 1932, l - 1932, &w, &H, &c, 1);
    if (!d)
        return;
    glGenTextures(1, &font_tex);
    glBindTexture(GL_TEXTURE_2D, font_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, H, 0, GL_RED, GL_UNSIGNED_BYTE, d);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    labels_font(d, w);
}
static int f_index(u32 ch) {
    int a = ch & 255, b = ch >> 8 & 255;
    if (!b && a >= 0x20 && a < 0x7f)
        return a - 0x20;
    if (b < 0xa1 || b > 0xfe)
        return -1;
    if (a >= 0xa1 && a <= 0xa9)
        return 95 + (a - 0xa1) * 94 + b - 0xa1;
    if (a >= 0xb0 && a <= 0xf7)
        return 95 + 9 * 94 + (a - 0xb0) * 94 + b - 0xa1;
    return -1;
}
// 中英文共用游戏逻辑和存档。只在一段文字即将绘制时查表，原程序照常排版、裁切和计算鼠标位置。
static struct {
    const char *key, *text;
} words[1024];
static int word_count, mk_trace, drawn, original_n, advisers;
static const char *translated;
static void read_words(void) {
    long len;
    const char *p = (const char *)pak_get("en/text", &len);
    if (!p)
        return;
    const char *end = p + len;
    for (word_count = 0; p < end && word_count < 1024; word_count++) {
        const char *q = memchr(p, 0, end - p);
        if (!q)
            break;
        const char *e = memchr(q + 1, 0, end - (q + 1));
        if (!e)
            break;
        words[word_count].key = p;
        words[word_count].text = q + 1;
        p = e + 1;
    }
    h_log("English text: %d entries\n", word_count);
}
static const char *lookup(const char *s) {
    int lo = 0, hi = word_count;
    while (lo < hi) {
        int m = (lo + hi) / 2;
        int diff = strcmp(s, words[m].key);
        if (!diff)
            return words[m].text;
        if (diff < 0)
            hi = m;
        else
            lo = m + 1;
    }
    return NULL;
}
static const char *translate(const char *s) {
    char key[1024];
    static char result[1024];
    int k = 0, han = 0;
    for (; *s; s++) {
        if ((u8)*s <= 32)
            continue;
        if (k >= (int)sizeof key - 1)
            return NULL;
        key[k++] = *s;
        han |= (u8)*s >= 0xa1;
    }
    if (!han)
        return NULL;
    key[k] = 0;
    original_n = k;
    const char *t = lookup(key);
    if (t)
        return t;
    // 费用、射速、倒计时等包含本局数值，不能将它们固定在翻译表内。
    int r = 0;
    for (int i = 0; i < k;) {
        if ((u8)key[i] < 127) {
            if (r + 1 >= (int)sizeof result)
                return NULL;
            result[r++] = key[i++];
            continue;
        }
        // 从长到短匹配，保留“装备:火神 II”中的级别后缀，区分“虎”和“虎…”等名称。
        int j = k;
        t = NULL;
        for (; j > i; j--) {
            char next = key[j];
            key[j] = 0;
            t = lookup(key + i);
            key[j] = next;
            if (t)
                break;
        }
        if (!t || r + strlen(t) + 3 >= sizeof result)
            return NULL;
        if (r && result[r-1] != ' ')
            result[r++] = ' ';
        strcpy(result + r, t);
        r += (int)strlen(t);
        if (j < k && key[j] != ':')
            result[r++] = ' ';
        i = j;
    }
    result[r] = 0;
    return result;
}
// 原程序偶尔用系统对话框而非游戏字体显示错误。SDL 需要 UTF-8。
const char *game_message(const char *s) {
    const char *en = game_english ? translate(s) : NULL;
    if (en)
        return en;
    static char buf[1536];
    long len;
    const u16 *map = (const u16 *)pak_get("x/unicode", &len);
    size_t n = 0;
    while (*s && n + 4 <= sizeof buf) {
        int a = (u8)*s++;
        if (a < 128) {
            buf[n++] = (char)a;
            continue;
        }
        int j = *s ? f_index(a | (u8)*s++ << 8) : -1;
        int ch = map && j >= 0 && j < len / 2 && map[j] ? map[j] : 0xfffd;
        if (ch < 0x800)
            buf[n++] = (char)(0xc0 | ch >> 6);
        else {
            buf[n++] = (char)(0xe0 | ch >> 12);
            buf[n++] = (char)(0x80 | ((ch >> 6) & 63));
        }
        buf[n++] = (char)(0x80 | (ch & 63));
    }
    buf[n] = 0;
    return buf;
}
static int h_string(void) {
    const char *s = S(ARG(0));
    translated = translate(s);
    advisers = R32(R[ESP]) == 0x4203dd;
    drawn = 0;
    if (mk_trace)
        h_log("string %x f=%d x=%d y=%d [%s]: %s\n", R32(R[ESP]), R32(R[ECX] + 28), ARG(1), ARG(2),
              translated ? translated : "-", s);
    return -1;
}
static int h_char(void) {
    u32 p = R[ECX];
    tx_ch = ARG(0) & 0xffff;
    tx_font = R32(p + 0x1c);
    return -1;
}
// 计算高清字的矩形与贴图坐标 → q[8]
static int glyph8;
static int glyph_quad(u32 g, u32 ch, int x, int y, float *q) {
    int i = f_index(ch);
    if (i < 0 || !font_tex)
        return 0;
    int w = R32(g + 4), h = R32(g + 8);
    float em_x, em_y, X, Y;
    if (i >= 95) {
        em_x = w;
        em_y = h;
        X = x;
        Y = y;
    } else {
        u32 bits = R32(g + 0x1c);
        int st = (w + 7) / 8, x0 = 99, y0 = 99, x1 = -1, y1 = -1;
        for (int r = 0; r < h; r++)
            for (int c = 0; c < w; c++)
                if (glyph8 ? R8(bits + r * R32(g + 0x20) + c) : R8(bits + r * st + c / 8) >> (7 - c % 8) & 1) {
                    if (c < x0)
                        x0 = c;
                    if (c > x1)
                        x1 = c;
                    if (r < y0)
                        y0 = r;
                    if (r > y1)
                        y1 = r;
                }
        if (x1 < 0)
            return 0;
        float *b = f_bb[i], bw = b[2] - b[0], bh = b[3] - b[1], iw = x1 + 1 - x0, ih = y1 + 1 - y0;
        static float last = 14;
        int an = (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
        em_y = an ? ih / bh : last;
        if (an)
            last = em_y;
        em_x = iw / bw;
        if (em_x > em_y * 1.18f)
            em_x = em_y * 1.18f;
        if (em_x < em_y * .72f)
            em_x = em_y * .72f;
        X = x + (x0 + x1 + 1) * .5f - (b[0] + b[2]) * .5f * em_x;
        Y = y + (y0 + y1 + 1) * .5f - (b[1] + b[3]) * .5f * em_y;
    }
    float px = em_x * f_pad / f_em, py = em_y * f_pad / f_em;
    q[0] = X - px;
    q[1] = Y - py;
    q[2] = em_x + 2 * px;
    q[3] = em_y + 2 * py;
    float cu = 1.f / f_cols, cv = 1.f / f_rows;
    q[4] = (i % f_cols) * cu;
    q[5] = (i / f_cols) * cv;
    q[6] = q[4] + cu;
    q[7] = q[5] + cv;
    return 1;
}
static void quad_clip(u32 dst, GLuint t, const float *q, u32 clip, u32 col, int bl) {
    Mir *m = mir_get(dst);
    if (!m)
        return;
    float a0 = 0, b0 = 0, a1 = m->w, b1 = m->h, x0 = q[0], y0 = q[1], x1 = q[0] + q[2], y1 = q[1] + q[3], u0 = q[4], v0 = q[5],
          u1 = q[6], v1 = q[7];
    if (clip) {
        int p = RS(clip), r = RS(clip + 4);
        if (p > a0)
            a0 = p;
        if (r > b0)
            b0 = r;
        if (p + RS(clip + 8) < a1)
            a1 = p + RS(clip + 8);
        if (r + RS(clip + 12) < b1)
            b1 = r + RS(clip + 12);
    }
    float X0 = x0 > a0 ? x0 : a0, Y0 = y0 > b0 ? y0 : b0, X1 = x1 < a1 ? x1 : a1, Y1 = y1 < b1 ? y1 : b1;
    if (X0 >= X1 || Y0 >= Y1)
        return;
    float ku = (u1 - u0) / (x1 - x0), kv = (v1 - v0) / (y1 - y0);
    target(m);
    q_quad(t, X0, Y0, X1 - X0, Y1 - Y0, u0 + (X0 - x0) * ku, v0 + (Y0 - y0) * kv, u0 + (X1 - x0) * ku, v0 + (Y1 - y0) * kv, col,
           bl);
}
void list_add(const Item *i);
// 用同一张高清字库按字宽绘制译文。标题居中，任务正文沿用原来的提示框。
static void english_text(u32 dst, u32 clip, float x, float y, float h, u32 fg) {
    int mission = strchr(translated, '\n') != NULL;
    float z = mission ? 13 : h, width = original_n * h * .55f + 5;
    if (in_battle && y >= 225 && y <= 230 && x >= view_w - 160 && x < view_w - 150)
        width = 144;
    else if (advisers)
        width = 575;
    else if (mission)
        width = 195;
    else if (width < 48)
        width = 48;
    int row = 0;
    for (const char *s = translated; *s; row++) {
        const char *e = s;
        float em = 0;
        while (*e && *e != '\n') {
            if (*e >= 32 && *e < 127)
                em += f_adv[*e - 32];
            e++;
        }
        float sx = em * z > width ? width / em : z;
        float px = x, py = y + row * 16.f;
        u32 color = fg;
        if (advisers || (mission && !row))
            px += (width - em * sx) * .5f;
        if (mission)
            color = row ? RGBA(222, 228, 230, 255) : RGBA(255, 208, 89, 255);
        if (!mission && !advisers && !in_battle && tx_font == 16)
            px += (original_n * h * .5f - em * sx) * .5f;
        for (; s < e; s++) {
            int i = *s - 32;
            if (i < 0 || i >= 95)
                continue;
            if (i) {
                float pad = (float)f_pad / f_em, u = (float)(i % f_cols) / f_cols, v = (float)(i / f_cols) / f_rows;
                float q[] = {px - sx * pad, py - z * pad, sx * (1 + 2 * pad), z * (1 + 2 * pad),
                             u, v, u + 1.f / f_cols, v + 1.f / f_rows};
                if (CAP(dst)) {
                    Item item = { .kind = 4, .col = color };
                    memcpy(item.q, q, sizeof q);
                    list_add(&item);
                } else {
                    quad_clip(dst, font_tex, q, clip, color, BL_SDF);
                }
            }
            px += f_adv[i] * sx;
        }
        if (*s)
            s++;
    }
}
static int h_glyph(void) {
    u32 g = R[ECX], dst = ARG(0), clip = ARG(3);
    int x = ARG(1), y = ARG(2);
    u32 fg = pc(R8(g + 12)), bg = pc(R8(g + 16));
    int fl = R8(g + 24);
    if (translated && font_tex) {
        if (!drawn)
            english_text(dst, clip, x, y, R32(g + 8), fg);
        drawn = 1;
        return CAP(dst) ? 4 : -1;
    }
    float q[8];
    int ok = glyph_quad(g, tx_ch, x, y, q);
    if (CAP(dst)) {
        if (ok) {
            Item i = { .kind = 4, .col = fg };
            memcpy(i.q, q, 32);
            if (fl & 1) {
                Item b = { .kind = 2, .x = x, .y = y, .w = R32(g + 4), .h = R32(g + 8), .col = bg };
                list_add(&b);
            }
            list_add(&i);
        }
        return 4;
    }
    if (fl & 1) {
        float r[8] = { x, y, R32(g + 4), R32(g + 8), 0, 0, 1, 1 };
        quad_clip(dst, white_tex, r, clip, bg, BL_NONE);
    }
    if (ok) {
        quad_clip(dst, font_tex, q, clip, fg, BL_SDF);
    }
    return -1;
}
static int h_glyph_8(void) {
    glyph8 = 1;
    int r = h_glyph();
    glyph8 = 0;
    return r;
}
// ---- 清单 ----
extern int in_battle;
int in_view, cap_cursor;
static Item cur_it[512];
static int ncur, cur_mx, cur_my, cur_type;
void list_add(const Item *i) {
    if (cap_cursor) {
        if (ncur < 512)
            cur_it[ncur++] = *i;
    } else
        scene_add(i);
}
void item_draw(const Item *a, float ox, float oy) {
    u32 ic = a->mode & 0x100 ? a->col : ~0u;
    if (a->kind == 0) {
        Tex *t = tex_res(a->id);
        if (!t->id)
            return;
        float W = t->aw / t->k, H = t->ah / t->k, x = a->x + ox, y = a->y + oy;
        if (a->sx == 0 && a->sy == 0 && a->w >= t->w && a->h >= t->h) {
            q_quad(t->id, x + t->ox, y + t->oy, W, H, 0, 0, 1, 1, ic, BL_ALPHA);
            return;
        }
        float p = a->sx - t->ox, r = a->sy - t->oy;
        q_quad(t->id, x, y, a->w, a->h, p / W, r / H, (p + a->w) / W, (r + a->h) / H, ic, BL_ALPHA);
    } else if (a->kind == 2)
        q_quad(white_tex, a->x + ox, a->y + oy, a->w, a->h, 0, 0, 1, 1, a->col, BL_ALPHA);
    else if (a->kind == 3) {
        float t = 1.2f;
        int X0 = a->x < a->w ? a->x : a->w, X1 = a->x + a->w - X0, Y0 = a->y < a->h ? a->y : a->h, Y1 = a->y + a->h - Y0;
        q_quad(white_tex, X0 + ox, Y0 + oy, X1 - X0 + t, Y1 - Y0 + t, 0, 0, 1, 1, a->col, BL_ALPHA);
    } else if (a->kind == 4)
        q_quad(font_tex, a->q[0] + ox, a->q[1] + oy, a->q[2], a->q[3], a->q[4], a->q[5], a->q[6], a->q[7], a->col, BL_SDF);
}
// 鼠标指针：游戏照常决定指针形状，由宿主在真实鼠标位置画出来（不受游戏步长影响）
static int h_cursor(void) {
    static int inside;
    if (inside)
        return -1;
    u32 t = R[ECX], a[1] = { ARG(0) };
    cur_type = R32(t + 0x18c);
    int world = cur_type == 0x28 && in_battle;
    inside = 1;
    if (world) {
        in_view = 1;
        scene_layer(30);
    } else {
        ncur = 0;
        cap_cursor = 1;
        cur_mx = RS(t + 0x184);
        cur_my = RS(t + 0x188);
    }
    cpu_call(0x488b80, 1, a);
    if (world) {
        in_view = 0;
        ncur = 0;
    } else
        cap_cursor = 0;
    inside = 0;
    return 1;
}
static int h_cursor_copy(void) {
    return 2;
}
// 原版会先存下指针下面的一小块画面、画完再贴回去；指针改由宿主画，存/贴都必须跳过，否则旧画面会在侧栏里留下黑块
static int h_cursor_save(void) {
    return 1;
}
void cursor_draw(float x, float y, float s) {
    extern int cursor_hide;
    if (cursor_hide)
        return;
    // 与选框使用同一条像素取整规则，避免 150% 等比例下的半像素被光栅化到另一侧。
    x = floorf(x + .5f);
    y = floorf(y + .5f);
    static u32 c0;
    for (int i = 0; i < ncur; i++) {
        Item a = cur_it[i];
        a.x -= cur_mx;
        a.y -= cur_my;
        a.q[0] -= cur_mx;
        a.q[1] -= cur_my;
        if (a.kind == 3) {
            a.w -= cur_mx;
            a.h -= cur_my;
        }
        if (a.kind == 0) {
            Tex *t = tex_res(a.id);
            if (!t->id)
                continue;
            // 两种箭头的尖端在纹理左上角。原版的 (-1,-1) 在高清屏会被放大，导致尖端偏离框角。
            if (a.id == 360 || a.id == 361)
                a.x = a.y = 0;
            q_quad(t->id, x + (a.x + t->ox) * s, y + (a.y + t->oy) * s, t->aw / t->k * s, t->ah / t->k * s, 0, 0, 1, 1, ~0u,
                   BL_ALPHA);
        } else if (a.kind == 2)
            q_quad(white_tex, x + a.x * s, y + a.y * s, a.w * s, a.h * s, 0, 0, 1, 1, a.col, BL_ALPHA);
        else if (a.kind == 4)
            q_quad(font_tex, x + a.q[0] * s, y + a.q[1] * s, a.q[2] * s, a.q[3] * s, a.q[4], a.q[5], a.q[6], a.q[7], a.col,
                   BL_SDF);
    }
}
int cursor_hide;
static void set_pal_(void) {}
static void set_pal(const u8 *p) {
    for (int i = 0; i < 256; i++) {
        base_pal[i][0] = p[4 * i + 2];
        base_pal[i][1] = p[4 * i + 1];
        base_pal[i][2] = p[4 * i];
        pal32[i] = p[4 * i + 2] | (p[4 * i + 1] << 8) | (p[4 * i] << 16);
    }
}
static int h_pal(void) {
    u32 d = R32(ARG(0) + 4);
    static const int L[] = { 2,      505812, 900010, 900011, 900020, 900021, 900022, 900023, 900100,
                             900101, 900110, 900111, 900112, 900113, 900114, 900115, 900121, 900122,
                             900123, 900124, 900125, 900126, 900127, 900128, 900129, 900130 };
    int best = 2, be = 1 << 30;
    for (int i = 0; i < 26; i++) {
        u32 n;
        u8 *q = res_ptr(L[i], &n);
        if (!q)
            continue;
        int e = 0;
        for (int k = 40; k < 984; k++)
            if ((k & 3) != 3) {
                int x = R8(d + k) - q[k];
                e += x < 0 ? -x : x;
            }
        if (e < be) {
            be = e;
            best = L[i];
        }
    }
    cur_pal = best;
    set_pal(PTR(d));
    if (log_on)
        h_log("palette %d err %d\n", best, be);
    return -1;
}
void gfx_hooks(void) {
    mk_trace = getenv("MKTRACE") != NULL;
    if (game_english) {
        read_words();
        cpu_hook(0x479740, h_string);
    }
    cpu_hook(0x483bb0, h_pal);
    cpu_hook(0x488b80, h_cursor);
    cpu_hook(0x488f60, h_cursor_copy);
    cpu_hook(0x488920, h_cursor_save);
    cpu_hook(0x488a10, h_cursor_save);
    cpu_hook(0x488b00, h_cursor_save);
    cpu_hook(0x488b30, h_cursor_save);
    cpu_hook(0x48aca0, h_rle_full);
    cpu_hook(0x48ad90, h_rle_part);
    cpu_hook(0x48afd0, h_rle_clip);
    cpu_hook(0x48b260, h_drk_full);
    cpu_hook(0x48b360, h_drk_part);
    cpu_hook(0x48b5a0, h_drk_clip);
    cpu_hook(0x48a990, h_raw_clip);
    cpu_hook(0x48a850, h_raw_full);
    cpu_hook(0x48bc10, h_sur_blit);
    cpu_hook(0x48b870, h_fill);
    cpu_hook(0x48b7d0, h_clear);
    cpu_hook(0x48c3d0, h_line);
    cpu_hook(0x48bba0, h_pixel);
    cpu_hook(0x48dc70, h_screen);
    cpu_hook(0x48a780, h_load);
    cpu_hook(0x4795f0, h_char);
    cpu_hook(0x425970, h_glyph);
    cpu_hook(0x4253b0, h_glyph_8);
}
void gfx_repack(void) {  // 高清图刚做好：重新扫描资源包，丢掉已载入的贴图
    pak_open();
    for (int i = 0; i < tcap; i++)
        if (te[i].t.st == 1 && te[i].t.id) {
            glDeleteTextures(1, &te[i].t.id);
            tex_bytes -= te[i].t.bytes;
            memset(&te[i].t, 0, sizeof te[i].t);
        }
}
void gfx_base_pal(void) {  // 游戏的基本调色板（装入 Res00.dll 之后）
    u32 l;
    u8 *p = res_ptr(2, &l);
    if (p)
        set_pal(p);
}
void gfx_init(void) {
    pak_open();
    font_load();
    u32 w = ~0u;
    white_tex = tex_make(1, 1, &w, 0, 0);
    q_pr = gl_prog(
        "quad",
        "uniform vec4 xf; in vec2 a0; in vec2 a1; in vec4 a2; out vec2 uv; out vec4 c; void main(){ "
        "gl_Position=vec4(a0*xf.xy+xf.zw,0,1); uv=a1; c=a2; }",
        "uniform sampler2D t; uniform int sm; uniform float lb; in vec2 uv; in vec4 c; out vec4 o; void main(){ if(sm==2){ float "
        "d=texture(t,uv).r; float w=max(fwidth(d)*.75,.02); float a=smoothstep(.5-w,.5+w,d), e=smoothstep(.16,.46,d)*.75; "
        "o=vec4(c.rgb*(a+(1.-a)*.04),max(a,e)*c.a); return; } o=texture(t,uv,lb)*c; if(sm==1) o=vec4(1,1,1,o.a); }");
    u_xf = glGetUniformLocation(q_pr, "xf");
    u_sm = glGetUniformLocation(q_pr, "sm");
    u_lb = glGetUniformLocation(q_pr, "lb");
    glGenVertexArrays(1, &q_vao);
    glBindVertexArray(q_vao);
    glGenBuffers(1, &q_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, q_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(V2), 0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(V2), (void *)8);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(V2), (void *)16);
}
static float fade(void) {
    double a = 0, b = 0;
    for (int i = 10; i < 246; i++) {
        u32 q = dd_pal[i];
        a += (q & 255) + ((q >> 8) & 255) + ((q >> 16) & 255);
        b += base_pal[i][0] + base_pal[i][1] + base_pal[i][2];
    }
    float f = b ? a / b : 1;
    return f > .97f && f < 1.03f ? 1 : f > 1.5f ? 1.5f : f;
}
// 宿主自己的文字（只用 ASCII）
static float glyph(float x, float y, float sz, int i, int wide, u32 col) {
    float p = sz * f_pad / f_em, c = sz + 2 * p, cu = 1.f / f_cols, cv = 1.f / f_rows, u = (i % f_cols) * cu,
          v = (i / f_cols) * cv;
    if (i && col)
        q_quad(font_tex, x - p, y - p, c, c, u, v, u + cu, v + cv, col, BL_SDF);
    return x + (wide ? sz * 1.06f : f_adv[i] * sz);
}
float gfx_text(float x, float y, float sz, const char *s, u32 col) {
    if (!font_tex)
        return x;
    for (; *s; s++) {
        int i = (u8)*s - 32;
        if ((u8)*s >= 0xa1 && s[1]) {
            i = f_index((u8)s[0] | (u8)s[1] << 8);
            s++;
            if (i >= 0)
                x = glyph(x, y, sz, i, 1, col);
        } else if (i >= 0 && i < 95)
            x = glyph(x, y, sz, i, 0, col);
    }
    return x;
}
float gfx_utf8(float x, float y, float sz, const char *str, u32 col) {
    static u16 *map;  // 字库里第 i 个字的 Unicode 编码
    static long nmap;
    if (!map && (map = (u16 *)pak_get("x/unicode", &nmap)))
        nmap /= 2;
    for (const u8 *s = (const u8 *)str; *s;) {
        int c = *s++;
        if (c >= 0xe0 && s[0] && s[1]) {
            c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63);
            s += 2;
        } else if (c >= 0xc0 && s[0])
            c = (c & 31) << 6 | (*s++ & 63);
        c = c == 0xb7 ? 0x30fb : c == 0x2014 ? 0x2015 : c;  // 间隔号、破折号在 GB2312 对照表里是另一个编码
        if (c >= 32 && c < 127)
            x = glyph(x, y, sz, c - 32, 0, col);
        else
            for (long i = 95; i < nmap; i++)
                if (map[i] == c) {
                    x = glyph(x, y, sz, (int)i, 1, col);
                    break;
                }
    }
    return x;
}
void gfx_untarget(void) {
    q_flush();
    cur_target = NULL;
}
GLuint gfx_prim(int *w, int *h) {
    Mir *m = mir_find(1);
    if (!m)
        return 0;
    q_flush();
    *w = m->w;
    *h = m->h;
    return m->tex;
}
float gfx_fade(void) {
    static float cur = 1;
    static double lt;
    float t = dd_bpp == 8 ? fade() : 1;
    double dt = now_s - lt;
    lt = now_s;
    if (dt < 0 || dt > .3)
        dt = .3;
    float d = t - cur, m = (float)dt * 3.2f;
    cur = t < .02f && cur > .35f ? t : d > m ? cur + m : d < -m ? cur - m : t;
    return cur;
}
void gfx_tick(void) {
    frame_no++;
    tex_sweep();
}
static u32 mul_a(u32 c, float a) {
    return RGBA((u8)((c & 255) * a), (u8)((c >> 8 & 255) * a), (u8)((c >> 16 & 255) * a), 255);
}
// 宽屏两侧：用画面自身的模糊放大版铺底，免得出现生硬的黑边
static GLuint bl_t[3], bl_f[3];
static void backdrop(Mir *m, int ww, int wh, u32 col) {
    static const int BW[3] = { 480, 120, 36 }, BH[3] = { 360, 90, 27 };
    if (!bl_t[0])
        for (int i = 0; i < 3; i++) {
            bl_t[i] = tex_make(BW[i], BH[i], NULL, 0, 1);
            glGenFramebuffers(1, &bl_f[i]);
            glBindFramebuffer(GL_FRAMEBUFFER, bl_f[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bl_t[i], 0);
        }
    GLuint src = m->tex;
    for (int i = 0; i < 3; i++) {
        q_begin(bl_f[i], BW[i], BH[i], 0, 0, 1, 1);
        float ou = .25f / BW[i], ov = .25f / BH[i];
        for (int k = 0; k < 4; k++)
            q_quad(src, 0, 0, 1, 1, k & 1 ? ou : -ou, k & 2 ? ov : -ov, 1 + (k & 1 ? ou : -ou), 1 + (k & 2 ? ov : -ov),
                   RGBA(255, 255, 255, 255 / (k + 1)), k ? BL_ALPHA : BL_NONE);
        q_flush();
        src = bl_t[i];
    }
    q_begin(0, ww, wh, 0, wh, ww, 0);
    float s = (float)wh / 3, W = 4 * s, e = (ww - W) / 2;
    u32 k0 = mul_a(col, 1), k1 = mul_a(col, .15f);
    for (int sd = 0; sd < 2; sd++) {
        float xi = sd ? ww - e : e, xo = sd ? ww : 0, ui = sd ? .985f : .015f, uo = sd ? .80f : .20f;
        float P[24] = { xi, 0, ui, .02f, xo, 0, uo, .02f, xi, wh, ui, .98f, xi, wh, ui, .98f, xo, 0, uo, .02f, xo, wh, uo, .98f };
        u32 C[6] = { k0, k1, k0, k0, k1, k1 };
        q_tri(bl_t[2], P, C, 6, BL_NONE);
    }
    q_flush();
}
void gfx_frame(int ww, int wh) {  // 普通界面（菜单、简报）：4:3 画面居中
    q_flush();
    cur_target = NULL;
    Mir *m = mir_find(1);
    q_begin(0, ww, wh, 0, wh, ww, 0);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!m)
        return;
    float s = (float)wh / m->h;
    if (m->w * s > ww)
        s = (float)ww / m->w;
    float w = m->w * s, h = m->h * s;
    int f = (int)(gfx_fade() * 255);
    if (f > 255)
        f = 255;
    if (w < ww - 8) {
        int g = f * 3 / 5;
        backdrop(m, ww, wh, RGBA(g, g, g, 255));
        q_begin(0, ww, wh, 0, wh, ww, 0);
        float e = wh * .045f;
        u32 k0 = RGBA(0, 0, 0, 170), k1 = RGBA(0, 0, 0, 0);
        for (int sd = 0; sd < 2; sd++) {
            float x0 = sd ? (ww + w) / 2 : (ww - w) / 2, x1 = sd ? x0 + e : x0 - e;
            float P[24] = { x0, 0, 0, 0, x1, 0, 0, 0, x0, wh, 0, 0, x0, wh, 0, 0, x1, 0, 0, 0, x1, wh, 0, 0 };
            u32 C[6] = { k0, k1, k0, k0, k1, k1 };
            q_tri(white_tex, P, C, 6, BL_ALPHA);
        }
    }
    q_quad(m->tex, (ww - w) / 2, (wh - h) / 2, w, h, 0, 0, 1, 1, RGBA(f, f, f, 255), BL_NONE);
    extern float host_mx, host_my;
    cursor_draw(host_mx, host_my, s);
    q_flush();
    cur_target = NULL;
}

void gfx_dump(const char *n) {
    q_flush();
    for (int i = 0; i < nmir; i++)
        if (mir[i].s == 1 || mir[i].w > 500) {
            int w = mir[i].w * mir_k, h = mir[i].h * mir_k;
            u8 *d = malloc(w * h * 3);
            glBindFramebuffer(GL_FRAMEBUFFER, mir[i].fbo);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, d);
            char p[300];
            snprintf(p, 300, "%s/%s%s.ppm", getenv("SHOTS") ? getenv("SHOTS") : "/tmp", n, mir[i].s == 1 ? "" : "_m");
            FILE *f = fopen(p, "wb");
            fprintf(f, "P6\n%d %d\n255\n", w, h);
            fwrite(d, 1, w * h * 3, f);
            fclose(f);
            free(d);
            cur_target = NULL;
            h_log("mirror %x %dx%d -> %s\n", mir[i].s, w, h, n);
        }
}

// 战场上方的文字层平时是空的：空的时候不清、不搬、不合成，省下每帧三次整屏操作
void gfx_ov_clear(u32 s, int w, int h) {
    Mir *m = mir_get(s);
    if (!m || (sclean && sclean_s == s))
        return;
    target(m);
    q_quad(white_tex, 0, 0, w, h, 0, 0, 1, 1, 0, BL_NONE);
    sclean = 1;
    sclean_s = s;
}
int gfx_view_clean(void) {
    return vclean;
}
static void vtouch(float x, float y, float w, float h) {
    if (!(vclean | sclean) || !cur_target || x > view_w - 160.1f || y > view_h - 32.1f || x + w < .1f || y + h < .1f)
        return;
    u32 s = ((Mir *)cur_target)->s;
    if (s == 1)
        vclean = 0;
    else if (s == sclean_s)
        sclean = 0;
}
void gfx_ov_copy(u32 s, int w, int h) {
    int c = sclean && sclean_s == s;
    if (c && vclean)
        return;
    op_blit(s, 1, 0, 0, w, h, 0, 0, 1, 0);
    vclean = c;
}
