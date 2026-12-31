// 原版是调试版运行库：每次申请/释放内存都要加锁、翻小块堆、逐字节核对边界；敌人寻路时每走一步就要申请一次，
// 战斗越久机器越多就越慢。这里把“内存管理 + 寻路用到的几个小函数”换成本机代码：
// 内存块头、填充字节、计数、链表的写法与原版逐项相同，算出来的路线、规则、数值都不变（用整局回放逐项对比过）
#include "cpu.h"
#include "sys.h"
#include "host.h"
u32 g_alloc(u32 n);
void g_free(u32 a);
enum {
    DBGFLAG = 0x4d4a80,
    REQ = 0x4d4a84,
    BREAKREQ = 0x4d4a88,
    NOMAN = 0x4d4a8c,
    DEAD = 0x4d4a90,
    CLEAN = 0x4d4a94,
    HOOKP = 0x4d550c,
    HOOK0 = 0x49f090,
    LASTB = 0x52ee2c,
    TOTAL = 0x52ee30,
    FIRSTB = 0x52ee34,
    CUR = 0x52ee38,
    MAXA = 0x52ee3c
};
static int ours(u32 p) {
    return p >= 0x20000008u && p < 0x3f000000u && !(p & 3) && (R32(p - 4) & 0xffffff00u) == 0xa110c000u;
}
static u32 dbg_new(u32 n, u32 type, u32 file, u32 line) {
    int t = type & 0xffff;
    if ((R32(DBGFLAG) & 4) || R32(REQ) == R32(BREAKREQ) || R32(HOOKP) != HOOK0 || n > 0x7fffff00u ||
        !(t == 4 || t == 2 || type == 1 || type == 3))
        return 0;
    int ign = t != 2 && !(R32(DBGFLAG) & 1);
    u32 p = g_alloc((n + 0x24 + 15) & ~15u), req = R32(REQ);
    R32(REQ) = req + 1;
    if (ign) {
        R32(p) = 0;
        R32(p + 4) = 0;
        R32(p + 8) = 0;
        R32(p + 12) = 0xfedcbabc;
        R32(p + 16) = n;
        R32(p + 20) = 3;
        R32(p + 24) = 0;
    } else {
        R32(TOTAL) += n;
        R32(CUR) += n;
        if (R32(MAXA) < R32(CUR))
            R32(MAXA) = R32(CUR);
        u32 f = R32(FIRSTB);
        if (f)
            R32(f + 4) = p;
        else
            R32(LASTB) = p;
        R32(p) = f;
        R32(p + 4) = 0;
        R32(p + 8) = file;
        R32(p + 12) = line;
        R32(p + 16) = n;
        R32(p + 20) = type;
        R32(p + 24) = req;
        R32(FIRSTB) = p;
    }
    memset(PTR(p + 0x1c), R8(NOMAN), 4);
    memset(PTR(p + 0x20 + n), R8(NOMAN), 4);
    memset(PTR(p + 0x20), R8(CLEAN), n);
    return p + 0x20;
}
static int dbg_del(u32 u, u32 type) {
    if (!u)
        return 1;
    u32 p = u - 0x20;
    if ((R32(DBGFLAG) & 6) || R32(HOOKP) != HOOK0 || !ours(p))
        return 0;
    u32 n = R32(p + 16), bt = R32(p + 20), g = R8(NOMAN) * 0x01010101u;
    if (R32(p + 0x1c) != g || R32(p + 0x20 + n) != g)
        return 0;
    if (bt == 3) {
        if (R32(p + 12) != 0xfedcbabc || R32(p + 24))
            return 0;
        memset(PTR(p), R8(DEAD), n + 0x24);
        g_free(p);
        return 1;
    }
    if (bt == 2 && type == 1)
        type = 2;
    if (bt != type)
        return 0;
    u32 nx = R32(p), pv = R32(p + 4);
    if ((!nx && R32(LASTB) != p) || (!pv && R32(FIRSTB) != p))
        return 0;
    R32(CUR) -= n;
    if (nx)
        R32(nx + 4) = pv;
    else
        R32(LASTB) = pv;
    if (pv)
        R32(pv) = nx;
    else
        R32(FIRSTB) = nx;
    memset(PTR(p), R8(DEAD), n + 0x24);
    g_free(p);
    return 1;
}
static int h_new_dbg(void) {
    u32 r = dbg_new(ARG(0), ARG(2), ARG(3), ARG(4));
    if (!r)
        return -1;
    R[EAX] = r;
    return 0;
}  // 493ed0(大小, 失败处理, 类型, 文件, 行)
static int h_del_dbg(void) {
    return dbg_del(ARG(0), ARG(1)) ? 0 : -1;
}  // 494890(指针, 类型)
static int h_opnew(void) {
    u32 r = dbg_new(ARG(0), 1, 0, 0);
    if (!r)
        return -1;
    R[EAX] = r;
    return 0;
}  // 4a87a9 operator new
static int h_opdel(void) {
    return dbg_del(ARG(0), 1) ? 0 : -1;
}  // 4a87e5 operator delete
static int h_memset(void) {
    u32 d = ARG(0);
    memset(PTR(d), ARG(1) & 255, ARG(2));
    R[EAX] = d;
    return 0;
}
static int h_nolock(void) {
    return 0;
}
static int h_check(void) {
    u8 *p = PTR(ARG(0)), v = ARG(1);
    for (int n = ARG(2); n > 0; n--)
        if (*p++ != v)
            return -1;
    R[EAX] = 1;
    return 0;
}
static int h_valid(void) {
    if (!ours(ARG(0) - 0x20))
        return -1;
    R[EAX] = 1;
    return 0;
}
// ---------- 链表（寻路的路点） ----------
static int h_append(void) {
    u32 l = R[ECX], n = ARG(0);
    if (!n)
        return -1;
    if (!R32(l + 0x14)) {
        R32(l + 0x18) = R32(l + 0x1c) = R32(l + 0x20) = n;
        R32(l + 8) = n;
        R32(n + 0xc) = l;
        R32(n + 8) = 0;
    } else {
        R32(l + 8) = n;
        R32(n + 0xc) = l;
        R32(n + 8) = R32(l + 0x1c);
        R32(R32(l + 0x1c) + 0xc) = n;
        R32(l + 0x1c) = n;
    }
    R32(l + 0x14)++;
    R32(n + 4) = l;
    R[EAX] = 1;
    return 1;
}
static int h_take(void) {
    u32 l = R[ECX], c = R32(l + 0x20), e = 0;
    if (!c) {
        R[EAX] = 0;
        return 0;
    }
    if (!R32(c + 0xc))
        return -1;
    if (c == R32(l + 0x1c)) {
        e = R32(c + 8);
        R32(l + 0x1c) = e;
    }
    if (c == R32(l + 0x18)) {
        e = R32(c + 0xc);
        R32(l + 0x18) = e;
    }
    R32(R32(c + 0xc) + 8) = R32(c + 8);
    u32 q = R32(R32(l + 0x20) + 8);
    if (q)
        R32(q + 0xc) = R32(R32(l + 0x20) + 0xc);
    if (!--R32(l + 0x14)) {
        R32(l + 0x18) = R32(l + 0x1c) = R32(l + 0x20) = 0;
    } else {
        if (!e)
            e = R32(R32(l + 0x20) + 0xc);
        R32(l + 0x20) = e;
    }
    R32(c + 4) = 0;
    R[EAX] = c;
    return 0;
}
// 删除当前结点；只处理“释放函数就是 404960（设基类虚表 + delete）”的结点，其他类型交还原代码。返回 0/1 同原版，-1 = 不处理
static int drop(u32 l) {
    u32 c = R32(l + 0x20), e = 0;
    if (!c)
        return 0;
    if (R32(R32(c)) != 0x404960 || !ours(c - 0x20))
        return -1;
    if (c == R32(l + 0x1c)) {
        e = R32(c + 8);
        R32(l + 0x1c) = e;
    }
    if (c == R32(l + 0x18)) {
        e = R32(c + 0xc);
        R32(l + 0x18) = e;
    }
    u32 nx = R32(c + 0xc);
    if (!nx)
        return 0;
    R32(nx + 8) = R32(c + 8);
    u32 b = R32(R32(l + 0x20) + 8);
    if (b)
        R32(b + 0xc) = R32(R32(l + 0x20) + 0xc);
    if (!e)
        e = R32(R32(l + 0x20) + 0xc);
    c = R32(l + 0x20);
    if (c) {
        R32(c) = 0x4bc160;
        if (!dbg_del(c, 1)) {
            u32 a[1] = { c };
            cpu_call(0x494870, 1, a);
        }
    }
    R32(l + 0x20) = e;
    if (!--R32(l + 0x14))
        R32(l + 0x18) = R32(l + 0x1c) = R32(l + 0x20) = 0;
    return 1;
}
static int h_drop(void) {
    int r = drop(R[ECX]);
    if (r < 0)
        return -1;
    R[EAX] = r;
    return 0;
}
static int h_empty(void) {
    u32 l = R[ECX], c = R32(l + 0x18);
    for (int i = 0; c && c != l && i < 100000; i++) {
        if (R32(R32(c)) != 0x404960)
            return -1;
        c = R32(c + 0xc);
    }
    R32(l + 0x20) = R32(l + 0x18);
    int r;
    while ((r = drop(l)) == 1)
        ;
    if (r < 0)
        return -1;
    R32(l + 0x14) = 0;
    R[EAX] = 1;
    return 0;
}
// ---------- 地图格 ----------
#define W_ R32(0x52cde0)
static int h_inrect(void) {
    u32 t = R[ECX];
    s32 x = ARG(0), y = ARG(1);
    R[EAX] = RS(t) <= x && x <= RS(t + 8) - 1 + RS(t) && RS(t + 4) <= y && y <= RS(t + 12) - 1 + RS(t + 4);
    return 2;
}
static u32 cell_obj(u32 m, s32 x, s32 y, u32 k) {
    if (x < 0 || RS(m + 0xc) <= x || y < 0 || RS(m + 0x10) <= y)
        return 0;
    return R32(R32(m + 0x13e2a) + (y * RS(m + 0xc) + x) * 0x37 + 0x24 + k * 4);
}
static int h_cellidx(void) {
    R[EAX] = cell_obj(R[ECX], ARG(0), ARG(1), ARG(2));
    return 3;
}
static int h_cellobj(void) {
    u32 i = cell_obj(R[ECX], ARG(0), ARG(1), ARG(2));
    R[EAX] = i ? R32(i * 5 + 0x1523b + W_) : 0;
    return 3;
}
static int nb(int dx, int dy) {
    u32 m = R[ECX];
    s32 x = RS(m + 0x13e32) + dx, y = RS(m + 0x13e36) + dy;
    if (x < RS(m + 4) || RS(m + 0xc) - 1 + RS(m + 4) < x || y < RS(m + 8) || RS(m + 0x10) - 1 + RS(m + 8) < y)
        R[EAX] = 0x4dcd20;
    else
        R[EAX] = R32(m + 0x13e2a) + (RS(m + 0xc) * y + x) * 0x37;
    return 0;
}
static int nb0(void) {
    return nb(1, 0);
}
static int nb1(void) {
    return nb(1, 1);
}
static int nb2(void) {
    return nb(0, 1);
}
static int nb3(void) {
    return nb(-1, 1);
}
static int nb4(void) {
    return nb(-1, 0);
}
static int nb5(void) {
    return nb(-1, -1);
}
static int nb6(void) {
    return nb(0, -1);
}
static int nb7(void) {
    return nb(1, -1);
}
static u32 cell_at(u32 w, s32 x, s32 y) {
    if (x < RS(w + 0x42c) || RS(w + 0x434) - 1 + RS(w + 0x42c) < x || y < RS(w + 0x430) || RS(w + 0x438) - 1 + RS(w + 0x430) < y)
        return 0x4dcd58;
    return R32(w + 0x14252) + (RS(w + 0x434) * y + x) * 0x37;
}
// 448f60：从 (x0,y0) 沿直线走向目标，中途能不能走通
static int h_line(void) {
    u32 t = R[ECX], w = W_;
    s32 x0 = ARG(0), y0 = ARG(1), tx = RS(t + 0x2d4), ty = RS(t + 0x2d8), dx = tx - x0, dy = ty - y0, ax = dx < 0 ? -dx : dx,
        ay = dy < 0 ? -dy : dy, m = ax > ay ? ax : ay, x = x0, y = y0, ex = ax, ey = ay, sx = dx < 0 ? -1 : 1,
        sy = dy < 0 ? -1 : 1;
    if (ax >= m) {
        x += sx;
        ex = ax - m;
    }
    if (ay >= m) {
        y += sy;
        ey = ay - m;
    }
    u8 k = R8(t + 0x2c8);
    R[EAX] = 0;
    if ((R8(cell_at(w, x, y) + 0x1c) & k) != k)
        return 2;
    if (x == tx && y == ty) {
        R[EAX] = 1;
        return 2;
    }
    for (;;) {
        ex += ax;
        if (ex >= m) {
            x += sx;
            ex -= m;
        }
        ey += ay;
        if (ey >= m) {
            y += sy;
            ey -= m;
        }
        if (x == tx && y == ty) {
            R[EAX] = 1;
            return 2;
        }
        u32 c = cell_at(w, x, y);
        if ((R8(c + 0x1c) & k) == k)
            continue;
        if (R32(c + 0x20) == R32(t + 0x308))
            return 2;
    }
}
void fast_init(void) {
    if (getenv("NOFAST"))
        return;
    R32(0x4d7534) = 0;  // 关掉原版的小块堆：剩下的申请直接交给宿主
    cpu_hook(0x493ed0, h_new_dbg);
    cpu_hook(0x494890, h_del_dbg);
    cpu_hook(0x4a87a9, h_opnew);
    cpu_hook(0x4a87e5, h_opdel);
    cpu_hook(0x493e20, h_memset);
    cpu_hook(0x49b240, h_nolock);
    cpu_hook(0x49b2e0, h_nolock);
    cpu_hook(0x494e30, h_check);
    cpu_hook(0x4952b0, h_valid);
    cpu_hook(0x411f20, h_append);
    cpu_hook(0x412030, h_take);
    cpu_hook(0x411fa0, h_drop);
    cpu_hook(0x412100, h_empty);
    cpu_hook(0x413d90, h_inrect);
    cpu_hook(0x4438c0, h_cellidx);
    cpu_hook(0x443890, h_cellobj);
    cpu_hook(0x448f60, h_line);
    cpu_hook(0x444540, nb0);
    cpu_hook(0x4445a0, nb1);
    cpu_hook(0x444600, nb2);
    cpu_hook(0x444660, nb3);
    cpu_hook(0x4446c0, nb4);
    cpu_hook(0x444720, nb5);
    cpu_hook(0x444780, nb6);
    cpu_hook(0x4447e0, nb7);
}
