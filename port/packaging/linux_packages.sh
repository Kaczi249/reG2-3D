#!/bin/sh
# linux_packages.sh <build dir> <deps prefix> <out dir>: the portable Linux package, reG2-linux-<arch>.tar.gz
# reG2-3D (docs-3d/UPSTREAM-3D.md): binary name reG23D
# (i686, x86_64 or aarch64, after the build's binary): the launcher reG23D, bin/ (the game, SDL3 linked in, with OpenAL
# Soft, which it finds next to itself), its README, recomplauncher.json and the reG2 icon. glibc, OpenGL, X11, Wayland and sound come from the
# system's libraries.
set -eu
B=$1; P=$2; OUT=$3
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
# reG2-3D (docs-3d/UPSTREAM-3D.md): binary name reG23D
case $(llvm-objdump -f "$B/reG23D") in
    *'file format elf64-littleaarch64'*)
        ARCH=aarch64
        README=$HERE/linux/README-aarch64.md
        ;;
    *'file format elf64'*)
        ARCH=x86_64
        README=$HERE/linux/README-x86_64.md
        ;;
    *)
        ARCH=i686
        README=$HERE/linux/README.md
        ;;
esac

S=$T/bin
mkdir -p "$S"
# reG2-3D (docs-3d/UPSTREAM-3D.md): the built binary is reG23D
llvm-strip --strip-all -R .comment -o "$S/reG23D" "$B/reG23D"
llvm-strip --strip-unneeded -R .comment -o "$S/libopenal.so.1" "$B/libopenal.so.1"
chmod 755 "$S/reG23D"
chmod 644 "$S"/*.so.*
# The newest glibc symbol version they need: the oldest glibc they start with.
llvm-objdump -T "$S"/* | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -n 1

NAME=reG2-linux-$ARCH
D=$T/$NAME
mkdir -p "$D/licenses"
cp -a "$S" "$D/bin"
# reG2-3D (docs-3d/UPSTREAM-3D.md): the 3D models and runtime sheets beside bin/reG23D
[ -d "$B/assets" ] && cp -a "$B/assets" "$D/bin/assets"
cp "$HERE/linux/reg2" "$D/reG23D"
chmod 755 "$D/reG23D"
cp "$README" "$D/README.md"
cp "$HERE/../README.md" "$D/README-port.md"
cp "$HERE/recomplauncher.json" "$D/"
cp "$HERE/../resources/reg2_512.png" "$D/reG2.png"
cp "$P"/licenses/* "$D/licenses/"
tar -C "$T" --owner=0 --group=0 --numeric-owner -czf "$OUT/$NAME.tar.gz" "$NAME"
echo "$OUT/$NAME.tar.gz"

rm -rf "$T"
