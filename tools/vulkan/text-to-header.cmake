# Turns GLSL source files into one C++ header of string constants (task 0 of docs-3d/VULKAN-3D.md, turn 280).
#
#   cmake -DOUT=<header> "-DFILES=Core=<path>;Camera=<path>" -P tools/vulkan/text-to-header.cmake
#
# Each entry `Name=path` becomes `PortShaderText::k<Name>` (a NUL-terminated char array). The shared GLSL lives in
# port/3D/shader as files both compilers read: the GL path embeds them through this header, the Vulkan backend
# compiles the same files to SPIR-V.
if(NOT OUT OR NOT FILES)
    message(FATAL_ERROR "text-to-header.cmake: OUT and FILES are required")
endif()
file(WRITE "${OUT}" "// Generated from port/3D/shader/*.glsl by tools/vulkan/text-to-header.cmake. Do not edit.\n#pragma once\n\nnamespace PortShaderText\n{\n")
foreach(entry IN LISTS FILES)
    string(FIND "${entry}" "=" eq)
    if(eq LESS 0)
        message(FATAL_ERROR "text-to-header.cmake: '${entry}' is not Name=path")
    endif()
    string(SUBSTRING "${entry}" 0 ${eq} name)
    math(EXPR after "${eq} + 1")
    string(SUBSTRING "${entry}" ${after} -1 path)
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "text-to-header.cmake: '${path}' does not exist")
    endif()
    file(READ "${path}" text)
    # Turn 1032: the #include lines are the Vulkan side's (glslc reads them), in a branch OpenGL skips. The compiler of
    # the Mali GPUs reads the skipped branch too and refuses the quotes: no models and no sprites on those phones.
    string(REGEX REPLACE "(^|\n)[ \t]*#include[^\n]*" "\\1" text "${text}")
    string(REPLACE "\\" "\\\\" text "${text}")
    string(REPLACE "\"" "\\\"" text "${text}")
    string(REPLACE "\n" "\\n\"\n\"" text "${text}")
    file(APPEND "${OUT}" "static const char k${name}[] =\n\"${text}\";\n\n")
endforeach()
file(APPEND "${OUT}" "} // namespace PortShaderText\n")
