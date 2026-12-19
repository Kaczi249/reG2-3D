# Turns the SPIR-V binaries the build's glslc step produced into one C++ header of word arrays (turn 278).
#
#   cmake -DOUT=<header> "-DSHADERS=SkyVert=<path>;SkyFrag=<path>" -P tools/vulkan/spv-to-header.cmake
#
# Each entry `Name=path` becomes `k<Name>Spv` (an SpvCode, see Source/3D/vk3d.cpp). The SPIR-V lives inside the
# binary so the 3D view's shaders cannot go missing next to the executable, on an APK's assets or on Windows.
if(NOT OUT OR NOT SHADERS)
    message(FATAL_ERROR "spv-to-header.cmake: OUT and SHADERS are required")
endif()
file(WRITE "${OUT}" "// Generated from Source/3D/vulkan3d/*.glsl by tools/vulkan/spv-to-header.cmake. Do not edit.\n#pragma once\n\nstruct SpvCode\n{\n    const unsigned int* mWords;\n    unsigned int mWordCount;\n};\n\n")
foreach(entry IN LISTS SHADERS)
    string(FIND "${entry}" "=" eq)
    if(eq LESS 0)
        message(FATAL_ERROR "spv-to-header.cmake: '${entry}' is not Name=path")
    endif()
    string(SUBSTRING "${entry}" 0 ${eq} name)
    math(EXPR after "${eq} + 1")
    string(SUBSTRING "${entry}" ${after} -1 path)
    file(READ "${path}" hex HEX)
    string(LENGTH "${hex}" hexlen)
    math(EXPR words "${hexlen} / 8")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])([0-9a-f][0-9a-f])([0-9a-f][0-9a-f])([0-9a-f][0-9a-f])" "0x\\4\\3\\2\\1," words_list "${hex}")
    file(APPEND "${OUT}" "static const unsigned int k${name}Words[${words}] = {${words_list}};\n")
    file(APPEND "${OUT}" "static const SpvCode k${name}Spv = {k${name}Words, ${words}u};\n\n")
endforeach()
