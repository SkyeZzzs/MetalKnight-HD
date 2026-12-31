#!/bin/bash
# 用您自己的 Apple 开发者证书签名并公证（在 Mac 上运行，需要 Xcode 命令行工具）。说明见 docs/SIGNING.md
# 用法：sign-and-notarize.sh "Developer ID Application: 名字 (TEAMID)" 钥匙串里的凭据名 文件.dmg
set -euo pipefail
[ $# -eq 3 ] || { sed -n 2,3p "$0"; exit 1; }
ID=$1 PROFILE=$2 DMG=$3
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d)
trap 'hdiutil detach "$W/mnt" -quiet 2>/dev/null || true; rm -rf "$W"' EXIT
mkdir "$W/mnt" "$W/new"
hdiutil attach "$DMG" -nobrowse -readonly -mountpoint "$W/mnt" -quiet
ditto "$W/mnt/DarkFront HD.app" "$W/new/DarkFront HD.app"
cp -R "$W/mnt/.background" "$W/mnt/.DS_Store" "$W/mnt/Manual.html" "$W/new/" 2>/dev/null || true  # 窗口的背景和图标位置、使用说明
ln -s /Applications "$W/new/Applications"
hdiutil detach "$W/mnt" -quiet
A="$W/new/DarkFront HD.app"
codesign --force --timestamp --options runtime -s "$ID" "$A/Contents/Frameworks/SDL2.framework/Versions/A"
codesign --force --timestamp --options runtime --entitlements "$HERE/entitlements.plist" -s "$ID" "$A"
codesign --verify --deep --strict --verbose=2 "$A"
hdiutil create -volname "DarkFront HD" -srcfolder "$W/new" -fs HFS+ -format UDZO -imagekey zlib-level=9 "$W/signed.dmg"
codesign --force --timestamp -s "$ID" "$W/signed.dmg"
xcrun notarytool submit "$W/signed.dmg" --keychain-profile "$PROFILE" --wait
xcrun stapler staple "$W/signed.dmg"
mv "$W/signed.dmg" "$DMG"
spctl --assess --type open --context context:primary-signature --verbose=2 "$DMG"
echo "finished: $DMG"
