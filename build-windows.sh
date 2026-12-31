#!/bin/bash
# 交叉编译 Windows 64 位版（Windows 7 起都能用）→ build/windows。需要 mingw-w64、python3，和 SDL2 的 mingw 开发包（SDL2_DIR）
set -e
cd "$(dirname "$0")"
V=$(cat VERSION)
: "${SDL2_DIR:?请设置 SDL2_DIR = SDL2-devel-2.x-mingw 解压后的 x86_64-w64-mingw32 目录}"
CC=${CC:-x86_64-w64-mingw32-gcc}
O=build/windows
mkdir -p $O/obj "$O/app"
python3 tools/make_pak.py assets "$O/app/assets.pak"
SRC="cpu win32 dx fs resmap patch rules fast os pak gfx snd film host_sdl scene mech portrait setup import hdmake relabel img up"
IFS=. read -r a b c <<< "$V"
sed "s/@A@/$a/g;s/@B@/$b/g;s/@C@/$c/g;s/@V@/$V/g" packaging/windows/app.rc > $O/obj/app.rc
cp packaging/windows/app.manifest packaging/windows/DarkFrontHD.ico $O/obj/
(cd $O/obj && ${CC/gcc/windres} app.rc app.o)
(for f in $SRC; do echo "src/$f"; done; for f in indeo4 ivi ivi_dsp; do echo "third_party/indeo4/$f"; done) |
    xargs -P "$(nproc)" -I{} sh -c "$CC -O2 -fno-strict-aliasing -w -DVERSION='\"$V\"' -c {}.c -o $O/obj/\$(basename {}).o"
$CC -mwindows -static-libgcc -o "$O/app/DarkFrontHD.exe" $O/obj/*.o "$SDL2_DIR/bin/SDL2.dll" -lole32 -luuid -lshell32 -Wl,--major-os-version=6,--minor-os-version=1,--major-subsystem-version=6,--minor-subsystem-version=1
${CC/gcc/strip} "$O/app/DarkFrontHD.exe"
cp "$SDL2_DIR/bin/SDL2.dll" "$O/app/"
# 文本文件换成 Windows 的换行；说明文件加 UTF-8 标记，旧版记事本才能正确显示中文
sed 's/$/\r/' LICENSE > "$O/app/LICENSE.txt"
sed 's/$/\r/' THIRD_PARTY_NOTICES.md > "$O/app/THIRD_PARTY_NOTICES.txt"
(printf '\xef\xbb\xbf'; sed 's/$/\r/' packaging/windows/README.txt) > "$O/app/README.txt"
python3 tools/make_manual.py "$O/app/Manual.html"
ls -la "$O/app"
