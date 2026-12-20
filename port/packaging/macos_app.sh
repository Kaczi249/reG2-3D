#!/bin/sh
# reG2-3D (docs-3d/UPSTREAM-3D.md): binary name reG23D
# macos_app.sh <build dir> <deps prefix> <out dir>: reG2-macos-universal.zip, with the build's universal reG23D.app as reG2.app
# (SDL3 and OpenAL Soft in Contents/Frameworks), recomplauncher.json, the port's README and the libraries' licences
# at its top. The app is signed ad hoc only: not notarized, so Gatekeeper asks before the first start.
set -eu
B=$1; P=$2; OUT=$3
HERE=$(cd "$(dirname "$0")" && pwd)
# reG2-3D (docs-3d/UPSTREAM-3D.md): binary name reG23D
APP=$B/reG23D.app
T=$(mktemp -d)

# The icon, from the 1024 px master.
I=$T/reG2.iconset
mkdir -p "$I"
for s in 16 32 128 256 512; do
    sips -z $s $s "$HERE/../resources/reg2_1024.png" --out "$I/icon_${s}x${s}.png" > /dev/null
    sips -z $((s * 2)) $((s * 2)) "$HERE/../resources/reg2_1024.png" --out "$I/icon_${s}x${s}@2x.png" > /dev/null
done
mkdir -p "$APP/Contents/Resources"
iconutil -c icns -o "$APP/Contents/Resources/reG2.icns" "$I"
# reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D models and runtime sheets next to the executable inside the bundle
[ -d "$B/assets" ] && cp -R "$B/assets" "$APP/Contents/MacOS/assets"

otool -L "$APP/Contents/MacOS/reG23D" "$APP"/Contents/Frameworks/*.dylib
for f in "$APP/Contents/MacOS/reG23D" "$APP"/Contents/Frameworks/*.dylib; do
    lipo -info "$f"
    lipo "$f" -verify_arch arm64 x86_64
done
codesign --force --deep --sign - "$APP"

D=$T/reG2
mkdir -p "$D"
cp -R "$APP" "$D/reG2.app"
cp "$HERE/../README.md" "$D/README.md"
cp "$HERE/recomplauncher.json" "$D/"
cp -R "$P/licenses" "$D/"
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
rm -f "$OUT/reG2-macos-universal.zip"
# ditto keeps the app's links and signature; without --keepParent the folder's contents are the zip's top.
ditto -c -k "$D" "$OUT/reG2-macos-universal.zip"
rm -rf "$T"
echo "$OUT/reG2-macos-universal.zip"
