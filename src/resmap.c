// 资源指针 → 全局资源编号（dll 序号 × 100000 + 编号），供绘图钩子查找高清图
#include "cpu.h"
#include "sys.h"
#include "host.h"
typedef struct {
    u32 a, n, id;
} RM;
static RM *rm;
static int nrm, crm;
static u32 done[24];
static int ndone;
static int dllno(const char *n) {
    if (!strncasecmp(n, "color", 5))
        return 1 + (n[6] - '0') * 0;
    if (!strncasecmp(n, "res00", 5))
        return 0;
    if (!strncasecmp(n, "res05", 5))
        return 5;
    if (!strncasecmp(n, "res06", 5))
        return 6;
    if (!strncasecmp(n, "res09", 5))
        return 9;
    return -1;
}
typedef struct {
    char name[32];
    u32 base, size;
    u8 *pe;
    u32 rsrc_rva, nsec;
} Mod;
extern Mod mods[24];
extern int nmod;
static int cmp(const void *a, const void *b) {
    u32 x = ((RM *)a)->a, y = ((RM *)b)->a;
    return x < y ? -1 : x > y;
}
static u32 r2o(u32 h, u32 rva) {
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
static void add(int k) {
    u32 h = mods[k].base;
    int dn = dllno(mods[k].name);
    if (dn < 0)
        return;
    int col = dn == 1 ? mods[k].name[6] - '0' : 0;
    u32 pe = R32(h + 0x3c), rv = R32(h + pe + 24 + 112);
    u32 b = h + r2o(h, rv);
    int nt = R16(b + 12) + R16(b + 14);
    for (int t = 0; t < nt; t++) {
        u32 v = R32(b + 16 + 8 * t + 4);
        if (!(v >> 31))
            continue;
        u32 d = b + (v & 0x7fffffff);
        int ni = R16(d + 12) + R16(d + 14);
        for (int i = 0; i < ni; i++) {
            u32 id = R32(d + 16 + 8 * i), w = R32(d + 20 + 8 * i);
            if (id >> 31 || !(w >> 31))
                continue;
            u32 l = b + (w & 0x7fffffff);
            u32 q = R32(l + 20);
            if (q >> 31)
                continue;
            u32 e = b + q;
            if (nrm == crm)
                rm = realloc(rm, (crm = crm ? crm * 2 : 4096) * sizeof(RM));
            rm[nrm++] = (RM){ h + r2o(h, R32(e)), R32(e + 4), dn * 100000 + id + col * 10000000 };
        }
    }
}
int res_id(u32 a) {
    for (; ndone < nmod; ndone++)
        if (ndone) {
            add(ndone);
            qsort(rm, nrm, sizeof(RM), cmp);
        }
    int lo = 0, hi = nrm - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (a < rm[m].a)
            hi = m - 1;
        else if (a >= rm[m].a + rm[m].n)
            lo = m + 1;
        else
            return rm[m].id;
    }
    return -1;
}

u8 *res_ptr(int id, u32 *len) {
    res_id(0);
    static struct {
        int id;
        int k;
    } *ix;
    static int nix;
    if (nix != nrm) {
        ix = realloc(ix, nrm * sizeof *ix);
        for (int i = 0; i < nrm; i++) {
            ix[i].id = rm[i].id;
            ix[i].k = i;
        }
        nix = nrm;
        int cmpi(const void *a, const void *b);
        qsort(ix, nix, sizeof *ix, cmpi);
    }
    int lo = 0, hi = nix - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (ix[m].id == id) {
            *len = rm[ix[m].k].n;
            return PTR(rm[ix[m].k].a);
        }
        if (id < ix[m].id)
            hi = m - 1;
        else
            lo = m + 1;
    }
    return NULL;
}
int cmpi(const void *a, const void *b) {
    int x = *(int *)a, y = *(int *)b;
    return x < y ? -1 : x > y;
}
