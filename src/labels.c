// 图形界面中的文字。上传贴图时使用原版坐标和游戏的高清字库，按钮大小、动画和点击热区都不变。
#include "sys.h"
#include "gfx.h"
#include "pak.h"
#include "setup.h"

static const u8 *atlas;
static int stride, cell, em, pad, columns;
static float advance[95];
static const u16 *unicode;
static long count;

void labels_font(const u8 *font, int row) {
    long len;
    const u32 *head = (const u32 *)pak_get("x/font", &len);
    if (!head)
        return;
    atlas = font;
    stride = row;
    cell = head[0];
    em = head[1];
    pad = head[2];
    columns = head[3];
    memcpy(advance, head + 8, sizeof advance);
    unicode = (const u16 *)pak_get("x/unicode", &len);
    count = unicode ? len / 2 : 0;
}

typedef struct {
    u8 *rgba;
    int w, h;
    float k;
} Canvas;

enum {
    SILVER = 0xdddcd7, GOLD = 0xffc270, IVORY = 0xffedc4, BLUE = 0x91dbf5,
    PALE = 0xaebdcb, RED = 0xff7040, SHADOW = 0x070a0f, DIM = 0x91867b
};

static float sat(float x) {
    return x < 0 ? 0 : x > 1 ? 1 : x;
}
static void paint(u8 *p, int rgb, float lum, float opacity) {
    for (int c = 0; c < 3; c++) {
        float v = ((rgb >> (16 - 8 * c)) & 255) * lum;
        if (v > 255)
            v = 255;
        p[c] = (u8)(p[c] + (v - p[c]) * opacity + .5f);
    }
    p[3] = (u8)(p[3] + (255 - p[3]) * opacity + .5f);
}
// 从距离场采样，沿笔画边缘产生很薄的高光、暗边和阴影。转盘上每个字单独旋转。
static void letter(Canvas c, int i, float x, float y, float w, float h, float angle, int color) {
    float a = cosf(angle), b = sinf(angle), hw = i < 95 ? advance[i] * .5f : .5f;
    x *= c.k;
    y *= c.k;
    w *= c.k;
    h *= c.k;
    float bound = .86f * (w > h ? w : h);
    int left = fmaxf(0, x - bound), top = fmaxf(0, y - bound);
    int right = fminf(c.w, x + bound + 1), bottom = fminf(c.h, y + bound + 1);
    const u8 *ch = atlas + ((i / columns) * stride + i % columns) * cell;
    float aa = fmaxf(3.f / fminf(w, h), .015f);
    for (int r = top; r < bottom; r++)
        for (int l = left; l < right; l++) {
            float u = ((l + .5f - x) * a + (r + .5f - y) * b) / w + hw;
            float v = ((r + .5f - y) * a - (l + .5f - x) * b) / h + .5f;
            float gx = u * em + pad - .5f, gy = v * em + pad - .5f;
            if (gx < 0 || gx >= cell - 1 || gy < 0 || gy >= cell - 1)
                continue;
            int j = (int)gx, k = (int)gy;
            const u8 *s = ch + k * stride + j;
            float dx = gx - j, dy = gy - k;
            float t = ((s[0] * (1 - dx) + s[1] * dx) * (1 - dy) +
                       (s[stride] * (1 - dx) + s[stride + 1] * dx) * dy) / 255;
            if (t < .11f)
                continue;
            float stroke = sat(.5f + (t - .468f) / aa);
            float light = 1.10f - .21f * v + .0022f * (s[stride] - s[0]);
            u8 *p = c.rgba + 4 * (r * c.w + l);
            paint(p, SHADOW, 1, sat((t - .12f) * 4.4f) * .91f);
            paint(p, color, light, stroke);
        }
}
static void type(Canvas c, float x, float y, float maxw, float size, int color, const char *s,
                 float radius, float angle) {
    int chars[160], n = 0;
    float width = 0;
    while (*s && n < 160) {
        int i = (u8)*s++ - 32;
        if (i >= 192 && s[0] && s[1]) {
            int code = ((i + 32) & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63);
            s += 2;
            for (i = 95; i < count && unicode[i] != code; i++)
                ;
            if (i >= count)
                continue;
        } else if (i < 0 || i >= 95)
            continue;
        chars[n++] = i;
        width += i < 95 ? advance[i] : 1.04f;
    }
    if (!n)
        return;
    float w = fminf(size * 1.05f, maxw / width), p = -width * w * .5f;
    for (int j = 0; j < n; j++) {
        int i = chars[j];
        float d = w * (i < 95 ? advance[i] : 1.04f);
        p += d * .5f;
        float a = radius ? angle + p / radius : 0;
        if (i)
            letter(c, i, x + (radius ? radius * sinf(a) : p), y - radius * cosf(a), w, size, a, color);
        p += d * .5f;
    }
}
static void label(Canvas c, float x, float y, float maxw, float size, int color, const char *s) {
    type(c, x, y, maxw, size, color, s, 0, 0);
}
static void fill(Canvas c, float x, float y, float w, float h, int color) {
    int right = fminf(c.w, (x + w) * c.k), bottom = fminf(c.h, (y + h) * c.k);
    for (int r = fmaxf(0, y * c.k); r < bottom; r++)
        for (int l = fmaxf(0, x * c.k); l < right; l++)
            paint(c.rgba + 4 * (r * c.w + l), color, 1, 1);
}
// 各种尺寸的金属铭牌。四周保留原来的斜边和铆钉。
static void plate(Canvas c, float x, float y, float w, float h, float size, int color, const char *s) {
    fill(c, x, y, w, h, 0x100f0f);
    fill(c, x, y + h - .65f, w, .65f, 0x746456);
    fill(c, x + .7f, y + .8f, w - 1.4f, h - 1.6f, 0x302a26);
    fill(c, x + .7f, y + h * .52f, w - 1.4f, h * .48f - .8f, 0x211e1d);
    label(c, x + w * .5f, y + h * .47f, w - 5, size, color, s);
}

// 主菜单圆筒。每个动作共五帧，转动时远离中央的字随圆筒一起压缩。
static void wheel(Canvas c, int id, float oy) {
    static const char *const menu[] = {
        "NEW GAME", "LOAD GAME", "MULTIPLAYER", "REPLAY INTRO", "CREDITS", "OPTIONS", "EXIT GAME"
    };
    int over = id >= 500150;
    int f = over ? 0 : (id - 500100) % 5;
    int current = over ? id - 500150 : (7 - (id - 500100) / 5) % 7;
    // 从同一圈左右两边延续金属纹理，接缝落在字的外侧。
    int x0 = (over ? 53 : 133) * c.k, x1 = (over ? 202 : 286) * c.k;
    int y0 = over ? 0 : (int)((49 - oy) * c.k), y1 = over ? c.h : (int)((145 - oy) * c.k);
    if (x0 < 1 || x1 >= c.w)
        return;
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < c.h; y++) {
        u8 *r = c.rgba + 4 * y * c.w;
        for (int x = x0; x < x1; x++) {
            float t = (float)(x - x0) / (x1 - x0);
            float v = t * t * (3 - 2 * t);
            int d = (int)(34 * c.k * sinf(t * 3.141593f));
            if (x0 - d < 0 || x1 + d >= c.w)
                continue;
            for (int j = 0; j < 3; j++)
                r[4 * x + j] = r[4 * (x0 - d) + j] * (1 - v) + r[4 * (x1 + d) + j] * v;
        }
    }
    if (over) {
        label(c, 126, 16.3f, 183, 22, IVORY, menu[current]);
        return;
    }
    for (int i = -2; i <= 1; i++) {
        float a = (i + .20f * f) * .898f;
        float d = cosf(a);
        if (d <= .06f)
            continue;
        label(c, 209, 96 - oy + 43 * sinf(a), 175, 21.8f * d,
              d > .89f ? GOLD : d > .58f ? 0xd09e72 : 0x99745b, menu[(current + i + 7) % 7]);
    }
}

// 三瓣选择盘。上方沿外圈从左向右，两侧沿内圈排列，避免从下向上倒读。
static void sector(Canvas c, int side, int level, int hover, float cx, float cy) {
    static const char *const choices[] = {"FIREHAWKS", "EMPIRE", "FEDERATION", "NORMAL", "EASY", "HARD"};
    float a = side == 0 ? 0 : side == 1 ? -2.0943951f : 2.0943951f;
    float nx = sinf(a), ny = -cosf(a);
    for (int r = 0; r < c.h; r++)
        for (int l = 0; l < c.w; l++) {
            float x = (l + .5f) / c.k - cx, y = (r + .5f) / c.k - cy;
            float rr = x * x + y * y, dp = x * nx + y * ny;
            if (rr < 77 * 77 || rr > 123 * 123 || dp < 0 || dp * dp < .366f * rr)
                continue;
            u8 *p = c.rgba + 4 * (r * c.w + l);
            float rad = sqrtf(rr);
            float edge = fminf(fminf(rad - 77, 123 - rad), (dp - rad * .605f) * 1.25f);
            float brush = .022f * sinf(rad * 13) + .018f * cosf(rad * 9 + x / 13);
            float v = .83f + .25f * (rad - 77) / 46 - y * .002f + brush;
            int color = hover ? 0x674023 : 0x303336;
            if (edge < 1)
                color = 0x151312;
            else if (edge < 1.8f)
                color = hover ? GOLD : 0x9a876c;
            else if (edge < 3)
                color = 0x201c18;
            paint(p, color, v, sat(edge * c.k));
        }
    int i = side + 3 * level;
    type(c, cx, cy, 153, level ? 24 : 22, hover ? IVORY : GOLD, choices[i],
         side ? -100 : 100, side ? a + 3.14159265f : a);
}
static void dial(Canvas c, int id) {
    if (id == 503150) {
        for (int s = 0; s < 3; s++)
            sector(c, s, 0, 0, 318, 238);
        return;
    }
    int side, mode, over = 0, step = 0;
    if (id >= 503200 && id <= 503252) {
        if (id % 10 > 1)
            return;
        static const int sectors[] = {1, 0, 2, 1, 2, 0};
        side = sectors[(id - 503200) / 10];
        mode = id < 503230;
        over = id % 10;
    } else {
        if (id < 503031 || id > 503143)
            return;
        step = (id - 503031) % 50;
        if (step > 12)
            return;
        side = (id - 503031) / 50;
        mode = step >= 6;
    }
    float w = c.w / c.k;
    float x = side == 0 ? w / 2 : side == 1 ? w - 1 : 0;
    float y = side == 0 ? 133 : 69;
    if (step < 2 || step > 9) {
        sector(c, side, mode, over, x, y);
        return;
    }
    // 绕各自的径向转轴翻面。原动画每帧转 20 度，正反面与转轴相距 15 个像素。
    float turn = (step - 1) * .34906585f;
    float along = fabsf(cosf(turn)), shift = (mode ? -15 : 15) * sinf(turn);
    if (step == 5 && side)
        shift += side == 1 ? 1.25f : -2.2f;  // 两片侧翼的转轴在厚度方向略有偏移
    float tx = side ? -.5f : 1, ty = side == 0 ? 0 : side == 1 ? -.8660254f : .8660254f;
    if (side) {
        static const int cut[] = {0, 0, 0, 3, 8, 11, 11, 8, 3, 0};
        x = side == 1 ? 135 - cut[step] : w - 135 + cut[step];
        y = 69 - (203 - c.h / c.k) * .5f;
    }
    Canvas face = {calloc(768 * 768, 4), 768, 768, 3};
    if (!face.rgba)
        return;
    sector(face, side, mode, 0, 128, 128);
    float light = (side == 1) == mode ? .4f + .5f * along : 1.1f;
    for (int r = 0; r < c.h; r++)
        for (int l = 0; l < c.w; l++) {
            float dx = (l + .5f) / c.k - x, dy = (r + .5f) / c.k - y;
            float d = dx * tx + dy * ty, u = (d - shift) / along - d;
            int X = (int)((128 + dx + u * tx) * 3), Y = (int)((128 + dy + u * ty) * 3);
            if ((unsigned)X >= 768 || (unsigned)Y >= 768)
                continue;
            const u8 *p = face.rgba + 4 * (Y * 768 + X);
            u8 *q = c.rgba + 4 * (r * c.w + l);
            if (p[3] && q[3])
                paint(q, p[0] << 16 | p[1] << 8 | p[2], light, p[3] / 255.f);
        }
    free(face.rgba);
}

// 片尾保留个人署名，中英文使用同一批图片资源。没有独立文本的画面也能跟随语言选择。
static void credits(Canvas c, int id) {
    static const struct {
        int id;
        const char *text[5];
    } crew[] = {
        {505100, {"Executive Producer", "Zhang Chun"}},
        {505101, {"Producer", "Tang Zhongning"}},
        {505102, {"Story Design", "Tang Zhongning"}},
        {505200, {"CG Director", "Li Jianguo"}},
        {505201, {"CG Assistants", "Yang Jing", "Sun Jiantao"}},
        {505202, {"3D Modeling", "Yang Jing", "Sun Jiantao", "Wu Gang", "Tang Zhongning"}},
        {505300, {"Lead Programmers", "Ma Baoguo", "Zhang Chun"}},
        {505301, {"Game Programming", "Gao Dongsheng"}},
        {505302, {"UI Programming", "Zhong Haizhi"}},
        {505303, {"AI Programming", "Zhang Chun"}},
        {505400, {"Music", "Li Lin"}},
        {505401, {"Sound Effects", "Zheng Tao"}},
        {505500, {"2D Art", "Wang Yatong", "Wu Yang", "Fan Wei"}},
        {505600, {"Art Directors", "Huang Ting", "Li Jianguo"}},
        {505601, {"Model Design", "Huang Ting"}},
        {505602, {"Terrain Design", "Li Linghua", "Hao Yuli", "Geng Hao"}},
        {505700, {"Special Thanks", "Ke Wei"}}
    };
    for (unsigned i = 0; i < sizeof crew / sizeof crew[0]; i++) {
        if (id != crew[i].id)
            continue;
        float w = c.w / c.k;
        memset(c.rgba, 0, c.w * c.h * 4);
        if (!game_english) {
            label(c, w / 2, 10, w - 2, 17, RED, "作曲");
            label(c, w / 2, 34, w - 2, 19, SILVER, "李霖");
            return;
        }
        for (int j = 0; j < 5 && crew[i].text[j]; j++)
            label(c, w / 2, 9 + 24.5f * j, w - 2, j ? 16 : 14, j ? SILVER : RED, crew[i].text[j]);
        return;
    }
}
static void greeting(Canvas c, int id) {
    float w = c.w / c.k, h = c.h / c.k;
    fill(c, 0, 0, w, h, 0x05090e);
    fill(c, 42, 44, w - 84, 1, 0x2c4252);
    fill(c, 42, h - 45, w - 84, 1, 0x2c4252);
    if (id != 902600) {
        label(c, w / 2, 199, w - 85, 41, IVORY, "METAL KNIGHT");
        label(c, w / 2, 243, w - 85, 23, GOLD, game_english ? "D A R K    F R O N T" : "铁 甲 风 暴    黑 色 战 线");
        fill(c, w / 2 - 28, 286, 56, 2, 0x96713f);
        int demo = id == 382 || id == 383 || id == 602612;
        label(c, w / 2, 325, w - 60, 16, PALE,
              demo ? (game_english ? "Demo   /   Not for sale" : "试玩版    非卖品")
                   : (game_english ? "For personal, non-commercial use" : "仅供个人非商业使用"));
        return;
    }
    static const char *const en[] = {
        "A letter to players", "Dear player,",
        "Thank you for supporting Metal Knight and buying an original copy.",
        "A game like this takes years of work and a substantial investment",
        "before anyone gets to play. Every original copy sold helps us",
        "make better games and compete with the best in the world.",
        "That is the future we want for games made in China.",
        "We hope you enjoy Metal Knight and will continue to support",
        "local developers by buying genuine games.",
        "Making great games is what we strive for."
    };
    static const char *const zh[] = {
        "致玩家的一封信", "亲爱的玩家朋友",
        "感谢您对《铁甲风暴》的大力支持，感谢您购买正版游戏光盘。",
        "开发一部像《铁甲风暴》这样的游戏，是个漫长而复杂的过程，",
        "也需要相当大的前期投入。每一份正版软件的支持，都能让我们",
        "继续开发更高质量的游戏，力求达到国际顶尖水平。",
        "这才是我们国产游戏应该走的路。",
        "我们希望您能认可《铁甲风暴》，并且衷心希望您在将来",
        "继续支持我们自己的软件产业，购买正版游戏。",
        "制作精品游戏，是我们孜孜以求的目标。"
    };
    for (int i = 0; i < 10; i++) {
        float y = i ? 105 + 27 * i + (i >= 7 ? 12 : 0) : 86;
        label(c, 320, y, 544, i ? 16 : 27, i == 0 ? GOLD : i == 9 ? BLUE : SILVER, game_english ? en[i] : zh[i]);
    }
}

// 存档、菜单、设置和提示框
static void dialog(Canvas c, int id) {
    if (id >= 900520 && id <= 900522) {
        static const char *const names[] = {"LOAD GAME", "SAVE GAME", "DELETE SAVE"};
        plate(c, 57, 55, 152, 24, 17, GOLD, names[id - 900520]);
    } else if (id == 900530) {
        plate(c, 57, 55, 152, 24, 17, GOLD, "OPTIONS");
        plate(c, 14, 96, 58, 24, 14, SILVER, "Music");
        plate(c, 14, 128, 58, 24, 14, SILVER, "Effects");
        static const char *const rows[] = {"Game speed", "Scroll speed", "Display mode"};
        static const char *const choices[] = {"Slow", "Medium", "Fast"};
        for (int i = 0; i < 3; i++) {
            plate(c, 15, 165 + 48 * i, 106, 21, 14, GOLD, rows[i]);
            if (i < 2)
                for (int j = 0; j < 3; j++)
                    plate(c, 31 + j * 82, 187 + 49 * i, 48, 19, 12, SILVER, choices[j]);
        }
    } else if (id == 900531 || id == 900532) {
        plate(c, 57, 55, 152, 24, 17, GOLD, "MENU");
        static const char *const menu[] = {"Load game", "Options", "Save game", "Restart", "Resume", "Main menu"};
        for (int i = 0; i < 6; i++) {
            const char *s = i == 3 && id == 900532 ? "Delete save" : menu[i];
            plate(c, i % 2 ? 154 : 28, i < 2 ? 100 : i < 4 ? 130 : 324, 88, 15, 13, id == 900532 ? PALE : GOLD, s);
        }
    } else if (id >= 900540 && id <= 900542) {
        static const char *const msg[] = {"Quit the game?", "Insert the Metal Knight disc.", "Waiting for a connection..."};
        plate(c, 26, 16, 264, 27, 17, GOLD, msg[id - 900540]);
    }
}
static void button(Canvas c, int id, int n, int states, const char *s) {
    if (id < n || id >= n + states)
        return;
    float w = c.w / c.k, h = c.h / c.k;
    int state = id - n + 3 - states;
    int color = state == 0 ? PALE : state == 1 ? GOLD : IVORY;
    plate(c, 2, 2, w - 4, h - 4, w < 60 ? 14 : h <= 22 ? 13 : 16, color, s);
}
static void lobby(Canvas c, int id) {
    if (id == 506000) {
        plate(c, 75, 12, 258, 30, 17, SILVER, "LAN / Local network");
        plate(c, 75, 53, 179, 30, 17, SILVER, "Modem connection");
        plate(c, 75, 94, 155, 30, 17, SILVER, "Serial connection");
    } else if (id == 504200) {
        plate(c, 15, 120, 100, 20, 14, GOLD, "Player name");
        plate(c, 400, 120, 68, 20, 14, GOLD, "Color");
        plate(c, 15, 162, 99, 20, 14, GOLD, "Players");
        plate(c, 251, 162, 95, 20, 14, GOLD, "Battlefield");
        static const char *const left[] = {"Faction", "Starting level", "AI opponents", "Starting funds"};
        static const char *const right[] = {"Firehawks   F.H.C.", "Imperial Guard   E.O.A.", "Earth Federation   E.U.D.A."};
        for (int i = 0; i < 4; i++) {
            plate(c, 12, 350 + 30 * i, 112, 22, 14, SILVER, left[i]);
            if (i < 3)
                plate(c, 300, 380 + 30 * i, 200, 22, 14, SILVER, right[i]);
        }
    } else if (id == 504400 || id == 504401)
        plate(c, 0, 0, 90, 21, 14, GOLD, id == 504400 ? "Players" : "Open games");
}
static void ending(Canvas c, int id) {
    static const char *const lines[][4] = {
        {"At last, it is over.", "Peace has returned to Adonia.",
         "The dictator's reign of terror has ended.", "A free tomorrow awaits the people of Adonia."},
        {"The resistance has fallen.", "Darkness has descended on Adonia once more.",
         "When will a hero rise to save her people?", NULL},
        {"The war is over.", "The Earth Alliance is united once more.",
         "The mad dictator has met his fate.", "But the warriors who longed for freedom..."}
    };
    memset(c.rgba, 0, c.w * c.h * 4);
    for (int i = 0; i < 4 && lines[id - 902510][i]; i++)
        label(c, c.w / c.k / 2, 9 + i * 22.5f, c.w / c.k - 3, 16.5f, i ? SILVER : IVORY, lines[id - 902510][i]);
}
// 完整重绘的题卡无需读取光盘或高清包中的旧图。
int labels_card(int id, int english) {
    return id == 382 || id == 383 || id == 505007 || id == 505008 || id == 602612 || id == 902600 ||
           id == 505400 || (english && ((id >= 28013 && id <= 28016) || (id >= 28044 && id <= 28047)));
}
void labels_draw(int id, u8 *pixels, int w, int h, float scale, float oy) {
    if (!atlas || scale <= 0)
        return;
    Canvas c = {pixels, w, h, scale};
    // 两种语言统一使用不含公司标志、联系方式的题卡。
    if (labels_card(id, game_english)) {
        if (id >= 28013 && id <= 28047) {
            // 英文以单词为单位展开。保留原来的四帧节奏，后两帧完整显示结果。
            int won = id <= 28016;
            int step = id - (won ? 28013 : 28044);
            memset(pixels, 0, w * h * 4);
            label(c, 160, 17, 164, 22, step ? IVORY : PALE, "MISSION");
            if (step)
                label(c, 160, 54, 310, 40, step == 1 ? SILVER : won ? GOLD : RED, won ? "ACCOMPLISHED" : "FAILED");
        } else if (id == 505400)
            credits(c, id);
        else
            greeting(c, id);
        return;
    }
    if (!game_english)
        return;
    if (id >= 505100 && id <= 505700)
        credits(c, id);
    else if (id == 384 || id == 602611) {
        fill(c, 0, 0, w / scale, h / scale, 0);
        label(c, w / scale / 2, h / scale / 2, 320, 35, GOLD, "LOADING...");
    } else if ((id >= 500100 && id <= 500134) || (id >= 500150 && id <= 500156))
        wheel(c, id, oy);
    else if (id >= 503031 && id <= 503252)
        dial(c, id);
    else if (id == 505800) {
        static const char *const stats[] = {"Enemy units destroyed", "Enemy buildings destroyed",
                                            "Units lost", "Buildings lost", "Total score"};
        for (int i = 0; i < 5; i++) {
            float y = i == 4 ? 340 : 152 + 21 * i + 21 * (i / 2);
            fill(c, 159, y - 10, 189, 21, 0x060e24);
            label(c, 253, y, 183, 15, i == 4 ? GOLD : BLUE, stats[i]);
        }
    } else if (id >= 600120 && id <= 600123) {
        static const int inks[] = {0x7896b0, 0x91badc, 0xe2f5ff, 0xb5dff7};
        fill(c, 0, 0, 135, 60, 0x070c17);
        fill(c, 4, 5, 125, 1, 0x253958);
        fill(c, 4, 46, 125, 1, 0x253958);
        label(c, 66, 24, 118, 27, inks[id - 600120], "MENU");
    } else if (id == 600130 || id == 600131) {
        fill(c, 0, 0, 270, 50, 0x070c17);
        fill(c, 12, 8, 2, 26, id == 600130 ? GOLD : RED);
        label(c, 139, 20, 242, 18, id == 600130 ? IVORY : GOLD, "Left-click to begin battle");
    } else if (id >= 902510 && id <= 902512)
        ending(c, id);
    else if (id >= 900520 && id <= 900542)
        dialog(c, id);
    else if (id == 504200 || id == 504400 || id == 504401 || id == 506000)
        lobby(c, id);
    else if (id >= 900600 && id <= 902606) {
        button(c, id, 900600, 3, "Load game");
        button(c, id, 900604, 3, "Save game");
        button(c, id, 900609, 2, "Options");
        button(c, id, 900612, 3, "Restart");
        button(c, id, 900617, 2, "Resume");
        button(c, id, 900621, 2, "Main menu");
        button(c, id, 900625, 2, "Delete save");
        button(c, id, 901500, 3, "OK");
        button(c, id, 901510, 3, "Cancel");
        button(c, id, 901600, 3, "Menu");
        button(c, id, 902603, 2, "OK");
        button(c, id, 902605, 2, "Cancel");
    } else if (id >= 504100 && id <= 504147) {
        button(c, id, 504100, 3, "Cancel");
        button(c, id, 504110, 3, "Create");
        button(c, id, 504120, 3, "Join");
        button(c, id, 504130, 3, "Start");
        button(c, id, 504140, 3, "Leave");
        button(c, id, 504145, 3, "Show games");
    }
}
