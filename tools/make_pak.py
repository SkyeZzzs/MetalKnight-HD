# 把 assets 目录打成一个资源包 assets.pak：索引（按名字排序）+ 数据
# 用法：python3 make_pak.py assets目录 输出文件
import os, struct, sys

root, out = sys.argv[1:3]
items = []
translations = {}
# 把中英文对照表编译成有序索引。读取游戏的 GBK 文本即可查表，保留原来的字节长度和换行。
with open(os.path.join(root, 'x', 'font'), 'rb') as font:
    advance = struct.unpack_from('<95f', font.read(412), 32)
for d, _, files in os.walk(root):
    for f in files:
        if not f.startswith('.') and not f.endswith('.md'):
            p = os.path.join(d, f)
            name = os.path.relpath(p, root).replace(os.sep, '/').encode()
            if name not in (b'en/interface.tsv', b'en/missions.tsv', b'en/advisers.tsv'):
                items.append((name, p))
                continue
            with open(p, encoding='utf-8') as table:
                for row in table:
                    if row.startswith('#') or not row.strip():
                        continue
                    zh, en = row.rstrip().split('\t')
                    key = ''.join(zh.split()).encode('gbk')
                    assert en.isascii() and key and en, row
                    if '|' in en:
                        # 任务框内部宽 195，除标题外最多七行。只在单词之间折行。
                        title, text = en.split('|')
                        for size in (13, 12.5, 12, 11.5):
                            lines, line = [], ''
                            for word in text.split():
                                trial = (line + ' ' + word).strip()
                                if sum(advance[ord(c) - 32] for c in trial) * size > 195:
                                    lines.append(line)
                                    line = word
                                else:
                                    line = trial
                            lines.append(line)
                            if len(lines) <= 7:
                                break
                        assert len(lines) <= 7 and all(lines), row
                        en = '\n'.join([title] + lines)
                    assert translations.get(key, en) == en, row
                    translations[key] = en
if translations:
    items.append((b'en/text', None))
items.sort()
with open(out, 'wb') as o:
    o.write(b'HDPK' + struct.pack('<I', len(items)) + b'\0' * (64 * len(items)))
    index = []
    for name, p in items:
        while o.tell() % 16:
            o.write(b'\0')
        if name == b'en/text':
            data = b''.join(k + b'\0' + translations[k].encode('ascii') + b'\0' for k in sorted(translations))
        else:
            data = open(p, 'rb').read()
        assert len(name) < 56, name
        index.append(name.ljust(56, b'\0') + struct.pack('<2I', o.tell(), len(data)))
        o.write(data)
    o.seek(8)
    o.write(b''.join(index))
print(len(items), 'items, %.1f MB' % (os.path.getsize(out) / 1e6))
