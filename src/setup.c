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
static float mxp, myp;            // 鼠标和绘图共用 1120 × 700 的逻辑坐标
static double t0;
#define GOLD RGBA(255, 214, 120, 255)
#define WHITE RGBA(232, 236, 240, 255)
#define DIM RGBA(150, 162, 174, 255)
static void setup_canvas(void) {
    float s = fmaxf(.001f, fminf(ww / 1120.f, wh / 700.f));
    float x = (1120 - ww / s) * .5f, y = (700 - wh / s) * .5f;
    q_begin(0, ww, wh, x, 700 - y, 1120 - x, y);
}
static float text(float x, float y, float s, const char *t, u32 c) {
    return gfx_utf8(x, y, s, t, c);
}
static void box(float x, float y, float w, float h, u32 c) {
    q_quad(white_tex, x, y, w, h, 0, 0, 1, 1, c, BL_ALPHA);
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
    const char *caption = game_english ? en : zh;
    float width = text(0, -900, 19, caption, 0);
    text(x + (w - width) / 2, y + h / 2 - 10 + push, 19, caption, WHITE);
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
    int n = (int)(860 * fminf(ww / 1120.f, wh / 700.f));
    GLuint tex = portrait_tex(&m, n < 400 ? 400 : n > 1720 ? 1720 : n);
    setup_canvas();
    q_quad(tex, -210, -60, 860, 860, 0, 1, 1, 0, ~0u, BL_PREMUL);
}
static void bar(float x, float y, float w, float v) {
    box(x, y, w, 14, RGBA(20, 26, 33, 255));
    box(x, y, w * (v < 0 ? 0 : v > 1 ? 1 : v), 14, RGBA(226, 120, 44, 255));
    frame_box(x, y, w, 14, 1, RGBA(150, 170, 190, 90));
}
static void lines(float x, float y, const char *const *t, int n) {
    text(x, y, 21, t[game_english], GOLD);
    for (int i = 2; i < n; i += 2) {
        box(x, y + i * 23 + 8, 5, 5, GOLD);
        text(x + 17, y + i * 23, 17, t[i + game_english], WHITE);
    }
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
        for (int i = 0; i < STORY_FILMS; i++) {
            static const char *const N[STORY_FILMS] = { "A0.AVI", "B0.AVI", "C0.AVI", "GEN0.AVI" };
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
    float X = 520;
    setup_canvas();
    glClearColor(.04f, .075f, .102f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    float w = 1120;
    for (int i = 0; i < 24; i++)  // 底纹：淡淡的格线
        box(0, i * 32, w, 1, RGBA(120, 150, 180, 12));
    for (int i = 0; i < w / 32; i++)
        box(i * 32, 0, 1, 700, RGBA(120, 150, 180, 12));
    box(0, 0, 440, 700, RGBA(0, 0, 0, 40));
    show_mech();
    text(X, 58, 46, "DarkFront HD", GOLD);
    text(X, 118, 18, game_english ? "Metal Knight: Dark Front" : "铁甲风暴   ·   黑色战线", WHITE);
    text(X, 145, 14, "1998      /      HD " VERSION, DIM);
    box(X, 172, 540, 1, RGBA(255, 214, 120, 70));
    char b[500], c[400];
    if (st == ASK || st == WRONG) {
        float y = 196;
        if (st == WRONG) {
            const char *s = trouble(c), *q = strchr(s, '\n');
            snprintf(b, sizeof b, "%.*s", (int)(q - s), s);
            box(X - 10, y - 8, 560, c[0] ? 58 : 36, RGBA(170, 50, 30, 90));
            text(X, y, game_english ? 13 : 16, game_english ? q + 1 : b, WHITE);
            if (c[0]) {
                if (strlen(c) > 82)
                    strcpy(c + 78, " ...");
                text(X, y + 23, 13, c, RGBA(255, 220, 210, 230));
            }
            y += c[0] ? 76 : 54;
        }
        static const char *const T[] = { "请选择您自备的中文版游戏", "Select your Chinese copy of the game",
                                         "装好的游戏文件夹（里面有 mk.exe）", "The installed game folder containing mk.exe",
                                         "放着光盘、硬盘映像的文件夹（.iso .img .bin）", "A folder with disc images (.iso, .img, .bin)",
                                         "压缩包，或自解压的 .exe", "An archive or a self-extracting .exe" };
        static const char *const D[] = { "找到游戏了，请选择包含剧情影片的光盘", "Select the disc with the story films",
                                         "光驱里的光盘，或者存着光盘内容的文件夹", "The disc or a folder containing its files",
                                         "光盘映像（.iso，或 .cue 加 .bin）", "A disc image (.iso, or .cue with .bin)",
                                         "需要四部影片 A0、B0、C0、GEN0", "Required films include A0, B0, C0 and GEN0" };
        lines(X, y, disc ? D : T, 8);
        y = y + 214 > 470 ? y + 214 : 470;
        int pick = 0;
        if (button(X, y, 262, 50, "选择文件夹", "Choose folder", 1))
            pick = 1;
        if (button(X + 278, y, 262, 50, "选择文件", "Choose file", 0))
            pick = 2;
        text(X, y + 66, 15, game_english ? "You can also drop a file or folder here." : "也可以直接拖到这个窗口里", DIM);
        text(X, 640, 14, game_english ? "Your files stay on this computer." : "文件只会复制到您自己的电脑里，不会上传。", DIM);
        if (pick) {
            char p[1200];
            q_flush();
            SDL_GL_SwapWindow(host_win());
            clicked = 0;
            if (os_pick(pick == 1, "Metal Knight: Dark Front", p, sizeof p)) {
                import_start(p);
                st = WORK;
            }
            setup_canvas();
        }
    } else if (st == WORK) {
        const char *zh = im.state == IM_UNPACK ? "正在解压……" : im.state == IM_COPY ? "正在复制游戏文件……" : "正在查找游戏……";
        const char *en = im.state == IM_UNPACK ? "Unpacking"
                         : im.state == IM_COPY ? "Copying the game files"
                                               : "Looking for the game";
        text(X, 262, 22, game_english ? en : zh, WHITE);
        bar(X, 320, 540, im.total > 0 ? (float)(im.done / im.total) : (float)fmod(host_time() - t0, 2) / 2);
    } else if (st == PICS) {
        double r = mk.total > 0 ? mk.done / mk.total : 0, t = host_time() - mk.t0;
        text(X, 211, 22, game_english ? "Preparing HD graphics for the first time" : "正在制作高清画面（只做这一次）", WHITE);
        bar(X, 272, 540, (float)r);
        if (mk.state == 0)
            snprintf(b, sizeof b, "%s", game_english ? "Preparing..." : "准备中……");
        else if (r < .015)
            snprintf(b, sizeof b, mk.all ? "%d / %d" : "%d", mk.pictures, mk.all);
        else {
            int s = (int)(t / r * (1 - r));
            if (s > 90)
                snprintf(b, sizeof b, game_english ? "%.0f%%   ·   about %d min left" : "%.0f%%   ·   还要约 %d 分钟",
                         r * 100, (s + 30) / 60);
            else
                snprintf(b, sizeof b, game_english ? "%.0f%%   ·   about %d sec left" : "%.0f%%   ·   还要约 %d 秒", r * 100, s);
        }
        text(X, 298, 15, b, WHITE);
        if (im.game) {
            snprintf(b, sizeof b, game_english ? "%d films, %d music tracks" : "影片 %d 部，音乐 %d 首", im.films, im.music);
            text(X, 346, 14, b, DIM);
        }
        static int stopping;
        if (button(X, 470, 262, 50, "现在就玩", "Play now", 0)) {
            stopping = 1;
            make_stop();
        }
        if (stopping)
            text(X + 280, 484, 15, game_english ? "Finishing..." : "正在收尾……", WHITE);
        text(X, 536, 14, game_english ? "Play now with original graphics. HD work resumes next time."
                                      : "没做完的图先用原版画面，下次启动时接着做。", DIM);
    } else if (st == READY) {
        text(X, 230, 26, game_english ? "Ready to play" : "准备好了", WHITE);
        if (!have_music()) {
            text(X, 318, 15, game_english ? "No music found (Track02.ogg or .wav)." : "没有找到音乐（Track02.ogg 或 .wav 等）", DIM);
            text(X, 343, 15, game_english ? "To add it later, drop the music folder onto the app icon."
                                          : "以后把音乐文件夹拖到程序图标上就能补上。", DIM);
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
    disc = game && host_films() < STORY_FILMS;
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
            float s = fmaxf(.001f, fminf(lw / 1120.f, lh / 700.f));
            float x = 560 - lw * .5f / s, y = 350 - lh * .5f / s;
            if (e.type == SDL_QUIT)
                quit = 1;
            else if (e.type == SDL_MOUSEMOTION) {
                mxp = x + e.motion.x / s;
                myp = y + e.motion.y / s;
            } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == 1) {
                dnx = x + e.button.x / s;
                dny = y + e.button.y / s;
                down = 1;
            } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == 1) {
                mxp = upx = x + e.button.x / s;
                myp = upy = y + e.button.y / s;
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
            else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == 27)
                quit = 1;
        }
        clicked = press;
        SDL_GL_GetDrawableSize(win, &ww, &wh);
        if (!ww || !wh) {
            SDL_Delay(32);
            continue;
        }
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
            if (!strcmp(getenv("SETUPSHOT"), "once") && (st == ASK || st == WRONG || st == READY))
                quit = 1;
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

// 语言选择：独立于导入向导和原版游戏。每次都让玩家确认，记录的只是默认选项。
int game_english;
static int language_hit(float x, float y) {
    if (x >= 554 && x < 1038) {
        if (y >= 314 && y < 408)
            return 0;
        if (y >= 426 && y < 520)
            return 1;
    }
    return -1;
}
static void language_view(int focus, int hover, int pressed, double t) {
    // 以 1120 × 700 为基准居中，适应 Retina 和较窄的窗口。
    float s = fminf(ww / 1120.f, wh / 700.f);
    if (s <= 0)
        return;
    setup_canvas();
    glClearColor(.029f, .055f, .077f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    u32 line = RGBA(120, 169, 186, 65), cyan = RGBA(120, 214, 210, 255);
    for (int i = -10; i <= 18; i++) {
        box(250 + i * 34, -100, 1, 900, RGBA(91, 157, 180, 18));
        box(-130, 350 + i * 34, 780, 1, RGBA(91, 157, 180, 18));
    }
    for (int k = 0; k < 2; k++) {
        int r = 145 + k * 54;
        for (int i = 0; i < 144; i++) {
            float a = i * .04363323f;
            float len = i % 6 ? 1.5f : 4.f;
            box(250 + r * cosf(a), 350 + r * sinf(a), len, len, i % 6 ? line : cyan);
        }
    }
    box(491, -150, 770, 1000, RGBA(10, 19, 26, 255));
    box(491, 76, 1, 548, line);
    // 复用设计室的三维机甲，渲染在字体和边框的下一层。
    q_flush();
    Mech m = { .leg = 5404, .body = 7209, .weap = 11120, .x = 60, .y = 58, .col = 3 };
    m.yaw = m.byaw = m.wyaw = 3.95f + sinf(t * .45) * .55f;
    now_s = t;
    GLuint mech = portrait_tex(&m, (int)fminf(1440, fmaxf(440, 800 * s)));
    setup_canvas();
    q_quad(mech, -182, -80, 860, 860, 0, 1, 1, 0, ~0u, BL_PREMUL);
    box(62, 82, 27, 3, cyan);
    text(101, 74, 15, "DARK FRONT    /    HD", cyan);
    text(62, 603, 14, "1998    /    METAL KNIGHT", DIM);
    text(554, 77, 15, "METAL KNIGHT     /     " VERSION, GOLD);
    text(550, 113, 51, "DARK FRONT", WHITE);
    text(555, 183, 22, "铁甲风暴   ·   黑色战线", DIM);
    box(554, 236, 484, 1, line);
    text(555, 266, 17, "选择语言    /    CHOOSE LANGUAGE", WHITE);
    for (int i = 0; i < 2; i++) {
        int on = focus == i, top = 314 + 112 * i + (on && pressed == i ? 2 : 0);
        u32 accent = on ? GOLD : DIM;
        box(554, top, 484, 94, on ? RGBA(53, 44, 31, 255) : RGBA(21, 35, 45, 255));
        frame_box(554, top, 484, 94, 1.5f, on ? GOLD : hover == i ? cyan : line);
        if (on)
            box(554, top, 5, 94, GOLD);
        text(583, top + 15, 27, i ? "English" : "简体中文", on ? GOLD : WHITE);
        text(584, top + 56, 15, i ? "English text and voices" : "中文界面与原版配音", on ? WHITE : DIM);
        frame_box(968, top + 29, 36, 36, 1, on ? GOLD : line);
        text(981, top + 37, 17, i ? "2" : "1", accent);
    }
    text(555, 566, 14, "Enter   确认 / Select        Tab   切换 / Switch        Esc   退出 / Quit", DIM);
    q_flush();
}
int choose_language(const char **from) {
    SDL_Window *win = host_win();
    extern int test_mode;
    const char *preset = getenv("MKLANG");
    int focus = 0, held = -1, hover = -1;
    char path[1200];
    snprintf(path, sizeof path, "%s/language.txt", save_dir);
    FILE *f = os_fopen(path, "r");
    if (f) {
        focus = fgetc(f) == 'e';
        fclose(f);
    }
    if (test_mode || (preset && (!strcmp(preset, "en") || !strcmp(preset, "zh")))) {
        game_english = preset && !strcmp(preset, "en");
        if (test_mode && getenv("MKCHOICE")) {
            extern void host_snap(const char *);
            SDL_GL_GetDrawableSize(win, &ww, &wh);
            language_view(game_english, -1, -1, 0);
            host_snap("language");
        }
        return 1;
    }
    double start = host_time();
    int chosen = -1;
    SDL_ShowCursor(1);
    while (chosen < 0) {
        SDL_Event e;
        while (chosen < 0 && SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT)
                return 0;
            if (e.type == SDL_DROPFILE) {
                if (*from)
                    SDL_free(e.drop.file);
                else
                    *from = e.drop.file;
            }
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                int k = e.key.keysym.sym;
                hover = -1;
                if (k == 27)
                    return 0;
                if (k == '1' || k == '2')
                    chosen = k - '1';
                else if (k == 13 || k == 32 || k == 1073741912)
                    chosen = focus;
                else if (k == 9 || (k >= 1073741903 && k <= 1073741906))
                    focus = 1 - focus;
            }
            int move = e.type == SDL_MOUSEMOTION;
            if (move || ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) && e.button.button == 1)) {
                int w, h;
                SDL_GetWindowSize(win, &w, &h);
                float s = fmaxf(.001f, fminf(w / 1120.f, h / 700.f));
                float x = (move ? e.motion.x : e.button.x) - w * .5f;
                float y = (move ? e.motion.y : e.button.y) - h * .5f;
                int hit = language_hit(560 + x / s, 350 + y / s);
                // 窗口出现时系统也会发鼠标移动事件，悬停只描边，避免覆盖上次选择。
                hover = hit;
                if (e.type == SDL_MOUSEBUTTONDOWN) {
                    held = hit;
                    if (hit >= 0)
                        focus = hit;
                }
                if (e.type == SDL_MOUSEBUTTONUP) {
                    if (hit == held)
                        chosen = hit;
                    held = -1;
                }
            }
        }
        SDL_GL_GetDrawableSize(win, &ww, &wh);
        if (ww && wh) {
            language_view(focus, hover, held, host_time() - start);
            SDL_GL_SwapWindow(win);
        }
        SDL_Delay(16);
    }
    game_english = chosen;
    if ((f = os_fopen(path, "w"))) {
        fputs(chosen ? "en\n" : "zh\n", f);
        fclose(f);
    }
    return 1;
}
