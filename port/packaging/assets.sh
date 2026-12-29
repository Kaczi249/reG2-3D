#!/bin/sh
# reG2-3D: assets.sh <build dir> <destination folder>: the 3D models, textures and sounds for the folder the game looks in,
# its executable's: assets.pak, or the loose assets/ of a build without Python. A package without them is no package: the 3D
# view would start with no models at all, so this fails.
set -eu
if [ -f "$1/assets.pak" ]; then
    cp "$1/assets.pak" "$2/assets.pak"
    chmod 644 "$2/assets.pak"
elif [ -d "$1/assets" ]; then
    cp -R "$1/assets" "$2/assets"
else
    echo "assets.sh: no assets.pak or assets/ in $1" >&2
    exit 1
fi
