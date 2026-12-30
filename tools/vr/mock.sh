#!/bin/sh
# reG2-3D: runs a build of the game with the pretended headset runtime of mock_runtime.cpp (see there), under the
# validation layer of the OpenXR loader when it is installed. Set GTA2_DIR and the hidden, silent test variables yourself.
#   sh tools/vr/mock.sh <reG23D> [its arguments]
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
out="${REG2_MOCK_OUT:-$root/build/vr-mock}"
mkdir -p "$out"
if [ ! "$out/libreg2mock.so" -nt "$root/tools/vr/mock_runtime.cpp" ]; then
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -O1 -g -shared -fPIC -fvisibility=hidden -I "$root/3rdParty/openxr" -I "$root/build/tools/vulkan-headers/include" \
        "$root/tools/vr/mock_runtime.cpp" -o "$out/libreg2mock.so" -lEGL -lGL -lvulkan
fi
printf '{"file_format_version":"1.0.0","runtime":{"name":"reG2-3D mock","library_path":"%s"}}\n' "$out/libreg2mock.so" > "$out/mock.json"
export XR_RUNTIME_JSON="$out/mock.json"
# The layer knows desktop OpenGL only, so that is what the runtime offers with it; REG2_MOCK_API=es runs without it.
if [ -z "$REG2_VR_NOLOADER" ] && [ "${REG2_MOCK_API:-gl}" = gl ] && [ -f /usr/share/openxr/1/api_layers/explicit.d/XrApiLayer_core_validation.json ]; then
    export REG2_MOCK_API=gl
    export XR_ENABLE_API_LAYERS="${XR_ENABLE_API_LAYERS-XR_APILAYER_LUNARG_core_validation}"
    export XR_CORE_VALIDATION_EXPORT_TYPE=text
    export XR_CORE_VALIDATION_FILE_NAME="$out/validation.txt"
    rm -f "$out/validation.txt"
fi
exe=$1
shift
exec "$exe" "$@"
