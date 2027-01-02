# reG2-3D — everything the 3D view adds to the port's build.
#
# Included from port/CMakeLists.txt by a single line at the end, so upstream's build script stays byte-identical to
# the fork's apart from that line (the ledger is docs-3d/UPSTREAM-3D.md). Nothing here is needed for the 2D game:
# drop this file and the include line and upstream builds unchanged.

# All of our own source files live in port/3D (docs-3d/UPSTREAM-3D.md): the frame, the bake of the level, the
# renderer side (models, world, passes, shaders, sprites) and the 3D-only helpers. They are added with
# target_sources() instead of listing them in upstream's add_executable calls, so those lines stay as upstream wrote
# them.
set(RE_G2_3D_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/3D/frame3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/particles3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/world3d_bake.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/face_fill.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/debug3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/lights3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/maprenderer3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/day_night3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/lighting3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/options3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/device_tier.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/tpphud.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/radar3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/testapi.cpp
    # The loading screen (port/src/loading.cpp; the PS1 loading pictures and bar, PLAN-GTA2-FRONTEND-FIX.md P1.3).
    ${CMAKE_CURRENT_LIST_DIR}/src/loading.cpp
    # The style fonts written as TrueType faces in the game (turn 520; port/src/font_face.cpp).
    ${CMAKE_CURRENT_LIST_DIR}/src/font_face.cpp)
# The renderer side of the 3D layer is part of the port's GL library (it includes gl_funcs.hpp / gl_renderer.hpp).
set(RE_G2_3D_RENDER_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/3D/asset_pack.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/car_livery.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/models3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/models3d_draw.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/ped_physics.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/device_bench.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/pass3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/scene_shader.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/shader_common.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/vk_models.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/cull3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/stream3d.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/tdsprites.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/tex_rgba.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/texture_astc.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/tile_relief.cpp
    ${CMAKE_CURRENT_LIST_DIR}/3D/world3d.cpp)

if(TARGET gta2)
    foreach(src IN LISTS RE_G2_3D_SOURCES)
        if(EXISTS "${src}")
            target_sources(gta2 PRIVATE "${src}")
        endif()
    endforeach()
    # Laptops with two graphics chips: the exe itself has to export the wish for the fast one, so not in a library.
    if(WIN32)
        target_sources(gta2 PRIVATE ${CMAKE_CURRENT_LIST_DIR}/3D/windows_gpu.cpp)
    endif()
    # port/3D includes the port's own headers by their bare names (settings.hpp, gl_funcs.hpp, ...), the way the
    # folders they came from did.
    target_include_directories(gta2 PRIVATE ${CMAKE_CURRENT_LIST_DIR}/3D ${CMAKE_CURRENT_LIST_DIR}/src
                                            ${CMAKE_CURRENT_LIST_DIR}/renderer)
endif()
if(TARGET gta2gl)
    foreach(src IN LISTS RE_G2_3D_RENDER_SOURCES)
        if(EXISTS "${src}")
            target_sources(gta2gl PRIVATE "${src}")
        endif()
    endforeach()
    # ${ROOT}/Source too: settings.hpp (gbh_api.cpp reads the FONTS option, pass3d.cpp MOTION BLUR) includes its
    # types.hpp from there.
    target_include_directories(gta2gl PRIVATE ${ROOT}/Source ${CMAKE_CURRENT_LIST_DIR}/3D ${CMAKE_CURRENT_LIST_DIR}/renderer
                                              ${CMAKE_CURRENT_LIST_DIR}/src)
endif()

# PLAN-VR: the headset, its controllers and what they do in the game (port/vr), a part of every desktop build on Linux and
# Windows. The OpenXR headers are the repository's own (3rdParty/openxr) and the runtime is opened as the game runs, so
# nothing more is needed to build it or to start it on a machine with no headset. The game started from a headset plays there
# by itself (vr_detect.cpp); --vr, --desktop and REG2_VR decide it. Android, the web and macOS compile the headers' empty stand-ins; so does -DREG2_VR_BUILTIN=OFF. (The option's
# name is new, so that a build tree which remembers the old REG2_VR_BUILD=OFF gets it too.)
option(REG2_VR_BUILTIN "PC VR through OpenXR (docs-3d/PLAN-VR.md)" ON)
if(TARGET gta2gl)
    target_include_directories(gta2gl PRIVATE ${CMAKE_CURRENT_LIST_DIR}/vr)
endif()
if(TARGET gta2)
    target_include_directories(gta2 PRIVATE ${CMAKE_CURRENT_LIST_DIR}/vr)
endif()
if(REG2_VR_BUILTIN AND TARGET gta2gl AND TARGET gta2 AND NOT ANDROID AND NOT EMSCRIPTEN AND NOT GTA2_PORT_DIRECTX AND
   (WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    target_sources(gta2gl PRIVATE ${CMAKE_CURRENT_LIST_DIR}/vr/xr_session.cpp ${CMAKE_CURRENT_LIST_DIR}/vr/vr_logic.cpp
                   ${CMAKE_CURRENT_LIST_DIR}/vr/vr_detect.cpp)
    target_sources(gta2 PRIVATE ${CMAKE_CURRENT_LIST_DIR}/vr/vr_play.cpp ${CMAKE_CURRENT_LIST_DIR}/vr/vr_people.cpp ${CMAKE_CURRENT_LIST_DIR}/vr/vr_menu.cpp)
    target_include_directories(gta2gl PRIVATE ${ROOT}/3rdParty/openxr)
    target_compile_definitions(gta2gl PRIVATE REG2_VR)
    target_compile_definitions(gta2 PRIVATE REG2_VR)
    if(WIN32)
        target_link_libraries(gta2gl PRIVATE advapi32 opengl32)
    endif()
    message(STATUS "reG2-3D: VR (OpenXR) is built in")
endif()

# The 3D pass writes its PNG captures with zlib (pass3d.cpp). Windows takes it from the linker's default libraries
# (CMAKE_CXX_STANDARD_LIBRARIES=-lz), Linux and macOS have to be told.
if(TARGET gta2gl AND NOT WIN32)
    find_package(ZLIB REQUIRED)
    target_link_libraries(gta2gl PRIVATE ZLIB::ZLIB)
endif()

# --- the shared 3D GLSL as C++ strings (task 0 of docs-3d/VULKAN-3D.md, turn 280) ----------------------------
# The shader core, the camera and the light projections, the lighting and the world program's main bodies live in
# port/3D/shader/*.glsl and are compiled twice: as GLSL embedded here for the GL path, and as SPIR-V by the Vulkan
# block below. One source, two compilers, so the two renderers cannot drift into different lights or fog.
set(REG2_SHADER_TEXT_GEN_DIR "${CMAKE_BINARY_DIR}/reg2_shaders")
file(MAKE_DIRECTORY "${REG2_SHADER_TEXT_GEN_DIR}")
# Turn 359: the shader constants both backends compile with — one source. The Vulkan SPIR-V gets them as -D
# (REG2_PCF_RADIUS / REG2_CLOUD_SHADOW / REG2_DYN_LIGHT_COUNT below) and the GL path's defaults come from this
# generated header, so the 5x5 kernel, the cloud shadow and the 256-light table cannot differ between OPENGL and
# VULKAN (before this the Vulkan wrappers hard-coded them while the GL programs took probed device values).
set(REG2_SHADER_PCF_RADIUS 2 CACHE STRING "Shadow PCF kernel radius compiled into the shaders (1 = 3x3, 2 = 5x5)")
set(REG2_SHADER_CLOUD_SHADOW 1 CACHE STRING "Cloud shadow term in the shared lighting (0 = off)")
set(REG2_SHADER_DYN_LIGHTS 256 CACHE STRING "Dynamic lights a program holds (multiple of 16)")
set(REG2_SHADER_DEFAULTS_HEADER "${REG2_SHADER_TEXT_GEN_DIR}/reg2_shader_defaults.hpp")
file(WRITE "${REG2_SHADER_DEFAULTS_HEADER}"
    "// Generated by port/cmake3d.cmake (the shared shader constants). Do not edit.\n#pragma once\n"
    "#define REG2_SHADER_PCF_RADIUS ${REG2_SHADER_PCF_RADIUS}\n"
    "#define REG2_SHADER_CLOUD_SHADOW ${REG2_SHADER_CLOUD_SHADOW}\n"
    "#define REG2_SHADER_DYN_LIGHTS ${REG2_SHADER_DYN_LIGHTS}\n")
# The runtime folder: the binary and the assets (tools/build.sh points this at release/release-<target> while keeping CMake's
# own files in a separate build tree). Plain cmake builds default to their binary dir. Set here, before the Vulkan
# block copies the compiled SPIR-V next to the binary.
if(NOT REG2_RUNTIME_DIR)
    set(REG2_RUNTIME_DIR "${CMAKE_BINARY_DIR}")
endif()
set(REG2_SHADER_TEXT_HEADER "${REG2_SHADER_TEXT_GEN_DIR}/reg2_shaders_text.hpp")
set(REG2_SHADER_TEXT_DIR "${CMAKE_CURRENT_LIST_DIR}/3D/shader")
set(REG2_SHADER_TEXT_ENTRIES
    Core=${REG2_SHADER_TEXT_DIR}/core.glsl
    Camera=${REG2_SHADER_TEXT_DIR}/camera.glsl
    Light=${REG2_SHADER_TEXT_DIR}/light.glsl
    Lighting=${REG2_SHADER_TEXT_DIR}/lighting.glsl
    WorldVertMain=${REG2_SHADER_TEXT_DIR}/world_vert_main.glsl
    WorldFragMain=${REG2_SHADER_TEXT_DIR}/world_frag_main.glsl
    ModelsVert=${REG2_SHADER_TEXT_DIR}/models.vert.glsl
    ModelsFrag=${REG2_SHADER_TEXT_DIR}/models.frag.glsl
    ModelsSpriteVert=${REG2_SHADER_TEXT_DIR}/models_sprite.vert.glsl
    ModelsSpriteFrag=${REG2_SHADER_TEXT_DIR}/models_sprite.frag.glsl
    ParticlesVert=${REG2_SHADER_TEXT_DIR}/particles.vert.glsl
    ParticlesFrag=${REG2_SHADER_TEXT_DIR}/particles.frag.glsl
    SkyVert=${REG2_SHADER_TEXT_DIR}/sky.vert.glsl
    SkyFrag=${REG2_SHADER_TEXT_DIR}/sky.frag.glsl
    CloudMapFrag=${REG2_SHADER_TEXT_DIR}/cloud_map.frag.glsl
    PostFrag=${REG2_SHADER_TEXT_DIR}/post.frag.glsl
    # Turn 1004: the light gather and its blur, in front of the post pass of both renderers.
    Gather=${REG2_SHADER_TEXT_DIR}/gather.glsl
    ReduceFrag=${REG2_SHADER_TEXT_DIR}/reduce.frag.glsl
    GatherFrag=${REG2_SHADER_TEXT_DIR}/gather.frag.glsl
    Taa=${REG2_SHADER_TEXT_DIR}/taa.glsl
    TaaFrag=${REG2_SHADER_TEXT_DIR}/taa.frag.glsl
    Blur=${REG2_SHADER_TEXT_DIR}/blur.glsl
    BlurFrag=${REG2_SHADER_TEXT_DIR}/blur.frag.glsl
    # Turn 962: the view change's veil and defocus, prepended to the picture shaders of both renderers.
    VeilFrag=${REG2_SHADER_TEXT_DIR}/veil.glsl
    # Turn 1221: a movie's frames: the ones between two of them, and their enlarging to the window.
    PresentVert=${REG2_SHADER_TEXT_DIR}/present.vert.glsl
    PresentFrag=${REG2_SHADER_TEXT_DIR}/present.frag.glsl
    TdSpritesVert=${REG2_SHADER_TEXT_DIR}/tdsprites.vert.glsl
    TdSpritesFrag=${REG2_SHADER_TEXT_DIR}/tdsprites.frag.glsl
    WorldDepthVert=${REG2_SHADER_TEXT_DIR}/world_depth.vert.glsl
    WorldDepthFrag=${REG2_SHADER_TEXT_DIR}/world_depth.frag.glsl)
set(REG2_SHADER_TEXT_DEPS)
foreach(entry IN LISTS REG2_SHADER_TEXT_ENTRIES)
    string(FIND "${entry}" "=" eq)
    math(EXPR after "${eq} + 1")
    string(SUBSTRING "${entry}" ${after} -1 depPath)
    list(APPEND REG2_SHADER_TEXT_DEPS "${depPath}")
endforeach()
add_custom_command(OUTPUT "${REG2_SHADER_TEXT_HEADER}"
    COMMAND ${CMAKE_COMMAND} "-DOUT=${REG2_SHADER_TEXT_HEADER}" "-DFILES=${REG2_SHADER_TEXT_ENTRIES}"
            -P "${ROOT}/tools/vulkan/text-to-header.cmake"
    DEPENDS ${REG2_SHADER_TEXT_DEPS} "${ROOT}/tools/vulkan/text-to-header.cmake"
    VERBATIM COMMENT "embedding the shared 3D GLSL")
if(TARGET gta2gl)
    target_sources(gta2gl PRIVATE "${REG2_SHADER_TEXT_HEADER}")
    target_include_directories(gta2gl PRIVATE "${REG2_SHADER_TEXT_GEN_DIR}")
endif()
# The frame side (pass3d.hpp) reads the dynamic light count from the same generated header.
if(TARGET gta2)
    target_include_directories(gta2 PRIVATE "${REG2_SHADER_TEXT_GEN_DIR}")
endif()

# --- the Vulkan 3D backend (docs-3d/VULKAN-3D.md, turn 278) ------------------------------------------------
# The 3D view's Vulkan path: vk3d.cpp, plus the shaders in port/3D/vulkan3d compiled to SPIR-V at build time and
# embedded in the binary (tools/vulkan/spv-to-header.cmake) — nothing to lose next to the executable or inside an
# APK. The Vulkan entry points are loaded through SDL at run time, so no Vulkan library is linked; only the
# Khronos headers are needed to compile. They come from the system, from the NDK (Android) or from a copy staged
# in build/tools/vulkan-headers (the Windows cross build takes it from the NDK, see below).
if(TARGET gta2gl)
    set(REG2_VK_HEADERS "")
    foreach(candidate "$ENV{REG2_VULKAN_HEADERS}" "${ROOT}/build/tools/vulkan-headers/include" "${CMAKE_SYSROOT}/usr/include")
        if(candidate AND EXISTS "${candidate}/vulkan/vulkan.h")
            set(REG2_VK_HEADERS "${candidate}")
            break()
        endif()
    endforeach()
    # No copy staged yet: take the headers from the NDK (the same Khronos files) so a fresh tree builds.
    if(NOT REG2_VK_HEADERS)
        file(GLOB REG2_VK_NDK_HEADER "${ROOT}/build/tools/android-sdk/ndk/*/toolchains/llvm/prebuilt/*/sysroot/usr/include/vulkan/vulkan.h")
        if(REG2_VK_NDK_HEADER)
            list(GET REG2_VK_NDK_HEADER 0 REG2_VK_NDK_FILE)
            get_filename_component(REG2_VK_NDK_INCLUDE "${REG2_VK_NDK_FILE}" DIRECTORY)
            get_filename_component(REG2_VK_NDK_INCLUDE "${REG2_VK_NDK_INCLUDE}" DIRECTORY)
            set(REG2_VK_HEADERS "${REG2_VK_NDK_INCLUDE}")
        endif()
    endif()
    # PLAN-VR: the headset on the Vulkan renderer (port/vr/xr_vulkan.cpp), where RENDERER is VULKAN.
    if(WIN32 AND REG2_VR_BUILTIN AND REG2_VK_HEADERS AND TARGET gta2 AND NOT GTA2_PORT_DIRECTX)
        target_sources(gta2gl PRIVATE "${CMAKE_CURRENT_LIST_DIR}/vr/xr_vulkan.cpp")
        target_include_directories(gta2gl PRIVATE "${REG2_VK_HEADERS}")
        target_compile_definitions(gta2gl PRIVATE REG2_VR_VULKAN)
    endif()
    find_program(REG2_GLSLC NAMES glslc glslangValidator HINTS "$ENV{VULKAN_SDK}/bin")
    if(REG2_VK_HEADERS AND REG2_GLSLC)
        set(REG2_VK_SHADER_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/3D/vulkan3d")
        set(REG2_VK_GENERATED_DIR "${CMAKE_BINARY_DIR}/reg2_vk3d")
        file(MAKE_DIRECTORY "${REG2_VK_GENERATED_DIR}")
        set(REG2_VK_SPV_LIST)
        set(REG2_VK_HEADER_ENTRIES)
        # The Vulkan programs include the shared GLSL in port/3D/shader (camera, light, core, lighting, the world
        # main bodies), the same files the GL path embeds as strings: the include root is port/3D and every shared
        # file is a dependency of every SPIR-V output. world_frame.glsl holds the Vulkan frame block and is included by
        # the world stages.
        set(REG2_VK_SHADER_DEPS ${REG2_SHADER_TEXT_DEPS} "${REG2_VK_SHADER_SOURCE_DIR}/world_frame.glsl"
            "${REG2_VK_SHADER_SOURCE_DIR}/model_frame.glsl" "${REG2_VK_SHADER_SOURCE_DIR}/sprite_frame.glsl"
            "${REG2_VK_SHADER_SOURCE_DIR}/post_frame.glsl" "${REG2_VK_SHADER_SOURCE_DIR}/sky_push.glsl"
            "${REG2_VK_SHADER_SOURCE_DIR}/gather_frame.glsl" "${REG2_VK_SHADER_SOURCE_DIR}/gather_main.glsl"
            "${REG2_VK_SHADER_SOURCE_DIR}/gather_rays.glsl" "${REG2_VK_SHADER_SOURCE_DIR}/trace_frame.glsl")
        # Turn 359: the shared shader constants (see the top of this file) go to glslc as -D. The game runs on the
        # modules embedded in the binary; vk3d.cpp still prefers a <stage>.spv in <runtime>/shaders (or in the folder
        # REG2_3D_VKSHADERS names), so a shader can be replaced without rebuilding the game. Turn 1054: the build
        # no longer fills that folder (the owner wants no loose files beside the binary) and reg2_assets removes the
        # one an older build left; -DREG2_VK_RUNTIME_SHADERS=ON copies the modules there again.
        find_program(REG2_SPIRV_VAL spirv-val)
        if(NOT REG2_SPIRV_VAL)
            message(WARNING "reG2-3D: no spirv-val - the Vulkan shader modules are embedded unchecked")
        endif()
        option(REG2_VK_RUNTIME_SHADERS "Copy the compiled SPIR-V modules into <runtime>/shaders" OFF)
        set(REG2_VK_CONSTANT_FLAGS
            -DREG2_PCF_RADIUS=${REG2_SHADER_PCF_RADIUS}
            -DREG2_CLOUD_SHADOW=${REG2_SHADER_CLOUD_SHADOW}
            -DREG2_DYN_LIGHT_COUNT=${REG2_SHADER_DYN_LIGHTS})
        set(REG2_VK_RUNTIME_SHADER_DIR "${REG2_RUNTIME_DIR}/shaders")
        foreach(shader IN ITEMS SkyVert:sky.vert SkyFrag:sky.frag WorldVert:world.vert WorldFrag:world.frag
                ModelVert:model.vert ModelFrag:model.frag SpriteVert:sprite.vert SpriteFrag:sprite.frag
                PostVert:post.vert PostFrag:post.frag GatherComp:gather.comp BlurComp:blur.comp
                GatherRtComp:gather_rt.comp ReduceComp:reduce.comp TaaComp:taa.comp JoinComp:join.comp EyeBlurComp:eye_blur.comp CloudMapComp:cloud_map.comp
                SkyCloudsComp:sky_clouds.comp SkyFrontFrag:sky_front.frag WorldPathFrag:world_path.frag ModelPathFrag:model_path.frag
                ParticlesVert:particles.vert ParticlesFrag:particles.frag ParticlesPathFrag:particles_path.frag
                SpritePathFrag:sprite_path.frag TraceRtComp:trace_rt.comp TraceBlurComp:trace_blur.comp
                TraceSkinVert:trace_skin.vert)
            string(REPLACE ":" ";" parts "${shader}")
            list(GET parts 0 name)
            list(GET parts 1 file)
            # Turn 1011: a _path program is the plain one compiled for PATH TRACING (REG2_PATH).
            string(REPLACE "_path." "." sourceFile "${file}")
            set(variant)
            if(NOT sourceFile STREQUAL file)
                set(variant -DREG2_PATH=1)
            endif()
            # Turn 1089: the sky without its clouds, which sky_clouds.comp drew into a small picture.
            if(file STREQUAL "sky_front.frag")
                set(sourceFile sky.frag)
                set(variant -DREG2_SKY_PART=2)
            endif()
            set(src "${REG2_VK_SHADER_SOURCE_DIR}/${sourceFile}.glsl")
            set(spv "${REG2_VK_GENERATED_DIR}/${file}.spv")
            set(REG2_VK_SHADER_COPY)
            if(REG2_VK_RUNTIME_SHADERS)
                set(REG2_VK_SHADER_COPY
                    COMMAND ${CMAKE_COMMAND} -E make_directory "${REG2_VK_RUNTIME_SHADER_DIR}"
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${spv}" "${REG2_VK_RUNTIME_SHADER_DIR}/${file}.spv")
            endif()
            # Both compilers infer the stage from the extension; the file is named .vert.glsl / .frag.glsl, so it is named
            # explicitly (vert or frag, not sky.vert).
            string(REPLACE "." ";" stageParts "${file}")
            list(GET stageParts 1 stage)
            # Turn 1004: ray queries need SPIR-V 1.4 (the devices that have them read it); everything else stays at 1.3.
            set(spvVersion)
            set(glslangEnv vulkan1.1)
            if(file MATCHES "_rt")
                set(spvVersion --target-spv=spv1.4)
                set(glslangEnv vulkan1.1 --target-env spirv1.4)
            endif()
            # Turn 1055: every module goes through the SPIR-V validator before it is embedded, so a module a driver
            # would refuse stops the build instead of reaching a player.
            set(REG2_VK_SHADER_CHECK)
            if(REG2_SPIRV_VAL)
                set(valEnv vulkan1.1)
                if(file MATCHES "_rt")
                    set(valEnv vulkan1.1spv1.4)
                endif()
                set(REG2_VK_SHADER_CHECK COMMAND "${REG2_SPIRV_VAL}" --target-env ${valEnv} "${spv}")
            endif()
            if(REG2_GLSLC MATCHES "glslc(\\.exe)?$")
                add_custom_command(OUTPUT "${spv}"
                    COMMAND "${REG2_GLSLC}" --target-env=vulkan1.1 ${spvVersion} -I "${CMAKE_CURRENT_LIST_DIR}/3D" -fshader-stage=${stage}
                            ${REG2_VK_CONSTANT_FLAGS} ${variant} "${src}" -o "${spv}"
                    ${REG2_VK_SHADER_CHECK}
                    ${REG2_VK_SHADER_COPY}
                    DEPENDS "${src}" ${REG2_VK_SHADER_DEPS} VERBATIM COMMENT "glslc ${file}.glsl")
            else()
                add_custom_command(OUTPUT "${spv}"
                    COMMAND "${REG2_GLSLC}" -V --target-env ${glslangEnv} "-I${CMAKE_CURRENT_LIST_DIR}/3D" ${REG2_VK_CONSTANT_FLAGS} ${variant}
                            -S ${stage} "${src}" -o "${spv}"
                    ${REG2_VK_SHADER_CHECK}
                    ${REG2_VK_SHADER_COPY}
                    DEPENDS "${src}" ${REG2_VK_SHADER_DEPS} VERBATIM COMMENT "glslangValidator ${file}.glsl")
            endif()
            list(APPEND REG2_VK_SPV_LIST "${spv}")
            list(APPEND REG2_VK_HEADER_ENTRIES "${name}=${spv}")
        endforeach()
        set(REG2_VK_HEADER "${REG2_VK_GENERATED_DIR}/vk3d_shaders.hpp")
        add_custom_command(OUTPUT "${REG2_VK_HEADER}"
            COMMAND ${CMAKE_COMMAND} "-DOUT=${REG2_VK_HEADER}" "-DSHADERS=${REG2_VK_HEADER_ENTRIES}"
                    -P "${ROOT}/tools/vulkan/spv-to-header.cmake"
            DEPENDS ${REG2_VK_SPV_LIST} "${ROOT}/tools/vulkan/spv-to-header.cmake"
            VERBATIM COMMENT "embedding the Vulkan 3D shaders")
        add_custom_target(reg2_vk3d_shaders DEPENDS "${REG2_VK_HEADER}")
        target_sources(gta2gl PRIVATE "${CMAKE_CURRENT_LIST_DIR}/3D/vk3d.cpp")
        target_include_directories(gta2gl PRIVATE "${REG2_VK_HEADERS}" "${REG2_VK_GENERATED_DIR}")
        target_compile_definitions(gta2gl PRIVATE REG2_VK3D=1)
        add_dependencies(gta2gl reg2_vk3d_shaders)
        # The frame code (gta2) has to know whether the backend exists: its `vksky` command must answer "err" rather
        # than wait for a sky render that no build will ask for.
        if(TARGET gta2)
            target_compile_definitions(gta2 PRIVATE REG2_VK3D=1)
        endif()
        message(STATUS "reG2-3D: Vulkan 3D backend enabled (headers ${REG2_VK_HEADERS}, shaders with ${REG2_GLSLC})")
    else()
        message(STATUS "reG2-3D: Vulkan 3D backend off (headers '${REG2_VK_HEADERS}', glslc '${REG2_GLSLC}')")
    endif()
endif()

# --- the 3D view's assets, from one place ---------------------------------------------------------------
# assets/ holds the files the game loads and nothing else: models/{cars,peds,objects,vegetation,weapons}, atlases/,
# audio/ and fonts/. That folder is the only place they are edited; every build packs what the game loads
# (stage_assets.cmake has the list) into one file next to the binary, <runtime>/assets.pak, whose checksums the game
# compares at start-up (3D/asset_pack.hpp, tools/repo/pack_assets.py), and removes the loose <runtime>/assets of
# older builds. -DREG2_ASSET_PACK=OFF, or a machine without Python, copies the files into <runtime>/assets as before;
# the game reads that folder when there is no pack. What the builders of these files read, and
# the sheets made for looking at, lie beside the scripts in tools/ (tools/specs, tools/models/hero/glb, ...).
# Nothing is ever written into the game's data folder: the port reads that folder and keeps the rest in memory.
if(NOT REG2_ASSETS_DIR)
    set(REG2_ASSETS_DIR "${CMAKE_CURRENT_LIST_DIR}/../assets")
endif()
if(EXISTS "${REG2_ASSETS_DIR}")
    option(REG2_ASSET_PACK "Pack the runtime's assets into assets.pak" ON)
    # The loose SPIR-V folder of older builds goes too (the modules are in the binary), unless this build fills it.
    set(REG2_DROP_SHADER_DIR)
    if(NOT REG2_VK_RUNTIME_SHADERS)
        set(REG2_DROP_SHADER_DIR COMMAND ${CMAKE_COMMAND} -E rm -rf "${REG2_RUNTIME_DIR}/shaders")
    endif()
    find_program(REG2_PYTHON NAMES python3 python)
    if(REG2_ASSET_PACK AND REG2_PYTHON AND NOT ANDROID)
        add_custom_target(reg2_assets ALL
            COMMAND ${CMAKE_COMMAND} "-DSRC=${REG2_ASSETS_DIR}" "-DDEST=${CMAKE_CURRENT_BINARY_DIR}/reg2_staged/assets"
                    -P "${CMAKE_CURRENT_LIST_DIR}/stage_assets.cmake"
            COMMAND "${REG2_PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/../tools/repo/pack_assets.py"
                    "${CMAKE_CURRENT_BINARY_DIR}/reg2_staged/assets" "${REG2_RUNTIME_DIR}/assets.pak"
            COMMAND ${CMAKE_COMMAND} -E rm -rf "${REG2_RUNTIME_DIR}/assets"
            ${REG2_DROP_SHADER_DIR}
            VERBATIM COMMENT "packing the game's assets into ${REG2_RUNTIME_DIR}/assets.pak")
    else()
        if(REG2_ASSET_PACK AND NOT ANDROID)
            message(WARNING "reG2-3D: no python3 - the assets are copied loose, not packed into assets.pak")
        endif()
        add_custom_target(reg2_assets ALL
            COMMAND ${CMAKE_COMMAND} "-DSRC=${REG2_ASSETS_DIR}" "-DDEST=${REG2_RUNTIME_DIR}/assets"
                    -P "${CMAKE_CURRENT_LIST_DIR}/stage_assets.cmake"
            COMMAND ${CMAKE_COMMAND} -E rm -f "${REG2_RUNTIME_DIR}/assets.pak"
            ${REG2_DROP_SHADER_DIR}
            VERBATIM COMMENT "copying the game's assets into ${REG2_RUNTIME_DIR}/assets")
    endif()
    # The car models are built from their sources here (tools/models/carsmith, plain Python + numpy, a few seconds) when
    # the generator, a paint job or a car spec changed since the last time, so a release never ships last week's cars.
    # A .glb in assets/models/cars edited by hand is overwritten then; -DREG2_BUILD_CARS=OFF leaves the folder alone.
    option(REG2_BUILD_CARS "Rebuild assets/models/cars with tools/models/carsmith when its sources change" ON)
    get_filename_component(REG2_CARSMITH "${CMAKE_CURRENT_LIST_DIR}/../tools/models/carsmith" ABSOLUTE)
    if(REG2_BUILD_CARS AND EXISTS "${REG2_CARSMITH}/build.py")
        find_program(REG2_PYTHON NAMES python3 python)
        set(REG2_HAVE_NUMPY 1)
        if(REG2_PYTHON)
            execute_process(COMMAND "${REG2_PYTHON}" -c "import numpy" RESULT_VARIABLE REG2_HAVE_NUMPY OUTPUT_QUIET ERROR_QUIET)
        endif()
        if(REG2_HAVE_NUMPY EQUAL 0)
            file(GLOB REG2_CAR_SOURCES CONFIGURE_DEPENDS "${REG2_CARSMITH}/*.py" "${REG2_CARSMITH}/lacquer.json" "${REG2_CARSMITH}/roof.json" "${REG2_CARSMITH}/sprite.json" "${REG2_CARSMITH}/lamps.json" "${REG2_CARSMITH}/belly.json"
                 "${CMAKE_CURRENT_LIST_DIR}/../tools/specs/cars/car_spec_*.json")
            set(REG2_CAR_STAMP "${CMAKE_CURRENT_BINARY_DIR}/reg2_cars.stamp")
            add_custom_command(OUTPUT "${REG2_CAR_STAMP}"
                COMMAND "${REG2_PYTHON}" "${REG2_CARSMITH}/build.py" --quiet --specs "${CMAKE_CURRENT_LIST_DIR}/../tools/specs/cars"
                        --out "${REG2_ASSETS_DIR}/models/cars"
                COMMAND ${CMAKE_COMMAND} -E touch "${REG2_CAR_STAMP}"
                DEPENDS ${REG2_CAR_SOURCES} VERBATIM COMMENT "building the car models (tools/models/carsmith)")
            add_custom_target(reg2_cars DEPENDS "${REG2_CAR_STAMP}")
            add_dependencies(reg2_assets reg2_cars)
        else()
            message(WARNING "reG2-3D: no python3 with numpy - the car models are copied as they are, not rebuilt")
        endif()
    endif()
endif()
