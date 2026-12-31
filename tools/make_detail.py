# 地面细节贴图：assets/x/detail、detail2。用法：python3 make_detail.py（需要 numpy、opencv）
# 地面细节贴图（可无缝平铺，1024 像素 = 256 个原版像素）：土、草、低频、污渍 / 砾石、雪、岩石
import numpy as np, cv2, os

N = 1024
rng = np.random.RandomState(11)
O = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'x', '')
fy = np.fft.fftfreq(N)[:, None] * N
fx = np.fft.rfftfreq(N)[None, :] * N
FR = np.hypot(fx, fy)
FR[0, 0] = 1


def noise(beta, lo=1, hi=512, an=None):  # 频谱合成噪声：周期天然等于贴图边长
    s = (rng.randn(N, FR.shape[1]) + 1j * rng.randn(N, FR.shape[1])) * FR ** (-beta)
    s[(FR < lo) | (FR > hi)] = 0
    s[0, 0] = 0
    if an is not None:
        s *= an
    a = np.fft.irfft2(s, (N, N))
    return a / a.std()


def lit(h, k):  # 按太阳方向（西南上方）照亮高度图
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * k
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * k
    n = 1 / np.sqrt(gx * gx + gy * gy + 1)
    return (-gx * -0.5735 + -gy * 0.39 + 0.7215) * n


def norm(a, m=0.5, s=0.13):
    a = (a - a.mean()) / a.std()
    return np.clip(m + a * s, 0, 1)


def wrapd(cx, cy, r):
    x0, y0 = int(cx - r - 1), int(cy - r - 1)
    n = int(2 * r + 3)
    xs = np.arange(x0, x0 + n)
    ys = np.arange(y0, y0 + n)
    return np.ix_(ys % N, xs % N), (xs - cx)[None, :], (ys - cy)[:, None]


def pebbles(img, n, r0, r1, amp, base=0.62, sh=0.5, pw=2.2):  # 小石子：半球受光 + 向东北的小影子
    R = r0 + (r1 - r0) * rng.rand(n) ** pw
    for i in np.argsort(-rng.rand(n)):
        r = R[i]
        cx, cy = rng.rand(2) * N
        a = rng.rand() * np.pi
        e = 0.62 + 0.36 * rng.rand()
        g = base + (rng.rand() - 0.5) * 0.28
        ix, dx, dy = wrapd(cx + r * 0.75, cy - r * 0.5, r * 1.5)
        q = (dx / 1.25) ** 2 + (dy) ** 2
        m = np.clip(1.25 - np.sqrt(q) / r, 0, 1)
        img[ix] *= 1 - sh * m
        ix, dx, dy = wrapd(cx, cy, r * 1.3)
        u = (dx * np.cos(a) + dy * np.sin(a)) / r
        v = (-dx * np.sin(a) + dy * np.cos(a)) / (r * e)
        q = u * u + v * v
        z = np.sqrt(np.clip(1 - q, 0, 1))
        nx = dx / r
        ny = dy / r
        l = np.clip(-0.5735 * nx + 0.39 * ny + 0.7215 * z, 0, 1)
        m = np.clip((1 - q) * r * 0.6, 0, 1)
        img[ix] = img[ix] * (1 - m) + (g * (0.35 + 0.95 * l)) * m
    return img


# 土
h = noise(1.35, 3, 500) * 1.0 + noise(0.75, 60, 500) * 0.35
soil = lit(h, 0.95)
soil = norm(soil, 0.5, 0.10) + norm(noise(1.2, 4, 200), 0, 0.045)
cr = np.abs(noise(1.5, 3, 120))
cr = np.clip(1 - cr / 0.035, 0, 1) * np.clip(noise(1.6, 2, 20) * 0.7 - 0.2, 0, 1)
soil -= cr * 0.22
soil = pebbles(np.clip(soil, 0, 1), 2600, 1.0, 5.2, 1)
soil = pebbles(soil, 90, 5, 10, 1, 0.58, 0.45)
# 草：一簇一簇的草叶，远处先画
S = 2
G = np.zeros((N * S, N * S), np.float32)
g0 = norm(lit(noise(1.3, 4, 500), 0.8), 0.26, 0.06)
G[:] = cv2.resize(g0.astype(np.float32), (N * S, N * S))
T = 6400
den = noise(1.4, 2, 24)
B = []
for t in range(T):
    cx, cy = rng.rand(2) * N
    k = den[int(cy) % N, int(cx) % N]
    nb = int(np.clip(9 + k * 3.5 + rng.randn() * 2, 3, 16))
    tone = 0.5 + 0.10 * rng.randn() + 0.05 * k
    for b in range(nb):
        B.append(
            (
                cy + rng.randn() * 2.6,
                cx + rng.randn() * 3.6,
                -np.pi / 2 + rng.randn() * 0.62,
                7 + rng.rand() * 13 + k * 1.5,
                tone + 0.09 * rng.randn(),
                rng.randn() * 0.5,
            )
        )
B.sort()
for cy, cx, a, L, tn, bend in B:
    P = []
    x, y = cx, cy
    aa = a
    for q in range(5):
        P.append((x, y))
        x += np.cos(aa) * L / 4
        y += np.sin(aa) * L / 4 * 0.92
        aa += bend * 0.32
    for ox in (0, N, -N):
        if not (-30 < cx + ox < N + 30):
            continue
        for oy in (0, N, -N):
            if not (-30 < cy + oy < N + 30):
                continue
            for q in range(4):
                c = float(np.clip(tn * (0.42 + 0.26 * q) + (0.05 if np.cos(a) < 0 else -0.03), 0, 1))
                p0 = (int((P[q][0] + ox) * S * 16), int((P[q][1] + oy) * S * 16))
                p1 = (int((P[q + 1][0] + ox) * S * 16), int((P[q + 1][1] + oy) * S * 16))
                cv2.line(G, p0, p1, c, 3 if q < 2 else 2, cv2.LINE_AA, 4)
G = cv2.resize(G, (N, N), interpolation=cv2.INTER_AREA)
grass = norm(G, 0.5, 0.165)
low = norm(noise(1.9, 1, 14), 0.5, 0.2)
gr = noise(1.25, 2, 260)
grime = norm(np.tanh(gr * 0.9) + 0.5 * noise(0.8, 40, 400), 0.5, 0.2)
a = np.dstack([soil, grass, low, grime])
a = (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)
open(O + 'detail', 'wb').write(cv2.imencode('.png', a[:, :, [2, 1, 0, 3]])[1].tobytes())
# 砾石、雪、岩石
g = norm(lit(noise(1.0, 6, 500), 1.1), 0.42, 0.09)
g = pebbles(np.clip(g, 0, 1), 9000, 1.4, 4.6, 1, 0.55, 0.42, 1.6)
g = pebbles(g, 260, 5, 11, 1, 0.55, 0.45)
g = norm(g, 0.5, 0.15)
sn = lit(noise(1.9, 2, 60) * 3.2 + noise(1.2, 20, 400) * 0.35, 0.55)
sn = norm(sn, 0.5, 0.11)
sp = (rng.rand(N, N) > 0.9988).astype(np.float32)
sp = cv2.GaussianBlur(sp, (0, 0), 0.7)
sn = np.clip(sn + sp / sp.max() * 0.5, 0, 1)
an = np.exp(-((np.arctan2(np.abs(fy), np.abs(fx) + 1e-6) - 0.35) ** 2) / 0.5)
rk = lit(np.abs(noise(1.45, 3, 400, an)) * -1.6 + noise(1.1, 20, 500) * 0.3, 0.9)
rk = norm(rk, 0.5, 0.15)
b = np.dstack([g, sn, rk, np.full((N, N), 1.0)])
b = (np.clip(b, 0, 1) * 255 + 0.5).astype(np.uint8)
open(O + 'detail2', 'wb').write(cv2.imencode('.png', b[:, :, [2, 1, 0, 3]])[1].tobytes())
