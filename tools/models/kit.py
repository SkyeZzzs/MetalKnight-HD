# 建模工具箱（在 Blender 的 Python 里运行）：倒角盒、旋转体、管、放样、轮、履带 → 三角形 + 平滑法线 + 环境光遮蔽 → 游戏网格
import bmesh, math, struct, os, sys, numpy as np
from mathutils import Vector as V, Matrix as MX
from mathutils.bvhtree import BVHTree

pi = math.pi


def rgb(r, g, b):
    return (r / 255.0, g / 255.0, b / 255.0)


# 名称: 颜色, 队色比例, 金属度, 粗糙度
MAT = dict(
    steel=(rgb(122, 126, 134), 0, 0.92, 0.42),
    steell=(rgb(168, 172, 178), 0, 0.92, 0.34),
    dark=(rgb(56, 58, 64), 0, 0.80, 0.55),
    black=(rgb(30, 31, 34), 0, 0.35, 0.62),
    rubber=(rgb(34, 32, 31), 0, 0.05, 0.86),
    gun=(rgb(72, 74, 80), 0, 0.95, 0.36),
    team=(rgb(102, 102, 102), 1, 0.42, 0.46),
    teaml=(rgb(134, 134, 134), 1, 0.42, 0.42),
    teamd=(rgb(72, 72, 72), 1, 0.42, 0.50),
    teamx=(rgb(50, 50, 50), 1, 0.45, 0.55),
    bronze=(rgb(142, 86, 42), 0, 0.88, 0.42),
    bronzed=(rgb(94, 58, 30), 0, 0.84, 0.52),
    brass=(rgb(184, 136, 64), 0, 0.93, 0.36),
    gold=(rgb(212, 166, 86), 0, 0.95, 0.30),
    copper=(rgb(172, 90, 54), 0, 0.92, 0.36),
    red=(rgb(152, 28, 22), 0, 0.32, 0.42),
    redd=(rgb(112, 20, 18), 0, 0.35, 0.48),
    orange=(rgb(198, 96, 20), 0, 0.28, 0.48),
    yellow=(rgb(206, 156, 38), 0, 0.25, 0.48),
    blue=(rgb(38, 80, 142), 0, 0.40, 0.42),
    blued=(rgb(26, 50, 96), 0, 0.42, 0.48),
    cyan=(rgb(78, 142, 198), 0, 0.48, 0.38),
    green=(rgb(36, 96, 46), 0, 0.36, 0.44),
    greend=(rgb(22, 60, 30), 0, 0.36, 0.50),
    white=(rgb(186, 190, 194), 0, 0.38, 0.42),
    grey=(rgb(138, 140, 140), 0, 0.5, 0.5),
    brown=(rgb(98, 68, 38), 0, 0.35, 0.55),
    browns=(rgb(70, 50, 30), 0, 0.35, 0.6),
    sand=(rgb(176, 150, 104), 0, 0.2, 0.6),
    olive=(rgb(92, 86, 52), 0, 0.3, 0.58),
    bone=(rgb(222, 204, 160), 0, 0.12, 0.5),
    glass=(rgb(24, 46, 70), 0, 0.96, 0.07),
    glassr=(rgb(90, 14, 10), 0, 0.9, 0.1),
    glassg=(rgb(16, 70, 40), 0, 0.9, 0.1),
    glo=(rgb(255, 150, 54), 0, 2, 0),
    glb=(rgb(90, 180, 255), 0, 2, 0),
    glr=(rgb(255, 54, 30), 0, 2, 0),
    glg=(rgb(90, 255, 120), 0, 2, 0),
    glw=(rgb(255, 236, 190), 0, 2, 0),
)


class Model:
    def __init__(s, gid, kind=0, info=(), legs=(), ground=False):
        s.gid = gid
        s.kind = kind
        s.info = list(info) + [0] * (8 - len(info))
        s.legs = list(legs)
        s.ground = ground
        s.ch = []
        s.piece = 0
        s.piv = {0: (0, 0, 0, 0)}
        s.x = [MX.Identity(4)]
        s.wear = 0.30

    # ---- 变换栈 ----
    def push(s, m):
        s.x.append(s.x[-1] @ m)

    def pop(s):
        s.x.pop()

    def at(s, pos=(0, 0, 0), rot=(0, 0, 0), scale=1.0):  # rot: 绕 x,y,z 的角度（度）
        r = (
            MX.Rotation(math.radians(rot[2]), 4, 'Z')
            @ MX.Rotation(math.radians(rot[1]), 4, 'Y')
            @ MX.Rotation(math.radians(rot[0]), 4, 'X')
        )
        s.push(MX.Translation(V(pos)) @ r @ MX.Scale(scale, 4))
        return s

    def __enter__(s):
        return s

    def __exit__(s, *a):
        s.pop()

    def add(s, vs, fs, mat, sm=50, edge=None, bright=1.0):
        m = s.x[-1]
        w = [m @ V(v) for v in vs]
        flip = m.determinant() < 0
        fs = [tuple(reversed(f)) if flip else tuple(f) for f in fs]
        s.ch.append((w, fs, mat, s.piece, sm, edge or [0] * len(fs), bright))

    def _bm(s, bm, mat, b, seg, sm, bright=1.0, edges=None):
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
        ef = set()
        if b > 0:
            e = edges(bm) if edges else bm.edges[:]
            r = bmesh.ops.bevel(
                bm, geom=e, offset=b, offset_type='OFFSET', segments=seg, profile=0.5, affect='EDGES', clamp_overlap=True
            )
            ef = set(f.index for f in r['faces'])
            bm.faces.index_update()
            ef = set(f.index for f in r['faces'] if f.is_valid)
        bm.verts.index_update()
        s.add(
            [v.co.copy() for v in bm.verts],
            [[v.index for v in f.verts] for f in bm.faces],
            mat,
            sm,
            [1 if f.index in ef else 0 for f in bm.faces],
            bright,
        )
        bm.free()

    # ---- 基本形体 ----
    def box(s, x0, x1, y0, y1, z0, z1, mat, b=0.3, tx=1.0, ty=1.0, sx=0.0, bright=1.0, seg=1):  # tx,ty 顶面收缩；sx 顶面前移
        bm = bmesh.new()
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        vs = []
        for z, kx, ky, ox in ((z0, 1, 1, 0), (z1, tx, ty, sx)):
            for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1)):
                vs.append(bm.verts.new((cx + (x - cx) * kx + ox, cy + (y - cy) * ky, z)))
        for f in ((3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
            bm.faces.new([vs[i] for i in f])
        m = min(abs(x1 - x0), abs(y1 - y0), abs(z1 - z0))
        s._bm(bm, mat, min(b, m * 0.42), seg, 50, bright)

    def bar(s, a, b, w, h, mat, bv=0.2, up=(0, 0, 1), bright=1.0):  # 两点之间的方梁
        a, b = V(a), V(b)
        d = b - a
        L = d.length
        x = d.normalized()
        u = V(up)
        y = u.cross(x)
        if y.length < 1e-4:
            y = V((0, 1, 0)).cross(x)
        y.normalize()
        z = x.cross(y)
        m = MX(((x[0], y[0], z[0], a[0]), (x[1], y[1], z[1], a[1]), (x[2], y[2], z[2], a[2]), (0, 0, 0, 1)))
        s.push(m)
        s.box(0, L, -w / 2, w / 2, -h / 2, h / 2, mat, bv, bright=bright)
        s.pop()

    def prism(
        s, pts, y0, y1, mat, b=0.3, axis='y', taper=1.0, bright=1.0, seg=1
    ):  # 侧面轮廓拉伸；axis='y': pts=(x,z)；'z': pts=(x,y)；'x': pts=(y,z)
        bm = bmesh.new()
        n = len(pts)
        cx = sum(p[0] for p in pts) / n
        cy = sum(p[1] for p in pts) / n

        def P(p, t, k):
            u, w = cx + (p[0] - cx) * k, cy + (p[1] - cy) * k
            return (u, t, w) if axis == 'y' else (u, w, t) if axis == 'z' else (t, u, w)

        A = [bm.verts.new(P(p, y0, 1)) for p in pts]
        B = [bm.verts.new(P(p, y1, taper)) for p in pts]
        bm.faces.new(A)
        bm.faces.new(list(reversed(B)))
        for i in range(n):
            bm.faces.new([A[i], B[i], B[(i + 1) % n], A[(i + 1) % n]])
        s._bm(bm, mat, b, seg, 40, bright)

    def plate(s, pts, t, mat, b=0.15, bright=1.0):  # 任意平面多边形，沿法线加厚
        p = [V(q) for q in pts]
        n = V((0, 0, 0))
        for i in range(len(p)):
            n += (p[i] - p[0]).cross(p[(i + 1) % len(p)] - p[0])
        n.normalize()
        bm = bmesh.new()
        A = [bm.verts.new(q - n * t / 2) for q in p]
        B = [bm.verts.new(q + n * t / 2) for q in p]
        bm.faces.new(list(reversed(A)))
        bm.faces.new(B)
        k = len(p)
        for i in range(k):
            bm.faces.new([A[i], A[(i + 1) % k], B[(i + 1) % k], B[i]])
        s._bm(bm, mat, b, 1, 40, bright)

    def _frame(s, a, b):
        a, b = V(a), V(b)
        z = b - a
        L = z.length
        z = z.normalized() if L > 1e-6 else V((0, 0, 1))
        x = (V((0, 0, 1)) if abs(z.z) < 0.9 else V((1, 0, 0))).cross(z).normalized()
        y = z.cross(x)
        return a, x, y, z, L

    def lathe(s, a, b, prof, mat, n=20, sm=42, edge=False, bright=1.0, ell=1.0):  # prof: [(沿轴距离, 半径)...]，从 a 指向 b
        o, x, y, z, L = s._frame(a, b)
        vs = []
        fs = []
        ring = []
        for t, r in prof:
            if r < 1e-5:
                ring.append([len(vs)])
                vs.append(o + z * t)
            else:
                ring.append(list(range(len(vs), len(vs) + n)))
                for i in range(n):
                    q = 2 * pi * i / n
                    vs.append(o + z * t + x * (math.cos(q) * r) + y * (math.sin(q) * r * ell))
        for A, B in zip(ring, ring[1:]):
            if len(A) == 1 and len(B) == 1:
                continue
            for i in range(n):
                j = (i + 1) % n
                if len(A) == 1:
                    fs.append((A[0], B[j], B[i]))
                elif len(B) == 1:
                    fs.append((A[i], A[j], B[0]))
                else:
                    fs.append((A[i], A[j], B[j], B[i]))
        s.add(vs, fs, mat, sm, None, bright)

    def cyl(s, a, b, r0, mat, r1=None, n=18, bv=0.18, bright=1.0, cap=True):
        r1 = r0 if r1 is None else r1
        L = (V(b) - V(a)).length
        bv = min(bv, L * 0.3, r0 * 0.45 if r0 > 0 else bv, r1 * 0.45 if r1 > 0 else bv)
        p = [(0, 0), (0, r0 - bv), (bv, r0), (L - bv, r1), (L, max(r1 - bv, 0)), (L, 0)] if cap else [(0, r0), (L, r1)]
        s.lathe(a, b, p, mat, n, bright=bright)

    def ring(s, a, b, r, ri, mat, n=20, bv=0.12):  # 空心圆环/管口
        L = (V(b) - V(a)).length
        s.lathe(a, b, [(0, ri), (0, r - bv), (bv, r), (L - bv, r), (L, r - bv), (L, ri), (0, ri)], mat, n)

    def sphere(s, c, r, mat, n=16, sz=1.0, bright=1.0):
        c = V(c)
        k = max(6, n // 2)
        s.lathe(
            c - V((0, 0, r * sz)),
            c + V((0, 0, r * sz)),
            [(r * sz * (1 - math.cos(pi * i / k)), r * math.sin(pi * i / k) if 0 < i < k else 0) for i in range(k + 1)],
            mat,
            n,
            sm=60,
            bright=bright,
        )

    def ellip(s, c, rx, ry, rz, mat, n=18, sm=60, bright=1.0):
        vs = []
        fs = []
        k = max(6, n * 2 // 3)
        c = V(c)
        R = []
        for i in range(k + 1):
            a = pi * i / k
            if i in (0, k):
                R.append([len(vs)])
                vs.append(c + V((-rx * math.cos(a), 0, 0)))
            else:
                R.append(list(range(len(vs), len(vs) + n)))
                vs += [
                    c
                    + V(
                        (
                            -rx * math.cos(a),
                            ry * math.sin(a) * math.cos(2 * pi * j / n),
                            rz * math.sin(a) * math.sin(2 * pi * j / n),
                        )
                    )
                    for j in range(n)
                ]
        for A, B in zip(R, R[1:]):
            for j in range(n):
                q = (j + 1) % n
                fs.append((A[0], B[q], B[j]) if len(A) == 1 else (A[j], A[q], B[0]) if len(B) == 1 else (A[j], A[q], B[q], B[j]))
        s.add(vs, fs, mat, sm, None, bright)

    def loft(
        s, secs, mat, n=20, p=2.4, sm=45, cap=True, bright=1.0
    ):  # 截面: (x, cy, cz, 半宽, 上半高, 下半高[, 指数])，沿 x 连接
        vs = []
        R = []
        fs = []
        for q in secs:
            x, cy, cz, w, u, d = q[:6]
            e = 2.0 / (q[6] if len(q) > 6 else p)
            R.append(list(range(len(vs), len(vs) + n)))
            for i in range(n):
                a = 2 * pi * i / n
                ca, sa = math.cos(a), math.sin(a)
                Y = math.copysign(abs(ca) ** e, ca) * w
                Z = math.copysign(abs(sa) ** e, sa) * (u if sa > 0 else d)
                vs.append((x, cy + Y, cz + Z))
        up = secs[-1][0] > secs[0][0]
        for A, B in zip(R, R[1:]):
            for i in range(n):
                j = (i + 1) % n
                f = (A[i], A[j], B[j], B[i])
                fs.append(f if up else tuple(reversed(f)))
        if cap:
            fs.append(tuple(reversed(R[0])) if up else tuple(R[0]))
            fs.append(tuple(R[-1]) if up else tuple(reversed(R[-1])))
        s.add(vs, fs, mat, sm, None, bright)

    def tube(s, pts, r, mat, n=9, step=6, sm=60, curve=True, cap=True, bright=1.0):  # 沿曲线的管子；r 可为数列
        p = [V(q) for q in pts]
        Rr = list(r) if hasattr(r, '__len__') else [r] * len(p)
        P = []
        Q = []
        if curve and len(p) > 2:
            for i in range(len(p) - 1):
                a, b, c, d = p[max(i - 1, 0)], p[i], p[i + 1], p[min(i + 2, len(p) - 1)]
                for k in range(step):
                    t = k / step
                    P.append(0.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t**3))
                    Q.append(Rr[i] + (Rr[i + 1] - Rr[i]) * t)
            P.append(p[-1])
            Q.append(Rr[-1])
        else:
            P, Q = p, Rr
        vs = []
        R = []
        fs = []
        x = None
        for i, c in enumerate(P):
            t = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
            if x is None:
                x = (V((0, 0, 1)) if abs(t.z) < 0.9 else V((1, 0, 0))).cross(t).normalized()
            x = (x - t * x.dot(t)).normalized()
            y = t.cross(x)
            R.append(list(range(len(vs), len(vs) + n)))
            vs += [c + (x * math.cos(2 * pi * j / n) + y * math.sin(2 * pi * j / n)) * Q[i] for j in range(n)]
        for A, B in zip(R, R[1:]):
            for j in range(n):
                q = (j + 1) % n
                fs.append((A[j], A[q], B[q], B[j]))
        if cap:
            fs.append(tuple(reversed(R[0])))
            fs.append(tuple(R[-1]))
        s.add(vs, fs, mat, sm, None, bright)

    def torus(s, c, ax, Rm, r, mat, n=22, k=8, arc=360, a0=0):
        o, x, y, z, _ = s._frame(c, V(c) + V(ax))
        m = int(n * arc / 360) + (0 if arc == 360 else 1)
        vs = []
        fs = []
        cl = arc == 360
        for i in range(m):
            q = math.radians(a0 + arc * i / (n if cl else m - 1)) if not cl else 2 * pi * i / n
            d = x * math.cos(q) + y * math.sin(q)
            vs += [o + d * (Rm + r * math.cos(2 * pi * j / k)) + z * (r * math.sin(2 * pi * j / k)) for j in range(k)]
        for i in range(m if cl else m - 1):
            A = i * k
            B = ((i + 1) % m) * k
            for j in range(k):
                q = (j + 1) % k
                fs.append((A + j, B + j, B + q, A + q))
        s.add(vs, fs, mat, 60)

    # ---- 细节件 ----
    def bolts(s, pts, r, h, mat='steel', ax=(0, 0, 1)):
        for p in pts:
            a = V(p)
            s.cyl(a, a + V(ax).normalized() * h, r, mat, n=6, bv=r * 0.25)

    def slats(s, x0, x1, y0, y1, z, n, mat='dark', h=0.35, axis='x', fr=None):  # 散热格栅（朝上）
        if fr:
            s.box(x0 - 0.35, x1 + 0.35, y0 - 0.35, y1 + 0.35, z - 0.5, z + h * 0.35, fr, 0.12)
        for i in range(n):
            if axis == 'x':
                a = x0 + (x1 - x0) * (i + 0.15) / n
                b = x0 + (x1 - x0) * (i + 0.75) / n
                s.box(a, b, y0, y1, z - 0.2, z + h, mat, 0.06)
            else:
                a = y0 + (y1 - y0) * (i + 0.15) / n
                b = y0 + (y1 - y0) * (i + 0.75) / n
                s.box(x0, x1, a, b, z - 0.2, z + h, mat, 0.06)

    def piston(s, a, b, r, m1='dark', m2='steell', k=0.55):
        a, b = V(a), V(b)
        c = a + (b - a) * k
        s.cyl(a, c, r, m1, n=10, bv=r * 0.2)
        s.cyl(c, b, r * 0.58, m2, n=8, bv=0.02)
        s.sphere(a, r * 1.15, m1, 8)
        s.sphere(b, r * 0.95, m1, 8)

    def nozzle(s, a, b, r0, r1, mat='bronze', glow='glo', n=20):  # 喷口：外壳 + 内壁 + 发光
        L = (V(b) - V(a)).length
        s.lathe(
            a,
            b,
            [
                (0, 0),
                (0, r0 * 0.8),
                (L * 0.10, r0),
                (L * 0.18, r0 * 0.92),
                (L * 0.30, r0 * 1.02),
                (L * 0.36, r0 * 0.9),
                (L * 0.95, r1),
                (L, r1 * 0.97),
                (L * 0.98, r1 * 0.86),
                (L * 0.45, r0 * 0.72),
                (L * 0.42, 0),
            ],
            mat,
            n,
        )
        a, b = V(a), V(b)
        d = (b - a) / L
        s.lathe(a + d * L * 0.44, a + d * L * 0.5, [(0, r0 * 0.66), (L * 0.06, 0)], glow, n)

    def barrel(s, a, b, r, mat='gun', tip=None, brake=True, n=16):  # 炮管 + 制退器
        a, b = V(a), V(b)
        L = (b - a).length
        d = (b - a) / L
        k = max(L - r * 3.4, L * 0.72) if brake else L - r * 0.6
        s.lathe(
            a,
            b,
            [(0, 0), (0, r * 1.25), (L * 0.12, r * 1.25), (L * 0.14, r), (k, r * 0.86)]
            + ([(k + 0.02, r * 1.42), (L - 0.12, r * 1.42), (L, r * 1.28)] if brake else [(L - 0.05, r * 0.86), (L, r * 0.8)])
            + [(L, r * 0.52), (L - r * 1.2, r * 0.5), (L - r * 1.2, 0)],
            tip and mat or mat,
            n,
        )
        if tip:
            s.lathe(b - d * r * 2.6, b, [(0, r * 1.45), (r * 1.6, r * 1.45), (r * 1.6, r * 1.4), (0, r * 1.4)], tip, n)

    def wheel(s, c, R, w, tyre='rubber', hub='steel', rim='dark', tread=16, side=1, spokes=5):  # 轮（轴向 y）
        c = V(c)
        a = c - V((0, w / 2, 0))
        b = c + V((0, w / 2, 0))
        s.lathe(
            a,
            b,
            [
                (w * 0.16, R * 0.56),
                (w * 0.03, R * 0.62),
                (0, R * 0.80),
                (w * 0.10, R * 0.94),
                (w * 0.28, R),
                (w * 0.72, R),
                (w * 0.90, R * 0.94),
                (w, R * 0.80),
                (w * 0.97, R * 0.62),
                (w * 0.84, R * 0.56),
            ],
            tyre,
            24,
            sm=50,
        )
        s.lathe(
            a,
            b,
            [
                (w * 0.30, 0),
                (w * 0.30, R * 0.40),
                (w * 0.16, R * 0.57),
                (w * 0.84, R * 0.57),
                (w * 0.70, R * 0.40),
                (w * 0.70, 0),
            ],
            rim,
            20,
        )
        for sd in (0, 1):
            o = c + V((0, (w * 0.5 + 0.02) * (1 if sd else -1), 0))
            i = c + V((0, (w * 0.16) * (1 if sd else -1), 0))
            s.lathe(i, o, [(0, R * 0.34), (w * 0.22, R * 0.30), (w * 0.30, R * 0.16), (w * 0.36, 0)], hub, 14)
            for k in range(spokes):
                q = 2 * pi * k / spokes
                p = c + V((math.cos(q) * R * 0.43, (w * 0.20) * (1 if sd else -1), math.sin(q) * R * 0.43))
                s.cyl(p, p + V((0, 0.3 * (1 if sd else -1), 0)), R * 0.065, 'steell', n=6, bv=0.02)
        for k in range(tread):
            q = 2 * pi * k / tread
            with s.at(c, (0, -math.degrees(q), 0)):
                s.box(R * 0.965, R * 1.035, -w * 0.46, -w * 0.06, -R * 0.085, R * 0.085, tyre, 0)
                s.box(R * 0.965, R * 1.035, w * 0.06, w * 0.46, -R * 0.085 + R * 0.12, R * 0.085 + R * 0.12, tyre, 0)

    def track(
        s, path, y0, y1, pitch, t, mat='dark', phases=4, first=1, rib='gun'
    ):  # 履带：闭合路径 [(x,z)]，分 phases 个相位（件号 first..）
        P = [V((x, 0, z)) for x, z in path]
        n = len(P)
        L = [(P[(i + 1) % n] - P[i]).length for i in range(n)]
        T = sum(L)
        m = int(round(T / pitch))
        pit = T / m

        def pt(d):
            d %= T
            for i in range(n):
                if d <= L[i]:
                    u = (P[(i + 1) % n] - P[i]) / max(L[i], 1e-6)
                    return P[i] + u * d, u
                d -= L[i]
            return P[0], (P[1] - P[0]).normalized()

        old = s.piece
        for ph in range(phases):
            s.piece = first + ph
            s.piv[s.piece] = (0, 0, 0, 0)
            for k in range(m):
                a, _ = pt((k + ph / phases) * pit - pit * 0.46)
                b, _ = pt((k + ph / phases) * pit + pit * 0.46)
                c = (a + b) / 2
                u = (b - a).normalized()
                nz = V((u.z, 0, -u.x))
                w = (b - a).length  # nz 指向外侧（路径顺时针时）
                mt = MX(((u.x, 0, nz.x, c.x), (0, 1, 0, 0), (u.z, 0, nz.z, c.z), (0, 0, 0, 1)))
                s.push(mt)
                s.box(-w / 2, w / 2, y0, y1, -t / 2, t / 2, mat, 0)
                s.box(-w * 0.16, w * 0.16, y0 + 0.1, y1 - 0.1, t / 2 - 0.05, t / 2 + 0.34, rib, 0)
                s.pop()
        s.piece = old

    # ---- 完成：法线、细分、遮蔽、导出 ----
    def finish(s, out, lmax=5.0, rays=56, dist=15.0):
        PS = []
        NS = []
        CS = []
        MS = []
        rng = np.random.RandomState(7)
        T = []
        for vs, fs, mat, pc, sm, ed, br in s.ch:
            c, team, me, ro = MAT[mat]
            P = np.array([tuple(v) for v in vs])
            cs = math.cos(math.radians(sm))
            fn = []
            fa = []
            adj = [[] for _ in vs]
            for i, f in enumerate(fs):
                n = np.zeros(3)
                for k in range(1, len(f) - 1):
                    n += np.cross(P[f[k]] - P[f[0]], P[f[k + 1]] - P[f[0]])
                a = np.linalg.norm(n)
                fn.append(n / a if a > 1e-12 else np.array((0, 0, 1.0)))
                fa.append(a)
                for v in f:
                    adj[v].append(i)
            for i, f in enumerate(fs):
                if fa[i] < 1e-9:
                    continue
                N = []
                for v in f:
                    m = np.zeros(3)
                    for j in adj[v]:
                        if fn[j] @ fn[i] > cs:
                            m += fn[j] * fa[j]
                    l = np.linalg.norm(m)
                    N.append(m / l if l > 1e-9 else fn[i])
                col = np.array(c) * br
                k = s.wear if (ed[i] and me <= 1) else 0
                if k:
                    col = col * (1 - k) + (col * 1.5 + 0.10) * k
                ro2 = max(ro - (0.08 if ed[i] else 0), 0.05)
                me2 = me
                for k in range(1, len(f) - 1):
                    T.append((P[f[0]], P[f[k]], P[f[k + 1]], N[0], N[k], N[k + 1], col, team, me2, ro2, pc))
        # 细分长边，保证遮蔽过渡平滑
        done = []
        while T:
            t = T.pop()
            a, b, c = t[0], t[1], t[2]
            L = [np.linalg.norm(b - a), np.linalg.norm(c - b), np.linalg.norm(a - c)]
            k = int(np.argmax(L))
            if L[k] <= lmax:
                done.append(t)
                continue
            P = [t[0], t[1], t[2]]
            N = [t[3], t[4], t[5]]
            i, j, o = k, (k + 1) % 3, (k + 2) % 3
            m = (P[i] + P[j]) / 2
            nm = N[i] + N[j]
            l = np.linalg.norm(nm)
            nm = nm / l if l > 1e-9 else N[i]
            T.append((P[i], m, P[o], N[i], nm, N[o]) + t[6:])
            T.append((m, P[j], P[o], nm, N[j], N[o]) + t[6:])
        # 去重
        key = {}
        vv = []
        ix = []
        for t in done:
            for q in range(3):
                p, n = t[q], t[3 + q]
                k = (
                    round(p[0], 3),
                    round(p[1], 3),
                    round(p[2], 3),
                    round(n[0], 2),
                    round(n[1], 2),
                    round(n[2], 2),
                    t[10],
                    round(t[6][0], 2),
                    round(t[6][1], 2),
                    round(t[6][2], 2),
                    t[7],
                    round(t[9], 2),
                )
                if k not in key:
                    key[k] = len(vv)
                    vv.append((p, n, t[6], t[7], t[8], t[9], t[10]))
                ix.append(key[k])
        lp = max(s.piv) + 1
        hid = set(range(2, 5)) if s.kind == 3 else set()  # 履带其它相位不参与遮蔽
        tri = [ix[i : i + 3] for i in range(0, len(ix), 3)]
        tb = [t for t in tri if vv[t[0]][6] not in hid]
        pts = [V(v[0]) for v in vv]
        polys = [tuple(t) for t in tb]
        if s.ground:
            g = len(pts)
            pts += [V((-90, -90, -0.02)), V((90, -90, -0.02)), V((90, 90, -0.02)), V((-90, 90, -0.02))]
            polys += [(g, g + 1, g + 2), (g, g + 2, g + 3)]
        bvh = BVHTree.FromPolygons(pts, polys, all_triangles=True)
        u = (np.arange(rays) + 0.5) / rays
        ph = np.arange(rays) * 2.39996323
        r = np.sqrt(u)
        H = np.stack([r * np.cos(ph), r * np.sin(ph), np.sqrt(1 - u)], 1)
        ao = []
        for v in vv:
            n = v[1]
            a = np.array((1.0, 0, 0)) if abs(n[0]) < 0.8 else np.array((0, 1.0, 0))
            x = np.cross(a, n)
            x /= np.linalg.norm(x)
            y = np.cross(n, x)
            D = H @ np.stack([x, y, n])
            o = V(v[0] + n * 0.06)
            occ = 0.0
            for d in D:
                h = bvh.ray_cast(o, V(d), dist)
                if h[0] is not None:
                    occ += 1 - (h[3] / dist) ** 0.8 * 0.75
            ao.append(max(0.0, 1 - occ / rays))
        npc = max(max(v[6] for v in vv) + 1, lp)
        piv = [s.piv.get(i, (0, 0, 0, 0)) for i in range(npc)]
        b = struct.pack('<8I', 0x4D534831, len(vv), len(ix), npc, len(s.legs), s.kind, 0, 0) + struct.pack('<8f', *s.info[:8])
        for p in piv:
            b += struct.pack('<4f', *p)
        for l in s.legs:
            b += struct.pack('<10f', *l[0], *l[1], *l[2], l[3])
        for v, a in zip(vv, ao):
            p, n, c, team, me, ro, pc = v
            em = me > 1
            q = [int(max(-127, min(127, round(k * 127)))) for k in n]
            cc = [int(max(0, min(255, round(k * 255)))) for k in c]
            b += struct.pack(
                '<3f4b4B4B',
                *p,
                q[0],
                q[1],
                q[2],
                0,
                *cc,
                int(team * 255),
                255 if em else int(min(me, 0.97) * 255),
                0 if em else int(max(ro, 0.04) * 255),
                int(round(255 * (a**1.15))),
                pc
            )
        b += struct.pack('<%dI' % len(ix), *ix)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        open(out, 'wb').write(b)
        P = np.array([v[0] for v in vv])
        print(
            'model %d: %d tris %d verts pieces %d  x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f'
            % (s.gid, len(ix) // 3, len(vv), npc, *[f(P[:, k]) for k in range(3) for f in (np.min, np.max)])
        )


def _along(s, a, b, up=(1, 0, 0)):  # 局部坐标：x 沿 a→b（返回长度 s.L），z 尽量朝 up，y 为侧向
    a, b = V(a), V(b)
    d = b - a
    s.L = d.length
    x = d.normalized()
    u = V(up)
    y = u.cross(x)
    if y.length < 1e-4:
        y = V((0, 1, 0))
    y.normalize()
    z = x.cross(y)
    s.push(MX(((x[0], y[0], z[0], a[0]), (x[1], y[1], z[1], a[1]), (x[2], y[2], z[2], a[2]), (0, 0, 0, 1))))
    return s


Model.along = _along
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets', 'm', '')


def run(tab, argv):  # tab: {编号: 函数}；命令行给出编号则只做这些
    a = [int(x) for x in argv if x.isdigit()]
    for g, f in tab.items():
        if a and g not in a:
            continue
        m = f(g)
        m.finish(OUT + str(g))
