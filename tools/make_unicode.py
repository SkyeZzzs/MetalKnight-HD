# 字库顺序（ASCII 32..126，然后是 GB2312 的 1-9、16-87 区）→ Unicode 编码表，放进资源包的 x/unicode
import struct, sys

ch = list(range(0x20, 0x7F))
for hi in list(range(0xA1, 0xAA)) + list(range(0xB0, 0xF8)):
    for lo in range(0xA1, 0xFF):
        try:
            ch.append(ord(bytes([hi, lo]).decode('gb2312')))
        except UnicodeDecodeError:
            ch.append(0)
open(sys.argv[1], 'wb').write(struct.pack('<%dH' % len(ch), *ch))
