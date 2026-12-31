#!/bin/bash
# 免安装版：把 build/windows/app 打成 zip（先运行 build-windows.sh）
set -e
cd "$(dirname "$0")/../.."
python3 - "$(cat VERSION)" <<'P'
import os, sys, zipfile

out = "build/windows/DarkFront-HD-%s-Windows-Portable.zip" % sys.argv[1]
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for f in sorted(os.listdir("build/windows/app")):
        z.write("build/windows/app/" + f, "DarkFront HD/" + f)
print(out, os.path.getsize(out), "bytes")
P
