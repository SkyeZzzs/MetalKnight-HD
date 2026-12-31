# 小按钮上重写文字用的字形：思源黑体（Noto Sans CJK SC Black，OFL 1.1）→ 灰度图，放进资源包的 x/labels
# 用法：python3 make_labels.py NotoSansCJK-Black.ttc 输出文件
import sys, io, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont

CHARS = '主储入出创删加单取回始存定度建开戏新显消游界确示菜读返进退选重除面项'
N = 96
font = ImageFont.truetype(sys.argv[1], 200, index=2)
rows = []
for ch in CHARS:
    g = Image.new('L', (260, 300), 0)
    ImageDraw.Draw(g).text((30, 0), ch, font=font, fill=255)
    a = np.asarray(g)
    ys = np.nonzero(a.max(1) > 127)[0]
    cy = int((ys.min() + ys.max()) / 2)
    rows.append(np.asarray(Image.fromarray(a[cy - 95 : cy + 95, 35:225]).resize((N, N), Image.BOX)))
b = io.BytesIO()
Image.fromarray(np.vstack(rows)).save(b, 'PNG', optimize=True)
out = struct.pack('<2I', len(CHARS), N) + struct.pack('<%dH' % len(CHARS), *[ord(c) for c in CHARS]) + b.getvalue()
open(sys.argv[2], 'wb').write(out)
print(len(CHARS), 'characters', len(out), 'bytes')
