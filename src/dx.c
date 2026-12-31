// DirectDraw / DirectSound 模拟：表面放在游戏内存里；声音缓冲交给混音器
#include "cpu.h"
#include "sys.h"
#include "host.h"
#include "dx.h"
#define API(n) static int n(void)
#define RETV(v, k)                                                                                                               \
    do {                                                                                                                         \
        R[EAX] = (u32)(v);                                                                                                       \
        return (k);                                                                                                              \
    } while (0)
static u32 vt_dd, vt_ddt, vt_sf, vt_pal, vt_clip, vt_ds, vt_db;
Surf sf[128];
u32 dd_pal[256];
int dd_bpp = 16;
u32 prim_obj;
static u32 mkvt(const char *cls, HostFn *f, int n) {
    u32 a = g_static(4 * n);
    static char nm[2048][20];
    static int c;
    for (int i = 0; i < n; i++) {
        snprintf(nm[c], 20, "%s.%d", cls, i);
        R32(a + 4 * i) = cpu_thunk(nm[c++], f[i]);
    }
    return a;
}
static u32 mkobj(u32 vt, u32 idx) {
    u32 o = g_alloc(32);
    R32(o) = vt;
    R32(o + 4) = idx;
    R32(o + 8) = 1;
    return o;
}
Surf *surf_of(u32 o) {
    return o ? &sf[R32(o + 4) & 127] : NULL;
}
API(c_AddRef) {
    u32 o = ARG(0);
    RETV(++R32(o + 8), 1);
}
API(c_Release) {
    u32 o = ARG(0);
    u32 n = --R32(o + 8);
    RETV(n, 1);
}
API(ok1) {
    RETV(0, 1);
}
API(ok2) {
    RETV(0, 2);
}
API(ok3) {
    RETV(0, 3);
}
API(ok4) {
    RETV(0, 4);
}
API(ok5) {
    RETV(0, 5);
}
API(ok6) {
    RETV(0, 6);
}
#define UNI(k)                                                                                                                   \
    API(uni##k) {                                                                                                                \
        cpu_backtrace();                                                                                                         \
        die("unimplemented COM method (%d args)", k);                                                                            \
        return k;                                                                                                                \
    }
UNI(1) UNI(2) UNI(3) UNI(4) UNI(5) UNI(6) API(dd_QI) {
    u32 o = ARG(0);
    R32(ARG(2)) = o;
    R32(o + 8)++;
    h_log("DD QueryInterface %08x\n", R32(ARG(1)));
    if (R32(ARG(1)) == 0xB3A6F3E0u) {
        u32 n = mkobj(vt_ddt, 0);
        R32(ARG(2)) = n;
    }
    RETV(0, 3);
}
static u32 newsurf(int w, int h, int bpp, u32 caps) {
    int i;
    for (i = 1; i < 128; i++)
        if (!sf[i].used)
            break;
    if (i == 128)
        die("too many surfaces");
    Surf *s = &sf[i];
    memset(s, 0, sizeof *s);
    s->used = 1;
    s->w = w;
    s->h = h;
    s->bpp = bpp;
    s->pitch = (w * bpp / 8 + 7) & ~7;
    s->mem = g_alloc(s->pitch * h + 64);
    memset(PTR(s->mem), 0, s->pitch * h);
    s->caps = caps;
    s->obj = mkobj(vt_sf, i);
    return s->obj;
}
API(dd_CreateSurface) {
    u32 d = ARG(1), f = R32(d + 4), caps = R32(d + 104);
    int w = scr_w, h = scr_h, bpp = dd_bpp;
    if (!(caps & 0x200)) {
        if (f & 4)
            w = R32(d + 12);
        if (f & 2)
            h = R32(d + 8);
        if (f & 0x1000)
            bpp = R32(d + 84);
    }
    u32 o = newsurf(w, h, bpp, caps);
    h_log("CreateSurface %dx%dx%d caps %x back %d -> %x\n", w, h, bpp, caps, (f & 0x20) ? R32(d + 20) : 0, o);
    if (caps & 0x200) {
        prim_obj = o;
        if ((f & 0x20) && R32(d + 20)) {
            u32 b = newsurf(w, h, bpp, 0x4 | 0x10);
            surf_of(o)->back = b;
        }
    }
    R32(ARG(2)) = o;
    RETV(0, 4);
}
API(dd_CreatePalette) {
    u32 e = ARG(2);
    if (log_on)
        h_log("CreatePalette fl %x %08x %08x\n", ARG(1), R32(e), R32(e + 400));
    for (int i = 0; i < 256; i++)
        dd_pal[i] = R32(e + 4 * i);
    R32(ARG(3)) = mkobj(vt_pal, 0);
    RETV(0, 5);
}
API(dd_CreateClipper) {
    R32(ARG(2)) = mkobj(vt_clip, 0);
    RETV(0, 4);
}
API(dd_GetCaps) {
    for (int k = 1; k < 3; k++)
        if (ARG(k)) {
            u32 p = ARG(k), n = R32(p);
            memset(PTR(p + 4), 0, n - 4);
            R32(p + 4) = 0x40 | 0x400 | 0x4000000;
            R32(p + 60) = 16 << 20;
            R32(p + 64) = 16 << 20;
        }
    RETV(0, 3);
}
extern int view_w, view_h, in_battle;
API(dd_SetDisplayMode) {
    int w = ARG(1), h = ARG(2), b = ARG(3);
    if (in_battle) {
        w = view_w;
        h = view_h;
    }
    h_log("SetDisplayMode %dx%dx%d\n", w, h, b);
    scr_w = w;
    scr_h = h;
    dd_bpp = b;
    host_mode(w, h, b);
    RETV(0, 4);
}
API(dd_SetDisplayMode2) {
    dd_SetDisplayMode();
    return 6;
}
API(dd_EnumDisplayModes) {
    static const int m[][3] = { { 640, 480, 8 },  { 800, 600, 8 },  { 1024, 768, 8 },
                                { 640, 480, 16 }, { 800, 600, 16 }, { 1024, 768, 16 } };
    u32 cb = ARG(4), cx = ARG(3);
    u32 d = g_alloc(108);
    for (int i = 0; i < 6; i++) {
        memset(PTR(d), 0, 108);
        R32(d) = 108;
        R32(d + 4) = 0x100e;
        R32(d + 12) = m[i][0];
        R32(d + 8) = m[i][1];
        R32(d + 16) = m[i][0] * m[i][2] / 8;
        R32(d + 72) = 32;
        R32(d + 76) = m[i][2] == 8 ? 0x60 : 0x40;
        R32(d + 84) = m[i][2];
        if (m[i][2] == 16) {
            R32(d + 88) = 0xf800;
            R32(d + 92) = 0x7e0;
            R32(d + 96) = 0x1f;
        }
        u32 a[2] = { d, cx };
        if (!cpu_call(cb, 2, a))
            break;
    }
    g_free(d);
    RETV(0, 5);
}
API(dd_GetVidMem) {
    if (ARG(2))
        R32(ARG(2)) = 16 << 20;
    if (ARG(3))
        R32(ARG(3)) = 16 << 20;
    RETV(0, 4);
}
API(dd_Freq) {
    R32(ARG(1)) = 60;
    RETV(0, 2);
}
API(dd_VB) {
    static int t;
    R32(ARG(1)) = t ^= 1;
    RETV(0, 2);
}
static void desc(Surf *s, u32 d) {
    u32 sz = R32(d);
    memset(PTR(d), 0, sz ? sz : 108);
    R32(d) = sz;
    R32(d + 4) = 0x180f;
    R32(d + 8) = s->h;
    R32(d + 12) = s->w;
    R32(d + 16) = s->pitch;
    R32(d + 36) = s->mem;
    R32(d + 72) = 32;
    R32(d + 76) = s->bpp == 8 ? 0x60 : 0x40;
    R32(d + 84) = s->bpp;
    if (s->bpp == 16) {
        R32(d + 88) = 0xf800;
        R32(d + 92) = 0x7e0;
        R32(d + 96) = 0x1f;
    }
    R32(d + 104) = s->caps;
}
API(dd_GetDisplayMode) {
    Surf t = { .w = scr_w, .h = scr_h, .bpp = dd_bpp, .pitch = scr_w * dd_bpp / 8 };
    desc(&t, ARG(1));
    RETV(0, 2);
}
API(sf_QI) {
    u32 o = ARG(0);
    R32(ARG(2)) = o;
    R32(o + 8)++;
    RETV(0, 3);
}
API(sf_Release) {
    u32 o = ARG(0);
    u32 n = --R32(o + 8);
    if ((s32)n <= 0) {
        Surf *s = surf_of(o);
        if (s->used) {
            if (s->back) {
                Surf *b = surf_of(s->back);
                g_free(b->mem);
                b->used = 0;
            }
            g_free(s->mem);
            s->used = 0;
            if (o == prim_obj)
                prim_obj = 0;
        }
    }
    RETV(n, 1);
}
API(sf_Lock) {
    Surf *s = surf_of(ARG(0));
    u32 d = ARG(2);
    desc(s, d);
    if (ARG(1)) {
        u32 r = ARG(1);
        R32(d + 36) = s->mem + RS(r + 4) * s->pitch + RS(r) * s->bpp / 8;
    }
    RETV(0, 5);
}
API(sf_Unlock) {
    if (ARG(0) == prim_obj)
        host_present();
    RETV(0, 2);
}
void surf_blt(Surf *d, int x, int y, Surf *s, int sx, int sy, int w, int h, int key, u32 ck) {
    if (x < 0) {
        sx -= x;
        w += x;
        x = 0;
    }
    if (y < 0) {
        sy -= y;
        h += y;
        y = 0;
    }
    if (x + w > d->w)
        w = d->w - x;
    if (y + h > d->h)
        h = d->h - y;
    if (sx + w > s->w)
        w = s->w - sx;
    if (sy + h > s->h)
        h = s->h - sy;
    if (w <= 0 || h <= 0)
        return;
    int bp = d->bpp / 8;
    if (s->bpp != d->bpp) {
        h_log("blt bpp mismatch\n");
        return;
    }
    for (int j = 0; j < h; j++) {
        u8 *q = PTR(d->mem + (y + j) * d->pitch + x * bp), *p = PTR(s->mem + (sy + j) * s->pitch + sx * bp);
        if (!key)
            memmove(q, p, w * bp);
        else if (bp == 1) {
            for (int i = 0; i < w; i++)
                if (p[i] != ck)
                    q[i] = p[i];
        } else
            for (int i = 0; i < w; i++)
                if (((u16 *)p)[i] != ck)
                    ((u16 *)q)[i] = ((u16 *)p)[i];
    }
}
API(sf_Blt) {
    u32 od = ARG(0), dr = ARG(1), os = ARG(2), sr = ARG(3), fl = ARG(4), fx = ARG(5);
    Surf *d = surf_of(od), *s = surf_of(os);
    int x = 0, y = 0, w = d->w, h = d->h;
    if (dr) {
        x = RS(dr);
        y = RS(dr + 4);
        w = RS(dr + 8) - x;
        h = RS(dr + 12) - y;
    }
    if (fl & 0x400) {
        u32 c = R32(fx + 80);
        if (x < 0) {
            w += x;
            x = 0;
        }
        if (y < 0) {
            h += y;
            y = 0;
        }
        if (x + w > d->w)
            w = d->w - x;
        if (y + h > d->h)
            h = d->h - y;
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++)
                if (d->bpp == 8)
                    R8(d->mem + (y + j) * d->pitch + x + i) = c;
                else
                    R16(d->mem + (y + j) * d->pitch + 2 * (x + i)) = c;
    } else if (s) {
        int sx = 0, sy = 0;
        if (sr) {
            sx = RS(sr);
            sy = RS(sr + 4);
        }
        surf_blt(d, x, y, s, sx, sy, w, h, (fl & 0x8000) != 0, s->ck);
    }
    if (od == prim_obj)
        host_present();
    RETV(0, 6);
}
API(sf_BltFast) {
    u32 od = ARG(0);
    Surf *d = surf_of(od), *s = surf_of(ARG(3));
    u32 r = ARG(4);
    int sx = 0, sy = 0, w = s->w, h = s->h;
    if (r) {
        sx = RS(r);
        sy = RS(r + 4);
        w = RS(r + 8) - sx;
        h = RS(r + 12) - sy;
    }
    surf_blt(d, ARG(1), ARG(2), s, sx, sy, w, h, ARG(5) & 1, s->ck);
    if (od == prim_obj)
        host_present();
    RETV(0, 6);
}
API(sf_Flip) {
    Surf *p = surf_of(ARG(0));
    if (p->back) {
        Surf *b = surf_of(p->back);
        u32 t = p->mem;
        p->mem = b->mem;
        b->mem = t;
    }
    host_present();
    RETV(0, 3);
}
API(sf_GetAttached) {
    Surf *p = surf_of(ARG(0));
    R32(ARG(2)) = p->back;
    if (p->back)
        R32(p->back + 8)++;
    RETV(p->back ? 0 : 0x8876024Eu, 3);
}
API(sf_GetDesc) {
    desc(surf_of(ARG(0)), ARG(1));
    RETV(0, 2);
}
API(sf_GetCaps) {
    R32(ARG(1)) = surf_of(ARG(0))->caps;
    RETV(0, 2);
}
API(sf_GetPF) {
    u8 t[108];
    Surf *s = surf_of(ARG(0));
    u32 p = ARG(1);
    memset(PTR(p), 0, 32);
    R32(p) = 32;
    R32(p + 4) = s->bpp == 8 ? 0x60 : 0x40;
    R32(p + 12) = s->bpp;
    if (s->bpp == 16) {
        R32(p + 16) = 0xf800;
        R32(p + 20) = 0x7e0;
        R32(p + 24) = 0x1f;
    }
    RETV(0, 2);
}
API(sf_SetCK) {
    if (ARG(2))
        surf_of(ARG(0))->ck = R32(ARG(2));
    RETV(0, 3);
}
API(sf_GetDC) {
    R32(ARG(1)) = 0x7100;
    RETV(0, 2);
}
API(pl_SetEntries) {
    u32 s = ARG(2), n = ARG(3), e = ARG(4);
    for (u32 i = 0; i < n && s + i < 256; i++)
        dd_pal[s + i] = R32(e + 4 * i);
    RETV(0, 5);
}
API(pl_GetEntries) {
    u32 s = ARG(2), n = ARG(3), e = ARG(4);
    for (u32 i = 0; i < n && s + i < 256; i++)
        R32(e + 4 * i) = dd_pal[s + i];
    RETV(0, 5);
}
static void mk_dd(void) {
    if (vt_dd)
        return;
    HostFn d[24] = { dd_QI,
                     c_AddRef,
                     c_Release,
                     ok1,
                     dd_CreateClipper,
                     dd_CreatePalette,
                     dd_CreateSurface,
                     uni3,
                     dd_EnumDisplayModes,
                     uni5,
                     ok1,
                     dd_GetCaps,
                     dd_GetDisplayMode,
                     uni3,
                     uni2,
                     dd_Freq,
                     uni2,
                     dd_VB,
                     ok2,
                     ok1,
                     ok3,
                     dd_SetDisplayMode,
                     ok3,
                     dd_GetVidMem };
    vt_dd = mkvt("DD", d, 24);
    d[21] = dd_SetDisplayMode2;
    vt_ddt = mkvt("DD2", d, 24);
    HostFn s[36] = { sf_QI, c_AddRef, sf_Release,     ok2,  uni2,       sf_Blt,  uni4, sf_BltFast, ok3, uni3,
                     uni4,  sf_Flip,  sf_GetAttached, ok2,  sf_GetCaps, uni2,    uni3, sf_GetDC,   ok2, uni3,
                     uni2,  sf_GetPF, sf_GetDesc,     uni3, ok1,        sf_Lock, ok2,  ok1,        ok2, sf_SetCK,
                     uni3,  ok2,      sf_Unlock,      uni6, uni2,       uni3 };
    vt_sf = mkvt("SURF", s, 36);
    HostFn p[7] = { sf_QI, c_AddRef, c_Release, uni2, pl_GetEntries, ok4, pl_SetEntries };
    vt_pal = mkvt("PAL", p, 7);
    HostFn c[9] = { sf_QI, c_AddRef, c_Release, uni4, uni2, ok3, uni2, ok3, ok3 };
    vt_clip = mkvt("CLIP", c, 9);
}
int dx_DirectDrawCreate(void) {
    mk_dd();
    R32(ARG(1)) = mkobj(vt_dd, 0);
    RETV(0, 3);
}
// ---------- DirectSound ----------
SBuf sb[2048];
API(ds_Create) {
    u32 d = ARG(1), fl = R32(d + 4), n = R32(d + 8), wf = R32(d + 16);
    int i;
    for (i = 1; i < 2048; i++)
        if (!sb[i].used)
            break;
    if (i == 2048)
        RETV(0x8878000A, 4);
    SBuf *b = &sb[i];
    memset(b, 0, sizeof *b);
    b->used = 1;
    b->prim = fl & 1;
    b->vol = 0;
    b->n = n;
    if (!b->prim) {
        b->mem = g_alloc(n + 16);
        memset(PTR(b->mem), 0, n);
        b->ch = R16(wf + 2);
        b->rate = b->freq = R32(wf + 4);
        b->bits = R16(wf + 14);
    }
    R32(ARG(2)) = mkobj(vt_db, i);
    RETV(0, 4);
}
#define BO(a) (&sb[R32((a) + 4) & 2047])
API(ds_Dup) {
    SBuf *o = BO(ARG(1));
    int i;
    for (i = 1; i < 2048; i++)
        if (!sb[i].used)
            break;
    if (i == 2048)
        RETV(0x8878000A, 3);
    sb[i] = *o;
    sb[i].dup = 1;
    sb[i].play = 0;
    sb[i].pos = 0;
    R32(ARG(2)) = mkobj(vt_db, i);
    RETV(0, 3);
}
API(ds_Caps) {
    u32 p = ARG(1), n = R32(p);
    memset(PTR(p + 4), 0, n - 4);
    R32(p + 4) = 0x5f;
    RETV(0, 2);
}
API(db_Release) {
    u32 o = ARG(0);
    u32 n = --R32(o + 8);
    if ((s32)n <= 0) {
        SBuf *b = BO(o);
        b->play = 0;
        b->used = 0;
    }
    RETV(n, 1);
}
API(db_GetPos) {
    SBuf *b = BO(ARG(0));
    u32 p = (u32)b->pos * (b->ch * b->bits / 8 ? b->ch * b->bits / 8 : 1);
    if (ARG(1))
        R32(ARG(1)) = p;
    if (ARG(2))
        R32(ARG(2)) = p;
    RETV(0, 3);
}
API(db_GetVol) {
    R32(ARG(1)) = BO(ARG(0))->vol;
    RETV(0, 2);
}
API(db_GetPan) {
    R32(ARG(1)) = BO(ARG(0))->pan;
    RETV(0, 2);
}
API(db_GetFreq) {
    R32(ARG(1)) = BO(ARG(0))->freq;
    RETV(0, 2);
}
API(db_Status) {
    SBuf *b = BO(ARG(0));
    R32(ARG(1)) = b->play ? 1 | (b->loop ? 4 : 0) : 0;
    RETV(0, 2);
}
API(db_Lock) {
    SBuf *b = BO(ARG(0));
    u32 o = ARG(1), n = ARG(2);
    if (ARG(7) & 2) {
        o = 0;
        n = b->n;
    }
    if (n > b->n)
        n = b->n;
    u32 a = b->n - o < n ? b->n - o : n;
    R32(ARG(3)) = b->mem + o;
    R32(ARG(4)) = a;
    if (ARG(5))
        R32(ARG(5)) = n > a ? b->mem : 0;
    if (ARG(6))
        R32(ARG(6)) = n - a;
    RETV(0, 8);
}
API(db_Play) {
    SBuf *b = BO(ARG(0));
    b->loop = ARG(3) & 1;
    if (!b->play) {
        if (!b->loop && b->ch && b->pos >= b->n / (b->ch * b->bits / 8))
            b->pos = 0;
        b->play = 1;
    }
    RETV(0, 4);
}
API(db_SetPos) {
    SBuf *b = BO(ARG(0));
    b->pos = b->ch ? ARG(1) / (b->ch * b->bits / 8) : 0;
    RETV(0, 2);
}
API(db_SetVol) {
    BO(ARG(0))->vol = ARG(1);
    RETV(0, 2);
}
API(db_SetPan) {
    BO(ARG(0))->pan = ARG(1);
    RETV(0, 2);
}
API(db_SetFreq) {
    SBuf *b = BO(ARG(0));
    b->freq = ARG(1) ? ARG(1) : b->rate;
    RETV(0, 2);
}
API(db_Stop) {
    BO(ARG(0))->play = 0;
    RETV(0, 1);
}
API(db_Format) {
    u32 p = ARG(1);
    if (p) {
        memset(PTR(p), 0, 18);
        R16(p) = 1;
        R16(p + 2) = 2;
        R32(p + 4) = 22050;
        R32(p + 8) = 88200;
        R16(p + 12) = 4;
        R16(p + 14) = 16;
    }
    if (ARG(3))
        R32(ARG(3)) = 18;
    RETV(0, 4);
}
API(db_Caps) {
    u32 p = ARG(1);
    R32(p + 4) = 0;
    R32(p + 8) = BO(ARG(0))->n;
    RETV(0, 2);
}
int dx_DirectSoundCreate(void) {
    if (!vt_ds) {
        HostFn d[11] = { sf_QI, c_AddRef, c_Release, ds_Create, ds_Caps, ds_Dup, ok3, ok1, uni2, ok2, ok2 };
        vt_ds = mkvt("DS", d, 11);
        HostFn b[21] = { sf_QI,     c_AddRef,   db_Release, db_Caps,    db_GetPos, db_Format, db_GetVol,
                         db_GetPan, db_GetFreq, db_Status,  ok3,        db_Lock,   db_Play,   db_SetPos,
                         ok2,       db_SetVol,  db_SetPan,  db_SetFreq, db_Stop,   ok5,       ok1 };
        vt_db = mkvt("DSB", b, 21);
    }
    R32(ARG(1)) = mkobj(vt_ds, 0);
    RETV(0, 3);
}
