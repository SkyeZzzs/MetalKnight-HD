#include "pak.h"
#include "sys.h"
#include "host.h"
#include "os.h"
typedef struct {
    char n[56];
    u8 *d;
    u32 len;
} Ent;
static Ent *tab;
static int cap, cnt, complete, bundled;
static u32 hash(const char *s) {
    u32 h = 2166136261u;
    for (; *s; s++)
        h = (h ^ (u8)*s) * 16777619u;
    return h ^ h >> 15;
}
static Ent *slot(const char *n) {
    for (u32 i = hash(n) & (cap - 1);; i = (i + 1) & (cap - 1))
        if (!tab[i].n[0] || !strcmp(tab[i].n, n))
            return &tab[i];
}
static void put(const char *n, u8 *d, u32 len) {  // 后加入的优先
    Ent *e = slot(n);
    if (!e->n[0]) {
        if (++cnt > cap * 3 / 4)
            die("too many pictures");
        snprintf(e->n, 56, "%s", n);
    }
    e->d = d;
    e->len = len;
}
static int load(const char *name) {
    long n;
    u8 *d = host_res(name, &n);
    if (!d || n < 8 || memcmp(d, "HDPK", 4))
        return 0;
    u32 c = *(u32 *)(d + 4);
    for (u32 i = 0; i < c && 8 + 64 * (i + 1) <= (u32)n; i++) {
        u8 *e = d + 8 + 64 * i;
        u32 off = *(u32 *)(e + 56), len = *(u32 *)(e + 60);
        if (e[55] || off > (u32)n || len > (u32)n - off)
            continue;
        put((char *)e, d + off, len);
    }
    h_log("%s: %u items, %ld MB\n", name, c, n >> 20);
    return 1;
}
// pictures.dat：一条接一条 { "HDIT", 名字[56], 长度, 数据 }。中途退出时最后一条可能不完整，读到那里为止
typedef struct {
    char tag[4], n[56];
    u32 len;
} Rec;
static long scan(u8 *d, long n, int add) {
    long p = 8;
    int c = 0;
    if (n < 8 || memcmp(d, "HDPC", 4) || *(u32 *)(d + 4) != PIC_VERSION)
        return 0;
    complete = 0;
    while (p + (long)sizeof(Rec) <= n) {
        Rec *r = (Rec *)(d + p);
        if (memcmp(r->tag, "HDIT", 4) || r->n[55] || r->len > (u32)(n - p - sizeof(Rec)))
            break;
        if (!strcmp(r->n, "end"))
            complete = 1;
        else if (add)
            put(r->n, d + p + sizeof(Rec), r->len);
        p += sizeof(Rec) + ((r->len + 3) & ~3u);
        c++;
    }
    h_log("pictures.dat: %d items, %ld MB%s\n", c, n >> 20, complete ? "" : ", not complete");
    return p;
}
void pak_open(void) {
    if (!tab)
        tab = malloc(sizeof(Ent) * (cap = 16384));
    memset(tab, 0, sizeof(Ent) * cap);
    cnt = 0;
    load("assets.pak");
    bundled = load("hd.pak");
    load("hd2.pak");
    long n;
    u8 *d = bundled ? NULL : host_res("pictures.dat", &n);
    if (d && !scan(d, n, 1))
        os_unmap(d, n);
}
u8 *pak_get(const char *name, long *n) {
    Ent *e = slot(name);
    if (!e->n[0])
        return NULL;
    if (n)
        *n = e->len;
    return e->d;
}
int pak_complete(void) {
    return bundled || complete;
}
int pak_ready(const char *name) {
    return slot(name)->n[0] != 0;
}
static FILE *out;
int pak_writer(const char *path) {
    long long n = 0;
    u8 *d = os_map(path, &n);
    long keep = d ? scan(d, (long)n, 0) : 0;
    os_unmap(d, n);
    if (keep && keep <= n) {  // 接着上次的做：从最后一条完整的记录后面写起
        out = os_fopen(path, "r+b");
        if (out)
            fseek(out, keep, SEEK_SET);
    } else {
        out = os_fopen(path, "wb");
        u32 h[2] = { 0, PIC_VERSION };
        memcpy(h, "HDPC", 4);
        if (out)
            fwrite(h, 8, 1, out);
    }
    return out != NULL;
}
void pak_add(const char *name, const u8 *a, u32 na, const u8 *b, u32 nb) {
    Rec r = { 0 };
    u32 z = 0;
    if (!out)
        return;
    memcpy(r.tag, "HDIT", 4);
    snprintf(r.n, 56, "%s", name);
    r.len = na + nb;
    fwrite(&r, sizeof r, 1, out);
    fwrite(a, 1, na, out);
    if (nb)
        fwrite(b, 1, nb, out);
    fwrite(&z, 1, -(na + nb) & 3, out);
}
void pak_writer_end(int done) {
    if (!out)
        return;
    if (done && !ferror(out))
        pak_add("end", NULL, 0, NULL, 0);
    fclose(out);
    out = NULL;
}
