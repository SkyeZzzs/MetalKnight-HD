# 用法：python3 make_font.py NotoSansSC-SemiBold.ttf
# 高清字库：GB2312 全部汉字与符号 + ASCII，做成距离场（任意放大都清晰）
import numpy as np, cv2, struct, io, os, sys
from PIL import Image, ImageDraw, ImageFont

F = sys.argv[1]
EM, PAD, S = 36, 5, 4
CELL = EM + 2 * PAD
COLS = 88
f = ImageFont.truetype(F, EM * S)
ch = [chr(c) for c in range(0x20, 0x7F)]
for hi in list(range(0xA1, 0xAA)) + list(range(0xB0, 0xF8)):
    for lo in range(0xA1, 0xFF):
        try:
            ch.append(bytes([hi, lo]).decode('gb2312'))
        except Exception:
            ch.append('')
R = (len(ch) + COLS - 1) // COLS
A = np.zeros((R * CELL, COLS * CELL), np.uint8)
adv = []
bb = [(0, 0, 0, 0)] * 95
for i, c in enumerate(ch):
    if i < 95:
        adv.append(f.getlength(c) / S / EM)
    if not c or c == ' ' or c == '\u3000':
        continue
    im = Image.new('L', (CELL * S, CELL * S), 0)
    d = ImageDraw.Draw(im)
    w = f.getlength(c)
    x = PAD * S + ((EM * S - w) / 2 if i >= 95 else 0)
    d.text((x, PAD * S + 0.88 * EM * S), c, font=f, fill=255, anchor='ls')
    m = np.array(im) > 127
    if not m.any():
        continue
    if i < 95:
        ys, xs = np.nonzero(m)
        bb[i] = tuple((v / S - PAD) / EM for v in (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
    a = cv2.distanceTransform(m.astype(np.uint8), cv2.DIST_L2, 5) - cv2.distanceTransform((~m).astype(np.uint8), cv2.DIST_L2, 5)
    a = cv2.resize(a, (CELL, CELL), interpolation=cv2.INTER_AREA) / S
    A[i // COLS * CELL : (i // COLS + 1) * CELL, i % COLS * CELL : (i % COLS + 1) * CELL] = np.clip(
        127.5 + a / PAD * 127.5, 0, 255
    ).astype(np.uint8)
b = io.BytesIO()
Image.fromarray(A).save(b, 'PNG', optimize=True)
z = (
    struct.pack('<8I', CELL, EM, PAD, COLS, len(ch), R, 0, 0)
    + struct.pack('<95f', *adv)
    + struct.pack('<380f', *[v for q in bb for v in q])
    + b.getvalue()
)
open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'x', 'font'), 'wb').write(z)
print(A.shape, len(ch), '%.1f MB' % (len(z) / 1e6))
