#!/bin/bash
# 在 Mac 上把 DarkFront HD.app 和它旁边的使用说明 Manual.html 装进磁盘映像。用法：make-dmg.sh "路径/DarkFront HD.app" 输出.dmg
set -euo pipefail
[ $# -eq 2 ] || { sed -n 2p "$0"; exit 1; }
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
ditto "$1" "$W/DarkFront HD.app"
M=$(dirname "$1")/Manual.html
[ ! -f "$M" ] || cp "$M" "$W/"
ln -s /Applications "$W/Applications"
rm -f "$2"
hdiutil create -volname "DarkFront HD" -srcfolder "$W" -fs HFS+ -format UDZO -imagekey zlib-level=9 "$2"
