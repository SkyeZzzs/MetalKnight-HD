// 窗口宿主：SDL2 + OpenGL；鼠标键盘 → Windows 消息；按显示器刷新率推进游戏时钟
#include "cpu.h"
#include "sys.h"
#include "host.h"
#include "dx.h"
#include "gfx.h"
#include "sdlmin.h"
#include "snd.h"
#include "os.h"
#include "film.h"
#include "setup.h"
#include "rules.h"
#ifndef VERSION
#define VERSION "dev"
#endif
static SDL_Window *win;
static SDL_GLContext ctx;
static int ww, wh, full = 1, focus_on = 1, quit_ask;
static int paused_on, fr_on;
static double gclock = 1000, dt_ms = 16.6667, last_t;
static int calls;
enum { NSUB = 8 };
char res_dir[1024], cd_dir[1024];
int test_mode, ov_off;
static FILE *logfp;
static struct {
    u32 t;
    char c[80];
} ev[20000];
static int nev, iev;
static u64 frames;
void h_log(const char *f, ...) {
    va_list a;
    va_start(a, f);
    if (logfp) {
        vfprintf(logfp, f, a);
        fflush(logfp);
    }
    va_end(a);
    if (test_mode) {
        va_start(a, f);
        vfprintf(stderr, f, a);
        va_end(a);
    }
}
void *h_bigalloc(uint64_t n) {
    void *p = os_reserve(n);
    if (!p)
        die("not enough memory");
    return p;
}
// 随程序带的资源，或准备好放在用户数据目录里的资源
u8 *host_res(const char *n, long *len) {
    char p[1400];
    long long k = 0;
    u8 *d = NULL;
    if (n[0] == '/')
        d = os_map(n, &k);
    for (int i = 0; i < 2 && !d && n[0] != '/'; i++) {
        snprintf(p, sizeof p, "%s/%s", i ? save_dir : res_dir, n);
        d = os_map(p, &k);
    }
    *len = (long)k;
    return d;
}
double host_time(void);
static void frame(void);
static void ev_pump(void);
// 游戏时钟跟着显示器走：每画一帧前进 dt_ms 毫秒。游戏自己空转等时间时（菜单动画、淡入淡出）每问 64 次算 1 毫秒，
// 这一帧的时间用完就画一帧并等刷新，所以菜单里也不会漏掉刷新
static double fr_acc;
static void frame_end(void);
u32 host_ms(void) {
    static int in;
    if (++calls >= 64 && !in) {
        calls = 0;
        in = 1;
        gclock += 1;
        fr_acc += 1;
        if (fr_acc >= dt_ms) {
            fr_acc = 0;
            frame_end();
        }
        in = 0;
    }
    return (u32)gclock;
}
static void snap(const char *n);
static void ev_pump(void);
void host_quit(int c) {
    h_log("quit %d after %llu frames\n", c, (unsigned long long)frames);
    snd_stop();
    if (full && !test_mode)
        SDL_SetWindowFullscreen(win, 0);
    SDL_Quit();
    exit(c);
}
void host_fatal(const char *m) {
    if (test_mode)
        snap("fatal");
    else
        SDL_ShowSimpleMessageBox(0x10, "DarkFront HD", m, win);
}
void host_message(const char *m) {
    if (!test_mode)
        SDL_ShowSimpleMessageBox(0x10, "DarkFront HD", m, win);
}
void gfx_untarget(void);
void host_mode(int w, int h, int b) {
    extern void gfx_mode(int, int);
    gfx_mode(w, h);
}
void host_present(void) {}
int scene_stat(int k);
static void snap(const char *n) {
    u8 *d = malloc(ww * wh * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, ww, wh, GL_RGB, GL_UNSIGNED_BYTE, d);
    char p[400];
    snprintf(p, 400, "%s/%s.ppm", getenv("SHOTS") ? getenv("SHOTS") : "/tmp", n);
    FILE *f = fopen(p, "wb");
    if (!f) {
        h_log("cannot write screenshot %s\n", p);
        free(d);
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", ww, wh);
    for (int y = wh - 1; y >= 0; y--)
        fwrite(d + y * ww * 3, 1, ww * 3, f);
    fclose(f);
    free(d);
    h_log("[%.0f/%.0f] shot %s (%llu frames, %d game steps)\n", 1000 + frames * dt_ms, gclock, n, (unsigned long long)frames,
          scene_stat(0));
}
// ---------- 鼠标：窗口坐标 → 游戏坐标 ----------
float host_mx, host_my;
void unmap_mouse(int gx, int gy, float *x, float *y);
static void unmap(void) {
    if (scene_active())
        unmap_mouse(mouse_x, mouse_y, &host_mx, &host_my);
    else {
        float s = (float)wh / scr_h;
        if (scr_w * s > ww)
            s = (float)ww / scr_w;
        host_mx = (ww - scr_w * s) / 2 + mouse_x * s;
        host_my = (wh - scr_h * s) / 2 + mouse_y * s;
    }
}
int map_mouse(float x, float y, int *gx, int *gy);
static int menu_map(float x, float y, int *gx, int *gy) {
    float s = (float)wh / scr_h;
    if (scr_w * s > ww)
        s = (float)ww / scr_w;
    float ox = (ww - scr_w * s) / 2, oy = (wh - scr_h * s) / 2;
    int a = (int)((x - ox) / s), b = (int)((y - oy) / s);
    *gx = a < 0 ? 0 : a >= scr_w ? scr_w - 1 : a;
    *gy = b < 0 ? 0 : b >= scr_h ? scr_h - 1 : b;
    return 1;
}
static u32 lp(void) {
    return (mouse_x & 0xffff) | ((u32)mouse_y << 16);
}
static u32 mkf(void) {
    return (keys[1] ? 1 : 0) | (keys[2] ? 2 : 0) | (keys[16] ? 4 : 0) | (keys[17] ? 8 : 0);
}
static void mouse_at(float x, float y) {
    host_mx = x;
    host_my = y;
    if (scene_active())
        map_mouse(x, y, &mouse_x, &mouse_y);
    else
        menu_map(x, y, &mouse_x, &mouse_y);
}
// SDL 的坐标以窗口为准。切换全屏或跨屏后，输入可能比下一次重绘先到。
// 同时读取窗口和实际画布，移动、按下和松开都用这一组尺寸，边缘仍可触发卷屏。
static int mouse_window(int x, int y) {
    int w, h, pw, ph;
    SDL_GetWindowSize(win, &w, &h);
    SDL_GL_GetDrawableSize(win, &pw, &ph);
    if (w < 1 || h < 1 || pw < 1 || ph < 1)
        return -1;
    ww = pw;
    wh = ph;
    scene_resize(ww, wh);
    float px = x <= 0 ? 0 : x >= w - 1 ? pw - 1 : x * (float)pw / w;
    float py = y <= 0 ? 0 : y >= h - 1 ? ph - 1 : y * (float)ph / h;
    int changed = px != host_mx || py != host_my, gx = mouse_x, gy = mouse_y;
    mouse_at(px, py);
    return changed || gx != mouse_x || gy != mouse_y;
}
static void mouse_refresh(void) {
    if (!test_mode && SDL_GetMouseFocus() == win) {
        int x, y;
        SDL_GetMouseState(&x, &y);
        if (mouse_window(x, y) > 0 && main_wnd)
            post_msg(main_wnd, 0x200, mkf(), lp());
    }
}
static int tap;
static double dn_t[2];
static int up_wait[2];
static u32 up_lp[2];
void scene_btn(int dn, float x, float y);
static void btn_send(int i, int dn, u32 at) {
    keys[i + 1] = dn ? 0x80 : 0;
    post_msg(main_wnd, (i ? 0x204 : 0x201) + !dn, mkf(), at);
}
// 触控板轻点时按下和松开几乎同时到，原版会漏掉；至少让按键保持 45 毫秒（约 3 帧）再松开
// 延后送出的“松开”仍带着真正松开时的位置；战场上的左键另走 scene_btn，用按下、松开那一刻的准确位置
static void btn(int b, int dn) {
    int i = b != 1;
    if (!i)
        scene_btn(dn, host_mx, host_my);
    if (dn) {
        tap = 1;
        if (up_wait[i]) {
            up_wait[i] = 0;
            btn_send(i, 0, up_lp[i]);
        }
        dn_t[i] = gclock;
        btn_send(i, 1, lp());
    } else if (gclock - dn_t[i] < 45) {
        up_wait[i] = 1;
        up_lp[i] = lp();
    } else
        btn_send(i, 0, lp());
}
static void btn_tick(void) {
    for (int i = 0; i < 2; i++)
        if (up_wait[i] && gclock - dn_t[i] >= 45) {
            up_wait[i] = 0;
            btn_send(i, 0, up_lp[i]);
        }
}
static void key(int vk, int dn, int rep) {
    if (!vk)
        return;
    if (dn && (vk == 27 || vk == 13 || vk == 32))
        tap = 1;
    if (dn) {
        keys[vk] = 0x80 | ((keys[vk] ^ 1) & 1);
        post_msg(main_wnd, 0x100, vk, 1);
    } else {
        keys[vk] &= 1;
        post_msg(main_wnd, 0x101, vk, 0xc0000001);
    }
}
static int vkey(int s) {
    if (s >= 'a' && s <= 'z')
        return s - 32;
    if (s >= '0' && s <= '9')
        return s;
    switch (s) {
    case 13:
        return 13;
    case 27:
        return 27;
    case 8:
        return 8;
    case 9:
        return 9;
    case 32:
        return 32;
    case 127:
        return 46;
    case '-':
        return 0xbd;
    case '=':
        return 0xbb;
    case '.':
        return 0xbe;
    case ',':
        return 0xbc;
    case '/':
        return 0xbf;
    }
    if (s & 0x40000000) {
        int c = s & 0xffff;
        if (c >= 58 && c <= 69)
            return 0x70 + c - 58;
        switch (c) {
        case 79:
            return 39;
        case 80:
            return 37;
        case 81:
            return 40;
        case 82:
            return 38;
        case 73:
            return 45;
        case 74:
            return 36;
        case 75:
            return 33;
        case 77:
            return 35;
        case 78:
            return 34;
        case 224:
        case 228:
            return 17;
        case 225:
        case 229:
            return 16;
        case 226:
        case 230:
            return 18;
        case 88:
            return 13;
        case 87:
            return 0x6b;
        case 86:
            return 0x6d;
        }
        if (c >= 89 && c <= 97)
            return 0x61 + c - 89;
        if (c == 98)
            return 0x60;
    }
    return 0;
}
void host_zoom(float d);
// 垂直同步：60/75 Hz 屏每次刷新画一帧；120/144 Hz 屏隔一次画一帧（游戏卷屏按帧推进，太快会失控）
#ifdef __APPLE__
#define CMD (KMOD_LGUI | KMOD_RGUI)
#define CMD_NAME "Cmd"
#else
#define CMD (KMOD_LCTRL | KMOD_RCTRL)
#define CMD_NAME "Ctrl"
#endif
static int info_on, refresh_hz = 60, vs_int = 1;
static double ft_last, ft_t0, ft_max, sh_fps, sh_max;
static int ft_n, st0, sh_step;
extern int in_battle;
int scene_stat(int k);
float gfx_text(float x, float y, float sz, const char *s, u32 col);
static void set_vsync(void) {
    SDL_DisplayMode m;
    int d = SDL_GetWindowDisplayIndex(win);
    refresh_hz = 60;
    if (d >= 0 && !SDL_GetCurrentDisplayMode(d, &m) && m.refresh_rate > 0)
        refresh_hz = m.refresh_rate;
    vs_int = refresh_hz > 85 ? (refresh_hz + 10) / 60 : 1;
    if (vs_int < 1)
        vs_int = 1;
    int r = SDL_GL_SetSwapInterval(test_mode ? 0 : vs_int == 1 ? -1 : vs_int);
    if (r && !test_mode)
        r = SDL_GL_SetSwapInterval(vs_int);
    h_log("display %d Hz, swap interval %d (%d)\n", refresh_hz, vs_int, r);
}
static void set_grab(void) {
    SDL_SetWindowGrab(win, full && focus_on && !test_mode);
}
static double pt_last, pt_max;
static int pt_n[4];
static double tm_sum[3], tm_max[3], t_swap, sh_game, test_ms;
static int test_go;
static void tm_add(int k, double d) {
    if (d > 2)
        return;
    tm_sum[k] += d * 1000;
    if (d * 1000 > tm_max[k])
        tm_max[k] = d * 1000;
}
static double sw_prev;
int full_res;  // full_res：4K 屏上战场按屏幕原分辨率画（Cmd+R 切换，默认 2K）
static void cfg_path(char *p) {
    snprintf(p, 1300, "%s/full-resolution.txt", save_dir);
}
static void cfg_load(void) {
    char p[1300];
    cfg_path(p);
    FILE *f = os_fopen(p, "r");
    full_res = f != NULL;
    if (f)
        fclose(f);
}
static void cfg_flip(void) {
    char p[1300];
    cfg_path(p);
    full_res = !full_res;
    if (full_res) {
        FILE *f = os_fopen(p, "w");
        if (f) {
            fprintf(f, "1\n");
            fclose(f);
        }
    } else
        os_remove(p);
    h_log("full resolution %d\n", full_res);
}
// 画质“自动”（每秒看一次）：连续几秒达不到屏幕刷新率，而且慢在显卡、不是慢在游戏本身时，降一级。
// 之后顺畅了一分钟就试着升回去（可能只是别的程序一时占用了显卡）；又变慢的话就不再试
static void auto_level(void) {
    static int slow, good, tried, keep;
    double want = (double)refresh_hz / vs_int;
    if (gfx_opt >= 0 || !in_battle || paused_on || fr_on)
        return;
    if (sh_fps < want * .8 && sh_game * sh_fps < 500) {
        good = 0;
        if (++slow < 4 || gfx_level > 1)
            return;
        keep = tried;
        scene_level(gfx_level + 1);
    } else {
        slow = 0;
        good = sh_fps > want * .95 ? good + 1 : 0;
        if (good < 60)
            return;
        good = 0;
        tried = gfx_level && !keep;
        if (!tried)
            return;
        scene_level(gfx_level - 1);
    }
    slow = 0;
    h_log("%.0f of %.0f pictures per second: graphics level %d\n", sh_fps, want, gfx_level);
}
static void info_draw(void) {
    double t = host_time();
    ft_last = t;
    ft_n++;
    if (t - ft_t0 >= 1) {
        sh_fps = ft_n / (t - ft_t0);
        sh_max = ft_max * 1000;
        sh_step = (int)((scene_stat(0) - st0) / (t - ft_t0) + .5);
        st0 = scene_stat(0);
        ft_max = 0;
        ft_t0 = t;
        int k = ft_n ? ft_n : 1;
        sh_game = tm_sum[0] / k;
        {
            extern int n_pass, n_draw;
            h_log("fps %.1f max %.1f ms steps %d/s battle %d  game %.1f/%.1f draw %.1f/%.1f wait %.1f/%.1f  gl %.1f/%.1f\n",
                  sh_fps, sh_max, sh_step, in_battle, tm_sum[0] / k, tm_max[0], tm_sum[1] / k, tm_max[1], tm_sum[2] / k,
                  tm_max[2], n_pass / (float)k, n_draw / (float)k);
            n_pass = n_draw = 0;
        }
        if (!test_mode)
            auto_level();
        memset(tm_sum, 0, sizeof tm_sum);
        memset(tm_max, 0, sizeof tm_max);
        ft_n = 0;
    }
    if (!info_on)
        return;
    char b[8][120];
    float z = wh / 45.f;
    if (z < 14)
        z = 14;
    int n = 0;
    snprintf(b[n++], 120, game_english ? "Display  %d Hz   Window  %d x %d" : "刷新率  %d Hz   窗口  %d x %d", refresh_hz, ww, wh);
    snprintf(b[n++], 120, game_english ? "%.1f fps   Slowest frame  %.1f ms" : "每秒 %.1f 帧   最慢一帧  %.1f ms", sh_fps, sh_max);
    if (test_ms > 0)
        snprintf(b[n++], 120, game_english ? "Speed test  %.1f ms per frame, up to %d fps" : "性能测试  每帧 %.1f ms，约每秒 %d 帧",
                 test_ms, (int)(1000 / test_ms));
    else
        snprintf(b[n++], 120, "%s", game_english ? "Press " CMD_NAME "+T for a speed test" : "按 " CMD_NAME "+T 测试性能");
    if (in_battle) {
        snprintf(b[n++], 120, game_english ? "Simulation  %d steps per second" : "游戏逻辑  每秒 %d 步", sh_step);
        snprintf(b[n++], 120, game_english ? "Battle view  %d x %d (original 480 x 448)   Mechs  %d"
                                            : "视野  %d x %d（原版 480 x 448）   机甲  %d", scene_stat(1), scene_stat(2),
                 scene_stat(3));
        const char *hint = ww <= 2900 ? "" : game_english ? "   " CMD_NAME "+R   2K / full" : "   " CMD_NAME "+R   2K / 全分辨率";
        snprintf(b[n++], 120, game_english ? "Rendering  %d x %d%s" : "渲染分辨率  %d x %d%s", scene_stat(4), scene_stat(5), hint);
    }
    q_begin(0, ww, wh, 0, wh, ww, 0);
    q_quad(white_tex, z * .5f, z * .5f, z * 37, z * (1.35f * n + .8f), 0, 0, 1, 1, RGBA(0, 0, 0, 170), BL_ALPHA);
    for (int i = 0; i < n; i++)
        gfx_utf8(z, z * (.8f + 1.35f * i), z, b[i], RGBA(255, 226, 150, 255));
    q_flush();
    gfx_untarget();
}
// 窗口模式：按所在显示器的可用区域取大小（宽高比与屏幕一致），并居中
static void fit_window(void) {
    SDL_Rect u, b;
    int d = SDL_GetWindowDisplayIndex(win);
    if (d < 0 || SDL_GetDisplayUsableBounds(d, &u) || SDL_GetDisplayBounds(d, &b) || b.w < 1)
        return;
    float a = (float)b.h / b.w;
    int w = (int)(u.w * .69f), h = (int)(w * a);
    if (h > u.h - 44) {
        h = u.h - 44;
        w = (int)(h / a);
    }
    SDL_SetWindowSize(win, w, h);
    SDL_SetWindowPosition(win, u.x + (u.w - w) / 2, u.y + 28 + (u.h - 28 - h) / 2);
    h_log("window mode %dx%d on display %dx%d\n", w, h, b.w, b.h);
}
static void got_focus(int on) {
    if (on == focus_on)
        return;
    focus_on = on;
    memset(keys, 0, 256);
    up_wait[0] = up_wait[1] = 0;
    scene_btn(-1, 0, 0);
    snd_pause(!on);
    set_grab();
    if (on)
        set_vsync();
}
static void ev_pump(void) {
    SDL_Event e;
    while (SDL_PollEvent(&e))
        switch (e.type) {
        case SDL_QUIT:
        send_quit:
            post_msg(main_wnd, 0x10, 0, 0);
            if (++quit_ask > 1)
                host_quit(0);
            break;
        case SDL_MOUSEMOTION:
            if (mouse_window(e.motion.x, e.motion.y) >= 0)
                post_msg(main_wnd, 0x200, mkf(), lp());
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (!focus_on) {
                if (e.type == SDL_MOUSEBUTTONUP)
                    got_focus(1);
                break;
            }
            if (e.button.button == 1 || e.button.button == 3) {
                int moved = mouse_window(e.button.x, e.button.y);
                if (moved < 0) {
                    // 窗口最小化期间没有可用的画布，不沿用旧坐标发送点击。
                    if (e.type == SDL_MOUSEBUTTONUP) {
                        scene_btn(-1, 0, 0);
                        keys[1] = keys[2] = up_wait[0] = up_wait[1] = 0;
                    }
                    break;
                }
                // 菜单和地图要先知道鼠标在哪里才接受点击；换画面后鼠标没动过时补发一次
                if (moved || (!in_battle && e.type == SDL_MOUSEBUTTONDOWN))
                    post_msg(main_wnd, 0x200, mkf(), lp());
                btn(e.button.button, e.type == SDL_MOUSEBUTTONDOWN);
            }
            break;
        case SDL_MOUSEWHEEL: {
            float d = e.wheel.py;
            if (d == 0)
                d = e.wheel.y;
            if (d != (int)d)
                d *= .25f;
            host_zoom(d > 1.5f ? 1.5f : d < -1.5f ? -1.5f : d);
            break;
        }
        case SDL_KEYDOWN: {
            int m = e.key.keysym.mod;
            if ((m & CMD) && e.key.keysym.sym == 'q')
                goto send_quit;
            if (((m & CMD) && e.key.keysym.sym == 'f') || ((m & (KMOD_LALT | KMOD_RALT)) && e.key.keysym.sym == 13)) {
                full = !full;
                SDL_SetWindowFullscreen(win, full ? 0x1001 : 0);
                if (!full)
                    fit_window();
                set_vsync();
                set_grab();
                mouse_refresh();
                break;
            }
            if ((m & CMD) && e.key.keysym.sym == 'i') {
                info_on = !info_on;
                break;
            }
            if ((m & CMD) && e.key.keysym.sym == 'r') {
                cfg_flip();
                break;
            }
            if ((m & CMD) && e.key.keysym.sym == 't') {
                test_go = m & 3 ? 2 : 1;
                info_on = 1;
                break;
            }
#ifdef __APPLE__
            if (m & CMD)
                break;
#endif
            key(vkey(e.key.keysym.sym), 1, e.key.repeat);
            break;
        }
        case SDL_KEYUP:
            key(vkey(e.key.keysym.sym), 0, 0);
            break;
        case SDL_WINDOWEVENT:
            if (e.window.event == 13)
                got_focus(0);
            else if (e.window.event == 12) {
                SDL_StopTextInput();  // 关掉输入法，按快捷键时就不会弹出候选框
                got_focus(1);
            } else if (e.window.event == 18)
                set_vsync();
            // 窗口大小、鼠标进入、重新获得焦点或更换显示器，静止的指针也要重新定位。
            if (e.window.event == 6 || e.window.event == 10 || e.window.event == 12 || e.window.event == 18)
                mouse_refresh();
            break;
        }
}
// 自动测试直接比对游戏交给音频设备的 PCM 数据，检查语音资源、频率和事件映射。
static void check_voices(void) {
    int count = 0;
    for (int i = 0; i < 28; i++) {
        int id = i < 15 ? 5100 + i : 5200 + i - 15;
        char name[32];
        long len;
        snprintf(name, sizeof name, "en/%d.wav", id);
        const u8 *p = pak_get(name, &len);
        if (!p || len <= 44)
            die("missing voice %d", id);
        for (int j = 1; j < 2048; j++) {
            const SBuf *b = sb + j;
            if (b->used && b->mem && b->n == len - 44 && b->ch == 1 && b->bits == 16 && b->rate == 44100 &&
                b->freq == 44100 && !memcmp(PTR(b->mem), p + 44, b->n)) {
                count++;
                break;
            }
        }
    }
    h_log("English PCM buffers matched: %d/28\n", count);
}
static void view_film(const char *n, int seek);
static void script(void) {
    if (iev < nev && ev[iev].t <= 1000 + frames * dt_ms) {
        char *c = ev[iev++].c;
        int x, y, button;
        char n[60];
        if (sscanf(c, "pointer %d %d %d", &button, &x, &y) == 3) {
            // 仅在测试脚本中向本窗口的 SDL 队列送入逻辑坐标，走与真实鼠标相同的路径。
            SDL_Event e = { 0 };
            if (button == 0) {
                e.type = SDL_MOUSEMOTION;
                e.motion.x = x;
                e.motion.y = y;
            } else if (button == 1 || button == -1 || button == 3 || button == -3) {
                e.type = button > 0 ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
                e.button.button = abs(button);
                e.button.state = button > 0;
                e.button.x = x;
                e.button.y = y;
            } else
                die("invalid pointer event");
            if (SDL_PushEvent(&e) < 1)
                die("SDL pointer event failed");
        } else if (sscanf(c, "winsize %d %d", &x, &y) == 2 && x >= 640 && x <= 4096 && y >= 360 && y <= 2160 && x >= y)
            SDL_SetWindowSize(win, x, y);
        else if (sscanf(c, "gmove %d %d", &x, &y) == 2) {
            mouse_x = x;
            mouse_y = y;
            unmap();
            post_msg(main_wnd, 0x200, mkf(), lp());
        } else if (sscanf(c, "move %d %d", &x, &y) == 2) {
            mouse_at(x, y);
            post_msg(main_wnd, 0x200, mkf(), lp());
        } else if (!strncmp(c, "down", 4))
            btn(1, 1);
        else if (!strncmp(c, "up", 2))
            btn(1, 0);
        else if (!strncmp(c, "rdown", 5))
            btn(3, 1);
        else if (!strncmp(c, "rup", 3))
            btn(3, 0);
        else if (sscanf(c, "key %d", &x) == 1) {
            key(x, 1, 0);
            key(x, 0, 0);
        } else if (sscanf(c, "kdown %d", &x) == 1)
            key(x, 1, 0);
        else if (sscanf(c, "kup %d", &x) == 1)
            key(x, 0, 0);
        else if (!strncmp(c, "killenemy", 9)) {
            void cheat_kill(int);
            cheat_kill(0);
        } else if (!strncmp(c, "killme", 6)) {
            void cheat_kill(int);
            cheat_kill(1);
        } else if (sscanf(c, "zoom %d", &x) == 1)
            host_zoom(x);
        else if (!strncmp(c, "info", 4))
            info_on = !info_on;
        else if (sscanf(c, "bench %d", &x) == 1)
            test_go = x;
        else if (!strncmp(c, "fullres", 7))
            cfg_flip();
        else if (sscanf(c, "paused %d", &x) == 1)
            paused_on = x;
        else if (!strncmp(c, "tap", 3)) {
            btn(1, 1);
            btn(1, 0);
        } else if (sscanf(c, "speed %d", &x) == 1)
            R32(R32(0x52cddc) + 0x18) = x;
        else if (!strncmp(c, "nogl", 4)) {
            extern int no_gl;
            no_gl = 1;
        } else if (!strncmp(c, "mark", 4)) {
            h_log("[%.0f/%.0f] mark %d  slowest %.1f ms, of %d pictures over 6/9/13.3 ms: %d %d %d\n", 1000 + frames * dt_ms,
                  gclock, scene_stat(0), pt_max, pt_n[0], pt_n[1], pt_n[2], pt_n[3]);
            pt_max = 0;
            memset(pt_n, 0, sizeof pt_n);
        } else if (!strncmp(c, "voices", 6))
            check_voices();
        else if (sscanf(c, "filmshot %59s %d", n, &x) == 2 && x >= 0 &&
                 (!strcmp(n, "gen0") || !strcmp(n, "a0") || !strcmp(n, "b0") || !strcmp(n, "c0")))
            view_film(n, x);
        else if (sscanf(c, "shot %59s", n) == 1)
            snap(n);
        else if (sscanf(c, "mir %59s", n) == 1) {
            extern void gfx_dump(const char *);
            gfx_dump(n);
        } else if (!strncmp(c, "end", 3))
            host_quit(0);
    }
}
static void load_script(const char *fn) {
    FILE *f = fopen(fn, "r");
    char l[200];
    u32 t = 1000;
    while (f && nev < 19990 && fgets(l, 200, f)) {
        if (l[0] == '#' || l[0] == '\n')
            continue;
        int d, n = 0;
        sscanf(l, "%d %n", &d, &n);
        t += d;
        ev[nev].t = t;
        l[strcspn(l, "\n")] = 0;
        int x, y, gg = l[n] == 'g', rr = !strncmp(l + n + gg, "rclick", 6);
        if (sscanf(l + n + gg, rr ? "rclick %d %d" : "click %d %d", &x, &y) == 2) {
            snprintf(ev[nev++].c, 80, "%smove %d %d", gg ? "g" : "", x, y);
            t += 40;
            ev[nev].t = t;
            strcpy(ev[nev++].c, rr ? "rdown" : "down");
            t += 90;
            ev[nev].t = t;
            strcpy(ev[nev++].c, rr ? "rup" : "up");
            continue;
        }
        snprintf(ev[nev].c, 80, "%s", l + n);
        nev++;
    }
    if (f)
        fclose(f);
}
// 测速（Cmd+T）：不等屏幕刷新，把当前画面连续画很多遍再取平均。平时显卡会自动降频，只看平时的用时会误以为很吃力
static void draw_once(void) {
    if (scene_active()) {
        extern void scene_frame(int, int);
        scene_frame(ww, wh);
    } else
        gfx_frame(ww, wh);
    glFlush();
}
static double bench(int warm, int n) {
    for (int i = 0; i < warm; i++)
        draw_once();
    glFinish();
    double t = host_time();
    for (int i = 0; i < n; i++)
        draw_once();
    glFinish();
    return (host_time() - t) * 1000 / n;
}
static int fr_n;
static double fr_t0;
static void free_start(void) {
    fr_on = 1;
    fr_n = 0;
    fr_t0 = 0;
    SDL_GL_SetSwapInterval(0);
}
static void free_step(void) {
    double t = host_time();
    if (!fr_t0)
        fr_t0 = t;
    if (fr_on == 1 && t - fr_t0 > .7) {
        fr_on = 2;
        fr_t0 = t;
        fr_n = 0;
    } else if (fr_on == 2) {
        fr_n++;
        if (t - fr_t0 > 2.5) {
            double r = fr_n / (t - fr_t0);
            test_ms = 1000 / r;
            h_log("speed test: whole game without waiting for the screen: %.0f pictures per second (%.2f ms each)\n", r, test_ms);
            fr_on = 0;
            set_vsync();
            ft_last = host_time();
            ft_max = 0;
        }
    }
}
static void speed_test(int all) {
    free_start();
    if (!all)
        return;
    extern float rs_force;
    extern void scene_msaa(int);
    double d = bench(60, 120);
    h_log("battlefield drawing alone %.2f ms, game part %.2f ms\n", d, sh_game);
    if (scene_active()) {
        extern int gl_prof;
        extern double gl_st[10];
        static const char *SN[10] = {
            "ground tiles", "machine shadow map", "shadows on ground", "light map", "ground", "objects", "smoke+light",
            "fog",          "bars+antialias",     "to window"
        };
        memset(gl_st, 0, sizeof gl_st);
        gl_prof = 1;
        for (int i = 0; i < 60; i++)
            draw_once();
        gl_prof = 0;
        for (int i = 0; i < 10; i++)
            h_log("  %-20s %.2f ms\n", SN[i], gl_st[i] / 60);
        static const int S[3] = { 4096, 2048, 3072 };
        for (int i = 0; i < 3; i++) {
            mech_sm(S[i]);
            h_log("  shadow map %d: %.2f ms\n", S[i], bench(20, 60));
        }
        static const float R[4] = { 1, .8889f, .75f, .5f };
        for (int a = 4; a >= 1; a /= 2) {
            scene_msaa(a);
            for (int i = 0; i < 4; i++) {
                rs_force = R[i];
                h_log("  antialias %d scale %.2f: %.2f ms\n", a, R[i], bench(20, 60));
            }
        }
        rs_force = 0;
        scene_level(gfx_level);
    }
    last_t = ft_last = t_swap = sw_prev = host_time();
}
// 切到别的程序时整局游戏（时间、声音、画面）都停住，回来再继续；窗口模式下画面上写明“已暂停”
static void pause_draw(void) {
    float z = wh / 14.f;
    const char *a = game_english ? "Paused" : "已暂停";
    const char *b = game_english ? "Click to resume" : "点击继续游戏";
    q_begin(0, ww, wh, 0, wh, ww, 0);
    q_quad(white_tex, 0, 0, ww, wh, 0, 0, 1, 1, RGBA(0, 0, 0, 130), BL_ALPHA);
    q_quad(white_tex, 0, wh * .42f - z * .55f, ww, z * 3.0f, 0, 0, 1, 1, RGBA(0, 0, 0, 150), BL_ALPHA);
    float w1 = gfx_utf8(0, -999, z, a, 0), w2 = gfx_utf8(0, -999, z * .42f, b, 0);
    gfx_utf8((ww - w1) / 2, wh * .42f, z, a, RGBA(255, 226, 150, 255));
    gfx_utf8((ww - w2) / 2, wh * .42f + z * 1.35f, z * .42f, b, RGBA(235, 235, 235, 255));
    q_flush();
    gfx_untarget();
}
static void frame(void);
static void pause_wait(void) {
    h_log("paused\n");
    paused_on = 1;
    for (int n = 0; !focus_on && !quit_ask; n++) {
        if (n % 8 == 0)
            frame();
        SDL_Delay(25);
        ev_pump();
        if (n > 20 && (SDL_GetWindowFlags(win) & 0x240) == 0x200)
            got_focus(1);
    }
    paused_on = 0;
    last_t = ft_last = t_swap = sw_prev = host_time();
    h_log("going on\n");
}
static void frame(void) {
    static int skip = -1, pre = 40;
    if (skip < 0) {
        skip = getenv("SKIP") ? atoi(getenv("SKIP")) : 1;
        if (getenv("PRE"))
            pre = atoi(getenv("PRE"));
    }
    extern int ov_off;
    int off = 0;
    if (test_mode && skip > 1) {
        off = frames % skip != 0;
        for (int k = iev; k < nev && k < iev + 6; k++)
            if ((!strncmp(ev[k].c, "shot", 4) || !strncmp(ev[k].c, "mir", 3)) && ev[k].t <= 1000 + (frames + pre) * dt_ms)
                off = 0;
        ov_off = off && (frames + 1) % skip != 0;
        for (int k = iev; k < nev && k < iev + 6; k++)
            if ((!strncmp(ev[k].c, "shot", 4) || !strncmp(ev[k].c, "mir", 3)) && ev[k].t <= 1000 + (frames + pre + 6) * dt_ms)
                ov_off = 0;
    }
    if (off) {
        double pn = host_time(), pd = (pn - pt_last) * 1000;
        pt_last = pn;
        if (pd < 1000) {
            if (pd > pt_max)
                pt_max = pd;
            pt_n[0]++;
            pt_n[1] += pd > 6;
            pt_n[2] += pd > 9;
            pt_n[3] += pd > 13.3;
        }
        now_s = gclock * .001;
        script();
        frames++;
        return;
    }
    double tf0 = host_time();
    if (t_swap > 0)
        tm_add(0, tf0 - t_swap);
    int pw, ph;
    SDL_GL_GetDrawableSize(win, &pw, &ph);
    if (pw < 1 || ph < 1)
        return;
    if (pw != ww || ph != wh) {
        ww = pw;
        wh = ph;
        mouse_refresh();
    }
    now_s = gclock * .001;
    gfx_tick();
    if (scene_active()) {
        extern void scene_frame(int, int);
        extern int scene_zoomed(void);
        scene_frame(ww, wh);
        if (scene_zoomed() && !test_mode) {
            int a = mouse_x, b = mouse_y;
            map_mouse(host_mx, host_my, &mouse_x, &mouse_y);
            if (a != mouse_x || b != mouse_y)
                post_msg(main_wnd, 0x200, mkf(), lp());
        }
    } else
        gfx_frame(ww, wh);
    info_draw();
    if (paused_on)
        pause_draw();
    if (test_mode)
        script();
    double tf1 = host_time();
    tm_add(1, tf1 - tf0);
    SDL_GL_SwapWindow(win);
    t_swap = host_time();
    tm_add(2, t_swap - tf1);
    {
        double d = t_swap - sw_prev;
        if (sw_prev > 0 && d > ft_max && d < 2)
            ft_max = d;
        sw_prev = t_swap;
    }
    frames++;
}
double host_time(void) {
    return SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
}
void host_size(int *w, int *h) {
    SDL_GL_GetDrawableSize(win, w, h);
    if (*w < 1 || *h < 1) {
        *w = ww > 0 ? ww : 800;
        *h = wh > 0 ? wh : 600;
    }
}
double host_dt(void) {
    return dt_ms;
}
double host_clock(void) {
    return gclock;
}
// 战场视野：横向固定 960 像素（原版 480 的两倍），纵向按窗口比例
void host_view(void) {
    extern int view_w, view_h;
    int w, h;
    host_size(&w, &h);
    float u = h / 600.f, a = fmaxf(1.f, (w - 160 * u) / (h - 32 * u));
    int vw = 960, vh = (int)(960 / a / 8 + .5f) * 8;
    // 超宽屏上仍要容纳 600 高的完整侧栏，坐标和侧栏纹理才能一一对应。
    if (vh < 568)
        vh = 568;
    if (vh > 840)
        vh = 840;
    view_w = vw + 160;
    view_h = vh + 32;
    h_log("battle view %dx%d in window %dx%d, game speed option %d\n", vw, vh, w, h, R32(R32(0x52cddc) + 0x18));
}
void scene_tick(int redraw);
static void frame_end(void) {
    if (test_go) {
        int a = test_go == 2;
        test_go = 0;
        speed_test(a);
    }
    frame();
    if (fr_on)
        free_step();
    btn_tick();
    if (!test_mode) {
        double t = host_time(), d = (t - last_t) * 1000;
        if (d < 5 && !fr_on) {
            SDL_Delay((u32)(5 - d));
            t = host_time();
            d = (t - last_t) * 1000;
        }
        last_t = t;
        if (d > 50)
            d = 50;
        static double av = 16.667;
        av += (d - av) * .05;
        dt_ms = fabs(d - av) < 4 ? av : d;
    }
    ev_pump();
    if (!focus_on && !test_mode && !quit_ask)
        pause_wait();
}
void host_poll(int idle) {
    calls = 0;
    if (!idle)
        return;
    double st = dt_ms / NSUB;
    gclock += st;
    fr_acc += st;
    if (fr_acc < dt_ms - st * .01) {
        scene_tick(fr_acc > dt_ms - st * 1.5);
        return;
    }
    fr_acc = 0;
    scene_tick(0);
    frame_end();
}
// ---------- 影片 ----------
static int film_path(const char *n, char *o) {
    char b[64];
    int i = 0;
    for (; n[i] && n[i] != '.' && i < 60; i++)
        b[i] = n[i] >= 'A' && n[i] <= 'Z' ? n[i] + 32 : n[i];
    b[i] = 0;
    // 原程序还会请求旧的厂标短片。保留旧文件名的兼容性，但不导入、播放或分发短片。
    if (!strcmp(b, "overmax0"))
        return -1;
    for (int k = 0; k < 4; k++) {
        snprintf(o, 1200, "%s/films/%s.%s", k & 1 ? save_dir : res_dir, b, k & 2 ? "avi" : "mpg");
        if (os_stat(o, NULL, NULL, NULL))
            return 1;
    }
    return 0;
}
int host_film(const char *n) {
    char p[1200];
    return film_path(n, p) != 0;
}
int host_films(void) {
    static const char *const N[STORY_FILMS] = { "a0", "b0", "c0", "gen0" };
    int n = 0;
    for (int i = 0; i < STORY_FILMS; i++)
        n += host_film(N[i]);
    return n;
}
// 片头的前四张字卡本来只有约 1 秒，头两张在切到下一镜后多留一行字幕。
static void film_titles(const Film *m, double now, float h) {
    const char *caption = NULL;
    if (m->intro && now >= 77.15) {
        // 导入的旧版片头末尾另有一行公司信息，在两种语言下都遮掉这一行。
        q_quad(white_tex, 0, wh * .5f + h * .348f, ww, h * .152f + 1, 0, 0, 1, 1, RGBA(0, 0, 0, 255), BL_NONE);
    }
    if (m->intro && !game_english)
        return;
    if (m->intro) {
        static const struct {
            double start, end;
            const char *title, *subtitle;
        } cards[] = {
            {9.42, 10.76, "PEACE", "The world has forgotten what peace means."},
            {32.02, 33.17, "WAR", "The shadow of war descends."},
            {43.89, 45.16, "TYRANNY     DIVISION", NULL},
            {54.84, 56.08, "SALVATION     DESTRUCTION", NULL}
        };
        for (int i = 0; i < 4; i++) {
            double t = now - cards[i].start;
            if (t < 0)
                break;
            if (now < cards[i].end) {
                const char *s = cards[i].title;
                float z = h * .071f, w = gfx_text(0, 0, z, s, 0);
                q_quad(white_tex, 0, (wh - h) / 2, ww, h, 0, 0, 1, 1, RGBA(0, 0, 0, 255), BL_NONE);
                int red = 235 - (int)(t * 63);
                gfx_text((ww - w) / 2, (wh - z) / 2, z, s, RGBA(red, 46, 35, 255));
            }
            if (t < 2.55)
                caption = cards[i].subtitle;
        }
        if (now >= 75.1 && now < 79.45)
            caption = "METAL KNIGHT   /   DARK FRONT";
    } else if (m->firehawk) {
        // 中英文的冷笑与停顿不在同一时刻，单独对齐两种原声。
        if (now >= 80.70 && now < (game_english ? 84.30 : 83.73))
            caption = game_english ? "White. This is your last chance." : "怀特，这是你最后的机会啦。";
        if (now >= (game_english ? 84.42 : 83.78) && now < 85.63)
            caption = game_english ? "[chuckles]" : "（冷笑）";
        if (now >= 89.06 && now < 90.78)
            caption = game_english ? "You madman!" : "你这个疯子！";
        if (now >= (game_english ? 90.97 : 91.11) && now < 93.82)
            caption = game_english ? "I fight only for freedom and democracy!" : "我只会为自由和民主而战！";
        if (now >= (game_english ? 93.90 : 93.98) && now < 95.40)
            caption = game_english ? "Go to hell!" : "见鬼去吧！";
    }
    if (!caption)
        return;
    float z = h * .051f, w = gfx_utf8(0, 0, z, caption, 0);
    float x = (ww - w) / 2, y = wh * .5f + h * .37f;
    q_quad(white_tex, x - z * .40f, y - z * .14f, w + z * .8f, z * 1.38f, 0, 0, 1, 1, RGBA(0, 0, 0, 190), BL_ALPHA);
    gfx_utf8(x, y, z, caption, RGBA(255, 248, 230, 255));
}
void film_play(const char *n) {
    if (test_mode && !getenv("FILMS"))
        return;
    view_film(n, -1);
}
static void view_film(const char *n, int seek) {
    char p[1200];
    if (film_path(n, p) <= 0)
        return;
    Film *m = film_open(p);
    if (!m) {
        h_log("film %s cannot be played\n", p);
        return;
    }
    int w = m->w, h = m->h, st = 1;
    u8 *rgb = calloc(w * h, 4);
    GLuint t = tex_make(w, h, rgb, 0, 1);
    snd_film(m);
    double t0 = host_time();
    keys[27] = keys[13] = keys[32] = keys[1] = 0;
    tap = 0;
    while (st >= 0 && !tap && !quit_ask) {
        double now = seek < 0 ? host_time() - t0 : seek * .001;
        st = film_picture(m, now, rgb);
        if (st > 0) {
            glBindTexture(GL_TEXTURE_2D, t);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgb);
        }
        SDL_GL_GetDrawableSize(win, &ww, &wh);
        float s = (float)ww / w < (float)wh / h ? (float)ww / w : (float)wh / h;
        q_begin(0, ww, wh, 0, wh, ww, 0);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        q_quad(t, (ww - w * s) / 2, (wh - h * s) / 2, w * s, h * s, 0, 0, 1, 1, ~0u, BL_NONE);
        film_titles(m, now, h * s);
        q_flush();
        if (seek >= 0) {
            char shot[96];
            snprintf(shot, sizeof shot, "%.55s-%d", n, seek);
            snap(shot);
            break;
        }
        SDL_GL_SwapWindow(win);
        snd_film_pump(m);
        ev_pump();
        if (!focus_on && !test_mode && !quit_ask) {
            double p0 = host_time();
            while (!focus_on && !quit_ask) {
                SDL_Delay(25);
                ev_pump();
            }
            t0 += host_time() - p0;
        }
        if (test_mode && now > 2)
            break;
    }
    snd_film(NULL);
    film_close(m);
    glDeleteTextures(1, &t);
    free(rgb);
    memset(keys, 0, 256);
    extern void flush_msgs(void);
    flush_msgs();
    last_t = sw_prev = host_time();
}
void host_snap(const char *n) {
    SDL_GL_GetDrawableSize(win, &ww, &wh);
    snap(n);
}
// ---------- 启动 ----------
static void log_open(void) {
    char a[1200], b[1200];
    snprintf(a, sizeof a, "%s/log.txt", save_dir);
    snprintf(b, sizeof b, "%s/log-before.txt", save_dir);
    os_rename(a, b);
    logfp = os_fopen(a, "w");
}
SDL_Window *host_win(void) {
    return win;
}
static int have_game(void) {  // 游戏文件：随程序带的，或第一次启动时准备好的
    char p[1200];
    for (int i = 0; i < 2; i++) {
        snprintf(game_dir, 1024, "%s/game", i ? save_dir : res_dir);
        snprintf(p, sizeof p, "%s/mk.exe", game_dir);
        if (os_stat(p, NULL, NULL, NULL))
            return 1;
    }
    return 0;
}
static int open_window(int small) {
    SDL_GL_SetAttribute(17, 3);  // OpenGL 3.3 core
    SDL_GL_SetAttribute(18, 3);
    SDL_GL_SetAttribute(21, 1);
    SDL_GL_SetAttribute(20, 2);
    SDL_GL_SetAttribute(5, 1);
    SDL_GL_SetAttribute(6, 0);
    int W = small ? 1120 : 1600, H = small ? 700 : 900;
    if (getenv("WIN"))
        sscanf(getenv("WIN"), "%dx%d", &W, &H);
    else if (small) {
        SDL_Rect desktop;
        if (!SDL_GetDisplayUsableBounds(0, &desktop) && desktop.w > 100 && desktop.h > 100) {
            float scale = fminf((desktop.w - 32) / 1120.f, (desktop.h - 64) / 700.f);
            if (scale < 1) {
                W = (int)(1120 * scale);
                H = (int)(700 * scale);
            }
        }
    }
    if (test_mode || small || getenv("WINDOWED"))
        full = 0;
    int hidden = test_mode && getenv("MKHIDDEN") ? 0x8 : 0;
    win = SDL_CreateWindow("DarkFront HD", 0x2fff0000, 0x2fff0000, W, H, 0x2 | 0x20 | 0x2000 | hidden | (full ? 0x1001 : 0));
    if (win)
        ctx = SDL_GL_CreateContext(win);
    if (!win || !ctx || gl_load((void *(*)(const char *))SDL_GL_GetProcAddress)) {
        h_log("window / OpenGL: %s\n", SDL_GetError());
        SDL_ShowSimpleMessageBox(0x10, "DarkFront HD",
                                 "This program needs a graphics card and driver with OpenGL 3.3 or newer.\n"
                                 "\xe9\x9c\x80\xe8\xa6\x81\xe6\x94\xaf\xe6\x8c\x81 OpenGL 3.3 "
                                 "\xe7\x9a\x84\xe6\x98\xbe\xe5\x8d\xa1\xe5\x92\x8c\xe9\xa9\xb1\xe5\x8a\xa8\xe3\x80\x82",
                                 NULL);
        return 0;
    }
    set_vsync();
    h_log("GL %s | %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
    SDL_GL_GetDrawableSize(win, &ww, &wh);
    h_log("window %dx%d\n", ww, wh);
    return 1;
}
int main(int argc, char **argv) {
    test_mode = getenv("MKSCRIPT") != NULL;
    if (test_mode && getenv("HZ") && atof(getenv("HZ")) > 0)
        dt_ms = 1000 / atof(getenv("HZ"));  // 测试：假定的屏幕刷新率
    log_on = getenv("MKLOG") != NULL;
    os_paths(res_dir, save_dir, 1024);
    os_mkdirs(save_dir);
    log_open();
    h_log("DarkFront HD " VERSION " on %s, %d processors\n", os_name(), os_cores());
    settings_load();
    if (test_mode)
        load_script(getenv("MKSCRIPT"));
    SDL_SetHint("SDL_VIDEO_MAC_FULLSCREEN_SPACES", "0");
    SDL_SetHint("SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS", "1");
    SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "permonitorv2");
    if (SDL_Init(0x20 | 0x10 | 0x4000)) {
        h_log("SDL_Init: %s\n", SDL_GetError());
        return 3;
    }
    // 拖到程序图标上的文件夹：Windows 作为参数传来，macOS 在启动后作为拖放事件传来
    const char *from = argc > 1 && argv[1][0] != '-' && argv[1][0] ? argv[1] : NULL;
#ifdef __APPLE__
    SDL_Event ev0;
    while (!from && SDL_PollEvent(&ev0))
        if (ev0.type == SDL_DROPFILE)
            from = ev0.drop.file;
#endif
    int setup = from || !have_game() || host_films() < STORY_FILMS || setup_wanted();
    if (!open_window(setup))
        return 3;
    M = h_bigalloc(0x40000000ull);
    gfx_init();
    scene_init();
    if (gfx_opt > 0)
        scene_level(gfx_opt);
    if (!choose_language(&from)) {
        SDL_Quit();
        return 0;
    }
    setup |= from != NULL;
    h_log("language %s\n", game_english ? "en" : "zh");
    if (setup) {
        if (!setup_run(from) || !have_game() || host_films() < STORY_FILMS)
            return 0;
        gfx_repack();
        if (!test_mode && !getenv("WINDOWED")) {
            full = 1;
            SDL_SetWindowFullscreen(win, 0x1001);
            set_vsync();
        }
    }
    SDL_StopTextInput();
    SDL_ShowCursor(0);
    SDL_GL_GetDrawableSize(win, &ww, &wh);
    mouse_refresh();
    win_load("mk.exe");
    cpu_init(0x401000, 0xba800);
    patch_init();
    load_module("Res00.dll");
    gfx_base_pal();
    gfx_hooks();
    scene_hooks();
    snd_init();
    cfg_load();
    last_t = host_time();
    R[ESP] -= 4;
    R32(R[ESP]) = STOP;
    cpu_run(game_entry);
    host_quit(0);
    return 0;
}
#ifdef _WIN32
// Windows 图形程序的入口：把命令行参数转成 UTF-8
#define WIN32_LEAN_AND_MEAN
#undef R
#include <windows.h>
#include <shellapi.h>
void SDL_SetMainReady(void);
int WINAPI WinMain(HINSTANCE a, HINSTANCE b, LPSTR c, int d) {
    int n = 0;
    wchar_t **w = CommandLineToArgvW(GetCommandLineW(), &n);
    char **v = calloc(n + 1, sizeof *v);
    for (int i = 0; i < n; i++) {
        v[i] = calloc(1, 2000);
        WideCharToMultiByte(CP_UTF8, 0, w[i], -1, v[i], 1999, NULL, NULL);
    }
    SDL_SetMainReady();
    return main(n, v);
}
#endif
