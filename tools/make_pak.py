# 把 assets 目录打成一个资源包 assets.pak：索引（按名字排序）+ 数据
# 用法：python3 make_pak.py assets目录 输出文件
import os, struct, sys

root, out = sys.argv[1:3]
items = []
for d, _, files in os.walk(root):
    for f in files:
        if not f.startswith('.') and not f.endswith('.md'):
            p = os.path.join(d, f)
            items.append((os.path.relpath(p, root).replace(os.sep, '/').encode(), p))
items.sort()
with open(out, 'wb') as o:
    o.write(b'HDPK' + struct.pack('<I', len(items)) + b'\0' * (64 * len(items)))
    index = []
    for name, p in items:
        while o.tell() % 16:
            o.write(b'\0')
        data = open(p, 'rb').read()
        assert len(name) < 56, name
        index.append(name.ljust(56, b'\0') + struct.pack('<2I', o.tell(), len(data)))
        o.write(data)
    o.seek(8)
    o.write(b''.join(index))
print(len(items), 'items, %.1f MB' % (os.path.getsize(out) / 1e6))
