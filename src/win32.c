// Win32 接口模拟：只实现 mk.exe 用到的部分（单线程、无 DOSBox、无 Windows 95）
#include "cpu.h"
#include "sys.h"
#include "host.h"
#include "os.h"
#include "setup.h"
#include "pak.h"
#include "gfx.h"
#define API(n) static int n(void)
#define RETV(v, k)                                                                                                               \
    do {                                                                                                                         \
        R[EAX] = (u32)(v);                                                                                                       \
        return (k);                                                                                                              \
    } while (0)
char game_dir[1024], save_dir[1024];
int log_on;
static u32 statics = 0x00030000;  // 字符串等静态数据
u32 g_static(u32 n) {
    u32 a = statics;
    statics += (n + 7) & ~7u;
    if (statics > 0x000a0000)
        die("static area full");
    return a;
}
char *S(u32 a) {
    return a ? (char *)PTR(a) : NULL;
}
void die(const char *fmt, ...) {
    char b[1024];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    h_log("FATAL: %s\n", b);
    host_fatal(b);
    exit(3);
}
// ---------- 堆 ----------
#define HEAP0 0x20000000u
#define HEAP1 0x3f000000u
static u32 heap_top = HEAP0 + 8, bins[128], bint[128], binn[128], heap_used;  // 每档先进先出：刚释放的块不马上重用，留 48 个缓冲
static int binof(u32 n) {
    if (n <= 16)
        return 0;
    int b = 31 - __builtin_clz(n - 1);
    return (b - 4) * 4 + (((n - 1) >> (b - 2)) & 3) + 1;
}
static u32 binsz(int i) {
    if (i == 0)
        return 16;
    i--;
    int b = i / 4 + 4;
    return (1u << b) + ((i % 4) + 1) * (1u << (b - 2));
}
u32 g_alloc(u32 n) {
    int b = binof(n ? n : 1);
    u32 sz = binsz(b), a = bins[b];
    if (a && (binn[b] > 48 || sz > 2048 || heap_top + sz + 8 > HEAP1)) {
        bins[b] = R32(a);
        binn[b]--;
        if (!bins[b])
            bint[b] = 0;
    } else {
        a = heap_top + 8;
        heap_top += (sz + 8 + 15) & ~15u;
        if (heap_top > HEAP1)
            die("game memory full");
    }  // 与原版一样按 16 字节对齐
    R32(a - 8) = n;
    R32(a - 4) = 0xa110c000u | b;
    heap_used += n;
    return a;
}
void g_free(u32 a) {
    if (!a)
        return;
    u32 t = R32(a - 4);
    if ((t & 0xffffff00u) != 0xa110c000u) {
        h_log("bad free %x (tag %x)\n", a, t);
        return;
    }
    int b = t & 0xff;
    heap_used -= R32(a - 8);
    R32(a - 4) = 0xdead0000u;
    R32(a) = 0;
    if (bint[b])
        R32(bint[b]) = a;
    else
        bins[b] = a;
    bint[b] = a;
    binn[b]++;
}
u32 g_size(u32 a) {
    return R32(a - 8);
}
static u32 g_realloc(u32 a, u32 n, int zero) {
    if (!a) {
        a = g_alloc(n);
        if (zero)
            memset(PTR(a), 0, n);
        return a;
    }
    u32 o = R32(a - 8);
    if (n <= binsz(R32(a - 4) & 0xff)) {
        R32(a - 8) = n;
        heap_used += n - o;
        if (zero && n > o)
            memset(PTR(a + o), 0, n - o);
        return a;
    }
    u32 b = g_alloc(n);
    memcpy(PTR(b), PTR(a), o < n ? o : n);
    if (zero && n > o)
        memset(PTR(b + o), 0, n - o);
    g_free(a);
    return b;
}
// ---------- 模块与资源 ----------
typedef struct {
    char name[32];
    u32 base, size;
    u8 *pe;
    u32 rsrc_rva, nsec;
} Mod;
Mod mods[24];
int nmod;
static u32 rva2off(Mod *m, u32 rva) {
    u32 h = m->base;
    u32 pe = R32(h + 0x3c);
    int n = R16(h + pe + 6);
    u32 o = h + pe + 24 + R16(h + pe + 20);
    for (int i = 0; i < n; i++, o += 40) {
        u32 va = R32(o + 12), rs = R32(o + 16);
        if (rva >= va && rva < va + rs)
            return R32(o + 20) + rva - va;
    }
    return rva;
}
static u32 dll_top = 0x10000000u;
static const char *basename_(const char *p) {
    const char *b = p;
    for (; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':')
            b = p + 1;
    return b;
}
static int icmp(const char *a, const char *b) {
    for (;; a++, b++) {
        int x = *a, y = *b;
        if (x >= 'A' && x <= 'Z')
            x += 32;
        if (y >= 'A' && y <= 'Z')
            y += 32;
        if (x != y)
            return x - y;
        if (!x)
            return 0;
    }
}
static Mod *mod_by_name(const char *n) {
    n = basename_(n);
    for (int i = 0; i < nmod; i++)
        if (!icmp(mods[i].name, n))
            return &mods[i];
    return NULL;
}
static Mod *mod_by_base(u32 b) {
    for (int i = 0; i < nmod; i++)
        if (mods[i].base == b)
            return &mods[i];
    return NULL;
}
u32 load_module(const char *name) {
    Mod *m = mod_by_name(name);
    if (m)
        return m->base;
    long n;
    u8 *d = fs_read(basename_(name), &n);
    if (!d)
        return 0;
    m = &mods[nmod++];
    snprintf(m->name, sizeof m->name, "%s", basename_(name));
    m->base = dll_top;
    m->size = n;
    memcpy(PTR(m->base), d, n);
    free(d);
    dll_top += (n + 0xffff) & ~0xffffu;
    if (dll_top > HEAP0)
        die("too many modules");
    return m->base;
}
static u32 res_dir(Mod *m, u32 dir, u32 id, const char *nm, int sub) {
    u32 b = m->base + m->rsrc_rva;
    int nn = R16(b + dir + 12), ni = R16(b + dir + 14);
    u32 e = b + dir + 16;
    for (int i = 0; i < nn + ni; i++, e += 8) {
        u32 k = R32(e), v = R32(e + 4);
        int hit;
        if (i < nn) {
            if (!nm)
                continue;
            u32 s = b + (k & 0x7fffffff);
            int l = R16(s);
            hit = l == (int)strlen(nm);
            for (int j = 0; hit && j < l; j++) {
                int x = R16(s + 2 + 2 * j), y = (u8)nm[j];
                if (x >= 'a' && x <= 'z')
                    x -= 32;
                if (y >= 'a' && y <= 'z')
                    y -= 32;
                hit = x == y;
            }
        } else
            hit = !nm && (k == id || id == ~0u);
        if (hit)
            return v;
    }
    return 0;
}
u32 find_res(u32 mod, u32 type, u32 name) {
    Mod *m = mod_by_base(mod ? mod : 0x400000);
    if (!m)
        return 0;
    if (!m->rsrc_rva) {
        u32 h = m->base, pe = R32(h + 0x3c), rv = R32(h + pe + 24 + 112);
        if (!rv)
            return 0;
        m->rsrc_rva = m->base == 0x400000 ? rv : rva2off(m, rv);
    }
    u32 t = res_dir(m, 0, type, type > 0xffff ? S(type) : NULL, 0);
    if (!(t >> 31))
        return 0;
    u32 n = res_dir(m, t & 0x7fffffff, name, name > 0xffff ? S(name) : NULL, 0);
    if (!(n >> 31))
        return 0;
    u32 l = res_dir(m, n & 0x7fffffff, ~0u, NULL, 0);
    return l ? m->base + m->rsrc_rva + l : 0;
}
u32 res_data(u32 mod, u32 h) {
    Mod *m = mod_by_base(mod ? mod : 0x400000);
    if (!m || !h)
        return 0;
    u32 rv = R32(h);
    u32 addr = m->base + (m->base == 0x400000 ? rv : rva2off(m, rv));
    // 仅替换英文版的语音，沿用原版的音效通道、音量和触发时机。原文件与游戏逻辑不变。
    if (game_english && !icmp(m->name, "res09.dll") && !memcmp(PTR(addr), "RIFF", 4)) {
        int id = res_id(addr) - 900000;
        if ((id >= 5100 && id <= 5114) || (id >= 5200 && id <= 5212)) {
            static u32 voices[113];
            u32 *voice = &voices[id - 5100];
            if (!*voice) {
                char file[32];
                long bytes;
                snprintf(file, sizeof file, "en/%d.wav", id);
                u8 *wav = pak_get(file, &bytes);
                if (!wav || bytes < 44 || bytes > 1024 * 1024 || memcmp(wav, "RIFF", 4) ||
                    memcmp(wav + 8, "WAVEfmt ", 8) || memcmp(wav + 36, "data", 4) || *(u32 *)(wav + 40) != bytes - 44)
                    return addr;
                *voice = g_alloc((u32)bytes);
                memcpy(PTR(*voice), wav, bytes);
                if (log_on || getenv("MKTRACE"))
                    h_log("English voice %d, %ld bytes\n", id, bytes);
            }
            return *voice;
        }
    }
    return addr;
}
API(k_LoadLibraryA) {
    char *n = S(ARG(0));
    u32 b = !icmp(basename_(n), "user32.dll") ? 0x00090000 : load_module(n);
    if (!b)
        h_log("LoadLibrary failed: %s\n", n);
    RETV(b, 1);
}
API(k_GetModuleHandleA) {
    u32 a = ARG(0);
    if (!a)
        RETV(0x400000, 1);
    Mod *m = mod_by_name(S(a));
    RETV(m ? m->base : 0, 1);
}
API(k_GetModuleFileNameA) {
    char *d = S(ARG(1));
    Mod *m = mod_by_base(ARG(0) ? ARG(0) : 0x400000);
    snprintf(d, ARG(2), "C:\\MK\\%s", m ? m->name : "mk.exe");
    RETV(strlen(d), 3);
}
API(k_FindResourceA) {
    RETV(find_res(ARG(0), ARG(2), ARG(1)), 3);
}
API(k_LoadResource) {
    RETV(res_data(ARG(0), ARG(1)), 2);
}
API(k_LockResource) {
    RETV(ARG(0), 1);
}
API(k_FreeLibrary) {
    RETV(1, 1);
}
static u32 proc_by_name(const char *n);
API(k_GetProcAddress) {
    char *n = ARG(1) > 0xffff ? S(ARG(1)) : "#";
    RETV(proc_by_name(n), 2);
}
// ---------- 文件 ----------
typedef struct {
    FILE *f;
    int used;
    int find;
    char pat[260];
    char **list;
    int n, i;
} HF;
static HF hf[64];
static int newh(void) {
    for (int i = 1; i < 64; i++)
        if (!hf[i].used) {
            memset(&hf[i], 0, sizeof(HF));
            hf[i].used = 1;
            return i;
        }
    die("too many files");
    return 0;
}
#define FH(h) (&hf[((h) - 0x100) & 63])
static void norm(const char *p, char *o) {  // 去掉盘符和 C:\MK\，反斜杠改斜杠
    while (*p == ' ')
        p++;
    if (p[0] && p[1] == ':') {
        o[0] = p[0] | 32;
        p += 2;
    } else
        o[0] = 'c';
    char *q = o + 1;
    while (*p == '\\' || *p == '/')
        p++;
    if ((p[0] | 32) == 'm' && (p[1] | 32) == 'k' && (p[2] == '\\' || p[2] == '/')) {
        p += 3;
        while (*p == '\\' || *p == '/')
            p++;
    }
    if (p[0] == '.' && (p[1] == '\\' || p[1] == '/'))
        p += 2;
    for (; *p; p++)
        *q++ = *p == '\\' ? '/' : *p;
    *q = 0;
}
char last_blk[32], last_map[64];
API(k_CreateFileA) {
    char n[300];
    norm(S(ARG(0)), n);
    if (strstr(n, ".map") || strstr(n, ".MAP"))
        snprintf(last_map, 64, "%s", n);
    if (!strncasecmp(n + 1, "blk", 3)) {
        snprintf(last_blk, 32, "%s", n + 1);
        for (char *q = last_blk; *q; q++)
            if (*q >= 'A' && *q <= 'Z')
                *q += 32;
    }
    u32 acc = ARG(1), disp = ARG(4);
    int wr = (acc & 0x40000000) != 0;
    FILE *f = NULL;
    if (n[0] == 'c') {
        if (disp == 1) {
            f = fs_open(n + 1, "rb");
            if (f) {
                fclose(f);
                lasterr = 80;
                RETV(-1, 7);
            }
        }
        if (disp == 2 || disp == 1)
            f = fs_open(n + 1, "w+b");
        else if (wr) {
            f = fs_open(n + 1, "r+b");
            if (!f && disp == 4)
                f = fs_open(n + 1, "w+b");
            if (f && disp == 5) {
                fclose(f);
                f = fs_open(n + 1, "w+b");
            }
        } else
            f = fs_open(n + 1, "rb");
    } else if (n[0] == 'd' && host_film(n + 1))
        f = fs_open("mk.exe", "rb");  // 光盘上的影片：只检查有没有
    if (log_on)
        h_log("CreateFile %s acc %x disp %d -> %s\n", n, acc, disp, f ? "ok" : "FAIL");
    if (!f) {
        lasterr = 2;
        RETV(-1, 7);
    }
    int h = newh();
    hf[h].f = f;
    lasterr = 0;
    RETV(0x100 + h, 7);
}
u32 lasterr;
API(k_CloseHandle) {
    u32 h = ARG(0);
    if (h > 0x100 && h < 0x140) {
        HF *x = FH(h);
        if (x->f)
            fclose(x->f);
        x->used = 0;
    }
    RETV(1, 1);
}
API(k_ReadFile) {
    HF *h = FH(ARG(0));
    os_touch(PTR(ARG(1)), ARG(2));
    u32 n = h->f ? fread(PTR(ARG(1)), 1, ARG(2), h->f) : 0;
    if (ARG(3))
        R32(ARG(3)) = n;
    RETV(1, 5);
}
API(k_WriteFile) {
    u32 h = ARG(0);
    if (h < 0x100) {
        if (ARG(3))
            R32(ARG(3)) = ARG(2);
        h_log("%.*s", (int)ARG(2), S(ARG(1)));
        RETV(1, 5);
    }
    HF *x = FH(h);
    fflush(x->f);
    u32 n = fwrite(PTR(ARG(1)), 1, ARG(2), x->f);
    fflush(x->f);
    if (ARG(3))
        R32(ARG(3)) = n;
    RETV(1, 5);
}
API(k_SetFilePointer) {
    HF *h = FH(ARG(0));
    if (!h->f)
        RETV(-1, 4);
    fseek(h->f, (s32)ARG(1), ARG(3) == 0 ? SEEK_SET : ARG(3) == 1 ? SEEK_CUR : SEEK_END);
    RETV(ftell(h->f), 4);
}
API(k_SetEndOfFile) {
    RETV(1, 1);
}
API(k_FlushFileBuffers) {
    RETV(1, 1);
}
API(k_GetFileType) {
    RETV(ARG(0) >= 0x100 ? 1 : 0, 1);
}
API(k_GetStdHandle) {
    RETV(ARG(0) == -10u ? 3 : ARG(0) == -11u ? 7 : 11, 1);
}
API(k_DeleteFileA) {
    char n[300];
    norm(S(ARG(0)), n);
    RETV(fs_delete(n + 1), 1);
}
API(k_GetFullPathNameA) {
    char n[300];
    norm(S(ARG(0)), n);
    char b[320];
    snprintf(b, sizeof b, "%c:\\MK\\%s", n[0] - 32, n + 1);
    for (char *p = b; *p; p++)
        if (*p == '/')
            *p = '\\';
    u32 l = strlen(b);
    if (ARG(1) > l) {
        strcpy(S(ARG(2)), b);
        if (ARG(3))
            R32(ARG(3)) = ARG(2) + (u32)(basename_(b) - b);
    }
    RETV(l, 4);
}
static int fd_fill(HF *h, u32 d) {
    if (h->i >= h->n)
        return 0;
    char *n = h->list[h->i++];
    memset(PTR(d), 0, 320);
    long sz = 0;
    u32 lo, hi;
    fs_stat(h->pat, n, &sz, &lo, &hi);
    R32(d) = 0x20;
    for (int k = 0; k < 3; k++) {
        R32(d + 4 + 8 * k) = lo;
        R32(d + 8 + 8 * k) = hi;
    }
    R32(d + 32) = sz;
    snprintf(S(d + 44), 260, "%s", n);
    return 1;
}
API(k_FindFirstFileA) {
    char n[300];
    norm(S(ARG(0)), n);
    int i = newh();
    HF *h = &hf[i];
    h->find = 1;
    h->list = fs_glob(n + 1, &h->n, h->pat);
    if (log_on)
        h_log("FindFirst %s -> %d\n", n, h->n);
    if (!fd_fill(h, ARG(1))) {
        h->used = 0;
        lasterr = 2;
        RETV(-1, 2);
    }
    RETV(0x100 + i, 2);
}
API(k_FindNextFileA) {
    int r = fd_fill(FH(ARG(0)), ARG(1));
    if (!r)
        lasterr = 18;
    RETV(r, 2);
}
API(k_FindClose) {
    FH(ARG(0))->used = 0;
    RETV(1, 1);
}
API(k_GetDriveTypeA) {
    char *p = S(ARG(0));
    int d = p ? (p[0] | 32) : 'c';
    RETV(d == 'c' ? 3 : d == 'd' ? 5 : 1, 1);
}
API(k_GetVolumeInformationA) {
    char *p = S(ARG(0));
    if (log_on)
        h_log("GetVolumeInformation %s\n", p ? p : "-");
    if (ARG(1))
        snprintf(S(ARG(1)), ARG(2), "%s", p && (p[0] | 32) == 'd' ? "Dark Front" : "MK");
    if (ARG(3))
        R32(ARG(3)) = 0x12345678;
    if (ARG(4))
        R32(ARG(4)) = 255;
    if (ARG(5))
        R32(ARG(5)) = 0;
    if (ARG(6))
        snprintf(S(ARG(6)), ARG(7), "%s", "FAT");
    RETV(1, 8);
}
API(k_FileTimeToLocalFileTime) {
    R32(ARG(1)) = R32(ARG(0));
    R32(ARG(1) + 4) = R32(ARG(0) + 4);
    RETV(1, 2);
}
static void st_fill(u32 a, time_t t, int ms) {
    struct tm q;
    q = *localtime(&t);
    R16(a) = q.tm_year + 1900;
    R16(a + 2) = q.tm_mon + 1;
    R16(a + 4) = q.tm_wday;
    R16(a + 6) = q.tm_mday;
    R16(a + 8) = q.tm_hour;
    R16(a + 10) = q.tm_min;
    R16(a + 12) = q.tm_sec;
    R16(a + 14) = ms;
}
API(k_FileTimeToSystemTime) {
    u64 v = R32(ARG(0)) | ((u64)R32(ARG(0) + 4) << 32);
    st_fill(ARG(1), (time_t)(v / 10000000ull - 11644473600ull), 0);
    RETV(1, 2);
}
static time_t wall(void) {
    static int k = -1;
    static time_t t;
    if (k < 0) {
        char *e = getenv("FIXTIME");
        k = e != 0;
        if (e)
            t = atoi(e);
    }
    return k ? t : time(0);
}  // FIXTIME：核对用，固定钟点 = 固定随机数
API(k_GetSystemTime) {
    st_fill(ARG(0), wall(), 0);
    RETV(0, 1);
}
API(k_GetLocalTime) {
    st_fill(ARG(0), wall(), 0);
    RETV(0, 1);
}
API(k_GetTimeZoneInformation) {
    memset(PTR(ARG(0)), 0, 172);
    RETV(0, 1);
}
API(k_WritePrivateProfileStringA) {
    RETV(1, 4);
}
// ---------- 内存 / 进程 ----------
static u32 vtop = 0x3f000000u;
API(k_HeapCreate) {
    RETV(0x5000, 3);
}
API(k_HeapDestroy) {
    RETV(1, 1);
}
API(k_HeapAlloc) {
    u32 a = g_alloc(ARG(2));
    if (ARG(1) & 8)
        memset(PTR(a), 0, ARG(2));
    RETV(a, 3);
}
API(k_HeapFree) {
    g_free(ARG(2));
    RETV(1, 3);
}
API(k_HeapReAlloc) {
    RETV(g_realloc(ARG(2), ARG(3), ARG(1) & 8), 4);
}
API(k_HeapValidate) {
    RETV(1, 3);
}
API(k_VirtualAlloc) {
    u32 a = ARG(0), n = (ARG(1) + 0xffff) & ~0xffffu;
    if (a)
        RETV(a, 4);
    a = vtop;
    vtop += n;
    if (vtop > 0x3ff00000u)
        die("virtual memory full");
    memset(PTR(a), 0, n);
    RETV(a, 4);
}
API(k_VirtualFree) {
    RETV(1, 3);
}
API(k_GlobalAlloc) {
    u32 a = g_alloc(ARG(1));
    if (ARG(0) & 0x40)
        memset(PTR(a), 0, ARG(1));
    RETV(a, 2);
}
API(k_LocalAlloc) {
    u32 a = g_alloc(ARG(1));
    if (ARG(0) & 0x40)
        memset(PTR(a), 0, ARG(1));
    RETV(a, 2);
}
API(k_GlobalFree) {
    g_free(ARG(0));
    RETV(0, 1);
}
API(k_GlobalLock) {
    RETV(ARG(0), 1);
}
API(k_GlobalUnlock) {
    RETV(0, 1);
}
API(k_GlobalHandle) {
    RETV(ARG(0), 1);
}
API(k_GlobalFlags) {
    RETV(0, 1);
}
API(k_GlobalReAlloc) {
    RETV(g_realloc(ARG(0), ARG(1), ARG(2) & 0x40), 3);
}
API(k_CS) {
    RETV(0, 1);
}
API(k_InterlockedIncrement) {
    RETV(++R32(ARG(0)), 1);
}
API(k_InterlockedDecrement) {
    RETV(--R32(ARG(0)), 1);
}
static u32 tls[64];
static int ntls = 1;
API(k_TlsAlloc) {
    RETV(ntls++, 0);
}
API(k_TlsGetValue) {
    lasterr = 0;
    RETV(tls[ARG(0) & 63], 1);
}
API(k_TlsSetValue) {
    tls[ARG(0) & 63] = ARG(1);
    RETV(1, 2);
}
API(k_GetLastError) {
    RETV(lasterr, 0);
}
API(k_SetLastError) {
    lasterr = ARG(0);
    RETV(0, 1);
}
API(k_GetVersion) {
    RETV(0xc0000004u, 0);
}
API(k_GetVersionExA) {
    u32 a = ARG(0);
    R32(a + 4) = 4;
    R32(a + 8) = 0;
    R32(a + 12) = 0x040003b6;
    R32(a + 16) = 1;
    R8(a + 20) = 0;
    RETV(1, 1);
}
API(k_GetProcessVersion) {
    RETV(0x40000, 1);
}
API(k_GetCurrentProcess) {
    RETV(-1, 0);
}
API(k_GetCurrentThread) {
    RETV(-2, 0);
}
API(k_GetCurrentThreadId) {
    RETV(0x1234, 0);
}
static u32 sstr(const char *s) {
    u32 a = g_static(strlen(s) + 1);
    strcpy(S(a), s);
    return a;
}
API(k_GetCommandLineA) {
    static u32 a;
    if (!a)
        a = sstr("\"C:\\MK\\mk.exe\"");
    RETV(a, 0);
}
API(k_GetEnvironmentStrings) {
    static u32 a;
    if (!a) {
        a = g_static(16);
        strcpy(S(a), "A=B");
    }
    RETV(a, 0);
}
API(k_Free1) {
    RETV(1, 1);
}
API(k_GetStartupInfoA) {
    memset(PTR(ARG(0)), 0, 68);
    R32(ARG(0)) = 68;
    R16(ARG(0) + 48) = 1;
    RETV(0, 1);
}
API(k_ExitProcess) {
    h_log("ExitProcess %d\n", ARG(0));
    host_quit(ARG(0));
    return 1;
}
API(k_TerminateProcess) {
    host_quit(ARG(1));
    return 2;
}
API(k_OutputDebugStringA) {
    h_log("[dbg] %s", S(ARG(0)));
    RETV(0, 1);
}
API(k_DebugBreak) {
    cpu_backtrace();
    die("DebugBreak");
    return 0;
}
API(k_RaiseException) {
    cpu_backtrace();
    die("game exception %x", ARG(0));
    return 4;
}
API(k_RtlUnwind) {
    die("RtlUnwind");
    return 4;
}
API(k_UnhandledExceptionFilter) {
    RETV(1, 1);
}
API(k_GetACP) {
    RETV(936, 0);
}
API(k_GetCPInfo) {
    u32 a = ARG(1);
    memset(PTR(a), 0, 20);
    R32(a) = 2;
    R8(a + 4) = '?';
    R8(a + 6) = 0x81;
    R8(a + 7) = 0xfe;
    RETV(1, 2);
}
API(k_MultiByteToWideChar) {
    u8 *s = PTR(ARG(2));
    int n = ARG(3);
    if (n < 0)
        n = strlen((char *)s) + 1;
    int c = 0;
    u32 d = ARG(4), cap = ARG(5);
    for (int i = 0; i < n; i++) {
        u16 w = s[i];
        if (w >= 0x81 && i + 1 < n)
            w = (w << 8) | s[++i];
        if (cap) {
            if (c >= (int)cap)
                RETV(0, 6);
            R16(d + 2 * c) = w;
        }
        c++;
    }
    RETV(c, 6);
}
API(k_WideCharToMultiByte) {
    u32 s = ARG(2);
    int n = ARG(3);
    if (n < 0) {
        n = 0;
        while (R16(s + 2 * n))
            n++;
        n++;
    }
    int c = 0;
    u32 d = ARG(4), cap = ARG(5);
    for (int i = 0; i < n; i++) {
        u16 w = R16(s + 2 * i);
        int k = w > 255 ? 2 : 1;
        if (cap) {
            if (c + k > (int)cap)
                RETV(0, 8);
            if (k == 2)
                R8(d + c) = w >> 8;
            R8(d + c + k - 1) = w;
        }
        c += k;
    }
    RETV(c, 8);
}
static u16 ctype(int c) {
    u16 t = 0;
    if (c >= 'A' && c <= 'Z')
        t |= 1;
    if (c >= 'a' && c <= 'z')
        t |= 2;
    if (c >= '0' && c <= '9')
        t |= 4;
    if (c == ' ' || (c >= 9 && c <= 13))
        t |= 8;
    if ((c > 32 && c < 48) || (c > 57 && c < 65) || (c > 90 && c < 97) || (c > 122 && c < 127))
        t |= 16;
    if (c < 32 || c == 127)
        t |= 32;
    if (c == 32 || c == 9)
        t |= 64;
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))
        t |= 128;
    if (t & 3)
        t |= 256;
    return t;
}
API(k_GetStringTypeA) {
    u8 *s = PTR(ARG(2));
    int n = ARG(3);
    if (n < 0)
        n = strlen((char *)s) + 1;
    for (int i = 0; i < n; i++)
        R16(ARG(4) + 2 * i) = ctype(s[i]);
    RETV(1, 5);
}
API(k_GetStringTypeW) {
    int n = ARG(2);
    for (int i = 0; i < n; i++)
        R16(ARG(3) + 2 * i) = ctype(R16(ARG(1) + 2 * i));
    RETV(1, 4);
}
API(k_LCMapStringA) {
    u8 *s = PTR(ARG(2));
    int n = ARG(3);
    if (n < 0)
        n = strlen((char *)s) + 1;
    if (ARG(5))
        for (int i = 0; i < n; i++) {
            int c = s[i];
            if (c >= 0x81 && i + 1 < n) {
                R8(ARG(4) + i) = c;
                i++;
                R8(ARG(4) + i) = s[i];
                continue;
            }
            if ((ARG(1) & 0x100) && c >= 'A' && c <= 'Z')
                c += 32;
            if ((ARG(1) & 0x200) && c >= 'a' && c <= 'z')
                c -= 32;
            R8(ARG(4) + i) = c;
        }
    RETV(n, 6);
}
API(k_LCMapStringW) {
    int n = ARG(3);
    if (ARG(5))
        for (int i = 0; i < n; i++) {
            int c = R16(ARG(2) + 2 * i);
            if ((ARG(1) & 0x100) && c >= 'A' && c <= 'Z')
                c += 32;
            if ((ARG(1) & 0x200) && c >= 'a' && c <= 'z')
                c -= 32;
            R16(ARG(4) + 2 * i) = c;
        }
    RETV(n, 6);
}
API(k_CompareStringA) {
    char *a = S(ARG(2)), *b = S(ARG(4));
    int na = ARG(3), nb = ARG(5);
    if (na < 0)
        na = strlen(a);
    if (nb < 0)
        nb = strlen(b);
    for (int i = 0;; i++) {
        int x = i < na ? (u8)a[i] : 0, y = i < nb ? (u8)b[i] : 0;
        if (ARG(1) & 1) {
            if (x >= 'A' && x <= 'Z')
                x += 32;
            if (y >= 'A' && y <= 'Z')
                y += 32;
        }
        if (x != y)
            RETV(x < y ? 1 : 3, 6);
        if (!x)
            RETV(2, 6);
    }
}
API(k_lstrlenA) {
    RETV(ARG(0) ? strlen(S(ARG(0))) : 0, 1);
}
API(k_lstrcpyA) {
    u32 d = ARG(0);
    strcpy(S(d), S(ARG(1)));
    RETV(d, 2);
}
API(k_lstrcatA) {
    u32 d = ARG(0);
    strcat(S(d), S(ARG(1)));
    RETV(d, 2);
}
API(k_lstrcpynA) {
    u32 d = ARG(0);
    int n = ARG(2);
    char *s = S(ARG(1));
    int i = 0;
    for (; i < n - 1 && s[i]; i++)
        S(d)[i] = s[i];
    S(d)[i] = 0;
    RETV(d, 3);
}
API(k_lstrcmpA) {
    RETV(strcmp(S(ARG(0)), S(ARG(1))), 2);
}
API(k_lstrcmpiA) {
    RETV(icmp(S(ARG(0)), S(ARG(1))), 2);
}
static char *atoms[64];
static int natom;
API(k_GlobalAddAtomA) {
    for (int i = 0; i < natom; i++)
        if (!strcmp(atoms[i], S(ARG(0))))
            RETV(0xc000 + i, 1);
    if (natom >= 64)
        RETV(0, 1);
    atoms[natom] = strdup(S(ARG(0)));
    RETV(0xc000 + natom++, 1);
}
API(k_GlobalGetAtomNameA) {
    snprintf(S(ARG(1)), ARG(2), "%s", atoms[(ARG(0) - 0xc000) & 63]);
    RETV(1, 3);
}
API(k_MulDiv) {
    s64 v = (s64)(s32)ARG(0) * (s32)ARG(1);
    s32 d = ARG(2);
    RETV(d ? (v + (v >= 0 ? d / 2 : -d / 2)) / d : -1, 3);
}
API(k_timeGetTime) {
    RETV(host_ms(), 0);
}
API(k_timeGetDevCaps) {
    R32(ARG(0)) = 1;
    R32(ARG(0) + 4) = 1000000;
    RETV(0, 2);
}
// ---------- 注册表（全部存成一个小文本文件） ----------
static struct {
    char k[200], v[80];
    u32 type, n;
    u8 d[256];
} reg[128];
static int nreg;
static char rkeys[32][200];
static int nrk = 1;
static void reg_load(void) {
    long n;
    u8 *d = fs_read_save("settings.dat", &n);
    if (!d)
        return;
    nreg = n / sizeof reg[0];
    if (nreg > 128)
        nreg = 128;
    memcpy(reg, d, nreg * sizeof reg[0]);
    free(d);
}
static void reg_save(void) {
    FILE *f = fs_open("settings.dat", "wb");
    if (f) {
        fwrite(reg, sizeof reg[0], nreg, f);
        fclose(f);
    }
}
static int rkey(u32 h, u32 sub) {
    char b[400];
    snprintf(b, sizeof b, "%s\\%s", h >= 0x80000000u ? "" : rkeys[h & 31], sub ? S(sub) : "");
    for (int i = 1; i < nrk; i++)
        if (!icmp(rkeys[i], b))
            return i;
    snprintf(rkeys[nrk & 31], 200, "%s", b);
    return nrk++ & 31;
}
API(k_RegOpenKeyExA) {
    int k = rkey(ARG(0), ARG(1));
    if (log_on)
        h_log("RegOpenKey %s\n", rkeys[k]);
    R32(ARG(4)) = k;
    RETV(0, 5);
}
API(k_RegCreateKeyExA) {
    int k = rkey(ARG(0), ARG(1));
    if (log_on)
        h_log("RegCreateKey %s\n", rkeys[k]);
    R32(ARG(7)) = k;
    if (ARG(8))
        R32(ARG(8)) = 1;
    RETV(0, 9);
}
API(k_RegQueryValueExA) {
    char *k = rkeys[ARG(0) & 31], *v = ARG(1) ? S(ARG(1)) : "";
    for (int i = 0; i < nreg; i++)
        if (!icmp(reg[i].k, k) && !icmp(reg[i].v, v)) {
            if (ARG(3))
                R32(ARG(3)) = reg[i].type;
            if (ARG(5)) {
                u32 c = R32(ARG(5));
                R32(ARG(5)) = reg[i].n;
                if (ARG(4)) {
                    if (c < reg[i].n)
                        RETV(234, 6);
                    memcpy(PTR(ARG(4)), reg[i].d, reg[i].n);
                }
            }
            RETV(0, 6);
        }
    if (log_on)
        h_log("RegQuery missing %s : %s\n", k, v);
    RETV(2, 6);
}
API(k_RegSetValueExA) {
    char *k = rkeys[ARG(0) & 31], *v = ARG(1) ? S(ARG(1)) : "";
    int i;
    for (i = 0; i < nreg; i++)
        if (!icmp(reg[i].k, k) && !icmp(reg[i].v, v))
            break;
    if (i == nreg) {
        if (nreg >= 128)
            RETV(8, 6);
        nreg++;
    }
    snprintf(reg[i].k, 200, "%s", k);
    snprintf(reg[i].v, 80, "%s", v);
    reg[i].type = ARG(3);
    reg[i].n = ARG(5) > 256 ? 256 : ARG(5);
    memcpy(reg[i].d, PTR(ARG(4)), reg[i].n);
    if (log_on)
        h_log("RegSet %s : %s type %d n %d\n", k, v, reg[i].type, reg[i].n);
    reg_save();
    RETV(0, 6);
}
API(k_RegCloseKey) {
    RETV(0, 1);
}
// ---------- 窗口与消息 ----------
typedef struct {
    int used;
    u32 proc, style, ex, parent, id, menu, inst;
    int x, y, w, h, vis;
    char text[128], cls[64];
    struct {
        char n[40];
        u32 v;
    } prop[8];
    u32 lng[8];
} Win;
static Win win[64];
static struct {
    char n[64];
    u32 proc, inst, extra;
    u32 wc[10];
} cls[32];
static int ncls;
#define WH(h) (&win[((h) - 0x2000) & 63])
#define ISW(h) ((h) > 0x2000 && (h) < 0x2040 && WH(h)->used)
typedef struct {
    u32 h, m, w, l, pos;
} Msg;
static Msg mq[256];
static int mqh, mqt;
static u32 hook_cbt, hook_msg, focus, capture, active;
u32 main_wnd;
static u32 msgtime, msgpos;
int quitting;
static int quit_code;
int scr_w = 640, scr_h = 480, mouse_x = 320, mouse_y = 240;
u8 keys[256];
void flush_msgs(void) {
    mqh = mqt;
}
void post_msg(u32 h, u32 m, u32 w, u32 l) {
    // 鼠标消息使用事件发生时的位置，尤其是触控板轻点后延迟送出的松开事件。
    u32 pos = m >= 0x200 && m <= 0x209 ? l : ((u32)mouse_y << 16) | (mouse_x & 0xffff);
    // 同一次轮询中的连续移动只保留最后一个，给随后到达的按键留出空间。
    Msg *prev = &mq[(mqt + 255) & 255];
    if (m == 0x200 && mqh != mqt && prev->m == m && prev->h == h && prev->w == w) {
        prev->l = prev->pos = pos;
        return;
    }
    int n = (mqt + 1) & 255;
    if (n == mqh)
        return;
    mq[mqt] = (Msg){ h, m, w, l, pos };
    mqt = n;
}
u32 send_msg(u32 h, u32 m, u32 w, u32 l) {
    if (!ISW(h) || !WH(h)->proc)
        return 0;
    u32 a[4] = { h, m, w, l };
    return cpu_call(WH(h)->proc, 4, a);
}
API(k_RegisterClassA) {
    u32 a = ARG(0);
    int i;
    u32 nm = R32(a + 36);
    for (i = 0; i < ncls; i++)
        if (nm > 0xffff && !strcmp(cls[i].n, S(nm)))
            break;
    if (i >= 32)
        i = 31;
    else if (i == ncls)
        ncls++;  // 同名的类重复登记时沿用原位置
    snprintf(cls[i].n, 64, "%s", nm > 0xffff ? S(nm) : "#");
    cls[i].proc = R32(a + 4);
    for (int k = 0; k < 10; k++)
        cls[i].wc[k] = R32(a + 4 * k);
    RETV(0xc100 + i, 1);
}
API(k_UnregisterClassA) {
    RETV(1, 2);
}
static int fcls(u32 n) {
    if (n >= 0xc100 && n < 0xc120)
        return n - 0xc100;
    if (n < 0x10000)
        return -1;
    for (int i = ncls - 1; i >= 0; i--)
        if (!icmp(cls[i].n, S(n)))
            return i;
    return -1;
}
API(k_GetClassInfoA) {
    int i = fcls(ARG(1));
    if (i < 0)
        RETV(0, 3);
    for (int k = 0; k < 10; k++)
        R32(ARG(2) + 4 * k) = cls[i].wc[k];
    RETV(1, 3);
}
API(k_CreateWindowExA) {
    u32 a[12];
    for (int i = 0; i < 12; i++)
        a[i] = ARG(i);
    int c = fcls(a[1]), i;
    for (i = 1; i < 64; i++)
        if (!win[i].used)
            break;
    Win *w = &win[i];
    memset(w, 0, sizeof *w);
    w->used = 1;
    u32 h = 0x2000 + i;
    w->ex = a[0];
    if (a[2])
        snprintf(w->text, 128, "%s", S(a[2]));
    w->style = a[3];
    w->x = (s32)a[4] == (s32)0x80000000 ? 0 : a[4];
    w->y = (s32)a[5] == (s32)0x80000000 ? 0 : a[5];
    w->w = (s32)a[6] == (s32)0x80000000 ? 640 : a[6];
    w->h = (s32)a[7] == (s32)0x80000000 ? 480 : a[7];
    w->parent = a[8];
    w->menu = a[9];
    w->inst = a[10];
    w->proc = c >= 0 ? cls[c].proc : 0;
    if (c >= 0)
        snprintf(w->cls, 64, "%s", cls[c].n);
    h_log("CreateWindow %x class %s '%s' %dx%d style %x parent %x\n", h, w->cls, w->text, w->w, w->h, w->style, w->parent);
    if (!main_wnd && w->w > 100)
        main_wnd = h;
    u32 sp = R[ESP];
    R[ESP] -= 64;
    u32 cs = R[ESP];
    R32(cs) = a[11];
    R32(cs + 4) = a[10];
    R32(cs + 8) = a[9];
    R32(cs + 12) = a[8];
    R32(cs + 16) = w->h;
    R32(cs + 20) = w->w;
    R32(cs + 24) = w->y;
    R32(cs + 28) = w->x;
    R32(cs + 32) = a[3];
    R32(cs + 36) = a[2];
    R32(cs + 40) = a[1];
    R32(cs + 44) = a[0];
    R32(cs + 48) = cs;
    R32(cs + 52) = 0;
    if (hook_cbt) {
        u32 q[3] = { 3, h, cs + 48 };
        cpu_call(hook_cbt, 3, q);
    }
    if (!send_msg(h, 0x81, 0, cs))
        h_log("NCCREATE refused\n");
    if ((s32)send_msg(h, 1, 0, cs) == -1) {
        h_log("WM_CREATE failed\n");
        w->used = 0;
        h = 0;
    }
    R[ESP] = sp;
    if (h) {
        send_msg(h, 5, 0, w->w | (w->h << 16));
        send_msg(h, 3, 0, 0);
    }
    if (h && (w->style & 0x10000000)) {
        w->vis = 1;
        send_msg(h, 0x18, 1, 0);
    }
    RETV(h, 12);
}
API(k_DestroyWindow) {
    u32 h = ARG(0);
    if (ISW(h)) {
        h_log("DestroyWindow %x\n", h);
        send_msg(h, 2, 0, 0);
        send_msg(h, 0x82, 0, 0);
        WH(h)->used = 0;
    }
    RETV(1, 1);
}
static void activate(u32 h) {
    active = focus = h;
    send_msg(h, 0x1c, 1, 0);
    send_msg(h, 6, 1, 0);
    send_msg(h, 7, 0, 0);
}
API(k_ShowWindow) {
    u32 h = ARG(0);
    if (ISW(h)) {
        int o = WH(h)->vis;
        WH(h)->vis = ARG(1) != 0;
        if (!o && ARG(1)) {
            send_msg(h, 0x18, 1, 0);
            if (!WH(h)->parent)
                activate(h);
            post_msg(h, 0xf, 0, 0);
        }
        RETV(o, 2);
    }
    RETV(0, 2);
}
API(k_UpdateWindow) {
    send_msg(ARG(0), 0xf, 0, 0);
    RETV(1, 1);
}
API(k_DefWindowProcA) {
    u32 h = ARG(0), m = ARG(1);
    if (m == 0x81)
        RETV(1, 4);
    if (m == 0x10) {
        u32 a[1] = { h };
        R[ESP] -= 0;
        send_msg(h, 2, 0, 0);
        if (h == main_wnd) {
            post_msg(0, 0x12, 0, 0);
        }
        RETV(0, 4);
    }
    if (m == 0x112 && (ARG(2) & 0xfff0) == 0xf060) {
        RETV(send_msg(h, 0x10, 0, 0), 4);
    }
    if (m == 0xd) {
        if (ISW(h)) {
            snprintf(S(ARG(3)), ARG(2), "%s", WH(h)->text);
            RETV(strlen(WH(h)->text), 4);
        }
    }
    RETV(0, 4);
}
API(k_CallWindowProcA) {
    u32 a[4] = { ARG(1), ARG(2), ARG(3), ARG(4) };
    u32 f = ARG(0);
    RETV(f ? cpu_call(f, 4, a) : 0, 5);
}
API(k_SendMessageA) {
    u32 h = ARG(0), m = ARG(1), w = ARG(2), l = ARG(3);
    RETV(send_msg(h, m, w, l), 4);
}
API(k_PostMessageA) {
    post_msg(ARG(0), ARG(1), ARG(2), ARG(3));
    RETV(1, 4);
}
API(k_PostQuitMessage) {
    h_log("PostQuitMessage\n");
    post_msg(0, 0x12, ARG(0), 0);
    RETV(0, 1);
}
static void putmsg(u32 p, Msg *q) {
    R32(p) = q->h;
    R32(p + 4) = q->m;
    R32(p + 8) = q->w;
    R32(p + 12) = q->l;
    R32(p + 16) = host_ms();
    msgpos = q->pos;
    R32(p + 20) = (s16)msgpos;
    R32(p + 24) = (s16)(msgpos >> 16);
    msgtime = R32(p + 16);
}
API(k_PeekMessageA) {
    u32 lo = ARG(2), hi = ARG(3);
    int rm = ARG(4) & 1;
    host_poll(mqh == mqt);
    for (int i = mqh; i != mqt; i = (i + 1) & 255)
        if ((!lo && !hi) || (mq[i].m >= lo && mq[i].m <= hi)) {
            putmsg(ARG(0), &mq[i]);
            if (rm) {
                for (int j = i; j != mqh; j = (j - 1) & 255)
                    mq[j] = mq[(j - 1) & 255];
                mqh = (mqh + 1) & 255;
            }
            RETV(1, 5);
        }
    RETV(0, 5);
}
API(k_GetMessageA) {
    while (mqh == mqt)
        host_poll(1);
    Msg q = mq[mqh];
    mqh = (mqh + 1) & 255;
    putmsg(ARG(0), &q);
    if (q.m == 0x12) {
        h_log("WM_QUIT\n");
        RETV(0, 4);
    }
    if (hook_msg) {
    }
    RETV(1, 4);
}
API(k_TranslateMessage) {
    u32 p = ARG(0);
    if (R32(p + 4) == 0x100) {
        u32 k = R32(p + 8);
        int sh = keys[0x10] & 0x80, c = 0;
        if (k >= 'A' && k <= 'Z')
            c = sh ? k : k + 32;
        else if (k >= '0' && k <= '9')
            c = sh ? ")!@#$%^&*("[k - '0'] : k;
        else if (k == 32 || k == 13 || k == 8 || k == 27 || k == 9)
            c = k;
        else if (k >= 0x60 && k <= 0x69)
            c = k - 0x30;
        else if (k == 0xbd)
            c = sh ? '_' : '-';
        else if (k == 0xbe || k == 0x6e)
            c = '.';
        if (c)
            post_msg(R32(p), 0x102, c, R32(p + 12));
    }
    RETV(1, 1);
}
API(k_DispatchMessageA) {
    u32 p = ARG(0);
    RETV(send_msg(R32(p), R32(p + 4), R32(p + 8), R32(p + 12)), 1);
}
API(k_SetWindowsHookExA) {
    h_log("SetWindowsHookEx %d %x\n", ARG(0), ARG(1));
    if (ARG(0) == 5)
        hook_cbt = ARG(1);
    else if (ARG(0) == -1u || ARG(0) == 3)
        hook_msg = ARG(1);
    RETV(0x6000 + (ARG(0) & 15), 4);
}
API(k_UnhookWindowsHookEx) {
    if (ARG(0) == 0x6005)
        hook_cbt = 0;
    RETV(1, 1);
}
API(k_CallNextHookEx) {
    RETV(0, 4);
}
API(k_GetWindowLongA) {
    u32 h = ARG(0);
    s32 i = ARG(1);
    if (!ISW(h))
        RETV(0, 2);
    Win *w = WH(h);
    RETV(i == -4            ? w->proc
         : i == -16         ? w->style
         : i == -20         ? w->ex
         : i == -12         ? w->id
         : i == -6          ? w->inst
         : i == -8          ? w->parent
         : i >= 0 && i < 32 ? w->lng[i / 4]
                            : 0,
         2);
}
API(k_SetWindowLongA) {
    u32 h = ARG(0);
    s32 i = ARG(1);
    u32 v = ARG(2), o = 0;
    if (!ISW(h))
        RETV(0, 3);
    Win *w = WH(h);
    u32 *p = i == -4            ? &w->proc
             : i == -16         ? &w->style
             : i == -20         ? &w->ex
             : i == -12         ? &w->id
             : i >= 0 && i < 32 ? &w->lng[i / 4]
                                : NULL;
    if (p) {
        o = *p;
        *p = v;
    }
    RETV(o, 3);
}
API(k_SetPropA) {
    Win *w = WH(ARG(0));
    char b[40];
    u32 n = ARG(1);
    if (n < 0x10000)
        snprintf(b, 40, "#%x", n);
    else
        snprintf(b, 40, "%s", S(n));
    for (int i = 0; i < 8; i++)
        if (!w->prop[i].n[0] || !strcmp(w->prop[i].n, b)) {
            strcpy(w->prop[i].n, b);
            w->prop[i].v = ARG(2);
            break;
        }
    RETV(1, 3);
}
API(k_GetPropA) {
    Win *w = WH(ARG(0));
    char b[40];
    u32 n = ARG(1);
    if (n < 0x10000)
        snprintf(b, 40, "#%x", n);
    else
        snprintf(b, 40, "%s", S(n));
    for (int i = 0; i < 8; i++)
        if (!strcmp(w->prop[i].n, b))
            RETV(w->prop[i].v, 2);
    RETV(0, 2);
}
API(k_RemovePropA) {
    Win *w = WH(ARG(0));
    char b[40];
    u32 n = ARG(1);
    if (n < 0x10000)
        snprintf(b, 40, "#%x", n);
    else
        snprintf(b, 40, "%s", S(n));
    for (int i = 0; i < 8; i++)
        if (!strcmp(w->prop[i].n, b)) {
            u32 v = w->prop[i].v;
            w->prop[i].n[0] = 0;
            RETV(v, 2);
        }
    RETV(0, 2);
}
static void rect(u32 p, int x, int y, int r, int b) {
    R32(p) = x;
    R32(p + 4) = y;
    R32(p + 8) = r;
    R32(p + 12) = b;
}
API(k_GetClientRect) {
    u32 h = ARG(0);
    if (ISW(h))
        rect(ARG(1), 0, 0, WH(h)->w, WH(h)->h);
    else
        rect(ARG(1), 0, 0, scr_w, scr_h);
    RETV(1, 2);
}
API(k_GetWindowRect) {
    u32 h = ARG(0);
    if (ISW(h))
        rect(ARG(1), WH(h)->x, WH(h)->y, WH(h)->x + WH(h)->w, WH(h)->y + WH(h)->h);
    else
        rect(ARG(1), 0, 0, scr_w, scr_h);
    RETV(1, 2);
}
API(k_SetWindowPos) {
    u32 h = ARG(0), f = ARG(6);
    if (ISW(h)) {
        Win *w = WH(h);
        if (!(f & 2)) {
            w->x = ARG(2);
            w->y = ARG(3);
        }
        if (!(f & 1)) {
            w->w = ARG(4);
            w->h = ARG(5);
            u32 l = w->w | (w->h << 16);
            send_msg(h, 5, 0, l);
        }
        if ((f & 0x40) && !WH(h)->vis) {
            WH(h)->vis = 1;
            send_msg(h, 0x18, 1, 0);
            if (!WH(h)->parent)
                activate(h);
        }
    }
    RETV(1, 7);
}
API(k_MoveWindow) {
    u32 h = ARG(0);
    if (ISW(h)) {
        Win *w = WH(h);
        w->x = ARG(1);
        w->y = ARG(2);
        w->w = ARG(3);
        w->h = ARG(4);
        send_msg(h, 5, 0, w->w | (w->h << 16));
    }
    RETV(1, 6);
}
API(k_C2S) {
    RETV(1, 2);
}
API(k_GetCursorPos) {
    R32(ARG(0)) = mouse_x;
    R32(ARG(0) + 4) = mouse_y;
    RETV(1, 1);
}
API(k_WindowFromPoint) {
    RETV(main_wnd, 2);
}
int metric_canon(u32 ra);
extern int in_battle;
API(k_GetSystemMetrics) {
    u32 i = ARG(0);
    int v;
    if (in_battle && i == 0 && metric_canon(R32(R[ESP])))
        RETV(800, 1);
    switch (i) {
    case 0:
    case 16:
        v = scr_w;
        break;
    case 1:
    case 17:
        v = scr_h;
        break;
    case 5:
    case 6:
        v = 1;
        break;
    case 4:
        v = 19;
        break;
    case 15:
        v = 19;
        break;
    case 19:
        v = 1;
        break;
    case 42:
        v = 1;
        break;
    case 43:
        v = 2;
        break;
    case 13:
    case 14:
    case 11:
    case 12:
        v = 32;
        break;
    case 2:
    case 3:
    case 20:
    case 21:
        v = 16;
        break;
    default:
        v = 0;
    }
    RETV(v, 1);
}
API(k_GetKeyState) {
    u32 k = ARG(0) & 255;
    RETV((s32)(s16)(((keys[k] & 0x80) << 8) | (keys[k] & 1)), 1);
}
API(k_GetAsyncKeyState) {
    u32 k = ARG(0) & 255;
    host_poll(0);
    RETV((keys[k] & 0x80) ? 0xffff8001 : 0, 1);
}
API(k_GetKeyboardState) {
    memcpy(PTR(ARG(0)), keys, 256);
    RETV(1, 1);
}
API(k_GetFocus) {
    RETV(focus, 0);
}
API(k_SetFocus) {
    u32 o = focus;
    focus = ARG(0);
    RETV(o, 1);
}
API(k_GetActiveWindow) {
    RETV(active, 0);
}
API(k_SetActiveWindow) {
    active = ARG(0);
    RETV(active, 1);
}
API(k_GetForegroundWindow) {
    RETV(active, 0);
}
API(k_One1) {
    RETV(1, 1);
}
API(k_GetCapture) {
    RETV(capture, 0);
}
API(k_SetCapture) {
    u32 o = capture;
    capture = ARG(0);
    RETV(o, 1);
}
API(k_ReleaseCapture) {
    capture = 0;
    RETV(1, 0);
}
API(k_IsWindow) {
    RETV(ISW(ARG(0)), 1);
}
API(k_IsWindowVisible) {
    RETV(ISW(ARG(0)) && WH(ARG(0))->vis, 1);
}
API(k_GetParent) {
    RETV(ISW(ARG(0)) ? WH(ARG(0))->parent : 0, 1);
}
API(k_GetDesktopWindow) {
    RETV(0x2fff, 0);
}
API(k_GetMessagePos) {
    RETV(msgpos, 0);
}
API(k_GetMessageTime) {
    RETV(msgtime, 0);
}
API(k_GetLastActivePopup) {
    RETV(ARG(0), 1);
}
API(k_GetWindowTextA) {
    u32 h = ARG(0);
    if (ISW(h)) {
        snprintf(S(ARG(1)), ARG(2), "%s", WH(h)->text);
        RETV(strlen(WH(h)->text), 3);
    }
    RETV(0, 3);
}
API(k_SetWindowTextA) {
    u32 h = ARG(0);
    if (ISW(h) && ARG(1))
        snprintf(WH(h)->text, 128, "%s", S(ARG(1)));
    RETV(1, 2);
}
API(k_GetClassNameA) {
    u32 h = ARG(0);
    snprintf(S(ARG(1)), ARG(2), "%s", ISW(h) ? WH(h)->cls : "");
    RETV(strlen(S(ARG(1))), 3);
}
API(k_GetDlgCtrlID) {
    RETV(ISW(ARG(0)) ? WH(ARG(0))->menu : 0, 1);
}
API(k_LoadCI) {
    RETV(0x7001, 2);
}
API(k_SetCursor) {
    RETV(0x7001, 1);
}
API(k_BeginPaint) {
    u32 p = ARG(1);
    memset(PTR(p), 0, 64);
    R32(p) = 0x7100;
    rect(p + 8, 0, 0, scr_w, scr_h);
    RETV(0x7100, 2);
}
API(k_GetDC) {
    RETV(0x7100, 1);
}
API(k_MessageBoxA) {
    h_log("MESSAGEBOX: %s | %s\n", S(ARG(1)), S(ARG(2)));
    cpu_backtrace();
    host_message(game_message(S(ARG(1))));
    RETV(1, 4);
}
API(k_RegisterWindowMessageA) {
    static u32 n = 0xc001;
    RETV(n++, 1);
}
API(k_LoadStringA) {
    u32 id = ARG(1);
    u32 h = find_res(ARG(0), 6, (id >> 4) + 1);
    if (!h) {
        if (ARG(3))
            R8(ARG(2)) = 0;
        RETV(0, 4);
    }
    u32 p = res_data(ARG(0), h);
    for (int i = 0; i < (int)(id & 15); i++)
        p += 2 + 2 * R16(p);
    int n = R16(p), c = ARG(3) - 1;
    if (n > c)
        n = c;
    for (int i = 0; i < n; i++)
        R8(ARG(2) + i) = R16(p + 2 + 2 * i);
    R8(ARG(2) + n) = 0;
    RETV(n, 4);
}
API(k_EqualRect) {
    RETV(!memcmp(PTR(ARG(0)), PTR(ARG(1)), 16), 2);
}
API(k_CopyRect) {
    memmove(PTR(ARG(0)), PTR(ARG(1)), 16);
    RETV(1, 2);
}
API(k_SetRectEmpty) {
    memset(PTR(ARG(0)), 0, 16);
    RETV(1, 1);
}
API(k_PtInRect) {
    u32 r = ARG(0);
    s32 x = ARG(1), y = ARG(2);
    RETV(x >= RS(r) && x < RS(r + 8) && y >= RS(r + 4) && y < RS(r + 12), 3);
}
API(k_CharUpperA) {
    u32 a = ARG(0);
    if (a > 0xffff) {
        for (char *p = S(a); *p; p++)
            if (*p >= 'a' && *p <= 'z')
                *p -= 32;
    } else if (a >= 'a' && a <= 'z')
        a -= 32;
    RETV(a, 1);
}
static int fmt_(char *o, const char *f, u32 av) {
    char *s = o;
    for (; *f; f++) {
        if (*f != '%') {
            *o++ = *f;
            continue;
        }
        char sp[16];
        int n = 0;
        sp[n++] = *f++;
        while (*f && strchr("-+ #0123456789.", *f))
            sp[n++] = *f++;
        while (*f == 'l' || *f == 'h')
            f++;
        sp[n++] = *f;
        sp[n] = 0;
        if (*f == '%') {
            *o++ = '%';
            continue;
        }
        u32 v = R32(av);
        av += 4;
        if (*f == 's')
            o += sprintf(o, sp, S(v));
        else
            o += sprintf(o, sp, v);
    }
    *o = 0;
    return o - s;
}
API(k_wsprintfA) {
    RETV(fmt_(S(ARG(0)), S(ARG(1)), R[ESP] + 12), 0);
}
API(k_SystemParametersInfoA) {
    if (ARG(0) == 48 && ARG(2))
        rect(ARG(2), 0, 0, scr_w, scr_h);
    RETV(1, 4);
}
API(k_AdjustWindowRectEx) {
    RETV(1, 4);
}
API(k_GetSysColor) {
    RETV(0xc0c0c0, 1);
}
API(k_GetWindow) {
    RETV(0, 2);
}
API(k_FindWindowA) {
    RETV(0, 2);
}
// ---------- GDI ----------
typedef struct {
    int type;
    u32 bits;
    int w, h, bpp, pitch;
    u32 pal[256];
} GObj;
static GObj go[64];
static int ngo = 1;
static u32 dcsel[16];
static int ndc = 1;
API(k_GetDeviceCaps) {
    int v;
    switch (ARG(1)) {
    case 12:
        v = 16;
        break;
    case 14:
        v = 1;
        break;
    case 8:
        v = scr_w;
        break;
    case 10:
        v = scr_h;
        break;
    case 104:
        v = 256;
        break;
    case 106:
        v = 20;
        break;
    case 38:
        v = 0x100;
        break;
    case 88:
    case 90:
        v = 96;
        break;
    default:
        v = 0;
    }
    RETV(v, 2);
}
API(k_GetStockObject) {
    RETV(0x7300 + ARG(0), 1);
}
static u32 gpal[16][256];
static int ngp;
API(k_CreatePalette) {
    int i = ngp++ & 15;
    u32 p = ARG(0);
    int n = R16(p + 2);
    memset(gpal[i], 0, 1024);
    memcpy(gpal[i], PTR(p + 4), 4 * (n > 256 ? 256 : n));
    RETV(0x7400 + i, 1);
}
API(k_GetPaletteEntries) {
    u32 h = ARG(0), s = ARG(1), n = ARG(2), p = ARG(3);
    if (h < 0x7400 || h > 0x740f)
        RETV(0, 4);
    for (u32 i = 0; i < n && s + i < 256; i++)
        R32(p + 4 * i) = gpal[h & 15][s + i];
    RETV(n, 4);
}
API(k_SetPaletteEntries) {
    u32 h = ARG(0), s = ARG(1), n = ARG(2), p = ARG(3);
    if (h < 0x7400 || h > 0x740f)
        RETV(0, 4);
    for (u32 i = 0; i < n && s + i < 256; i++)
        gpal[h & 15][s + i] = R32(p + 4 * i);
    RETV(n, 4);
}
API(k_CreateCompatibleDC) {
    RETV(0x7200 + (ndc++ & 15), 1);
}
API(k_SelectObject) {
    u32 d = ARG(0) & 15, o = dcsel[d];
    dcsel[d] = ARG(1);
    RETV(o ? o : 0x7301, 2);
}
API(k_CreateDIBSection) {
    u32 b = ARG(1);
    int w = R32(b + 4), h = RS(b + 8), bpp = R16(b + 14);
    if (h < 0)
        h = -h;
    int p = ((w * bpp + 31) / 32) * 4;
    int i = ngo++ & 63;
    if (!i)
        i = ngo++ & 63;
    go[i] = (GObj){ 1, g_alloc(p * h + 16), w, h, bpp, p };
    memset(PTR(go[i].bits), 0, p * h);
    if (ARG(3))
        R32(ARG(3)) = go[i].bits;
    h_log("CreateDIBSection %dx%d %d bpp -> %x\n", w, h, bpp, go[i].bits);
    RETV(0x7500 + i, 6);
}
API(k_GetObjectA) {
    u32 h = ARG(0);
    if (h >= 0x7500 && h < 0x7540) {
        GObj *g = &go[h - 0x7500];
        u32 p = ARG(2);
        memset(PTR(p), 0, ARG(1));
        R32(p + 4) = g->w;
        R32(p + 8) = g->h;
        R32(p + 12) = g->pitch;
        R16(p + 16) = 1;
        R16(p + 18) = g->bpp;
        R32(p + 20) = g->bits;
        RETV(24, 3);
    }
    RETV(0, 3);
}
API(k_DeleteObject) {
    u32 h = ARG(0);
    if (h >= 0x7500 && h < 0x7540 && go[h - 0x7500].type) {
        g_free(go[h - 0x7500].bits);
        go[h - 0x7500].type = 0;
    }
    RETV(1, 1);
}
API(k_BitBlt) {
    static int c;
    if (c++ < 5)
        h_log("BitBlt %d,%d %dx%d rop %x\n", ARG(1), ARG(2), ARG(3), ARG(4), ARG(8));
    RETV(1, 9);
}
API(k_Pal4) {
    u32 p = ARG(3);
    if (p)
        for (u32 i = 0; i < ARG(2); i++)
            R32(p + 4 * i) = 0;
    RETV(ARG(2), 4);
}
API(k_GetClipBox) {
    rect(ARG(1), 0, 0, scr_w, scr_h);
    RETV(2, 2);
}
API(k_TextOutA) {
    h_log("TextOut %d,%d '%.*s'\n", ARG(1), ARG(2), (int)ARG(4), S(ARG(3)));
    RETV(1, 5);
}
// ---------- 混音器：音乐（CD）与音效（波形）两条线，供选项里的音量滑杆使用 ----------
int mix_vol[2] = { 65535, 65535 }, mix_mute[2];
API(k_mixerOpen) {
    if (ARG(0))
        R32(ARG(0)) = 0x9001;
    RETV(0, 5);
}
API(k_mixerGetDevCapsA) {
    u32 p = ARG(1);
    memset(PTR(p), 0, ARG(2) < 48 ? ARG(2) : 48);
    R32(p + 44) = 1;
    RETV(0, 3);
}
API(k_mixerGetLineInfoA) {
    u32 p = ARG(1), f = ARG(2) & 15;
    u32 id;
    if (f == 0)
        id = 4;
    else if (f == 1)
        id = R32(p + 8) == 0 ? 8 : R32(p + 8) == 1 ? 5 : 0;
    else if (f == 2)
        id = R32(p + 12);
    else if (f == 3) {
        id = R32(p + 24) & 0xff;
        if (id != 4 && id != 5 && id != 8)
            id = 0;
    } else
        id = 4;
    if (!id)
        RETV(1024, 3);
    u32 ds = R32(p + 4), sc = id == 8 ? 0 : 1;
    memset(PTR(p + 4), 0, 164);
    R32(p + 4) = 0;
    R32(p + 8) = id == 4 ? ~0u : sc;
    R32(p + 12) = id;
    R32(p + 16) = 1 | (id == 4 ? 0 : 0x80000000u);
    R32(p + 24) = id == 4 ? 4 : 0x1000 + id;
    R32(p + 28) = 2;
    R32(p + 32) = id == 4 ? 2 : 0;
    R32(p + 36) = 2;
    snprintf(S(p + 40), 16, "%s", id == 5 ? "CD" : id == 8 ? "Wave" : "Volume");
    snprintf(S(p + 56), 64, "%s", id == 5 ? "CD Audio" : id == 8 ? "Wave Output" : "Volume Control");
    RETV(0, 3);
}
API(k_mixerGetLineControlsA) {
    u32 p = ARG(1), f = ARG(2) & 15, line = R32(p + 4), c = R32(p + 20), ty = R32(p + 8);
    int k = 0;
    for (int i = 0; i < 2 && k < (int)R32(p + 12); i++) {
        u32 t = i ? 0x20010002 : 0x50030001, id = line * 16 + i + 1;
        if (f == 2 && t != ty)
            continue;
        if (f == 1 && id != ty)
            continue;
        u32 q = c + k * R32(p + 16);
        memset(PTR(q), 0, 148);
        R32(q) = 148;
        R32(q + 4) = id;
        R32(q + 8) = t;
        R32(q + 12) = 1;
        snprintf(S(q + 20), 16, i ? "Mute" : "Volume");
        snprintf(S(q + 36), 64, i ? "Mute" : "Volume");
        R32(q + 100) = 0;
        R32(q + 104) = i ? 1 : 65535;
        R32(q + 124) = i ? 0 : 192;
        k++;
    }
    RETV(k ? 0 : 1025, 3);
}
API(k_mixerGetControlDetailsA) {
    u32 p = ARG(1), id = R32(p + 4), d = R32(p + 20);
    int l = (id >> 4) == 5 ? 0 : 1;
    for (u32 i = 0; i < R32(p + 8) || i == 0; i++)
        R32(d + i * R32(p + 16)) = (id & 15) == 2 ? mix_mute[l] : mix_vol[l];
    RETV(0, 3);
}
API(k_mixerSetControlDetails) {
    u32 p = ARG(1), id = R32(p + 4), d = R32(p + 20), v = R32(d);
    int l = (id >> 4) == 5 ? 0 : 1;
    if ((id >> 4) == 4)
        RETV(0, 3);
    if ((id & 15) == 2)
        mix_mute[l] = v;
    else
        mix_vol[l] = v;
    if (log_on)
        h_log("mixer %s %d\n", l ? "sfx" : "cd", v);
    RETV(0, 3);
}
// ---------- 缺省：返回 0 并记录 ----------
static const char *stubname[512];
static u8 stubargs[512];
static int nstub;
static int stub_id;
#define STUBN(k)                                                                                                                 \
    static int stub##k(void) {                                                                                                   \
        R[EAX] = 0;                                                                                                              \
        return k;                                                                                                                \
    }
STUBN(0)
STUBN(1) STUBN(2) STUBN(3) STUBN(4) STUBN(5) STUBN(6) STUBN(7) STUBN(8) STUBN(9) STUBN(10) STUBN(12) static int t1_0(void) {
    RETV(1, 0);
}
static int t1_2(void) {
    RETV(1, 2);
}
static int t1_3(void) {
    RETV(1, 3);
}
static int t1_4(void) {
    RETV(1, 4);
}
static int t1_5(void) {
    RETV(1, 5);
}
typedef struct {
    const char *n;
    HostFn f;
} Api;
#define K(x)                                                                                                                     \
    { #x, k_##x }
static Api api[] = { K(LoadLibraryA),
                     K(GetModuleHandleA),
                     K(GetModuleFileNameA),
                     K(FindResourceA),
                     K(LoadResource),
                     K(LockResource),
                     K(FreeLibrary),
                     K(GetProcAddress),
                     K(CreateFileA),
                     K(CloseHandle),
                     K(ReadFile),
                     K(WriteFile),
                     K(SetFilePointer),
                     K(SetEndOfFile),
                     K(FlushFileBuffers),
                     K(GetFileType),
                     K(GetStdHandle),
                     K(DeleteFileA),
                     K(GetFullPathNameA),
                     K(FindFirstFileA),
                     K(FindNextFileA),
                     K(FindClose),
                     K(GetDriveTypeA),
                     K(GetVolumeInformationA),
                     K(FileTimeToLocalFileTime),
                     K(FileTimeToSystemTime),
                     K(GetSystemTime),
                     K(GetLocalTime),
                     K(GetTimeZoneInformation),
                     K(WritePrivateProfileStringA),
                     K(HeapCreate),
                     K(HeapDestroy),
                     K(HeapAlloc),
                     K(HeapFree),
                     K(HeapReAlloc),
                     K(HeapValidate),
                     K(VirtualAlloc),
                     K(VirtualFree),
                     K(GlobalAlloc),
                     K(LocalAlloc),
                     K(GlobalFree),
                     { "LocalFree", k_GlobalFree },
                     { "LocalReAlloc", k_GlobalReAlloc },
                     K(GlobalLock),
                     K(GlobalUnlock),
                     K(GlobalHandle),
                     K(GlobalFlags),
                     K(GlobalReAlloc),
                     { "EnterCriticalSection", k_CS },
                     { "LeaveCriticalSection", k_CS },
                     { "InitializeCriticalSection", k_CS },
                     { "DeleteCriticalSection", k_CS },
                     K(InterlockedIncrement),
                     K(InterlockedDecrement),
                     K(TlsAlloc),
                     K(TlsGetValue),
                     K(TlsSetValue),
                     K(GetLastError),
                     K(SetLastError),
                     K(GetVersion),
                     K(GetVersionExA),
                     K(GetProcessVersion),
                     K(GetCurrentProcess),
                     K(GetCurrentThread),
                     K(GetCurrentThreadId),
                     K(GetCommandLineA),
                     K(GetEnvironmentStrings),
                     { "FreeEnvironmentStringsA", k_Free1 },
                     { "FreeEnvironmentStringsW", k_Free1 },
                     { "GetEnvironmentStringsW", stub0 },
                     K(GetStartupInfoA),
                     K(ExitProcess),
                     K(TerminateProcess),
                     K(OutputDebugStringA),
                     K(DebugBreak),
                     K(RaiseException),
                     K(RtlUnwind),
                     K(UnhandledExceptionFilter),
                     { "SetUnhandledExceptionFilter", stub1 },
                     K(GetACP),
                     { "GetOEMCP", k_GetACP },
                     K(GetCPInfo),
                     K(MultiByteToWideChar),
                     K(WideCharToMultiByte),
                     K(GetStringTypeA),
                     K(GetStringTypeW),
                     K(LCMapStringA),
                     K(LCMapStringW),
                     K(CompareStringA),
                     { "CompareStringW", stub6 },
                     K(lstrlenA),
                     K(lstrcpyA),
                     K(lstrcatA),
                     K(lstrcpynA),
                     K(lstrcmpA),
                     K(lstrcmpiA),
                     K(GlobalAddAtomA),
                     K(GlobalGetAtomNameA),
                     { "GlobalDeleteAtom", stub1 },
                     K(MulDiv),
                     { "SetErrorMode", stub1 },
                     { "SetHandleCount", k_One1 },
                     { "SetStdHandle", stub2 },
                     { "SetEnvironmentVariableA", t1_2 },
                     { "IsBadCodePtr", stub1 },
                     { "IsBadReadPtr", stub2 },
                     { "IsBadWritePtr", stub2 },
                     { "GetLocaleInfoA", stub4 },
                     { "GetLocaleInfoW", stub4 },
                     K(timeGetTime),
                     K(timeGetDevCaps),
                     { "timeKillEvent", stub1 },
                     K(mixerOpen),
                     { "mixerClose", stub1 },
                     K(mixerGetLineInfoA),
                     K(mixerGetDevCapsA),
                     K(mixerGetLineControlsA),
                     K(mixerGetControlDetailsA),
                     K(mixerSetControlDetails),
                     K(RegOpenKeyExA),
                     K(RegCreateKeyExA),
                     K(RegQueryValueExA),
                     K(RegSetValueExA),
                     K(RegCloseKey),
                     { "DragQueryFileA", stub4 },
                     { "DragFinish", stub1 },
                     { "ClosePrinter", stub1 },
                     { "DocumentPropertiesA", stub6 },
                     { "OpenPrinterA", stub3 },
                     { "ImageList_Destroy", stub1 },
                     { "GetFileTitleA", stub3 },
                     K(RegisterClassA),
                     K(UnregisterClassA),
                     K(GetClassInfoA),
                     K(CreateWindowExA),
                     K(DestroyWindow),
                     K(ShowWindow),
                     K(UpdateWindow),
                     K(DefWindowProcA),
                     K(CallWindowProcA),
                     K(SendMessageA),
                     K(PostMessageA),
                     K(PostQuitMessage),
                     K(PeekMessageA),
                     K(GetMessageA),
                     K(TranslateMessage),
                     K(DispatchMessageA),
                     K(SetWindowsHookExA),
                     K(UnhookWindowsHookEx),
                     K(CallNextHookEx),
                     K(GetWindowLongA),
                     K(SetWindowLongA),
                     K(SetPropA),
                     K(GetPropA),
                     K(RemovePropA),
                     K(GetClientRect),
                     K(GetWindowRect),
                     K(SetWindowPos),
                     K(MoveWindow),
                     { "ClientToScreen", k_C2S },
                     { "ScreenToClient", k_C2S },
                     K(GetCursorPos),
                     K(WindowFromPoint),
                     K(GetSystemMetrics),
                     K(GetKeyState),
                     K(GetAsyncKeyState),
                     K(GetKeyboardState),
                     K(GetFocus),
                     K(SetFocus),
                     K(GetActiveWindow),
                     K(SetActiveWindow),
                     K(GetForegroundWindow),
                     { "SetForegroundWindow", k_One1 },
                     { "BringWindowToTop", k_One1 },
                     K(GetCapture),
                     K(SetCapture),
                     K(ReleaseCapture),
                     K(IsWindow),
                     K(IsWindowVisible),
                     { "IsWindowEnabled", k_One1 },
                     { "IsIconic", stub1 },
                     K(GetParent),
                     K(GetDesktopWindow),
                     K(GetMessagePos),
                     K(GetMessageTime),
                     K(GetLastActivePopup),
                     K(GetWindowTextA),
                     K(SetWindowTextA),
                     K(GetClassNameA),
                     K(GetDlgCtrlID),
                     { "LoadCursorA", k_LoadCI },
                     { "LoadIconA", k_LoadCI },
                     K(SetCursor),
                     K(BeginPaint),
                     { "EndPaint", t1_2 },
                     K(GetDC),
                     { "ReleaseDC", t1_2 },
                     K(MessageBoxA),
                     K(RegisterWindowMessageA),
                     K(LoadStringA),
                     K(EqualRect),
                     K(CopyRect),
                     K(SetRectEmpty),
                     K(PtInRect),
                     K(CharUpperA),
                     K(wsprintfA),
                     K(SystemParametersInfoA),
                     K(AdjustWindowRectEx),
                     K(GetSysColor),
                     K(GetWindow),
                     K(FindWindowA),
                     { "InvalidateRect", t1_3 },
                     { "ValidateRect", t1_2 },
                     { "EnableWindow", stub2 },
                     { "GetSysColorBrush", k_One1 },
                     { "GetTopWindow", stub1 },
                     { "IsChild", stub2 },
                     { "EndDialog", stub2 },
                     { "CreateDialogIndirectParamA", stub5 },
                     { "GetMenuItemCount", stub1 },
                     { "GetSubMenu", stub2 },
                     { "GetMenuItemID", stub2 },
                     { "UnpackDDElParam", stub4 },
                     { "WinHelpA", stub4 },
                     { "SetMenu", stub2 },
                     { "GetMenu", stub1 },
                     { "LoadMenuA", stub2 },
                     { "DestroyMenu", stub1 },
                     { "TranslateAcceleratorA", stub3 },
                     { "LoadAcceleratorsA", stub2 },
                     { "GetMenuCheckMarkDimensions", stub0 },
                     { "LoadBitmapA", stub2 },
                     { "GetMenuState", stub3 },
                     { "ModifyMenuA", stub5 },
                     { "SetMenuItemBitmaps", stub5 },
                     { "CheckMenuItem", stub3 },
                     { "EnableMenuItem", stub3 },
                     { "GetNextDlgTabItem", stub3 },
                     { "ReuseDDElParam", stub5 },
                     { "ShowOwnedPopups", stub2 },
                     { "IsDialogMessageA", stub2 },
                     { "SendDlgItemMessageA", stub5 },
                     { "GetDlgItem", stub2 },
                     { "SetSysColors", stub3 },
                     { "DrawTextA", stub5 },
                     { "GrayStringA", stub9 },
                     { "TabbedTextOutA", stub8 },
                     { "MapWindowPoints", stub4 },
                     { "EndDeferWindowPos", stub1 },
                     { "DeferWindowPos", stub8 },
                     { "BeginDeferWindowPos", stub1 },
                     { "ScrollWindow", stub5 },
                     { "SetScrollInfo", stub4 },
                     { "ShowScrollBar", stub3 },
                     { "SetScrollPos", stub4 },
                     { "SetScrollRange", stub5 },
                     { "GetScrollPos", stub2 },
                     K(GetDeviceCaps),
                     K(GetStockObject),
                     K(CreatePalette),
                     K(CreateCompatibleDC),
                     K(SelectObject),
                     K(CreateDIBSection),
                     K(GetObjectA),
                     K(DeleteObject),
                     K(BitBlt),
                     { "GetSystemPaletteEntries", k_Pal4 },
                     K(GetPaletteEntries),
                     K(SetPaletteEntries),
                     { "AnimatePalette", t1_4 },
                     { "GetSystemPaletteUse", k_One1 },
                     { "SetSystemPaletteUse", t1_2 },
                     { "RealizePalette", stub1 },
                     { "SelectPalette", stub3 },
                     { "SetDIBColorTable", t1_4 },
                     { "DeleteDC", k_One1 },
                     { "CreateBitmap", stub5 },
                     { "GdiFlush", t1_0 },
                     { "SetBkColor", stub2 },
                     { "SetTextColor", stub2 },
                     { "SaveDC", k_One1 },
                     { "RestoreDC", t1_2 },
                     { "SetMapMode", stub2 },
                     { "SetViewportOrgEx", stub4 },
                     { "SetViewportExtEx", stub4 },
                     { "ScaleViewportExtEx", stub6 },
                     { "OffsetViewportOrgEx", stub4 },
                     { "SetWindowExtEx", stub4 },
                     K(GetClipBox),
                     { "ScaleWindowExtEx", stub6 },
                     { "PtVisible", stub3 },
                     { "RectVisible", stub2 },
                     { "ExtTextOutA", stub8 },
                     { "Escape", stub5 },
                     K(TextOutA),
                     { "DirectDrawCreate", dx_DirectDrawCreate },
                     { "DirectSoundCreate", dx_DirectSoundCreate },
                     { "mciSendStringA", snd_mciSendString },
                     { "DPLAYX.dll#1", t1_3 },
                     { "DPLAYX.dll#2", t1_2 },
                     { "COMCTL32.dll#17", stub0 },
                     { NULL, NULL } };
static u32 proc_by_name(const char *n) {
    for (int k = 0; api[k].n; k++)
        if (!strcmp(api[k].n, n))
            return cpu_thunk(api[k].n, api[k].f);
    h_log("GetProcAddress: no %s\n", n);
    return 0;
}
void win_load(const char *exe) {
    long n;
    u8 *d = fs_read(exe, &n);
    if (!d)
        die("cannot read %s", exe);
    u32 pe = *(u32 *)(d + 0x3c);
    int ns = *(u16 *)(d + pe + 6);
    u8 *o = d + pe + 24;
    u32 base = *(u32 *)(o + 28), entry = *(u32 *)(o + 16), hs = *(u32 *)(o + 60);
    memcpy(PTR(base), d, hs);
    u8 *s = o + *(u16 *)(d + pe + 20);
    for (int i = 0; i < ns; i++, s += 40) {
        u32 vs = *(u32 *)(s + 8), va = *(u32 *)(s + 12), rs = *(u32 *)(s + 16), rp = *(u32 *)(s + 20);
        if (rs > vs && vs)
            rs = vs;
        memcpy(PTR(base + va), d + rp, rs);
    }
    free(d);
    snprintf(mods[0].name, 32, "mk.exe");
    mods[0].base = base;
    nmod = 1;
    u32 imp = base + R32(base + pe + 24 + 104);
    static char nb[400][48];
    static int nnb;
    for (; R32(imp + 12); imp += 20) {
        char *dll = S(base + R32(imp + 12));
        u32 ilt = base + (R32(imp) ? R32(imp) : R32(imp + 16)), iat = base + R32(imp + 16);
        for (; R32(ilt); ilt += 4, iat += 4) {
            u32 v = R32(ilt);
            char q[64];
            if (v >> 31)
                snprintf(q, 64, "%s#%d", dll, v & 0xffff);
            else
                snprintf(q, 64, "%s", S(base + v + 2));
            int k;
            for (k = 0; api[k].n; k++)
                if (!strcmp(api[k].n, q))
                    break;
            if (!api[k].n) {
                h_log("missing import: %s %s\n", dll, q);
                snprintf(nb[nnb], 48, "%s", q);
                R32(iat) = cpu_thunk(nb[nnb++], stub0);
            } else
                R32(iat) = cpu_thunk(api[k].n, api[k].f);
        }
    }
    cpu_teb = 0x00010000;
    R32(cpu_teb) = ~0u;
    R32(cpu_teb + 4) = 0x00300000;
    R32(cpu_teb + 8) = 0x00100000;
    R32(cpu_teb + 0x18) = cpu_teb;
    R[ESP] = 0x00300000 - 256;
    reg_load();
    game_entry = base + entry;
}
u32 game_entry;
