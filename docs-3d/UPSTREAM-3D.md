# What reG2-3D changes in upstream code (register of changes in existing files)

The base of the fork is **upstream reG2 `main`** — the branch is upstream plus our commits, so the base is the git
merge base between `HEAD` and `upstream/main` (the last upstream commit merged in). The older gta2_re tree is only
ever a source of the files that exist nowhere else (see `tools/repo/sync_upstream.py`).

Rule: **3D-layer code lives in `port/3D/`** (the frame, bake, models, passes, shaders, and test API); the independent
pause-menu header lives in `port/src/pause_menu_gta2.cpp`. We touch existing upstream files only when there is no other
way (a hook in a place that cannot be replaced from the outside), and then every change is marked with a comment
`reG2-3D` in the code and listed in this file.

The register is generated and checked by the tool `tools/repo/upstream_report.py` (it reads the git merge base and
`HEAD`):

```sh
python3 tools/repo/upstream_report.py                 # table: modified / added / missing files
python3 tools/repo/upstream_report.py --check         # exit code 1 when an upstream file has a hunk without the reG2-3D marker
python3 tools/repo/upstream_report.py --patches docs-3d/upstream   # one .diff per touched upstream file
```

The per-file diffs are **not kept in the repository** — they are one command away when a re-apply is needed
(`--patches <dir>` writes one `.diff` per touched upstream file).

## Bumping the upstream version — procedure

1. Update `../reG2` to the new version (wherever it lives; in our case it is a copy, so replace the tree).
2. `python3 tools/repo/upstream_report.py --check` — shows which upstream files have diverged and whether every hunk has a
   marker; no "missing from the fork" means we have not deleted any upstream file.
3. Write the per-file patches with `python3 tools/repo/upstream_report.py --patches /tmp/upstream-diffs` and apply
   them to the new tree (either `git apply` or `patch -p1 < …`) — conflicts will only be where upstream touched the
   same few lines (most often `port/CMakeLists.txt` and `settings.cpp`).
4. Rebuild: `tools/build.sh`. If the new upstream added something that our new files override (e.g. a new
   `MapRenderer::PortBeginLayer`), the compiler will say so at once — a symbol conflict.

Order of priority, if something has to be dropped during a difficult merge: first `port/CMakeLists.txt` (one
`include` line), then the hooks in `Source/` (2–4 lines each), and last `settings.cpp`/`menu.cpp`/`twin_stick.cpp`
(the CHASE CAMERA option and the 3D crosshair — these are ordinary port functions, not game code).

## How the fork is maintained in git

`reG2-3D` is a git repository on top of **upstream reG2 `main`**: our work is a chain of commits on `main`
(`t<N>: …`, one per turn), so git itself knows which lines are ours — the base is the git merge base between `HEAD`
and `upstream/main` (the last upstream commit merged in), and an upstream merge shows a conflict only where upstream
and we touched the same function.

| remote | what it is | how it synchronises |
| --- | --- | --- |
| `origin` | https://github.com/Kaczi249/reG2-3D (our fork, branch `main`) | every turn's commit is pushed here |
| `upstream` | https://github.com/reG2-project/reG2 (branch `main`) | plain `git merge` — there is shared history |
| `gta2re` | https://github.com/CriminalRETeam/gta2_re (`master`) | **report only** — no shared history, reG2 is ahead |

`gta2_re` has no shared history with reG2 (reG2 rewrote the commits) and is *behind* reG2: every shared file is
already the reG2 version. That is why a sync with `gta2_re` overwrites nothing — it reports the paths that differ and
the files `gta2_re` has and we do not (`--apply-gta2re` adds only the latter: icons, `appveyor.yml`, `test.rc`).
A historical branch `v010-3d` (the line based on v0.10.0 with our own 2D renderer) is kept only as an archive.

`core.fileMode=false` (the disk gives +x to all files). Submodules (`3rdParty/*`, `Source/3rdParty/*`) are in
`.gitmodules`, but the directories on disk have no `.git` — `git status` leaves them alone and the build works on
those files; with `git submodule update --init` they would have to be emptied first.

## The sync script: `tools/repo/sync_upstream.py`

```sh
python3 tools/repo/sync_upstream.py --check          # what would happen, changes nothing
python3 tools/repo/sync_upstream.py                  # fetch both + merge reG2 + gta2_re report
python3 tools/repo/sync_upstream.py --remote upstream   # only reG2 (merge)
python3 tools/repo/sync_upstream.py --remote gta2re     # only gta2_re report
python3 tools/repo/sync_upstream.py --no-fetch          # use already fetched refs
```

On conflict the script **does not choose a side**: it lists the files and leaves the merge open (`git status`,
`git add`, `git commit`; `git merge --abort` reverts everything). `--check` during an open merge lists the unresolved
files.

## Rules for the future

1. New 3D code → **new file** (in `port/3D/`), only a hook in the upstream file.
2. Every hook in an upstream file: a comment `// reG2-3D (docs-3d/UPSTREAM-3D.md): ...` and one line, where possible.
3. We do not change files we do not have to (upstream formatting stays as it is — no mass reformats, because every
   such file is a future conflict on sync).
4. After every sync: `./tools/build.sh` and a test in the game (REFERENCE-3D.md, "Test API").

## Ledger and upstream pull requests merged ahead of upstream (turn 652)

When an upstream pull request is merged into our `main` before upstream merges it, the PR head is fetched as
`refs/remotes/upstream/pr/<N>` (local ref). `tools/repo/upstream_report.py` folds every such ref that is an ancestor
of `HEAD` into the base (`merged_pr_heads()`): starting from `merge-base(HEAD, upstream/main)` it merges the PR heads
in the order of the first-parent merge commits into a synthetic commit, so their hunks are not counted as ours and
`--check` stays green. Once upstream merges the same commits, `merge-base` moves past them and the fold is empty.
Each synthetic commit keeps the PR head as a second parent, so a PR stacked on an earlier one (#255 on #233)
still merges from its own base; a PR head that conflicts even then is left out of the fold (its hunks stay reported as
unmarked). The generated translation tables `port/resources/translations/*_ui.txt` (built by
`port/tools/ui_translations.py`, checked by its `check`) have no comment syntax — a line before the first `[key]`
is dropped and one inside an entry joins the text — so `NO_MARKER` exempts them from the marker (their lines are
still counted).

## Changed upstream files (80)

The table below describes the hooks; the authoritative list with current line counts is always
`python3 tools/repo/upstream_report.py` (80 files at turn 325: the `Source/` hooks, the port renderer/compat hooks,
the 3D options in `menu.cpp`/`settings.cpp`, the twin-stick/minimap/pause-menu hooks, the workflow triggers, the
packaging scripts that carry the 3D assets and the `reG23D` binary name, and the upstream docs/netcode helper scripts
that name the binary). `port/CMakeLists.txt` is down to two lines (a comment and one `include(port/cmake3d.cmake)`): the
`src/testapi.cpp` entry our fork had added to upstream's source lists moved out again with `port/3D/`.

| file | lines | what our change does |
| --- | ---: | --- |
| `Source/Camera.cpp` | 30 | `UpdateBoundaries`: in the behind-the-back view the view box is stretched over the ground the picture shows (`PortFrame3D::ViewBoundsReach`, turn 615). |
| `Source/Char_Pool.cpp` | 7 | the limits for the pedestrians on the screen and in all are for `PortSpawnScreens()` screens. |
| `Source/Frontend.cpp` | 48 | among the frontend hooks: at the top of `Frontend::DrawMenu`, `PortFrontend::DrawPage(this)` — MENU STYLE NEW draws the start page, PLAY, the high scores and the results itself (`port/src/menu_front.inl`, turn 1012; it replaced turn 1011's `PortFrontend::Highlight` call). |
| `Source/Game.cpp` | 8 | `PortFrame3D::PresentTpp()` in `Game::Draw` after the world (the 3D pipeline draws the whole frame under the haze, the scores and the HUD). |
| `port/src/net_hooks.hpp` | 12 | `PortSpawnScreens()`: how many screens' worth of traffic and pedestrians the game keeps, three for the 3D view's larger box. |
| `Source/Hud.cpp` | 46 | `PortDebug3D::DrawOverlay()` at the end of `Hud::DrawGui` (agent panel). `PlaceInView3D`: in the 3D view an arrow is put on its target once per step (`Hud_Arrow::Service`) and again when it is drawn (`DrawArrow`), with the camera of that frame. |
| `Source/Light.hpp` | 11 | only the **declaration** of `LightGrid::CollectLightsInArea(...)` (implementation: `port/3D/lights3d.cpp`). |
| `Source/MapRenderer.hpp` | 5 | only the **declaration** of `MapRenderer::PortBeginLayer(u32)` (implementation: `port/3D/maprenderer3d.cpp`). |
| `Source/sound_obj.cpp` | 3 | synchronisation of `mnEmittingVolume` with `mnVolume` — 2D sound does not go silent in the 3D provider (turn 175). |
| `Source/sprite.cpp` | 9 | `if (PortFrame3D::HideSprite(this)) return;` — a vehicle/corpse with a 3D model is drawn by the model pass, not as a sprite, and only leaves its tyre tracks and footprints of blood; before it a player's body that is not to be seen is left out (waiting for its restart, another player's INVISIBILITY). |
| `Source/Object_5C.cpp` | 10 | `Object::UpdateMovementAndEffects`: the attached car-fire explosion takes the car sprite's own z instead of `Car::GetZPos()` (which adds a block while the car rises) — the flames stay on the car on a ramp (turn 754). |
| `port/CMakeLists.txt` | 9 | `include(port/cmake3d.cmake)` at the end and the separate pause-menu header in both platform source lists. The rest of the 3D build (sources, zlib, asset staging) is in **`port/cmake3d.cmake`** (new file). |
| `port/compat/src/dinput.cpp` | 23 | device list on the heap (`Devices()` — closes a UAF on `exit()` from the frame limit) + `pDev->Push(port_SteerDik(dik), …)` (swapping controls in 3D). |
| `port/compat/src/pad.cpp` | 37 | `port_SetSteerInvert`/`port_SteerDik`/`port_ControlKey`/`port_AltControlKey`, `Press()` with control mapping, `port_MouseMovedFrame` (`sMouseMovedFrame`). |
| `port/compat/src/mouse.cpp` | 39 | `port_MousePos` finds the pointer on the frontend's centred page; `port_MouseEndFrame` leaves the relative mouse mode of the 3D view's mouse look for a menu, when no game runs and once `V` has gone back to the top-down view. |
| `port/compat/src/port_platform.hpp` | 14 | declarations of the above input functions (3 lines each). |
| `port/compat/src/window.cpp` | 7 | `REG2_3D_HIDDEN` — the window does not show up on the desktop (background tests). |
| `port/renderer/gbh_api.cpp` | 99 | triangle capture in `RenderVerts` when `PortWorld3D::Capturing()` (level bake) + `port_FrameLights()` (per-frame light list for 3D) + the `lit` path with `mPerPixelLighting` (sun and shadows work also in full ambient) + `port_ResolveAlphaTexture()` (sprite alpha texture for top-down shadows) + `carLift` in `RenderVerts` (car shadow in top-down computed from the roof, not from the feet — turn 161). |
| `port/renderer/gl_funcs.hpp` | 13 | 10 extra GL entry points appended **at the end** of the `GTA2GL_FUNCS` list (one hunk, with a comment). |
| `port/renderer/sdl_gl_context.cpp`, `port/compat/src/main.cpp`, `port/compat/src/video_port.cpp`, `port/net/cmdline.cpp`, `port/src/frame_loop.cpp`, `port/src/punch.cpp`, `port/src/weapon_wheel.cpp`, `port/src/pad_layout.cpp` | 1–87 each | PLAN-VR hooks, marked in place: the wheel opens at the holstered gun, the GAMEPAD LAYOUT page shows the headset's controllers, `--vr`, `--desktop` and the start from a headset, an EGL context (desktop OpenGL where the headset's runtime takes nothing else), no vsync and no frame limit while a headset sets the pace, the controllers' aim and blows. |
| `port/renderer/gl_renderer.cpp` | 177 | `PortPass3D::SetRenderer(this)` in `BeginScene`, `PortPass3D::DumpFullFrame(...)` in `EndScene`; top-down scene shader with modern lighting/shadow (`SceneSunTerm`, `SCENE_CORE`), `TDSHADOWVIEW` views, `aCarLift` attribute (turn 161). `PortDeviceBench::gStartHook` in `Init`, right after the GL functions load (turn 1047: a phone's quality tier). `PresentImage` hands a movie's frame to the headset (PLAN-VR, turn 1113). |
| `port/renderer/gl_renderer.hpp` | 36 | 4 accessors (`Funcs()`, `BindSceneTarget()`, `InvalidateState()`, `FlushPending()`) needed by the 3D pass + top-down scene accessors. `BindSceneTarget()` also clears the shadow mask and the bloom source of the 2D frame the 3D picture covers. |
| `port/compat/src/miles3d.cpp` | 39 | `Miles3D_SetListenerPose(...)` — the 3D OpenAL listener follows the TPP camera; sound computes volume from the character, but pan/position from the camera. |
| `port/compat/src/miles3d.hpp` | 7 | declaration of `Miles3D_SetListenerPose`. |
| `port/renderer/renderer.hpp` | 8 | the `carLift` field in `RVertex` (lifting the shadow query for a car sprite in top-down, turn 161). |
| `port/src/minimap.cpp` | 18 | `REG2_3D_WAYPOINT=x,y` — waypoint from env, so the arrow on the map can be viewed without clicking on the MAP. |
| `port/src/minimap.cpp`, `port/src/hud_sa.cpp`, `port/src/pause_menu.cpp`, `port/src/menu.cpp`, `port/compat/src/mouse.cpp` | 1–60 each | PLAN-VR hooks, marked in place: the radar and the HUD's parts can be drawn into a given rectangle for the wrists (`port/vr/vr_wrist.inl`), the pause menu opens on the headset's own pages (`port/vr/vr_menu.cpp`), the VIRTUAL REALITY page is there only in a headset, `port_PointMouse` lets the beam be the mouse. |
| `port/compat/src/bink.cpp`, `port/compat/src/video_port.cpp`, `port/src/frontend_page.cpp` | 1–60 each | PLAN-VR (turn 1113): a movie goes on from where it was after a stop of more than 0.5 s, waits for the headset and carries the skip sign there; the credits' line for who has no keyboard. |
| `port/src/day_night.cpp` | 31 | `sAmbient`, `DaylightAtHour`, `Hour()`, `AmbientLevel()`, `DaylightAt()` — the **primary source** of these numbers; the arithmetic for 3D is in `port/3D/day_night3d.cpp`. |
| `port/src/day_night.hpp` | 25 | struct `LevelLighting` + declarations of `Lighting()`, `LightingAtHour()`, `AmbientLevel()`, `DaylightAt()`, `Hour()`. |
| `port/src/lights.cpp` | 17 | `PortLights::LampPixel(...)` — a pixel of a lit car lamp from the game delta (declaration in `lights.hpp`); to be moved together with `FindLampCentre` when upstream exports them. `Submit3D(...)` — the port's lights around the character for the 3D views, which skip `MapRenderer::Draw`'s tiles, with the light area `gbh_AddLight` keeps to. |
| `port/src/lights.hpp` | 5 | declaration of `LampPixel`. |
| `port/src/menu.cpp` | 2 | the `kFollowCamera` (CHASE CAMERA) entry in the options menu; `PlaceRow`, the place of a centred row's label and value for drawing and for the mouse. |
| `port/src/settings.cpp` | 21 | the `kFollowCamera` option: name, translations, id in the registry, default value, group, help text, `FollowCamera()`. |
| `port/src/settings.hpp` | 5 | `kFollowCamera` in the enum + declaration of `FollowCamera()`. |
| `port/src/twin_stick.cpp` | 109 | crosshair and controls in 3D: `PlayerPed()` (active when `PortFrame3D::TppActive()`), `Aim()` in the camera frame, rotation of the movement vector by `CameraYaw()`, the body in TPP turns towards the camera heading (A/D = strafe, S = backpedal, also in a jump; turn 162), `sKeyAim` (in the top-down view the aim follows the movement keys while the mouse is still, but not in an attack), the shots along the crosshair (`FreeAimAngle`, with the mouse in the top-down view too), drawing the crosshair in the middle of the screen. |

| `.github/workflows/android.yml` | 4 | started by hand only (`workflow_dispatch`) — a push or commit starts nothing. |
| `.github/workflows/ci.yml` | 5 | same trigger change for the decompilation CI. |
| `.github/workflows/port.yml` | 4 | same trigger change for the port release CI. |
| `.github/workflows/web.yml` | 41 | hand-only trigger, GitHub Pages deployment removed (uploads a build artifact); `#` ledger markers. |
| `.gitignore` | 26 | fork ignores `build/`, `release/`, `dumped/`, CodeGraph and tool caches; tracks the two runtime sheets. |
| `Source/MapRenderer.cpp` | 21 | water-tile flag in `DrawLeftSide` (`PortWorld3D::IsWaterLidTile`), 2D tiles skipped in TPP (`PortFrame3D::SkipsWorld2D`). |
| `Source/Ped.cpp` | 4 | `PortTwinStick::FreeAimAngle` — the player's shot follows the aimed camera. `PortVRPlay::OnlyKnocksDown` — a blow struck in a VR headset takes no health (turn 1105). |
| `Source/TextTable.cpp` | 3 | `ToUpper`: accented letters of the MIXTAPE's song names over the English text. |
| `Source/TileAnimManager.hpp` | 3 | declaration of `gTileAnimPool` (the bake walks the tile animations). |
| `Source/Weapon.cpp` | 20 | `PortTwinStick::ShotAngle` at the four fire sites, inside `GTA2_PORT` guards (the decompilation build keeps `GetRotation()`). |
| `Source/gtx_0x106C.cpp` | 4 | `PortGlyphs::NoteStyleFile` in `LoadSty`: the style's file, for its rebuilt .ttf faces. |
| `port/android/app/build.gradle.kts` | 43 | quoted prefix-map flags (a `GTA 2` path with a space), the 3D `assets` staged into the APK, and the fork's own `applicationId` `io.github.kaczi249.reg23d` (with upstream's id a phone that had reG2 refused reG2-3D as a downgrade). |
| `port/android/app/src/main/res/xml/shortcuts.xml` | 1 | the shortcut's `targetPackage` is the fork's `applicationId`. |
| `port/packaging/appimage.sh` | 2 | copies the built `assets/` tree beside `usr/bin/reg2` in the AppImage. |
| `port/packaging/ci.sh` | 15 | installs glslc and the Vulkan headers in the container, so the packages have the Vulkan renderer. |
| `port/packaging/flatpak/io.github.reG2_project.reG2.yml` | 2 | installs `build/assets` to `/app/bin/assets` beside the binary. |
| `port/packaging/linux_packages.sh` | 2 | copies `assets/` into the portable tarball next to `bin/reg2`. |
| `port/packaging/macos_app.sh` | 2 | copies `assets/` into `reG2.app/Contents/MacOS/` next to the executable. |
| `port/packaging/windows_zip.sh` | 9 | copies `assets.pak` (or a loose `assets/`) into the Windows zip next to `reG23D.exe`; a build without either is an error. |
| `port/resources/prompts_atlas.py` | 14 | arrow prompt cells for the pause legend (turn 312). |
| `port/resources/prompts_colour.png` | binary | the prompt atlas image extended with the arrow cells (turn 312). |
| `port/resources/translations/*_ui.txt` | 564 | the texts of our own options, `[r2_344]` and on, and `[r2_261]` (the files have no comments, so no marker). |
| `port/src/city_map.cpp` | 69 | pause-menu map integration (focus/keys/legend bounds). |
| `port/src/blood_effects.cpp` | 144 | GORE: BIGGER POOLS, LONGER BLOOD, the length of the tracks; `DrawBlood` also puts the marks onto the 3D picture (`PortFrame3D::AddTopDownQuad`); `Tracks`, the tyre tracks apart from `Draw`, for the 3D view. |
| `port/src/blood_effects.hpp` | 2 | `Tracks`, the tyre tracks apart from `Draw`. |
| `port/src/fire_smoke.cpp` | 28 | 3D/TPP hooks for the fire smoke layer. |
| `port/src/frame_loop.cpp` | 114 | frame pacing / 3D frame hooks (`sSwapWaits` and the 3D provider path). |
| `port/src/frame_loop.hpp` | 4 | declarations for the frame-loop hooks. |
| `port/src/glyphs.cpp` | 330 | HD FONTS: the letters of the style fonts from their rebuilt .ttf faces. |
| `port/src/glyphs.hpp` | 20 | its declarations. |
| `port/src/gun_fx.cpp` | 65 | 3D gun effects hooks (3D quads, casings, muzzle flash), and PLAN-VR: small casings that leave the gun to its right. |
| `port/src/menu.hpp` | 32 | declarations for the pause-menu API used by the 3D/pause modules. |
| `port/src/minimap.hpp` | 9 | declarations for the map focus keys / waypoint. |
| `port/src/net_hooks.hpp` | 6 | declaration of `port_Sound3DSpatial`. |
| `port/src/pause_menu.cpp` | 137 | pause-menu hooks for the full-screen tabs and the map page. |
| `port/src/prompts.cpp` | 18 | prompt atlas lookups for the new arrow cells. |
| `port/src/prompts.hpp` | 8 | declarations for the prompt atlas entries. |
| `port/src/saves.cpp` | 4 | a damaged manual save is listed with its previous copy. |
| `port/src/shot_flash.cpp` | 37 | 3D shot-flash hooks. |
| `port/src/twin_stick.hpp` | 10 | declarations of the 3D twin-stick/aim functions. |

| `README.md` | 71 | the reG2-3D section on top (3D view, pause menu, new options, controls, screenshots) and the packaged executable is `reG23D.exe` / `./reG23D`. |
| `port/README.md` | 39 | binary name documented as `reG23D` (build, packages, server, netcode examples). |
| `port/docs/netcode.md` | 16 | netcode examples use `./reG23D` / `reG23D.app`. |
| `port/net/scripts/bot_bench.sh` | 5 | default `BIN` is `build_linux/reG23D`. |
| `port/net/scripts/comfort.sh` | 5 | default `BIN` is `build_linux/reG23D`. |
| `port/net/scripts/fuzz.sh` | 9 | default client binary is `reG23D`. |
| `port/net/scripts/net_check.sh` | 5 | default client binary is `reG23D` / `reG23D.app`. |
| `port/net/scripts/rl_bots.py` | 5 | default binary is `reG23D`. |
| `port/net/scripts/stress.sh` | 17 | default/copy binary is `reG23D`; crash grep matches `reG23D`. |
| `port/packaging/build.sh` | 2 | comment: macOS bundle is `reG23D.app`. |
| `port/packaging/linux/README.md` | 15 | package launcher/binary are `reG23D`. |
| `port/packaging/linux/README-x86_64.md` | 15 | package launcher/binary are `reG23D`. |
| `port/packaging/linux/README-aarch64.md` | 15 | package launcher/binary are `reG23D`. |
| `port/packaging/linux/reG2.desktop` | 3 | `Exec=reG23D`. |
| `port/packaging/linux/reG2.metainfo.xml` | 3 | `<binary>reG23D</binary>`. |
| `port/packaging/linux/reg2` | 18 | launcher starts `bin/reG23D`. |
| `port/packaging/recomplauncher.json` | 13 | program names are `reG23D.exe` / `reG23D` (fork name/repo). |
| `port/packaging/server/README.md` | 29 | server package names `reG23D-server*`. |
| `port/packaging/server/reg2-server` | 4 | server wrapper starts `bin/reG23D`. |
| `port/packaging/server/reg2-server.bat` | 2 | server batch starts `reG23D-server.exe`. |
| `port/packaging/server_package.sh` | 14 | the server package holds `reG23D-server*`. |
| `port/packaging/smoke_test.sh` | 8 | smoke test runs the `reG23D` launcher and `reG23D-server`. |
| `port/web/home/index.html` | 4 | download text names `reG23D.exe` / `./reG23D`. |
| `port/resources.rc` | 1 | Windows version resource `OriginalFilename` is `reG23D.exe`. |

Each of these files has a comment `reG2-3D (docs-3d/UPSTREAM-3D.md): …` at the change site — `--check` ensures that
no hunk is left without a marker.

## New fork files (90) — the 3D layer is in `port/3D/`; the pause-menu header is in `port/src/` (turn 324)

At turn 251 every source file we wrote was moved from `port/src/` and `port/renderer/` into **`port/3D/`**
(37 files, one flat folder) and listed in `port/cmake3d.cmake`: the game-side files are added to `gta2`
(`target_sources`), the GL side to `gta2gl`, and `port/3D` is on both targets' include paths so the files still
find each other and the port's headers by their bare names. The upstream files that name them (`Source/Hud.cpp`,
`Source/MapRenderer.cpp`, `Source/sprite.cpp`, `port/src/fire_smoke.cpp`, `gun_fx.cpp`, `shot_flash.cpp`,
`settings.cpp`, `twin_stick.cpp`, `port/renderer/gbh_api.cpp`, `gl_renderer.cpp`) include them as `3D/...` or
`../../port/3D/...`.

The same turn restored the upstream files our fork had silently reverted (the squash onto a newer upstream kept the
older copies): `Source/ScriptThread.cpp`, `Source/ScriptGosubStack.cpp/.hpp`, `Source/ScriptManager.cpp`,
`port/src/retry.cpp/.hpp`, `rumble.cpp`, `touch_controls.cpp`, `port/web/src/web_input.cpp`,
`port/android/gradle/wrapper/gradle-wrapper.properties`. Nothing of ours was in them; upstream`s own changes (job
fail depth, `FreeToDepth`, `EndCmd`, `port_InVehicle`, `GetCameraModePed`, the frenzy respawn) are back.

3D renderer (`port/3D/`, the GL half, added to `gta2gl` in `port/cmake3d.cmake`):

- `models3d.cpp/.hpp` — loading `.glb` (car, ped, tree models) into the GPU,
- `models3d_draw.cpp/.hpp` — drawing instances, model shaders, sprites as plane textures (edge strips),
- `pass3d.cpp/.hpp` — the 3D pass within the game frame (FBO, composition, frame screenshots),
- `world3d.cpp/.hpp`, `world3d_capture.hpp` — baking the world from game primitives, batching, clipping,
- `tdsprites.cpp/.hpp`, `tdsprites_api.hpp` — top-down view sprites as shadow casters (a card with a texture alpha test)
  and a headerless bridge to `frame3d.cpp`,
- `shader_common.cpp/.hpp`, `scene_shader.cpp/.hpp`, `tex_rgba.cpp/.hpp`, `frame_lights.hpp`.

VR (`port/vr/xr_session.cpp/.hpp`, added to `gta2gl` in `port/cmake3d.cmake` when `REG2_VR` finds the OpenXR and EGL
headers; other builds compile the header's empty stand-ins): the OpenXR session, PLAN-VR stage 2.

3D logic (`port/3D/`, the game half, added to `gta2` in `port/cmake3d.cmake`):

- `frame3d.cpp/.hpp` — the TPP frame: camera, light, models, sprites (test harness `REG2_3D_TEST*`),
- `world3d_bake.cpp/.hpp` — running the game through map blocks (bake) in `MapRenderer`,
- `debug3d.cpp/.hpp` — agent panel/telemetry (`REG2_3D_DEBUGMENU`, `REG2_3D_TELEMETRY`),
- `lights3d.cpp` — `LightGrid::CollectLightsInArea` (moved from `Source/Light.cpp`),
- `maprenderer3d.cpp` — `MapRenderer::PortBeginLayer` (moved from `Source/MapRenderer.cpp`),
- `day_night3d.cpp` — `Lighting()`/`LightingAtHour()` (moved from `port/src/day_night.cpp`),
- `lighting3d.cpp/.hpp` — the 3D light model (sun/moon, shadow, ambient) read from the game day cycle,
- `options3d.cpp/.hpp`, `ped_looks.hpp`, `testapi.cpp/.hpp`, `tpphud.cpp/.hpp`.

Build and tools: `port/cmake3d.cmake`, `tools/` (`atlas/`, `cars/`, `models/` + `blender/`, `audit/`, `repo/`, and `build.sh` at the top — see `tools/README.md`),
`assets/` (models, runtime sheets `details.rgba`/`veg.rgba`, specs), `.gitattributes`, `.vscode/` (portable settings/MCP), `docs-3d/` (this documentation). The local working
directory `dumped/` and custom atlas pages are not part of the repository (`.gitignore`).

## What we deliberately do not touch

- `Source/` apart from the hooks in the table: the game code stays exactly as upstream decompiled it. The **map
  loader** (`.gmp`: `Map_0x370::LoadMap`/`load_chunk`/`load_dmap` + `File::Global_*`; `.sty`:
  `gtx_0x106C::LoadSty`/`load_sprite_index`/`load_delx`) is the original's function for function — checked against
  CriminalRETeam/gta2_re with `tools/audit/audit_map_loader.py` (turn 782: 105/112, 19/19, 49/58 … identical in code
  shape, every difference a listed port hook, `gGmpSlopes` and the file-format structs identical).
- upstream `port/` apart from the table: we change the menu, settings and input only where 3D really has to add something.
- Game assets (the game folder selected by `--data` / `$GTA2_DIR` / `$RECOMPLAUNCHER_DATA` or the per-user folder
  the setup installs into): we read them, never write outside the `addons/` directory, where our generated models and
  atlases go.
