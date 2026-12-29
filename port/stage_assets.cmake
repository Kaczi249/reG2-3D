# Copies the assets the game loads into the runtime folder and removes what does not belong there:
#   cmake -DSRC=<repo>/assets -DDEST=<runtime>/assets -P stage_assets.cmake        (cmake3d.cmake's reg2_assets)
# reg2_assets stages into the build tree and packs that folder into <runtime>/assets.pak (tools/repo/pack_assets.py);
# without Python, or with -DREG2_ASSET_PACK=OFF, DEST is <runtime>/assets itself.
# DEST is an output: a file in it that is not in the list below is deleted, so models renamed or dropped from the
# repository do not stay in a release. port/android/app/build.gradle.kts (copy3dAssets) takes the same files.
cmake_minimum_required(VERSION 3.21)

# What the game opens, by its path under assets/. A model's name must end in its number (models3d.cpp TagFromFileName):
# "car_004_hero.glb" would be loaded as car 0.
set(patterns
    "^models/(cars/car|peds/ped|objects/obj|vegetation/tree|vegetation/bush|weapons/wpn)_[0-9]+\\.glb$" # models3d.cpp
    "^atlases/[^/]+\\.(rgba|bin)$"   # models3d_draw.cpp
    "^audio/[^/]+\\.wav$"            # weather.cpp
    "^audio/CREDITS\\.txt$"          # the recordings' licences
    "^facefills/[^/]+\\.csv$"        # world3d_bake.cpp
    "^fonts/[^/]+\\.ttf$")           # glyphs.cpp

get_filename_component(SRC "${SRC}" REALPATH)
get_filename_component(DEST "${DEST}" REALPATH)
get_filename_component(destName "${DEST}" NAME)
if(NOT IS_DIRECTORY "${SRC}/models" OR NOT destName STREQUAL "assets" OR DEST STREQUAL SRC)
    message(FATAL_ERROR "stage_assets: bad folders: SRC '${SRC}', DEST '${DEST}'")
endif()

file(GLOB_RECURSE files LIST_DIRECTORIES false RELATIVE "${SRC}" "${SRC}/*")
set(wanted)
set(models "")
list(SORT files)
foreach(file IN LISTS files)
    set(take FALSE)
    foreach(pattern IN LISTS patterns)
        if(file MATCHES "${pattern}")
            set(take TRUE)
            break()
        endif()
    endforeach()
    if(NOT take)
        message(STATUS "stage_assets: not shipped: assets/${file}")
        continue()
    endif()
    list(APPEND wanted "${file}")
    get_filename_component(folder "${DEST}/${file}" DIRECTORY)
    file(MAKE_DIRECTORY "${folder}")
    file(COPY_FILE "${SRC}/${file}" "${DEST}/${file}" ONLY_IF_DIFFERENT)
    if(file MATCHES "^models/(.*)$")
        string(APPEND models "${CMAKE_MATCH_1}\n")
    endif()
endforeach()

# The model list ("cars/car_000.glb" per line): an APK's assets cannot be walked like a directory, and it is the
# fallback on the desktop.
file(CONFIGURE OUTPUT "${DEST}/models/index.txt" CONTENT "${models}" @ONLY)
list(APPEND wanted "models/index.txt")

file(GLOB_RECURSE present LIST_DIRECTORIES false RELATIVE "${DEST}" "${DEST}/*")
list(REMOVE_ITEM present ${wanted})
foreach(file IN LISTS present)
    message(STATUS "stage_assets: removed ${DEST}/${file}")
    file(REMOVE "${DEST}/${file}")
endforeach()
# The folders that leaves empty, the deepest first.
file(GLOB_RECURSE entries LIST_DIRECTORIES true "${DEST}/*")
list(SORT entries ORDER DESCENDING)
foreach(entry IN LISTS entries)
    if(IS_DIRECTORY "${entry}")
        file(GLOB inside "${entry}/*")
        if(NOT inside)
            file(REMOVE_RECURSE "${entry}")
        endif()
    endif()
endforeach()
