#!/usr/bin/env sh
# Builds reG2-3D releases for Linux, Windows and/or Android into the fork's own folders:
#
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
#   tools/build-release.sh linux|linux-portable|windows|android|android-debug|all
#
# linux is for this machine: it takes the C library, SDL3, libarchive and libunshield of the system it was built on and
# starts on no older one. linux-portable is the one to publish: port/packaging/ci.sh in a Debian container (podman or
# docker) against Debian 11's libraries, the tarball and the AppImage, in release/release-linux-portable.
# Linux uses the system clang/lld, Ninja and SDL3 (the same as tools/build3d.sh). The Windows and Android
# toolchains must already be in build/tools; see docs-3d/REFERENCE-3D.md ("building a release").
set -eu
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
FORK=$(dirname "$SCRIPT_DIR")
TOOLS="$FORK/build/tools"
J=$(getconf _NPROCESSORS_ONLN)
TARGET=${1:-all}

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
        echo "[build-release] llvm-mingw for the Windows host -> $DIR"
        sh "$FORK/port/packaging/fetch.sh" "$TOOLS/dl" "$LLVM_ARCHIVE_WIN"
        PY=python
        command -v python > /dev/null || PY=python3
        "$PY" -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' \
            "$TOOLS/dl/$LLVM_ARCHIVE_WIN" "$TMP"
    else
        echo "[build-release] llvm-mingw for the Linux host -> $DIR"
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

build_linux() {
    if host_is_windows; then
        echo "[build-release] the linux target needs a Linux host (on Windows use: build-release.sh windows)" >&2
        return 1
    fi
    echo "[build-release] linux -> $FORK/build/build-linux, $FORK/release/release-linux"
    sh "$FORK/tools/build3d.sh"
}

build_linux_portable() {
    RUN=$(command -v podman || command -v docker) || {
        echo "[build-release] linux-portable needs podman or docker" >&2
        return 1
    }
    OUT="$FORK/release/release-linux-portable"
    WORK="$FORK/build/build-linux-portable"
    echo "[build-release] linux-portable -> $WORK, $OUT"
    # The work folder stays inside the container: the Debian system root has file names (Dpkg::...) an NTFS or exFAT
    # checkout refuses. The downloads and the packages alone are outside.
    rm -rf "$WORK/out"
    mkdir -p "$WORK/dl" "$WORK/out" "$OUT"
    "$RUN" run --rm -e GTA2_VERSION="${GTA2_VERSION:-}" -e GTA2_COMMIT="$(git -C "$FORK" rev-parse HEAD)" \
        -v "$FORK:/src:ro" -v "$WORK/dl:/work/dl" -v "$WORK/out:/pkg" -w /src docker.io/library/debian:trixie \
        sh -c 'sh port/packaging/ci.sh linux64 /work && cp /work/out/reG2-linux-x86_64.* /pkg/'
    cp "$WORK"/out/reG2-linux-x86_64.* "$OUT/"
    ls -l "$OUT"
}

build_windows() {
    echo "[build-release] windows -> $FORK/build/build-windows, $FORK/release/release-windows"
    DEPS="$TOOLS/deps-mingw64"
    RUNTIME="$FORK/release/release-windows"
    TREE="$FORK/build/build-windows"
    ensure_llvm_mingw
    PATH="$(llvm_mingw_dir)/bin:$PATH"
    # The Vulkan 3D backend (docs-3d/VULKAN-3D.md, turn 278) compiles its shaders with glslc when one is found;
    # build/tools/glslc/bin is where the Windows-host one is staged (a system glslc on Linux needs nothing here).
    if [ -d "$TOOLS/glslc/bin" ]; then
        PATH="$TOOLS/glslc/bin:$PATH"
    fi
    export PATH
    # The tree is dropped when it belonged to another checkout or to the old, host-less toolchain directory:
    # CMake caches the absolute compiler path and would keep pointing at the missing binary.
    if [ -f "$TREE/CMakeCache.txt" ]; then
        CACHED_HOME=$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$TREE/CMakeCache.txt")
        CACHED_CC=$(sed -n 's/^CMAKE_C_COMPILER:FILEPATH=//p' "$TREE/CMakeCache.txt")
        if ! same_dir "$CACHED_HOME" "$FORK/port"; then
            echo "[build-release] $TREE was configured for another checkout; removing it"
            rm -rf "$TREE"
        elif [ -n "$CACHED_CC" ] && [ ! -x "$CACHED_CC" ]; then
            echo "[build-release] $TREE points at a missing compiler ($CACHED_CC); removing it"
            rm -rf "$TREE"
        fi
    fi
    if [ ! -f "$TREE/CMakeCache.txt" ]; then
        cmake -S "$FORK/port" -B "$TREE" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
            -DCMAKE_TOOLCHAIN_FILE="$FORK/port/toolchain-mingw64-clang.cmake" \
            -DSDL3_DIR="$DEPS/lib/cmake/SDL3" -DGTA2_SETUP_DEPS_DIR="$DEPS" -DGTA2_OPENAL_DIR="$DEPS" \
            -DGTA2_WARN_SHORTEN=ON \
            -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$RUNTIME" -DREG2_RUNTIME_DIR="$RUNTIME"
    fi
    ninja -C "$TREE" -j"$J" gta2 reg2_assets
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
    echo "[build-release] no JDK 17 or newer: install one or set JAVA_HOME" >&2
    return 1
}

build_android() {
    if host_is_windows; then
        echo "[build-release] the android target needs a Linux host" >&2
        return 1
    fi
    echo "[build-release] android -> $FORK/build/build-android, $FORK/release/release-android"
    NDK="$TOOLS/android-sdk/ndk/30.0.16248370"
    unset ANDROID_SDK_ROOT ANDROID_NDK_ROOT || true
    JAVA_HOME=$(find_jdk)
    echo "[build-release] JDK $JAVA_HOME"
    export JAVA_HOME ANDROID_HOME="$TOOLS/android-sdk" ANDROID_NDK_HOME="$NDK"
    export GRADLE_USER_HOME="$TOOLS/gradle-home" REG2_ANDROID_BUILD_DIR="$FORK/build/build-android"
    PATH="$JAVA_HOME/bin:$PATH"
    export PATH
    # --no-daemon: a daemon left by another checkout that shares gradle-home keeps that checkout's SDK path, and javac then
    # finds no android.* packages once the checkout is gone.
    # android-debug: the debug APK alone, for an emulator: no release build, no signing files.
    (cd "$FORK/port/android" && ./gradlew --no-daemon -I "$FORK/tools/android/android-build-dir.gradle" \
        -Preg2.deps="$TOOLS/deps-android" $1)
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
    *)
        echo "usage: tools/build-release.sh linux|linux-portable|windows|android|android-debug|all" >&2
        exit 2
        ;;
esac
