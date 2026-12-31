#include "import.h"
#include "sys.h"
#include "host.h"
#include "os.h"
#include "sdlmin.h"
#include "mkcrc.h"
Import im;
// ---------- 卷：真实的文件夹、FAT 硬盘映像、ISO 光盘映像 ----------
typedef struct {
    int kind;     // 0 文件夹 1 FAT 2 ISO
    const u8 *d;  // 整个映像
    long long n;
    long long fat, root, data;  // FAT：文件分配表、根目录、数据区的位置
    u32 clus, nclus, rootn, rootc;
    int bits;
    int raw, head;  // ISO：每扇区字节数、扇区头长度
    int joliet;     // ISO：带长文件名的目录在哪个扇区
} Vol;
typedef struct {
    int vol;
    char dir[500], name[128];  // 小写；文件夹类的 dir 保留真实路径
    char path[900];            // 仅文件夹类：真实路径
    u32 size, pos;             // FAT 起始簇 / ISO 起始扇区
} File;
static Vol vol[64];
static int nvol;
static File *fl;
static int nfl, cfl;
static char arch[32][900];
static int narch, seen;  // seen：看过的文件数，选错了很大的文件夹时及时停下
static u32 g16(const u8 *p) {
    return p[0] | p[1] << 8;
}
static u32 g32(const u8 *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
}
static void low(char *s) {
    for (; *s; s++)
        if (*s >= 'A' && *s <= 'Z')
            *s += 32;
}
static int ends(const char *s, const char *e) {
    size_t a = strlen(s), b = strlen(e);
    return a >= b && !strcmp(s + a - b, e);
}
static const char *last_part(const char *dir) {
    const char *p = strrchr(dir, '/');
    return p ? p + 1 : dir;
}
static const char *TOP[] = { "mk.exe",      "res00.dll",   "res05.dll",    "res06.dll",   "res09.dll",   "color00.dll",
                             "color01.dll", "color02.dll", "color03.dll",  "color04.dll", "color05.dll", "color06.dll",
                             "color07.dll", "blksoil.lib", "blkgrass.lib", "blksand.lib", "blksnow.lib" };
enum { NTOP = sizeof TOP / sizeof TOP[0] };
static const char *SUB[] = { "fonts", "levs", "textinit" };
static const char *FILM[STORY_FILMS] = { "a0.avi", "b0.avi", "c0.avi", "gen0.avi" };
static int track_no(const char *n) {  // track02.ogg → 2
    int t = 0, k = 0;
    if (sscanf(n, "track%d%n", &t, &k) != 1 && sscanf(n, "track %d%n", &t, &k) != 1)
        return 0;
    return t >= 2 && t <= 30 && (!strcmp(n + k, ".ogg") || !strcmp(n + k, ".wav")) ? t : 0;
}
static int wanted(const char *dir, const char *n) {
    for (int i = 0; i < NTOP; i++)
        if (!strcmp(n, TOP[i]))
            return 1;
    for (int i = 0; i < STORY_FILMS; i++)
        if (!strcmp(n, FILM[i]))
            return 1;
    char d[128];
    snprintf(d, sizeof d, "%s", last_part(dir));
    low(d);
    for (int i = 0; i < 3; i++)
        if (!strcmp(d, SUB[i]))
            return 1;
    return track_no(n) || ends(n, ".cue");
}
static File *add(int v, const char *dir, const char *name, u32 size, u32 pos) {
    if (nfl >= 20000)
        return NULL;
    if (nfl == cfl)
        fl = realloc(fl, (cfl = cfl ? cfl * 2 : 512) * sizeof(File));
    File *f = &fl[nfl++];
    memset(f, 0, sizeof *f);
    f->vol = v;
    snprintf(f->dir, sizeof f->dir, "%s", dir);
    snprintf(f->name, sizeof f->name, "%s", name);
    low(f->name);
    f->size = size;
    f->pos = pos;
    return f;
}
// ---------- FAT ----------
static u32 fat_next(const Vol *v, u32 c) {
    if (c < 2 || c >= v->nclus + 2)
        return 0;
    u32 r;
    if (v->bits == 12) {
        long long p = v->fat + c + c / 2;
        if (p + 2 > v->n)
            return 0;
        r = g16(v->d + p);
        r = c & 1 ? r >> 4 : r & 0xfff;
    } else if (v->bits == 16) {
        if (v->fat + c * 2ll + 2 > v->n)
            return 0;
        r = g16(v->d + v->fat + c * 2ll);
    } else {
        if (v->fat + c * 4ll + 4 > v->n)
            return 0;
        r = g32(v->d + v->fat + c * 4ll) & 0x0fffffff;
    }
    return r < v->nclus + 2 ? r : 0;
}
static const u8 *fat_clus(const Vol *v, u32 c) {
    long long p = v->data + (c - 2ll) * v->clus;
    return c >= 2 && p >= 0 && p + v->clus <= v->n ? v->d + p : NULL;
}
static int put16(char *o, int n, int cap, u32 c) {  // UTF-16 的一个字 → UTF-8
    if (n + 4 > cap)
        return n;
    if (c < 0x80)
        o[n++] = c;
    else if (c < 0x800) {
        o[n++] = 0xc0 | c >> 6;
        o[n++] = 0x80 | (c & 63);
    } else {
        o[n++] = 0xe0 | c >> 12;
        o[n++] = 0x80 | (c >> 6 & 63);
        o[n++] = 0x80 | (c & 63);
    }
    o[n] = 0;
    return n;
}
static void fat_dir(int k, const char *dir, u32 c, int depth) {
    Vol *v = &vol[k];
    uint16_t lfn[261] = { 0 };  // 长文件名：拆在前面的几条记录里
    long guard = v->nclus + 2;
    const u8 *b = c ? fat_clus(v, c) : v->d + v->root;
    u32 n = c ? v->clus : v->rootn * 32;
    while (b && guard-- > 0) {
        for (u32 i = 0; i + 32 <= n; i += 32) {
            const u8 *e = b + i;
            if (!e[0])
                return;
            if (e[0] == 0xe5 || e[0] == '.') {
                lfn[0] = 0;
                continue;
            }
            if (e[11] == 15) {
                static const u8 P[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
                int q = (e[0] & 31) - 1;
                if (e[0] & 64)
                    memset(lfn, 0, sizeof lfn);
                if (q >= 0 && q < 20)
                    for (int j = 0; j < 13; j++)
                        lfn[q * 13 + j] = g16(e + P[j]) == 0xffff ? 0 : g16(e + P[j]);
                continue;
            }
            if (e[11] & 8) {
                lfn[0] = 0;
                continue;
            }
            char nm[128];
            int m = 0;
            if (lfn[0])
                for (int j = 0; j < 260 && lfn[j]; j++)
                    m = put16(nm, m, sizeof nm, lfn[j]);
            else {
                for (int j = 0; j < 8 && e[j] != ' '; j++)
                    nm[m++] = e[j];
                if (e[8] != ' ')
                    nm[m++] = '.';
                for (int j = 8; j < 11 && e[j] != ' '; j++)
                    nm[m++] = e[j];
                nm[m] = 0;
            }
            lfn[0] = 0;
            low(nm);
            u32 at = g16(e + 26) | (v->bits == 32 ? g16(e + 20) << 16 : 0);
            if (e[11] & 16) {
                char q[500];
                snprintf(q, sizeof q, "%s/%s", dir, nm);
                if (depth < 8 && at)
                    fat_dir(k, q, at, depth + 1);
            } else if (wanted(dir, nm))
                add(k, dir, nm, g32(e + 28), at);
        }
        if (!c)
            return;
        c = fat_next(v, c);
        b = c ? fat_clus(v, c) : NULL;
    }
}
static int fat_at(Vol *v, long long o) {  // o：分区起点
    if (o + 512 > v->n)
        return 0;
    const u8 *b = v->d + o;
    u32 bps = g16(b + 11), spc = b[13], res = g16(b + 14), nf = b[16], rn = g16(b + 17), ts = g16(b + 19), fs = g16(b + 22);
    if (bps != 512 || !spc || (spc & (spc - 1)) || !res || nf < 1 || nf > 2 || b[510] != 0x55 || b[511] != 0xaa)
        return 0;
    if (!ts)
        ts = g32(b + 32);
    int f32 = !fs;
    if (f32)
        fs = g32(b + 36);
    u32 rs = (rn * 32 + 511) / 512, meta = res + nf * fs + rs;
    if (ts <= meta)
        return 0;
    v->kind = 1;
    v->clus = spc * 512;
    v->nclus = (ts - meta) / spc;
    v->bits = v->nclus < 4085 ? 12 : v->nclus < 65525 ? 16 : 32;
    v->fat = o + res * 512ll;
    v->root = o + (res + nf * (long long)fs) * 512;
    v->rootn = rn;
    v->data = v->root + rs * 512ll;
    v->rootc = f32 ? g32(b + 44) : 0;
    return v->root + rn * 32ll <= v->n;
}
// ---------- ISO 9660 ----------
static const u8 *iso_sec(const Vol *v, u32 s) {
    long long p = (long long)s * v->raw + v->head;
    return p + 2048 <= v->n ? v->d + p : NULL;
}
static int iso_open(Vol *v) {
    static const int R[4][2] = { { 2048, 0 }, { 2352, 16 }, { 2352, 24 }, { 2336, 8 } };
    for (int i = 0; i < 4; i++) {
        v->raw = R[i][0];
        v->head = R[i][1];
        const u8 *p = iso_sec(v, 16);
        if (p && p[0] == 1 && !memcmp(p + 1, "CD001", 5)) {
            v->kind = 2;
            v->joliet = 0;
            for (int s = 17; s < 32; s++) {
                const u8 *q = iso_sec(v, s);
                if (!q || memcmp(q + 1, "CD001", 5) || q[0] == 255)
                    break;
                if (q[0] == 2 && q[88] == '%' && q[89] == '/')
                    v->joliet = s;
            }
            return 1;
        }
    }
    return 0;
}
static void iso_dir(int k, const char *dir, u32 at, u32 size, int depth) {
    Vol *v = &vol[k];
    for (u32 s = 0; s < (size + 2047) / 2048 && s < 4096; s++) {
        const u8 *b = iso_sec(v, at + s);
        for (u32 i = 0; b && i + 34 < 2048 && b[i]; i += b[i]) {
            const u8 *e = b + i;
            int n = e[32];
            if (i + 33 + n > 2048 || (n == 1 && e[33] < 2))
                continue;
            char nm[128] = "";
            int m = 0;
            if (v->joliet) {
                for (int j = 0; j + 1 < n && !(e[33 + j] == 0 && e[34 + j] == ';'); j += 2)
                    m = put16(nm, m, sizeof nm, e[33 + j] << 8 | e[34 + j]);
            } else {
                for (; m < n && m < 120 && e[33 + m] != ';'; m++)
                    nm[m] = e[33 + m];
                nm[m] = 0;
            }
            low(nm);
            if (e[25] & 2) {
                char q[500];
                snprintf(q, sizeof q, "%s/%s", dir, nm);
                if (depth < 8)
                    iso_dir(k, q, g32(e + 2), g32(e + 10), depth + 1);
            } else if (wanted(dir, nm))
                add(k, dir, nm, g32(e + 10), g32(e + 2));
        }
    }
}
static void image(const char *path) {
    if (nvol >= 64)
        return;
    Vol *v = &vol[nvol];
    memset(v, 0, sizeof *v);
    v->d = os_map(path, &v->n);
    if (!v->d || v->n < 65536)
        return;
    if (iso_open(v)) {
        const u8 *r = iso_sec(v, v->joliet ? v->joliet : 16) + 156;
        iso_dir(nvol++, path, g32(r + 2), g32(r + 10), 0);
        return;
    }
    int ok = fat_at(v, 0);
    for (int i = 0; i < 4 && !ok; i++) {
        const u8 *e = v->d + 446 + 16 * i;
        int t = e[4];
        if (t == 1 || t == 4 || t == 6 || t == 11 || t == 12 || t == 14)
            ok = fat_at(v, g32(e + 8) * 512ll);
    }
    if (ok) {
        h_log("import: disk image %s (FAT%d)\n", path, v->bits);
        fat_dir(nvol, path, v->rootc, 0);
        nvol++;
    }
}
// ---------- 真实的文件夹 ----------
static void folder(const char *path, int depth) {
    OsEntry *e;
    int n = os_list(path, &e);
    for (int i = 0; i < n && seen < 400000; i++, seen++) {
        char p[900], l[600];
        if (snprintf(p, sizeof p, "%s/%s", path, e[i].name) >= (int)sizeof p)
            continue;
        snprintf(l, sizeof l, "%s", e[i].name);
        low(l);
        if (e[i].dir) {
            if (depth < 7 && !e[i].link && !ends(l, ".app"))
                folder(p, depth + 1);
            continue;
        }
        long long s = 0;
        if (wanted(path, l) && os_stat(p, &s, NULL, NULL) && s < 0x7fffffff) {
            File *f = add(0, path, l, (u32)s, 0);
            if (f)
                snprintf(f->path, sizeof f->path, "%s", p);
        }
        if (ends(l, ".img") || ends(l, ".ima") || ends(l, ".iso") || ends(l, ".bin") || ends(l, ".dsk") || ends(l, ".vhd"))
            image(p);
        else if ((ends(l, ".exe") || ends(l, ".rar") || ends(l, ".zip") || ends(l, ".7z")) && narch < 32 &&
                 os_stat(p, &s, NULL, NULL) && s > 20 << 20)
            snprintf(arch[narch++], 900, "%s", p);
    }
    if (n >= 0)
        free(e);
}
// ---------- 读取与复制 ----------
static int copy_out(const File *f, const char *to) {
    FILE *o = os_fopen(to, "wb");
    if (!o)
        return 0;
    const Vol *v = &vol[f->vol];
    u32 left = f->size, c = f->pos;
    int ok = 1;
    if (f->vol == 0) {
        static u8 buf[1 << 18];
        FILE *i = os_fopen(f->path, "rb");
        size_t k;
        ok = i != NULL;
        while (ok && (k = fread(buf, 1, sizeof buf, i)) > 0) {
            ok = fwrite(buf, 1, k, o) == k;
            im.done += k;
        }
        if (i)
            fclose(i);
    } else
        while (left && ok) {
            const u8 *b = v->kind == 1 ? fat_clus(v, c) : iso_sec(v, c);
            u32 n = v->kind == 1 ? v->clus : 2048;
            if (n > left)
                n = left;
            ok = b && fwrite(b, 1, n, o) == n;
            left -= n;
            im.done += n;
            c = v->kind == 1 ? fat_next(v, c) : c + 1;
        }
    return !fclose(o) && ok;
}
static u32 crc32(const u8 *p, long n) {
    static u32 t[256];
    if (!t[1])
        for (u32 i = 0; i < 256; i++) {
            u32 c = i;
            for (int k = 0; k < 8; k++)
                c = c & 1 ? c >> 1 ^ 0xedb88320u : c >> 1;
            t[i] = c;
        }
    u32 c = ~0u;
    while (n-- > 0)
        c = t[(c ^ *p++) & 255] ^ c >> 8;
    return ~c;
}
// 程序钩在 mk.exe 的固定地址上，只认得这一个版本；个别字节不同（例如去掉光盘检查的版本）可以接受
static int version_ok(const char *path) {
    long long n = 0;
    u8 *d = os_map(path, &n);
    int bad = 0;
    if (!d || n != MK_SIZE) {
        h_log("import: mk.exe has %lld bytes, expected %d\n", n, MK_SIZE);
        return 0;
    }
    for (int i = 0; i < MK_PAGES; i++) {
        long k = MK_SIZE - i * 4096l < 4096 ? MK_SIZE - i * 4096l : 4096;
        bad += crc32(d + i * 4096l, k) != mk_crc[i];
    }
    h_log("import: mk.exe differs in %d of %d parts\n", bad, MK_PAGES);
    return bad <= 4;
}
static File *find(int v, const char *dir, const char *name) {
    for (int i = 0; i < nfl; i++)
        if (fl[i].vol == v && !strcmp(fl[i].name, name) && !strcmp(fl[i].dir, dir))
            return &fl[i];
    return NULL;
}
static int in_sub(const File *f, int v, const char *dir, int s) {  // f 在 dir 的子目录 SUB[s] 里
    size_t n = strlen(dir);
    char q[128];
    if (f->vol != v || strncmp(f->dir, dir, n) || f->dir[n] != '/')
        return 0;
    snprintf(q, sizeof q, "%s", f->dir + n + 1);
    low(q);
    return !strcmp(q, SUB[s]);
}
// 光盘映像 .cue + .bin 里的音轨 → WAV
typedef struct {
    int no;
    char bin[900];
    long long a, b;
} Cda;
static Cda cda[40];
static int ncda;
static void cue(const File *f) {
    FILE *h = f->vol ? NULL : os_fopen(f->path, "r");
    char l[600], bin[900] = "", dir[500];
    int no = 0, audio = 0, isbin = 0, first = ncda;
    snprintf(dir, sizeof dir, "%s", f->dir);
    while (h && fgets(l, sizeof l, h)) {
        int m, s, fr, n;
        char *q = strstr(l, "FILE \"");
        if (q) {
            char *e = strrchr(l, '"');
            if (e > q + 6)
                *e = 0;
            snprintf(bin, sizeof bin, "%s/%s", dir, q + 6);
            isbin = strstr(e + 1, "BINARY") != NULL;
        } else if (sscanf(l, " TRACK %d", &n) == 1) {
            no = n;
            audio = strstr(l, "AUDIO") != NULL;
        } else if (sscanf(l, " INDEX %d %d:%d:%d", &n, &m, &s, &fr) == 4 && isbin && n <= 1) {
            long long at = ((m * 60 + s) * 75 + fr) * 2352ll;
            if (ncda > first && !strcmp(cda[ncda - 1].bin, bin) && cda[ncda - 1].no != no && !cda[ncda - 1].b)
                cda[ncda - 1].b = at;
            if (n == 1 && audio && ncda < 40) {
                memset(&cda[ncda], 0, sizeof cda[0]);
                cda[ncda].no = no;
                cda[ncda].a = at;
                snprintf(cda[ncda++].bin, 900, "%s", bin);
            }
        }
    }
    if (h)
        fclose(h);
    for (int i = first; i < ncda; i++) {
        long long n = 0;
        os_stat(cda[i].bin, &n, NULL, NULL);
        if (!cda[i].b || cda[i].b > n)
            cda[i].b = n;
    }
}
static int cda_out(const Cda *t, const char *to) {
    long long n = 0, k = t->b - t->a;
    u8 *d = os_map(t->bin, &n);
    if (!d || k < 2352 || t->b > n)
        return 1;
    FILE *o = os_fopen(to, "wb");
    if (!o)
        return 0;
    u32 h[11] = { 0, (u32)k + 36, 0, 0, 16, 0x00020001, 44100, 176400, 0x00100004, 0, (u32)k };
    memcpy(h, "RIFF", 4);
    memcpy(h + 2, "WAVE", 4);
    memcpy(h + 3, "fmt ", 4);
    memcpy(h + 9, "data", 4);
    fwrite(h, 44, 1, o);
    int ok = 1;
    for (long long p = 0; p < k && ok; p += 1 << 18) {
        size_t m = k - p < 1 << 18 ? k - p : 1 << 18;
        ok = fwrite(d + t->a + p, 1, m, o) == m;
        im.done += m;
    }
    return !fclose(o) && ok;
}
// ---------- 主流程 ----------
static void search(const char *path) {
    int dir = 0;
    char p[900], l[900];
    snprintf(p, sizeof p, "%s", path);
    for (char *c = p; *c; c++)
        if (*c == '\\')
            *c = '/';
    if (!os_stat(p, NULL, NULL, &dir))
        return;
    snprintf(l, sizeof l, "%s", p);
    low(l);
    if (!dir) {  // 选中的是一个文件：mk.exe 或映像 → 看它所在的文件夹；其他 → 当作压缩包
        char *q = strrchr(p, '/');
        int up = !strcmp(last_part(l), "mk.exe") || ends(l, ".img") || ends(l, ".iso") || ends(l, ".cue") || ends(l, ".bin") ||
                 ends(l, ".avi") || ends(l, ".ogg") || ends(l, ".dll");
        if (!up) {
            snprintf(arch[narch++], 900, "%s", p);
            return;
        }
        if (q)
            *q = 0;
    }
    folder(p, 0);
}
static int best_game(int *v, char *dir) {
    int best = 0;
    for (int i = 0; i < nfl; i++)
        if (!strcmp(fl[i].name, "mk.exe")) {
            int s = 0;
            for (int k = 0; k < NTOP; k++)
                s += find(fl[i].vol, fl[i].dir, TOP[k]) != NULL;
            for (int k = 0; k < 3; k++)
                for (int j = 0; j < nfl; j++)
                    if (in_sub(&fl[j], fl[i].vol, fl[i].dir, k)) {
                        s++;
                        break;
                    }
            if (s > best) {
                best = s;
                *v = fl[i].vol;
                strcpy(dir, fl[i].dir);
            }
        }
    return best;
}
static volatile long child;
void import_abort(void) {  // 退出程序：不留下还在解压的进程
    if (child)
        os_kill(child);
}
static int unpack(const char *file, const char *to) {
    const char *t = os_tar();
    if (!t)
        return 0;
    os_rmtree(to);
    os_mkdirs(to);
    char *av[] = { (char *)t, "-xf", (char *)file, "-C", (char *)to, NULL };
    long p = os_spawn(av);
    int code = 1;
    if (!p)
        return 0;
    child = p;
    long long n = 0;
    os_stat(file, &n, NULL, NULL);
    im.total = n * 1.9;
    while (!os_wait(p, &code)) {
        SDL_Delay(200);
        im.done += n / 60.;  // 不知道真实进度，慢慢往前走
        if (im.done > im.total * .97)
            im.done = im.total * .97;
    }
    child = 0;
    h_log("import: %s %s -> %d\n", t, file, code);
    return code == 0 || code == 1;
}
static int fail(int e, const char *d) {
    snprintf(im.detail, sizeof im.detail, "%s", d ? d : "");
    im.err = e;
    im.state = IM_FAIL;
    h_log("import: failed %d %s\n", e, im.detail);
    return 0;
}
static char src_[1200];
static int run(void *u) {
    char tmp[1200], part[1200], p[1400], dir[500] = "";
    int v = 0;
    snprintf(tmp, sizeof tmp, "%s/unpack.tmp", save_dir);
    snprintf(part, sizeof part, "%s/game.part", save_dir);
    os_rmtree(tmp);
    os_rmtree(part);
    nvol = 1;
    nfl = narch = ncda = seen = 0;
    h_log("import: from %s\n", src_);
    search(src_);
    int best = best_game(&v, dir), tried = 0, opened = 0;
    int extra = 0;
    for (int i = 0; i < nfl; i++)
        for (int k = 0; k < STORY_FILMS; k++)
            extra += !strcmp(fl[i].name, FILM[k]);
    if (!best && !extra && narch) {
        im.state = IM_UNPACK;
        double mb = os_free_space(save_dir);
        long long n = 0;
        os_stat(arch[0], &n, NULL, NULL);
        if (mb >= 0 && mb < n / 1048576. * 2 + 700)
            return fail(IE_SPACE, "");
        for (int i = 0; i < narch && i < 4 && !best; i++) {
            tried++;
            im.done = 0;
            if (!unpack(arch[i], tmp))
                continue;
            opened++;
            im.state = IM_LOOK;
            int keep = narch;
            folder(tmp, 0);
            narch = keep;
            best = best_game(&v, dir);
            im.state = IM_UNPACK;
        }
    }
    im.state = IM_COPY;
    File *film[STORY_FILMS] = { 0 }, *trk[31] = { 0 };
    for (int i = 0; i < nfl; i++) {
        for (int k = 0; k < STORY_FILMS; k++)
            if (!film[k] && !strcmp(fl[i].name, FILM[k]))
                film[k] = &fl[i];
        int t = track_no(fl[i].name);
        if (t && !trk[t])
            trk[t] = &fl[i];
        if (ends(fl[i].name, ".cue"))
            cue(&fl[i]);
    }
    im.done = im.total = 0;
    im.films = im.music = im.game = 0;
    for (int k = 0; k < STORY_FILMS; k++)
        if (film[k])
            im.films++, im.total += film[k]->size;
    for (int k = 0; k < 31; k++)
        if (trk[k])
            im.music++, im.total += trk[k]->size;
    for (int k = 0; k < ncda; k++)
        if (cda[k].no > 1 && cda[k].no < 31 && !trk[cda[k].no])
            im.music++, im.total += cda[k].b - cda[k].a;
    h_log("import: %d of %d game parts in '%s', %d films, %d music tracks\n", best, NTOP + 3, dir, im.films, im.music);
    if (!best && !im.films && !im.music) {
        os_rmtree(tmp);
        return fail(tried && !opened ? IE_UNPACK : IE_NOTHING, "");
    }
    if (best && best < NTOP + 3) {
        char miss[300] = "";
        for (int k = 0; k < NTOP; k++)
            if (!find(v, dir, TOP[k]) && strlen(miss) < 200) {
                strcat(miss, miss[0] ? ", " : "");
                strcat(miss, TOP[k]);
            }
        for (int k = 0; k < 3; k++) {
            int n = 0;
            for (int j = 0; j < nfl; j++)
                n += in_sub(&fl[j], v, dir, k);
            if (!n) {
                strcat(miss, miss[0] ? ", " : "");
                strcat(miss, SUB[k]);
            }
        }
        os_rmtree(tmp);
        return fail(IE_MISSING, miss);
    }
    double need = 0;
    if (best)
        for (int i = 0; i < nfl; i++) {
            int use = fl[i].vol == v && !strcmp(fl[i].dir, dir);
            for (int k = 0; k < 3; k++)
                use |= in_sub(&fl[i], v, dir, k);
            if (use)
                need += fl[i].size;
        }
    im.total += need;
    double mb = os_free_space(save_dir);
    if (mb >= 0 && mb < im.total / 1048576 + 300)
        return fail(IE_SPACE, "");
    if (best) {
        os_mkdirs(part);
        for (int k = 0; k < 3; k++) {
            snprintf(p, sizeof p, "%s/%s", part, SUB[k]);
            os_mkdirs(p);
        }
        snprintf(p, sizeof p, "%s/mk.exe", part);
        if (!copy_out(find(v, dir, "mk.exe"), p))
            return fail(IE_WRITE, p);
        if (!version_ok(p)) {
            os_rmtree(part);
            os_rmtree(tmp);
            return fail(IE_VERSION, "");
        }
        for (int i = 0; i < nfl; i++) {
            File *f = &fl[i];
            const char *s = NULL;
            if (f->vol == v && !strcmp(f->dir, dir)) {
                for (int k = 1; k < NTOP; k++)
                    if (!strcmp(f->name, TOP[k]))
                        s = "";
            } else
                for (int k = 0; k < 3; k++)
                    if (in_sub(f, v, dir, k))
                        s = SUB[k];
            if (!s)
                continue;
            snprintf(p, sizeof p, "%s/%s%s%s", part, s, s[0] ? "/" : "", f->name);
            if (!copy_out(f, p))
                return fail(IE_WRITE, p);
        }
        snprintf(p, sizeof p, "%s/game", save_dir);
        os_rmtree(p);
        if (!os_rename(part, p))
            return fail(IE_WRITE, p);
        im.game = 1;
    }
    snprintf(p, sizeof p, "%s/films", save_dir);
    if (im.films)
        os_mkdirs(p);
    for (int k = 0; k < STORY_FILMS; k++)
        if (film[k]) {
            snprintf(p, sizeof p, "%s/films/%s", save_dir, FILM[k]);
            if (!copy_out(film[k], p))
                return fail(IE_WRITE, p);
        }
    snprintf(p, sizeof p, "%s/music", save_dir);
    if (im.music)
        os_mkdirs(p);
    for (int t = 2; t < 31; t++)
        if (trk[t]) {
            snprintf(p, sizeof p, "%s/music/Track%02d.%s", save_dir, t, trk[t]->name + strlen(trk[t]->name) - 3);
            if (!copy_out(trk[t], p))
                return fail(IE_WRITE, p);
        }
    for (int k = 0; k < ncda; k++)
        if (cda[k].no > 1 && cda[k].no < 31 && !trk[cda[k].no]) {
            snprintf(p, sizeof p, "%s/music/Track%02d.wav", save_dir, cda[k].no);
            if (!cda_out(&cda[k], p))
                return fail(IE_WRITE, p);
        }
    os_rmtree(tmp);
    im.done = im.total;
    h_log("import: done\n");
    im.state = IM_DONE;
    return 0;
}
void import_start(const char *src) {
    memset(&im, 0, sizeof im);
    snprintf(src_, sizeof src_, "%s", src);
    im.state = IM_LOOK;
    if (!SDL_CreateThread(run, "import", NULL))
        fail(IE_WRITE, "thread");
}
