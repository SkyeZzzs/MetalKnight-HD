// 战场：直接读取游戏内存里的地图与单位，按显示器刷新率重画（位置在两次游戏步之间插值）
#include "cpu.h"
#include "sys.h"
#include "host.h"
#include "dx.h"
#include "gfx.h"
#include "pak.h"
#include "lamps.h"
#define STBI_NO_STDIO
#include "../third_party/stb/stb_image.h"
#define W_ R32(0x52cde0)
#define APP R32(0x52cddc)
extern u32 frame_no;
extern int in_battle, view_w, view_h, gfx_cap, mir_k;
extern u32 gfx_cap_surf;
GLuint gfx_prim(int *w, int *h);
float gfx_fade(void);
static Item it[8192];
static int nit;
static Mech me[1024];
static int nme;
static u32 cur_obj;
static int cur_layer;
static float cur_dx, cur_dy;
static int scene_on, cap_seq;
void gfx_ov_clear(u32 s, int w, int h);
void gfx_ov_copy(u32 s, int w, int h);
void list_add(const Item *i);
int map_type(void);
void mech_shadow(const Mech *m, int n, float sx, float sy, float vw, float vh, GLuint fbo, int w, int h);
void mech_begin(float sx, float sy, float vw, float vh);
void mech_one(const Mech *m, int k, int n);
void q_rebind(GLuint f, int w, int h);
// ---------- 单位状态（插值、平滑转向、步态） ----------
typedef struct {
    u32 o;
    int seen, step;
    float px, py, cx, cy, yaw, byaw, wyaw, phase, amp, spd;
    int init;
} St;
static St st[4096];
static int stepno, mvno;
static double step_t, step_dt = 45, cap_t;
extern double now_s;
extern int mech_pct;
int mech_go(void);
float mech_frac(float a);  // mvno：机甲走了几次（见 rules.c，机甲不是每一步都走）
static St *st_get(u32 o) {
    u32 h = (o * 2654435761u) >> 20;
    for (int k = 0; k < 4096; k++, h = (h + 1) & 4095) {
        if (st[h].o == o)
            return &st[h];
        if (!st[h].o || st[h].seen < cap_seq - 300) {
            memset(&st[h], 0, sizeof(St));
            st[h].o = o;
            return &st[h];
        }
    }
    return &st[0];
}
static void obj_pos(u32 o, int *x, int *y) {
    u32 vt = R32(o), f = R32(vt + 0xc);
    if (f == 0x403180) {
        *x = R32(o + 0x4c);
        *y = R32(o + 0x50);
        return;
    }
    R[ECX] = o;
    u32 p = cpu_call(f, 0, NULL);
    *x = R32(p);
    *y = R32(p + 4);
}
static float gms(void) {
    return (float)(now_s * 1000);
}
static double guest_now(void) {
    extern double host_clock(void);
    return host_clock();
}
static St *track(u32 o, float *dx, float *dy) {
    int x, y, mech = R32(o) == 0x4bf630, no = mech ? mvno : stepno;
    obj_pos(o, &x, &y);
    St *s = st_get(o);
    if (!s->init || s->seen < cap_seq - 3 || fabsf(x - s->cx) > 48 || fabsf(y - s->cy) > 48) {
        s->px = s->cx = x;
        s->py = s->cy = y;
        s->step = no;
        if (!s->init || s->seen < cap_seq - 60)
            s->init = 0;
    }
    if (s->step != no) {
        s->px = s->cx;
        s->py = s->cy;
        s->cx = x;
        s->cy = y;
        s->step = no;
    }
    s->seen = cap_seq;
    float a = step_dt > 0 ? (float)((guest_now() - step_t) / step_dt) : 1;
    if (a > 1.15f)
        a = guest_now() - step_t > 90 ? 1 : 1.15f;
    if (a < 0)
        a = 0;
    if (mech)
        a = mech_frac(a);
    *dx = (s->px - s->cx) * (1 - a);
    *dy = (s->py - s->cy) * (1 - a);
    return s;
}
static float ang(float a) {
    while (a > 3.14159265f)
        a -= 6.2831853f;
    while (a < -3.14159265f)
        a += 6.2831853f;
    return a;
}
static float turn(float a, float to, float mx) {
    float d = ang(to - a);
    if (d > mx)
        d = mx;
    if (d < -mx)
        d = -mx;
    return ang(a + d);
}
static float dt_s = .01667f;
static int team_of(u32 part) {
    u32 sq = R32(part + 0x8c) + R32(part + 0x54) * 0x28;
    u32 fr = R32(R32(sq + 0xc) + R32(sq + 0x10) * 4);
    u32 sp = R32(fr + 0x10);
    int id = sp ? res_id(R32(sp + 8)) : -1;
    return id < 0 ? 0 : id / 10000000;
}
static float part_dir(u32 p, float dflt) {
    if (!p)
        return dflt;
    int nd = R32(p + 0x88);
    u32 sq = R32(p + 0x8c);
    if (nd <= 0 || !sq)
        return dflt;
    if (nd == 1) {
        int nf = R32(sq + 0x14);
        return nf > 1 ? (int)R32(sq + 0x10) * 6.2831853f / nf : dflt;
    }
    if (nd > 16)
        nd = 16;
    return (int)R32(p + 0x54) * 6.2831853f / nd;
}
static void add_mech(u32 o, float dx, float dy, St *s) {
    u32 L = R32(o + 0x390), B = R32(o + 0x394), Wp = R32(o + 0x398);
    if (!L || nme >= 1024)
        return;
    Mech *m = &me[nme];
    memset(m, 0, sizeof *m);
    m->leg = R32(L + 0x5c);
    m->body = B ? R32(B + 0x5c) : 0;
    m->weap = Wp ? R32(Wp + 0x5c) : 0;
    m->col = team_of(L);
    if (!m->col && B)
        m->col = team_of(B);
    float ty = part_dir(L, 0), by = part_dir(B, ty), wy = part_dir(Wp, by);
    m->mount = Wp && R32(R32(Wp) + 0x2c) == 0x460b30;
    if (!s->init) {
        s->yaw = ang(ty);
        s->byaw = ang(by);
        s->wyaw = ang(wy);
        s->init = 1;
    }
    s->yaw = turn(s->yaw, ty, dt_s * 5.5f);
    s->byaw = turn(s->byaw, by, dt_s * 6.5f);
    s->wyaw = turn(s->wyaw, wy, dt_s * 7.5f);
    float vx = s->cx - s->px, vy = s->cy - s->py, v = sqrtf(vx * vx + vy * vy);
    float tgt = v > .2f ? 1 : 0;
    s->amp += (tgt - s->amp) * (1 - expf(-dt_s * 9));
    s->spd += ((float)(v * mech_pct * 10 / (step_dt > 1 ? step_dt : 45)) - s->spd) * (1 - expf(-dt_s * 10));
    s->phase += s->spd * dt_s;
    m->x = s->cx + dx;
    m->y = s->cy + dy;
    m->alt = (s32)R32(o + 0x58);
    m->yaw = s->yaw;
    m->byaw = s->byaw;
    m->wyaw = s->wyaw;
    m->phase = s->phase;
    m->moving = 0;
    m->flash = s->amp;
    m->alpha = 1;
    {
        static int pl = -1;
        if (pl < 0)
            pl = getenv("POSLOG") ? 1 : 0;
        if (pl)
            h_log("POS %u %x %.2f %.2f yaw %.3f ph %.2f step %d a %.2f\n", frame_no, o, m->x, m->y, m->yaw, m->phase, stepno,
                  step_dt > 0 ? (guest_now() - step_t) / step_dt : 1);
    }
    if (nit < 8192)
        it[nit++] = (Item){ .kind = 1, .obj = o, .mech = nme, .layer = cur_layer };
    nme++;
}
void scene_add(const Item *i) {
    if (nit < 8192) {
        it[nit] = *i;
        it[nit].obj = cur_obj;
        it[nit].dx = cur_dx;
        it[nit].dy = cur_dy;
        it[nit].layer = cur_layer;
        nit++;
    }
}
void scene_layer(int l) {
    if (l == 30)
        while (nit > 0 && it[nit - 1].layer == 30)
            nit--;  // 菜单打开时战场不重抓，先去掉上一帧的放置标记，免得越叠越浓
    cur_layer = l;
    cur_obj = 0;
    cur_dx = cur_dy = 0;
}
int scene_sprite(int id, int x, int y, int w, int h, int sx, int sy, int mode) {
    Item i = { .kind = 0, .id = id, .x = x, .y = y, .w = w, .h = h, .sx = sx, .sy = sy, .mode = mode };
    list_add(&i);
    return 1;
}
int scene_other(int k, u32 c, int x, int y, int w, int h) {
    Item i = { .kind = 2 + k, .x = x, .y = y, .w = w, .h = h, .col = c };
    list_add(&i);
    return 1;
}
static void draw_obj(u32 o, u32 surf) {
    u32 vt = R32(o);
    cur_obj = o;
    float dx, dy;
    St *s = track(o, &dx, &dy);
    cur_dx = dx;
    cur_dy = dy;
    int ty = R32(o + 0x24);
    if (vt == 0x4bf630) {
        if (R32(o + 0x3c8))
            return;
        u32 M_ = W_ + 0x428;
        int cx = (int)s->cx / 32, cy = (int)s->cy / 32;
        if (cx < 0 || cy < 0 || cx >= (int)R32(M_ + 0xc) || cy >= (int)R32(M_ + 0x10))
            return;
        if (R8(R32(M_ + 0x13e2a) + (cy * R32(M_ + 0xc) + cx) * 0x37 + 0x1f) <= 0x80)
            return;
        add_mech(o, dx, dy, s);
        cur_layer += 10;
        u32 a[1] = { surf };
        R[ECX] = o;
        cpu_call(0x42c500, 1, a);
        cur_layer -= 10;
    } else {
        u32 a[1] = { surf };
        R[ECX] = o;
        cpu_call(R32(vt + 0x30), 1, a);
    }
    cur_dx = cur_dy = 0;
}
static u32 V_, surf_;
static int vw, vh;
static float scx, scy;
static int h_tiles(void) {
    if (!in_battle)
        return -1;
    scene_on = 1;
    return 0;
}
static void cam_latch(void);
extern int ov_off;
static int h_objects(void) {
    if (!in_battle)
        return -1;
    if (ov_off && gfx_cap)
        return 0;
    u32 V = V_ = W_ + 0x14286;
    surf_ = R32(V + 0x8c);
    vw = R32(V + 0xc);
    vh = R32(V + 0x10);
    scx = (s32)R32(V + 0x84);
    scy = (s32)R32(V + 0x88);
    cam_latch();
    nit = nme = 0;
    gfx_ov_clear(surf_, vw, vh);
    cap_seq++;
    gfx_cap = 1;
    gfx_cap_surf = surf_;
    in_view = 1;
    cap_t = guest_now();
    R[ECX] = V;
    u32 r = cpu_call(0x4808e0, 0, NULL);
    int x0 = RS(r), y0 = RS(r + 4), nx = RS(r + 8), ny = RS(r + 12);
    u32 M_ = W_ + 0x428;
    int mw = R32(M_ + 0xc);
    u32 cells = R32(M_ + 0x13e2a);
    static const int K[3] = { 2, 0, 3 };
    for (int k = 0; k < 3; k++) {
        cur_layer = k;
        for (int y = y0; y < y0 + ny; y++)
            for (int x = x0; x < x0 + nx; x++) {
                u32 i = R32(cells + (y * mw + x) * 0x37 + 0x24 + K[k] * 4);
                if (!i)
                    continue;
                u32 o = R32(W_ + 0x1523b + i * 5);
                if (o)
                    draw_obj(o, surf_);
            }
    }
    cur_layer = 3;
    u32 bt = R32(APP + 0x2a6c);
    int np = R32(bt + 0x4adf4);
    for (int p = 1; p < np; p++) {
        u32 d = R32(R32(R32(bt + 0x4adfc) + p * 4) + 0xd8), o = R32(d + 0x5c8);
        for (int g = 0; o && g < 2000; g++) {
            u32 nx_ = R32(o + 8);
            draw_obj(o, surf_);
            o = nx_;
        }
    }
    int hi = R32(bt + 0x4adf8);
    cur_obj = 0;
    if (hi >= 0) {
        u32 d = R32(R32(R32(bt + 0x4adfc) + hi * 4) + 0xd8);
        if (R32(d + 0x430)) {
            cur_layer = 20;
            R[ECX] = d;
            cpu_call(0x4396d0, 0, NULL);
        }
    }
    in_view = 0;
    return 0;
}
static int h_vflush(void) {
    if (!in_battle)
        return -1;
    R32(R[ECX] + 0xc8) = 0;
    if (ov_off)
        return 1;
    gfx_ov_copy(surf_, vw, vh);
    return 1;
}  // 视野搬到屏幕：不需要了
static int h_drawend(void) {
    if (!in_battle)
        return -1;
    return -1;
}
// 游戏每走一步的时刻只能落在几毫秒的格子上；这里用平滑后的步调来插值，单位每一帧移动的距离就很均匀
static int h_step(void) {
    double t = guest_now(), d;
    static double lt;
    d = t - lt;
    lt = t;
    mvno += mech_go();
    if (d < 3) {
        stepno++;
        return -1;
    }
    if (d > 120) {
        step_dt = 45;
        step_t = t;
    } else if (fabs(d - step_dt) > 9) {
        step_dt = d;
        step_t = t;
    } else {
        step_dt += (d - step_dt) * .04;
        step_t += step_dt;
        double e = t - step_t;
        if (fabs(e) > 14)
            step_t = t;
        else
            step_t += e * .06;
    }
    stepno++;
    return -1;
}
void scene_tick(int redraw) {
    if (!in_battle || !scene_on)
        return;
    u32 cur = host_ms() - R32(APP + 0x2a2c);
    R32(0x4e10c4) = redraw ? cur - 0x10 : cur;
}
int scene_active(void) {
    return in_battle && scene_on && gfx_cap;
}
static void cam_reset(void);
void gfx_mode(int w, int h) {
    scene_on = 0;
    gfx_cap = 0;
    nit = nme = 0;
    cam_reset();
}
static int h_minimap(void), h_scr_u(void), h_scr_d(void), h_scr_l(void), h_scr_r(void), h_center(void), h_vframe(void),
    h_select(void), h_dragbox(void);
void scene_hooks(void) {
    cpu_hook(0x414090, h_select);
    cpu_hook(0x414b50, h_dragbox);
    cpu_hook(0x480500, h_scr_u);
    cpu_hook(0x480590, h_scr_d);
    cpu_hook(0x480640, h_scr_l);
    cpu_hook(0x4806d0, h_scr_r);
    cpu_hook(0x480790, h_center);
    cpu_hook(0x47fe40, h_vframe);
    cpu_hook(0x47ff10, h_tiles);
    cpu_hook(0x461f20, h_objects);
    cpu_hook(0x480eb0, h_vflush);
    cpu_hook(0x443f40, h_step);
    cpu_hook(0x41aef0, h_minimap);
}
// ---------- 布局与镜头 ----------
// 原版始终按 960 像素宽的视野运行（它只画、只响应这个范围）；屏幕上显示的是其中一个更小的“窗”：默认放大 1.25 倍 = 768 像素宽。
// 窗在视野里的位置随卷屏位置成比例滑动：卷到最左时贴着视野左边，卷到最右时贴着右边，所以地图边缘都看得到，中途没有停顿。
// 滚轮放得更大时，窗先在默认窗的范围里移动，到头了再卷动原版的视野。
#define BZ 1.25f
static int WW = 1, WH = 1;
static float ui_s = 1, wrx, wry, wrw, wrh, ws = 1, ws0 = 1, zoom = BZ, zoom_t = BZ, zx, zy;
extern u32 frame_no;
u32 ov_big;
extern float host_mx,
    host_my;  // ws：每个战场像素占多少屏幕像素；ws0：不放大时的倍率（对话框按它画）；zx,zy：窗的左上角在视野里的位置
static float bvw, bvh, frx, fry, rx, ry, n_frx, n_fry, n_rx, n_ry;
static int cam_set;  // bvw,bvh：默认窗大小；frx,fry：卷屏位置的小数部分；rx,ry：放大后窗在默认窗里的位置；n_*：下一次重画时生效
static int b_in;  // 从战场按下左键到松开为止
double host_dt(void), host_time(void);
void host_size(int *w, int *h);
static void sel_reset(void);
static void cam_reset(void) {
    sel_reset();
    zoom = zoom_t = BZ;
    rx = ry = n_rx = n_ry = frx = fry = n_frx = n_fry = 0;
}  // 每次进入战场从默认大小开始
static void layout(int ww, int wh) {
    WW = ww;
    WH = wh;
    ui_s = wh / 600.f;
    wrx = 0;
    wry = 0;
    wrw = ww - 160 * ui_s;
    wrh = wh - 32 * ui_s;
    float a = wrw / vw, b = wrh / vh;
    ws0 = a > b ? a : b;
    ws = ws0 * zoom;
    float z = zoom < BZ ? zoom : BZ;
    bvw = wrw / (ws0 * z);
    bvh = wrh / (ws0 * z);
    if (bvw > vw)
        bvw = vw;
    if (bvh > vh)
        bvh = vh;
}
static float frac_of(u32 V, int ax, float sc) {
    float lo = RS(V + (ax ? 0xe0 : 0xdc)), n = RS(V + (ax ? 0xe8 : 0xe4)) - (ax ? vh : vw);
    if (n < 1)
        return .5f;
    float f = (sc - lo) / n;
    return f < 0 ? 0 : f > 1 ? 1 : f;
}
static void cam_pos(void) {
    float w = wrw / ws, h = wrh / ws, mx = bvw - w, my = bvh - h;
    if (mx < 0)
        mx = 0;
    if (my < 0)
        my = 0;
    rx = rx < 0 ? 0 : rx > mx ? mx : rx;
    ry = ry < 0 ? 0 : ry > my ? my : ry;
    zx = frx + (vw - bvw) * frac_of(V_, 0, scx + frx) + rx;
    zy = fry + (vh - bvh) * frac_of(V_, 1, scy + fry) + ry;
    if (zx > vw - w)
        zx = vw - w;
    if (zy > vh - h)
        zy = vh - h;
    if (zx < 0)
        zx = 0;
    if (zy < 0)
        zy = 0;
}
// 输入和绘制共用当前镜头。只更新比例及可见边界，不额外推进缩放动画。
void scene_resize(int w, int h) {
    if (scene_active() && (w != WW || h != WH)) {
        layout(w, h);
        cam_pos();
    }
}
// 当前这一层的消息接收者里，有没有窗口盖住 (x,y)；窗口对象：+1c x,+20 y,+24 宽,+28 高,+2c
// 面积。没有战场视野的层（弹出确认框等）整个按对话框算
static struct {
    float x, y, w, h;
    u32 f;
} ovr[8];
void scene_ov(int x, int y, int w, int h) {
    static int k;
    for (int i = 0; i < 8; i++)
        if (ovr[i].f && ovr[i].x == x && ovr[i].y == y && ovr[i].w == w && ovr[i].h == h) {
            ovr[i].f = frame_no;
            return;
        }
    ovr[k = (k + 1) & 7].x = x;
    ovr[k].y = y;
    ovr[k].w = w;
    ovr[k].h = h;
    ovr[k].f = frame_no;
}
static int ui_at(float x, float y, int any) {
    u32 Q = APP + 0xb8;
    int lv = RS(Q), world = 0;
    if (lv < 0 || lv > 15)
        return 0;
    u32 n = R32(Q + (lv * 9 + 0x11) * 4);
    for (int i = 0; n > 0x10000 && n < 0x40000000u && i < 90; i++, n = R32(n + 8)) {
        u32 o = n - 8, vt = R32(o);
        if (vt < 0x4bc000 || vt > 0x4ce000)
            continue;
        if (R32(vt) == 0x47f950) {
            world = 1;
            continue;
        }
        s32 X = RS(o + 0x1c), Y = RS(o + 0x20), W = RS(o + 0x24), H = RS(o + 0x28);
        if (W < 1 || H < 1 || W > 2000 || H > 2000 || RS(o + 0x2c) != W * H)
            continue;
        if (any ? X + W / 2 < vw && Y + H / 2 < vh && X + W > 0 && Y + H > 0 : x >= X && y >= Y && x < X + W && y < Y + H)
            return 1;
    }
    for (int i = 0; i < 8; i++)
        if (ovr[i].f && frame_no - ovr[i].f < 12 &&
            (any || (x >= ovr[i].x && y >= ovr[i].y && x < ovr[i].x + ovr[i].w && y < ovr[i].y + ovr[i].h)))
            return 1;
    return !world;
}
static int dlg(void) {
    return ui_at(0, 0, 1);
}
// 滚轮：先到默认大小停一下，另起一次滚动才继续缩小到最宽（960）
void host_zoom(float d) {
    if (!in_battle || !scene_on || b_in || dlg())
        return;
    double now = host_time();
    static double last;
    static int stop;
    if (stop && now - last < .3) {
        last = now;
        return;
    }
    stop = 0;
    last = now;
    float n = zoom_t * powf(1.15f, d);
    if ((zoom_t > BZ + .001f && n <= BZ) || (zoom_t < BZ - .001f && n >= BZ)) {
        n = BZ;
        stop = 1;
    }
    zoom_t = n < 1 ? 1 : n > 3 ? 3 : n;
}
// 每次抓取战场时取用最新的镜头位置；卷到头时去掉小数
static void cam_latch(void) {
    if (scx <= RS(V_ + 0xdc) || scx >= RS(V_ + 0xdc) + RS(V_ + 0xe4) - vw)
        n_frx = 0;
    if (scy <= RS(V_ + 0xe0) || scy >= RS(V_ + 0xe0) + RS(V_ + 0xe8) - vh)
        n_fry = 0;
    frx = n_frx;
    fry = n_fry;
    rx = n_rx;
    ry = n_ry;
    if (cam_set == 2)
        cam_set = 1;
}
static void zoom_step(void) {
    static float lx, ly;
    if (cam_set == 1)
        cam_set = 0;
    else if (!cam_set && (fabsf(scx - lx) > 200 || fabsf(scy - ly) > 200)) {
        rx = n_rx = (bvw - wrw / ws) / 2;
        ry = n_ry = (bvh - wrh / ws) / 2;
        frx = fry = n_frx = n_fry = 0;
    }
    lx = scx;
    ly = scy;
    if (zoom != zoom_t) {
        cam_pos();
        float mx = host_mx < wrw ? host_mx : wrw / 2, my = host_my < wrh ? host_my : wrh / 2, X = zx + mx / ws, Y = zy + my / ws,
              ox = zx - rx, oy = zy - ry;
        zoom += (zoom_t - zoom) * (1 - expf(-dt_s * 14));
        if (fabsf(zoom - zoom_t) < .002f)
            zoom = zoom_t;
        layout(WW, WH);
        if (zoom > BZ) {
            rx = X - mx / ws - ox;
            ry = Y - my / ws - oy;
        } else
            rx = ry = 0;
        cam_pos();
        n_rx = rx;
        n_ry = ry;
    } else
        cam_pos();
}
// 卷屏（屏幕边缘、方向键）：原版每画一帧走固定步长；改成按时间走，75 Hz 与 60 Hz 屏上一样快；不足一个像素的部分记下来，画面更平滑
static int scroll_by(int ax, int sg) {
    if (!in_battle || !scene_on || !R[ECX] || R32(R[ECX] + 0x50))
        return -1;
    u32 V = R[ECX];
    float s = RS(R[ESP] + 4) * (float)(host_dt() / 16.6667), *r = ax ? &n_ry : &n_rx, *f = ax ? &n_fry : &n_frx,
          b = ax ? bvh : bvw, lim = b - (ax ? wrh : wrw) / ws;
    if (zoom > BZ)
        s *= BZ / zoom;
    if (lim > .5f) {
        float q = *r + sg * s;
        if (q >= 0 && q <= lim) {
            *r = q;
            R[EAX] = 1;
            return 1;
        }
        s = sg > 0 ? q - lim : -q;
        *r = sg > 0 ? lim : 0;
    }
    float n = RS(V + (ax ? 0xe8 : 0xe4)), v = ax ? vh : vw;
    if (n > v + 1)
        s *= (n - v) / (n - b);
    float a = *f + sg * s;
    int k = (int)floorf(a);
    *f = a - k;
    R32(R[ESP] + 4) = sg * k;
    return -1;
}
static int h_scr_u(void) {
    return scroll_by(1, -1);
}
static int h_scr_d(void) {
    return scroll_by(1, 1);
}
static int h_scr_l(void) {
    return scroll_by(0, -1);
}
static int h_scr_r(void) {
    return scroll_by(0, 1);
}
// 480790：把视野中心移到地图上一点（点小地图、按编队键、任务脚本）。原版按 960 宽的视野居中，这里按屏幕上看到的窗居中
static int h_center(void) {
    if (!in_battle)
        return -1;
    u32 V = R[ECX];
    float p[2] = { RS(R[ESP] + 4), RS(R[ESP] + 8) };
    if (RS(V + 0xc) < 1 || RS(V + 0x10) < 1 || RS(V + 0xe4) < 1)
        return -1;
    vw = R32(V + 0xc);
    vh = R32(V + 0x10);
    int w, h;
    host_size(&w, &h);
    layout(w, h);
    {
        u32 ra = R32(R[ESP]);
        int same = ra > 0x480440 && ra < 0x480500, load = ra == 0x427611;
        if (same || load)
            for (int ax = 0; ax < 2; ax++) {
                float v = ax ? vh : vw, b = ax ? bvh : bvw, sc = same ? RS(V + (ax ? 0x88 : 0x84)) : p[ax] - v / 2;
                p[ax] = sc + (v - b) * frac_of(V, ax, sc) + b / 2;
            }
    }  // 改视野大小、读取进度时，原版给的是旧视野（960 宽）的中心：换算成屏幕上看到的中心，画面停在存盘时的位置
    for (int ax = 0; ax < 2; ax++) {
        float lo = RS(V + (ax ? 0xe0 : 0xdc)), n = RS(V + (ax ? 0xe8 : 0xe4)), v = ax ? vh : vw, b = ax ? bvh : bvw,
              q = (ax ? wrh : wrw) / ws, f = n > b ? (p[ax] - b / 2 - lo) / (n - b) : 0;
        f = f < 0 ? 0 : f > 1 ? 1 : f;
        float sc = lo + f * (n > v ? n - v : 0);
        int k = (int)floorf(sc);
        float r = p[ax] - q / 2 - (sc + (v - b) * f);
        if (r > b - q)
            r = b - q;
        if (r < 0)
            r = 0;
        R32(V + (ax ? 0x88 : 0x84)) = k;
        if (ax) {
            n_fry = sc - k;
            n_ry = r;
        } else {
            n_frx = sc - k;
            n_rx = r;
        }
    }
    cam_set = 2;
    u32 a[1] = { 1 };
    R[ECX] = V + 0x94;
    cpu_call(0x473850, 1, a);
    R[EAX] = 1;
    return 2;
}
// 47fe40：小地图上的视野框。画成现在真正看到的范围
void gfx_box(u32 s, const float *b, const float *clip, int c);
static int h_vframe(void) {
    if (!in_battle || !scene_on)
        return -1;
    u32 V = R[ECX], mo = R32(W_ + 0x14a5a);
    if (!mo || !V || R32(mo + 0xbc) > 1)
        return -1;
    float px = R32(mo + 0xb4), py = R32(mo + 0xb8), ox = RS(mo + 0x64), oy = RS(mo + 0x68),
          c[4] = { ox, oy, RS(mo + 0x6c), RS(mo + 0x70) },
          b[4] = { ox + ((scx + zx) / 32 - 1) * px, oy + ((scy + zy) / 32 - 1) * py, wrw / ws / 32 * px, wrh / ws / 32 * py };
    R[ECX] = V;
    u32 s = cpu_call(R32(R32(V) + 8), 0, NULL);
    gfx_box(s, b, c, 0xe4);
    return 0;
}
// 小地图上，格子 c 画在 c-1 的位置，原版换算点击时却没有加回来，会偏左上一格：这里补上
static void mm_exact(int *gx, int *gy) {
    u32 mo = in_battle ? R32(W_ + 0x14a5a) : 0;
    if (!mo || R32(mo + 0xbc) > 1)
        return;
    int ox = RS(mo + 0x64), oy = RS(mo + 0x68), w = RS(mo + 0x6c), h = RS(mo + 0x70), px = RS(mo + 0xb4), py = RS(mo + 0xb8);
    if (px < 1 || py < 1 || px > 16 || py > 16 || *gx < ox || *gy < oy || *gx >= ox + w || *gy >= oy + h)
        return;
    *gx = *gx + px < ox + w ? *gx + px : ox + w - 1;
    *gy = *gy + py < oy + h ? *gy + py : oy + h - 1;
}
int map_mouse(float x, float y, int *gx, int *gy) {
    layout(WW, WH);
    if (x >= wrw) {
        *gx = vw + (int)((x - wrw) / ui_s);
        *gy = (int)(y / ui_s);
        if (*gx > scr_w - 1)
            *gx = scr_w - 1;
        if (*gy > 599)
            *gy = 599;
        if (y >= WH - 1.5f)
            *gy = scr_h - 1;
        mm_exact(gx, gy);
        return 1;
    }
    if (y >= wrh) {
        *gx = (int)(x / ui_s);
        *gy = vh + (int)((y - wrh) / ui_s);
        if (*gy > scr_h - 1)
            *gy = scr_h - 1;
        if (x < 1.5f)
            *gx = 0;
        return 1;
    }
    float e = ui_s;
    if (ui_at(x / ws0, y / ws0, 0)) {
        *gx = (int)(x / ws0);
        *gy = (int)(y / ws0);
    } else {
        *gx = x < e ? 0 : (int)(zx + x / ws);
        *gy = y < e ? 0 : (int)(zy + y / ws);
        if (x >= e && *gx < 1)
            *gx = 1;
        if (y >= e && *gy < 1)
            *gy = 1;
    }
    if (*gx >= vw)
        *gx = vw - 1;
    if (*gy >= vh)
        *gy = vh - 1;
    return 1;
}
int scene_zoomed(void) {
    return scene_active();
}
// ---------- 左键：点选、下令、框选 ----------
// 原版每画一帧才读一次鼠标：手快时，框选的起点、单击的目标会差一帧的移动量；选框又是按不放大的画面画的，起点就不在按下的地方。
// 按下时记住屏幕上的起点，松开时按同一个镜头换算两个角。队列里保留各次操作自己的坐标。
// 选框由宿主直接在屏幕上绘制，选哪些单位仍由原版判断。菜单、设计画面开着时不排队。
static struct {
    int dn;
    float x, y, start_x, start_y;
    double t;
} bq[16];
static int nbq, b_drop;
static double sel_t;
static struct {
    int on;
    double x, y;  // 保留按下时的相对位置，换屏后再按当前画布取整
    u32 col;
} dbox;
u32 gfx_col(int i);
static int on_field(float x, float y) {
    return x >= 0 && y >= 0 && x < wrw && y < wrh && !ui_at(x / ws0, y / ws0, 0);
}
static void to_map(float x, float y, float *X, float *Y) {
    if (x > wrw - 1)
        x = wrw - 1;
    if (y > wrh - 1)
        y = wrh - 1;
    *X = scx + zx + (x > 0 ? x : 0) / ws;
    *Y = scy + zy + (y > 0 ? y : 0) / ws;
}  // 拖到侧栏或底栏上时，框停在看得见的边缘
void scene_btn(int dn, float x, float y) {
    if (dn < 0) {
        b_in = nbq = dbox.on = 0;
        b_drop = 1;
        return;
    }
    if (!scene_active() || R32(0x52c908) || guest_now() - sel_t > 400) {
        b_in = 0;
        return;
    }
    layout(WW, WH);
    if (dn) {
        b_in = on_field(x, y);
        if (!b_in)
            return;
        dbox.x = (double)x / WW;
        dbox.y = (double)y / WH;
        zoom_t = zoom;  // 停在按下这一帧，避免滚轮惯性把选框下面的机甲带走
    } else if (b_in)
        b_in = 0;
    else
        return;
    if (nbq < 16) {
        bq[nbq].dn = dn;
        bq[nbq].t = guest_now();
        to_map(x, y, &bq[nbq].x, &bq[nbq].y);
        if (!dn)
            to_map(dbox.x * WW, dbox.y * WH, &bq[nbq].start_x, &bq[nbq].start_y);
        nbq++;
    }
}
static void sel_call(u32 t, u32 surf, int key, const float *p) {
    u32 V = W_ + 0x14286, P = APP + 0x2a74;
    if (p) {
        int x = (int)floorf(p[0]) - RS(V + 0x84), y = (int)floorf(p[1]) - RS(V + 0x88);
        mouse_x = x < 0 ? 0 : x >= vw ? vw - 1 : x;
        mouse_y = y < 0 ? 0 : y >= vh ? vh - 1 : y;
        R32(P + 0x184) = mouse_x;
        R32(P + 0x188) = mouse_y;
    }
    u8 k = keys[1];
    keys[1] = key ? 0x80 : 0;
    u32 a[1] = { surf };
    R[ECX] = t;
    cpu_call(0x414090, 1, a);
    keys[1] = k;
}
static int h_select(void) {
    static int inside;
    if (inside || !in_battle || !scene_on || !gfx_cap)
        return -1;
    u32 t = R[ECX], sf = R32(R[ESP] + 4);
    if (R32(0x52c908)) {
        nbq = 0;
        dbox.on = 0;
        return -1;
    }
    sel_t = guest_now();
    inside = 1;
    int w, h, ox = mouse_x, oy = mouse_y;
    float p[2];
    host_size(&w, &h);
    layout(w, h);
    cam_pos();
    if (b_drop) {
        b_drop = 0;
        if (R32(t + 0x34)) {
            R32(t + 0x20) = R32(t + 0x24) = ~0u;
            R32(t + 0x28) = R32(t + 0x2c) = R32(t + 0x30) = R32(t + 0x34) = 0;
        }
    }  // 切到别的程序：放弃拖到一半的框
    for (int i = 0; i < nbq; i++) {
        if (guest_now() - bq[i].t > 600)
            continue;
        p[0] = bq[i].x;
        p[1] = bq[i].y;
        if (bq[i].dn) {
            if (R32(t + 0x34))
                sel_call(t, sf, 0, p);
            sel_call(t, sf, 0, p);
            sel_call(t, sf, 1, p);
        } else if (R32(t + 0x34)) {
            // 按住时允许卷屏，松手时实际选择范围要和最后看到的框一致。
            R32(t + 0x20) = (int)floorf(bq[i].start_x);
            R32(t + 0x24) = (int)floorf(bq[i].start_y);
            R32(t + 0x28) = (int)floorf(p[0]) - RS(t + 0x20);
            R32(t + 0x2c) = (int)floorf(p[1]) - RS(t + 0x24);
            sel_call(t, sf, 0, p);
        }
    }
    nbq = 0;
    to_map(host_mx, host_my, &p[0], &p[1]);
    int drag = R32(t + 0x34) != 0;
    if (drag)
        sel_call(t, sf, b_in, p);
    else
        sel_call(t, sf, 0, on_field(host_mx, host_my) ? p : NULL);
    dbox.on = R32(t + 0x34) && !R32(R32(t + 0x1c) + 0x70);
    if (dbox.on)
        dbox.col = gfx_col(R32(W_ + 0x4ca) == 3 ? 0xe4 : 0xb9);
    mouse_x = ox;
    mouse_y = oy;
    inside = 0;
    return 1;
}
static void sel_reset(void) {
    nbq = b_in = b_drop = dbox.on = 0;
}
static int h_dragbox(void) {
    return in_battle && scene_on && gfx_cap ? 1 : -1;
}  // 原版的画框：不要了
static void dbox_draw(void) {
    if (!dbox.on || !in_battle)
        return;
    float a[4] = { dbox.x * WW, dbox.y * WH, host_mx, host_my };
    for (int i = 0; i < 4; i++)
        a[i] = fmaxf(0, fminf(a[i], (i & 1 ? wrh : wrw) - 1));
    for (int k = 0; k < 2; k++)
        if (a[k] > a[k + 2]) {
            float v = a[k];
            a[k] = a[k + 2];
            a[k + 2] = v;
        }
    for (int k = 0; k < 4; k++)
        a[k] = floorf(a[k] + .5f);
    float w = a[2] - a[0], h = a[3] - a[1], th = floorf(ws * .8f + .5f), L = 8 * ws;
    if (w < 2 * ws && h < 2 * ws)
        return;
    // 四个方向都包含按下的那个像素，右边、下边的绘制终点为开区间。
    a[2] += 1;
    a[3] += 1;
    w += 1;
    h += 1;
    if (th < 1)
        th = 1;
    float lw = w < L ? w : L, lh = h < L ? h : L;
    if (lw < th)
        lw = th;
    if (lh < th)
        lh = th;
    for (int i = 0; i < 4; i++) {
        float x = i & 1 ? a[2] - lw : a[0], y = i & 2 ? a[3] - th : a[1];
        q_quad(white_tex, x, y, lw, th, 0, 0, 1, 1, dbox.col, BL_NONE);
        x = i & 1 ? a[2] - th : a[0];
        y = i & 2 ? a[3] - lh : a[1];
        q_quad(white_tex, x, y, th, lh, 0, 0, 1, 1, dbox.col, BL_NONE);
    }
}
// ---------- 地面 ----------
static u8 *lib_px;
static int lib_n;
static int lib_ty = -1;
static GLuint cache_t;
enum { CW = 64, CH = 48, TZ = 64 };
static s32 cache_id[CH][CW];
static GLuint fog_t;
static u8 fogv[256 * 256];
static float fogf[256 * 256];
static int fw, fh;
static GLuint g_pr, det_t;
static GLint gu[12];
static GLuint g_vao;
static void load_lib(int ty) {
    static const char *N[4] = { "soil", "grass", "sand", "snow" };
    if (ty == lib_ty)
        return;
    lib_ty = ty;
    if (lib_px)
        free(lib_px);
    lib_px = NULL;
    char n[64];
    snprintf(n, 64, "t/%s", N[ty & 3]);
    long l;
    u8 *z = pak_get(n, &l);
    int w, h, c;
    if (z) {
        lib_px = stbi_load_from_memory(z, l, &w, &h, &c, 3);
        lib_n = w / TZ * (h / TZ);
    }
    if (!lib_px) {
        snprintf(n, 64, "blk%s.lib", N[ty & 3]);
        u8 *b = fs_read(n, &l);
        lib_n = *(u32 *)b;
        int H = (lib_n + 127) / 128;
        lib_px = malloc(8192 * H * 64 * 3);
        for (int i = 0; i < lib_n; i++) {
            u8 *q = b + *(u32 *)(b + 4 + 4 * i) + 8;
            for (int y = 0; y < 64; y++)
                for (int x = 0; x < 64; x++) {
                    u8 *d = lib_px + ((i / 128 * 64 + y) * 8192 + i % 128 * 64 + x) * 3;
                    int v = q[(y / 2) * 32 + x / 2];
                    for (int k = 0; k < 3; k++)
                        d[k] = base_pal[v][k];
                }
        }
        free(b);
    }
    for (int y = 0; y < CH; y++)
        for (int x = 0; x < CW; x++)
            cache_id[y][x] = -1;
    h_log("ground set %s, %d tiles\n", N[ty & 3], lib_n);
}
static void ground_update(void) {
    u32 M_ = W_ + 0x428;
    int mw = R32(M_ + 0xc), mh = R32(M_ + 0x10);
    u32 cells = R32(M_ + 0x13e2a);
    load_lib(map_type());
    int x0 = (int)floorf(scx / 32) - 1, y0 = (int)floorf(scy / 32) - 1, nx = vw / 32 + 3, ny = vh / 32 + 3;
    if (nx > CW)
        nx = CW;
    if (ny > CH)
        ny = CH;
    static u8 buf[TZ * TZ * 3];
    glBindTexture(GL_TEXTURE_2D, cache_t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int y = y0; y < y0 + ny; y++)
        for (int x = x0; x < x0 + nx; x++) {
            int X = x < 0 ? 0 : x >= mw ? mw - 1 : x, Y = y < 0 ? 0 : y >= mh ? mh - 1 : y;
            int id = R16(cells + (Y * mw + X) * 0x37 + 0x1d);
            if (id >= lib_n)
                id = 0;
            int cx = x & (CW - 1), cy = ((y % CH) + CH) % CH;
            if (cache_id[cy][cx] == id)
                continue;
            cache_id[cy][cx] = id;
            u8 *s = lib_px + (id / 128 * TZ * 8192 + id % 128 * TZ) * 3;
            for (int r = 0; r < TZ; r++)
                memcpy(buf + r * TZ * 3, s + r * 8192 * 3, TZ * 3);
            glTexSubImage2D(GL_TEXTURE_2D, 0, cx * TZ, cy * TZ, TZ, TZ, GL_RGB, GL_UNSIGNED_BYTE, buf);
        }
    if (fw != mw || fh != mh) {
        fw = mw;
        fh = mh;
        memset(fogf, 0, sizeof fogf);
        for (int i = 0; i < mw * mh; i++) {
            int f = R8(cells + i * 0x37 + 0x1f);
            fogf[i] = f & 0x80 ? 1 : f == 1 ? 0 : .5f;
        }
        glBindTexture(GL_TEXTURE_2D, fog_t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, mw, mh, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
    }
    int fogon = R32(M_ + 0x13e4e) != 0;
    float k = 1 - expf(-dt_s * 5);
    for (int i = 0; i < mw * mh; i++) {
        int f = R8(cells + i * 0x37 + 0x1f);
        float t = !fogon || (f & 0x80) ? 1 : f == 1 ? 0 : .5f;
        fogf[i] += (t - fogf[i]) * k;
        fogv[i] = (u8)(fogf[i] * 255 + .5f);
    }
    glBindTexture(GL_TEXTURE_2D, fog_t);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, mw, mh, GL_RED, GL_UNSIGNED_BYTE, fogv);
}
// ---------- 小地图：原版每格只画一个像素、看过的地方画成棋盘格；改用高清地面的缩图，看过的地方柔和变暗 ----------
enum { MK = 4 };
static u32 mm_obj, mm_sum;
static GLuint mm_t, mmf_t;
static int mm_w, mm_h, mm_ty = -1, mm_mode = -1;
static u8 *mm_avg, *mm_has;
static int h_minimap(void) {
    mm_obj = R[ECX];
    return -1;
}
int mm_is(u32 surf) {
    if (!in_battle || !mm_obj || !scene_on)
        return 0;
    u32 v = R32(R32(0x52cde0) + 0x14ae6);
    return surf == v || surf == v + 8;
}
static void mm_tile(int id, u8 *o) {
    u8 *s = lib_px + (id / 128 * TZ * 8192 + id % 128 * TZ) * 3;
    int B = TZ / MK;
    for (int v = 0; v < MK; v++)
        for (int u = 0; u < MK; u++) {
            int a[3] = { 0 };
            for (int y = 0; y < B; y += 2)
                for (int x = 0; x < B; x += 2) {
                    u8 *q = s + ((v * B + y) * 8192 + u * B + x) * 3;
                    a[0] += q[0];
                    a[1] += q[1];
                    a[2] += q[2];
                }
            for (int k = 0; k < 3; k++) {
                int c = a[k] * 4 / (B * B) * 5 / 4;
                o[(v * MK + u) * 3 + k] = c > 255 ? 255 : c;
            }
        }
}
int mm_rect(int *r) {
    if (!mm_obj)
        return 0;
    r[0] = RS(mm_obj + 0x64) - RS(mm_obj + 0x1c);
    r[1] = RS(mm_obj + 0x68) - RS(mm_obj + 0x20);
    r[2] = RS(mm_obj + 0x6c);
    r[3] = RS(mm_obj + 0x70);
    int m = R32(mm_obj + 0xbc);
    return m >= 0 && m <= 1 && r[2] > 0 && r[3] > 0;
}
int scene_minimap(int sx, int sy, int w, int h, GLuint *terr, GLuint *dark, float *uv) {
    if (!mm_obj || !lib_px || !fw)
        return 0;
    int mode = R32(mm_obj + 0xbc), px = R32(mm_obj + 0xb4), py = R32(mm_obj + 0xb8);
    if (mode < 0 || mode > 1 || px < 1 || py < 1)
        return 0;
    u32 M_ = W_ + 0x428, cells = R32(M_ + 0x13e2a);
    int mw = R32(M_ + 0xc), mh = R32(M_ + 0x10);
    if (mw != fw || mh != fh)
        return 0;
    u32 sum = mw * 31 + mh;
    for (int i = 0; i < mw * mh; i++) {
        u32 c = cells + i * 0x37;
        sum = sum * 33 + (mode ? (R8(c + 0x1c) & 3) << 8 | R8(c + 0x35) : R16(c + 0x1d));
    }
    static double mm_when;
    int fresh = !mm_t || mm_w != mw || mm_h != mh || mm_ty != lib_ty || mm_mode != mode;
    if (fresh || (mm_sum != sum && (now_s - mm_when > .12 || now_s < mm_when))) {
        mm_when = now_s;
        if (mm_ty != lib_ty || !mm_avg) {
            free(mm_avg);
            free(mm_has);
            mm_avg = malloc(65536 * MK * MK * 3);
            mm_has = calloc(65536, 1);
        }
        u8 *d = malloc(mw * mh * MK * MK * 4);
        for (int y = 0; y < mh; y++)
            for (int x = 0; x < mw; x++) {
                u32 c = cells + (y * mw + x) * 0x37;
                u8 *a = NULL;
                int id = R16(c + 0x1d), g = (R8(c + 0x1c) & 3) == 3 ? (0xdb - (R8(c + 0x35) >> 1)) & 255 : 0;
                if (!mode) {
                    if (id >= lib_n)
                        id = 0;
                    a = mm_avg + id * MK * MK * 3;
                    if (!mm_has[id]) {
                        mm_tile(id, a);
                        mm_has[id] = 1;
                    }
                }
                for (int v = 0; v < MK; v++)
                    for (int u = 0; u < MK; u++) {
                        u8 *o = d + ((y * MK + v) * mw * MK + x * MK + u) * 4;
                        for (int k = 0; k < 3; k++)
                            o[k] = mode ? (u8)base_pal[g][k] : a[(v * MK + u) * 3 + k];
                        o[3] = 255;
                    }
            }
        if (mm_t)
            glDeleteTextures(1, &mm_t);
        mm_t = tex_make(mw * MK, mh * MK, d, 1, 1);
        free(d);
        if (mm_w != mw || mm_h != mh || !mmf_t) {
            if (mmf_t)
                glDeleteTextures(1, &mmf_t);
            mmf_t = tex_make(mw, mh, NULL, 0, 1);
        }
        mm_w = mw;
        mm_h = mh;
        mm_ty = lib_ty;
        mm_mode = mode;
        mm_sum = sum;
        if (fresh)
            h_log("small map %dx%d built, mode %d\n", mw, mh, mode);
    }
    static u8 a[256 * 256 * 4];
    for (int i = 0; i < mw * mh; i++) {
        a[4 * i] = a[4 * i + 1] = a[4 * i + 2] = 0;
        a[4 * i + 3] = (u8)(255 * (1 - fogf[i]) + .5f);
    }
    glBindTexture(GL_TEXTURE_2D, mmf_t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, mw, mh, GL_RGBA, GL_UNSIGNED_BYTE, a);
    float ox = RS(mm_obj + 0x64) - RS(mm_obj + 0x1c), oy = RS(mm_obj + 0x68) - RS(mm_obj + 0x20);
    uv[0] = (1 + (sx - ox) / px) / mw;
    uv[1] = (1 + (sy - oy) / py) / mh;
    uv[2] = uv[0] + w / (float)px / mw;
    uv[3] = uv[1] + h / (float)py / mh;
    *terr = mm_t;
    *dark = mmf_t;
    return 1;
}
int map_type(void) {
    u32 b = R32(W_ + 0x14996 + 0);
    static int ty = 1;
    extern char last_blk[32];
    if (strstr(last_blk, "soil"))
        ty = 0;
    else if (strstr(last_blk, "grass"))
        ty = 1;
    else if (strstr(last_blk, "sand"))
        ty = 2;
    else if (strstr(last_blk, "snow"))
        ty = 3;
    return ty;
}
GLuint scene_detail(void);
static GLuint mk_noise(void) {
    long l;
    u8 *z = pak_get("x/detail", &l);
    int w = 512, h = 512, c;
    u8 *d = NULL;
    if (z)
        d = stbi_load_from_memory(z, l, &w, &h, &c, 4);
    if (!d) {
        d = malloc(w * h * 4);
        u32 s = 1;
        for (int i = 0; i < w * h * 4; i++) {
            s = s * 1664525 + 1013904223;
            d[i] = 110 + (s >> 24) / 7;
        }
    }
    GLuint t = tex_make(w, h, d, 1, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    free(d);
    return t;
}
GLuint scene_detail(void) {
    return det_t;
}
static GLuint det2_t;
static GLuint mk_tex(const char *n) {
    long l;
    u8 *z = pak_get(n, &l);
    int w = 4, h = 4, c;
    u8 *d = z ? stbi_load_from_memory(z, l, &w, &h, &c, 4) : NULL;
    if (!d) {
        d = malloc(64);
        memset(d, 128, 64);
        w = h = 4;
    }
    GLuint t = tex_make(w, h, d, 1, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    free(d);
    return t;
}
// 阴影遮罩、灯光缓冲
static GLuint lm_t, lm_f;
static int lmw, lmh;
static GLuint sh_t, sh_f, sc_f, sc_t, sc_msf, sc_msc, sc_msd;
static int bw, bh, sw, shh;
int msaa = 4;
static GLuint fbo_of(GLuint t) {
    GLuint f;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    return f;
}
static void buffers(int w, int h) {
    if (w == bw && h == bh)
        return;
    bw = w;
    bh = h;
    sw = w / 2;
    shh = h / 2;
    lmw = w / 4 + 1;
    lmh = h / 4 + 1;
    if (lm_t) {
        glDeleteTextures(1, &lm_t);
        glDeleteFramebuffers(1, &lm_f);
    }
    lm_t = tex_make(lmw, lmh, NULL, 0, 1);
    lm_f = fbo_of(lm_t);
    if (sh_t) {
        glDeleteTextures(1, &sh_t);
        glDeleteFramebuffers(1, &sh_f);
        glDeleteTextures(1, &sc_t);
        glDeleteFramebuffers(1, &sc_f);
        glDeleteFramebuffers(1, &sc_msf);
        glDeleteRenderbuffers(1, &sc_msc);
        glDeleteRenderbuffers(1, &sc_msd);
    }
    sh_t = tex_make(sw, shh, NULL, 0, 1);
    sh_f = fbo_of(sh_t);
    sc_t = tex_make(w, h, NULL, 0, 1);
    sc_f = fbo_of(sc_t);
    glGenRenderbuffers(1, &sc_msc);
    glBindRenderbuffer(GL_RENDERBUFFER, sc_msc);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, msaa, GL_RGBA8, w, h);
    glGenRenderbuffers(1, &sc_msd);
    glBindRenderbuffer(GL_RENDERBUFFER, sc_msd);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, msaa, GL_DEPTH_COMPONENT24, w, h);
    glGenFramebuffers(1, &sc_msf);
    glBindFramebuffer(GL_FRAMEBUFFER, sc_msf);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, sc_msc);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sc_msd);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        die("framebuffer");
}
// 战场的绘制分辨率：窗口宽度超过 2900 像素（4K 屏）时按 2560
// 宽（2K）来画，再用锐利的双三次滤波放大；文字、面板、指针始终按屏幕原分辨率画。
// 画质等级 1、2（显卡较慢时）再降到 1600、1150 宽，抗锯齿和影子也画得粗一些
static GLuint up_pr;
static GLint upu[2];
static int out_w, out_h;
float rs_force;
int gfx_level;
extern int full_res;
static float rscale(void) {
    static float f = -1;
    if (f < 0) {
        char *e = getenv("RSCALE");
        f = e ? atof(e) : 0;
    }
    if (rs_force > 0 || f > 0)
        return rs_force > 0 ? rs_force : f;
    float m = gfx_level == 2 ? 1150 : gfx_level == 1 ? 1600 : WW > 2900 && !full_res ? 2560 : WW;
    return m < WW ? m / WW : 1;
}
static void upscale(int rw, int rh, int w, int h, int wh) {
    glUseProgram(up_pr);
    glUniform1i(upu[0], 0);
    glUniform2f(upu[1], rw, rh);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sc_t);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glViewport(0, wh - h, w, h);
    glBindVertexArray(g_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static GLuint fg_pr;
static GLint fgu[4];
void scene_init(void) {
    mech_init();
    u8 *z = calloc(CW * TZ * CH * TZ, 3);
    glGenTextures(1, &cache_t);
    glBindTexture(GL_TEXTURE_2D, cache_t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, CW * TZ, CH * TZ, 0, GL_RGB, GL_UNSIGNED_BYTE, z);
    free(z);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glGenTextures(1, &fog_t);
    glBindTexture(GL_TEXTURE_2D, fog_t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    det_t = mk_noise();
    det2_t = mk_tex("x/detail2");
    glGenVertexArrays(1, &g_vao);
#define FSQ                                                                                                                      \
    "uniform vec4 rc; out vec2 uv; void main(){ vec2 p=vec2(gl_VertexID&1,gl_VertexID>>1); uv=p; "                               \
    "gl_Position=vec4(mix(rc.xy,rc.zw,p),0,1); }"
    g_pr = gl_prog("ground",
                   "uniform vec4 vw; out vec2 wp; out vec2 suv; void main(){ vec2 p=vec2(gl_VertexID&1,gl_VertexID>>1); "
                   "wp=vw.xy+p*vw.zw; suv=vec2(p.x,1.-p.y); gl_Position=vec4(p.x*2.-1.,1.-p.y*2.,0,1); }",
                   "uniform sampler2D tc; uniform sampler2D dt; uniform sampler2D sh; uniform sampler2D d2; uniform vec2 cs; "
                   "uniform float lb; uniform int mt; in vec2 wp; in vec2 suv; out vec4 o;\n"
                   "void main(){ vec3 c=texture(tc,wp/cs).rgb; float L=dot(c,vec3(.3,.59,.11)); vec2 u1=wp/256., "
                   "u2=mat2(.8,.6,-.6,.8)*wp/171.+vec2(.37,.11); vec4 a=texture(dt,u1,lb), b=texture(dt,u2,lb), "
                   "e=texture(d2,u1,lb), f=texture(d2,u2,lb); vec4 lo=texture(dt,wp/911.);\n"
                   " float g=smoothstep(.000,.055,c.g-max(c.r*.90,c.b)); float "
                   "sn=mt==3?smoothstep(.45,.70,min(c.r,min(c.g,c.b))):0.; float k=smoothstep(.03,.15,L);\n"
                   " float gr=a.g*.62+b.g*.38; float so=mt==2?e.r*.62+f.r*.38:a.r*.62+b.r*.38; float sw=e.g*.6+f.g*.4; float "
                   "h=mix(so,gr,g); h=mix(h,sw,sn); float A=mix(mt==2?1.15:1.0,1.30,g); A=mix(A,.42,sn)*k;\n"
                   " c*=1.+A*(h-.5)*2.; c=mix(c,c*mix(vec3(.80,.90,.72),vec3(1.16,1.12,.86),smoothstep(.25,.8,gr)),g*.8*k); "
                   "c*=1.+(lo.b-.5)*.20; c=mix(c,c*vec3(1.05,1.0,.92),(lo.a-.5)*.9);\n"
                   " vec2 q=1./vec2(textureSize(sh,0)); float "
                   "s=texture(sh,suv).r*.36+(texture(sh,suv+q*vec2(.9,.4)).r+texture(sh,suv+q*vec2(-.4,.9)).r+texture(sh,suv+q*"
                   "vec2(-.9,-.4)).r+texture(sh,suv+q*vec2(.4,-.9)).r)*.16; c*=mix(vec3(1),vec3(.36,.40,.50),s); o=vec4(c,1); }");
    gu[6] = glGetUniformLocation(g_pr, "d2");
    gu[7] = glGetUniformLocation(g_pr, "mt");
    gu[0] = glGetUniformLocation(g_pr, "vw");
    gu[1] = glGetUniformLocation(g_pr, "tc");
    gu[2] = glGetUniformLocation(g_pr, "dt");
    gu[3] = glGetUniformLocation(g_pr, "sh");
    gu[4] = glGetUniformLocation(g_pr, "cs");
    gu[5] = glGetUniformLocation(g_pr, "lb");
    up_pr = gl_prog(
        "enlarge", "out vec2 uv; void main(){ vec2 p=vec2(gl_VertexID&1,gl_VertexID>>1); uv=p; gl_Position=vec4(p*2.-1.,0,1); }",
        "uniform sampler2D t; uniform vec2 sz; in vec2 uv; out vec4 o; vec4 W(float x){ const float C=.62; float x2=x*x, "
        "x3=x2*x; return vec4(-C*x3+2.*C*x2-C*x, (2.-C)*x3+(C-3.)*x2+1., (C-2.)*x3+(3.-2.*C)*x2+C*x, C*x3-C*x2); }\n"
        "void main(){ vec2 p=uv*sz-.5, i=floor(p), f=p-i; vec4 a=W(f.x), b=W(f.y); vec3 c=vec3(0), lo=vec3(9), hi=vec3(0); ivec2 "
        "m=ivec2(sz)-1, q=ivec2(i); for(int y=0;y<4;y++){ vec3 r=vec3(0); for(int x=0;x<4;x++){ vec3 "
        "k=texelFetch(t,clamp(q+ivec2(x-1,y-1),ivec2(0),m),0).rgb; r+=k*a[x]; if(x>0&&x<3&&y>0&&y<3){ lo=min(lo,k); "
        "hi=max(hi,k); } } c+=r*b[y]; } vec3 d=(hi-lo)*.18; o=vec4(clamp(c,lo-d,hi+d),1); }");
    upu[0] = glGetUniformLocation(up_pr, "t");
    upu[1] = glGetUniformLocation(up_pr, "sz");
    fg_pr = gl_prog("fog",
                    "uniform vec4 vw; uniform vec2 ms; out vec2 fc; void main(){ vec2 p=vec2(gl_VertexID&1,gl_VertexID>>1); "
                    "fc=(vw.xy+p*vw.zw)/32./ms; gl_Position=vec4(p.x*2.-1.,1.-p.y*2.,0,1); }",
                    "uniform sampler2D f; uniform sampler2D dt; uniform vec2 ms; in vec2 fc; out vec4 o; float s(vec2 p){ vec2 "
                    "q=p*ms-.5, i=floor(q), r=q-i; r=r*r*(3.-2.*r); return texture(f,(i+r+.5)/ms).r; }\n void main(){ vec2 "
                    "n=(texture(dt,fc*ms/9.).ba-.5)*.5/ms; float v=0.; vec2 e=.42/ms; "
                    "v=(s(fc+n+e*vec2(1,0))+s(fc+n-e*vec2(1,0))+s(fc+n+e*vec2(0,1))+s(fc+n-e*vec2(0,1)))*.25; float "
                    "ex=smoothstep(.06,.42,v), vi=smoothstep(.55,.95,v); float br=ex*mix(.46,1.,vi); "
                    "o=vec4(vec3(.012,.014,.02)*(1.-ex),1.-br); }");
    fgu[0] = glGetUniformLocation(fg_pr, "vw");
    fgu[1] = glGetUniformLocation(fg_pr, "ms");
    fgu[2] = glGetUniformLocation(fg_pr, "f");
    fgu[3] = glGetUniformLocation(fg_pr, "dt");
}
// ---------- 绘制 ----------
static void sprite(Item *i, float k, u32 col, int bl) {
    Tex *t = tex_res(i->id);
    if (!t->id)
        return;
    float W = t->aw / t->k, H = t->ah / t->k, x = i->x + i->dx, y = i->y + i->dy;
    if (i->sx == 0 && i->sy == 0 && i->w >= t->w && i->h >= t->h) {
        q_quad(t->id, x + t->ox, y + t->oy, W, H, 0, 0, 1, 1, col, bl);
        return;
    }
    float a = i->sx - t->ox, b = i->sy - t->oy;
    q_quad(t->id, x, y, i->w, i->h, a / W, b / H, (a + i->w) / W, (b + i->h) / H, col, bl);
}
// 贴图分类：1 建筑 2 树木 3 火光 4 蓝白电光 5 紫色声波 6 电弧 7 飞船影子 8 点阵光斑 9 烟
enum { K_BLD = 1, K_TREE, K_FIRE, K_COLD, K_RING, K_ARC, K_SHIPSH, K_SPOT, K_SMOKE };
static int cls(int id) {
    int b = id % 10000000;
    if (b >= 120000 && b < 127000) {
        if ((b >= 122260 && b < 122280) || (b >= 124160 && b < 124170) || (b >= 124270 && b < 124280))
            return K_ARC;
        if (b >= 124660 && b < 124670)
            return K_FIRE;
        return K_BLD;
    }
    if (b >= 20000 && b < 27000)
        return b >= 26800 && b < 26900 ? 0 : K_BLD;
    if ((b >= 27900 && b < 27920) || (b >= 28420 && b < 28430) || (b >= 28500 && b < 28513) || (b >= 480 && b < 485))
        return K_BLD;
    if ((b >= 500 && b < 531) || (b >= 600 && b < 700))
        return K_TREE;
    if (b == 28459 || (b >= 28600 && b < 28632))
        return K_SHIPSH;
    if (b >= 28460 && b < 28470)
        return K_SPOT;
    if (b >= 27700 && b < 27717)
        return K_SMOKE;
    if (b >= 27820 && b < 27836)
        return K_ARC;
    if ((b >= 13150 && b < 13160) || (b >= 13233 && b < 13246) || (b >= 13430 && b < 13584) || (b >= 13700 && b < 13708) ||
        (b >= 28350 && b < 28357) || (b >= 28400 && b < 28417) || (b >= 28440 && b < 28448) || (b >= 28520 && b < 28546) ||
        (b >= 28660 && b < 28672))
        return K_COLD;
    if (b >= 13270 && b < 13425)
        return b == 13274 || b == 13284 ? 0 : K_RING;
    if ((b >= 13000 && b < 13050) || (b >= 13055 && b < 13100) || (b >= 13120 && b < 13130) || (b >= 13160 && b < 13170) ||
        (b >= 13220 && b < 13233) || (b >= 13250 && b < 13270) || (b >= 13590 && b < 13608) || (b >= 13750 && b < 13766) ||
        (b >= 27200 && b < 27216) || (b >= 28300 && b < 28332) || (b >= 28700 && b < 28702))
        return K_FIRE;
    return 0;
}
static int flat_b(int id) {
    int g = id % 10000000 / 100, f = id % 100;
    return g == 1205 || g == 205 || (g == 1225 && f < 80) || g == 1245 || g == 245 || g == 1247 || g == 247;
}  // 停机坪一类的平地建筑
static GLuint glow, puff;
static u32 hash_(u32 a) {
    a ^= a >> 16;
    a *= 0x7feb352d;
    a ^= a >> 15;
    a *= 0x846ca68b;
    return a ^ a >> 16;
}
static float rnd(u32 a) {
    return (hash_(a) & 0xffff) / 65535.f;
}
static float vn(float x, float y, u32 s) {
    int i = (int)floorf(x), j = (int)floorf(y);
    float u = x - i, v = y - j;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
#define H_(a, b) rnd((u32)(a) * 7349u + (u32)(b) * 9151u + s)
    return (H_(i, j) * (1 - u) + H_(i + 1, j) * u) * (1 - v) + (H_(i, j + 1) * (1 - u) + H_(i + 1, j + 1) * u) * v;
}
static void fx_tex(void) {
    if (glow)
        return;
    u8 *g = malloc(128 * 128 * 4);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float r = sqrtf((x - 31.5f) * (x - 31.5f) + (y - 31.5f) * (y - 31.5f)) / 31.5f,
                  v = r < 1 ? (1 - r) * (1 - r) * (1 - .35f * r) : 0;
            u8 *q = g + 4 * (y * 64 + x);
            q[0] = q[1] = q[2] = 255;
            q[3] = (u8)(v * 255);
        }
    glow = tex_make(64, 64, g, 0, 1);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float X = (x - 63.5f) / 63.5f, Y = (y - 63.5f) / 63.5f, r = sqrtf(X * X + Y * Y),
                  n = vn(x / 22.f, y / 22.f, 5) * .5f + vn(x / 11.f, y / 11.f, 9) * .3f + vn(x / 5.f, y / 5.f, 3) * .2f;
            float v = 1 - r;
            v = v < 0 ? 0 : v;
            v = v * v * (3 - 2 * v) * 1.5f * (n * 1.5f - .15f);
            v = v < 0 ? 0 : v > 1 ? 1 : v;
            int c = (int)(150 + 105 * n * (1 - Y * .35f));
            u8 *q = g + 4 * (y * 128 + x);
            q[0] = q[1] = q[2] = c > 255 ? 255 : c;
            q[3] = (u8)(v * 255);
        }
    puff = tex_make(128, 128, g, 1, 1);
    free(g);
}
static u32 mulc(u32 c, float a) {
    int k = (int)((c >> 24) * a);
    return (c & 0xffffff) | (u32)(k < 0 ? 0 : k > 255 ? 255 : k) << 24;
}
static void glow_q(float x, float y, float r, float sq, u32 c, float a) {
    if (a > .004f)
        q_quad(glow, x - r, y - r * sq, 2 * r, 2 * r * sq, 0, 0, 1, 1, mulc(c, a), BL_ADD);
}
// 灯的瞬时亮度
static float lampk(char k, int idx, u32 seed) {
    double t = now_s;
    float s = rnd(seed) * 7;
    switch (k) {
    case 'S':
        return .95f + .05f * sinf((float)fmod(t * 2.3 + s, 6.2832));
    case 'P':
        return .68f + .32f * sinf((float)fmod(t * 1.9 + s + idx * .9, 6.2832));
    case 'F':
        return .55f + .75f * vn((float)fmod(t * 9 + s * 13, 1e4), idx * 3.1f + .5f, seed);
    case 'B': {
        float p = (float)fmod(t / 1.7 + s + idx * .33, 1);
        return p < .1f ? 1 : p < .32f ? 1 - (p - .1f) / .22f : .06f;
    }
    case 'C': {
        float p = (float)fmod(t * .85 - idx * .18 + 20, 1);
        return p < .5f ? 1 - p * 1.7f : .15f;
    }
    case 'E': {
        float n = rnd(seed + (u32)(t * 22) * 131u + idx);
        return n > .42f ? n : .12f;
    }
    }
    return 1;
}
static void bld_lamps(const Item *i, int map) {
    int b = i->id % 10000000, g = b / 100, f = b % 100, dmg = f == 80 && g != 1246;
    if (b < 120000)
        return;
    int F = f;
    if (dmg)
        F = -1;
    float x = i->x + i->dx - i->sx, y = i->y + i->dy - i->sy;
    int k = 0;
    for (int n = 0; n < (int)(sizeof LAMP / sizeof LAMP[0]); n++) {
        const Lamp *l = &LAMP[n];
        if (l->grp != g) {
            if (k)
                break;
            continue;
        }
        int idx = k++;
        if (dmg ? (l->hi < 60 || idx % 2) : (F < l->lo || F > l->hi))
            continue;
        float a = l->a * lampk(l->k, idx, i->obj);
        if (dmg)
            a *= rnd(i->obj + (u32)(now_s * 13) * 97u + idx) > .55f ? .8f : .08f;
        if (!map) {
            glow_q(x + l->x, y + l->y, l->r, 1, l->c, a);
            if (l->r < 14)
                glow_q(x + l->x, y + l->y, l->r * .42f, 1, RGBA(255, 250, 235, 255), a * .75f);
        } else if (l->g > 0)
            glow_q(x + l->gx, y + l->gy, l->g, .707f, l->c, a * .9f);
    }
}
static float item_c(const Item *i, float *cx, float *cy) {
    Tex *t = tex_res(i->id);
    if (!t->id)
        return 0;
    float w = t->aw / t->k, h = t->ah / t->k;
    *cx = i->x + i->dx + t->ox + w / 2;
    *cy = i->y + i->dy + t->oy + h / 2;
    return w > h ? w : h;
}
static void shadow_sprite(Item *i) {
    Tex *t = tex_res(i->id);
    if (!t->id)
        return;
    int c = cls(i->id);
    float W = t->aw / t->k, H = t->ah / t->k, x = i->x + i->dx + t->ox, y = i->y + i->dy + t->oy;
    if (c == K_SHIPSH) {
        q_quad(t->id, x, y, W, H, 0, 0, 1, 1, RGBA(255, 255, 255, 235), BL_ALPHA);
        return;
    }
    if (flat_b(i->id)) {
        q_quad(t->id, x + 2.5f, y + 2, W, H, 0, 0, 1, 1, ~0u, BL_ALPHA);
        return;
    }
    float base = y + H * (c == K_BLD ? .92f : .97f), k = c == K_BLD ? .42f : .40f, sk = c == K_BLD ? .62f : .7f;
    u32 co = RGBA(255, 255, 255, c == K_BLD ? 255 : 220);
    float p[24];
    int n = 0;
    glow_q(x + W * .53f, y + H * (c == K_BLD ? .80f : .95f), W * (c == K_BLD ? .72f : .40f), c == K_BLD ? .52f : .45f, ~0u,
           c == K_BLD ? .95f : .75f);
#define PT(u, v)                                                                                                                 \
    do {                                                                                                                         \
        float yy = y + (v) * H, up = base - yy;                                                                                  \
        if (up < 0)                                                                                                              \
            up = 0;                                                                                                              \
        p[4 * n] = x + (u) * W + up * sk;                                                                                        \
        p[4 * n + 1] = (yy > base ? yy : base) - up * k;                                                                         \
        p[4 * n + 2] = u;                                                                                                        \
        p[4 * n + 3] = v;                                                                                                        \
        n++;                                                                                                                     \
    } while (0)
    PT(0, 0);
    PT(1, 0);
    PT(0, 1);
    PT(0, 1);
    PT(1, 0);
    PT(1, 1);
    u32 cc[6] = { co, co, co, co, co, co };
    q_tri(t->id, p, cc, 6, BL_ALPHA);
}
// 施工火花：建造中的建筑随机闪出焊接光
static void weld(const Item *i, int map) {
    int b = i->id % 10000000;
    if (b < 20000 || b >= 27000 || cls(i->id) != K_BLD)
        return;
    Tex *t = tex_res(i->id);
    if (!t->id)
        return;
    float W = t->aw / t->k, H = t->ah / t->k;
    for (int n = 0; n < 2; n++) {
        u32 s = i->obj * 31u + n * 977u + (u32)(now_s * 1.7 + n * .5) * 7919u;
        if (rnd(s) > .62f)
            continue;
        float x = i->x + i->dx + t->ox + W * (.22f + .56f * rnd(s + 1)),
              y = i->y + i->dy + t->oy + H * (.42f + .45f * rnd(s + 2)), a = rnd(s + 3 + (u32)(now_s * 26) * 13u);
        a = a > .4f ? a : 0;
        if (map)
            glow_q(x, y, 40, .8f, RGBA(120, 180, 255, 255), a * .7f);
        else {
            glow_q(x, y, 11, 1, RGBA(110, 170, 255, 255), a);
            glow_q(x, y, 4.5f, 1, ~0u, a);
            for (int m = 0; m < 5; m++) {
                float p = (float)fmod(now_s * 3.1 + rnd(s + 9 + m), 1), an = rnd(s + 20 + m) * 6.28f, d = p * 9;
                glow_q(x + cosf(an) * d, y - sinf(an) * d * .6f + p * p * 9, 1.6f, 1, RGBA(255, 210, 120, 255),
                       (1 - p) * (a > 0 ? 1 : .3f));
            }
        }
    }
}
static void smoke(const Item *i) {
    int b = i->id % 10000000, g = b / 100, f = b % 100;
    if (b < 120000 || f >= 100)
        return;
    for (int n = 0; n < (int)(sizeof CHIM / sizeof CHIM[0]); n++) {
        const Chim *c = &CHIM[n];
        if (c->grp != g || (f >= 80 && f < 90))
            continue;
        float x = i->x + i->dx - i->sx + c->x, y = i->y + i->dy - i->sy + c->y;
        for (int k = 0; k < 7; k++) {
            double ph = now_s / 4.6 + k / 7. + rnd(i->obj + n) * 3;
            int gen = (int)ph;
            float p = (float)(ph - gen);
            u32 s = i->obj + n * 71u + gen * 7u + k;
            float r = c->r * (.55f + p * 2.6f), wob = (rnd(s) - .5f) * 5 * p;
            float a = c->a * (p < .12f ? p / .12f : (1 - p) * (1 - p) * 1.25f);
            if (a <= .004f)
                continue;
            float X = x + p * 13 + wob, Y = y - p * 34;
            int v = 120 + (int)(p * 60);
            q_quad(puff, X - r, Y - r, 2 * r, 2 * r, k & 1, 0, 1 - (k & 1), 1, RGBA(v, v, v - 4, (int)(a * 255)), BL_ALPHA);
        }
    }
}
// 发光体：火焰、电光
static u32 emit_c(int c) {
    return c == K_FIRE || c == K_SPOT ? RGBA(255, 140, 50, 255)
           : c == K_RING              ? RGBA(160, 100, 255, 255)
                                      : RGBA(80, 140, 255, 255);
}
static void emit(Item *i, int c, int map) {
    float x, y, s = item_c(i, &x, &y);
    if (s <= 0)
        return;
    u32 col = emit_c(c);
    float fl = .85f + .3f * (rnd(i->obj + (u32)(now_s * 24) * 17u) - .5f);
    if (map) {
        float r = 16 + s * 1.5f;
        if (r > 150)
            r = 150;
        glow_q(x, y + s * .15f, r, .75f, col, (c == K_RING ? .30f : c == K_SPOT ? .5f : .85f) * fl);
        return;
    }
    if (c == K_SPOT) {
        glow_q(x, y, s * .62f, 1, col, .55f * fl);
        glow_q(x, y, s * .25f, 1, RGBA(255, 220, 140, 255), .7f * fl);
        return;
    }
    Tex *t = tex_res(i->id);
    q_quad(t->id, i->x + i->dx + t->ox, i->y + i->dy + t->oy, t->aw / t->k, t->ah / t->k, 0, 0, 1, 1,
           mulc(col, c == K_RING ? .35f : .45f), BL_ADD);
    float r = s * .8f + 5;
    if (r > 110)
        r = 110;
    glow_q(x, y, r, 1, col, (c == K_RING ? .16f : c == K_ARC ? .40f : .45f) * fl);
}
// 光束：任意方向的直线，贴图横向为光晕剖面
static void beam(float x0, float y0, float x1, float y1, float w, u32 col, GLuint t, int bl) {
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < .5f)
        l = .5f;
    float nx = -dy / l * w * .5f, ny = dx / l * w * .5f;
    float p[24] = { x0 + nx, y0 + ny, .5f, 0, x1 + nx, y1 + ny, .5f, 0, x0 - nx, y0 - ny, .5f, 1,
                    x0 - nx, y0 - ny, .5f, 1, x1 + nx, y1 + ny, .5f, 0, x1 - nx, y1 - ny, .5f, 1 };
    u32 c[6] = { col, col, col, col, col, col };
    q_tri(t, p, c, 6, bl);
}
static void fsq(void) {
    glBindVertexArray(g_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
void gfx_untarget(void);
// 血条：原版由 4 条黑边 + 1 条底色组成，合成一条清晰的渐变条；放大时不会跟着变得很粗
static int hp_bar(int i) {
    if (i + 4 >= nit)
        return 0;
    Item *a = &it[i];
    for (int k = 0; k < 5; k++)
        if (a[k].kind != 2 || a[k].obj != a->obj || a[k].layer != a->layer)
            return 0;
    if (a[0].h != 1 || a[1].h != 1 || a[2].w != 1 || a[3].w != 1 || a[4].h < 2 || a[4].h > 8 || !a->obj)
        return 0;
    float x = a[3].x + a->dx, y = a[0].y + a->dy, w = a[2].x + 1 - a[3].x, h = a[1].y + 1 - a[0].y, z = powf(zoom / BZ, -.62f),
          H = h * z * .92f, Y = y + (h - H) * .5f, b = .9f * z;
    float f = a[4].w / (w - 2);
    if (f > 1)
        f = 1;
    if (f < 0)
        f = 0;
    u32 c = a[4].col;
    int R_ = c & 255, G_ = c >> 8 & 255, B_ = c >> 16 & 255;
    float m = 1.75f;
    u32 c1 =
            RGBA(R_ * m > 255 ? 255 : (int)(R_ * m), G_ * m > 255 ? 255 : (int)(G_ * m), B_ * m > 255 ? 255 : (int)(B_ * m), 255),
        c0 = RGBA((int)(R_ * 1.02f), (int)(G_ * 1.02f), (int)(B_ * 1.02f), 255);
    q_quad(white_tex, x - .3f, Y - .3f, w + .6f, H + .6f, 0, 0, 1, 1, RGBA(6, 8, 10, 205), BL_ALPHA);
    float X0 = x + b, X1 = x + b + (w - 2 * b) * f, Y0 = Y + b, Y1 = Y + H - b;
    if (X1 > X0) {
        float p[24] = { X0, Y0, 0, 0, X1, Y0, 0, 0, X0, Y1, 0, 0, X0, Y1, 0, 0, X1, Y0, 0, 0, X1, Y1, 0, 0 };
        u32 C[6] = { c1, c1, c0, c0, c1, c0 };
        q_tri(white_tex, p, C, 6, BL_ALPHA);
    }
    return 1;
}
int gl_prof;
double gl_st[10];
static void stage(int k) {
    static double last;
    if (!gl_prof)
        return;
    q_flush();
    glFinish();
    double t = host_time();
    if (k >= 0)
        gl_st[k] += (t - last) * 1000;
    last = t;
}  // 测速时分段计时
void scene_frame(int ww, int wh) {
    gfx_untarget();
    stage(-1);
    static double lt;
    dt_s = (float)(now_s - lt);
    if (dt_s < 0 || dt_s > .1f)
        dt_s = .0167f;
    lt = now_s;
    layout(ww, wh);
    zoom_step();
    {
        static int sl = -1;
        if (sl < 0)
            sl = getenv("SCRLOG") ? 1 : 0;
        if (sl)
            h_log("SCR %u %.2f %.2f ms %u view %.2f %.2f size %.1f %.1f zoom %.3f map %d %d %d %d\n", frame_no, scx, scy,
                  host_ms(), scx + zx, scy + zy, wrw / ws, wrh / ws, zoom, RS(V_ + 0xdc), RS(V_ + 0xe0), RS(V_ + 0xe4),
                  RS(V_ + 0xe8));
    }
    float rk = rscale(), lodb = rk < 1 ? logf(rk) * 1.4427f : 0;
    extern float q_bias;
    q_bias = lodb;
    int Ow = (int)(wrw + .5f), Oh = (int)(wrh + .5f), rw = (int)(wrw * rk + .5f), rh = (int)(wrh * rk + .5f);
    out_w = rw;
    out_h = rh;
    buffers(rw, rh);
    q_flush();
    float VW = Ow / ws, VH = Oh / ws, SX = scx + zx, SY = scy + zy;
    ground_update();
    stage(0);
    mech_depth(me, nme, SX, SY, VW, VH);
    stage(1);
    // 1 阴影遮罩、光照图
    fx_tex();
    q_begin(sh_f, sw, shh, zx, zy + VH, zx + VW, zy);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    extern int q_shadow;
    q_shadow = 1;
    for (int i = 0; i < nit; i++)
        if (it[i].kind == 0) {
            int c = cls(it[i].id);
            if ((it[i].layer < 3 && (c == K_BLD || c == K_TREE)) || c == K_SHIPSH)
                shadow_sprite(&it[i]);
        }
    q_flush();
    q_shadow = 0;
    mech_shadow(me, nme, SX, SY, VW, VH, sh_f, sw, shh);
    stage(2);
    q_begin(lm_f, lmw, lmh, zx, zy + VH, zx + VW, zy);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    for (int i = 0; i < nit; i++)
        if (it[i].kind == 0 && it[i].layer < 10) {
            int c = cls(it[i].id);
            if (c == K_BLD) {
                bld_lamps(&it[i], 1);
                weld(&it[i], 1);
            } else if (c >= K_FIRE && c != K_SHIPSH && c != K_SMOKE)
                emit(&it[i], c, 1);
        }
    q_flush();
    stage(3);
    // 2 地面
    glBindFramebuffer(GL_FRAMEBUFFER, sc_msf);
    glViewport(0, 0, rw, rh);
    glDepthMask(1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(g_pr);
    glUniform4f(gu[0], SX, SY, VW, VH);
    glUniform1i(gu[1], 0);
    glUniform1i(gu[2], 1);
    glUniform1i(gu[3], 2);
    glUniform2f(gu[4], CW * 32, CH * 32);
    glUniform1f(gu[5], lodb);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, cache_t);
    glActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, det_t);
    glActiveTexture(GL_TEXTURE0 + 2);
    glBindTexture(GL_TEXTURE_2D, sh_t);
    glActiveTexture(GL_TEXTURE0 + 3);
    glBindTexture(GL_TEXTURE_2D, det2_t);
    glUniform1i(gu[6], 3);
    glUniform1i(gu[7], map_type());
    glActiveTexture(GL_TEXTURE0);
    fsq();
    stage(4);
    // 3 物体（按原版顺序）
    q_begin(sc_msf, rw, rh, zx, zy + VH, zx + VW, zy);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(0);
    mech_begin(SX, SY, VW, VH);
    int km = 0;
    for (int i = 0; i < nit; i++) {
        Item *a = &it[i];
        if (a->layer >= 10)
            continue;
        if (a->kind == 0) {
            int c = cls(a->id);
            if (c == K_SHIPSH)
                continue;
            if (c != K_SPOT)
                sprite(a, 1, a->mode & 0x100 ? a->col : ~0u, BL_ALPHA);
            if (a->mode & 0x100)
                continue;
            if (c == K_BLD) {
                bld_lamps(a, 0);
                weld(a, 0);
            } else if (c >= K_FIRE && c != K_SMOKE)
                emit(a, c, 0);
        } else if (a->kind == 1) {
            q_flush();
            mech_one(&me[a->mech], km++, nme);
            q_rebind(sc_msf, rw, rh);
        } else if (a->kind == 2)
            q_quad(white_tex, a->x + a->dx, a->y + a->dy, a->w, a->h, 0, 0, 1, 1, a->col, BL_ALPHA);
        else if (a->kind == 3) {
            float X0 = a->x + a->dx + .5f, Y0 = a->y + a->dy + .5f, X1 = a->w + a->dx + .5f, Y1 = a->h + a->dy + .5f;
            beam(X0, Y0, X1, Y1, 9, mulc(a->col, .55f), glow, BL_ADD);
            beam(X0, Y0, X1, Y1, 1.1f, a->col, white_tex, BL_ALPHA);
            beam(X0, Y0, X1, Y1, 2.6f, RGBA(255, 255, 255, 200), glow, BL_ADD);
        }
    }
    q_flush();
    glDisable(GL_DEPTH_TEST);
    stage(5);
    // 4 烟、光照
    for (int i = 0; i < nit; i++)
        if (it[i].kind == 0 && it[i].layer < 10 && cls(it[i].id) == K_BLD)
            smoke(&it[i]);
    q_quad(lm_t, zx, zy, VW, VH, 0, 1, 1, 0, ~0u, BL_LIT);
    q_flush();
    stage(6);
    // 5 迷雾
    glUseProgram(fg_pr);
    glUniform4f(fgu[0], SX, SY, VW, VH);
    glUniform2f(fgu[1], fw, fh);
    glUniform1i(fgu[2], 0);
    glUniform1i(fgu[3], 1);
    glActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, det_t);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fog_t);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    fsq();
    stage(7);
    // 6 血条、选择框、框选
    q_begin(sc_msf, rw, rh, zx, zy + VH, zx + VW, zy);
    for (int i = 0; i < nit; i++) {
        Item *a = &it[i];
        if (a->layer < 10)
            continue;
        if (hp_bar(i)) {
            i += 4;
            continue;
        }
        {
            static int bl = -1;
            if (bl < 0)
                bl = getenv("BARLOG") ? 60 : 0;
            if (bl > 0) {
                bl--;
                h_log("BAR layer %d kind %d obj %x at %d,%d wh %d,%d id %d col %08x\n", a->layer, a->kind, a->obj, a->x, a->y,
                      a->w, a->h, a->id, a->col);
            }
        }
        item_draw(a, a->dx, a->dy);
    }
    q_flush();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, sc_msf);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sc_f);
    glBlitFramebuffer(0, 0, rw, rh, 0, 0, rw, rh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    stage(8);
    q_bias = 0;
    // 7 合成到窗口
    q_begin(0, ww, wh, 0, wh, ww, 0);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    if (rk == 1)
        q_quad(sc_t, 0, 0, rw, rh, 0, 1, 1, 0, ~0u, BL_NONE);
    else {
        upscale(rw, rh, Ow, Oh, wh);
        q_rebind(0, ww, wh);
    }
    dbox_draw();
    int pw, ph;
    GLuint pt = gfx_prim(&pw, &ph);
    if (pt) {
        extern int gfx_view_clean(void);
        if (!gfx_view_clean())
            q_quad(pt, 0, 0, vw * ws0, vh * ws0, 0, 0, (float)vw / pw, (float)vh / ph, ~0u, BL_PREMUL);
        float pu = (float)vw / pw;
        q_quad(pt, wrw, 0, 160 * ui_s, wh, pu, 0, 1, 600.f / ph, ~0u, BL_NONE);
        float bw_ = 636;
        q_quad(pt, 0, wrh, bw_ * ui_s, 32 * ui_s, 0, (float)vh / ph, bw_ / pw, 1, ~0u, BL_NONE);
        for (float x = bw_ * ui_s; x < wrw;) {
            float w = 236 * ui_s;
            if (x + w > wrw)
                w = wrw - x;
            q_quad(pt, x, wrh, w, 32 * ui_s, 636.f / pw, (float)vh / ph, (636 - w / ui_s) / pw, 1, ~0u, BL_NONE);
            x += w;
            if (x < wrw) {
                w = 236 * ui_s;
                if (x + w > wrw)
                    w = wrw - x;
                q_quad(pt, x, wrh, w, 32 * ui_s, 400.f / pw, (float)vh / ph, (400 + w / ui_s) / pw, 1, ~0u, BL_NONE);
                x += w;
            }
        }
    }
    extern float host_mx, host_my;
    cursor_draw(host_mx, host_my, ui_s);
    q_flush();
    stage(9);
    gfx_untarget();
}
void unmap_mouse(int gx, int gy, float *x, float *y) {
    if (gx < vw && gy < vh && ui_at(gx, gy, 0)) {
        *x = gx * ws0;
        *y = gy * ws0;
    } else if (gx >= vw) {
        *x = wrw + (gx - vw) * ui_s;
        *y = gy * ui_s;
    } else if (gy >= vh) {
        *x = gx * ui_s;
        *y = wrh + (gy - vh) * ui_s;
    } else {
        *x = (gx - zx) * ws;
        *y = (gy - zy) * ws;
    }
}
void scene_msaa(int n) {
    msaa = n;
    bw = 0;
}
void scene_level(int l) {
    static const int A[3] = { 4, 2, 1 }, S[3] = { 3072, 2048, 1536 };
    gfx_level = l;
    scene_msaa(A[l]);
    mech_sm(S[l]);
}
int scene_stat(int k) {
    switch (k) {
    case 0:
        return stepno;
    case 1:
        return (int)(wrw / ws + .5f);
    case 2:
        return (int)(wrh / ws + .5f);
    case 4:
        return out_w;
    case 5:
        return out_h;
    }
    return nme;
}
