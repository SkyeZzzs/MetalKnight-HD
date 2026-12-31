#!/bin/bash
# 不用鼠标的测试：按脚本操作，画面存成图片（默认放在 build/shots）
# 用法：tests/run.sh tests/first-mission.txt 数据目录
# 数据目录 = 第一次启动时准备好的文件夹（里面有 game、films、pictures.dat）。需要 Linux 版程序、Xvfb、python3 和 Pillow
set -e
[ $# -eq 2 ] || { sed -n 2,4p "$0"; exit 1; }
export MKSCRIPT=$(realpath "$1") MKSAVE=$(realpath "$2")
cd "$(dirname "$0")/.."
export MKRES=$PWD/build/linux SHOTS=${SHOTS:-$PWD/build/shots} SKIP=${SKIP:-12} SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1
if [ "${MKSCRIPT##*/}" = drag.txt ]; then
    export WIN=1280x720 HZ=${HZ:-75} PRE=${PRE:-3} FIXTIME=1767100000
fi
mkdir -p "$SHOTS"
xvfb-run -a -s "-screen 0 1920x1080x24" build/linux/darkfront-hd
if [ "${MKSCRIPT##*/}" = drag.txt ]; then
    python3 tests/check-pointer.py "$SHOTS"
fi
python3 - "$SHOTS" <<'P'
import glob, os, sys
from PIL import Image

for f in sorted(glob.glob(sys.argv[1] + "/*.ppm")):
    Image.open(f).save(f[:-3] + "png")
    os.remove(f)
    print(f[:-3] + "png")
P
