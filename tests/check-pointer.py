"""检查 tests/drag.txt 生成的原始 PPM 画面。只使用 Python 标准库。"""

import sys
from pathlib import Path


# 1. 从实际截图读取像素，用逻辑窗口的按下坐标独立计算目标像素
def frame(name, width=1280, height=720):
    with (Path(sys.argv[1]) / (name + ".ppm")).open("rb") as f:
        assert f.readline().strip() == b"P6", name
        w, h = map(int, f.readline().split())
        assert f.readline().strip() == b"255", name
        rgb = f.read()
    # 分数倍缩放可能把奇数高度取整到相邻偶数，仍按截图的实际宽高分别计算。
    assert len(rgb) == w * h * 3 and abs(w * height - h * width) <= width, (name, w, h)

    def pixel(x, y):
        i = 3 * (y * w + x)
        return rgb[i:i + 3]

    return w, h, pixel


# 2. 抬起、按住、慢拖、快拖、反向拖动以及镜头还在缩放时，箭头尖端和框角应重合
for name in ("anchor", "still", "slow", "forward", "reverse", "zoomStart", "zoomHold", "zoomEnd"):
    w, h, pixel = frame(name)
    dx = -1 if name == "reverse" else 1
    x, y = (479, 295) if dx == -1 else (239, 193)
    x = (x * w + 640) // 1280
    y = (y * h + 360) // 720
    tip = pixel(x, y)
    if name in ("anchor", "still"):
        red, green, blue = tip
        assert blue > green + 8 and blue > red + 16, (name, x, y, tip)
        assert pixel(x - 1, y)[2] < blue and pixel(x, y - 1)[2] < blue, (name, "tip", x, y)
    else:
        assert all(186 <= c <= 190 for c in tip), (name, x, y, tip)
        assert pixel(x + 3 * dx, y) == pixel(x, y + 3 * dx) == tip, (name, "corner", x, y)
        assert pixel(x - dx, y) != tip and pixel(x, y - dx) != tip, (name, "edge", x, y)
    print(name, w, h, "OK", x, y)


# 3. 检查松开后的绿色血条。正反向框选同一对机甲，窗口缩小后单击只选中左边一台
for name in ("pair", "reversed", "resized", "released"):
    w, h, pixel = frame(name, 960, 540) if name == "resized" else frame(name)
    bars = []
    for y in range(h // 5, h * 3 // 10):
        row = []
        run = 0
        for x in range(w // 6, w // 2):
            red, green, blue = pixel(x, y)
            if green > 100 and green > 2 * red and green > 3 * blue:
                run += 1
            else:
                if run >= w // 50:
                    row.append((x - run // 2) / w)
                run = 0
        if len(row) > len(bars):
            bars = row
    assert len(bars) == (1 if name == "resized" else 2), (name, bars)
    assert .20 < bars[0] < .28 and (len(bars) == 1 or .30 < bars[1] < .44), (name, bars)
    print(name, "OK", len(bars), "selected")
