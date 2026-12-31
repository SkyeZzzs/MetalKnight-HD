#!/bin/bash
# 交叉编译 Windows 64 位版（Windows 7 起都能用）→ build/windows。需要 mingw-w64、python3，和 SDL2 的 mingw 开发包（SDL2_DIR）
set -e
cd "$(dirname "$0")"
V=$(cat VERSION)
: "${SDL2_DIR:?请设置 SDL2_DIR = SDL2-devel-2.x-mingw 解压后的 x86_64-w64-mingw32 目录}"
CC=${CC:-x86_64-w64-mingw32-gcc}
# 新版 MinGW 可能默认使用 UCRT。选用系统自带的 msvcrt.dll，兼容没有另装运行库的 Windows 7 SP1。
CRT=
if "$CC" -mcrtdll=msvcrt-os -x c -E - </dev/null >/dev/null 2>&1; then
    CRT=-mcrtdll=msvcrt-os
fi
O=build/windows
mkdir -p $O/obj "$O/app"
python3 tools/make_pak.py assets "$O/app/assets.pak"
SRC="cpu win32 dx fs resmap patch rules fast os pak gfx snd film host_sdl scene mech portrait setup import hdmake relabel labels img up"
IFS=. read -r a b c <<< "$V"
sed "s/@A@/$a/g;s/@B@/$b/g;s/@C@/$c/g;s/@V@/$V/g" packaging/windows/app.rc > $O/obj/app.rc
cp packaging/windows/app.manifest packaging/windows/DarkFrontHD.ico $O/obj/
(cd $O/obj && ${CC/gcc/windres} app.rc app.o)
(for f in $SRC; do echo "src/$f"; done; for f in indeo4 ivi ivi_dsp; do echo "third_party/indeo4/$f"; done) |
    xargs -P "$(getconf _NPROCESSORS_ONLN)" -I{} sh -c "$CC $CRT -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 -O2 -fno-strict-aliasing -fwrapv -w -DVERSION='\"$V\"' -c {}.c -o $O/obj/\$(basename {}).o"
$CC $CRT -mwindows -static-libgcc -o "$O/app/DarkFrontHD.exe" $O/obj/*.o "$SDL2_DIR/bin/SDL2.dll" -lole32 -luuid -lshell32 -Wl,--major-os-version=6,--minor-os-version=1,--major-subsystem-version=6,--minor-subsystem-version=1
if ${CC/gcc/objdump} -p "$O/app/DarkFrontHD.exe" | grep -qiE 'DLL Name:.*(api-ms-win-crt|ucrtbase|libgcc|libwinpthread)'; then
    echo '请使用带有 msvcrt-os 的 MinGW 编译器，避免额外的运行库依赖。' >&2
    exit 1
fi
${CC/gcc/strip} "$O/app/DarkFrontHD.exe"
cp "$SDL2_DIR/bin/SDL2.dll" "$O/app/"
# 文本文件换成 Windows 的换行；说明文件加 UTF-8 标记，旧版记事本才能正确显示中文
awk '{printf "%s\r\n", $0}' LICENSE > "$O/app/LICENSE.txt"
awk '{printf "%s\r\n", $0}' THIRD_PARTY_NOTICES.md > "$O/app/THIRD_PARTY_NOTICES.txt"
(printf '\xef\xbb\xbf'; awk '{printf "%s\r\n", $0}' packaging/windows/README.txt) > "$O/app/README.txt"
python3 tools/make_manual.py "$O/app/Manual.html"
# 可选的完整包使用同一份清单安装和卸载，用户另放的文件一律保留。
if [ -n "${COMPLETE_DATA:-}" ]; then
    python3 - "$COMPLETE_DATA" <<'PY'
from pathlib import Path
import re, sys
root = Path(sys.argv[1]).resolve(strict=True)
files = [Path('hd.pak'), Path('hd2.pak')]
for folder in ['game', 'music', 'films']:
    files.extend(sorted(p.relative_to(root) for p in (root / folder).rglob('*') if p.is_file()))
assert {p.name for p in files if p.parent.name == 'films'} == {'gen0.mpg', 'a0.mpg', 'b0.mpg', 'c0.mpg'}
assert Path('game/mk.exe') in files and (root / 'game/mk.exe').stat().st_size == 887296
assert all(re.fullmatch(r'[A-Za-z0-9_/.-]+', str(p)) and (root / p).is_file() and not (root / p).is_symlink() for p in files)
with open('build/windows/complete.nsh', 'w', encoding='utf-8') as out:
    print('!macro InstallData', file=out)
    directory = None
    for p in files:
        if p.parent != directory:
            directory = p.parent
            suffix = '' if str(directory) == '.' else '\\' + str(directory).replace('/', '\\')
            print('  SetOutPath "$INSTDIR' + suffix + '"', file=out)
        print('  File "' + str(root / p).replace('$', '$$') + '"', file=out)
    print('  SetOutPath "$INSTDIR"\n!macroend\n!macro RemoveData', file=out)
    for p in files:
        print('  Delete "$INSTDIR\\' + str(p).replace('/', '\\') + '"', file=out)
    for p in sorted({p.parent for p in files if str(p.parent) != '.'}, reverse=True):
        print('  RMDir "$INSTDIR\\' + str(p).replace('/', '\\') + '"', file=out)
    print('!macroend', file=out)
PY
fi
ls -la "$O/app"
