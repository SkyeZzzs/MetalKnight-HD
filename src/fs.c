// 游戏眼里的文件：先查存档目录，再查游戏目录；名字不分大小写
#include "cpu.h"
#include "sys.h"
#include "host.h"
#include "os.h"
static int lower(int c) {
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}
static int ci(const char *a, const char *b) {
    for (;; a++, b++) {
        if (lower(*a & 255) != lower(*b & 255))
            return 1;
        if (!*a)
            return 0;
    }
}
// 逐级查找真实的文件名（游戏里的大小写和硬盘上的不一定相同）
static int resolve(const char *root, const char *n, char *out) {
    snprintf(out, 1200, "%s", root);
    char part[300];
    while (*n) {
        int k = 0;
        while (*n && *n != '/' && k < 299)
            part[k++] = *n++;
        part[k] = 0;
        while (*n == '/')
            n++;
        if (!k)
            continue;
        OsEntry *e;
        int c = os_list(out, &e), hit = 0;
        if (c < 0)
            return 0;
        for (int i = 0; i < c && !hit; i++)
            if (!ci(e[i].name, part) && strlen(out) + strlen(e[i].name) < 1190) {
                strcat(out, "/");
                strcat(out, e[i].name);
                hit = 1;
            }
        free(e);
        if (!hit)
            return 0;
    }
    return 1;
}
static int copy_file(const char *from, const char *to) {
    FILE *a = os_fopen(from, "rb"), *b = os_fopen(to, "wb");
    char buf[4096];
    size_t k;
    int ok = a && b;
    while (ok && (k = fread(buf, 1, 4096, a)))
        ok = fwrite(buf, 1, k, b) == k;
    if (a)
        fclose(a);
    if (b)
        fclose(b);
    return ok;
}
FILE *fs_open(const char *n, const char *mode) {
    char p[1400], q[1400];
    if (mode[0] == 'r') {
        if (resolve(save_dir, n, p))
            return os_fopen(p, mode);
        if (!resolve(game_dir, n, p))
            return NULL;
        if (!mode[1] || (mode[1] == 'b' && !mode[2]))
            return os_fopen(p, mode);
    }
    // 要写：一律写到存档目录，游戏文件不动
    snprintf(q, sizeof q, "%s/%s", save_dir, n);
    char *c = strrchr(q, '/');
    *c = 0;
    os_mkdirs(q);
    *c = '/';
    if (mode[0] == 'r') {
        if (!copy_file(p, q))
            return NULL;
    } else {
        char r[1400];
        if (resolve(save_dir, n, r))
            return os_fopen(r, mode);
    }
    return os_fopen(q, mode);
}
static u8 *slurp(const char *p, long *len) {
    FILE *f = os_fopen(p, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *d = malloc(n + 1);
    n = fread(d, 1, n, f);
    d[n] = 0;
    fclose(f);
    if (len)
        *len = n;
    return d;
}
u8 *fs_read(const char *n, long *len) {
    char p[1400];
    return resolve(game_dir, n, p) ? slurp(p, len) : NULL;
}
u8 *fs_read_save(const char *n, long *len) {
    char p[1400];
    return resolve(save_dir, n, p) ? slurp(p, len) : NULL;
}
int fs_delete(const char *n) {
    char p[1400];
    return resolve(save_dir, n, p) && os_remove(p);
}
static int wild(const char *p, const char *s) {
    for (; *p; p++, s++) {
        if (*p == '*') {
            while (*p == '*')
                p++;
            if (!*p)
                return 1;
            for (; *s; s++)
                if (wild(p, s))
                    return 1;
            return 0;
        }
        if (!*s || (*p != '?' && lower(*p & 255) != lower(*s & 255)))
            return 0;
    }
    return !*s;
}
static int by_name(const char *a, const char *b) {
    for (;; a++, b++) {
        int x = lower(*a & 255), y = lower(*b & 255);
        if (x != y || !x)
            return x - y;
    }
}
char **fs_glob(const char *pat, int *n, char *dir) {
    const char *b = strrchr(pat, '/');
    char d[300] = "";
    if (b) {
        snprintf(d, 300, "%.*s", (int)(b - pat), pat);
        b++;
    } else
        b = pat;
    strcpy(dir, d);
    char **L = malloc(sizeof(char *) * 1024);
    int c = 0;
    for (int k = 0; k < 2; k++) {
        char p[1400];
        OsEntry *e;
        if (!resolve(k ? game_dir : save_dir, d, p))
            continue;
        int m = os_list(p, &e);
        if (m < 0)
            continue;
        for (int j = 0; j < m && c < 1000; j++)
            if (e[j].name[0] != '.' && wild(b, e[j].name)) {
                int dup = 0;
                for (int i = 0; i < c; i++)
                    if (!ci(L[i], e[j].name))
                        dup = 1;
                if (!dup) {
                    L[c] = malloc(strlen(e[j].name) + 1);
                    strcpy(L[c++], e[j].name);
                }
            }
        free(e);
    }
    for (int i = 1; i < c; i++)
        for (int j = i; j && by_name(L[j - 1], L[j]) > 0; j--) {
            char *t = L[j];
            L[j] = L[j - 1];
            L[j - 1] = t;
        }
    *n = c;
    return L;
}
void fs_stat(const char *dir, const char *n, long *sz, u32 *lo, u32 *hi) {
    char q[600], p[1400];
    snprintf(q, 600, "%s%s%s", dir, dir[0] ? "/" : "", n);
    long long s = 0;
    uint64_t t = 0;
    if (resolve(save_dir, q, p) || resolve(game_dir, q, p))
        os_stat(p, &s, &t, NULL);
    *sz = (long)s;
    t = (t + 11644473600ull) * 10000000ull;
    *lo = (u32)t;
    *hi = t >> 32;
}
