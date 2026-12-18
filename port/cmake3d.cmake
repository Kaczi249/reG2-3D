# reG2-3D — everything the 3D view adds to the port's build.
#
# Included from port/CMakeLists.txt by a single line at the end, so upstream's build script stays byte-identical to
# the fork's apart from that line (the ledger is docs-3d/UPSTREAM-3D.md). Nothing here is needed for the 2D game:
# drop this file and the include line and upstream builds unchanged.

# All of our own source files live in Source/3D (docs-3d/UPSTREAM-3D.md): the frame, the bake of the level, the
# renderer side (models, world, passes, shaders, sprites) and the 3D-only helpers. They are added with
# target_sources() instead of listing them in upstream's add_executable calls, so those lines stay as upstream wrote
# them.
set(RE_G2_3D_SOURCES
    ${ROOT}/Source/3D/frame3d.cpp
    ${ROOT}/Source/3D/world3d_bake.cpp
    ${ROOT}/Source/3D/debug3d.cpp
    ${ROOT}/Source/3D/lights3d.cpp
    ${ROOT}/Source/3D/maprenderer3d.cpp
    ${ROOT}/Source/3D/day_night3d.cpp
    ${ROOT}/Source/3D/lighting3d.cpp
    ${ROOT}/Source/3D/options3d.cpp
    ${ROOT}/Source/3D/tpphud.cpp
    ${ROOT}/Source/3D/testapi.cpp
    ${CMAKE_CURRENT_LIST_DIR}/compat/src/crash_report.cpp)
# The renderer side of the 3D layer is part of the port's GL library (it includes gl_funcs.hpp / gl_renderer.hpp).
set(RE_G2_3D_RENDER_SOURCES
    ${ROOT}/Source/3D/models3d.cpp
    ${ROOT}/Source/3D/models3d_draw.cpp
    ${ROOT}/Source/3D/pass3d.cpp
    ${ROOT}/Source/3D/scene_shader.cpp
    ${ROOT}/Source/3D/shader_common.cpp
    ${ROOT}/Source/3D/tdsprites.cpp
    ${ROOT}/Source/3D/tex_rgba.cpp
    ${ROOT}/Source/3D/world3d.cpp)

if(TARGET gta2)
    foreach(src IN LISTS RE_G2_3D_SOURCES)
        if(EXISTS "${src}")
            target_sources(gta2 PRIVATE "${src}")
        endif()
    endforeach()
    # Source/3D includes the port's own headers by their bare names (settings.hpp, gl_funcs.hpp, ...), the way the
    # folders they came from did.
    target_include_directories(gta2 PRIVATE ${ROOT}/Source/3D ${CMAKE_CURRENT_LIST_DIR}/src
                                            ${CMAKE_CURRENT_LIST_DIR}/renderer)
endif()
if(TARGET gta2gl)
    foreach(src IN LISTS RE_G2_3D_RENDER_SOURCES)
        if(EXISTS "${src}")
            target_sources(gta2gl PRIVATE "${src}")
        endif()
    endforeach()
    target_include_directories(gta2gl PRIVATE ${ROOT}/Source/3D ${CMAKE_CURRENT_LIST_DIR}/renderer
                                              ${CMAKE_CURRENT_LIST_DIR}/src)
endif()

# The 3D pass writes its PNG captures with zlib (pass3d.cpp). Windows takes it from the linker's default libraries
# (CMAKE_CXX_STANDARD_LIBRARIES=-lz), Linux and macOS have to be told.
if(TARGET gta2gl AND NOT WIN32)
    find_package(ZLIB REQUIRED)
    target_link_libraries(gta2gl PRIVATE ZLIB::ZLIB)
endif()

# --- the 3D view's assets, from one place ---------------------------------------------------------------
# Everything the 3D view generates lives in reG2-3D/assets, in sections: models/{cars,peds,objects,vegetation}
# and atlases/{car,ped}.rgba, plus specs/ for the model builders. That folder is the only place the assets are edited;
# every build copies what changed into <runtime>/assets (next to the reg2 binary; assets/models and assets/atlases).
# Nothing is ever written into the game's data folder: the port reads that folder and keeps the rest in memory.
if(NOT REG2_ASSETS_DIR)
    set(REG2_ASSETS_DIR "${CMAKE_CURRENT_LIST_DIR}/../assets")
endif()
# The runtime folder holding the binary and the assets (tools/build3d.sh points this at build-3d-linux while keeping
# CMake's own files in a separate build tree). Plain cmake builds default to their binary dir.
if(NOT REG2_RUNTIME_DIR)
    set(REG2_RUNTIME_DIR "${CMAKE_BINARY_DIR}")
endif()
if(EXISTS "${REG2_ASSETS_DIR}")
    set(REG2_ASSET_COPIES "${REG2_RUNTIME_DIR}/assets")
    # The list of the model files written beside them ("cars/car_000.glb" per line). An APK's assets cannot be
    # walked like a directory, so SDL's IO reads this index instead; on the desktop it is only a fallback.
    file(GLOB_RECURSE REG2_MODEL_GLBS RELATIVE "${REG2_ASSETS_DIR}/models" CONFIGURE_DEPENDS
         "${REG2_ASSETS_DIR}/models/*.glb")
    list(SORT REG2_MODEL_GLBS)
    set(REG2_MODEL_INDEX_TEXT "")
    foreach(rel IN LISTS REG2_MODEL_GLBS)
        string(APPEND REG2_MODEL_INDEX_TEXT "${rel}\n")
    endforeach()
    set(REG2_MODEL_INDEX "${CMAKE_CURRENT_BINARY_DIR}/reg2_models_index.txt")
    file(WRITE "${REG2_MODEL_INDEX}" "${REG2_MODEL_INDEX_TEXT}")
    set(REG2_ASSET_COMMANDS)
    foreach(dest IN LISTS REG2_ASSET_COPIES)
        foreach(sub models atlases)
            if(EXISTS "${REG2_ASSETS_DIR}/${sub}")
                list(APPEND REG2_ASSET_COMMANDS
                    COMMAND ${CMAKE_COMMAND} -E make_directory "${dest}/${sub}"
                    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different "${REG2_ASSETS_DIR}/${sub}" "${dest}/${sub}")
            endif()
        endforeach()
        if(EXISTS "${REG2_ASSETS_DIR}/models")
            list(APPEND REG2_ASSET_COMMANDS
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REG2_MODEL_INDEX}" "${dest}/models/index.txt")
        endif()
    endforeach()
    add_custom_target(reg2_assets ALL ${REG2_ASSET_COMMANDS}
        COMMENT "copying the reG2-3D assets (models, atlases) from ${REG2_ASSETS_DIR}")
endif()
