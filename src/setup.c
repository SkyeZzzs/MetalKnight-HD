#include "setup.h"
#include "sys.h"
#include "host.h"
#include "os.h"
#include "gfx.h"
#include "pak.h"
#include "sdlmin.h"
#include "import.h"
#include "hdmake.h"
#ifndef VERSION
#define VERSION "dev"
#endif
enum { ASK, WORK, WRONG, PICS, READY };
static int st, ww, wh, down, clicked;  // down：左键按着；clicked：这一帧里松开了左键
static float dnx, dny, upx, upy;  // 左键按下和松开的位置（按事件里的坐标，画面慢时也不会漏掉点击）
static int disc;                  // 游戏已经有了，只差光盘上的影片
static float px, py, mxp, myp;    // 一个设计单位等于几个像素；鼠标位置（设计单位，窗口高 700）
static double t0;
#define GOLD RGBA(255, 214, 120, 255)
#define WHITE RGBA(232, 236, 240, 255)
#define DIM RGBA(150, 162, 174, 255)
static float text(float x, float y, float s, const char *t, u32 c) {
    return gfx_utf8(x * px, y * px, s * px, t, c) / px;
}
static void box(float x, float y, float w, float h, u32 c) {
    q_quad(white_tex, x * px, y * px, w * px, h * px, 0, 0, 1, 1, c, BL_ALPHA);
}
static void frame_box(float x, float y, float w, float h, float t, u32 c) {
    box(x, y, w, t, c);
    box(x, y + h - t, w, t, c);
    box(x, y + t, t, h - 2 * t, c);
    box(x + w - t, y + t, t, h - 2 * t, c);
}
static int button(float x, float y, float w, float h, const char *zh, const char *en, int main_) {
#define IN(a, b) ((a) >= x && (a) < x + w && (b) >= y && (b) < y + h)
    int over = IN(mxp, myp), push = over && down && IN(dnx, dny);
    u32 c = main_  ? over ? RGBA(214, 92, 40, 255) : RGBA(178, 66, 26, 255)
             : over ? RGBA(74, 88, 102, 255)
                   : RGBA(50, 61, 73, 255);
    box(x, y + push, w, h, c);
    frame_box(x, y + push, w, h, 1, main_ ? RGBA(255, 170, 110, 130) : RGBA(150, 170, 190, 90));
    float a = text(0, -900, 19, zh, 0), b = text(0, -900, 14, en, 0), l = x + (w - a - b - 10) / 2;
    text(l, y + h / 2 - 11 + push, 19, zh, WHITE);
    text(l + a + 10, y + h / 2 - 7 + push, 14, en, RGBA(255, 255, 255, 190));
    return clicked && IN(dnx, dny) && IN(upx, upy);
#undef IN
}
// 左边一台走动的机甲（自己做的三维模型），每隔几秒换一台
static void show_mech(void) {
    static const int L[][4] = { { 5404, 7209, 11120, 3 }, { 5601, 7206, 11107, 5 }, { 5403, 7207, 11115, 1 },
                                { 5501, 7204, 11111, 2 }, { 5504, 7210, 11122, 6 }, { 5402, 7203, 11105, 4 } };
    double t = host_time() - t0;
    int k = (int)(t / 7) % 6;
    Mech m;
    memset(&m, 0, sizeof m);
    m.leg = L[k][0];
    m.body = L[k][1];
    m.weap = L[k][2];
    m.col = L[k][3];
    m.x = 60;
    m.y = 58;
    m.yaw = m.byaw = m.wyaw = (float)(3.9 + t * .35);
    m.phase = (float)(t * 26);
    m.moving = 1;
    m.flash = 1;  // 步幅
    now_s = t;
    q_flush();
    int n = (int)(860 * px);
    GLuint tex = portrait_tex(&m, n < 400 ? 400 : n > 1720 ? 1720 : n);
    q_begin(0, ww, wh, 0, wh, ww, 0);
    q_quad(tex, -210 * px, -60 * px, 860 * px, 860 * px, 0, 1, 1, 0, ~0u, BL_PREMUL);
}
static void bar(float x, float y, float w, float v) {
    box(x, y, w, 14, RGBA(20, 26, 33, 255));
    box(x, y, w * (v < 0 ? 0 : v > 1 ? 1 : v), 14, RGBA(226, 120, 44, 255));
    frame_box(x, y, w, 14, 1, RGBA(150, 170, 190, 90));
}
static void lines(float x, float y, const char *const *t, int n) {
    for (int i = 0; i < n; i++)
        if (i % 2)
            text(x, y + 22 + (i / 2) * 50, 14, t[i], DIM);
        else
            text(x, y + (i / 2) * 50, 18, t[i], WHITE);
}
static const char *trouble(char *extra) {
    extra[0] = 0;
    switch (im.err) {
    case IE_NOTHING:
        return "这里没有找到《铁甲风暴：黑色战线》\n"
               "No copy of Metal Knight: Dark Front was found there";
    case IE_MISSING:
        snprintf(extra, 400, "%s", im.detail);
        return "这份游戏缺少一些文件\nThis copy of the game is not complete. Missing:";
    case IE_VERSION:
        return "这份游戏的 mk.exe 是别的版本，本程序只认得《黑色战线》中文版\n"
               "This mk.exe is another version; only Dark Front (887,296 bytes) works";
    case IE_UNPACK:
        return "系统自带的工具打不开这个压缩包，请先解压，再选择那个文件夹\n"
               "This archive cannot be opened here. Please unpack it first, then choose the folder";
    case IE_NOGAME:
        return "这里只有影片，没有游戏本体，请再选择装好的游戏文件夹\n"
               "Only the films were found there. Please choose the installed game folder as well";
    case IE_NOFILM:
        for (int i = 0; i < 5; i++) {
            static const char *const N[] = { "A0.AVI", "B0.AVI", "C0.AVI", "GEN0.AVI", "OVERMAX0.AVI" };
            if (!host_film(N[i]))
                sprintf(extra + strlen(extra), "%s%s", extra[0] ? ", " : "", N[i]);
        }
        return "这里没有找齐光盘上的影片，还缺：\nNot all films of the disc were found there. Still missing:";
    case IE_SPACE:
        return "硬盘空间不够（大约需要 1.5 GB）\nNot enough free disk space (about 1.5 GB needed)";
    default:
        snprintf(extra, 400, "%s", im.detail);
        return "写入文件时出错\nA file could not be written";
    }
}
static int have_music(void) {
    extern char res_dir[1024];
    char p[1200];
    for (int i = 0; i < 4 * 31; i++) {
        snprintf(p, sizeof p, "%s/music/Track%02d.%s", i & 1 ? save_dir : res_dir, i / 4, i & 2 ? "wav" : "ogg");
        if (os_stat(p, NULL, NULL, NULL))
            return 1;
    }
    return 0;
}
static void draw(void) {
    float X = 520, W = 1120 * 1.f;
    q_begin(0, ww, wh, 0, wh, ww, 0);
    glClearColor(.075f, .092f, .115f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    float w = ww / px;
    (void)W;
    for (int i = 0; i < 24; i++)  // 底纹：淡淡的格线
        box(0, i * 32, w, 1, RGBA(120, 150, 180, 12));
    for (int i = 0; i < w / 32; i++)
        box(i * 32, 0, 1, 700, RGBA(120, 150, 180, 12));
    box(0, 0, 440, 700, RGBA(0, 0, 0, 40));
    show_mech();
    text(X, 58, 46, "DarkFront HD", GOLD);
    text(X, 118, 17, "《铁甲风暴：黑色战线》高清版播放程序", WHITE);
    text(X, 142, 14, "HD player for Metal Knight: Dark Front (1998)   version " VERSION, DIM);
    box(X, 172, 540, 1, RGBA(255, 214, 120, 70));
    char b[500], c[400];
    if (st == ASK || st == WRONG) {
        float y = 196;
        if (st == WRONG) {
            const char *s = trouble(c), *q = strchr(s, '\n');
            snprintf(b, sizeof b, "%.*s", (int)(q - s), s);
            box(X - 10, y - 8, 560, c[0] ? 82 : 58, RGBA(170, 50, 30, 90));
            text(X, y - 2, 16, b, WHITE);
            text(X, y + 24, 13, q + 1, RGBA(255, 220, 210, 230));
            if (c[0]) {
                if (strlen(c) > 82)
                    strcpy(c + 78, " ...");
                text(X, y + 46, 13, c, RGBA(255, 220, 210, 230));
            }
            y += c[0] ? 96 : 72;
        }
        static const char *const T[] = { "本程序不含游戏本身，请选择您自己的那份游戏：",
                                         "This program does not contain the game. Please choose your own copy:",
                                         "· 装好的游戏文件夹（里面有 mk.exe）",
                                         "   the installed game folder (the one with mk.exe)",
                                         "· 放着光盘、硬盘映像的文件夹（.iso .img .bin）",
                                         "   a folder with disc or hard disk images",
                                         "· 压缩包，或自解压的 .exe",
                                         "   an archive or a self-extracting .exe" };
        static const char *const D[] = { "找到游戏了，还差光盘。请再选择您的游戏光盘：",
                                         "The game was found. Its disc is still missing, please choose it as well:",
                                         "· 光驱里的光盘，或者存着光盘内容的文件夹",
                                         "   the disc itself, or a folder with its contents",
                                         "· 光盘映像（.iso，或 .cue 加 .bin）",
                                         "   a disc image (.iso, or .cue with .bin)",
                                         "· 要用到五部影片：A0、B0、C0、GEN0、OVERMAX0",
                                         "   the game reads five films from it and does not start without them" };
        lines(X, y, disc ? D : T, 8);
        y = y + 214 > 470 ? y + 214 : 470;
        int pick = 0;
        if (button(X, y, 262, 50, "选择文件夹", "Choose folder", 1))
            pick = 1;
        if (button(X + 278, y, 262, 50, "选择文件", "Choose file", 0))
            pick = 2;
        text(X, y + 66, 14, "也可以直接拖到这个窗口里   ·   or drop it onto this window", DIM);
        text(X, 640, 13, "文件只会复制到您自己的电脑里，不会上传。", DIM);
        text(X, 660, 12, "The files are only copied on your own computer; nothing is uploaded.", DIM);
        if (pick) {
            char p[1200];
            q_flush();
            SDL_GL_SwapWindow(host_win());
            clicked = 0;
            if (os_pick(pick == 1, "Metal Knight: Dark Front", p, sizeof p)) {
                import_start(p);
                st = WORK;
            }
            q_begin(0, ww, wh, 0, wh, ww, 0);
        }
    } else if (st == WORK) {
        const char *zh = im.state == IM_UNPACK ? "正在解压……" : im.state == IM_COPY ? "正在复制游戏文件……" : "正在查找游戏……";
        const char *en = im.state == IM_UNPACK ? "Unpacking"
                         : im.state == IM_COPY ? "Copying the game files"
                                               : "Looking for the game";
        text(X, 250, 22, zh, WHITE);
        text(X, 282, 15, en, DIM);
        bar(X, 320, 540, im.total > 0 ? (float)(im.done / im.total) : (float)fmod(host_time() - t0, 2) / 2);
    } else if (st == PICS) {
        double r = mk.total > 0 ? mk.done / mk.total : 0, t = host_time() - mk.t0;
        text(X, 200, 22, "正在制作高清画面（只做这一次）", WHITE);
        text(X, 232, 15, "Making the HD pictures from your game (only once)", DIM);
        bar(X, 272, 540, (float)r);
        if (mk.state == 0)
            snprintf(b, sizeof b, "准备中……   preparing");
        else if (r < .015)
            snprintf(b, sizeof b, mk.all ? "%d / %d" : "%d", mk.pictures, mk.all);
        else {
            int s = (int)(t / r * (1 - r));
            if (s > 90)
                snprintf(b, sizeof b, "%.0f %%   ·   还要约 %d 分钟   ·   about %d minutes left", r * 100, (s + 30) / 60,
                         (s + 30) / 60);
            else
                snprintf(b, sizeof b, "%.0f %%   ·   还要约 %d 秒   ·   about %d seconds left", r * 100, s, s);
        }
        text(X, 298, 15, b, WHITE);
        if (im.game) {
            snprintf(b, sizeof b, "影片 %d 部，音乐 %d 首   ·   %d films, %d music tracks", im.films, im.music, im.films,
                     im.music);
            text(X, 346, 14, b, DIM);
        }
        static int stopping;
        if (button(X, 470, 262, 50, "现在就玩", "Play now", 0)) {
            stopping = 1;
            make_stop();
        }
        if (stopping)
            text(X + 280, 484, 15, "正在收尾……   one moment", WHITE);
        text(X, 536, 14, "没做完的图先用原版画面，下次启动时接着做。", DIM);
        text(X, 557, 13, "Unfinished pictures use the original ones; the rest continues at the next start.", DIM);
    } else if (st == READY) {
        text(X, 230, 26, "准备好了", WHITE);
        text(X, 266, 16, "Ready to play", DIM);
        if (!have_music()) {
            text(X, 318, 14, "没有找到音乐（Track02.ogg 或 .wav 等）：以后把音乐文件夹拖到程序图标上就能补上", DIM);
            text(X, 340, 13, "No music found (Track02.ogg or .wav ...). Drop the music folder on the program icon to add it.",
                 DIM);
        }
        if (button(X, 470, 262, 50, "开始游戏", "Start the game", 1))
            st = -1;
    }
    q_flush();
}
int setup_wanted(void) {
    pak_open();
    return !pak_complete();
}
static int game_ready(void) {
    char p[1200];
    for (int i = 0; i < 2; i++) {
        extern char res_dir[1024];
        snprintf(p, sizeof p, "%s/game/mk.exe", i ? save_dir : res_dir);
        if (os_stat(p, NULL, NULL, NULL)) {
            snprintf(game_dir, 1024, "%s/game", i ? save_dir : res_dir);
            return 1;
        }
    }
    return 0;
}
// 找齐了就开始做画面；缺什么就请玩家再选。err：为什么还要再选（0 = 第一次问）
static void next(int err) {
    int game = game_ready();
    disc = game && host_films() < 5;
    if (game && !disc)
        st = make_start() ? PICS : READY;
    else {
        im.err = err;
        st = err ? WRONG : ASK;
    }
}
int setup_run(const char *from) {
    SDL_Window *win = host_win();
    extern int test_mode;
    int portraits = 1, quit = 0, shot = 0;
    char tmp[1200];
    snprintf(tmp, sizeof tmp, "%s/unpack.tmp", save_dir);
    os_rmtree(tmp);  // 上次没解压完就退出时留下的
    t0 = host_time();
    st = ASK;
    clicked = 0;
    if (from) {
        import_start(from);
        st = WORK;
    } else
        next(0);
    while (st >= 0 && !quit) {
        SDL_Event e;
        int lw, lh, press = 0;
        while (SDL_PollEvent(&e)) {
            SDL_GetWindowSize(win, &lw, &lh);
            if (e.type == SDL_QUIT)
                quit = 1;
            else if (e.type == SDL_MOUSEMOTION) {
                mxp = e.motion.x * 700.f / lh;
                myp = e.motion.y * 700.f / lh;
            } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == 1) {
                dnx = e.button.x * 700.f / lh;
                dny = e.button.y * 700.f / lh;
                down = 1;
            } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == 1) {
                mxp = upx = e.button.x * 700.f / lh;
                myp = upy = e.button.y * 700.f / lh;
                press = down;
                down = 0;
            } else if (e.type == SDL_DROPFILE) {
                if (st == ASK || st == WRONG) {
                    import_start(e.drop.file);
                    st = WORK;
                }
                SDL_free(e.drop.file);
            } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == 13 && st == READY)
                st = -1;
        }
        clicked = press;
        SDL_GL_GetDrawableSize(win, &ww, &wh);
        px = wh / 700.f;
        py = px;
        draw();
        SDL_GL_SwapWindow(win);
        SDL_Delay(8);
        if (st == WORK && im.state == IM_FAIL)
            st = WRONG;
        if (st == WORK && im.state == IM_DONE)
            next(im.game ? 0 : game_ready() ? IE_NOFILM : im.films ? IE_NOGAME : IE_NOTHING);
        if (st == PICS) {
            if (portraits && mk.state == 1)
                portraits = make_portraits();
            if (mk.state == 4) {
                make_finish();
                st = READY;
            } else if (mk.state == 1 && make_over(portraits)) {
                int whole = make_finish();
                st = whole && im.game ? READY : -1;
            }
        }
        if (test_mode && getenv("SETUPSHOT") && ++shot % 40 == 0) {  // 测试：定期存一张画面
            extern void host_snap(const char *n);
            char n[40];
            snprintf(n, sizeof n, "setup%d", shot / 40);
            draw();
            host_snap(n);
        }
    }
    if (quit)
        import_abort();
    if (quit && st == PICS) {
        SDL_HideWindow(win);
        make_stop();
        make_finish();
    }
    return !quit;
}
