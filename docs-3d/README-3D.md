# reG2-3D

reG2 (the GTA2 port) with a 3D view: models for cars, people, weapons and props, a behind-the-back camera with a
crosshair, dynamic lighting, shadows and weather. The 3D layer only presents the game: it reads the game's state and
duplicates none of its systems, so the top-down game underneath is the original one.

This file is the way in. The detail of every subject is in [REFERENCE-3D.md](REFERENCE-3D.md).

## Where things are

| folder | what |
| --- | --- |
| `Source/` | the decompiled game (upstream gta2_re). Touched only by small hooks marked `reG2-3D` |
| `port/` | the port (upstream reG2): renderer, platform, menus, settings, network. Ours inside it: `port/3D/` and marked hooks |
| `port/3D/` | the whole 3D layer: the frame (`frame3d`), the map (`world3d*`, `tile_*`), models (`models3d*`, `ped_*`, `car_livery`), light and sky (`lighting3d`, `lights3d`, `day_night3d`, `scene_shader`), the passes (`pass3d`), Vulkan (`vk3d*`, `vulkan3d`), the HUD and radar in 3D (`tpphud`, `radar3d`), the test API (`testapi`) |
| `port/src/` | the port's menus and options: `menu.cpp` with `menu_modern.inl` and `menu_front.inl`, `menu_shell`, `pause_menu`, `options_menu`, `frontend_page`, `settings` |
| `assets/` | only what the game loads: `models/` (cars, peds, objects, vegetation, weapons), `atlases/`, `audio/`, `facefills/`, `fonts/`. `port/stage_assets.cmake` copies it beside the binary |
| `tools/` | everything that builds or checks: see [`tools/README.md`](../tools/README.md) |
| `docs-3d/` | this documentation |
| `build/`, `release/` | build trees and runnable outputs; ignored by git |

## Build and run

```sh
tools/build3d.sh                          # Linux: tree in build/build-linux, game in release/release-linux/reG23D
./release/release-linux/reG23D            # the first start asks for your GTA2 files and installs them per user
tools/build-release.sh linux|linux-portable|windows|android|all    # releases into release/release-<target>
tools/android/android-sign.sh             # signs the Android APK (the key is local and never committed)
```

Linux builds with the system's clang, Ninja and SDL3. Windows is built with llvm-mingw and Android with Gradle; their
toolchains live in `build/tools/` (REFERENCE-3D, "Build" and "Releases for Linux, Windows and Android").

The repository holds no GTA2 data. The game keeps its copy in a per-user folder (`~/.local/share/reG2-3D` on Linux,
`%APPDATA%\reG2-3D` on Windows); `--data <folder>`, `$GTA2_DIR` or `$RECOMPLAUNCHER_DATA` point it elsewhere
(REFERENCE-3D, "Game data folder"). The player's profiles, saves and high scores are in that folder's `player/`.

## Testing without a window

The game is run hidden and driven from scripts — never in a window on the desktop.

```sh
cd "$GAME_DIR" && SDL_AUDIODRIVER=dummy GTA2_NO_MESSAGEBOX=1 \
  REG2_3D_HIDDEN=1 REG2_3D_NOKEY=1 REG2_3D_API=4599 "$REPO/release/release-linux/reG23D" > log 2>&1 &
python3 tools/audit/gameapi.py state      # then: tp x,y · view tpp · yaw · pitch · dist · hour h · shot file.png · quit
```

- The test API (`REG2_3D_API=<port>`, client `tools/audit/gameapi.py`) moves the player and the camera, sets the hour
  and takes screenshots in one run (REFERENCE-3D, "Test API").
- Stop the game with `gameapi.py quit` or by its process id. Never with `pkill`.
- Menus are tested in a headless `gamescope` with keys and mouse sent by `xdotool`, and `REG2_3D_FULLSHOT=<png>` for
  the screenshots.
- **Use a game folder of your own for anything that plays or saves.** `~/.local/share/reG2/test` has its own registry
  (it starts straight in a level) but its `player/` is a link to the real profiles: a save made there lands in the
  user's saves. For such tests make a folder with a link to `data/` and *copies* of `gta2_registry.ini` and `player/`,
  and pass it as `GTA2_DIR`.
- The audits in `tools/audit/` compare the 3D view with the game's own top-down frame (textures, colours, map,
  undersides, sun) and check the car models.

## Menus

OPTIONS > DISPLAY > MENU STYLE chooses NEW (the default) or CLASSIC (the menus as they were before turn 1011, kept
untouched). NEW draws every menu in one shell (`port/src/menu_shell`): the pause menu with its row of tabs, the
options with the categories beside the settings, the main menu (start, PLAY, high scores) and the results of a game
that ended. On a wide screen the page is the whole frame. State and what is left: [PLAN-MENU.md](PLAN-MENU.md).

## Models and textures

| what | built by | lands in |
| --- | --- | --- |
| cars (83) | `tools/models/carsmith/` from the sprite measurements in `tools/specs/cars/` — plain Python, no Blender | `assets/models/cars/` |
| props and objects | `tools/models/propsmith/` and the Blender scripts in `tools/models/blender/` | `assets/models/objects/` |
| people | `tools/models/peds.py` + `blender/build_ped.py`, clips from `pedclips.py` | `assets/models/peds/` |
| weapons and pickups | `blender/build_weapon.py`, `build_pickup.py` | `assets/models/weapons/`, `objects/` |
| trees and bushes | `blender/build_tree.py`, `propsmith/plants.py`, `tools/atlas/veg_atlas.py` | `assets/models/vegetation/`, `assets/atlases/` |
| sprite and tile atlases | `tools/atlas/` | `assets/atlases/` |

`python3 tools/models/modelviewer.py` shows every model with the game's sprites. The knowledge base for the models is
[models-kb/](models-kb/README.md); start with `01-pipeline-overview.md`, cars in `14-carsmith.md`, props in
`15-propsmith.md`.

## Working with upstream

The fork is merged with newer gta2_re and reG2, so upstream files change as little as possible: every change carries
a `reG2-3D` comment and a row in [UPSTREAM-3D.md](UPSTREAM-3D.md). `python3 tools/repo/upstream_report.py --check`
verifies it; `tools/repo/sync_upstream.py` does the merge.

Things that bite (REFERENCE-3D, "Rules"): `Fix16(4.0f)` takes cells, not raw fixed point; glTF is Y-up and the game
Z-up; culling goes by normals, not winding.

## The work log

Each working turn ends with a section `## Turn <N> — <title>` appended to [STATUS-3D.md](STATUS-3D.md), then
`python3 tools/repo/status_log.py --index`. STATUS-3D holds the open items and the newest turns; older turns are in
`status/` and [status/INDEX.md](status/INDEX.md) has one row per turn.

## The documents

| file | what it holds |
| --- | --- |
| [REFERENCE-3D.md](REFERENCE-3D.md) | the long reference: modules, every `REG2_3D_*` switch, pipeline, shaders, test API, notes by turn |
| [STATUS-3D.md](STATUS-3D.md), `status/` | open items and the work log |
| [UPSTREAM-3D.md](UPSTREAM-3D.md) | the register of changes in upstream files, how the fork is kept in git |
| [VULKAN-3D.md](VULKAN-3D.md) | the Vulkan backend |
| [models-kb/](models-kb/README.md) | the models knowledge base |
| [CARS-PLAN.md](CARS-PLAN.md) | the car models' plan and journal (Polish; the journal describes the removed Blender builder) |
| [PLAN-MENU.md](PLAN-MENU.md) | the new menus: done and to do |
| [PLAN-SDK.md](PLAN-SDK.md) | the SDK (`tools/sdk`): what is in and the plan: a better window, visual scripting, a car model generator (Polish) |
| [PLAN-VR.md](PLAN-VR.md) | the plan for VR (not started; Polish) |
| [PLAN-GTA2-RECOMPILED.md](PLAN-GTA2-RECOMPILED.md), [PLAN-GTA2-FRONTEND-FIX.md](PLAN-GTA2-FRONTEND-FIX.md) | what was and can be taken from two other projects |
| [CARS-3D.md](CARS-3D.md), [DOORS-2D.md](DOORS-2D.md) | generated measurements of the car sprites |
| [RE3-NOTES.md](RE3-NOTES.md) | notes on GTA III's camera and 3D systems |
| `reference/`, `screenshots/` | reference pictures and the screenshots the repository's README shows |

The repository's [README.md](../README.md) is the page for players.
