#!/usr/bin/env sh
# Builds reG2-3D on Linux (clang + lld + Ninja) with no paths baked in: everything is derived from where this script
# sits, so the checkout can be moved.
#
#   reG2-3D/tools/build3d.sh                # build tree reG2-3D/build/build-linux, runtime reG2-3D/release/release-linux
#   reG2-3D/tools/build3d.sh --build-dir D  # another runtime folder (default: reG2-3D/release/release-linux)
#   reG2-3D/tools/build3d.sh --cmake-dir D  # another CMake build tree (default: reG2-3D/build/build-linux)
#   reG2-3D/tools/build3d.sh --clean        # remove both the CMake tree and the runtime folder first
#   reG2-3D/tools/build3d.sh --target gta2  # a single target instead of the default set
#
# The runtime folder holds only what the game needs: reG23D, any runtime libraries the build copies beside it, and the
# assets packed into assets.pak (only what the game loads: port/stage_assets.cmake, tools/repo/pack_assets.py). CMake's cache, headers, static libraries and object files stay in the separate
# CMake tree. Both live inside reG2-3D, so the folder above the fork holds nothing but the code and the game's data;
# nothing is written into the game's data folder at any point.
set -e

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
FORK=$(dirname "$SCRIPT_DIR")
ROOT=$(dirname "$FORK")
RUNTIME_DIR="$FORK/release/release-linux"
CMAKE_DIR="$FORK/build/build-linux"
TARGETS="gta2 reg2_assets"
CLEAN=0

while [ $# -gt 0 ]; do
    case "$1" in
        --build-dir) RUNTIME_DIR="$2"; shift 2 ;;
        --cmake-dir) CMAKE_DIR="$2"; shift 2 ;;
        --target) TARGETS="$2"; shift 2 ;;
        --clean) CLEAN=1; shift ;;
        -h|--help) sed -n '2,12p' "$0"; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

if [ "$CLEAN" = "1" ]; then
    rm -rf "$CMAKE_DIR" "$RUNTIME_DIR"
fi

if [ -f "$CMAKE_DIR/CMakeCache.txt" ] && ! grep -Fqx "CMAKE_HOME_DIRECTORY:INTERNAL=$FORK/port" "$CMAKE_DIR/CMakeCache.txt"; then
    echo "[build3d] $CMAKE_DIR was configured for another checkout; removing it"
    rm -rf "$CMAKE_DIR"
fi

if [ ! -f "$CMAKE_DIR/CMakeCache.txt" ]; then
    echo "[build3d] configure -> $CMAKE_DIR (runtime $RUNTIME_DIR)"
    cmake -S "$FORK/port" -B "$CMAKE_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release \
          -DCMAKE_TOOLCHAIN_FILE="$FORK/port/toolchain-linux64-clang.cmake" -DGTA2_UPDATE_CHECK=OFF \
          -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$RUNTIME_DIR" \
          -DCMAKE_LIBRARY_OUTPUT_DIRECTORY="$RUNTIME_DIR" \
          -DREG2_RUNTIME_DIR="$RUNTIME_DIR"
fi

for target in $TARGETS; do
    echo "[build3d] build $target"
    cmake --build "$CMAKE_DIR" --target "$target" -j "$(nproc)"
done

# A runtime folder left over from the old in-place CMake build: drop its build intermediates so only the binary,
# runtime libraries and assets remain.
if [ -d "$RUNTIME_DIR" ]; then
    rm -rf "$RUNTIME_DIR/CMakeFiles"
    rm -f "$RUNTIME_DIR/CMakeCache.txt" "$RUNTIME_DIR/build.ninja" "$RUNTIME_DIR/cmake_install.cmake" \
          "$RUNTIME_DIR/CTestTestfile.cmake" "$RUNTIME_DIR/.ninja_deps" "$RUNTIME_DIR/.ninja_log" \
          "$RUNTIME_DIR/reg2_commit.h" "$RUNTIME_DIR/reg2_version.h" "$RUNTIME_DIR/translations.list" \
          "$RUNTIME_DIR/libbink.a" "$RUNTIME_DIR/libenet.a" "$RUNTIME_DIR/libgta2gl.a" "$RUNTIME_DIR/libgta2setup.a"
    if { [ -d "$RUNTIME_DIR/assets" ] || [ -f "$RUNTIME_DIR/assets.pak" ]; } && [ -d "$RUNTIME_DIR/addons" ]; then
        rm -rf "$RUNTIME_DIR/addons"
    fi
fi

echo "[build3d] $RUNTIME_DIR/reG23D"
