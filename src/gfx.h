// 高清画面层
#pragma once
#include "cpu.h"
#include "gl3.h"
typedef struct {
    GLuint id;
    int w, h;
    float ou, ov;
    int hd;
    float k;
    int aw, ah;
    float ox, oy;
    int key, st;
    u32 used, bytes;
} Tex;  // w,h：原图像素尺寸；k：贴图倍率；ox,oy：贴图相对原图左上角的偏移（原图像素）
extern float base_pal[256][3];
void gfx_tick(void);
void gfx_init(void);
void labels_font(const u8 *font, int stride);
int labels_card(int id, int english);
void labels_draw(int id, u8 *pixels, int w, int h, float scale, float oy);
void gfx_hooks(void);
const char *game_message(const char *s);
void gfx_frame(int ww, int wh);
int res_id(u32 a);
Tex *tex_res(int id);
GLuint tex_make(int w, int h, const void *rgba, int mip, int linear);
u8 *pak_get(const char *name, long *n);
// 二维批处理：坐标单位由 q_target 决定
void q_begin(GLuint fbo, int vw, int vh, float x0, float y0, float x1, float y1);
void q_quad(GLuint tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1, u32 rgba, int blend);
void q_tri(GLuint tex, const float *xyuv, const u32 *rgba, int n, int blend);
void q_flush(void);
void q_scissor(int on, float x, float y, float w, float h);
enum { BL_ALPHA, BL_ADD, BL_MUL, BL_NONE, BL_PREMUL, BL_SDF, BL_LIT };
// 绘制清单（战场物体、鼠标指针）：kind 0 精灵 1 机器 2 填充 3 线 4 文字
typedef struct {
    int kind;
    u32 obj;
    int id, x, y, w, h, sx, sy, mode;
    float dx, dy;
    int mech, layer;
    u32 col;
    float q[8];
} Item;
void item_draw(const Item *i, float ox, float oy);
extern int in_view, cap_cursor;
void cursor_draw(float x, float y, float s);
extern GLuint font_tex;
extern GLuint white_tex;
extern double now_s;
#define RGBA(r, g, b, a) ((u32)(r) | ((u32)(g) << 8) | ((u32)(b) << 16) | ((u32)(a) << 24))
// 机器三维模型
typedef struct Mech {
    int leg, body, weap;
    float x, y, yaw, byaw, wyaw, phase, alt;
    u32 col;
    float flash, alpha, dead;
    int moving, mount;
    float spin, tint[4];
} Mech;
// 战场
void gfx_untarget(void);
float gfx_text(float x, float y, float sz, const char *s, u32 col);  // GB2312 编码；返回右端位置
float gfx_utf8(float x, float y, float sz, const char *s, u32 col);  // UTF-8 编码
GLuint portrait_tex(const Mech *m, int n);
void gfx_base_pal(void);
void gfx_repack(void);
void scene_hooks(void);
void scene_init(void);
int scene_active(void);
void scene_resize(int w, int h);
void scene_draw(int ww, int wh, int rx, int ry, int rw, int rh);
void scene_step(void);
void scene_level(int l);  // 画质等级：0 = 高，1 = 中，2 = 低
extern int gfx_level;

void mech_init(void);
void mech_sm(int n);  // 影子图的边长
float mech_height(int leg);
void mech_depth(const Mech *me, int n, float sx, float sy, float vw, float vh);
void mech_draw(const Mech *m, int n, const float *view, float sx, float sy, float ww, float wh);
void mech_shadow_begin(void);
