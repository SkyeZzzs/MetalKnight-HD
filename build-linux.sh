#!/bin/bash
# 编译 Linux 版（开发、测试用）→ build/linux/darkfront-hd。需要 gcc、SDL2（libsdl2-dev 或同名运行库）、python3
set -e
cd "$(dirname "$0")"
V=$(cat VERSION)
mkdir -p build/linux
python3 tools/make_pak.py assets build/linux/assets.pak
SRC="cpu win32 dx fs resmap patch rules fast os pak gfx snd film host_sdl scene mech portrait setup import hdmake relabel labels img up"
for f in $SRC; do echo "src/$f.c"; done > build/linux/src.txt
gcc -O2 -fno-strict-aliasing -w -DVERSION="\"$V\"" $(cat build/linux/src.txt) \
    third_party/indeo4/indeo4.c third_party/indeo4/ivi.c third_party/indeo4/ivi_dsp.c \
    -o build/linux/darkfront-hd ${SDL2_LIB:--lSDL2} -lm
ls -la build/linux/darkfront-hd
