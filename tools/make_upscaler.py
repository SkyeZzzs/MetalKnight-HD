# 放大网络的权重：realesr-general-x4v3.pth（Real-ESRGAN，BSD-3）→ assets/x/upscaler（半精度，按层顺序排列）
# 用法：python3 make_upscaler.py realesr-general-x4v3.pth    不需要 torch
import collections
import os
import pickle
import struct
import sys
import zipfile

import numpy as np


def load(path):
    z = zipfile.ZipFile(path)
    top = z.namelist()[0].split("/")[0]

    class Reader(pickle.Unpickler):
        def find_class(self, module, name):
            if name == "_rebuild_tensor_v2":
                return lambda storage, offset, size, stride, *rest: (storage, offset, size)
            if name == "OrderedDict":
                return collections.OrderedDict
            return lambda *a, **k: (module, name)

        def persistent_load(self, pid):
            return pid

    d = Reader(z.open(top + "/data.pkl")).load()
    d = d.get("params_ema", d.get("params", d))
    out = {}
    for name, (storage, offset, size) in d.items():
        a = np.frombuffer(z.read("%s/data/%s" % (top, storage[2])), np.float32)
        n = int(np.prod(size)) if len(size) else 1
        out[name] = a[offset : offset + n].reshape(size)
    return out


net = load(sys.argv[1])
parts = []
for i in range(67):  # 偶数 = 卷积（权重、偏置），奇数 = PReLU 斜率
    parts.append(net["body.%d.weight" % i])
    if i % 2 == 0:
        parts.append(net["body.%d.bias" % i])
data = b"UPS4" + struct.pack("<3I", 32, 64, 4) + b"".join(p.astype(np.float16).tobytes() for p in parts)
here = os.path.dirname(os.path.abspath(__file__))
open(os.path.join(here, "..", "assets", "x", "upscaler"), "wb").write(data)
print(len(data), "bytes")
