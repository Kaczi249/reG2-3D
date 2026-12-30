#!/bin/sh
# reG2-3D: runs a Windows build of the game under Proton with the pretended headset runtime of mock_runtime.cpp, which then
# offers Vulkan only, as Proton's own OpenXR asks for it (port/vr/xr_vulkan.cpp). Set GTA2_DIR (Z:/...) and the hidden,
# silent test variables yourself.
#   PROTON=<folder with the proton script> sh tools/vr/mock_proton.sh <reG23D.exe> --vr
# The prefix is $REG2_MOCK_PREFIX, a folder outside an NTFS disk. Proton keeps no console: GTA2_LOG_FILE=Z:/... has the game's log.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
out="${REG2_MOCK_OUT:-$root/build/vr-mock}"
prefix="${REG2_MOCK_PREFIX:-${TMPDIR:-/tmp}/reg2-mock-prefix}"
mkdir -p "$out" "$prefix"
if [ ! "$out/libreg2mock.so" -nt "$root/tools/vr/mock_runtime.cpp" ]; then
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -O1 -g -shared -fPIC -fvisibility=hidden -I "$root/3rdParty/openxr" \
        -I "$root/build/tools/vulkan-headers/include" "$root/tools/vr/mock_runtime.cpp" -o "$out/libreg2mock.so" -lEGL -lGL -lvulkan
fi
printf '{"file_format_version":"1.0.0","runtime":{"name":"reG2-3D mock","library_path":"%s"}}\n' "$out/libreg2mock.so" > "$out/mock.json"
export XR_RUNTIME_JSON="$out/mock.json" REG2_MOCK_API=vk
export STEAM_COMPAT_DATA_PATH="$prefix" STEAM_COMPAT_CLIENT_INSTALL_PATH="${STEAM_COMPAT_CLIENT_INSTALL_PATH:-$HOME/.local/share/Steam}"
export VR_PATHREG_OVERRIDE="$out/none" # Proton must not start SteamVR
exec "${PROTON:-/usr/share/steam/compatibilitytools.d/proton-ge-custom}/proton" run "$@"
