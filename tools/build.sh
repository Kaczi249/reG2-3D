#!/usr/bin/env sh
# Builds reG2-3D for Linux, Windows and Android: the one build script of the fork. Every path is derived from where
# this script sits, so the checkout can be moved.
#
#   tools/build.sh [linux|linux-portable|windows|android|android-debug|all] [options]
#
#   linux           (the default on Linux) for this machine: it takes the C library, SDL3, libarchive and libunshield of
#                   the system it was built on and starts on no older one
#   linux-portable  the one to publish: port/packaging/ci.sh in a Debian container (podman or docker) against
#                   Debian 11's libraries, the tarball and the AppImage
#   windows         (the default on Windows) with llvm-mingw, from Linux or from Git Bash
#   android         the APKs, with Gradle
#   android-debug   the debug APK alone, for an emulator
#   all             linux, windows and android; on a Windows host windows alone
#
# Options, for linux and windows:
#   --clean         remove the CMake tree and the runtime folder first
#   --target T      one CMake target (gta2: the binary, reg2_assets: assets.pak) instead of both
#   --build-dir D   another runtime folder (default: release/release-<target>)
#   --cmake-dir D   another CMake tree (default: build/build-<target>)
#
# The version (the start menu's corner, the update check, the packages): $GTA2_VERSION if set (0.2.0 or v0.2.0), else
# from git: 0.1.3 on the tag v0.1.3, 0.1.3-dev on a commit after it. A release is built on its tag or with the variable.
#
# The folders, all inside the fork; nothing is written into the game's data folder:
#   build/build-<target>     the CMake / Gradle build tree
#   release/release-<target> the runnable output: the binary (or the APKs) with the runtime libraries and the
#                            assets the game loads (port/stage_assets.cmake) next to it, packed into assets.pak
#                            on Linux and Windows (tools/repo/pack_assets.py); the APK holds them itself
#   build/tools/             the toolchains and the libraries built for them (not committed, like build/ itself):
#                              llvm-mingw-linux, llvm-mingw-win, deps-mingw64   Windows (port/packaging/deps.sh mingw64)
#                              android-sdk, deps-android                         Android (port/android/deps.sh); the JDK is the
#                                                                                system's, or jdk21 here without one
#                              gradle-home, dl                                   Gradle's cache and the downloaded sources
#
# Linux uses the system clang/lld, Ninja and SDL3. The Windows and Android toolchains must already be in build/tools;
# see docs-3d/REFERENCE-3D.md ("Releases for Linux, Windows and Android").
set -eu
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
FORK=$(dirname "$SCRIPT_DIR")
TOOLS="$FORK/build/tools"
J=$(getconf _NPROCESSORS_ONLN)

# First parents only: the merges bring upstream reG2's own tags. As in port/CMakeLists.txt.
version() {
    V=${GTA2_VERSION:-${REG2_VERSION:-}}
    [ -n "$V" ] || V=$(git -C "$FORK" describe --tags --first-parent --match 'v[0-9]*' 2>/dev/null) || V=0.1.0-dev
    echo "$V" | sed -E 's/^v//; s/-[0-9]+-g[0-9a-f]+$/-dev/'
}

usage() { sed -n '2,/^# The folders/{/^# The folders/d;s/^# \{0,1\}//;p;}' "$0"; }

# One checkout is used from both Linux and Windows: the llvm-mingw toolchain directory carries the host in its name
# (llvm-mingw-linux, llvm-mingw-win) and the one for the running host is unpacked on demand from build/tools/dl.
host_is_windows() {
    case "$(uname -s)" in
        MINGW*|MSYS*|CYGWIN*) return 0 ;;
        *) return 1 ;;
    esac
}

LLVM_ARCHIVE_LINUX=llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64.tar.xz
LLVM_ARCHIVE_WIN=llvm-mingw-20261215-ucrt-x86_64.zip

llvm_mingw_dir() {
    if host_is_windows; then
        echo "$TOOLS/llvm-mingw-win"
    else
        echo "$TOOLS/llvm-mingw-linux"
    fi
}

ensure_llvm_mingw() {
    DIR=$(llvm_mingw_dir)
    if [ -x "$DIR/bin/clang" ] || [ -x "$DIR/bin/clang.exe" ]; then
        return 0
    fi
    TMP="$TOOLS/.llvm-mingw-unpack"
    rm -rf "$TMP"
    mkdir -p "$TMP"
    if host_is_windows; then
        echo "[build] llvm-mingw for the Windows host -> $DIR"
        sh "$FORK/port/packaging/fetch.sh" "$TOOLS/dl" "$LLVM_ARCHIVE_WIN"
        PY=python
        command -v python > /dev/null || PY=python3
        "$PY" -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' \
            "$TOOLS/dl/$LLVM_ARCHIVE_WIN" "$TMP"
    else
        echo "[build] llvm-mingw for the Linux host -> $DIR"
        sh "$FORK/port/packaging/fetch.sh" "$TOOLS/dl" "$LLVM_ARCHIVE_LINUX"
        tar -xf "$TOOLS/dl/$LLVM_ARCHIVE_LINUX" -C "$TMP" --strip-components=1
    fi
    INNER=$(ls "$TMP")
    rm -rf "$DIR"
    mv "$TMP/$INNER" "$DIR"
    rmdir "$TMP" 2>/dev/null || true
}

dir_key() {
    (cd "$1" 2>/dev/null && (pwd -W 2>/dev/null || pwd -P)) || echo ""
}

# CMake writes CMAKE_HOME_DIRECTORY as a native path (D:/...) while the shell has /d/... under Git Bash.
same_dir() {
    A=$(dir_key "$1")
    B=$(dir_key "$2")
    [ -n "$A" ] && [ -n "$B" ] || return 1
    [ "$A" = "$B" ] && return 0
    host_is_windows || return 1
    [ "$(echo "$A" | tr 'A-Z' 'a-z')" = "$(echo "$B" | tr 'A-Z' 'a-z')" ]
}

# prepare_tree <target>: sets TREE, RUNTIME and CONFIGURE, and drops what must not be reused. The tree goes when it belonged to
# another checkout or when its compiler is gone: CMake caches both as absolute paths.
prepare_tree() {
    TREE=${CMAKE_DIR:-$FORK/build/build-$1}
    RUNTIME=${RUNTIME_DIR:-$FORK/release/release-$1}
    echo "[build] $1 $VERSION -> $TREE, $RUNTIME"
    if [ "$CLEAN" = 1 ]; then
        rm -rf "$TREE" "$RUNTIME"
    fi
    if [ -f "$TREE/CMakeCache.txt" ]; then
        CACHED_HOME=$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$TREE/CMakeCache.txt")
        CACHED_CC=$(sed -n 's/^CMAKE_C_COMPILER:[A-Z]*=//p' "$TREE/CMakeCache.txt")
        if ! same_dir "$CACHED_HOME" "$FORK/port"; then
            echo "[build] $TREE was configured for another checkout; removing it"
            rm -rf "$TREE"
        elif [ -n "$CACHED_CC" ] && [ ! -x "$CACHED_CC" ] && ! command -v "$CACHED_CC" > /dev/null; then
            echo "[build] $TREE points at a missing compiler ($CACHED_CC); removing it"
            rm -rf "$TREE"
        fi
    fi
    # A tree is configured when it is new, when it writes to another runtime folder than the one asked for, or when it
    # keeps another version or has no update check.
    CONFIGURE=1
    if [ -f "$TREE/CMakeCache.txt" ] &&
        same_dir "$(sed -n 's/^REG2_RUNTIME_DIR:[A-Z]*=//p' "$TREE/CMakeCache.txt")" "$RUNTIME" &&
        grep -qxF "GTA2_VERSION:STRING=$VERSION" "$TREE/CMakeCache.txt" &&
        grep -qx 'GTA2_UPDATE_CHECK:BOOL=ON' "$TREE/CMakeCache.txt"; then
        CONFIGURE=0
    fi
}

build_linux() {
    if host_is_windows; then
        echo "[build] the linux target needs a Linux host (on Windows use: build.sh windows)" >&2
        return 1
    fi
    prepare_tree linux
    if [ "$CONFIGURE" = 1 ]; then
        cmake -S "$FORK/port" -B "$TREE" -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_TOOLCHAIN_FILE="$FORK/port/toolchain-linux64-clang.cmake" \
            -DGTA2_VERSION="$VERSION" -DGTA2_UPDATE_CHECK=ON \
            -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$RUNTIME" -DCMAKE_LIBRARY_OUTPUT_DIRECTORY="$RUNTIME" \
            -DREG2_RUNTIME_DIR="$RUNTIME"
    fi
    # shellcheck disable=SC2086 # a list of targets
    ninja -C "$TREE" -j"$J" $CMAKE_TARGETS
    echo "[build] $RUNTIME/reG23D"
}

build_linux_portable() {
    RUN=$(command -v podman || command -v docker) || {
        echo "[build] linux-portable needs podman or docker" >&2
        return 1
    }
    OUT="$FORK/release/release-linux-portable"
    WORK="$FORK/build/build-linux-portable"
    echo "[build] linux-portable -> $WORK, $OUT"
    # The work folder stays inside the container: the Debian system root has file names (Dpkg::...) an NTFS or exFAT
    # checkout refuses. The downloads and the packages alone are outside.
    rm -rf "$WORK/out"
    mkdir -p "$WORK/dl" "$WORK/out" "$OUT"
    "$RUN" run --rm -e GTA2_VERSION="$VERSION" -e GTA2_COMMIT="$(git -C "$FORK" rev-parse HEAD)" \
        -v "$FORK:/src:ro" -v "$WORK/dl:/work/dl" -v "$WORK/out:/pkg" -w /src docker.io/library/debian:trixie \
        sh -c 'sh port/packaging/ci.sh linux64 /work && cp /work/out/reG2-linux-x86_64.* /pkg/'
    cp "$WORK"/out/reG2-linux-x86_64.* "$OUT/"
    ls -l "$OUT"
}

build_windows() {
    DEPS="$TOOLS/deps-mingw64"
    ensure_llvm_mingw
    PATH="$(llvm_mingw_dir)/bin:$PATH"
    # The Vulkan 3D backend (docs-3d/VULKAN-3D.md, turn 278) compiles its shaders with glslc when one is found;
    # build/tools/glslc/bin is where the Windows-host one is staged (a system glslc on Linux needs nothing here).
    if [ -d "$TOOLS/glslc/bin" ]; then
        PATH="$TOOLS/glslc/bin:$PATH"
    fi
    export PATH
    prepare_tree windows
    if [ "$CONFIGURE" = 1 ]; then
        cmake -S "$FORK/port" -B "$TREE" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
            -DCMAKE_TOOLCHAIN_FILE="$FORK/port/toolchain-mingw64-clang.cmake" \
            -DSDL3_DIR="$DEPS/lib/cmake/SDL3" -DGTA2_SETUP_DEPS_DIR="$DEPS" -DGTA2_OPENAL_DIR="$DEPS" \
            -DGTA2_WARN_SHORTEN=ON -DGTA2_VERSION="$VERSION" -DGTA2_UPDATE_CHECK=ON \
            -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$RUNTIME" -DREG2_RUNTIME_DIR="$RUNTIME"
    fi
    # shellcheck disable=SC2086 # a list of targets
    ninja -C "$TREE" -j"$J" $CMAKE_TARGETS
    # The assets alone: there may be no exe yet, and one that is there is stripped already.
    case " $CMAKE_TARGETS " in *" gta2 "*) ;; *) return 0 ;; esac
    # The debug symbols stay in the build tree; the release exe is the stripped one, as in the zip package.
    cp "$RUNTIME/reG23D.exe" "$TREE/reG23D-x64-symbols.exe"
    llvm-strip --strip-debug -o "$RUNTIME/reG23D.exe" "$TREE/reG23D-x64-symbols.exe"
    cp "$DEPS/bin/OpenAL32.dll" "$RUNTIME/OpenAL32.dll"
    if [ -f "$DEPS/bin/libEGL.dll" ]; then
        cp "$DEPS/bin/libEGL.dll" "$DEPS/bin/libGLESv2.dll" "$RUNTIME/"
    fi
    cp "$FORK/port/README.md" "$FORK/port/packaging/recomplauncher.json" "$RUNTIME/"
    rm -rf "$RUNTIME/licenses"
    cp -r "$DEPS/licenses" "$RUNTIME/licenses"
    echo "[build] $RUNTIME/reG23D.exe"
}

# The JDK Gradle runs on: $JAVA_HOME, the system's (17 or newer), else the one in build/tools/jdk21.
find_jdk() {
    if [ -n "${JAVA_HOME:-}" ] && [ -x "$JAVA_HOME/bin/javac" ]; then
        echo "$JAVA_HOME"
        return 0
    fi
    if JAVAC=$(command -v javac 2>/dev/null); then
        MAJOR=$("$JAVAC" -version 2>&1 | sed -n 's/^javac \([0-9]*\).*/\1/p')
        if [ "${MAJOR:-0}" -ge 17 ]; then
            dirname "$(dirname "$(readlink -f "$JAVAC")")"
            return 0
        fi
    fi
    if [ -x "$TOOLS/jdk21/bin/javac" ]; then
        echo "$TOOLS/jdk21"
        return 0
    fi
    echo "[build] no JDK 17 or newer: install one or set JAVA_HOME" >&2
    return 1
}

build_android() {
    if host_is_windows; then
        echo "[build] the android target needs a Linux host" >&2
        return 1
    fi
    echo "[build] android $VERSION -> $FORK/build/build-android, $FORK/release/release-android"
    NDK="$TOOLS/android-sdk/ndk/30.0.16248370"
    unset ANDROID_SDK_ROOT ANDROID_NDK_ROOT || true
    JAVA_HOME=$(find_jdk)
    echo "[build] JDK $JAVA_HOME"
    export JAVA_HOME ANDROID_HOME="$TOOLS/android-sdk" ANDROID_NDK_HOME="$NDK"
    export GRADLE_USER_HOME="$TOOLS/gradle-home" REG2_ANDROID_BUILD_DIR="$FORK/build/build-android"
    PATH="$JAVA_HOME/bin:$PATH"
    export PATH
    # --no-daemon: a daemon left by another checkout that shares gradle-home keeps that checkout's SDK path, and javac then
    # finds no android.* packages once the checkout is gone.
    # android-debug: the debug APK alone, for an emulator: no release build, no signing files.
    (cd "$FORK/port/android" && ./gradlew --no-daemon -I "$FORK/tools/android/android-build-dir.gradle" \
        -Preg2.deps="$TOOLS/deps-android" -Preg2.version="$VERSION" $1)
    mkdir -p "$FORK/release/release-android"
    cp "$FORK/build/build-android/_app/outputs/apk/debug/app-debug.apk" \
       "$FORK/release/release-android/reG2-android-debug.apk"
    if [ "$1" = assembleDebug ]; then
        return 0
    fi
    # A keystore (port/android/keystore.properties, tools/android/android-sign.sh keygen) or the REG2_KEYSTORE variables make
    # Gradle sign the release; without them the APK is the unsigned one.
    if [ -f "$FORK/build/build-android/_app/outputs/apk/release/app-release.apk" ]; then
        cp "$FORK/build/build-android/_app/outputs/apk/release/app-release.apk" \
           "$FORK/release/release-android/reG2-android-release.apk"
    else
        cp "$FORK/build/build-android/_app/outputs/apk/release/app-release-unsigned.apk" \
           "$FORK/release/release-android/reG2-android-release-unsigned.apk"
    fi
}

TARGET=
CLEAN=0
CMAKE_TARGETS="gta2 reg2_assets"
RUNTIME_DIR=
CMAKE_DIR=
OPTIONS=0
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --clean) CLEAN=1; OPTIONS=1; shift ;;
        --target|--build-dir|--cmake-dir)
            [ -n "${2:-}" ] || { echo "[build] $1 needs a value" >&2; exit 2; }
            case "$1" in
                --target) CMAKE_TARGETS=$2 ;;
                --build-dir) RUNTIME_DIR=$2 ;;
                --cmake-dir) CMAKE_DIR=$2 ;;
            esac
            OPTIONS=1
            shift 2 ;;
        linux|linux-portable|windows|android|android-debug|all)
            [ -z "$TARGET" ] || { echo "[build] one target at a time: $TARGET or $1 (or all)" >&2; exit 2; }
            TARGET=$1; shift ;;
        *) echo "[build] unknown argument: $1" >&2; usage >&2; exit 2 ;;
    esac
done
if [ -z "$TARGET" ]; then
    TARGET=linux
    if host_is_windows; then TARGET=windows; fi
fi
case "$TARGET" in
    linux|windows) ;;
    *) [ "$OPTIONS" = 0 ] || { echo "[build] the options are for linux and windows, not $TARGET" >&2; exit 2; } ;;
esac
# Absolute: CMake reads a relative output folder from its own build tree.
case "$RUNTIME_DIR" in ''|/*|[A-Za-z]:*) ;; *) RUNTIME_DIR=$PWD/$RUNTIME_DIR ;; esac
case "$CMAKE_DIR" in ''|/*|[A-Za-z]:*) ;; *) CMAKE_DIR=$PWD/$CMAKE_DIR ;; esac

VERSION=$(version)
case "$TARGET" in
    linux) build_linux ;;
    linux-portable) build_linux_portable ;;
    windows) build_windows ;;
    android) build_android "assembleDebug assembleRelease" ;;
    android-debug) build_android assembleDebug ;;
    all)
        if host_is_windows; then
            build_windows
        else
            build_linux
            build_windows
            build_android "assembleDebug assembleRelease"
        fi
        ;;
esac
