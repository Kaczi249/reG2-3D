#!/usr/bin/env sh
# Builds reG2-3D releases for Linux, Windows and/or Android into the fork's own folders:
#
#   build/build-<target>     the CMake / Gradle build tree
#   release/release-<target> the runnable output: the binary (or the APKs) with the runtime libraries and the
#                            3D assets (models/ + atlases/) next to it
#   build/tools/             the toolchains and the libraries built for them (not committed, like build/ itself):
#                              llvm-mingw, deps-mingw64                 Windows (port/packaging/deps.sh mingw64)
#                              android-sdk, deps-android, jdk21          Android (port/android/deps.sh, JDK 21)
#                              gradle-home, dl                           Gradle's cache and the downloaded sources
#
#   tools/build-release.sh linux|windows|android|all
#
# Linux uses the system clang/lld, Ninja and SDL3 (the same as tools/build3d.sh). The Windows and Android
# toolchains must already be in build/tools; see docs-3d/README-3D.md ("building a release").
set -eu
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
FORK=$(dirname "$SCRIPT_DIR")
TOOLS="$FORK/build/tools"
J=$(getconf _NPROCESSORS_ONLN)
TARGET=${1:-all}

build_linux() {
    echo "[build-release] linux -> $FORK/build/build-linux, $FORK/release/release-linux"
    sh "$FORK/tools/build3d.sh"
}

build_windows() {
    echo "[build-release] windows -> $FORK/build/build-windows, $FORK/release/release-windows"
    DEPS="$TOOLS/deps-mingw64"
    RUNTIME="$FORK/release/release-windows"
    TREE="$FORK/build/build-windows"
    PATH="$TOOLS/llvm-mingw/bin:$PATH"
    export PATH
    if [ -f "$TREE/CMakeCache.txt" ] && ! grep -Fqx "CMAKE_HOME_DIRECTORY:INTERNAL=$FORK/port" "$TREE/CMakeCache.txt"; then
        echo "[build-release] $TREE was configured for another checkout; removing it"
        rm -rf "$TREE"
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

build_android() {
    echo "[build-release] android -> $FORK/build/build-android, $FORK/release/release-android"
    NDK="$TOOLS/android-sdk/ndk/29.0.14206865"
    unset ANDROID_SDK_ROOT ANDROID_NDK_ROOT || true
    export JAVA_HOME="$TOOLS/jdk21" ANDROID_HOME="$TOOLS/android-sdk" ANDROID_NDK_HOME="$NDK"
    export GRADLE_USER_HOME="$TOOLS/gradle-home" REG2_ANDROID_BUILD_DIR="$FORK/build/build-android"
    PATH="$JAVA_HOME/bin:$PATH"
    export PATH
    (cd "$FORK/port/android" && ./gradlew -I "$FORK/tools/android-build-dir.gradle" \
        -Preg2.deps="$TOOLS/deps-android" assembleDebug assembleRelease)
    mkdir -p "$FORK/release/release-android"
    cp "$FORK/build/build-android/_app/outputs/apk/debug/app-debug.apk" \
       "$FORK/release/release-android/reG2-android-debug.apk"
    cp "$FORK/build/build-android/_app/outputs/apk/release/app-release-unsigned.apk" \
       "$FORK/release/release-android/reG2-android-release-unsigned.apk"
}

case "$TARGET" in
    linux) build_linux ;;
    windows) build_windows ;;
    android) build_android ;;
    all)
        build_linux
        build_windows
        build_android
        ;;
    *)
        echo "usage: tools/build-release.sh linux|windows|android|all" >&2
        exit 2
        ;;
esac
