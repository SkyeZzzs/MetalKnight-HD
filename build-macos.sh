#!/bin/bash
# 编译 macOS 版 → build/macos-arm64、build/macos-x86_64 里的 DarkFront HD.app。在 Linux 或 Mac 上都能运行
# 需要 zig 0.13（自带 macOS 头文件，不用 Xcode）、python3，和 SDL2.framework（SDL2_FRAMEWORK = 它所在的目录）
# 用法：./build-macos.sh [arm64|x86_64|all]
set -e
cd "$(dirname "$0")"
V=$(cat VERSION)
: "${SDL2_FRAMEWORK:?请设置 SDL2_FRAMEWORK = 放着 SDL2.framework 的目录}"
ZIG=${ZIG:-zig}
SRC="cpu win32 dx fs resmap patch rules fast os pak gfx snd film host_sdl scene mech portrait setup import hdmake relabel labels img up"
mkdir -p build/fw/SDL2.framework  # 有的下载包里缺少框架的符号链接，链接时用这份副本
cp "$SDL2_FRAMEWORK/SDL2.framework/Versions/A/SDL2" build/fw/SDL2.framework/SDL2
one() {
    A=$1 T=$2 MIN=$3
    O=build/macos-$A
    rm -rf "$O"
    mkdir -p "$O/obj"
    (for f in $SRC; do echo "src/$f"; done; for f in indeo4 ivi ivi_dsp; do echo "third_party/indeo4/$f"; done) |
        xargs -P "$(getconf _NPROCESSORS_ONLN)" -n 1 sh -c '"$1" cc -target "$2" -O2 -fno-sanitize=undefined -fno-strict-aliasing -w "-DVERSION=\"$3\"" -c "$5.c" -o "$4/obj/${5##*/}.o"' sh "$ZIG" "$T" "$V" "$O"
    "$ZIG" cc -target "$T" -o "$O/DarkFrontHD" "$O"/obj/*.o -F build/fw -framework SDL2 -Wl,-rpath,@executable_path/../Frameworks -Wl,-headerpad_max_install_names
    B="$O/DarkFront HD.app/Contents"
    mkdir -p "$B/MacOS" "$B/Resources" "$B/Frameworks/SDL2.framework/Versions/A/Resources"
    mv "$O/DarkFrontHD" "$B/MacOS/"
    chmod 755 "$B/MacOS/DarkFrontHD"
    python3 tools/make_pak.py assets "$B/Resources/assets.pak"
    cp packaging/macos/DarkFrontHD.icns "$B/Resources/"
    cp LICENSE THIRD_PARTY_NOTICES.md "$B/Resources/"
    sed "s/@V@/$V/g;s/@MIN@/$MIN/g" packaging/macos/Info.plist > "$B/Info.plist"
    printf 'APPL????' > "$B/PkgInfo"
    S="$SDL2_FRAMEWORK/SDL2.framework/Versions/A" F="$B/Frameworks/SDL2.framework"
    cp "$S/SDL2" "$F/Versions/A/SDL2"
    chmod 755 "$F/Versions/A/SDL2"
    for r in Info.plist License.txt default.metallib; do
        [ -f "$S/Resources/$r" ] && cp "$S/Resources/$r" "$F/Versions/A/Resources/"
    done
    ln -s A "$F/Versions/Current"
    ln -s Versions/Current/SDL2 "$F/SDL2"
    ln -s Versions/Current/Resources "$F/Resources"
    python3 tools/make_manual.py "$O/Manual.html"  # 随磁盘映像附带的使用说明
    ls -la "$B/MacOS"
}
case ${1:-all} in
    arm64) one arm64 aarch64-macos.11.0 11.0 ;;
    x86_64) one x86_64 x86_64-macos.10.13 10.13 ;;
    all) one arm64 aarch64-macos.11.0 11.0; one x86_64 x86_64-macos.10.13 10.13 ;;
esac
