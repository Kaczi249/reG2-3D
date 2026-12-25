# Plan / task queue (reG2-3D) — status as of 2026-12-20, turn 324

Status: build `sh tools/build3d.sh` from `reG2-3D` → `reG2-3D/release/release-linux/reG23D` OK, assets copied to
`release/release-linux/assets` by `reg2_assets`, `git` on `origin/main` (turn 323 was the last pushed commit), the game is stopped.
The living task list is the "Open items" section at the end of `docs-3d/STATUS-3D.md`. Git repo `reG2-3D` (branch `main`, `origin` =
https://github.com/Kaczi249/reG2-3D, `upstream` = reG2-project/reG2, `gta2re` = CriminalRETeam/gta2_re;
`main` = 2 commits above `upstream/main`). Turn details: `docs-3d/STATUS-3D.md`.

## Done in recent turns (for context, do not repeat)
- 235: ornament plates on the flank follow the bodywork (`add_flank_badge`), filter for stretched records; `tools/audit/audit_car_models.py`;
  own material + bumper texture (`car_bumper`, `assets/atlases/details.rgba` from `tools/atlas/detail_textures.py`);
  paint without rim stripes; TPP HUD: car sprite under the crosshair above the radar (`AimCar`, `port/3D/tpphud.cpp`).
- 236: lamps in the models glow like in the sprites (delta bits `mDamagedAreas` → `Instance::mLampFront/mLampRear` → `uGlow`);
  fixed `uLampBroken`; light budget 128→256 + better selection stickiness (`REG2_3D_LIGHTCOUNT` for A/B); paint with fallback
  by luminance; audit `--seams` / `--slivers`.
- 237: clouds darken without the sun (`day` in `kSkyFS`); pause panel sticks to the side vertically; threshold strip
  from 20% to 4.5% of the height (`build_threebox`); removed unused assets (`car.rgba`, `ped.rgba`, `veg.png`,
  `assets/player-atlas`) — `assets` 21→16.4 MB.
- 238: TPP camera — snap only >2.6 rad (it was 0.6: fast mouse rotation jumped), adaptive smoothing constant
  (0.075 s / 0.032 s); rounded corners of all windows (`kGlassCorner = 0.34` in `add_glass_panel`), 83 models rebuilt.
- 239: pool objects (lamp posts/glows) drawn as billboards in TPP within a 46-tile radius, if the game has not
  drawn them yet, and they already have `mpVisualShape` (`sSpritesSeen` + loop over `gObject_2C_Pool` in `PresentTpp`);
  pause panel matched to content also horizontally and **centred**, hint row centred under the panel.
- 240: traffic light models — `obj_170.glb` (post + bracket + housing with three dark lenses) for
  `traffic_light_hull_170` (sprite `code_obj1` 548) and `obj_255.glb` (one lit lens) for
  `traffic_light_lighting_255` (sprites 549/550/551 = red/green/amber); the hook adds the lens at the right position
  per the sprite offset (0 red / 1 green / 2 amber), colour taken from the texture (`ReadTrafficLampLook`),
  emission `uGlow`/`uGlowColour` grows after dusk; `ObjSlot` has slot 2 for the `traffic_lamp` material;
  `REG2_3D_DUMPATLAS` now takes the number of sprites of the type instead of a hard-coded 512 (548+ was cut off).
- 242: night lighting optimisation (2.5× fps at night): the light loop in `Shade` rejects a light by
  `uDynPosRange` alone (dot + comparison) before fetching colour/beam/slot; 256 lights grouped by 16
  (Morton sort + group sphere `uDynGroup[16]`, the shader tests one sphere per group); `UploadLight` does not send
  light arrays in depth passes; lamp shadow tile cache (position + `ShadowCasterHash`) and skipping lamp slots
  outside the camera frustum. Night 150 → ~280 fps (period 6.4→3.2 ms), day unchanged.
- 241: skybox and clouds at night (`kSkyFS` in `pass3d.cpp`): new uniform `uDay` (`1 − Night()`); clouds lit per
  the clock (previously `day` computed from the luminance of `uSunColour` = tint ≈ 1 all night → white clouds at night),
  day: `mix(uHorizon, 1, 0.35)·1.12`, night: dimmed `nightLit`; gradient with horizon glow towards
  the sun/moon, clean sun/moon disc with a tight halo (no burnt-out blob), stars after dusk
  (direction hash, twinkling, covered by clouds). Measured: night `mean` 35→23, `std` 29→11, day unchanged.
- 243: top-down crash (GPU hang `amdgpu ring gfx_0.0.0 timeout`): the 3D model shader again bound the detail
  texture (`uDetail`) on unit 5 = `kLightCellUnit` of the top-down light grid → `LightSum` read a foreign
  texture and looped billions of times when the primitive had a 9th light (transition to the grid). `uDetail` → unit 11,
  `Flush` binds `mLightCellTex`/`mLightIndexTex` on 5/6 on every state rebuild, restored `LightSum` guard
  (`LIGHT_INDEX_HEIGHT`); 2D day/night at 171.5,114.5 and TPP → 2D without a crash.
- 244: git repo in `reG2-3D` (previously just a folder): `main` on `origin/main` (`Kaczi249/reG2-3D`, commit
  `083a15b10` "reG2-3D: 3D/TPP view..." on top of upstream `81d6e0420`), plus `build-cmake/` in `.gitignore`
  and remotes `upstream`/`gta2re`; `core.fileMode=false` (disk mounted with the +x bit on everything), submodules
  `3rdParty/*` uninitialised (files are on disk, `.gitmodules` in the repo).
- Main menu font: checked by the user — OK (measurement: 163/255 in modern, 191/255 in `REG2_3D_LIGHTING=classic`;
  the suspicious fix was reverted, because `TopDownLit()` is true also for the frontend).
- 245: lamp shadow dots in top-down — sprite cards in the lamp atlas went through the sun projection (`uLampPass > 1.5`
  was never true at 0/1) → `> 0.5`; pedestrians in shadow maps are 3D models (`PedShadow`, like cars), cards
  only for objects/fallback and "facing the sun" (`mFacesSun`), card hash by fields; TPP camera orbits around
  a standing character (the body keeps `mRotation`, turns only when attacking).
- 246: weapon models in hand (`assets/models/weapons/wpn_0..3.glb`, `tools/models/blender/build_weapon.py`): `wpn_` = `mKind 6`,
  `FindWeapon`, `AddPed(..., weaponModel)`, shader with `uAttach`/`uAttachMatrix` (the weapon follows the `Hand.R` bone matrix
  instead of skinning, also in shadows/lamps); pedestrian animation in place: `PedGait` gets `Char::mAnimationState`
  and at `Walking_0`/`Running_1` without distance covered ticks a step on the cadence of game frames (walk 0.8 s, run 8/15 s),
  instead of freezing mid-step.
- 247: traffic lights without the post (only the housing, `obj_170.glb` 276 tri) and larger lenses (radius 0.030 →
  0.042, lit disc 0.74/0.86 R → 0.86/1.02 R); frame pacing when the swap does not wait (hidden/minimised window):
  `sSwapWaits` in `frame_loop.cpp` paces one frame per refresh instead of two (288 → 144 fps hidden); GPU at 100 %
  traced to a leftover hidden test instance plus that half-refresh pacing.
- 248: documentation translated to English (`docs-3d/*.md`); English is the language for docs and comments from now
  on ("tura NNN" -> "turn NNN").
- 249: car damage from the game's own bits — dents in the corner that was hit (`BottomRightDamage_2` = front-left …,
  floor 0.40), cracked windscreen on `WindshieldDamage_4` (`uCrack`), wreck squash on `IsMaxDamage()` (`uWreck`);
  gun effects in 3D (`gun_fx.cpp` behind `TppActive()`: smoke at muzzle height, casings on effect slot 5 as 3D
  quads/ground decals, muzzle flash frames 197..204 as an additive star with the new `noDepth` effect pass);
  `CarPoseAnim` — ped poses for `Entering_Car_6`/`Carjacking_9`/`Exiting_Car_7`/`Getting_pulled_out_of_car_8`/
  `Electrocuted_17`, charred corpse colours; test hooks `REG2_3D_TESTWRECK`, `REG2_3D_TESTPOSE`.
- 250: TPP camera — `BestBoomPitch` bisection instead of the snapping pitch ladder, eased fit offset and boom
  length (no first person next to walls, no jump under an obstacle); `tools/` grouped into `atlas/ cars/ models/
  audit/ repo/`; `docs-3d/RE3-NOTES.md` (GTA III camera study); `sync_upstream.py`/`upstream_report.py` git-based,
  upstream/main merged, base sync from gta2_re.
- 251: all our source files in `port/3D/` (listed in `port/cmake3d.cmake`, `port/CMakeLists.txt` back to one
  include line); the ten upstream files our fork had reverted restored; `reG2-3D` markers on every hooked hunk
  (`upstream_report.py --check` green, 41 modified upstream files).

- 252: 3D car damage visible at last — the corner flags were read right but the dent was 0.007 cells deep (the shader
  squared the corner strength and the corner floor was 0.40); corners are `0.55 + 0.45·damage` and the shader uses
  the strength straight (0.085 + 0.018 wrinkle), so a flagged corner moves ~0.043 cells (9 % of the car's width);
  `REG2_3D_CARDBG=1` logs a hit car's damage and bits. Schmidt raised from 0.2475 to 0.312 cells (the hypercar's
  hard-coded 0.66 replaced by the profile's own 0.84 — height is `fraction × width` and its sprite is 24 px wide);
  car paint smoother (Gaussian shade field σ 2.2 over a wider paint mask, highlights grown into the paint as a soft
  sheen); ped weapon hold reworked (shoulder + elbow angles put the barrel level instead of swinging the whole arm
  out — the zombie pose); `REG2_3D_TESTWEAPONMODEL`; why top-down shadows are sharper than TPP explained in
  `RE3-NOTES.md` (map density 0.63 cm vs 1.56 cm near / 6.8 cm far, plus the distance-widened kernel).

## Queue (in this order)

### 1. Traffic lights — DONE (turn 240)
- Finding along the way: `light_165` is a **light object** (`behavior light_11`, invisible, used by cars and
  street lamps), not traffic lights. Real traffic light objects from `Source/TrafficLights.cpp`:
  `traffic_light_hull_170` (1 sprite `code_obj1` 548 = 22×20 px) and `traffic_light_lighting_255` (3 sprites
  549/550/551 = 18×4 px, offset 0/1/2 = red/green/amber).
- `tools/models/blender/build_traffic_light.py` → `assets/models/objects/obj_170.glb` (post from the ground, bracket, housing
  0.34×0.31 with three dark lenses; materials `traffic_body/panel/dark/steel/steel_dark`,
  `traffic_lens_red|amber|green`) and `obj_255.glb` (lens `traffic_lamp`, tinted at runtime).
- `frame3d.cpp` (`HideSprite`): both objects → models; `ReadTrafficLampLook` takes the most saturated pixel
  of the sprite (pure lamp colour), `offset = mTypeSpriteIdx - mBaseSpriteIdx` selects the lens (x = ∓0.09375),
  emission `uGlow = 0.45 + 0.55·night`.
- `models3d_draw.cpp`: `ObjSlot("traffic_lamp") = 2` → colour from the instance + `glowColour` from `mColours[2]`
  (the phone is still on slots 0/3).
- Checked in TPP (`wil`, intersection 168,112: light 167,114 rot 270 and 171,118 rot 0) — day 13:00 and night 22:00:
  three phases glow in the right lenses (red on the left of the driver), full emission at night.

### 2. Shader tuning/optimisation — DONE (turn 242)
- A/B (`REG2_3D_PROF=1`): night 150 fps / period 6.4–6.9 ms (`lamp shadows` 2.2 ms CPU, `present` 3.5 ms) vs day 500 fps /
  2.0 ms; `NOLAMPSHADOW` 154 fps, `NOSHADOWS` 166 fps — after turning off shadows the night stayed at ~6.5 ms, so the bottleneck
  was the loop over 256 lights per pixel in `Shade()` (not a single light).
- `kMaxDynLights=256` from 128 was not to change fps, but that is because the candidates are always a full 256 — cap 128
  was not cutting anything; 64 gave 222 fps, 16 → 276.
- What was done: (1) `Shade`: rejection by position/radius alone, only then colour/beam/slot; (2) groups of 16
  lights (Morton + sphere, `uDynGroup`), sphere test per group; (3) `UploadLight` skips light arrays in depth
  passes; (4) lamp shadow tile cache + skipping slots outside the frustum. Result: night ~280 fps (3.2–3.6 ms), day unchanged.
- Post-pass (`GODRAYS` 0.55, `FLARE` 0.50, `DOF` 0.75, `MOTIONBLUR` 0.65, `REG2_3D_NOPOST`): A/B `NOPOST` at night
  236 vs 237 fps — cost ≈ 0 %; the values stay.

### 3. Minor / open
- `--slivers` in `tools/audit/audit_car_models.py`: needles in the windows (up to ~478 in car_086) and bodywork (up to ~150) — a candidate for
  clean-up in `add_glass_panel`/`add_screen_glass_panel`.
- Open issue: night-time "popping in" of lights — after turn 239 (object billboards) and 236 (256 lights) to be confirmed
  in the game; if still present, check `REG2_3D_LAMPDBG=1` (light list) and `REG2_3D_AIMDBG`.
- Camera candidates from the second GTA III pass (`docs-3d/RE3-NOTES.md`, turn 252): the two-position boom test of
  `CCam::FixCamIfObscured` (test the eye at the current yaw and at the heading the view is swinging to, keep the
  shorter), a vehicle camera that follows the car's own ground pitch, and a rate-limited (`WellBufferMe`-style)
  follower instead of the exponential smoothing.
- Shadow density: the top-down box is 52 cells over 8192 texels (0.63 cm), the 3D near cascade 64 cells over 4096
  (1.56 cm) and the far one 560 over 8192 (6.8 cm). Turning the near cascade tighter (24 instead of 32 cells) would
  get closer to the top-down look at the cost of an earlier changeover to the far map — not done, the user asked for
  the reason, not a change.

## How to test (without windows — the user does not want them)
```
cd "GTA2 DATA" && DISPLAY=:0 RECOMPLAUNCHER_DATA=/tmp/adump SDL_AUDIODRIVER=dummy GTA2_NO_MESSAGEBOX=1 \
  REG2_3D_HIDDEN=1 REG2_3D_NOKEY=1 REG2_3D_API=4599 ../reG2-3D/release/release-linux/reG23D > /tmp/run.log 2>&1 &
```
~33 s start; `tools/audit/gameapi.py` (`Game(4599)`, `view('tpp')`, `tp x y`, `dist`, `yaw`, `hour`, `key`, `shot path`, `state`).
`/tmp/adump` = test data (symlinks to `GTA2 DATA/{data,player,test,addons}` + its own `gta2_registry.ini`;
`skip_frontend=1`, `day_start=12`). One instance at a time; kill with `kill -9 <PID>` (not `pkill`).
Screenshots only from properly loaded terrain (teleport into an unbaked area gives "under the map" — do not do that).

- 253: the bars standing out of the car models were the **glass casting shadow** (panes 2 mm off the cabin written
  into the sun/lamp depth maps; skipped now: `carGlass && (shadowPass || lampPass)`); the dent rebuilt as a coherent
  corner crush along the car's axes (no torn seams, wheels excluded, 0.62 half width × 0.34 half length at full
  strength); shadows unified (both views sample one 32-cell box at 8192, fixed kernel; only the far map widens);
  HUD/menus unlit in the modern scene (`DrawPrim` screen quad); `PedIsDown` reads the animation state so knocked-down
  bodies lie; spear/belt strips follow the flank, mirror and screens sit on the cabin's own section; all 83 cars
  rebuilt; `REG2_BUILD_SKIP` added.
- 259: border collision wall no longer dressed as a facade; pickups (41, 69) get a recessed cargo bed with rim walls,
  headboard, tailgate and ribs; the invented crane models dropped — `HideSprite` lays the game's own crane art flat at
  the crane's own z, lifted one cell (`kCraneArmLift`) so cars pass under the arm, held by a one-block mast model
  (`build_crane_mast.py` -> `obj_137.glb`), drawn from the crane pool every frame (`AddCraneArt` — the sprite
  hook only sees parts inside the game's ten-cell drawing range), turning with the crane and casting its shadow
  (flat cards keep their plane in the depth passes now); truck-cab height complaint: the arm is no longer raised to
  an invented 1.8 jib plane;
  tractor/truck/bus
  heights lowered (Truck Cab 0.68, Bus 0.78 of a cell), all 83 cars rebuilt; top-down water flagged by tile number
  (`kGbhFlagWater`) after the texture pointer match was measured to never hit, and the no-mirror Fresnel floor lifted.
- 258: crane parts as models (`build_crane.py`, `AddCraneModels`, `HideSprite` skips their billboards); lying arms as a
  roll in the body's plane (no more arms out of the pavement); belt strip / vent plates / belt mirror box dropped, door
  seams per side, screens rounded by default (corner share 0.22), all 83 cars rebuilt; cars lean on ramps
  (`CarSlopeTilt` + `uTilt`, zero on flat road); tools in English and `ROOT` fixed.
- **Open items**: the ordered task list (the user's list of turn 259's end + what that session left behind, with the
  findings that save time) lives in [STATUS-3D.md](./STATUS-3D.md), section "Open items (merged from NEXT-PLAN.md,
  turn 264)" — the separate NEXT-PLAN.md notebook was merged there and deleted.
- **Still open**: colour parity measurement (`tools/audit/audit_colour.py` — the two views still differ in brightness
  and tint), the mirrored texture on the gantry-mounted box near cell 147,18 level 3 (TPP shows the art from the other
  side, top-down is right), the next step of the lacquer work, and a check that the lowered trucks really clear a deck
  in game (the model heights are measured; the drive-under was not reproduced).
- 275: Windows (llvm-mingw) and Android builds — `near`/`far` MinGW macro fix in the 3D sources, quoted
  `-ffile-prefix-map` flags in the Android Gradle file; build trees in `build/build-<target>`, runnable outputs in
  `release/release-<target>`, toolchains in `build/tools/`, `tools/build-release.sh <target>`; `build/` and
  `release/` ignored by git.
- 276: Android TPP fixed — the 3D light tables (256 dynamic lights + 16 lamp slots) are std140 uniform blocks instead
  of plain uniforms, so the world/model shaders link on a GLES 3.0 phone again; the light count and the lamp slots a
  frame fills are device numbers (`REG2_3D_DYNLIGHTS`, `REG2_3D_LAMPSLOTS`, Android defaults 96/8); `precision highp
  int` in the GLES header.
- 277: Android quality profile — 3D target scale, shadow map sizes and snap, sun PCF kernel radius, cloud shadow,
  sky cloud march steps/octaves, post and water reflection: all device defaults (Android smaller/off) with switches,
  desktop values unchanged and verified pixel-identical; 270 -> 1085 fps on this machine with the Android profile.
- 278: Vulkan backend for the 3D view, stage 0 — vk3d (SDL-loaded Vulkan, off-screen target, SPIR-V embedded at build
  time) with the sky pass verified against the GL sky (mean diff 0.55/255), `vksky` API command, plan in
  docs-3d/VULKAN-3D.md; top-down view, HUD and window untouched on OpenGL.
- 279: audit of the Vulkan stage 0 — clip-Y flip moved into the vertex shaders (no more double inversion), Shutdown
  latch, `vksky` guard without a backend, glslc target-env; VULKAN-3D.md carries the audit table and the full V1–V5
  work list with the inventory (programs, vertex formats, targets, pass order, per-instance data, textures).
- 280: Vulkan V1 — shared GLSL moved to `port/3D/shader/` (embedded for GL, included by the SPIR-V) and the world
  pass in `vk3d.cpp` (`WorldShot`, `vulkan3d/world.*.glsl` + `world_frame.glsl`), frame block `GetWorldFrameValues`
  shared with `UploadLight`, two light tables as UBOs, mips, cut-out depth bias; `vkworld`/`glworld` API commands and
  `REG2_3D_VULKAN` (retains the CPU geometry). World geometry vs the GL target: 0.002/255 mean; clouds differ 3.5/255
  (the `sin` noise hash rounds differently in the two compilers).
- 281: task 0 finished — the remaining GL programs (models, sprites, tdsprites, sky, world depth, post, present) moved
  to `port/3D/shader/` (embedded for GL, `PortShaderText::*`), and the Vulkan sky wrappers now include the shared
  sky body instead of carrying a copy; Vulkan SPIR-V, Linux run (`shot`/`glworld`/`vkworld`/`vksky`), Windows and
  Android builds green.
- 282: Vulkan V3 (world-only) — sun far/near shadow maps and the 4x4 lamp atlas rendered by `WorldShot` as depth-only
  passes of the world batches (reusing the world shaders with push `shadowPass` 1/2, per-pass frame-buffer slices
  through a dynamic uniform buffer, D32 targets, nearest/clamp sampler, cut-out alpha test, lamp polygon bias), sampled
  by the colour pass; shadow maps keep GL's clip Y (only Z remapped); `REG2_3D_NOMODELSHADOW=1` makes the GL depth
  passes skip models for the comparison; `glworld` vs `vkworld` 0.15/255 day, 0.04/255 night, 0.48/255 with 16 lamp
  slots active (edges only).
- 283: Vulkan V2 part 1 — the model program's meshes: capture of the GL model draw loop (`vk_models.cpp`: uniforms
  via `glGetUniformfv` per bone element, five texture units + registry of uploaded pixels), `shader/models.*.glsl`
  made dual-compiler, `vulkan3d/model.vert/frag.glsl` + `model_frame.glsl` (dynamic `ModelFrame` block),
  `BuildModelPipeline` and the model draws after the world in `WorldShot`; commands `vkmodels`/`glmodels`; ped
  0.25/255, car 0.11/255, night 0.09/255 mean; sprite cards/flames/effects remain for V2 part 2.
- 284: Vulkan V2 part 2 — the sprite program's quads (sprite cards, flames, effect quads): `SpriteDraw` capture with
  a shared `mSeq` ordering the whole model/sprite pass like the GL frame, `shader/models_sprite.*.glsl` made
  dual-compiler, `vulkan3d/sprite.vert/frag.glsl` + `sprite_frame.glsl`, five blend/depth pipelines, effect
  textures at `kLinear`; ped+sprites 0.19/255, bubble 0.064, night 0.017–0.034, `TESTFX` 0.083.
- 285: Vulkan V3 casters — the models and sprite cards of the GL shadow passes captured (`mPass` far/near/lamp slot,
  capture armed at the top of the frame, shadow caches forced on the capture frame) and replayed into the Vulkan
  shadow maps (depth-only model/sprite pipelines, lamp bias, caster buffers and sets); `vkmodels`/`glmodels` now
  compared without `REG2_3D_NOMODELSHADOW`; ped 0.13/255, bubble 0.085, night (16 lamps, 2391 caster models) 0.13.
- 286: Vulkan reflection target — `vkreflect <png>`: the water mirror rendered by `WorldShot` in reflection mode
  (transparent clear, no sky, the GL reflection world cull — no sea ring, no alpha batches, 60-cell reach — and the
  reflection pass's own model/sprite lists), 0.071/255 mean, 0.12 % > 8 vs `REG2_3D_REFLECTIONSHOT`.
- 287: Vulkan colour pass samples the water mirror — persistent half-frame target (`EnsureReflectTarget`), binding 6
  in the world sets with `uReflectionOn` (row 14.w), the `vkmodels` shot's reflection pre-pass; sea view 959k px
  change on/off, same-frame `vkmodels` vs `glmodels` 1.44/255 (clouds).
- 288: Vulkan post pass — `shader/post.frag.glsl` dual-compiler + `vulkan3d/post.vert/frag.glsl` + `post_frame.glsl`
  (14 rows from `FillPostValues`/`GetPostFrameValues`), `WorldParams::mWithPost`, second colour target + readback;
  `vkpost`/`glpost`: 0.21–0.37/255 mean, pre-post vs post 0.38.
- 289: Vulkan per-frame composite — `WorldShot` pixel output, `RenderFullFrame` (world+models+mirror+post),
  `REG2_3D_VULKANFRAME=1` → `CompositeVulkanFrame` draws the Vulkan picture into the game's target with the present
  program; composed `shot` vs GL 0.53/255 mean.
- 290: Vulkan V5 part 1 — static world cache (tiles, dummy, water map, world vertex buffer across shots, keyed by
  `PortWorld3D::VulkanGeneration()`); per-frame path 259 → 646 frames / 60 s, picture unchanged (vkpost 0.245, vkmodels 0.31).
- 291: Vulkan V5 part 2 — shadow map cache (`ShotShadowCache`: far/near maps, lamp atlas, render pass, framebuffers,
  sampler across shots); 658 frames / 60 s (646 before, 783 without shadow maps); night post 0.081.
- 292: 3D ambient occlusion — the ENHANCED top-down preset's baked AO volumes now light the 3D view too, through one
  shared `SceneOcclusion` (GL units 10/11, Vulkan bindings 9/10 + frame row 23); GL 3D 45.25 → 41.36 mean brightness,
  `vkmodels`/`glmodels` 0.09/255, top-down unchanged.
- 293: 3D flat ambient — `Shade` takes `uAmbientLight` as the top-down shader does (hemispherical `SceneAmbient`
  deleted), so the 3D base = top-down 1:1 on walls too; walls +4.8 % (the 0.95 factor), road unchanged, vk/gl 0.085.
- 294: 3D top-down pose taken from the game's own camera (`CurrentTopDownPose`: camZ+8 cells high, focal
  `mScreenScale.x`) — the old 4.8-cell pose at the 60° lens leaned walls 3.3x more than the 2D frame; swoop and the
  `REG2_3D_TOPDOWN3D` audit view use it; 2D/3D pair correlates 0.77 at scale 1.00.
- 295: car pipeline review checked against `build_car.py` (side profiles, contour parts, door art, fastback/bubble/
  hypercar, bow/post all already there); new plan-fidelity column `plan` in `carcheck.py` (`plan_iou`, 0.909–0.990,
  mean 0.958, gate 0.90, 83 cars 0 flagged).
- 295: top-down side walls — the face-normal flip takes the real top-down camera (`uFaceEye`, not the core's fake
  14-cell-south `uEye`) and the 3D world applies the game's per-face tile shade (`SceneFaceShade`, frame rows 24/25),
  so a wall measures 0.999 between the 2D and 3D frames (was 1.61); frame diff 9.83 → 5.76.
- 296: `build_car.py` — `screen_bow_warp` on the one-box/cab/tractor windscreens (`add_screen_glass_panel(..., follow=True)`),
  door-span overlap split at the midpoint / measured wins (cars 12, 18, 33, 42, 63, 69, 76 rebuilt); `carcheck.py`
  `door` column + `DOOR_SPAN_TOL = 0.030` (83 cars, 0 flagged).
- 297: `tools/cars/` consolidated 12 → 5 files by topic (`spritescan.py` = parts + sections + rim + doors; `carparts.py` =
  parts + paint map; `vehicle_types.py` = roster + profiles; `sprite_study.py` = study + anatomy + sheet; `cars.py`);
  old commands become subcommands, outputs verified bit-identical, 83 specs regenerate equal.
- 298: `build_car.py` hardened — `validate_spec` (required fields, finite/positive numbers, >= 2 stations, known
  kind, table numbers), ragged glass grid raises, `check_mesh` (abort on empty/non-finite/bad material slot; log
  zero-area/boundary/non-manifold), export mkdir + result/file check; 10 negative spec tests exit 1 with the field;
  all 83 rebuilt byte-identical, carcheck 0 flagged.
- 299: last colour gap — the 3D world takes its face shade from the game's own captured draw colour (eight live
  `set_shading_lev` groups via a per-vertex `aShade` code, so diagonal walls / corners / slopes / a runtime shading
  change all follow the 2D), and the tile sampler follows `gl_texture_filter` (was NEAREST magnification against the
  2D's anisotropic linear). Inner-frame diff 5.45 → 2.60 / 3.80 → 2.63 / 3.90 → 1.65, grazing wall 1.43 → 1.055,
  vk/gl 0.011.
- 300: pause-menu black-panel geometry restored to upstream `menu.cpp` bounds, retaining `SHADERS` and `3D VIEW`;
  a separate GTA2-colour header is added by `PortMenu::Draw` (`pause_menu_gta2.cpp`).
- 301: car texturing extracted to `docs-3d/car-texturing-fragment.md` (shader `PlanUv`/`PlanRimUv` + sampling/lacquer,
  the rim/end/class texture builders, the draw uniforms, `frame3d.cpp`); the test car now takes its colours from
  `REG2_3D_TESTSKIN` via `ReadCarLook` (was the fixed red `kTestCar`). Re-check after the fix: arch lips/fender domes
  sample the sprite's wheel pixels (2-3x darker than paint), nose/tail caps are `uEndTex` stripes, the 0.90 lacquer and
  the 25-tap average flatten the top surfaces, glass is a tint only.
- 302: pause menu now says `PAUSE MENU` on its root page and shows the selected action plus a contextual details card
  in the unused right column (`PortMenu::Draw` → `pause_menu_gta2.cpp`); original panel bounds and actions are
  unchanged. Linux build and hidden 2560x1440 screenshots verified `RESUME`/`MAP (M)` navigation and descriptions.
- 303: replace the old pause panel with a full-screen layout and bottom `LOAD` / `BRIEF` / `MAP` / `STATS` /
  `OPTIONS` / `GAME` tabs; disable categories with no content, suppress colliding legacy hints, and retain the
  existing settings pages (`SHADERS`, `3D VIEW`). Linux build and hidden 2560x1440 keyboard test passed.
- 304: direct `BRIEF` / `MAP` / `STATS` content, no visible redundant `BACK` row, menu-font map legend and responsive
  compact map hints; map viewport remains clear of the header and tabs. Hidden 2560x1440 screenshots and Linux build
  verified.
- 305: the car sprite is baked into a texture the models' own uv address (`build_car.py` `PLAN_UV_REGIONS`/`bake_plan_uv`
  + `models3d_draw.cpp` `BuildCarSheet`/`CarSheetTexture`), the shader only samples it (`REG2_3D_CARSHEET=0` keeps the
  old plan path, `REG2_3D_CARSHEETDBG=1` dumps the sheet); arch lips/mudguards take the flank panel colour (no more
  tyre-coloured fenders), the shader lacquer is gone, flank/end panels are one colour above the band; 83 models rebuilt,
  carcheck 0 flagged, hidden-game A/B on 0/11/36/42/46/68.
- 306: one renderer at a time — `PortPass3D::VulkanOnly()`: with `REG2_3D_VULKANFRAME=1` the GL 3D passes only feed
  the model/sprite/caster capture (no world, no cards, no sky, no GL post, no Compose, no shadow-map clear); the motion
  blur's previous camera is advanced by `AdvancePostCamera` instead of `PostProcess`. Picture identical to the
  both-renderers mode (`REG2_3D_VULKANBOTH=1` for the A/B) to 0.004/255; GL passes 8.6 -> 3.8 ms a frame; the remaining
  cost is the Vulkan readback (25-32 ms of the 45-56 ms shot) and the shadow maps rendered twice a frame.
- 307: remove the overlapping pause-selection card and all decorative pause-menu frames; use red text for the active
  item/tab and center a compact, translated-label tab row with matching click targets. Hidden 2560×1440 GAME/MAP views
  confirm the unframed layout and root menu no longer overlaps.
- 308: wheels/arches sized to the tyre — `car_wheel_radius` now uses the sprite's own measurement (`wheels[].ry` is
  the radius; was halved and clamped to 0.90 = no effect) within ±15 %, `ARCH_RADIUS` 1.30 → 1.10, the `arch_liner`
  drum margin 18–50 mm → 7–16 mm, the arch-lip flare 42 mm → 22 mm, one-box `wheel_scale` van 1.30 / bus 1.15 → 1.0;
  83 models rebuilt, carcheck 83/0, hidden-game shots on 0/11/36/42/46/68.
- 310: centre the pause root and its page title, split the larger `LOAD`/`BRIEF`/`MAP`/`STATS`/`OPTIONS`/`GAME`
  labels into two rows with matching click areas, and replace the old top text with a bottom-right legend that follows
  keyboard, gamepad, or touch input; build and hidden-game checks at 2560×1440.
- 309: Vulkan readback in cached host memory (HOST_VISIBLE|HOST_CACHED|HOST_COHERENT, fallback to the old pair) —
  24.6-32.5 ms -> 2.0-2.9 ms — and the composite uploads the readback straight (`uFlipY +1`, no 14.7 MB flipped copy);
  frame 82 -> 56 ms, 12 -> 17-18 fps. `REG2_3D_VULKANFRAMEDBG=1` now prints build/gpu/readback and the build steps:
  the build (~10 ms a shot) is the captured model buffers and textures, not pipelines.
- 311: split rear window — `spritescan.SpriteParts._rear_split` (a hole in the glass mask, rear windows only; the
  windscreen `_split_post` brighter-centre reading misfired on plain rear glass), spec `glass.rear_window_split`/
  `rear_post`, `build_threebox` rear post on the screen's rake; cars 0 Romero, 35 Benson, 42 A-Type, 62 Trance-Am;
  83 specs regenerated, 4 GLBs, carcheck 83/0, hidden-game check on Romero.
- 312: pause-menu legend draws arrow pictures for up/down (keyboard keys and all four d-pad arms; `prompts_atlas.py`
  turns the left cells, atlas 928 -> 1008 px), Enter opens the selected section, and Escape returns from a `MAP` /
  `STATS` / `BRIEF` or settings page to the tab root and resumes only from the tabs; Linux build and hidden-game
  2560×1440 navigation checks on MAP, STATS, OPTIONS and GAME.
- 313: screens taper in plan — `spritescan._glass_band` keeps the connected pane blob (not the outermost glass pixel,
  whose glints read 0.73-1.05 where the pane is 0.44), fits `half_front`..`half_rear` with Theil-Sen and measures the
  corners against that taper; the spec carries the taper; `build_car` reads it in every screen path (threebox in the
  sprite band's own z span). Romero rear window 0.44 → 0.23 (the sprite's V); glass-plan error 0.186 → 0.137 over the
  30 changed cars; 83 specs, 30 GLBs, carcheck 83/0.
- 314: V-shaped rear window runs to its apex — `spritescan.SpriteParts` keeps `glass_like` and `_glass_band` measures
  `apex` (walking the pane tips past the band), spec `glass.rear_band.apex`, `build_threebox` ends the cabin at the
  apex (plan tapered with the sprite's own line) and lays the pane to it (`screen_panel(..., taper_fn=...)`); 7 cars
  (0 Romero, 5 Beamer, 13 Minx, 35 Benson, 48 Meteor, 62 Trance-Am, 70 Z-Type); 83 specs, 7 GLBs, carcheck 83/0.
- 315: the Vulkan shot's build was the captured assets, not the pipelines: one image per captured texture keyed by a
  registry version (vk_models `mVersion`, `EnsureModelTexture`) and one vertex/index buffer per model mesh
  (`ShotMeshFor`) shared by the colour pass and the casters; also fixes the caster model group that kept every model
  caster out of the Vulkan shadow maps (0 -> 781 far / 392 near of 1173). Build 10.4-13.9 -> 1.8-2.0 ms a shot, frame
  54-57 -> 16.5-16.8 ms (17-18 -> ~60 fps); vkmodels/glmodels 0.270/255 (cloud band only).
- 316: pause focus model — the tab bar takes all four arrows over the 3×2 grid and Enter hands the input to the tab's
  page (map controls, items, or the load warning); Escape climbs one level and resumes only from the tab bar. All pause
  pages centred (blocks for options/controls/saves, rows for lists, vertical centre 66..408); LOAD tab opens the load
  warning directly (no LOAD GAME row); MAP page moved into `pause_menu_gta2.cpp` with its zoom/centre buttons and a
  separate LEGEND button (L / pad Y, legend panel on the right), navigation hints in the pause legend and held map
  keys gated by page focus (`PortMinimap::SetCityMapKeys`). Build + hidden 2560×1440 checks on MAP, STATS, OPTIONS,
  GAME, quit page.
- 317: the Vulkan shadow maps are rendered once per frame — the colour shot reuses the reflection shot's sun far/near
  maps and lamp atlas (key: sizes, caster counts, world generation, light rows 9..13/15..19; `FrameSerial` keeps the
  reuse inside one captured frame). Colour shot gpu 5.5 -> 2.3 ms, frame 16.0 ms / 61 fps idle; shared vs per-shot
  (`REG2_3D_VKSHADOWEACH=1`) 0.001/255.
- 318: nose/tail panels — `BuildCarSheet` takes the sprite's own end rows (10 % of the art height, read 1:1 from the
  sharp upscale) over the bottom of the face with the car's paint above, instead of stretching the 2-row end band
  over the whole tail (`EndTexel` removed); truck cab windscreen — `build_tractor` reads the band against the body
  half (0.59 of the width, was 0.44), stands the rake on the new `glass_rows` measurement and stops the screen under
  the roof (24 % of the cab height, was 42 %). 83 specs, 63/64 rebuilt, carcheck 83/0.
- 319: pause tabs packed to their labels — `MeasureTabs` (label widths in the menu fonts, a pad and a 12-unit gap per
  column, block centred in x 10..430, rows 22 apart) shared by drawing and hit testing; mouse — `ClickTab`/
  `ClickPauseTab` (a click opens the tab's page and focuses it, an empty tab keeps the bar), the bar's hover
  (`HandleMouse` and `HoverPauseTab` for the map page), `LineAt` on pause pages takes the nearest row's letters
  (the 12/14-step pages hit the row below before); the map's LEGEND button and tab clicks routed through
  `Apply`; test API `mouse <x> <y> move|down|up|click|right|wheel [n]`; Android APKs rebuilt.
- 320: model viewer — models folder auto-detected (`assets/models`, else the release tree's), every folder listed as
  a group (weapons added: 103 models in 5 groups), and the original game sprites shown: `find_atlas`/`--atlases` reads
  the atlas packed from the game dump (`car_body.json`), `/sprite/<group>/<id>.png` serves the cropped art (4× nearest)
  and the info panel shows it as a card.
- 321: shared image instead of the readback, built end to end: Vulkan exports a linear RGBA8 image as a dma-buf
  (VK_KHR_external_memory_fd + VK_EXT_external_memory_dma_buf), the shot copies the picture into it (colour shot
  readback 2.7 -> 0 ms, 84 vs 76 fps with REG2_3D_VKSHARED=1), GL imports it with GL_EXT_memory_object_fd — but the
  imported texture samples empty on this Mesa EGL/GLES context (no DRM modifier on the exported image); the switch is
  off by default, the readback stays shipped, next step is the EGLImage route.
- 322: session close — Vulkan summary (t306 one renderer, t309 readback cache, t315 asset caches + model casters, t317
  shadow maps once per frame, t321 shared-image hand-off opt-in) and the next job written down: shader work, global
  ambient (illuminating) light — hemisphere sky/ground ambient weighted by the AO, built in the shared
  port/3D/shader/lighting.glsl so GL and Vulkan get it alike (see STATUS turn 322 and the Open items).
- 323: the car roof is paint from the sprite (only the Schmidt's bubble canopy stays glass) — `canopy = shape ==
  "hypercar"` in `build_threebox`; wheels checked against the bodywork: `check_wheels()` in build_car.py (3 mm, exit
  on failure, `REG2_SKIP_WHEELCHECK=1`, `REG2_3D_WHEELDBG=1`) and the geometry it found fixed — arch cut on face
  corners, section clipped to the arch curve on `arch_stations`, three-face floor, `add_floor_pan(arches=…)`,
  `bumper_geometry`, seams/strips/markers above or outside the arch, mud flaps behind the arch, `interior_half` for
  the interior boxes, the Beetle fender clipped, arches for trains and trailers, well drum widened. 83/83 rebuilt, 0
  wheel-check failures, carcheck 83/0.

- 324: repository/config maintenance — confirmed `main` = `origin/main` (f766242c1, clean tree), fixed the invalid
  `//` comments in `.github/workflows/web.yml` (YAML now parses), guarded the four `PortTwinStick::ShotAngle` calls in
  `Source/Weapon.cpp` with `GTA2_PORT` so the decompilation CI builds again, tracked the two runtime sheets
  (`assets/atlases/details.rgba`, `veg.rgba`) in `.gitignore`, added `.gitattributes`, made `build3d.sh` /
  `build-release.sh` reconfigure a CMake tree moved from another checkout, copied the 3D `assets/` into the Linux,
  Windows, AppImage, macOS and Flatpak packages, made the VS Code settings/MCP config portable, and updated the
  model viewer to serve models from source `assets/models` and sprites from the reG2 data folder.
- 325: desktop binary renamed to `reG23D` (`reG23D.exe` on Windows, `reG23D.app` / `reG23D` in the macOS bundle);
  CMake `OUTPUT_NAME` is conditional (Android `libmain.so`, web `reg2.js`/`reg2.wasm` unchanged), `build3d.sh`
  builds target `gta2` and prints `release/release-linux/reG23D`, `build-release.sh` strips `reG23D.exe`; packaging
  scripts and launchers mirror the name (`reG23D`, `reG23D-server`), docs/scripts updated; `tools/repo/setup_checkout.sh`
  added for fresh-clone local git settings. Verified Linux + Windows builds, JSON/YAML/shell syntax, upstream ledger.
- 326: no `GTA2 DATA` assumption anywhere in the repository — the game data folder comes from `$GTA2_DIR`,
  `$RECOMPLAUNCHER_DATA` or the per-user reG2 folder the first-start setup installs into (Platform paths in
  `README-3D.md` "Game data folder"); `tools/_gamedata.py` resolves it for the audit scripts and model viewer; docs,
  tool docstrings and Copilot instructions updated. The repository is opened as `reG2-3D` directly; no parent README.

- 327: Windows host environment — CMake/ninja from pip, Windows-host llvm-mingw 20261020 (pinned in
  `port/packaging/versions.sh`) replacing the Linux one in `build/tools/`, `deps-mingw64` reused; native
  `tools/build-release.sh windows` from Git Bash builds the stripped `reG23D.exe`; hidden API test run works from an
  isolated `GTA2_DIR` profile (junctions + registry Debug block); `.vscode/settings.json` switched to the mingw
  toolchain/build-windows, `.gitattributes` keeps the legacy CRLF `ida_dump_func_data.py` verbatim, Blender added to
  user PATH; `codegraph` and `glslc` noted as optional missing.
- 328: one checkout for Linux and Windows — `build/tools/llvm-mingw-linux`/`-win` selected by host (unpacked on
  demand from `dl`), build-release `all`/guards host-aware, `same_dir` tree check; `.vscode/settings.json` OS-neutral
  with `port/CMakePresets.json` (`windows`/`linux` presets by `${hostSystemName}`).
- 329: global ambient illumination — `Shade` adds a sky/ground hemisphere (sky on up faces, ground bounce on walls
  and undersides, weight `night`, 0 by day) on top of the flat `uAmbientLight`, AO-scaled; values per hour in
  `SunForState`, eased and weather-scaled; GL uniforms + Vulkan frame rows 26/27 (`kWorldFrameRows` 28, fixed the
  23-row shadow-slice copies); `REG2_3D_AMBIENTHEMI`; measured night +25.9 %, midnight +18.1 %, noon unchanged,
  top-down untouched; Vulkan SPIR-V not buildable on Windows (no glslc).
- 330: item 29 — lacquer: pigment-tinted Fresnel sheen for paint (`uMetal < 1.4`) and closer sprite shading
  (detail 0.85/0.22); wheels: rubber slot `kRubber` (art's grey), rim steel slot 5 (`car_rim` no longer merged
  into chrome), `tyre_width` from sprite `wheels[].rx` (capped, blobs > 1.1 R keep the formula), rim 0.50 R; all
  83 cars rebuilt (0 wheel-check failures), carcheck 83/0, audit overhangs 8/83 unchanged.
- 331: Vulkan on Windows and the per-shot cache — `glslc.exe` (+ DLLs) staged in `build/tools/glslc/bin`, put on
  `PATH` by `tools/build-release.sh`/the `windows` preset, `cmake3d.cmake` accepts `glslc.exe` (backend enabled, all
  SPIR-V built); `WorldShot` split into the key/epoch front door and `WorldShotBody(..., WorldObjects&, bool reuse)`
  with one `WorldObjects` per configuration in `sShotEntries` (pipelines, layouts, targets, samplers and the world and
  shadow tile sets built once; host buffers grow; model/sprite/caster sets from a per-shot pool reset every shot;
  epoch drops entries when a borrowed cache changed; `DestroyShotEntries` in `Shutdown`). Windows: build 35–42 →
  2.1–2.7 ms, colour shot 47–54 → 8–11 ms, fps 7 → 15–17; `vkworld`/`glworld` 1.24/255, `vkmodels`/`glmodels`
  2.09/255; `vkpost` on Windows is noise against `glpost` in the baseline too (left open).
- 332: Vulkan lamp shadow passes cull their world casters — LampSlots table gets a ninth row array with
  `LampSlot::mReach` (CPU only, `BuildLampSlotTable`), `vk3d.cpp` reads array 1 (own position) + array 8 (reach) and
  lamp passes call `recordShadowDraws(..., true)` like GL; shadow passes 11 386 batches in 18 passes instead of ~148k,
  reflection shot gpu 21–33 → 4.8–6.9 ms, fps 15–17 → 19–20, `vkmodels`/`glmodels` 1.56/255, GL path unchanged;
  `REG2_3D_PROF=1` then shows the GL capture loop at 30 of 50 ms on Windows (queue item 3 next).
- 333: GL capture loop (Vulkan queue 3) — `REG2_3D_VKCAPDBG=1` showed CaptureModelDraw at 27-33 ms a frame (glGetUniformfv
  ~75× a draw + 6 glGetIntegerv); on Windows the model loop's 112 glUniform* calls go through ModelUniform* wrappers
  recording values in sUniformRecord (bones per element at uBoneLocs, sprite-program calls left direct) and the capture
  copies the record. Capture 2.0-2.1 ms, [prof] passes 28.3 → 5.0-5.6 ms, frame 47-50 → 23-25 ms, fps 18-20 → 40-43;
  vkmodels/glmodels 1.43/255, vkworld/glworld 1.20/255.
- 334: shared frame on Windows (Vulkan queue 2) — `REG2_3D_GLEXT=1` probe (AMD WGL 3.3 has GL_EXT_memory_object and
  GL_EXT_memory_object_win32); VK_KHR_external_memory_win32 + vkGetMemoryWin32HandleKHR export of the linear image's
  dedicated allocation as an opaque HANDLE, GL import via glImportMemoryWin32HandleEXT (DuplicateHandle) +
  glMemoryObjectParameterivEXT dedicated + GL_TEXTURE_TILING_EXT LINEAR; export and import work, but
  glTextureStorageMem2DEXT returns GL_INVALID_OPERATION and GL_NUM_TILING_TYPES_EXT is 0 on this driver, so the
  opt-in path blocks itself and the readback stays (fps ~45 unchanged).
- 335: capture's texture-binding queries — ModelActiveTexture/ModelBindTexture track the active unit and each unit's
  binding in models3d_draw.cpp, CaptureModelDraw reads the tracked array (no GL calls in the capture any more);
  capture 2.0 → 1.0 ms, [prof] passes 5.0-5.6 → 3.2-3.7 ms, fps 42-45 → 47-50.
- 336: Windows vkpost noise pinned on the D32_SFLOAT depth sample — REG2_3D_VKPOSTFLAT=1 (colour view as depth) gives a
  coherent picture with no noise; blocks Vulkan-by-default on Windows; next: sample a colour-format linear depth
  written by the world pass instead of the depth attachment.
- 337: scoped the post-depth fix (no code): world render pass gets a second colour attachment R32_SFLOAT cleared to 1.0
  and written with gl_FragCoord.z through a REG2_OUT_COLOUR macro in the shared fragment mains (world/models/sprite),
  post binding 1 samples that view instead of D32_SFLOAT; then vkpost/glpost parity on Windows and Vulkan-by-default.
- 337b: docs handoff — VULKAN-3D.md now carries the t334–337 summary, the post-depth fix steps, the default-switch
  pointers (VulkanFramePath, REG2_3D_VULKAN) and the fresh-session state numbers + test profile recipe; STATUS item 21
  progress updated through t337.
- 339: car models — `wall_polyline()` now stops at the lid centre (the t323 floor split appended a positive-x point after it, so `pts[-2][0]` became 0 and every `rounded_section` windscreen collapsed to a sliver: 24 one-box/cab/tractor models, rebuilt all 83 with 25 changed); Medicar's bonneted windscreen span measured from the cowl (`lerp(bonnet, cab_rake, …)`); Schmidt 036 canopy gets the sprite's body-colour roof stripe at the centre (|x| <= 0.14 canopy half) with side glass 0.14–0.78 and painted shoulders, windscreen/rear kept as `car_glass`; carcheck 83/0.
- 340: the post-depth fix implemented — world render pass gets attachment 1 R32_SFLOAT cleared to 1.0 and written with gl_FragCoord.z through REG2_OUT_COLOUR (Vulkan only; GL macro identity), post binding 1 samples it, attachment 1 masked off where depth is not written (sky, flames/quads) -> the real Windows noise was the colour image lacking VK_IMAGE_USAGE_SAMPLED_BIT (fixed): vkpost/glpost 105.9 -> 2.74/255, frame picture correct; Vulkan-by-default on Windows unblocked (still opt-in).
- 341: Vulkan per-frame path by default on desktop — VulkanFramePath() and VulkanRetainOn() default on for REG2_VK3D desktop builds (off on Android / no backend), a set switch (=0) wins, VulkanFramePath() returns PortVk3D::Init()'s cached answer so a Vulkan-less machine keeps GL with no capture feed; REG2_3D_VULKAN=0 = whole path off, REG2_3D_VULKANFRAME=0 = GL frame with retention; verified default run (Vulkan picture in the shot, vkpost/glpost 0.64–2.83/255, 2D 140 fps) and both off-switches.
- 342: Vulkan shadow maps to the CPU — `WorldParams::mShadowOnly` (`mpFarDepth/mpNearDepth/mpLampDepth`), the shadow D32 images get TRANSFER_SRC, a per-shot host readback buffer, no colour/post in that mode; `REG2_3D_VKSHADOWDUMP=<dir>` dumps vkfar/vknear/vklamp PGMs; vkfar vs glfar 0.17/255 (0.17 % > 2), no flip. GL 3D strip (models/world/tex_rgba) written, reverted off the tree (frame3d still GL) and kept as a session patch; next: top-down shadows from Vulkan, then delete the GL 3D code.
- 343: glass is its own layer on every car — Schmidt canopy reshaped to the sprite glass (rows 15..86: quarter sphere 15..34, barrel to 74, rear window 75..86) with `add_canopy_glass_panel()` panes over a painted canopy, split on the lift doors (door paint + `car_glass_door_<n>`); Stinger/Bug/cab-box/Truck Cab side and screen glass moved off face-painting onto `add_screen_glass_panel(wide=True)` / `add_side_glass_panel`; `wall_y_at` clamps to the section's widest point; all 83 rebuilt (+3 788 tris, 14 models changed), carcheck 83/0, overhangs 8/83.
- 343: 2D top-down shadow maps rendered by Vulkan (WorldParams::mShadowMask, TopDownShadowsVulkan/VulkanShadowMaps upload into the GL depth textures; GL passes kept behind REG2_3D_TDGL=1); cull matches GL (centre + radius); ShadowSize follows the box (top-down 1024, 3D 8192); map bit-identical to GL (0.00/255), vkpost/glpost 0.51; 2D view 15 fps vs 59 fps GL (shot build ~26-35 ms — next target); td sprite cards not in the Vulkan map yet.
- 344: car texturing/lacquer clean-up and screen widths — `BuildCarSheet` (models3d_draw.cpp) now builds the flank and end panels from the sprite's rim/end band averaged along the body (one colour per band column / end row, `FlankTexel` takes a profile, no per-row sprite pixels: the sprite's windows, doors, bumpers and grilles no longer smear across the 3D flanks), and the plan region pulls the sprite's baked highlight glints back to the paint colour's own scaled lacquer; `bake_plan_uv` (build_car.py) puts steep shoulders and any face between the end bands on the flank panel instead of the plan; `spritescan._glass_band` keeps glass components down to 10% of the band's biggest blob (the outer corners a highlight splits off), which widens the Jefferson (31) and Box Car (2) windscreens from 0.318/0.467 to 0.682/0.667 of the body half (spec 002/031 updated): the oval windscreen with the post through its middle is now a wide split screen; Schmidt (36) side windows bigger (roof stripe 0.15 -> 0.10 of the canopy half, glass to 0.995 (the belt), panes joined at the door cuts with `round_front`/`round_rear` and `add_glass_panel(bevel=...)` so the seam is a thin line, not a row of rounded panes); all 83 rebuilt, carcheck 83/0, overhangs 8/83.
- 344: per-shot Vulkan logs gated (REG2_3D_VKLOG / REG2_3D_VULKANFRAMEDBG) — the "build 26-35 ms" of t343 was one fprintf per shot on Windows; averaged diagnostics every 120 shots; shadow-only shot now 0.57 ms build / 1.8 ms gpu / 0.22 ms upload, 2D view 123 fps (GL 143), TPP 48 fps, vkpost/glpost 0.06/255.
- 345: top-down sprite cards in the Vulkan shadow maps — port_ExpandAlphaTexture (gbh_api), PortVkModels::CardDraw, tdsprites CaptureVulkanCards, vk3d card vertex buffer + shadow-layout set per card texture + world shadow pipeline draw; map bit-identical to GL again (0.00/255), shot 3.5-3.8 ms, 2D view 124 fps.
- 345: van windscreen fixed — `loft_quad()` splits a twisted ring-to-ring quad along the inner diagonal (the body no longer pokes 2.5 mm through the 2.2 mm-off glass panes; the torn corner on G4 Bank Van 4 / SWAT Van 52 / Hot Dog 23), `add_screen_glass_panel` rows crowd at the pane ends (17 shares, the corner arc resolved instead of a 0.08-wide notch), `bake_plan_uv` sends faces within the rim band in x or the end band in z to flank/end even when up-facing (no sprite bumper ring on the shoulder); `FlankTexel` fade now `SheetSmooth(0.0, 0.32)` above the band (no dark zigzags on the corner faces); `ReadCarLook` rubber = near-black `kRubberBlack 0.050` (tyres black, rim steel unchanged); 83 rebuilt, carcheck 83/0, overhangs 8/83.
- 348: revert t346+t347 — GL 3D code recovered alongside Vulkan (tree = t345 state); next: menu API switch (GL classic top-down+3D vs full Vulkan), shared shader constants between the 2D GL shader and the Vulkan one, top-down shadow-map texel/bias fix for the dark blotches.
- 349: pause-menu cursor in the 3D view — `PollMouse` leaves SDL's relative mouse mode while the pause is open (the cursor shows and the mouse drives the pause menu's tabs, rows and map as in the frontend), drains the motion and discards the warp's delta when the mode comes back on RESUME; `REG2_3D_MOUSEDBG` debug prints removed.
- 351: pause menu polish — tabs centred on the screen (`MeasureTabs`), footer hints/icons at 0.7 scale (`DrawPauseHints`), GTA2 logo top right cut out of `data/frontend/LevelComplete.tga` (`LoadLogo`/`DrawLogo` in `pause_menu_gta2.cpp`, `port_DrawPicture` slot 7, `kNumPictures` 8).

- 352: car nose polish — measured lamp contours and the measured grille now lie on the body surface (`add_lamps(surface=tub_height)` + `measured_lamp`, `build_threebox` draws the generic LAMP/TRIM boxes only for ends without measured lamps, grille from `parts.grille.profile` except fastbacks, tail number plate); 83 rebuilt, carcheck 83/0.
- 353: RENDERER option (GRAPHICS page, registry `port_3d_renderer`, 0 OPENGL / 1 VULKAN; default VULKAN when `PortVk3D::Init()` succeeds, else OPENGL) drives the back-ends live — `PortOptions3D::Renderer/VulkanRenderer/VulkanRetain` (`options3d.cpp`), `VulkanFramePath`, `VulkanOnly`, `TopDownShadowsVulkan` (no static latches) and `VulkanRetainOn` read it; desktop keeps the 26 MB world copies in OPENGL so the switch needs no reload; `state` reports `renderer=`; verified live switching in TPP and 2D, env overrides unchanged.
- 354: car lamps and roofs — a measured lamp wider than 40 % of the body is the sprite's bright band/glare, dropped for the standard corner lamps (`LAMP_MAX_WIDTH`, `measured_lamp_like`, fallback blobs filtered); `AnalyzeCarSpritePaint` keeps the sprite's own pixels in the greenhouse band (the roof and pillars are no longer flattened to the body lacquer — the Minx's dark canopy roof); 83 rebuilt, carcheck 83/0.- 355: Vulkan top-down (2D view) = the Vulkan 3D pipeline from the game's own top-down camera (CurrentTopDownPose, eye from mCurPos, aspect from the screen) with the original sprites as billboards (SpritesInsteadOfModels), GL tiles skipped (SkipsWorld2D), TopDownLighting GL shadows skipped, post off, 2D sound listener and gameplay kept; verified in-game and live renderer switch.
- 356: Vulkan top-down exit no longer overwrites the 3D camera state (	opDownAuditEnv split, sYaw/sPitch/sDistance stay 0/-0.060/0.78); soft shadow penumbra in ShadowTaps (ramp over one texel width instead of step); day sky/ground hemisphere fill (0.16 + 0.84·night).
- 357: user-facing GitHub README draft (what reG2-3D is, the 3D view, the pause menu, the new options, screenshot placeholders) saved in the session files folder, outside the checkout; repo README untouched.
- 358: shorter README section in the repo — `docs-3d/README-GITHUB.md` (to prepend to the original reG2 README, no repeated reG2 info, 5 screenshot placeholders); session draft removed, listed in `docs-3d/README-3D.md`.
- 360: the user's four screenshots (`docs-3d/screenshots/`: screenshot-1/2, menu-map, menu-settings) wired into `README-GITHUB.md` with captions; placeholders gone.
- 361: `README-GITHUB.md` moved to the repository root (`git mv`) so its relative `docs-3d/screenshots/…` image paths resolve on GitHub (from `docs-3d/` they doubled the folder and 404'd); docs references updated.
- 362: `README-GITHUB.md` merged into `README.md` — the reG2-3D section on top (3D view, pause menu, new options, controls, 4 screenshots), `---`, then the reG2 README; draft removed, register/patches updated.
- 359: split windscreens audited against the sprites — the Stinger (bubble canopy) and Train Cab (upright screen) get the post (`bubble_top_at`, `cab_rake <= 0`), six measured splits that were art furniture dropped (`vehicle_types.SPLIT_SCREENS`: 6, 17, 34, 65, 66, 85), `carcheck` post test rewritten (narrow centre-line triangles, 36 split cars); roof is one flat colour from a small central patch of the sprite's roof band (`AnalyzeCarSpritePaint` `mRoofColour`, new sheet region u [.90, 1] v [.75, 1], `bake_plan_uv` `roof` role over `add_roof_extras`/beetle roof plates); 83 rebuilt, carcheck 83/0.
- 363: OpenGL/top-down back to the t345 look — reverted turn 356's soft PCF ramp in the shared `ShadowTaps` (the top-down scene shader embeds it) and the daylight sky/ground hemisphere in `SunForState` (3D ambient = the top-down flat ambient by day again); Vulkan-only top-down code untouched; OpenGL verified at 142–143 fps 2D, 62–66 fps TPP.
- 360: smoother fleet + wheel-well colour fix — `CarSlot` tested "rim" before "trim" and `"car_trim"` contains `"rim"`, so the arch liners, wipers and grille wore rim steel (bright rings round every wheel); trim now first. Tessellation up: `PROFILE_TOLERANCE` 0.0055 → 0.0025, barrel arc 6 → 8 / boxy 4 → 6, greenhouse 6 → 8, beetle dome 6 → 8, arch section 7 → 9, cabin 5 → 7 stations per screen and roof arc, tyres 12 → 16 sides, liners 14 → 18, fender lips 8 → 12, bumpers 7×8, lamp dome 10, post 8; triangles 464k → 588k (avg 5 590 → 7 079); 83 rebuilt, carcheck 83/0.- 364: Vulkan shader files next to the binary (`<runtime>/shaders/*.spv`, `vk3d.cpp` `LoadShaderFile`, `REG2_3D_VKSHADERS`, embedded fallback), shader constants one source (`REG2_SHADER_PCF_RADIUS`/`CLOUD_SHADOW`/`DYN_LIGHTS` → glslc `-D` + `reg2_shader_defaults.hpp`), Vulkan-only soft shadow penumbra (`ShadowTaps`) and one-bounce GI (`Shade`: lamp bounce 0.10 / lamp shadow fill 0.30 / sun bounce 0.18, under `REG2_VK_UNIFORMS`), `sTopDownAudit` cleared after the Vulkan top-down; measured Vulkan TPP 58 fps vs GL 129, shadow maps ~35 % of the Vulkan frame.
- 365: wheels part of the chassis — `wheel_seat(axle_z, half)` seats every tyre and the wheel-well drum
          against the builder's own `flank(z, y)` sampled over the tyre's height (r … 2r), not the plan's widest
          point (`WHEEL_FLANK`/`WHEEL_RADIUS_SCALE` set by threebox/onebox/cabbox/beetle, `tyre_inner_x` follows the
          same seat); `build_cabbox` pickup/tow `cargo_bottom = base` so the bed side reaches the sill and the arch
          circle cuts the wheel opening (U-Jerk 69, Pickup 41, Tow Truck 58: rear wheels no longer hang under the
          bed); 83 rebuilt, wheel check clean (19/45 fixed by the height-sampled flank), carcheck 83/0.
- 366: OpenGL top-down shaders back at LIGHTING = NOON — `RenderVerts` (`gbh_api.cpp`) treats world draws as lit for the modern per-pixel path when the game clears `gLightingDrawFlag` (NOON), restoring the sun, cast shadows and NPC shadows in the classic OpenGL top-down; OPENGL is the default RENDERER again (Vulkan stays as the independent menu option, untouched).
- 368: pause screen backdrop — the supplied city art embedded as `port/resources/pause_backdrop.png`, fitted whole into the screen (contain, centred, aspect kept) in `DrawFullscreenBackdrop` through `port_DrawPicture` slot 8 (`kNumPictures` 9) at 75 % brightness, black backdrop for the bars.
- 369: pause backdrop fills the screen (user: "fill", not fit) — `DrawBackdrop` uses `fmaxf` (cover): aspect kept, centred, overflow cropped, no bars.
- 370: pause backdrop darkened to 19 % (`kBackdropShade` 0x30, barely visible) and a light grey frame (2 canvas units, opaque ARGB 0xFFC0C0C0) round the whole map area in `DrawMapBase`.
- 373: pause-menu cursor reported dead — added as OPEN item 30 in `STATUS-3D.md` (no code touched; user restoring render).
- 380: pause menu type and layout — `MenuFont()` is the main menu's `gFrontendNormalFont` / selected `gFrontendSelectedFont` scaled 16/21 (`kMenuFontScale`, `TextAt`), footer hints at 0.55 scale in one horizontal row (wrap fallback), tabs raised to rows y 400/422 (`kPauseTabRowY`, page bounds 386/384).
- 382: pause hints clear of the tabs — tabs raised to y 392/414 (page bounds 378/376), hint row bottom line y 452 (bottom strip, 27 units below tab ink), tab bar's four arrows in one row before one `TABS` label (`Hint::mMoreGlyphs`).
- 371: OpenGL pre-Vulkan look restored: GL hemisphere Vulkan-only (`lighting.glsl` `#ifdef REG2_VK_UNIFORMS` → flat ambient), `ShadowSize()` returns 8192 for the OPENGL top-down box too (same map as the 3D near cascade), NOON top-down `unlitAmbient = 1` and lamps off (`gbh_api.cpp`) so face shade matches the 3D view; Vulkan renderer untouched.
- 377: rebuilt sprite analysis (tools/cars/spriteanalysis.py: paint-model Palette + component find_lamps, wired into SpriteParts and carparts); cab-and-box front from the measured windscreen rows (build_cabbox) + pickup cab_top 1.00 -> 0.90; 83 specs/models rebuilt, carcheck 83/0.
- 378: interface bypasses the shaders — frontend TGA blits (FLAG_INTERNAL_BLIT), frontend frames (port_SetFrontendRendering), HUD/menu screen quads and the port's pictures/rects/reticle/minimap take RS_UI (unlit shader variant, uUi zeroes bloom); after quitting the dark half-brightness main-menu logo is raw TGA again.

- 379: per-pixel sprite analyser — `spriteanalysis.material_posterior` (8 material weights per pixel + 4 bilateral mean-field neighbour iterations) and `key_components` grouping; `carparts.analyse` groups pixels by material × panel zone and evaluates every region as a part hypothesis (weight + confidence + margin), keeps `find_lamps`/tyres/rims authoritative; `carparts.py review` writes `sprite_review.json`/`.md` + audit PNGs for the agent; 83 specs and 83 models rebuilt, carcheck 83/0, plan IoU 0.885/0.938.
- 384: runtime car lacquer from the sprite's material model — eight-material per-pixel classifier with 4 bilateral neighbour passes (`BuildCarMaterialMap`, port of `tools/cars/spriteanalysis.py`), paint base = paint-class weight-median, soft class map (R glass / G paint weights, B label * 36) and lacquer blended by `smoothstep(0.35, 0.65, G)`, roof colour = paint-class weight-median, eight colour slots (`CarPartSamples`: paint / trim / chrome / tail lens / rubber / rim / headlamp lens / bumper), `CarSlot` remap, `kRear` band on the art's real rear rows.
- 385: upstream sync — merged upstream/main 486d1a4e8 (release 0.10.1, 5 commits: save-hour day-night #211, phone answer after level script setup #216, Android changelog #217); conflict in day_night.cpp resolved keeping both our 3D query hooks and upstream `Start`/`ForgetSavedHour`/`Minute`.

- 386: renderer pass optimisation — the level's vertices in one packed VBO (`Batch::mFirst`, `SetupBatchVao`, both world draw paths draw ranges with no per-batch buffer binds; 9061 VBOs -> 1), `SceneShadow` samples the near cascade first and skips the far map's 25 taps where its weight is 1 (and the near taps where it is 0; exact same pixels), near cascade cache (box/sun/`ShadowCasterHash`, `REG2_3D_NONEARCACHE=1`); TPP 190 -> 496 fps at spawn (world pass 1.07 -> 0.29 ms), 2D bit-identical, 3D diff at the animation noise floor.

- 387: night shadows weigh the light they block — `Shade`/`kSceneFS` split the ambient (sun/moon `shape`) from the lamps (each lamp has its own slot map, `ShadowLampSlot`), the moon is a real directional light again (`moonStrength` 0.50+0.10·moonRise, `mShadeLo` 0.50+0.10·night, `mShadowSoft` 1.0+0.8·night: a 20-24 % dip instead of 10-14 %), plain lamps cast from the lamp head again (`BeginLampShadows`: `eyeHeight = max(height, 2.2)`), `kLampShadowStrength` 0.78 keeps 22 % of the lamp through its own shadow in GL; noon pixel-identical, midnight frame means -4 % 3D / -7 % 2D, fence and block shadows now appear at night; the saved VULKAN renderer in the test profile switched to OPENGL (the code default was already OPENGL).
- 388: car look from the sprite — roof band re-read from the model's glass labels where the chroma rule collapsed it (remapped canopy), roof sample in the paint's own hue wears the lacquer (Romero), window glass slot 8 (glass class colour instead of the fixed smoked tint, `[9][3]` colour arrays, `CarSlot` glass -> 8), `build_car.py`: straight flanks for every body but the measured shapes (eased ends), threebox roof width from the measured roof band (`cabin_top_scale` 0.42..0.80), cab-box side windows one pane per door across the band; 83 models rebuilt, carcheck 83/0.
- 389: docs only - sync check (HEAD = origin/main = t388, tree clean, ledger ok) and the notes for the Linux session: `build_models.py` re-dumps the specs and fills `door_art` in 68 of them (committed specs have it empty), rebuild models by calling Blender per spec instead; t388 has no Windows-only code, the 83 rebuilt `.glb` are committed so Linux needs only `tools/build3d.sh`.
- 390: Linux build fix (`gbh_api.cpp`: Function.hpp + `EXTERN_GLOBAL(char_type, gLighting)` instead of winmain.hpp's
  windows.h, broken since t371); night shadows verified on Linux OPENGL (31b: 30.30 steps/s, original hard toggle;
  31e: peds/car cast lamp shadows away from the lamps, `LAMPSHADOWVIEW`/`NOLAMPSHADOW` A/B; 31d Vulkan skipped, 31a
  Windows release still to do); pause-menu cursor verified with the API mouse (hover+click switches tabs, Esc closes);
  canopy glass art (Schmidt/Stinger dome panes read the sprite's glass band: `add_glass_panel(plan_art)` → uv_role 2 →
  plan uv, shader `glassArt`; models 036/046 rebuilt); sheet mode skips the four old sprite texture uploads
  (`CarSheetOn`); `build_models.py` no longer writes the simple car .glb (`cars.py --out` optional); items 24, 9 and
  30 closed.
- 391: simplified side windows — `add_side_glass_panel` is a plain pane in the window band (margin at the ends,
  columns at the body stations, rows on the wall's own section vertices, no corner-arc grid/bevel); 83 models rebuilt,
  carcheck 83/0. New `tools/audit/audit_car_models.py --intersect` (triangle-triangle crossings between materials):
  fleet ~150k pairs — paint/trim 56k, glass/paint 21k, trim/tyre 20k; root cause: `flank()` (rounded_half_at, 4-arc,
  no crown) differs from the lofted section (8-arc, crown) by a few mm near the shoulder, and strips/boxes are fixed
  offsets sunk into the body. Next: one surface evaluator shared by loft/flank/glass/attachments.
- 392: `audit_car_models.py --intersect` ignores shared-vertex contacts (1e-5); the three-box interior box is kept
  under the tub lid and inside the shoulder (`tub_flank(z, top) - 0.008`), 83 models rebuilt, carcheck 83/0; fleet
  crossings paint/trim 33k, trim/tyre 19k, bumper/paint 8k, glass/paint 7.7k, chrome/paint 7k. Tried/reverted:
  `tub_flank` from the exact lofted section (worse: 532 → 612 paint/trim). Next: shared surface evaluator, decals
  instead of sunk boxes, bumper/lamp/glass corner work.
- 393: bumpers touch the end plane (straight D-section bar, no corner sweep) and the wheel-well drum no longer
  clamps flat under the tyre or puts its cap inside the tyre; 83 models rebuilt, carcheck 83/0, bumper/paint
  8.3k→2.3k, trim/tyre 18.6k→15.2k, chrome/paint 7.1k→6.5k; fleet paint/trim 32.9k, glass/paint 7.7k, lamp/paint 5.4k.
- 394: interior box 2 cm under the lid + clamped over its full height; rocker strip 4 rows across the fillet; 83
  models rebuilt, carcheck 83/0, fleet paint/trim 32.9k→31.5k. Next: shared surface evaluator / decals for
  flank_strip (spear) and door seams, fastback rear-screen corners, lamp/chrome boxes at the caps.
- 395: floor pan cut to the body flank at its height and 22 mm clear of the arch opening; 83 models rebuilt,
  carcheck 83/0, fleet paint/trim 31.5k→30.7k.
- 396: split windscreen post lifted onto the glass (1.15x radius); 83 rebuilt, carcheck 83/0, glass/paint 7.7k→7.2k.
- 397: radar in `port/3D/radar3d.{hpp,cpp}` — GPS route along RGEN street centre lines to the mission arrow target
  (waypoint fallback), cached and clipped to the radar; in the 3D view only the minimap turns (`mRotation`,
  `ToScreen`/`DrawLensMap`/`DrawPlayer`/`DrawFrame`), N badge stays north; verified in a hidden bil run.
- 397: contour parts rest on the lid (no 25% sink), fallback lamp domes and cap boxes on the end plane; 83 rebuilt,
  carcheck 83/0; fleet lamp/paint 5.4k→1.4k, lamp_rear 3.5k→0.7k, chrome/paint 6.5k→4.1k, paint/trim 30.7k→29.3k.

- 398: HUD STYLE (classic / GTA San Andreas) option in DISPLAY -> HUD, `port/src/hud_sa.{hpp,cpp}`: clock, green cash,
  wanted cop heads, health/armor bars, weapon+ammo, lives/multiplier and power-ups at the top right, area and car names
  at the bottom right; classic HUD in Hud.cpp unchanged, radar (MINIMAP / MINIMAP STYLE) untouched; `REG2_3D_HUDSTYLE`.
- 398: radar GPS mission route in purple next to the blue MAP waypoint route (separate caches in
  `port/3D/radar3d.cpp`); verified in a mission.
- 399: HUD STYLE NEW redone after classic-hud (weapon box + ammo, white clock, armor over health bars, green cash from
  GTA2 digit/`$` atlases); radar untouched.
- 400: SA HUD scaled to 0.85 (digits 1.7x, bars/weapon/counters/names), cop heads 21 px with a 27 px pitch.
- 401: SA HUD digits 1.4x (15x28), kHudScale 0.72, health/armor bars 11 px tall at 70 px wide.
- 402: one exact loft surface (`loft_surface_half`/`loft_bottom_at`) drives flank, strips, pan, handles and the wheel
  seat; floor pan cut at the arch spans (`LAST_ARCH_CUTS`) and the underside breaks; the well liner cap is a ring;
  bumpers/grille/guards on the end plane; 83 rebuilt, carcheck 83/0; fleet crossings 76k→49.3k (paint/trim 29.3k→17.7k,
  trim/tyre 15.2k→1.2k).
- 402: SA HUD halved again (digits 0.7x, kHudScale 0.36, bars 35x6), lives/multiplier moved beside the weapon frame.
- 403: pause MAP legend as a translucent two-column panel over the map (SA style): widths measured per column, text fitted to the panel, map stays full width, panel takes no map clicks.
- 403: SA HUD lives/multiplier at 0.9 (bigger), ammo 0.55 and names 0.55, weapon icon 24 px inside the 30 px frame
  (all 28 weapon sprites fit).
- 404: split post lifted along the screen normal on a chain read off the cabin wall (train cab via `normal_hint`);
  the crown fades in over height instead of folding the section (the wall polyline the glass reads was a zigzag);
  canopy/screen columns on the dome's own vertices; carcheck post window +45 mm; 83 rebuilt, carcheck 83/0; fleet
  crossings 49.3k→36.8k, glass/paint 7.2k→1.6k.
- 405: camera on ramps/stairs — `BoomGroundRise` samples the ground along the boom (no per-cell pitch step, dt-based
  easing), `BoomTerrainLift` + lifted `Clearance` keep the boom from collapsing on ramp/stair landings; measured
  bil 7°/26°/45° ramps: max dPitch 0.02 rad/frame, boom constant, lift ~0.
- 406: gang respect bars redrawn for the NEW HUD only (`DrawGangRespectSa` in `port/src/hud_sa.cpp`): smooth bars in
  the gang's sampled colour, 40/80 marks, mission dashes, crisp plus/minus; classic bars skipped under NEW.
- 405: the wheel opening cut to the arch circle (clipped loft quads, 18-gon hole matching the liner drum) with the drum
  concentric with the axle; rocker strip/door seam clamped to the underside and the real wall top (`loft_wall_top`);
  wipers on the warped screen with the surface normal; exhaust on the tail plane; mirror plaque on the cabin wall;
  83 rebuilt, carcheck 83/0; fleet crossings 36.8k→22.2k (paint/trim 17.0k→6.7k).
- 407: gang respect bars pinned to the screen's top left corner (`MakeCornerCanvas`), rows 21 px apart from y 8.
- 408: gang respect bars: 20-step scale ticks, threshold marks at the game's real levels (-20 hostile end, 40, 80).
- 406: exact loft flank in the one-box, cab-over and tractor builders (+ rocker/seam clamps, box wipers on the wall);
  markers/mirrors sample their whole rectangle and the three-box markers hang off `tub_wall_top`; `loft_surface_half`
  clamps to the wall (no ring-widest fallback); 83 rebuilt, carcheck 83/0; fleet crossings 22.2k→19.4k (lamp/paint
  1.6k→0.5k, lamp_rear/paint 1.2k→0.5k, paint/trim 6.7k→5.9k).
- 409: NPC models — blended skin weights across every joint (chain_weights / torso_weights / arm_weights /
  leg_weights; seam gap 26.1 mm → 0.0 mm in the pose audit), hidden loft caps dropped (8168 → 7902 tris),
  neck girth decoupled from body girth (jaw visible), lower eyelids, pedpose variant/outfit filtering + vectorised
  skinning + smooth posed normals via modelsheet.render_view(vertex_normals).
- 410: gang respect bars follow the classic logic exactly: block every 20 either side of an always-lit centre, sign
  minus/plus at the tube ends, blink at ±100, mission dashes dim until reached.
- 407: tractor tanks/step as `add_flank_drum` on the cab wall, grille on the hood cap with proud bars and narrower than
  the lamps, rails behind the cab, plate on the bumper face, split post on the warped screen, measured hood/roof
  ornaments resting on the body (lamps on the chrome band), `loft_surface_half` follows `loft_quad`'s triangulation;
  83 rebuilt, carcheck 83/0; fleet crossings 19.4k→16.3k, Truck Cab 1391→0, Truck Cab SX 1465→0.
- 411: new HUD top right group (lives, cash, clock, bars, weapon, heads) scaled up ~17%; gang bars unchanged.
- 410: NPC faces rebuilt in build_ped.py — 24-side sculpted skull (brow ridge, eye sockets, cheekbones, hollow,
  muzzle, chin), horizontal-section nose with alae/nostrils, wider curved lips over a seam, almond eyes on the
  socket floor, brows on the ridge, beards/hair refitted (hood 20 sides, closed crowns); 7902 → 10574 tris, 0
  inverted faces, seam continuity 0.0 mm.
- 408: the pickup's bed side is the flank over the cargo range and the arch lips take the bed's own stations; cab and
  cargo lofts meet 1 mm apart instead of overlapping 2 %; onebox tail pieces / pickup tailgate pieces / front grille
  stand on their planes instead of straddling them; interior boxes clamped to the body's top; cabbox split post on
  the warped screen; 83 rebuilt, carcheck 83/0; fleet crossings 16.3k→12.5k (paint/trim 5.1k→2.1k, glass/paint
  1.5k→1.2k, glass/trim 0.8k→0.55k, chrome/trim 0.7k→0.4k).
- 409: the Tank clean (2199→0): one track beam per side with the TYRE band as its side wall, a keel-shaped hull
  between/over the beams (`hull_section`), TYRE road wheels with RIM hubs on them, skirts on the hull's own flank,
  turret frustum and fittings placed off the cone (`cone_r`), deck plates/exhausts on the hull's own rings (normal
  lift); 83 rebuilt, carcheck 83/0, overhangs 7/83; fleet crossings 12.5k→11.1k.
- 412: every TPP shot along the crosshair — `Ped::ManageWeapon`'s `mAimAngle` via `ShotAngle` (rocket, throws,
  electro-baton, target-hit branches), `shocker` cone/arc, smg muzzle offset, `car_smg` direction, turret sprite
  angle written same tick in `AimTurret`, TPP body facing prioritises aim over move while shooting, ShotLead/flash
  along the shot.
- 413: armed walk/run and lying bodies — two-handed hold solved on the rig (`kTwoHandCarry`/`kTwoHandAim`, left palm
  1.3 cm from the fore-end), shoulders compensate the chest lean (barrel pitch constant walk/run/aim), shader
  `abs(uProne)` fix (negative uProne = on the back skipped the whole turn -> body stood), lift direction-aware
  (heels then back), direction-aware `ProneAnim` (all four lying poses within 1.2 mm of the ground), UpperArm joint
  balls in `build_ped.py` (shoulder-arm gap 11.6 mm -> 0.7 mm), pedpose parity + weapons + prone preview.
- 412: weapon frame drawn even when unarmed (empty).
- 414: faces again — flat orbital recess + almond eye lens (no cross-eye), 7-column lips, angle-row `hair_cap` from
  `hairline()` (no V hairline), tapered mohawk crest, full-beard sideburns under the hair; slimmer builds
  (girth [0.95, 1.05, 1.00], `SHIRT_PROFILE`/`PANTS_PROFILE`: chest -17 %, waist -16 %, hips -15 %); the vest is
  `torso_section(y) + 1.2 mm` (max half 0.0682→0.0534) so it stays off the shoulders, straps/pouches/webbing/belt
  from the same tables; one UpperArm shoulder ball, six cap spheres removed (11054→10522 tris).
- 415: roof instead of a dome (flat lid with a rail radius and eased tumblehome, roof 62-76 % of the body width, per-station lid width following the sprite's screen taper so the windscreens are no longer clipped to the roof slab, unmeasured screens 0.82 of the cabin width), the five open cars (Beamer, Minx, Maurice, Arachnid, T-Rex: a thin leaning windscreen plate, no roof/rear screen/side glass), glass + wiper bow following the loft's own facet warp (`loft_sheet_warp`); 83 rebuilt, carcheck 83/0, overhangs 7/83; fleet crossings 12.4k→12.0k.
- 415: lips joined at the corners — `lip_loft` paths converge to the seam line at `|x| = mouth_w` (upper 0.048 s,
  lower 0.056 s tall, `width=0.55` only the protrusion), seam tube in the crease, seam now per face shape
  `ped_seam_f0..2` (the shared `ped_hair` seam left the wider shape's ending sticking out past the narrower lip).
- 416: animated pick-up sprites back — car-sheet mode's early return in `UploadSpriteTextures` skipped the sprite's
  own texture (`mId`) that the billboard/flame/depth-card passes sample; the base upload now runs before the sheet
  return, only rim/end/class are skipped and the car tier loop records `mScale` directly in sheet mode.
- 416: the vest off the shoulders — rolled hem and chest edge (nothing inside the shirt), shoulder straps wrapped on
  the shirt surface over its shoulder shelf (`shirt_surface`/`shirt_normal`/`shoulder_strap`, 3 columns), collar
  tightened onto the shelf, placket/buttons flat under the vest; short sleeve's turned hem wraps the sleeve's end
  (the skin showed through a 2 mm slot at the cuff); peds 10638 tris.
- 417: bumper attachments off the bar's volume — `poly_tube` overriders on the D-section's own normals, rub strip
  cut at their footprint, `bar_top()`-aware plates/exhausts/grilles/nose lamps, medicar dagmars as forward bullets,
  `arch_liner` an arc clipped to the body's ends/underside and the hole's 18-gon, `door_interior` clamped to the
  body's length; fleet crossings 11 999 -> 8 769.
- 418: glass near-black with a view-dependent sky reflection + sun glint (`models.frag.glsl`); lorry wheels at the
  sprite's own radius (`car_wheel_radius`: scale before the trim, `HEAVY_WHEEL_KINDS` 1.55 for truck/tow/pickup),
  truck model/art 0.70-0.86 -> 0.95-1.00, fleet crossings 8 769 -> 8 776.
- 419: static 3D props drawn from the whole object pool each frame (`AddStaticObjectModels`) — traffic lights (170 +
  255), gang phones, shrubs, crusher pistons/housings (142/150), roadblock, bollard; HideSprite only hides those
  sprites and the 46-cell billboard fallback skips them; cars and pedestrians stay with the game's sprite memory range;
  `REG2_3D_STATICDBG`; 266 pool props in `bil`.
- 419: face — deep flat orbital recess + brow ridge over the eyes (eye ring 3.3 mm behind the brow ring), the white
  lofted on the socket floor with eyelid tubes in skin (almond 0.089 s), iris/pupil 0.053/0.024 s, five-station
  arched brows, stronger cheekbone + hollow, square face's hairline ring 0.75 → 0.69 (no puffed cheeks);
  peds 11206 tris.
- 419: plan +3 items from the user (32 symmetry left/right up to 6.9 % off on car_011, 33 extra side glass panes
  with no door — Shark car_018 quarter pane, 34 roofs lost on tin-tops — turn-415 open_top hit Minx 13 / Maurice 40);
  item 23 done: the simple `.glb` path removed from `tools/cars/cars.py` (`--dump-spec` only), specs regenerate
  identical.
- 420: cursor back after quitting — `port_MouseEndFrame` (`port/compat/src/mouse.cpp`) leaves SDL's relative mouse
  mode (~ frontend/pause: `!port_GameRunning() || port_MenuUsesMouse()`), so the results screen and the main menu
  get a working cursor after the 3D frame hook (`PresentTpp`/`PollMouse`) stops running.
- 421: separate plan `docs-3d/PLAN-GTA2-RECOMPILED.md` — what is worth porting from
  `almost-drowned-rat/Grand-Theft-Auto-2-Recompiled` (commit `994aeb20`, MIT): feature comparison against reG2/reG2-3D,
  14 ranked candidates (save anywhere + air rescue, gore switches, sprint/jump assist, camera extras, weather/fog,
  explosion extras, weapon wheel, radio + MIXTAPE, controls, minimap, mods, librashader, CJK, ped/traffic density),
  reference docs/assets/tools to import, and a proposed phase order. No code changed.
- 422: helmet layer `ped_helmet` (steel pot: rim, peak, crown; 360 tris) with `kPedHelmet = 1 << 7`, which hides the
  hair styles while worn and takes the vest's colour slot; police (looks 0..3) and army (4) now wear
  belt | boots | vest | helmet (outfit 0xB4); pedpose/modelsheet filters.
- 423: side glass only on the doors (quarter-window loops removed from threebox/bubble/onebox/tractor/cabbox; 45 -> 7
  cars with static side panes) and turn-415 `open_top` removed — Beamer 5, Minx 13, Maurice 40, Arachnid 44,
  T-Rex 57 get the closed glasshouse back (roof, screens, door glass); fleet crossings 8 776 -> 8 692.
- 424: mirror symmetry back — measured contour profiles always symmetrized/mirrored (`profile_is_centred` fixed,
  split-screen posts x=0, symmetrized grille, `lamp_pair` for fallback lamps); new `audit_car_models.py --symmetry`;
  unmatched vertices 1.2 % -> 0.28 % (left: the asymmetric doors and the aerial).
- 422 (port branch, commit `d7a12f0cf`): SAVE ANYWHERE from `PLAN-GTA2-RECOMPILED.md` P1.1 — new `port/src/saveany.cpp`
  (10 manual slots `anyslot<profile>_<slot>.svg`, pause GAME tab SAVE GAME row with slot value and blocked-reason help,
  air/wall rescue back to nearest ground or the safe spot), `PortSaves` manual kind and list entries, `kSaveAnywhere`.
- 425: P1.3 SPRINT — new `port/src/playextras.cpp` (1.4× on-foot speed, stamina 2.5 s / refill 8 s / lockout, 1.15×
  JUMP ASSIST, opaque top-centre stamina bar), SPRINT binding (LShift / L3, control 15), `kSprint`/`kJumpAssist`.
- 425: trousers wrap the legs — `trouser_shell()` union of the hip ellipse and the thigh sections, crotch web,
  waistband rim over a tucked shirt hem, belt = trousers + 2.2 mm, pocket/holster off `trouser_half_width`;
  shader skin detail 23 % → 6 %, cloth 0.52-0.75 → 0.75-0.86; PedSlot mutes 0.42/0.50/0.82/0.35/0.45 → 0.80/0.84/
  1.00/0.75/0.78 (clothes match the top-down sprite); peds 11804 tris.
- 428: `REG2_BUILD_STATS` per-stage timings in `build_car.py` and the committed `tools/models/blender/test_build_car.py`
  (33 checks of the geometry helpers + the built model's symmetry); item 25 partly done (CarBuilder refactor open).
- 429: separate plan `docs-3d/PLAN-GTA2-FRONTEND-FIX.md` — what is worth taking from
  `gennariarmando/gta2-frontend-fix` (commit `aad146a`, no licence — behaviour only): feature matrix against
  reG2/reG2-3D (most of the plugin's menu/mouse/display/language features already exist), candidates — MOUSE AIM
  without TWIN STICK (P1.1), weapon-reach reticle (P1.2), loading progress bar (P1.3), `m.wav` README note (P1.4),
  optional PS1 skin (P2.1). No code changed.
- 430: PS1-style menu details from `PLAN-GTA2-FRONTEND-FIX.md` P2.1 in our own menus — 32-segment green→red
  level-meter sliders (`DrawSlider`), moving rainbow scan on the row waiting for a key (`DrawCaptureScan`),
  selection accent pulse (`PulseColour` in `DrawSelectedRow`); verified by hidden-run screenshots.
- 431: crossing audit first pass in `build_car.py` — door interiors follow the body taper (`door_interior` shell with
  `half_at`), rocker strips cut at the loft's own stations and skip rows by their lower edge, the three-box mirror
  moves to the roof front (A-pillar base) instead of cabin_front + 6 %; fleet crossings 8 780 → 8 026.
- 426: ped detail as renderer textures — `tools/atlas/detail_textures.py` writes `ped_skin/cloth/hair/leather.rgba`
  (64×64, GL_REPEAT, periodic noise), `build_ped.py` bakes a box-mapped `UVMap` (16 tiles/m), `models3d_draw.cpp`
  loads them (`sPedDetail`, Vulkan `kDetailRepeat` + `mModelRepeatSampler`) and binds the tile per material slot to
  `uDetail`; the shader's three procedural branches become one `texture(uDetail, vUv)` modulation; peds `uv_spread`
  true, 11804 tris.
- 432: outside review of `build_car.py` checked point by point (the follow/warp and glass-corner diagnoses did not
  hold; mesh-budget and 1940s-restyle suggestions declined with numbers) and the crossings it exposed fixed —
  `lid_patch` on the mesh lid, canopy/hood ornaments skipped on the hypercar, exhausts under the tail cone, radial
  normal hint for canopy glass, teardrop mirror on the glass, Beetle screens without `wide`; fleet 8 026 → 6 832.
- 433: P1.2 GORE — new `port/src/gore.cpp` (KEEP BODIES with the ped-cap count taken back, BIGGER POOLS share of
  pools drawn 1.6 x via the 3D decal and the top-down overlay, LONGER BLOOD: pool particle life x2 then 40 s stain,
  FOOTPRINTS OFF/PLAYER/NPC/ALL), 1.2-5.0 block blood tracks; `port_PushKey` sets held key state (API `key` reaches
  the controls); pause options pages fit above the tabs again (closer help, BACK at the line step).
- 433: beetle headlamp chain on the fender stations + tail lamp plaque on the dome flank (flank plate with body
  grid rows/cols), Fire Truck ladder short of the amber lamps / cannon nozzle out of the base / beacon lens, Train
  end panes and couplers off the end caps, door seams 3 mm proud (twisted loft cells); fleet 6 832 → 5 561.
- 436: P1.4 camera extras — new `port/src/cameraextras.cpp` (CAMERA DISTANCE 60..200 % of the 3D boom, DISTANCE AT
  SPEED +25 % at top speed, LOOK AHEAD up to 1.2 blocks; VIEW group of DISPLAY, network games off, needs 3D VIEW) and
  `tools/repo/rat_watch.py` + `rat_watch.state` — lists rat-repo commits since the last reviewed one that change the
  fragments we use (keyword-filtered hunks, our file named, new files listed, `--check`/`--plan`/`--update`/`--clone`).
- 437: glass panes on the loft's real rings (arch stations: one-box, beetle, cab-box), van rear-door trim cleared of
  the rear window / seam above the bumper / plate standoff, mud flap at the flank's widest over its height and
  length, one-box split-screen post on the loft's surface; fleet 5 561 → 3 983 (TV Van and Van 0).
- 438: Tanker end discs in front of the cap, hitch off the end plane, trailer legs clamped to the barrel's lower
  surface (`tank_bottom_at`), cab-box measured lamps on the cab loft's centre-line top (`body_top_at` via
  `wall_polyline`); fleet 3 983 → 3 758 (Tanker 146 → 9, U-Jerk 194 → 122, Transporter 0).
- 439: chrome spear cut adaptively over twisted loft cells, fastback `deck_surface` = the tail shell
  (`cabin_wall_y`) for measured boot ornaments and tail lamps, A-Type front strip gaps at its chrome guards,
  measured hood ornaments skipped when they are the headlamp band and mirror-pair ornaments built once; fleet
  3 758 → 2 540 (23 cars clean).
- 440: `add_flank_plate` draws every grid row and refines its z/y grid adaptively; three-box interior cut at the
  arch rings; fallback rear lamps use the corner pair when they hit the plate or each other; fallback front domes
  kept clear of the grille slab; fleet 2 540 → 2 196 (25 cars clean).
- 441: three-box `deck_surface` = max(tub lid, cabin shell + 2.6 mm under the rear glass / 1.5 mm on the wall) behind
  the measured rear window, and a trunk ornament starting under the rear-wedge pane is skipped (Meteor 93 → 4);
  beetle running boards on the dome's own mesh flank; fleet 2 196 → 2 074.
- 442: P1.5 WEATHER — new `port/src/weather.cpp` (state machine + settings: WEATHER page in OPTIONS, WEATHER MODE,
  FOG STRENGTH) with the .sty cloud frames in a soft atlas drawn through `port_DrawMinimap` slot 63 in top-down
  (wisps + veil, sized for our view) and, in 3D, a volumetric `SceneFog` in the shared core (height layer, drifting
  banks, sun glow) driven by `PortPass3D::SetFogScale` + wisp billboards; no frame cost (144 fps bound).

- 443: P1.3 loading screen from PLAN-GTA2-FRONTEND-FIX.md — new `port/src/loading.{hpp,cpp}`: original PS1
  `data\frontend\Load00..03.tga` (installed locally, not in the repo), random per boot, progress bar + LOADING/%
  (frontend fonts, level message font during the boot, none in `skip_frontend`), hooks in `Frontend::DrawLoading`
  and `InitializeGame` (Begin / 35 / 68 / 78 % / Finish + 900 ms hold, `REG2_3D_LOADINGHOLD`), `PortLoading::Active()`
  keeps `TopDownLighting` out of the boot frames, `kNumPictures` 13; settings confirmation (PLAN section 6: runtime
  SFX/MUSIC/TEXT SPEED/LIGHTING + code check) and `tools/repo/rat_watch.py` watching gta2-frontend-fix (P2.1 + P1.3
  fragments only, `frontendfix_watch.state`).
- 442: generic nose slab narrowed between the chrome overriders (`bumper_guard_at`, `bumper_geometry` half),
  fastback keeps only the Zaton grille and its bars 1.5 mm off the slab, door handles capped under `wall_top`,
  fins start behind the last door, `add_flank_plate` ground 1.2 mm, Fire Truck ladder from 17 % of the deck and
  fallback front domes to 0.86 of the nose, `door_interior` ends inset 2 mm, bed ribs +1 mm, `build_cabbox`
  returns `max(cab_top, cargo_top)`; fleet 2 074 → 1 479.

- 444: OPTIONS menu reorganised — new ADVANCED page (EFFECTS: AMBIENT OCCLUSION, FIRE EFFECTS, GUN EFFECTS, BLOOM;
  GORE: KEEP BODIES, BIGGER POOLS, LONGER BLOOD, FOOTPRINTS; DIFFICULTY: RETRY JOBS, FRENZY RESPAWN, INFINITE
  LIVES; PLAY: SPRINT, JUMP ASSIST), moved off GAME (19 -> 14 rows) and GRAPHICS (19 -> 12 rows); the pages fit
  above the pause tab grid and the frontend hints at line step 16 (GAME and ADVANCED) with no overlap.
- 445: car crossing audit — `loft_dome` clips to the arch 18-gon (`_clip_quad_to_arches`), the beetle's door interior
  is a `door_interior` shell on the dome's narrowest wall and its split post follows the dome's screen surface, a
  one-box side pane scales its rows to each ring's roof rail and drops the rows in front of the rake, one-box rear
  lamps stand as plates on the tail plane (train's outboard of the coupler), the van rear interior is a tapered
  shell 6 mm inside the leaf, the Medicar's rack starts behind its light bar; fleet 1 479 → 1 111, 35 cars at zero.
- 446: car crossing audit — the wheel-well drum's outer ring on the flank's own width (`WHEEL_FLANK`), the cut arc
  endpoints pulled onto the arch 18-gon's chord (`poly_scale`), the pickup's plate and tail lamps on the tailgate's
  outer face (ribs split around the plate, `add_lamps(rear_hook=…)`); fleet 1 111 → 1 040.

- 447: ped animation and guns — eleven weapon models (`wpn_<weapon_type>.glb`, 0..10, shapes from the game's HUD icons,
  real sizes, chamfered slabs and tubes, a per-material specular), the two-handed hold re-solved with a shoulder
  twist so the gun is upright (cant 63° → 12–16°) and level (1.5°) with the left palm on the fore-end, a skewed
  stride, a lagging arm swing, the pelvis/spine roll a quarter cycle right and a lateral swing, standing bodies
  breathing on an idle clock, and the aim / guard / punch eased per body (`PedAnimState`, `MatBlend`).
- 448: doors — `ReadCarDoors` sub-frame progress (mFrameDelay) + per-car easing + the pre-closing states open;
  `--doors` audit (panel vs its glass); cab-box door glass clamped to the door, one-box panes cut at door edges,
  `door_interior(width_at=…)` leaning with the flank; fleet 1 040 → 939 (car_059 72 → 0).
- 449: P1.6 (part 1) EXPLOSION EXTRAS — new `port/src/blastextras.cpp`: blast tracking from the explosion pools
  (place read once the game's attachment put it there), SCORCH MARKS (2 procedural soot variants, slot 3 of
  `port_DrawParticles`, flat smoke quad in 3D), DEBRIS off a car that blows up (paint sampled from its sprite,
  shard atlas slot 4, casing billboards in 3D, bouncing, lying 30 s), embers; WEATHER's wisps pushed by blasts and
  lit / thinned by fires (`PortFireSmoke::Haze`); registry `port_scorch_marks`, `port_debris`; 144 fps.
- 450: P1.1 MOUSE AIM as its own CONTROLS option — `kMouseAim` (`port_mouse_aim`, off by default, greyed with
  `NEEDS CLASSIC` under TWIN STICK), `twin_stick.cpp` `ClassicPed()` / `ClassicMouseAim()` / `AimFrom()` / `FreeAim()`:
  with CLASSIC controls the on-foot player in the 2D view faces the pointer and fires toward it, the rotation written
  straight to `Char::mRotation` so the turn keys keep their own ramp (held, they still turn him as the original; a jump
  at the jump's turn speed; no turn at a car to get in); reticle at the pointer, window grabbed, no effect in the 3D
  view, in a car, in a network game or a replay, or with a gamepad's input; `state` reply gains `rot=`; README, PLAN
  section 7 with the before/after table, `rat_watch.py` watches the plugin's `mouseControlledHeading` fragment.
- 451: shooting and smoking — the barrel on the crosshair (sixth hold key `wrist_yaw`, chest takes back the torso
  yaw/roll at the aim, pistol bob and wrist lag fade: two-hand aim yaw 13.8° → 1.5°, pistol aim walking pitch
  10.4° → −1.6°), the shot's flash and smoke from the weapon's own muzzle (`Instance::mSource`, `PedMuzzle`,
  `Muzzle::mHeight`), a cigarette in the right hand (ped_cig/ped_ember, drawn only while smoking) and a solved
  smoking pose (`kSmoke`: tip at the lips, was 8 cm short), `PedAnimState::mSmoke` easing, REG2_3D_TESTMUZZLE /
  REG2_3D_TESTSMOKE.
- 452: shadow diffusion — Vogel-disk PCF (12 taps desktop, 6 phone) turned by interleaved gradient noise and graded
  with a smooth ramp in the 3D view, penumbra scaled by sun elevation, moon, distance and (lamps) pool radius,
  0.22 saturation lift of a lamp's shadow strength; top-down keeps its hard-step 5x5/3x3 loops (`core.glsl`
  `ShadowTaps`/`ShadowLampSlot`, `lighting.glsl` `Shade`).
- 453: EXPLOSION EXTRAS in 3D — `port/3D/models3d_draw.cpp` effect slots 6 (soot mark) and 7 (metal shard)
  used by `blastextras.cpp` (the scorch flat on the ground, debris flat once it lies, hot additive), and the BLAST
  CLOUD (rat's column / mushroom / plume billows, `port_blast_cloud` 0..4 default 2, `REG2_3D_BLASTPLUME=1|0`,
  2D `port_DrawParticles` slot 5, 3D `AddEffect` slot 0); 130–157 fps TPP.
- 454: weapon models slimmed 7650 → 3872 tris (budget 700, max 526): octagonal `slab`, `plain_box`, radial-normal
  `tube` (no cap at the receiver end), `coil` as one corrugated tube, `wedge_z` forward-leaning magazines,
  `weapon_frame`/`magazine_hanging`/`sights` helpers, `finish()` + `@@SUMMARY@@` budget check; the shapes re-cut from
  the icons (slide bevel, stock crossbar, ogive warhead, three flame tongues, neck→butt shotgun stock, tanks off the
  launcher/flamethrower sight line, a single-tube suppressor).
- 455: car crossing audit — `add_floor_pan` on the flank (`flank=`) and cut at the cab/cargo join + arch ramps,
  `door_interior(bottom_at=…)`, the arch lip on the unlifted sections (`flank_plain`), cab-box seam 3 mm, measured
  ornaments tested against measured lamps in model space (both ends, mirrored), no boot ornaments on pickups/tows,
  measured tail lamp skipped under the rear-wedge pane, split post 1 mm clear of the glass; fleet 939 → 554.


- 456: CONTROLS split — control options only (plus a KEYBINDINGS row); new KEYBINDINGS subpage with the keyboard /
  alternate / gamepad binding table and DEFAULT KEYS, Escape returns to CONTROLS (`kKeyBindingsPage` in
  `port/src/menu.cpp`, `r2_395`).

- 457: car crossing audit — arch lip on the unlifted rings (`flank_plain`, three-box + one-box) and mud flaps
  outside the lip, measured front lamp clipped at the measured grille / skipped over the windscreen glare, APC
  barrels rooted at the turret's clear radius, one-box measured front lamps off, the train's dome clear of the
  coupler stub, fallback lamp domes on the bumper bar's shoulder (three-box + cab-box), bumper indicators in front
  of the rubber strip, door seam clamped to the body, hypercar cockpit floor on the tub floor, measured tail lamp
  clipped at the deck start, jeep roof ring on the crown, `door_interior` end walls and floor on the body's own
  rings; fleet 554 → 192 (17 cars left).
- 458: the eleven weapon models re-cut from the HUD icons (user_085..095 of the sprite atlas, ASCII silhouettes
  measured row by row, one mm/px scale per gun): squared full-length pistol slide with bore/hammer/beavertail, a
  21.6 mm tall smg receiver with hump and 73 mm magazine, 33.6 mm launcher tube with a 22.6 mm scope and long fore
  grip, ribbed cone emitter and live bands on the shocker, 27 mm molotov with a 22 mm flame, 25 mm ribbed grenade
  forward of the palm, shotgun neck-to-butt stock and ribbed pump, thick baton handle, flamethrower belly tank
  with twin hoses, 22 mm suppressor; `flank()` for symmetric side details, `bore()` for a dark muzzle; 3594 tris
  total (max 388).
- 459: the grips: `profile_x()` extrudes a convex side outline (the icon's silhouette of the handle) across x with
  bevelled edges and a `panel` plate per flank; all eight grips (pistol, smg, launcher, shocker, shotgun wooden wrist,
  flamethrower, silenced smg, dual) redrawn from the icons 19-42 mm below the frame (the old `hand_grip` box sat
  inside the ped's mitten and showed nothing), guard bows extended to the front straps, `hand_grip`/`mag_base`
  removed; 3594 → 3998 tris (max 428).
- 460: the truck's black roof: the roof band's middle must lie in the middle third of the sprite (the Truck Cab's
  dark chassis and the U-Jerk's bed were read as a canopy band and painted the 3D roof black), else the roof wears the
  lacquer (`models3d_draw.cpp` `BuildCarMaterialMap`); the door glass band scales to the station's own `top` (a
  15-19 mm sliver on 21 cars now 43+ mm), the door glass starts at the cabin's cowl instead of the roof's front edge
  and the mirror plaque stands on the glass (0.0036) when it is over a pane; fleet crossings 192 -> 192.
- 461: EXPLOSIONS page of OPTIONS (SCORCH MARKS ON/OFF, DEBRIS OFF/FEW/MANY, BLAST CLOUD
  OFF/COLUMN/MUSHROOM/PLUME/RANDOM — `settings.{hpp,cpp}`, `menu.cpp` `kExplosionPage`, translations r2_396..413),
  `blastextras.cpp` reads `PortSettings`; a burning car's smoke is rolled once per stage (`fire_smoke.cpp`
  `mSmokes`); NEON SIGNS light the street in 2D (`PortLights::NeonLights` in `Submit`) and in 3D
  (`GatherFrameLights`, `PortFrameLight::mPriority` ×3); `REG2_3D_NEONDBG`; the rat docs vendored in
  `docs-3d/reference/rat/`.
- 462: the paired pistols are a pair: `wpn_10.glb` is one long-slide automatic from the icon (no forward magazine),
  the renderer draws it in both hands (weapon class 4: `dual_pistol` → 4, both arms take the one-handed pose with
  the left roll negated), `BuildBones` outputs the `Hand.L` matrix and the left attach is its mirror
  (`diag(-1,1,1,1)`); `pedpose` mirrors the class, `pose_triangles(paired=True)` puts the model in both hands.
- 463: tree models re-cut from the game's vegetation sprites 219/220 (`REG2_3D_TILESHOT`): dark olive palette in
  `VEG_BASE` and the re-painted 2x2 veg atlas (broadleaf clumps, conifer spray, palm frond; default output path
  fixed), broadleaf trunk + 7 radial limbs + twigs + card clumps, conifer 13 whorls of drooping boughs with rolled
  `oriented_card` sprays instead of cones, palm ringed trunk with 16 V-folded frond ribbons on tile 3; `tile_uv` v
  flipped for the glTF exporter; 2071/2376/516 → 1181/1852/886 tris.
- 464: weapon geometry pass — `profile_x` takes concave outlines with a mitred bevel (the pistol's frame rail and
  slide step as one outline each), per-kind triangle accounting (`PARTS`, `@@PARTS@@`, 60 % warning for profile/coil),
  a SUPPORT gap check in `finish()`, a `DIM` dict per gun, and `tools/models/weapon_sheet.py` (contact sheet with the
  HUD icons); per-gun shapes: smg mag-well chamfer + lipped muzzle collar, launcher collars + deep scope bells with
  a lens, shocker core in a four-ring cage, molotov shoulder + knotted rag + curved flame, grenade spoon strap and
  wider pin ring, shotgun barrel/tube clamps + deeper pump grooves, baton 3-bump coil framed by rings, flamethrower
  single hose arc + stepped nozzle, silenced smg 18.4 mm can with a joint ring and taper, dual-pistol compensator
  and 45 mm grip; 3946 → 4330 tris (max 488).
- 465: NEON SIGNS on the 64×64 world tiles: `NeonTileTexture` (the rat port's `gbh.c` `neon_classify`), one light
  per sign (faces merged within 1.1 blocks, `in = 0.35 + 1.2·m` ≤ 0.8, `rad = 1.3 + 0.6·√area` ≤ 2.6) recorded from
  the game's own tile quads (`gbh_api.cpp` `DrawTileImpl` → `NeonTileFace`, double buffered) and from the 3D world
  bake (`world3d.cpp` `CaptureTriangle` → `NeonTileTriangle`, cleared in `BeginCapture`); `NeonLights` rows gained
  an intensity column; 16 tile signs in the 2D view, 24 city-wide after the bake.
- 466: the weapons at life size: `SCALE = 0.72` about the fist in `build_weapon.py` (`posed()`, `SUPPORT_POSED`,
  applied in `finish()`), the left arm's four numbers re-solved for the shorter SUPPORT reach in
  `models3d_draw.cpp` `kTwoHandCarry/kTwoHandAim` and `pedpose.py` (palm 0.04/0.06 mm off), the shotgun stock 39 →
  27 mm deep, the flamethrower handle off the belly tank and the wpn_1/9/10 trigger guards 14 mm.
- 468: the 2D ↔ 3D view change veil: `ViewTransitionVeil()` (`frame3d.cpp`) peaks on the frame the picture swaps
  (V press into 3D, end of the climb back, menu 3D VIEW) and fades over 0.45 s into the new picture while the
  pre-flash builds over the last 0.30 of the climb; `kVeilFS` in `gl_renderer.cpp` (final `Compose`/`Present`
  pass, 2D and 3D alike) is a radial zoom blur + chromatic fringe + vignette + warm light burst; `REG2_3D_VEIL=0`
  off, `REG2_3D_VEIL=<0..1>` holds a strength, `REG2_3D_VEILDBG=1` logs `[veildbg]`.
- 467: the car crossing audit closed — `audit_car_models.py --intersect` 192 → 0 pairs across the 83 cars: the
  wheel-well drum clamped to the unlifted loft + the narrowest shell of the cab/cargo lofts, the three-box roof
  fittings on `roof_peak` (the lid's 0.022·(cabin_top − belt) crown), the trailer legs on the tank's belly and behind
  the measured front lamp, `truncate_profile_at` + `windscreen_post_z` for a bonnet ornament under a split post,
  `add_flank_plate`'s row-refinement argument order, the beetle's flank from its own dome rings, the Fire Truck's
  ladder rails on the ladder box, `loft_wall_points(bilinear=True)` / `loft_surface_half(outer=True)` for the
  arch-clipped quads, door handles lifted over a fender lip, the one-box tail seam split around the measured tail
  lamp plate, and `CANOPY_GLASS_OFFSET = 0.0030` for the domed canopy panes with the mirror plaque on top of it.
- 469: `--doors` and overhangs cleared — the canopy panes stop 2 mm inside a door edge (`glass_spans`, the sheet
  1.7 mm past the panel had moved the door's hinge), the audit's door `top` check is per z bin with the
  sheet-on-paint exception (`doors_report`, `lines()`), and the rail coupler stubs (80.5 mm) and trailer drawbars
  (140 mm) stand 55 mm out, inside `END_MARGIN`; item 23 marked done (cars.py only dumps specs).
- 470: Vulkan frame path — per-map shadow cache across frames (far keyed by the snapped box/sun/extent/world like the
  GL far map; near and each lamp tile also by `CasterPassHash` of the captured casters), the GL far shadow capture
  walk skipped on VulkanOnly frames when cached, and the world batch metadata built once per bake
  (`ShotWorldBatches`); `REG2_3D_VKSHADOWNOCACHE`/`REG2_3D_VKSHADOWEACH` A/B; TPP fps 64/51/41 -> 78/67/59
  yard/street noon/night.
- 471: high-resolution font glyphs — every style font glyph the game draws is marked (`port_MarkFontTexture`, from
  `TextureCache.cpp` `PortMarkFontGlyph` and `port/src/glyphs.cpp`) and built from its own pixels at the draw's
  screen magnification (`RenderVerts` `quadW * PixelScale / texW`, `Resolve` `BuildHdGlyph`: Catmull-Rom colour with
  anti-ringing clamp + smoothstep silhouette, tight `w*N x h*N` texture, `RS_FILTER_LINEAR` forced); switch
  `REG2_3D_FONTHD` (0 off, 1 original, 2..6 fixed); `IRenderer::PixelScale()`; HUD, pause and frontend menu text
  sharp and anti-aliased at 1440p.
- 472: WEAPON WHEEL (P2.1) in `port/src/weapon_wheel.{hpp,cpp}` — closed pie of the carried weapons (one picture
  factor, ammo, hub name), right stick pointing, NEXT/PREVIOUS stepping, in-car WEAPONS/VEHICLE toggle, slow motion
  x4 (`PortWeaponWheel::StepUs` in `frame_loop.cpp`), input word edited in `do_network_and_local_inputs` (weapon set
  at once solo; NEXT/PREVIOUS presses over ticks in a network game, the HUD showing the target via `HudWeapon`);
  the controller on our own pad layer: control 16 WEAPON WHEEL (T, pad LB hold 250 ms / tap = PREVIOUS WEAPON,
  `WheelSharesPrev` gated on the setting), `port_WheelStick`/`port_WeaponWheelOpen` in `pad.cpp`, `port_PadKeyState`
  for the test API; settings WEAPON WHEEL / WHEEL SLOW MOTION in ADVANCED's PLAY group, translations r2_414..433,
  `REG2_3D_WHEELDBG`, `REG2_3D_GIVEWEAPON` takes a list; the tile NEON SIGNS code (`lights.*`, `world3d*`,
  frame3d's `neonOut[8]`) restored from the worktree after the parallel session's commits reverted it.
- 473: flamethrower (`wpn_8`) rebuilt from the icon's pixel spans: shroud tube 20.9 × 16.4 mm with four vent slots
  per flank and a bevelled nose, Ø5.6 mm nozzle under it (`DIM8` muzzle `HY−103 mm`), wedge-nosed belly tank
  (rows 16..21), dome-shaped fore grip carried down to the left palm (SUPPORT gap 0.72 mm), receiver `slab` with a
  tank-coloured flank band, Ø3.8 mm gas pipe + valve block on the top rail, straight diagonal hose on the right
  flank (col 46 row 5 → col 31 row 24), trigger guard cols 48..56 and the slanted rear grip carried to z +22.5 mm;
  no pilot flame; 422 → 674 tris, 7 → 6 materials (all used); silhouette within 1–2 mm of the icon per column.
- 474: car model needle triangles cut 37 865 → 23 506 (−37.9 %): `safe_y(y, step)` in `rounded_section` /
  `greenhouse_section` moves a curve sample to the middle of the gap beside a band level (was a 1 mm pair per station),
  `thin_z_rows` / `thin_shares` drop near-duplicate pane rows and columns (triangles 568 418 → 553 074), and
  `add_flank_drum`'s end cap is one strip from `flank + 0.4·clear` to the arc instead of a cap plus a 0.5 mm skirt.
- 475: `tools/fonts/sty_to_ttf.py` reconstructs TrueType fonts from the game's .sty bitmap glyphs (pixel-square
  `glyf` contours, cell widths as advances, space from slot 77, unitsPerEm = cell height * 64, cmap ASCII + the
  game's Latin-1 extended map, upper-case fallback for fonts without lower case, `--outline none` drops the
  near-black shadow layer); 17 fonts of fstyle/bil generated outside the repo and verified (bil_f1 pixel-identical
  to the sprite masks); in-game rendering stays on the t471 high-resolution bitmap glyph build.
- 476: Vulkan frame path again — the far sun map holds while the clock runs (the drift test is the GL far cache's
  0.002, was redrawn in 53 % of frames), the depth passes bind the dummy tile set and push once per opaque run
  (only cut-out batches bind their tile), the colour pass writes a bind/push only on change, and the readback is
  one copy into the caller's vector (no 14.7 MB allocation a frame); 2.2–3.8 → 1.1–1.4 ms readback, 10 262 → 1 201
  shadow batches a frame, record 0.2–0.3 ms a shot.
- 477: rain and thunderstorms (storm preset, flash envelope + seeded sky bolt + thunder delay, `EffectiveSun` flash,
  shared sky shader), dynamic sky (faster evolving clouds, cloud cover blended per preset — was stuck at 0.22 —
  clouds cover the sun), RANDOM rain/storm spells in PortWeather, 2D rain streaks + flash veil, CC0 rain/thunder
  WAVs in `assets/audio` mixed by miles.cpp (`port_WeatherLoop`/`port_WeatherPlay`), `REG2_3D_WET`/`FLASH`/`BOLT`.
- 478: style font glyphs drawn from the rebuilt `.ttf` faces (`port_SetFontFace`/`port_MarkFontTexture` take the
  face and the Unicode character, `RasterGlyphCoverage` in `gbh_api.cpp`) while the colour stays the style's
  palette-index art — gradients, outline, shadow and `font_remaps_8` remaps untouched; faces found next to the
  style file (`sty_to_ttf.py --install`), byte-identical masks, A/B 806 differing pixels over a 2560×1440 frame.
- 479: Vulkan frame path — `REG2_3D_VKGPU=1` GPU timestamps per shot stage (the whole frame is ~2-3 ms of GPU work:
  shadow 0.88, sky+world 1.18, models 0.36, post 0.03, copy 0.20 at 2560x1440), the mirror shot is submitted without
  its own wait (`WorldParams::mDeferWait`, the colour shot's wait covers both — one round trip a frame instead of
  two; in-process bracket 28.4-29.1 vs 33.0-33.5 ms period with `REG2_3D_VKNODEFER=1`, water view parity = noise),
  and `REG2_3D_PROF` in the Vulkan-only path now times the Vulkan shots (`compose`) and the composite (`post`, 0.86 ms).
- 480: MIXTAPE (P2.2) — `port/src/mixtape.{hpp,cpp}`: `media/` folders as albums (MP3/FLAC/WAV/Ogg, `.m3u`
  order, decoders vendored in `port/include/3rdParty/media/`), a station after the last of the game's five
  (next past the last / prev before the first turns it on, leaving goes to the first station that way), per-car
  memory `0xFA` in `Car::mEmitterStatus`, a play head on the game tick (keeps running while off / out of the
  car / paused, wraps to the next song), mixed in `miles.cpp`'s `AudioCallback` at the CD volume, RADIO line
  showing the song; `REG2_3D_MIXTAPEDBG`, `REG2_3D_MIXTAPETEST=<step>:on|off|next|prev|label|tracks`.
- 481: pedestrian shoulders and hands: the ball on each `UpperArm` joint replaced by a deltoid loft that starts
  inside the shirt's shoulder shelf (weights `Chest`/`Shoulder`/`UpperArm` blending over the joint) and swells into
  the arm 18 mm below it — no 7 mm gap, no ball 10 mm above the shoulder line; `SHIRT_PROFILE` top two rings
  0.0500/0.0474; the hand is a 2.9 cm thick, 7.4 cm broad palm with four 8-station fingers wrapped round the weapon
  grip channel (|x| 0.0584..0.0656, y 0.154..0.170) and a 5-station thumb over it, gloves a palm-shaped shell;
  11844 -> 13140 tris.
- 482: settings menu cleaned up — six OPTIONS pages (GAME, GRAPHICS, CAMERA, DISPLAY, SOUND, CONTROLS) with the
  PLAYER (PLAY + BLOOD AND GORE), EFFECTS (post effects + EXPLOSIONS) and WORLD (TIME OF DAY + WEATHER) subpages plus
  KEYBINDINGS; BLOOD + BLOOD EFFECTS merged into BLOOD OFF/ORIGINAL/FULL, SHADERS + PIXEL LIGHTING merged into MODERN
  LIGHTING (PRESET sets both); LIGHTING shown as TIME OF DAY under TIME; new texts r2_434..r2_444.
- 483: the 2D ↔ 3D view change dissolves sprites into models: `ViewTransitionModelBlend()` (`frame3d.cpp`,
  `smoothstep((sSwoop − 0.12) / 0.60)`, 0 sprites → 1 models) makes `HideSprite` register a car/ped's model
  (`SetLastFade(blend)`, `uFade = nearFade * mFade` in models3d_draw) together with its sprite billboard
  (`AddSprite`, fade 1 − blend, `uSpriteTint.a` in models_sprite.frag, blended with depth writes off); static props
  dissolve via `AddStaticPropModel` + the `StaticPropModel` branch; `REG2_3D_MODELBLEND=<0..1>` holds a value;
  `SetView3D` lands `sSwoop` on the chosen view.
- 484: item 26b — the one-box (van/bus/APC/buggy/train) roof no longer samples the sprite's end-wall rows: a new
  `BODY_LAYOUT` global and `bake_plan_uv` gives a top face outside the roof plate the `roof` region on a `onebox`
  body (0 plan faces on all 19 one-box cars; the Van's rear roof uv 0.151..0.599/0.049..0.077 → 0.950/0.875); 14
  models rebuilt, geometry and triangle counts unchanged.
- 485: WORLD subpage (TIME OF DAY + WEATHER) moved from GRAPHICS to GAME — time of day and weather are world/game
  behaviour, not rendering; GAME now opens PLAYER and WORLD, GRAPHICS only EFFECTS (kWorldPage under kGamePage in
  port/src/menu.cpp, Back returns to GAME).
- 486: top-down view on the OPENGL 3D pipeline — `sTopDown3D` (`frame3d.cpp` `PollToggle`) makes the top-down frame
  the GL 3D passes from the game's own top-down camera with the game's sprites as billboards instead of the models
  (same lighting/shadow/post as the 3D view; Vulkan top-down unchanged via `sVkTopDown`), classic 2D top-down only
  with `REG2_3D_TD2D=1` (or as the fallback when the 3D world/pass is not ready).
- 487: P2.2's second half — RADIO DIAL (`port/src/radio_dial.{hpp,cpp}`: hold NEXT STATION 250 ms = the radio on
  the HUD, KNOB or LIST, 87.5-108.0 MHz, stations of the level's slots + RADIO OFF at the bottom + MIXTAPE past the
  top, game static between them, slow motion; the tune walks the game's own station change), RADIO OFF and
  REMEMBER RADIO STATION in mixtape.cpp, NEXT STATION on L3 (tap/hold) and mouse 4/5, the SOUND page's RADIO group
  (RADIO DIAL, RADIO TUNING, REMEMBER RADIO STATION, TURN RADIO OFF, MIXTAPE SOURCE/ORDER); `REG2_3D_RADIODBG`,
  `REG2_3D_RADIOTEST`.
- 488: P2.3's first slice — ANALOGUE FEEL on the CONTROLS page: the steering's dead zone (4..20 %, 25 % = ORIGINAL)
  and curve (1.0..3.0) and the pedals' curve (1.0..2.4), the presets ORIGINAL / SMOOTH / SNAPPY / HEAVY (the rat
  port's numbers) with CUSTOM when the numbers are set by hand; `Curved()` in compat/src/pad.cpp. P2.5 mods:
  recorded as skipped — the rat port's mods are libraries against its recompilation host (`guest_base` + VAs,
  `call_guest`, its `gbh_*` renderer), which our decompiled port cannot load; only a data-only overlay would be
  portable.
- 489: finger bones — 20 new joints (`Index1/2`, `Middle1/2`, `Ring1/2`, `Little1/2`, `Thumb1/2` per hand,
  `tools/models/peds.py` `_finger_bones`), placed on the rest grip's curl, per-ring weights in `build_ped.py`, the
  skinning palette 32 → 48 (`uBones[48]`, `kMaxBones = 48`, `mBones[48]`, `uBoneLocs[48]`, `bones[48 * 16]`), and
  `JointPose` `fingerOpen`: fingers curl about z (proximal 1.35·open, distal 1.75·√open, negated on the left), the
  thumb about x — shut on a gun, half open on a bare hand, open on a throw release, fist on a punch; 47 bones,
  13140 tris per ped.
- 490: Vulkan answered — where the frame time is left (GPU ~2–3 ms, shot wait 11–26 ms, GL capture walks ~2.3–3 ms,
  readback 1.1–1.4 + composite 0.86, shot build 0.7–1.0 ×2) and what to optimise next (frame pipelining with
  fences, the dma-buf hand-off, the reflection capture walk, cached descriptor writes); Vulkan 1.4 only as
  feature opt-in (timeline semaphores 1.2, sync2/dynamic rendering 1.3), the request stays 1.1 for Android; the
  top-down sprite colour report measured (billboard = sprite art at noon, GL/Vulkan stats equal; the difference is
  the 3D `Shade` on the billboards vs the classic 2D frame).
- 496: phone booth re-cut from the game's phone sprite (code_obj1 510..512): wide cream console (keypad, pale
  cyan display, chrome coin slot/return, shelf), curved handset with octagonal cups, rubber grilles and a coiled
  cord, dark inner wall liners, ribbed floor, bolted hood sign; 1212 -> 1936 tris, 15 materials; ReadPhoneLook samples
  the handset from its grip column so the red and yellow remaps keep the beige idle / orange ringing handset.
  Next (tomorrow): confirm the idle f510 handset colour in the `REG2_3D_PHONEDBG=1` log, a front TPP shot of a
  red and a yellow phone (handset beige, not wall colour), top-down 3D / Vulkan look; optional: fewer ink lines on
  the console.
- 492: P2.3 — PUNCH: control 17 (key G, pad X shared with HORN OR TAUNT while the option is on), the PUNCH setting
  on the CONTROLS page (`port_punch`, off), `port/src/punch.cpp`: the attack bit in the local input word, the weapon
  left out of the ped's hands (GetCurrPlayerWeapon NULL) and SetAttacking as with fists; on foot, single player.
- 493: plan and status handoff (documents only) — PLAN-GTA2-RECOMPILED.md opens with §0 "Status and the next
  session": a table of every candidate (done / open / skipped, the turn, our file) and the ordered list the next
  session starts with (P2.3 remainder: mapping by function, CAMERA PAN, TURRET AIM, device button symbols + pad
  picture, on-screen keyboard), then P2.4, P2.6, P3.1, P3.2 and the open P1.3/P1.5/P1.6 bits; STATUS Open item 35
  points there.
- 495: handoff for the top-down sprite colour report (user message cut off, no code): the billboard texture is
  `UpscaleLanczos` 4x AND `BlurPaintTexture` (sigma 0.55 source texels, models3d_draw.cpp `UploadSpriteTextures`) —
  suspected cause of "washed-out cars" in top-down 3D (classic 2D samples the raw art); next: A/B `REG2_3D_CARBLUR=0`
  and `REG2_3D_SPRITEUPSCALE=1` at hour 12 `tp 90 96`, then a crisp billboard-only upload or `uSpriteTopDown`.
  Vulkan frame path next steps from t490 recorded too (pipelining fence, dma-buf hand-off, reflection walk).
- 496: handoff for the model stream (documents only) — what is done (t466 weapons at 0.72 life size and the
  re-solved left arm, t473 flamethrower from the icon, t481 ped deltoid shoulders and the fingered hand, t489
  20 finger bones and the 48-bone palette with `fingerOpen` in `JointPose` + `pedpose.py`) and what to pick up
  next: fingers in the game on throw/punch/smoke, per-finger curl and thumb opposition, the left hand on two-hand
  guns, the `SMOKE_POSE` cigarette check, the straighter `wpn_6` grip, the rebuilt `wpn_8` fore grip in the hand.
- 502: loading screen without text — the `LOADING` label and the `%` removed from `port/src/loading.cpp`
  `Compose` (they changed from the frontend's fonts to the level's message font at the 35 % stage, when
  `LoadGameFiles` swapped the style in); the original PS1 picture and the progress bar only, verified in frontend
  and `skip_frontend` hidden runs with frame dumps; unused helpers and includes dropped.
- 500: doors that lift about the roof line — the opening frames of all 68 cars reviewed again, lift = 1 Wellard,
  35 Benson, 36 Schmidt, 83 Furore GT (`DOOR_SWINGS`); the models had no `extras.swing = "up"` at all because
  `door_spans()` read the flag from an empty `door_art` — now the reviewed table decides
  (`lifting = door_swing == "up"`), new two-frame `measure_door_lift` in `spritescan.py`, `shape.doors = "up"` in
  specs 001/035/083, those four GLBs rebuilt (geometry and 553 074 tris unchanged, crossings 0, overhangs 0/83,
  doors empty); filling `door_art` in the specs tried and reverted (Box Truck wheel seat, Fire Truck crossings).
- 501: handoff (diagnosis only, no code) — the connector ceiling at cell 235,40 lvl 2 (bil) has no texture: the
  level-3 cells 235,39..41 carry only wall words (scaffold tiles 843-847) with `mLid == 0`, and the lidded facade
  blocks at 236,38..40 lvl 3 are skipped by the underside pass (`belowHasWalls`); next: dress the connector span
  with a ceiling tile like the other connectors (turn 207/208 paths), re-test from a clean build.
- 501: font plan for tomorrow (docs only) — the gap to "everything on fonts": faces come only from installed files
  (fresh machines fall back to the turn 471 bitmap build), run-time built letters and kanji are not in any face, the
  faces are pixel squares and the renderer rasterises at integer N = clamp(ceil(mag·1.5), 2, 6) then minifies; plan:
  the engine builds the faces from the style tables (C++ TrueType writer, built letters under U+E000+cp,
  `REG2_3D_FONTDUMP`), smooth outlines (exact boundary trace + Douglas-Peucker + quadratic corner rounding, both in
  `sty_to_ttf.py` and the builder), rasterisation at the real screen scale (`mag`, outW/outH, `mFontHd` in
  thousandths); measured: font cells per style (HUD/text 12×25, message 33×64, fstyle 21×22 menu…), one cell height
  per font, HUD font art has no counters; test API goes silent in the pause menu on the current HEAD.
- 504: the V dive leaves from the game's own 2D camera: `SwoopCamera` (`frame3d.cpp`) pivots from
  `gViewCamera->mCurPos` to the character's focus on the eased clock (the 2D view leads a car 180–240 units and
  lags a runner, so the old dive above `focus` snapped the street sideways on the first 3D frame), FOV pulse
  `sin²`, aspect blends from the screen's, the swoop call is guarded to `sTppOn` (top-down 3D after a climb keeps
  the game's camera); eye y 99.767 vs 99.745 at the swap (was 100.244, +0.50 cell).
- 503: weather simulation rework (WIP) — `port/src/weather.cpp` now runs one continuous simulation (`WeatherVec`
  + 7 stages clear/partly cloudy/overcast/light rain/rain/storm/fog, `PickNext` neighbour graph weighted by the
  clock, whole-vector smoothstep blends 20–110 s, stage holds 35–300 s, WEATHER off fades to clear without
  snapping); `PortPass3D::SetWeatherState` takes the state as-is (`PushPass3D` from both views, `REG2_3D_WEATHER`
  still overrides), sky shader hides the sun disc under a closed deck. Next: WEATHER setting reduced to one
  ON/OFF (drop kWeatherMode/kFogStrength and r2_374..r2_388), in-game verification and tuning.
- 506: lamps above the bumper bars — the sprite's measured `parts.lamps` blobs no longer lie on the bonnet/boot
  (`add_lamps` lays no contour on `surface` any more; the one-box tail plate on the tail plane stays), every lamp is
  the dome pair on the end plane at `lamp_y` raised over the bumper bar; the hypercar's `lid_patch` headlamps
  removed (nose domes), its tail cone lamps kept; `grille_half` / `front_z` / `rear_z` parameters: threebox
  `nose_obstacle` (slab between the guards / the guards' outer edge / Zaton grille + guards on a fastback), tractor
  `width·0.21`, tanker end-disc face, and the dome shrinks to the gap beside the obstacle (Panto, Furore GT,
  Spritzer, Tanker, Truck Cab SX, Z-Type crossings cleared); 45 GLBs rebuilt, 553 806 tris, crossings 0,
  carcheck 83/0, overhangs 0/83, doors empty, slivers 23 482.
- 504: chase camera stutter while driving — the chase yaw follow and orbit decay were per-frame factors
  (`kChaseFollow 0.09` a frame: 0.1 s at 144 Hz vs 0.33 s at 30 Hz) and the speed behind DISTANCE AT SPEED /
  LOOK AHEAD came from the sprite's frame-to-frame move (`* 9.0`), so the focus jumped by 0.5-0.8 blocks a frame
  and the boom swung 1.950..2.356 blocks on a straight road; now time-based (`kChaseFollowTau 0.18 s`,
  `kChaseSpeedTau 0.20 s`) with speed = `Car::GetVelocity() / GetMaxSpeed()`; measured focus deltas +0.003..+0.148
  smooth, distance 1.943..2.134; next: turning / long-straight and frame-limit A/B validation.
- 507: the V dive checked in a driving car (continuation of 504) — the 2D camera leads the car 0.45 cell; the
  swap frame moves the eye (−0.0080, +0.0014, −0.0012) vs the 2D frames' own (−0.0081, −0.0006, 0), the dive
  speed is one smooth bell 0 → 26.7 → 0 cells/s and the climb's handover to the 2D frame is 0.0066 (an ordinary
  step); no code change, the temporary `spawncar`/`vpress` test hooks are gone.
- 510: top-down 3D view car/body shadows from the 3D models — `Instance::mShadowOnly` + `SetLastShadowOnly(bool)`
  (`models3d_draw.{hpp,cpp}`, skipped in the colour/mirror pass) and `HideSprite` (`frame3d.cpp`): in the top-down 3D
  view a car/body with a model gets the sprite billboard without a cast shadow and the model as a shadow-only caster
  (the sprite stays the picture; `modelBlend` 1, `NoteTppCar` skipped, `sSpritesForced` read once in `PollToggle`);
  `models_sprite.vert.glsl` lays the card on its base layer looking straight down (`lying`, centre dropped half its
  height) and the depth passes use the same map-plane `turn`/`centre`. State: units build, full link blocked by a
  WIP in `port/src/settings.cpp`; next: verify the car shadow in a hidden top-down run at hour 12/15 with a car in
  frame, then Vulkan and night.
- 514: top-down sprite colours — the billboard texture no longer takes the lacquer blur (`UploadSpriteTextures`
  `upload` lambda lost its `paintBlur`; `UploadCarSheet` keeps it): parked-car crop chroma 19.3 → 22.5 (classic 2D
  reference 19.5), top-down 3D frame 17.76 vs classic 2D 17.61. And the classic 2D view's sun shadow on the Vulkan
  renderer: `VulkanShadowMaps` uploaded depth as `GL_FLOAT` (GLES → 0x502, the map never landed), now normalised
  `GL_UNSIGNED_INT` for the sun map and the lamp atlas — the Vulkan-map 2D frame matches the GL-map frame (diff mean
  0.23); `REG2_3D_TDSHADOWDUMP` writes from the floats, `REG2_3D_LIGHTDBG` prints the shadow box/texel/map name.
- 513: vehicle TPP camera pivot — LOOK AHEAD shifted the camera's focus (the spring arm's pivot and the mouse-orbit
  centre) up to 1.2 blocks ahead of the car; `PortCameraExtras::LookAheadLead` now only tilts the aim ahead along the
  view direction (`BuildCamera` re-aims at focus + view yaw × lead, `sChasing && !sApiCamera`), the eye, the wall
  clearance and the orbit stay on the car centre (`sFocus` = sprite position; `sChaseHeading` removed); measured
  focus = car position every frame, boom 2.034 behind, camera pitch −0.120 → −0.093 at speed, yaw unchanged.
- 514: top-down sprite colours — the billboard texture no longer takes the lacquer blur (`UploadSpriteTextures`
  `upload` lambda lost its `paintBlur`; `UploadCarSheet` keeps it): parked-car crop chroma 19.3 → 22.5 (classic 2D
  reference 19.5), top-down 3D frame 17.76 vs classic 2D 17.61. And the classic 2D view's sun shadow on the Vulkan
  renderer: `VulkanShadowMaps` uploaded depth as `GL_FLOAT` (GLES → 0x502, the map never landed), now normalised
  `GL_UNSIGNED_INT` for the sun map and the lamp atlas — the Vulkan-map 2D frame matches the GL-map frame (diff mean
  0.23); `REG2_3D_TDSHADOWDUMP` writes from the floats, `REG2_3D_LIGHTDBG` prints the shadow box/texel/map name.
- **513** the sprite → model cross-fade is gone: a hard cut at `kModelSwapSwoop` = 0.33 (where the sprite cards
  stop lying flat) under a real screen defocus — `ViewTransitionBlur()` a bell over the swoop centred on the cut,
  `kVeilFS` gains `uVeilBlur` (12-tap golden-angle disc blur, `kVeilBlurHeight` = 0.016 H) and the veil wash is
  softened (0.45 → 0.26); measured swap frames f921 / f1543 at blur 0.9997 / 0.9971.
- 516: widescreen frontend and loading screen — `GLRenderer::SetDesignSize` draws the 640×480 design stretched over a
  frame of the screen's shape, `port_FrontendFrame` (`Frontend::Render`) sets that frame (`port_SetFrameWidth(true)`,
  frame 852×480 in a 1706×960 window) with the style page left at design off (`PortWelcome::Shown()`), `port_FrameSize`
  = drawing space / new `port_FrameScreenSize` = logical frame, `port_MousePos` maps the pointer through that frame;
  the loading picture covers the frame (`loading.cpp` `Compose`, cropped top/bottom, bar 72 % of the frame width); game
  frame, HUD and pause unchanged (design cleared on `Vid_SetMode`); measured 1704×960 frontend/loading frames, the
  click at window (900,572) selects START PLAY IN AREA, first game frame 2560×1440.
- 520: fonts — the engine writes the style faces (port/src/font_face.cpp, TrueType writer: 11 tables; glyphs = the
  font's slots + run-time built letters under U+E000+cp; file override kept; REG2_3D_FONTDUMP), smooth outlines
  (exact pixel-boundary trace + Douglas-Peucker 0.6 px + quadratic corner rounding 0.42 px, in sty_to_ttf.py
  --corners/--simplify and the C++ builder), glyphs rasterised at the draw's real screen scale (mFontScale
  thousandths, outW/outH, 6 % headroom; 36×75 vs 60×125 for the HUD font at 3×); engine vs tool faces bit-identical
  at the frontend, Polish built letters Ś Ę Ź Ó Ć on the engine face (148–150 glyphs), bil_f1 'A' outlines equal.
- 521: audit of external libraries — pinned vs latest (2026-12-22): SDL3 3.4.18→3.4.22, zlib 1.3.2→1.4, xz 5.8.4→5.8.5,
  llvm-mingw 20261020→20261215, ANGLE 2026-11-29→2026-12-20, ENet master 5a9c537→5aa1b68; OpenAL Soft, libarchive,
  unshield, libbink, naett, dr_libs, stb_vorbis and the AppImage runtime are current; Android AGP 8.13.2/Gradle 8.14.8
  vs 9.5.3/9.9.4, NDK 29 vs r31; touchpoints listed in STATUS-3D Turn 521.
- **521** faces built twice: wipers/tank exhaust chains use `poly_tube` (no joint caps), `add_door_seams` dedupes the
  shared door edge, `ornament_covered` drops an ornament inside a bigger one, the canopy pane skips the 0.0 share,
  train tail lamps respect the coupler; new `audit_car_models.py --doubles` (fleet 0); 542 102 tris, crossings 0,
  symmetry 0.22 %.
- 522: bumps implemented (user picked SDL3, zlib, xz, llvm-mingw, ANGLE, ENet + rebuild): versions.sh URLs/SHA-256
  and every script's archive names updated; ENet master commit 5aa1b68 applied over 1.3.18; deps-mingw64 and
  deps-android rebuilt; Linux build, ctest -L net 8/8, Windows cross build and Android APKs green.
- 523: true spatial 3D sound in TPP (`miles3d.cpp` `sSpatial`/`port_Sound3DSpatial`, listener orientation `M(fwd)`/`M(up)`
  fixing the swapped left/right, OpenAL inverse-distance falloff with the game's min/max distances, 2D requests
  relative to the listener, source height; `sound_obj.cpp` keeps the emitting volume and sends z in TPP;
  `frame3d.cpp` height over the listener's plane; top-down unchanged; harness + hidden run measured.
- 524: GitHub Actions readiness audit (no build triggered; all five workflows are `workflow_dispatch` only):
  actionlint 1.7.12 + shellcheck 0.12.0, YAML parse, all `uses:` tags and submodule commits verified; fixed
  `ci.yml` `actions/cache@v3` (retired Node runner) -> v4 in the three VC6 jobs, and `web.yml` Version step now
  survives the fork's missing tags (empty `GTA2_VERSION` -> CMake default 0.1.0-dev); ledger diffs refreshed.
- 525: Web workflow disabled on GitHub (`gh workflow disable 459557694` -> `disabled_manually`); web.yml kept (upstream
  file, ledger) with a header comment, diff refreshed.
- **526** faces lying on top of each other: new `audit_car_models --overlaps` (same-facing coplanar overlap, 0.3 mm
  default); bumper rub strip segments meet edge to edge (1 448 pairs), split-screen post and wipers use `poly_tube`
  (152), interior box floor stands on the floor pan (816 mm²), tractor hood rear cap dropped under the cab cap;
  542 060 tris, crossings 0, doubles 0, overlaps 219 (flat-colour trim).
- 527: P2.3's pad picture — the GAMEPAD LAYOUT page (OPTIONS > CONTROLS, `port/src/pad_layout.{hpp,cpp}`) with the three
  CC0 pad drawings (Xbox / PlayStation / Nintendo: `port/resources/pad_*.svg` + `pad_pics.py`, sprites 13..15), the
  VIEW row ON FOOT / IN A CAR and PAD PICTURE (AUTO/XBOX/PLAYSTATION/NINTENDO, `port_pad_picture`), each control's
  label read from our own pad bindings and settings (TWIN STICK, WEAPON WHEEL, PUNCH, SPRINT, RADIO DIAL) with lines
  to the buttons; PAD PICTURE also picks the prompts' button symbols (`port_PadKind()`); PUNCH no longer takes the HORN
  OR TAUNT button in a car; r2_477..r2_500; `REG2_3D_PADLAYOUTDBG`.
- 530: GAMEPAD LAYOUT's composition — the rows under the page title (y 58), the pad picture centred in the middle of
  the screen (y 134..321, centre 227 of 480; was 297) and PAD PICTURE's help line under the picture (`menu.cpp`
  GetLayout/Draw).
- 531: Vulkan-only frame — the model/sprite capture walk stops issuing the GL calls nothing reads
  (`sModelSkipGl` + `SkipGlScope` in `PortModels3DDraw::Draw`: the `ModelUniform*` wrappers and the per-mesh
  attribute block skip the driver call, the record stays; texture binds stay — skipping them broke the sprite
  texture upload inside the walk, shack zone diff 2.08/255) and `CompositeVulkanFrame` names its texture unit
  (`glActiveTexture(GL_TEXTURE0)` — the picture came out as sky without it). Measured interleaved A/B: the three
  capture walks 2.22–2.25 → 1.86–1.92 ms a frame (−0.35 ms, −16 %), picture unchanged on static geometry.
  Rejected and noted: held (mapped) readback (GL upload from it 7.6 ms vs 1.3 + 0.85 through the vector) and
  shot-build scratch reuse (no change in the `buffers` step). New build stamps ubos/cull/modelblocks/spriteblocks.
- 532: HUD digits on the fonts — the digit strips (`user_6` sprite 158) become engine faces
  (`PortGlyphs::NoteDigitStrip` / `MarkDigitTexture`, `BuildDigitFace`, `port_UnmarkFontTexture`), the SA HUD's clock
  and cash draw their own cells through `DrawStripDigit` with two port palettes keeping the white / green colours, the
  ammo is font text and the RGBA digit atlas is gone; the turn 520 renderer/tool work t527 had reverted restored.
- 533: widescreen frontend, second pass — only the background art is stretched: `GLRenderer::SetDesignPage` draws the
  page in its own pixels, the 640×480 design centred in the frame (the art keeps the stretched mapping);
  `PortFrontend::Page()` (`port/src/frontend_page.cpp`, after `DrawBackground`) draws the logo pad from the page's own
  art 1:1 under a stadium mask (the stretched badge lies inside it plus a black panel right of it; hidden-logo pages
  black the whole pad), then `port_FrontendStretch(false)` for the text, rows and panels; `port_MousePos` subtracts
  the page's centring; loading picture drawn across the whole frame (`loading.cpp` `Compose`, no cover crop) so the
  GTA2 logo in the art stays whole; `port_DrawPictureVersioned` (slot 16) so the logo sprite re-uploads with the
  page's art; measured: rows start at logical 406, badge 347 px, click (1001, 570) enters START PLAY IN AREA, 4:3 and
  the welcome page unchanged.
- 537: dialog text verified on the faces — the mission transcript (`gBriefFont = gStyleTextFont`), pager and pickup
  text draw from the marked style glyph textures (`mSpriteTextures` + `mFontRemapTextures`), the `#` colour codes
  switch to `font_remaps_8` remap textures that are marked too; A/B `REG2_3D_FONTHD=0` vs default: smooth vs
  blocky, gold/cyan colours unchanged.
- 538: the Vulkan renderer tries its own hand-off first — the shared frame through `eglCreateImageKHR(EGL_LINUX_DMA_BUF_EXT)`
  + `glEGLImageTargetTexture2DOES` (`SharedFrameTextureEgl` in pass3d.cpp; pitch/offset from
  `vkGetImageSubresourceLayout`, DRM_FORMAT_ABGR8888, linear modifier), `SharedFrameWanted()` makes the attempt the
  default (`REG2_3D_VKSHARED=0` off) with the readback as the fallback (the composite marks the frame and the next
  one comes back by readback). On this machine Mesa refuses the fd with EGL_BAD_PARAMETER (0x300c) for every fourcc
  and with/without modifiers — logged once, frame unchanged (post 0.87 ms, picture 59.0 vs 59.1). Readback stays the
  OpenGL renderer's path.
- 539: removed the stray `/mnt/Storage/Games/GTA` folder — leftover install prefix of the t522 mingw64 deps build (the checkout path's space split `-DCMAKE_INSTALL_PREFIX=$P` unquoted in `deps.sh`; SDL3 3.4.22, zlib 1.4, xz 5.8.5 and OpenAL Soft landed there before unshield failed); the real `build/tools/deps-mingw64` is untouched.
- 540: FONTS in the menu — GRAPHICS > IMAGE row (`kFontStyle`, `port_font_style`, NEW the default / ORIGINAL),
  `PortSettings::FontFaces()` read every draw by `gbh_api.cpp` `FontHdMode()` (`kFontOff` makes `Resolve` fall back
  to the game's pixels at once; `REG2_3D_FONTHD` still wins); `r2_501`..`r2_503`; measured: menu row and value,
  pixel transcript and HUD with the stored 0, pixel → smooth → pixel in one run.
- 541: underside pass keeps wall-storey ceilings — `belowHasWalls` removed from `world3d_bake.cpp` (the ZAIBATSU
  arcade at wil 228,30..32 lvl 4 had only 228,31 from the t517 deck rule, 228,30/32 were skipped); undersides wil
  2722 → 3780 tris, bil 5156 → 8752, ste 3590 → 6434; new `tools/audit/audit_undersides.py` replays the rule over
  bil/wil/ste (wall-storey ceilings 2388 / 729 / 1615, deck ceilings 2988 / 969 / 3643, overhangs 3717 / 2243 / 2286).
- 542: FONTS moved from GRAPHICS > IMAGE to DISPLAY > HUD, after HUD STYLE (`kDisplaySettings`, all platform
  branches); measured in a hidden frontend run: the page fits (14 lines), FONTS reads NEW/ORIGINAL, Left writes
  `port_font_style = 0` and the page text turns pixel at once.
- 540: top-down 3D sprites fixed — depth test off for the colour sprite pass in the top-down 3D view (cards draw in the game's order, no longer swallowed by walls, Vulkan pipeline 2), native `GL_NEAREST` sprite texture (`SpriteTextureCrisp`, `SpriteTex::mCrispId`) instead of the 4× Lanczos upscale, `Instance::mSunLift`/`SetLastSunLift` + `uSpriteSunLift`/`SpriteDraw::mLift` + 8-argument `Shade(..., shadowWorld, ...)` lifting the card's shadow query to the model roof (no self-shadow from its own shadow-only model), attached turret sprites no longer hidden in top-down 3D, `AddCraneArt` skipped there (no duplicate crane cards / 3D mast); A/B hidden bil 2560×1440 vs `REG2_3D_TD2D=1`, Vulkan top-down checked.
- 543: Romero's tail (`BODY_SHAPES[0] = "tapered"`, `tail_taper` over the last 24 %, rear bumper/fins follow);
  Medicar's livery from the sprite (`PLAN_ROOF_STYLES`, roof rack geometry removed, roof reads the plan art — the
  red cross, no sawtooth); the 1940s front in `build_threebox` (narrow crowned bonnet core + two front fenders,
  18 cars; `uv_role 3`/`forced_plan_uv`, `BODY.deck_surface_x`, `BODY.bonnet_core_half`, `add_side_markers(skip_front=)`,
  spear starts behind the fender, hood badges as deck plates); Bug/Big Bug fender tops 0.46/0.40 → 0.58/0.50;
  fleet 534 508 → 576 818 tris, overhangs 0, crossings 0, doubles 0, overlaps 211, symmetry 0.22 %, carcheck 83/0.
- 544: smoother font faces — `sty_to_ttf.py` `--corners` 0.42 → 0.9, `--simplify` 0.6 → 1.1 and the same
  `kCornerArt`/`kSimplifyArt` in `port/src/font_face.cpp`; installed faces regenerated; measured in game (brief
  text + DISPLAY page): rounder corners, counters open, 0.75/0.9 and 1.2/1.5 variants compared.
- 545: a new level re-bakes the 3D world — `PortFrame3D::ResetLevel()` from `InitializeGame` (`PortWorld3D::Reset`,
  `sWorldBaked`/`sWorldFailed` cleared, lamp/top-down/near-shadow caches invalidated, `PortModels3DDraw::ResetLevel`
  drops the old level's `STexture`-keyed sprite cache); hidden two-city frontend run: one bake before → bil
  338184/890 then wil 340272/890 after, exit 0.
- 546: global tile relief — `port/3D/tile_relief.{hpp,cpp}`: seam-matched luminance height (every relief tile
  shares its border profile with the matching neighbours, residual 0.0014) -> 72x72 padded normal maps (RGB normal
  + A height) and padded albedos (neighbour texels, 4-texel border); `world_frag_main.glsl` derives the tangent
  frame from derivatives, perturbs only `Shade` and slides the sample for parallax; GL unit 12 + clamped sampler,
  Vulkan binding 11 + push block fields; `REG2_3D_BUMP`/`BUMPSTRENGTH`/`PARALLAX`/`BUMPVIEW`/`DUMPBUMP`; bil:
  626 relief tiles, 889 padded albedos, 5 122 seams; FPS 133 -> 127 -> 123 (GL), Vulkan checked; assets
  `assets/atlases/tile_relief/bil/{normal_sheet,height_sheet}.png` + `index.csv` via
  `tools/atlas/tile_relief_sheet.py`.
- 547: ped detail — the four `ped_*.rgba` tiles rebuilt at 256×256 (plain weave, hair strands, pebbles, skin pores;
  cloth 0.80–1.0), hair uv takes `v = z`; nine hair styles detailed (`hair_cap` comb/rip ridges, `hair_tuft`,
  `hair_lock`, crest of 11 spikes, cap visor, afro lobes, beanie cuff, mop fringe); the hand rebuilt (8-ring palm +
  knuckles + thenar, 15-station fingers, 9-station thumb) with the finger weights graded over four rings each side
  of both joints; ped GLBs 13140 → 17418 tris (hair 2632 → 5178, skin 1956 → 3600).
- 550: assets order — the 27 rebuilt faces ship in `assets/fonts/` (reg2_assets copies `fonts`); tile relief previews
  moved from `assets/atlases/tile_relief/bil` to `assets/relief/bil`; `veg.png` and the runtime sprite-sheet pages
  (`car_body*.png`, `ped_stand*.png`, … 160 MB) removed from the assets folders (no game graphics there), code untouched.
- 549: physical ambient global illumination (Vulkan) — the AO up volume's G channel now carries a baked sky
  visibility (`SkyOpen`/`RayOpen` in `kAoBakeFS`: 8 azimuths × 3 cos² elevation bands, smooth 12-step march
  through the occupancy volume, 4.0–4.6 ms per map) and `Shade` lights with a sky/ground irradiance pair
  (`SceneSkyVisibility`, `skyShare = clamp(skyUp + (skyVis − 0.5)·0.7·wallMix)`, `uModern`-gated) instead of the
  night-only hemisphere; `SunForState` GI constants (sky cool by day / amber at dusk / moonlit at night, warm
  ground bounce) with `mAmbientHemi = 1.0` all day (`REG2_3D_AMBIENTHEMI=0` = flat ambient); hidden hour-12 A/B:
  frame mean 62.0/57.9/49.4 vs 58.8/53.4/43.6, street +10 % cooler, roofed shack +18 %, walls −5…−20 % warmer.
- 552: wet streets, rain splashes, wind and a wet spell that ends, and the top-down view's weather restored:
  `uWet` (pass3d `sWet`, τ 8 s soak / τ 70 s dry; GL uniform + Vulkan row 20 w) darkens the tile art and adds a
  sky-reflecting puddle film in `world_frag_main.glsl`; effect slot 9 (ripple ring) with splashes where the 3D drops
  land and 26 rings in the 2D overlay; `Wind()` bends the drop drift and slant; `WetFatigue()`/`sWetClock` makes
  `PickNext` dry out after 90 s of rain (speed-8 run: storm -> overcast, storm -> rain -> overcast); `TopDown3D()`
  lets `Add3D` draw the top-down 3D view's weather (`DrawTopDown` returns there) and `MakeAtlas` falls back to a
  procedural puff when the style lacks cloud art.
- 553: roof domes (`roof_arc` 0.10, `cabin_crown` 0.14, `roof_plan_taper` 0.07, rail radius h*0.18, `roof_peak`
  returned); split screens re-read from the art (synthetic bands no longer measured, sharp-narrow-stripe rule,
  `SPLIT_SCREENS` +12/19/42/50/69 → 4 windscreen splits + 4 rear, 34 specs regenerated); measured grille is a low
  bead (`GR_MAX_H` 0.016, `GR_MAX_ROW` 0.055); leaner front (`CORE_ARC`/`FENDER_ARC` 4, 5 stations) and
  `WHEEL_SIDES` 12 → fleet 576 818 → 534 046 tris; Transporter is the car carrier its sprite draws (open deck above
  the wheels, side rails, chrome runners, arch, ramp; 0.617 → 0.225 high); overhangs 0, crossings 0, doubles 0,
  overlaps 209, symmetry 0.23 %, slivers 22 453, carcheck 83/0.
- 554: the second district's respawn trees — `tileIsFoliage` now needs 20–50 % opaque coverage and `g - b <= 40`
  (ste roof trim 335–337 at 1.2–9.6 % was taken for canopy; bil neon 404 excluded too), the cut-out/object/foliage
  caches are per bake instead of static `STexture*` maps; `REG2_3D_FOLIAGEDBG=1` lists the accepted tiles; ste
  3133 blocks/482 trees → 2895/364, bil 952/119 and wil 576/72 unchanged.
- 555: every lid gets an underside (the passage-ceiling rule made global) — the underside pass in
  `world3d_bake.cpp` drops its three gates for `openUnder` (the storey below has no lid or gradient ramp): any lid
  above level 1 that is not object art gets the inverted copy of its tile at `z0`, whatever the height or the
  column below (the ste walkway at 202..207 × 147..162 lvl 4/5 has no stored ground under it); diagonal shapes get
  the half-cell triangle `draw_lid` draws for them (`underTri`), partial shapes their rectangle; undersides wil
  3780 → 57 696 triangles (world 271 543 → 325 459), ste 6434 → 47 787 (315 156 → 356 509), bil 8752 → 53 512
  (338 172 → 382 932); audit tool replays the new rule (34 376 / 32 280 / 30 041 quads).
- 556: car and body models dissolve in on load and out when the game drops them — `Instance::mFadeKey` (the game
  `Sprite*`), `mSmoothFade`, `SetLastFadeKey`/`UpdateModelFades` (`models3d_draw.cpp`), ghost instances in the model
  list, `uFade` × `mSmoothFade`, `REG2_3D_MODELFADE` default 0.35 s, `REG2_3D_MODELFADEBG`; player body excluded,
  top-down 3D/swoop reset the tracked fades.
- 557: restored the work t521 and t539 reverted — GAMEPAD LAYOUT page + PAD PICTURE, MOTION BLUR option, one-switch
  WEATHER, swoop defocus + aim-point LOOK AHEAD, widescreen frontend page, GL-skip capture walk, EGL dma-buf
  hand-off, phone booth builder; tree rebuilt and committed (`tools/build3d.sh`, `ui_translations.py check` clean).
- 558: weapon-reach reticle (frontend-fix P1.2) — `WeaponReach` table in `twin_stick.cpp`, on-foot selected weapon from
  `GetCurrPlayerWeapon()`, a 35 % pulse while attack is held; measured pistol 40 px, rocket 61 px, flamethrower
  25 px, firing 54 px; restored build checked in GL (144 fps, weather stages) and Vulkan (72 fps) hidden runs.
- 559: collision walls with tile 0 textured in the bake — `faceCollides` (wall | bullet_wall, not flat), same-block
  → neighbour → map fallback tile (`sameBlockFaceTexture`), `REG2_3D_COLLISIONWALLS=0` A/B switch, partial and
  diagonal wall shapes (vertical sides + slanted quad), counters/log (bil 6 762 / ste 4 505 faces; pick A/B).
- 559: top-down 3D view — sprite cards keep the classic 2D colours (`Shade` `plain`, `uSpritePlain`, Vulkan
  `SpriteFrame` 3.w) and are depth-tested against the world with no depth writes (hides cards under bridge
  decks/walkways/wall faces; Vulkan pipeline 1); Medicar roof lacquered again (`PLAN_ROOF_STYLES` empty, all its
  top faces take the flat `roof` region); model optimisation (item 3) left open with the fleet triangle map.
- 560: Windows build repaired — `hud_sa.cpp` `RecolourPaletteId` cast `u32*` → `DWORD*` (llvm-mingw compile error
  since t532, so no Windows release could be built after it); `build-release.sh windows` clean, release-windows exe
  rebuilt; the "smoothed sprites" were the pre-t540 cards (4× Lanczos `SpriteTexture` instead of `SpriteTextureCrisp`)
  in the 12:16 exe — the font smoothing only shapes glyph textures (`TexData::mFont`), verified in a top-down run.
- 561: bake default = only collision walls with tile 0 (`faceCollides` + `tile 0`); facade gaps, undersides, hole
  boxes, per-cell paving and the fallback floor behind diagnostic opt-ins (`REG2_3D_GAPFILL`, `_UNDERSIDES`,
  `_HOLEDRESS`, `_PAVECELLS`, `_FALLBACKFLOOR`, all default off); bil 24 090 / 6 762 collision walls, ste 23 927 /
  4 505, all-on reproduces turn 559 counts exactly.
- 562: relief intensity — `PortTileRelief::Config::mHeightScale` 0.05 → 0.14 cells (`REG2_3D_BUMPHEIGHT` overrides at load,
  logged as `height %.2f cells`), stored-normal tilt 8.0°/18.0° → 19.6°/42.2° (p90), no 8-bit saturation; the height
  field centred on 0.5 per connected group of matched tiles (union-find over matched seams, mean |h−0.5| 0.154 →
  0.061, normals and seam continuity unchanged); padding 4 → 8 texels (72 → 80 padded, `TileTextureUv` and
  `world_depth.frag.glsl` remapped); defaults `BUMPSTRENGTH` 0.6 → 1.0 and `PARALLAX` 3 → 5 in GL and Vulkan;
  hidden GL bil vs `BUMP=0` at fixed hour: yard 2.15 → 4.16 mean / >12 3.9 → 9.7 %, corridor 1.55 → 2.23, strong
  end (1.8/8) 6.20; Vulkan 5.84 / 2.45, no validation errors; sheets regenerated in `assets/relief/bil` (623
  tiles, 80 px).

- 563: road planes get a slab in `world3d_bake.cpp` — elevated (`level > 1`) `mArrows != 0` lid blocks with no
  captured wall and no full support below get an opaque underside at `zBottom = z1 - depth` (depth =
  `clamp(gap - 0.6, 0.2, 2.0)`) and skirts on open edges, both in a neighbour/fallback wall tile
  (`REG2_3D_ROADSLAB=0` disables; ste 1 645 candidates / 1 556 slabbed / 1 533 undersides / 610 skirts / 4 286
  triangles, bil 1 661 / 1 661 / 1 661 / 430 / 4 182; `pick` under the ste viaduct hits the underside at z 2.60
  tile 556, top-down mesh at z 4.00 unchanged; collision data untouched).

- 564: Cop Car (12) top lacquered (`bake_plan_uv` `style in ("medicar", "police")` → up-facing faces take the flat
  roof region; `BuildCarMaterialMap` roof-band fallback when the sprite has no glass row: `model.mCount == 0 &&
  found.mCount >= 1 && span >= 7` → inner 72 % of the chroma span, `roof 0.508 0.599 0.678 lacquer (band rows
  18..34)`); fleet optimisation: `contour_rows` sorted + Ramer-Douglas-Peucker (`simplify_contour_rows`,
  `CONTOUR_TOL 0.0020`), glass pane column thinning gap 0.004 → 0.020 (`add_canopy_glass_panel`,
  `add_screen_glass_panel`) → fleet 534 046 → 529 622 triangles (−4 424, −0.83 %; Schmidt 13 526 → 11 946,
  Stinger 9 174 → 8 106), `carcheck --all` 0 flagged, `--intersect` 0 crossings, sheet views unchanged; exit
  segfault fixed: `port_ShutdownAudio()` (miles.cpp) closes the SDL device stream before `SDL_Quit` so the audio
  thread stops calling `Miles3D_Render`'s statics (3 runs, exit 0, no cores).
- 566: open list checked against the code — items 11 (ped rig: 49 joints per ped, a `JointPose` branch for every
  name group), 37 (door spans: 68 of 83 specs carry `door_art`, carcheck `door` worst 0.023 < 0.030, 83/0 flagged,
  0 crossings) and 31 closed; Windows release rebuilt from Linux (15 734 272 bytes, 18:47, with turns 561–564
  assets); Vulkan night look measured: `vkpost`/`glpost` night 5.184/255, day 9.354/255, classic lighting
  0.003/255, `BUMPVIEW=1` 0.015/255 — the modern-mode gap is the documented Vulkan-only GI/bounce/shadow grading;
  `[lampshadow] 16 slots active` in the Vulkan night run; the API/selftest `exit(0)` sites in `frame3d.cpp` now go
  through `ExitNow()` (`port_ShutdownAudio()` first) — they skip `main()`, which is why one run still segfaulted on
  `quit`; three Vulkan runs exit 0, no cores.
- 567: the turn-565 note about the bil church's stained-glass windows retracted — it was docs only; `bil.gmp` has
  tile 388 on the faces of (42,101), (42,102), (46,101), (46,102) levels 3-4 with rotation modes 0/1/4/5, but the
  top-down 3D view in a running game draws them as whole round windows (no un-rotated quarter pieces reproduced).
- 569: top-down vehicle cards no longer show the lacquer: `AnalyzeCarSpritePaint` writes `SpriteTex::mPaintSource`
  (the 3D car models + sheet read it through `SpritePaintPixels`), `mSource` stays the original pixels that
  `SpriteTextureCrisp` uploads for the top-down cards.
- 570: top-down sprite cards use the full scene `Shade` + `FogAndFade` again (sun shape/shadow at `uSpriteSunLift`,
  GI/AO, specular, fog) instead of turn 559's plain 2D lighting; `REG2_3D_SPRITEPLAIN=1` restores the plain look for
  an A/B.
- 571: the road slab is a thin deck again — `kSlabThickness = 0.10` (the floor search that let 1 073 no-floor cells
  hang two cells down is gone, the passage keeps 0.9 cell so buses fit); the ceiling takes the road's own lid art and
  mode bits by the turn-555 rule, cut-out lids take one material per deck (ste viaduct: tile 572 ironwork, uniform
  along the span); underside uvs back to `u` along x, `v` along y; skirt v from the ramp rule (`63.5 - h·63`).
- 572: the 1940s pontoon body (narrow hull + bullnose, welded fenders/running boards, vertical grille, fender lamps, no fins) for 0/1/10/14/18/28/29/31/35/39/42/50/51/56/70/74/75/77 and `finned_50s` for 12/32/62/84; `body_mask` fix, `hood_shape`, `extract_paint_layers`, part-map lid zones; `BodyState` owns the generator globals; `raw_half_width_at` in `bake_plan_uv`; `add_welded_grid`; ornament lid following and twin check; 83 models rebuilt: carcheck 0 flagged, overhangs 0, crossings 0, doubles 0, slivers 22 689, fleet 510 606 tris (−19 016); 800–1400-tri budget and the Gemini analyser (V-butt split-screen, L_even/L_odd creases, 2d_livery/`roof_has_art`) left as the next step.
- 573: lighter road wheels — `WHEEL_SIDES = 10` (heavy `HEAVY_WHEEL_SIDES = 12`), three-ring tyre profile, plain dished
  rim fan instead of the five-spoke rim, inner cap only when the well has a liner (`inner_cap=with_liner`); all 83
  models rebuilt: fleet 477 534 triangles (from 510 606, −33 072, −6.5 %), slivers 22 689 (unchanged), 0 crossings,
  0 doubles, 0 overhangs, carcheck 0 flagged, `test_build_car.py` passes. The livery-vs-3D heuristic from the Gemini
  note was probed and reverted (its flat-colour criterion also flags ordinary chrome ornaments on 61 cars); the
  split-screen V-butt rewrite and the 2d_livery/`roof_has_art` map stay open.
- 574: water + particles — rain rings on the water while wet (`uWet` drives a stateless 3×3 grid of expanding,
  fading drop rings in `SceneWater` that tilt the normal and add a bright lip), the planar mirror blur is a
  five-tap premultiplied cross covering the half-res reflection texels; explosion fireball quads follow the game's
  frame sequence (white-hot → orange → deep red/fading, turning with time) and the 37..40 flash opens/thins; checked
  on GL and Vulkan (no validation errors).
- 575: split windscreens on synthetic band rows — `spritescan.SpriteParts._split_post_curve` + `_stripe_runs_on`
  detect the two-pane posts the classifier missed (Dementia Limousine 28, Pickup 41, Truck Cab SX 64, Karma Bus 86);
  three-box split pillar clamp lo 6 → 8 mm; specs 28/41/64/86 regenerated and all 83 models rebuilt: carcheck 83/0
  flagged, 0 overhangs, 0 crossings, 0 doubles, slivers 22 695 (was 22 689), fleet 477 582 triangles (was 477 534).
- 576: leaner car body loft — `TUB_ARC` 8 → 6, `flank_levels` empty, `pontoon_fender` rows from the hull stations only,
  `lamp_dome` sides 8, bumper-guard tube sides 6 (arch stations 6 and cabin arc 6 reverted: crossings); 83 models
  rebuilt: fleet 418 397 triangles (from 477 582, −12.4 %), slivers 17 200 (from 22 695), 0 crossings, 0 doubles,
  0 overhangs, carcheck 0 flagged, `test_build_car.py` passes.
- 577: model budget pass 2 — beetle wings loft with a 4-step section, canopy glass shares thinned to 5 %, the chrome
  spear's ten fixed cuts dropped, `TUB_ARC` 6 → 5 (cabin arc stays 8); 83 models rebuilt: fleet 397 865 triangles
  (from 418 397, −4.9 %), slivers 17 556, 0 crossings, 0 doubles, 0 overhangs, carcheck 0 flagged.
- 578: model builders from the review (renumbered; parallel car budget pass took 577) — ped rig bones scaled by `height_scale`, per-height collar/placket/buttons/webbing, `hair_tuft` normals in game space, 4-bone crotch clamp, `ped_pupil`, shared cranium + 14-side faces/hair caps + jittered afro (shrunk), single-loft limbs, smooth shoe lofts, ped 17 418 → 13 796 tris; `modelsheet` ped variant filter (`--ped-hair/--ped-beard/--ped-face/--ped-outfit`, `--all-ped-variants`); weapons: molotov/grenade/baton/flamethrower/shotgun grips into the palm channel, wider brighter slides (pistol 8.5 mm), capped rings, inset clamp + cap triangulation, launcher rear bore, wpn_6 SUPPORT 4.34 → 1.95 mm, 4724 tris total; props: A-frame roadblock, inset crusher sill, used-only materials; phone 1876 → 1276 tris / 14 → 6 mats; trees card offset + welded fronds, bushes 449/466 → 281/298; traffic lights 276/120 → 180/56 tris.
- 579: SAVE ANYWHERE wall rescue misfire — a ceiling over the character's level (bridge deck, road plane, air block with a lid) counted as "inside a block", so standing 1 s under the `ste` viaduct teleported the player onto its top at z 4.00 (and the Residential spawn into the next cell); `CellStandable` now rejects only a block with walls of its own, `InsideBlock` needs a fractional z inside a solid block; measured no rescue under the viaduct, air rescue unchanged, logic 30.3 steps/s at 30 and ~140 fps.
- 580: rain from a drizzle to a storm and smaller splash rings — `kDrizzle` stage between overcast and light rain
  (edges in `PickNext`), `StageVec` draws each wet stage's mRain per visit (0.09–0.22 drizzle / 0.24–0.44 light /
  0.56–0.84 rain / 0.86–1.00 storm), drops, alpha, wind, splashes and the rain loop's volume follow the intensity
  (`280·rain^0.62` drops, wind ×(0.30 + 1.00·rain), `rain^0.9 × 112` volume), and the splash ring is ~3× smaller in
  both views (3D 0.12–0.21 cells spreading 1.6×; 2D 2.4–6.6 px half size); speed-8 log fog → overcast → drizzle →
  light rain → ... → storm → rain → overcast; stills at drizzle/light/rain/storm.
- 581: collar points take `torso_weights(collar_y)` (was rigid Chest) — peds rebuilt (13 796 tris); rebuilt models
  checked in a hidden game run: 110 models, 447 405 triangles, 0 failed, test ped with hair 4 (afro) and player with
  wpn_8 draw in the 3D view.
- 582: budget pass 3 on the car models — `TUB_ARC` 5 → 4, cabin roof arc 7 → 5 stations and rear screen 5 → 4
  (windscreen stays 7: at 6 the Furore GT's trim crossed the screen), pontoon fender rows thinned to >3 mm,
  `curved_bumper` sides 6; 83 models rebuilt: fleet 370 857 triangles (from 397 865, −6.8 %; −22.3 % since turn
  573), slivers 16 220, 0 crossings, 0 doubles, 0 overhangs, carcheck 0 flagged, `test_build_car.py` passes.
- 583: top-down rain now falls from the camera onto the street — each drop's streak is a flat quad on the street plane
  between the projections of its two ends from the eye (`DrawDropFromAbove` in `weather.cpp`: `G = eye.xy +
  (h/(h − z'))·(P.xy − eye.xy)`, long axis along the projected velocity, width `mWidth·k` capped 0.40 cells, fade
  near the eye, `flat` + no depth) instead of a camera-facing billboard that lay flat in the screen plane; the
  top-down rain volume is the lens's street rectangle around the eye with drops starting under the eye (`RainVolume`,
  `Add3D` now takes `tanHalfFov`/`aspect`); the classic 2D overlay (`DrawTopDownRain`) projects the same way; README
  the turn-580 heading's leftover placeholder filled in.
- 584: windscreen plan and the 1970s nose — `glass_band_params` clamps a `windscreen_band` measured wider at its roof
  end to `max(half_rear, 0.92·half)` at the cowl (17 of 39 screens were inverted trapezoids; the arch of the sprite's
  front edge fooled the Theil-Sen fit); `cabin_top_scale_at` fades the lid's widening to the roof slab's width by
  `roof_front` (no step, no ears on the A pillar tops); `fendered_front` skips `finned_50s` (smooth full-width
  bonnet on 12/32/84); `fin_grille_half` puts a framed trim grille with three chrome ribs on the end plane between
  the lamps of the `finned_50s` nose (12/32/62/84); 83 models rebuilt: fleet 367 563 triangles (from 370 857),
  slivers 16 393, 0 crossings/doubles/overhangs, carcheck 83/0 flagged, `test_build_car.py` passes.
- 585: material/texture pass — trim/rim test fixed in Draw (spec, wheelMat, uMetal), GL_LINEAR mag on the upscaled sprite/sheet, BuildCarSheet paint-only plan pull-back (class G), masked lacquer blur, full-tile edge extrusion without UV change, per-row flanks (wheel/glass rows mapped, 5-tap smooth x2, panel fades to paint), Lanczos anti-ringing and unsharp clamp, specBase from albedo when untextured, model-space damage + uSeed (ModelFrame row 13.w), dent-wave normals, ped look unordered_map, ChromaBucket +/-1 family, face-band skin + MatchesSkin.
- 586: 3D post gets FXAA (first, on the raw picture, from the ANTI-ALIASING option / `REG2_3D_FXAA`) and
  bloom (last, 16 bright-weighted spiral taps from the BLOOM option / `REG2_3D_BLOOM`, reach in 1440-high pixels);
  PostFrame row 14 `mBloomFxaa` (15 rows); GL and Vulkan checked with the TESTFX quads and a night street.
- 587: car sheet polish — `SpriteWithoutOutline` (silhouette ring averaged from interior) before the plan/end upscale, 2D `endCols` rear/front regions sampled across the width and inward from each column's silhouette, removed `sharp` copy, `CarSheetTexture` 0.01 footprint tolerance, procedural car part detail via `uMatKind` (tyre tread, ribbed lenses, trim grain; ModelFrame row 16.w), verified GL + Vulkan.
- 588: car sprite classifier chroma distance in a luma-separated YCbCr-like space (`CarChroma`, scale 0.85) for `cdist`, `refinePaint` and the roof same-paint gate — no more division by `r+g+b` on dark pixels; Cop Car and Schmidt debug logs and stills checked.
- 589: the Cop Car's split windscreen and pontoon fenders clamped to the doors — `vehicle_types.SPLIT_SCREENS` loses
  `12: False` (turn 553's "lightbar" reading was wrong: the bar is at sprite rows 72..95, the measured band 40..44 is
  two panes around a pale pillar `_split_post` already measured at `w 0.063`), spec 012 regenerated, `car_012.glb`
  rebuilt; `build_threebox` `_front_span[1]`/`_rear_span[0]` now stop at the doors (`_door_lo`/`_door_hi`, which were
  computed but unused) — ten pontoon cars had the rear wing up to 139 mm over the rear door; running boards keep the
  arch lips (`_arch_front_end`/`_arch_rear_start`); 83 rebuilt: fleet 366 603 tris, slivers 16 388, 0 crossings,
  0 doubles, 0 overhangs, carcheck 83/0 flagged, `test_build_car.py` passes.
- 590: shotgun grip straightened (handoff item 5): `WRIST6` is a compact grip with a vertical backstrap at HY+30 mm
  (flush with the receiver's rear), a 24.5 mm drop (was 29.5) and 12 mm less reach back; butt plate moved with it;
  front strap still through the trigger guard's bow; wpn_6 428 tris, SUPPORT gap 1.95 mm, other weapons unchanged;
  checked on the weapon sheet, pedpose gun2/walk2 and a hidden game run.
- 591: the Cop Car's rear window measured and split — `spritescan.SpriteParts._measured_windows` gains a dark
  rear-screen fallback (gated on the windscreen having been read by the dark fallback, 0.68·ref run behind the bright
  run, 2-16 % of the length, centre within 0.03 n of the table's rear offset): Cop Car rear 103..107 (table) →
  108..110 (art), roof 45..107, `_rear_split` finds the pillar (rear_post `x 0.0, w 0.095`, `rear_window_split:
  true`), rear band half 0.625; Wellard rear 114..116 → 112..115; specs 001/012 regenerated (parts/sections follow
  the cabin), both models rebuilt (12: 3 892 tris, 1: 3 257 faces); carcheck 83/0 flagged, 0 overhangs, 0 crossings,
  0 doubles, slivers 221/144, `test_build_car.py` passes.
- 592: code audit + Rust rewrite verdict — tracked tree 425 429 lines (Source 167 090, port/3D 45 338 + 3 394 GLSL, port/src 46 768, port/net 39 805, renderer 14 947, compat 11 077, tools 27 591 Python); no Rust rewrite (upstream-matching decompilation in Source, 624 GTA2_PORT hooks, GPU-bound renderer, Python/Blender pipeline); instead: ctest+ASan/fuzz in CI, split giant TUs, warnings for fork code, pure-function unit tests.
- 593: soft particles — effect quads fade over `uSoftFx` cells of the scene depth (`SoftFxViewDepth` = the post pass's linearisation): GL copies `sFbo`'s depth into a depth-only target right before the quads (`CaptureSoftFxDepth`, unit 12), Vulkan samples the previous shot's depth (binding 14, `mPrevDepth` copied after the colour pass, `SpriteFrame` row 4.x); flat and no-depth quads and the mirror pass are excluded; `REG2_3D_SOFTFX=<f>` (0.35 default, 0 off); GL/Vulkan measured: no change at 0.35 when the quads are 0.45 cells clear, peaks at 0.41–0.49 of the unfaded value at 1.0, smoke puffs behind the body gone; cost inside the prof noise (period pinned 6.93–7.01 ms).
- 594: rim/end strips sample one pixel inside the silhouette on wide rows (no dark outline at the flank sill / end band start); BuildCarSheet ends read cleanArt; paint flake micro-detail via uMatKind 5 with fwidth fade; verified GL + Vulkan.
- 595: the guessed rear window ("jeśli nie widać szyby to można zgadywać, że jakaś jest poza train i box") — audited
  every model's tail glass; added a flat rounded pane on the tail cap of the buses (11, 86 — the one-box rear-screen
  path never fired on them: `rw_t0` 0.96 > `rw_t1` 0.92 at `rear_rake` 0.05), a cab-back pane on the Tow Truck (58,
  the pickup-only rear-screen block now covers `tow`) and a cab-back pane on both tractor cabs (63, 64); trains,
  tank/trailers, cargo-box trucks and the APC left as the exceptions; five models rebuilt (+48 tris each), fleet
  366 595 → 366 835, carcheck 83/0 flagged, 0 overhangs, 0 crossings, 0 doubles, slivers +2 each,
  `test_build_car.py` passes.
- 596: `bake_plan_uv()` — every up-facing face outside the roof plate reads the plan (the per-face
  `near_edge`/`near_end` switch to flank/end removed); 83 models rebuilt (78 changed), fleet triangles 366 835
  unchanged, carcheck 83/0 flagged, 0 overhangs, `test_build_car.py` passes.
- 597: puddle reflections — `SceneMirrorReflection` factored out of `SceneWater` (core.glsl) and called by the puddle block (world_frag_main.glsl) with a `uWaterSpecMap` ripple warp; one mirror plane a frame (`uMirrorZ`): the water surface while water is visible (`WaterVisible` = frustum + solid-cell sight rays), else the street plane under the focus; `REG2_3D_PUDDLEREFLECT=0|1`; measured GL signed mean on−off +[2.53,2.56,2.64] (20 % px), Vulkan +[2.55,2.57,2.64], plane paths 1.00/2.00/3.00 taken.
- 598: the cars of turns 584/589/591/595 checked in a hidden game run through the test stand (`REG2_3D_TESTMODEL`,
  live `env REG2_3D_TESTCAR/TESTSKIN/TESTANGLE`, `REG2_3D_TESTDIST` read once at start): Cop Car 12 (split front and
  rear screens, grille ribs, light bar), Bus 11 and Karma Bus 86 tail pane, Tow Truck 58 and both tractor cabs 63/64
  cab-back panes, Wellard 1 rear window; the Schmidt/Morton `inverted_winding` slivers are sub-µm² corner triangles
  with no visible hole; no model changed (fleet 366 835 triangles).
- 599: car micro-detail tiles — `car_paint` / `car_tyre` / `car_trim.rgba` (256², GL_REPEAT, grey delta around
  0.5) from `tools/atlas/detail_textures.py`; bound per material range on unit 11 (uMatKind 5/1/4, swing
  0.22/0.40/0.20, `REG2_3D_NOCARDETAIL`), bumper sheet restored on ranges without a tile; tyre tread uv from
  `build_car.py` (5 tiles round the wheel via `BODY.wheels`); 83 models rebuilt (82 changed, fleet 366 835
  triangles), carcheck 83/0, 0 overhangs, `test_build_car.py` passes; GL bonnet grain +58 % (hp 0.26 → 0.41),
  Vulkan 0.44 vs 0.35 without the tiles.
- 600: pedpose per-finger curl (`FINGER_OPEN` index 1.00 / middle 0.94 / ring 0.84 / little 0.70 of `finger_open`)
  and thumb opposition about z (`THUMB_OPPOSE` 0.30 rad, mirrored on the left hand) in `joint_pose`; new `smoke`
  action; the cigarette tip in `SMOKE_POSE` measured 2.6 mm from the mouth seam (handoff item 4 closed); the C++
  `JointPose` mirror pending (models3d_draw.cpp under the parallel t599 edit).

- 602: flat two-sided walls keep both captured copies — `DedupeCapturedFrom` recognizes opposite winding normals
  (the `block_face::flat` pair: one word's art per side on the same plane) and offsets each 0.004 cell along its
  own normal instead of dropping one by `CaptureReadability`; bil church rose window (42,101..102 lvl 3-4, tile
  388 modes 4/5/1/0) now renders round in 3D like the classic 2D frame; bil 340 258 → 377 461 triangles, ste/wil
  bakes exit 0, build clean.
- 603: the sprite → model change staggered (the turn 513 hard cut still read as a pop): `ViewTransitionSpriteFade()`
  fades the game-sprite card 1 → 0 over swoop 0.22..0.32, a gap 0.32..0.35 with neither drawn (the defocus bell
  re-centred on it, `kSwapBlurCentre` 0.335), then `ViewTransitionModelBlend()` fades the model 0 → 1 over
  0.35..0.45; measured at 146 fps: dive card 9 frames f916..f924, gap 3 (blur peak 0.9998 at f926), model 8 frames
  f928..f935; climb model out f1547..f1554, gap 3, card in f1558..f1565; `veildbg` logs spr/model.
- 605: light shafts — effect slots 10 (beam cone) and 11 (halo) in `MakeEffectPixels`, `EmitLightShafts` (frame3d.cpp, from GatherFrameLights after SetDynamicLights, TPP only) emits a halo per kept light and a cone per beam light, sized/alpha from haze = 0.72 + 26·fog + 0.65·rain, mist = 1 + 28·fog + 0.45·rain; `REG2_3D_LIGHTSHAFT=<f>`, `REG2_3D_LIGHTSHAFTDBG=1`; measured GL 50 halos signed +0.55 (fog +1.44), beam test +[6.05,6.38,6.13], Vulkan same, prof period 6.33–6.73 ms unchanged; noted `port_FrameLights` is empty in 3D (Submit runs only in the skipped MapRenderer) so beams are exercised via REG2_3D_TESTBEAM.
- 606: the turn-600 pedpose finger values mirrored in the engine's `JointPose` (`models3d_draw.cpp`): per-finger
  opening shares 1.00 / 0.94 / 0.84 / 0.70 (`FINGER_OPEN`) before the proximal/distal curl, thumb opposition
  0.30 rad about z (`THUMB_OPPOSE`, mirrored on the left hand) composed with its x opening; hidden test run with
  the worktree build: 110 models, 420 301 triangles, 0 failed, punch/smoke poses render as before.
- 606: relief deeper and smoother — `PortTileRelief::Config::mSmoothPasses` 6 [1 2 1]/4 blurs over the tile height
  field before the normals/parallax depth (smoothing after `finalH`, padding built from the smoothed fields,
  `REG2_3D_BUMPBLUR` at load), `mHeightScale` 0.14 -> 0.70 cells, `REG2_3D_PARALLAX` default 5 -> 6; bil dumps:
  tilt 19.6/42.2 deg -> 29.4/60.7 deg (mean/p90), texel-to-texel tilt step 13.0 -> 8.8 deg mean, sat 0.04 %,
  >75 deg 0.78 %, seam mismatch 0.004; `BUMPBLUR=0 BUMPHEIGHT=0.14` reproduces t562 exactly; hidden GL clear-noon
  vs BUMP=0: corridor 2.53 / yard wall 3.92 mean, Vulkan 3.90, no validation errors; sheets regenerated.
- 607: the Taxi Xpress cabin ends halfway where the sprite's roof runs on — `spritescan.SpriteParts._measured_windows`
  took the roof sign's dark edge (rows 76..77) for the windscreen because the sign splits the roof's bright run;
  a band two rows deep next to the roof now continues the search to the next solid band before it (gated on the
  table's front-window offset ±10 %). Taxi Xpress 51: windscreen 42..46, roof 47..112 (split screen, beacon row
  79.5); GT-A1 19: windscreen 42..47, roof 48..78; Furore GT 83 unchanged (its next band back is the bonnet's
  chrome stripe). Specs 019/051 regenerated, models rebuilt 019 4 634 → 4 744 / 051 4 760 → 4 696 triangles
  (fleet 366 881), carcheck 83/0, 0 overhangs, 0 crossings, 0 doubles, `test_build_car.py` passes, both shot in
  game.
- 608: root cause of the turn-602 wall-texture regression — `CaptureReadability` (turn 220) in
  `DedupeCapturedFrom` kept "the readable" copy of a two-sided flat wall (`block_face::flat`: one word per side,
  own side table and mode bits) and dropped the other, so rotated/mirrored map modes (bil church rose window
  modes 4/5/1/0) were lost on 3 of 4 panels and one face of every flat-wall pair in bil (15 777 pairs) was
  discarded. The heuristic and its footprint box are removed: the dedupe drops only exact copies, keeps both
  opposite-normal faces (each 0.004 cell along its own normal), no uv is re-interpreted; bil 377 461 / ste
  332 993 / wil 287 752 triangles, church round in 3D, build clean.
- 609: the port's lights reach the 3D view — `PortLights::Submit3D` (lights.cpp; `Submit` split into `SubmitLights(withNeon)`) refills the renderer's light list from `GatherFrameLights` when `SkipsWorld2D()` (headlights, brake lights, fires, explosions, muzzle flashes — they were submitted only from the skipped 2D draw), 10 cells around the character, no neon (the 3D view adds it itself); `REG2_3D_SUBMIT3D=0` for an A/B; measured GL: 22–46 submitted, 18–32 beams in the shaft counts, signed mean +[1.75,1.67,1.23], fps 97–106 → 75–88 at a busy night junction (lamp shadows 2.8 → 3.1–3.35 ms); Vulkan +[3.20,2.66,1.81], no validation errors; note gbh_AddLight's gLightScale comes from the game's clock (day_start 0x15 for the test).
- 611: the Furore GT (83) windscreen grown out of its two-row sliver — `spritescan.SpriteParts._measured_windows`
  grows a sub-3-row measured band over the adjacent dark rows (`S < 0.60·ref`) and keeps it when the table's
  front-window offset still places it (±10 %); windscreen 53..54 → 41..55, roof 55..94 → 56..94,
  `windscreen_band` half 0.5 → 0.714 (half_front 0.238 / half_rear 0.704), bow 0 → 5.75 px; the corrected bonnet
  zone now yields the sprite's chrome bonnet stripe (hood ornament 10 rows, z 0.224..0.320); spec 083 regenerated,
  model 83 4 798 → 4 950 triangles (fleet 367 033), carcheck 83/0, 0 overhangs, 0 crossings, 0 doubles,
  `test_build_car.py` passes, shot in game.
- 612: the Panto's roof starts over its windscreen — `spritescan.SpriteParts._find_glass_rows` put the game table's
  windscreen band (26..29) back for a rejected measured screen (21..24) but left the roof starting at 25, so the
  roof covered the screen band and the art's chrome strip at the screen head became a 32 mm roof ornament; the roof
  band is now realigned after the replaced screen (`roof [25,93] → [30,93]`, `sections` roof 30..93). Spec 016
  regenerated (only car changed of 83), model 16 4 318 → 4 370 triangles, height 0.382 → 0.350 m, glass pane over
  rows 27..30; carcheck 83/0, 0 overhangs, 0 crossings, 0 doubles, slivers 178 → 172, `test_build_car.py` passes,
  shot in game.
- 612: the walls the map paints but gives no collision bit are rebuilt in 3D (`REG2_3D_DECOWALLS`, bil 4 465 at the
  gate, captured 377 461 → 381 381, ste 1 441, 332 993 → 333 747) and the bake's added faces get batches of their
  own that the top-down 3D frame leaves out (bil 1 229 of 10 235; `REG2_3D_TOPDOWNBAKE=1` A/B).
- 613: the taxis' roof signs — `spritescan.SpriteParts.roof_sign()` measures the dark sign box inside the roof band
  (row share along the roof, length, half width); spec field `roof_sign` (taxi style only, all 83 specs regenerated),
  `add_roof_extras` builds the lit sign as a crown-following `add_deck_plate` at that box (`roof_at(z, x)` = the
  cabin's own wall from `build_threebox`). Taxi 56: share 0.336, len 0.1875, half 0.456 → 4 670 → 4 730 triangles;
  Taxi Xpress 51: share 0.362, len 0.1875, half 0.431 → 4 696 → 4 772; fleet 367 221, carcheck 83/0, 0 overhangs,
  0 crossings, 0 doubles, slivers unchanged, `test_build_car.py` passes, both shot in game.
- 614: ornaments that only touch a measured lamp band keep their rows — `add_surface_details` (build_car.py) cuts a
  hood/boot ornament that overlaps a measured lamp box to the rows outside the band's z-span (widest run, ≥2 rows,
  ≥ half the blob's length) instead of dropping it; 4 badges restored: B-Type 50 bonnet chrome strip (10 rows),
  GT-A1 19 boot badge, Big Bug 38 bonnet centre badge, Box Car 6 tail deck plate; models 050 4 500 → 4 588,
  019 4 744 → 4 780, 038 7 750 → 7 770, 006 2 524 → 2 544 (79 others unchanged; fleet 367 385), carcheck 83/0,
  0 overhangs, fleet 0 crossings, 0 doubles, slivers unchanged, `test_build_car.py` passes, 50/19 shot in game.
- 615: open item 39 closed — the ramp duplicate was the game's 2D view box (~12 × 7 cells) still deciding where traffic
  spawns/despawns in the 3D view: `PortFrame3D::ViewBoundsExtra` widens `Camera::mViewBounds` by 12 cells in the
  behind-the-back view (`Camera::UpdateBoundaries`, `REG2_3D_VIEWBOX`), ghost keys per 25 s 946/1194 → 131/273, box
  12 × 6.8 → 36 × 20.8, models 30–38 → 47–49, fps unchanged; plus `REG2_3D_TESTNEWCAR`, `REG2_3D_DUPDBG`,
  `REG2_3D_VIEWDBG`.
- 613: the ceiling under an elevated road deck is the bridge's structure, not its carriageway (bil's bridge 506
  plain stone instead of lane stripes, ste's viaduct 572 kept; structure lids / deck walls / beside walls compete
  by strongest tile, wall winners plainest-first; `REG2_3D_SLABDBG=1`).
- 616: the 1940s pontoon fenders close onto the body — `pontoon_fender` (build_car.py) welds the shell's inner edge
  to the hull flank (+0.0012 instead of +0.0085), closes both ends with a painted section face and adds an
  underside strip (lip → hull at the lip's own height) in runs that stop at the arch's lips, so the dark wedge
  behind the front wing is gone; 18 pontoon cars rebuilt (+48..68 triangles each, fleet 367 385 → 368 405),
  carcheck 83/0, 0 overhangs, 0 crossings, 0 doubles, slivers unchanged, `test_build_car.py` passes, B-Type 50
  shot in a hidden game run.
- 617: `tools/audit/audit_map_cells.py` — a cell-by-cell audit joining `REG2_3D_FACEDUMP` (the bake's verdict per
  face), `REG2_3D_BLOCKDUMP` and `REG2_3D_TRIDUMP`; it found the last uncovered class (deco faces whose tile is
  cut-out object art, bil 6 142 / ste 4 516) and the deco rebuild now builds those too (`REG2_3D_DECOOBJECTS`,
  bil 18 717 / ste 11 977 objects; audit after: 0 faces expected and not covered).
- 618: the 1940s pontoon bonnet as an isosceles trapezoid from the sprite's catwalk (`spritescan.hood_catwalk` now
  returns `row_front`/`row_cowl`; 82 specs gained the two keys) and the front wing running to the scuttle
  (`build_car.py`: `hull_scale` line through the measured catwalk + scuttle flare with its own `tub_zs` stations,
  `_front_end = min(door_lo − gap, max(arch_front_end, cowl))`); 15 of 18 pontoon cars changed, fleet
  368 405 → 369 837 triangles, carcheck 83/0, 0 overhangs, 0 crossings, 0 doubles, slivers +17,
  `test_build_car.py` passes, B-Type 50 shot in a hidden game run.
- 619: open item 38 started — the shared particle layer `PortParticles` (`port/src/particles.{hpp,cpp}`): one world-space
  `Quad` per particle, `Emit` → `AddEffect` in the 3D views and per-layer projected quads of the same texture through
  `port_DrawParticles` in the classic top-down view (`EffectPixels` export, `kNumParticleTextures` 6 → 18,
  `REG2_3D_PARTICLES`/`REG2_3D_TESTPART`/`REG2_3D_PARTDBG`); first effect migrated: `PortShotFlash`.
- 620: the tractor's door handles on the cab door — `build_tractor` (build_car.py) used
  `door_flank = max(cab_flank, half_width_at(z) * TUB_NARROW)`, the plan outline, which hung the handle 34.6 mm (063)
  / 32.8 mm (064) off the cab (the cab is 0.42-0.45 of the width; the mirror had the same fault, turn 507). Now
  `cab_flank`, handle at 4 mm proud of the wall; 21 other cars probed 0.1-7.9 mm, unchanged. Models 063/064 rebuilt
  (triangles 5 281 / 5 013, fleet 369 837, slivers unchanged), carcheck 83/0, 0 overhangs, 0 crossings, 0 doubles,
  `test_build_car.py` passes. Also checked: the 12 pontoon sprites without a catwalk groove draw none (no trapezoid).
- 621: the 1940s pontoon waist — `measured_half_at(z)` (the station widths before `straight_side` flattened the
  middle) caps the wing's outer wall (`· 0.985`, the wing ends where the outline meets the hull's flank) and the
  running board (`· 0.965`), so the sides at the doors are no longer up to 4.7 cm wider than the sprite; 18 pontoon
  models rebuilt, plan IoU mean +0.0257 (Wellard 0.920 -> 0.968, B-Type 0.915 -> 0.962, Z-Type 0.911 -> 0.956),
  fleet 369 837 -> 369 657 triangles, slivers 3 363 -> 3 362, carcheck 83/0, 0 overhangs, 0 crossings, 0 doubles,
  `test_build_car.py` passes, B-Type and Wellard shot in a hidden game run.
- 622: the pontoon wing ends taper into the hull — `pontoon_fender` keeps the run of valid rows containing the axle
  and adds a bisected boundary row at each end (turn 621's longest-run cut dropped the Benson's whole tail after one
  row 2.4 mm inside the hull); fit test 12 mm (6 mm gave +11 slivers). Benson plan 0.9734 -> 0.9786, Wreck 3 -116
  tris, fleet 369 657 -> 369 601, slivers 3 362 -> 3 360, carcheck 83/0, 0 overhangs, 0 crossings, 0 doubles,
  `test_build_car.py` passes, Benson shot in a hidden game run.
- 623: the truck cabs' plan from the sprite's own full-width rectangle — `build_tractor` runs the front fender rail
  to the nose and the rear one behind the cab, both at 0.4275 of the width (outer 0.985 of the outline), the chassis
  deck from the cab's back to the tail at 0.70 of the width, and the fuel tank 12 mm proud instead of 30. Plan IoU
  063 0.8735 -> 0.9676, 064 0.8782 -> 0.9517 (the fleet's two worst); triangles unchanged (369 601), slivers 063
  732 -> 716, carcheck 83/0, 0 overhangs, 0 crossings, 0 doubles, `test_build_car.py` passes, Truck Cab shot in a
  hidden game run.
- 624: no relief on the carriageway — `PortTileRelief::TileInput::mRoad` + `Config::mRoadRelief` (default false): a road
  tile stays in the seam/height graph (pavement padding, border profile) but outputs the padded albedo only, the flat
  normal standing in; road set = the arrow-lid list (`IsRoadTexture`, now exported) plus the tile set's
  `road_junction_special` spec (`AddRoadJunctionTexture`/`RoadJunctionTextureCount`, bil 4 tiles); `REG2_3D_BUMPROAD=1`
  restores it; bil 69 road tiles flat / 623 -> 554 relief tiles, 890 padded albedos; hidden GL + Vulkan clear-noon
  before/after at a fixed `cam` view: zebra crossing / lane lines / STOP flat, pavement relief and kerb unchanged;
  sheets regenerated in `assets/relief/bil` (554 tiles).
- 625: the camera under a bridge deck — `CameraBlocked` gave any lid block the whole cell as a solid cube, so a
  bridge deck (a lid with no wall on any side) swallowed the chase eye (distance 2,14 -> 0,020, the car gone); now
  such a plane blocks only its 0,10-cell slab (`kLidSlabThickness`). `CeilingHeadroom` (free height over the road to
  the lowest lid) and the vehicle bonnet view: under a low deck (headroom < 1,25) or a boom squeezed below 0,90 in
  a vehicle the eye slides forward over the car (0,08 s / 0,18 s) to 0,28 ahead of its centre, just above
  `BonnetTopHeight(model)` (measured from the model's triangles), and looks ahead with the player's pitch
  (`REG2_3D_NOBONNET`/`REG2_3D_BONNET`, `[camdbg] bonnet/headroom`); bil bridge measured: distance 2,17-2,22 all the
  way under, bonnet 0 -> 0,96 -> 0; on foot under the bridge 0,78 (was 0,02).
- 626: open item 38 step 2 — the game's own particle sprites (explosion fireball / flash, water cannon jet and
  splash, muzzle flash, cigarette smoke) one description for both views: `ParticleQuadForSprite` /
  `CigaretteQuadForSprite` lifted out of `HideSprite` into `PortParticles::Emit`, used by the 3D branch and by the
  classic top-down branch (quad queued per layer; hidden sprite; `REG2_3D_PARTICLES=0` keeps the sprite art);
  `REG2_3D_PARTDBG=1` prints the 3D count too (wreck test 21..69 quads a frame; classic 2D layer 2 26 quads).
- **627**: the bridge sides closed — a road plane with its own side walls (parapets, kerbs) is a slab cell too
  (`roadSlabExtra` + `slabWork`), a cut-out lid over an air block (the truss grating ramps) gets an opaque underside
  at its own bottom (`REG2_3D_GRATEDECKS`); `artSpread` at block scale, road tiles no longer vote for a soffit;
  bil `road slabs: 2459 (798 walled)`, `grate decks: 2625`.
- 628: the flat flank covers the cabin only — `straight_side(widths, lo, hi)` takes the span it flattens and gets it
  from the art (`measured_cabin_z()` reads the measured glass rows, `cabin_stations()` the station indices, clipped to
  the old 14 %..86 % window; a half ease on the station outside it). The rest of the body keeps the sprite's own
  width, so a car whose rear half is narrower than its front keeps that plan. Fleet plan IoU mean 0.9596 -> 0.9621
  (60 of 83 cars changed; Tow Truck 0.9213 -> 0.9545, GT-A1 0.9336 -> 0.9510, Taxi Xpress 0.9595 -> 0.9757, B-Type
  0.9615 -> 0.9774, Furore GT 0.9229 -> 0.9371; worst regression Train Cab 0.9694 -> 0.9643), triangles 369 601 ->
  376 979 (`simplify_profile` keeps the stations the new outline needs), slivers 16 527 -> 16 801, `carcheck --all`
  83 cars / 1 flagged (Fire Truck 017 `plan 0.8998` against the 0.90 floor, 0.9012 before — the station-median
  metric under-reads a rounded nose), 0 overhangs, 0 crossings, 0 duplicate triangle sets, `test_build_car.py`
  passes, Tow Truck shot in a hidden game run.
- 629: the trains' coupling gap — `straight_side(widths, lo, hi, coupling=half_widths)` keeps a station inside the
  flat span that is <= 0.85 of the span's widest with both neighbours >= 0.90 of it (the gap between the two coupled
  wagons the train sprites draw; read off the raw stations, the 3-point average fills it), wired for kind == "train"
  only. Box Car 006 plan IoU 0.9086 -> 0.9147, 2 980 -> 3 198 triangles, fleet 377 197, mean 0.96206 -> 0.96213,
  slivers 16 801 -> 16 810, `carcheck --all` 83/1 (017 `plan 0.8998`, known from 628), 0 overhangs, 0 crossings,
  0 duplicate triangle sets, `test_build_car.py` passes, Box Car shot in a hidden game run.
- 630: the Fire Truck's cab is the widest part of its outline — `build_cabbox` scales the cab by `cab_widen = 1.02 /
  0.98` and the cargo by 0.97 instead of 1.02 for `style == "fire"` (art: body 80 px, cab 84; the model was 84 the
  whole length). `modelsheet.plan_iou` now compares pixels instead of packed mode-"1" bytes (the old score could not
  see a move of up to two art pixels; plan IoU numbers up to turn 629 are ~+0.004 on the byte basis: fleet mean
  0.9621 per byte = 0.9577 per pixel). Fire Truck 017 plan IoU 0.9031 -> 0.9270, 3 898 -> 3 970 triangles, fleet
  377 269, slivers 017 234 -> 247, `carcheck --all` 83/0 flagged (was 1), 0 overhangs, 0 crossings, 0 duplicate
  triangle sets, `test_build_car.py` passes, Fire Truck shot in a hidden game run.
- **628**: the standalone 3D map editor (`tools/editor3d/`): `mapeditor3d.py` serves a WebGL2 view of `<map>.gmp`
  with a free-fly camera, a 1023-tile palette, DDA face picking and tile painting; edits go to
  `edits3d_<map>.csv` (`x,y,level,side,tile,word`), never into the map; `REG2_3D_TILEATLAS` dumps the tile atlas
  once (bil 993 tiles, 137 736 blocks, 150 390 faces in the view).
- 631: open item 38 step 3 — `fire_smoke` on the shared layer: `BuildPuffs`/`BuildEmbers` emit `PortParticles` quads
  (smoke 0, flame 1, spark 2; the 3D branch's sizes/colours), the game-frame 2D atlas and per-layer arrays removed
  (−297 / +67); classic 2D + top-down 3D camera + TPP all draw the same soft smoke/flame quads.
- 632: open item 38 step 4 — `gun_fx` on the shared layer: puffs and casings emit `PortParticles` quads (smoke 0,
  casing 5; the air casing at ground + mZ, flat when stopped), the pre-rendered casing atlas / 2D path / LayerOf
  removed (−202 / +63); classic 2D, top-down 3D camera and TPP draw the same casings and smoke.
- 633: top-down sprite cards follow the original `Sprite::Draw` logic — car cards use the game's damage / door-delta
  mask texture (`CarCardTextures`, `DerivedSprite` snapshots) plus the unlit night-lights overlay (`uSpriteUnlit`),
  and are depth-tested at `Sprite::ComputeZLayer() + 1` (`Instance::mDepthZ` / `uSpriteDepthZ`) so a ramp cannot clip
  them.
- 634: open item 38 step 5 — `blastextras` on the shared layer: scorch (6), shards and hot debris (7), embers (2) and
  the blast cloud (0) emit `PortParticles` quads; the module's three procedural atlases, its screen-space quad path
  and `sIn3D` removed (−405 / +97); classic 2D, top-down 3D camera and TPP draw the same explosion extras.
- 635: the Beetle mudguards run to the sprite's wide band — `outline_extent()` in `build_beetle` reads the measured
  outline (`raw_half_width_at`) for the four wing extents (cabin side still capped by the doors), `fender_bump()` with
  `FENDER_BUMP_POWER` 0.35 -> 0.15 keeps the wing at the outline's width, the headlight tube rides the smooth
  `fender_mesh_top` curve (the interpolated polyline kinked it: 10 inverted-winding triangles per beetle) and is
  clamped inside the wing, the tail lamp plaque stays at the axle's shoulder. Big Bug 038 plan IoU 0.9255 -> 0.9513
  (7 770 -> 8 430 tris), Bug 008 0.9680 -> 0.9723, fleet mean 0.9580 -> 0.9583, 378 053 tris, slivers 008 175 -> 181 /
  038 196 -> 198, `carcheck --all` 83/0, 0 overhangs, 0 crossings, 0 doubles, `test_build_car.py` passes, Big Bug shot
  in a hidden game run.
- 636: the Tank's track beams are two pods with the hull's waist between them — `build_tank` lays the rails, the road
  wheels and the side-skirt blocks over the runs of raw stations standing at >= 0.99 of the widest one, and the hull
  stations read the measured outline (`smoothed_measured`) instead of the flattened flank. Tank 054 plan IoU
  0.9396 -> 0.9607, 4 222 -> 4 794 triangles, fleet mean 0.9583 -> 0.9586, 378 625 triangles, slivers 054 80 -> 68,
  `carcheck --all` 83/0, 0 overhangs, 0 crossings, 0 doubles, `test_build_car.py` passes, Tank shot in a hidden game
  run.
- 637: open item 38 step 6 — `weather`'s rain on the shared layer: streaks (8) and splash rings (9) emit
  `PortParticles` quads, `AdvanceRainFromTopDown` drives the 3D `AdvanceRain` from the classic view's camera (the
  hash-placed 2D rain and the atlas ripple cell removed, −226 / +57), the TPP streak width grows with the distance,
  `ScreenCorners` projects width and height separately, `Flush2D()` draws what is queued after the layer calls, and
  the 2D additive draw premultiplies the texture's alpha (a second upload per slot) and the tint's alpha; classic
  2D, top-down 3D camera and TPP draw the same rain.

638. `world3d_bake.cpp` przestaje dodawać cokolwiek od siebie (4273 → 1101 linii: bez ścian kolizji, deco, spodów,
     płyt jezdni, kratek, łatania dziur i płytek) i maluje tylko to, co ktoś namaluje w edytorze: `edits3d_<map>.csv`
     (boki 0–3, wieko 4, spód wieka 5, ukośna ściana 6; `REG2_3D_EDITS`, `REG2_3D_NOBAKE=1` chowa bake w widoku 3D);
     `tools/editor3d` to samodzielna aplikacja PySide6/QtOpenGL (bez serwera i strony): wolna kamera, kroplomierz,
     wielokrotne zaznaczanie, obrót/lustro/kopiowanie, kafel z sufitu i „inteligentnie", spód wieka i ściana ukosna,
     punkty startu, paleta, model viewer GLB; atlas kafli cache'owany per styl, mapa z `.gmp` przez `gmpfile.py`.
- 639: every glass triangle faces out — `add_glass_panel` emits each grid cell as two triangles wound by its own hint
  (a warped quad's second triangle came out inside out after the exporter triangulation), `add_canopy_glass_panel`
  thins its interior rows with `thin_z_rows` (a share 0.01 mm from a dome station), and `build_beetle`'s
  `fender_half` 0.052 -> 0.049 clears the Bug's wing from the dome's trim band (4 crossings from t635, missed
  because `--only 008` matches no file — it wants basenames). Fleet inverted winding 20 -> 0, crossings 0, carcheck
  83/0, 0 overhangs, 0 doubles, 378 360 triangles (-265), slivers 16 819 -> 16 594, plan IoU mean 0.9586 unchanged,
  `test_build_car.py` passes, Schmidt shot in a hidden game run.

640. Edytor pracuje tylko tam, gdzie kamera top-down nic nie widzi: `topdown_sees` (reguła z `MapRenderer.cpp`:
     kafel 0, spód wieka, wszystko pod wiekiem wyższego poziomu), lista „Braki" (bil 7 466 ścian, 13 268 spodów,
     65 ukosów) z chodzeniem po niej (`N`), uzupełnianiem jednym Ctrl+Z i widokami `H` (tylko niewidoczne)
     i `G` (tylko braki); panel pokazuje, czy zaznaczoną ścianę widać w top-down.

641. Edytor dostaje codzienne narzędzia: kubełek (`B`: rząd ścian albo cała połać wieka/spodu), pasek ostatnich
     kafli, zielone znaczniki braków w widoku (`M`), filtr rodzaju braków, klawisze na każdy krok (`Z` inteligentnie,
     `C` z sufitu, `Shift+Enter` zastosuj i następny), lepsze podpowiedzi (połać z sąsiednich wiek, ściana z tej samej
     fasady, ostatnia deska: najczęstsze wieko mapy) i panel w przewijanym oknie.

642. Samochody osobowe wyższe o 9 % (`PASSENGER_CAR_HEIGHT_SCALE = 1.09` w `passenger_car_height`, clamp wywołań
     0,38 → 0,42): sports +0,025..0,027, sedan +0,029..0,035, compact +0,028..0,031, limo +0,028, beetle/wreck +0,030,
     a vany, tiry, autobusy, traktory, naczepy, czołgi, pociągi, pickupy, holownik i APC bez zmian (dh 0,0000).
     Dwie nowe kolizje naprawione: chromowana listwa przerywa się na każdym złączu drzwi (`side_door_seams` +
     `flank_strip(gaps=)`, Beamer 005) i marker boczny omija kołnierz nadkola (`arch_lip_width` w
     `add_side_markers`, Miara 037). 378 213 trójkątów (−147), 0 kolizji, 0 odwróconych, carcheck 83/0, plan IoU 0,9585.
- 643: open item 38 step 7 — `weather`'s fog wisps on the shared layer: one `PortParticles` quad (smoke texture 0)
  per wisp in every view, the classic 2D cloud atlas (`MakeAtlas`, `kFrames`, `sAtlas`, `sAspect`, `Wisp::mPic`) and
  its veil cell removed, the veil and the lightning flash untextured (`port_DrawMinimap(-1, …)`) −268 / +65; the
  classic frame keeps its `× 0.80` wisp size and its two height passes; classic 2D, top-down 3D camera and TPP show
  the same fog.

644. Train FB (061) to płaski wagon, nie box car: `build_onebox` przy `flatbed` stawia kadłub jako pokład (wysokość
     clampsowana do 0,28, od `base + wheel_radius*1.52`, bez nadkoli i bez pasów szyby), plan pokładu z mierzonych
     stacji na końcach i wyprostowanej burty w środku (bez `rear_taper`), do tego listwy boczne, dwie belki i cztery
     chromowane zderzaki na platformach końcowych, światła i sprzęgi w czołowej ściance pokładu; bez `add_floor_pan`,
     `add_simple_bumpers` i `add_measured_details`. Plan IoU 061: 0,9004 → 0,9160, trójkąty 3300 → 1304, wysokość
     0,668 → 0,345; flota 376 217 trójkątów, średnie plan IoU 0,9587, wszystkie audyty czyste.
642. Okno edytora: obrót kamery myszą wrócił (`mouseMoveEvent` miał zdublowaną linię, która rzucała `TypeError`
     na każdym ruchu), a różowa szachownica to znacznik ścian z kaflem 0 (bez tekstury w mapie, 7 466 ścian bil) —
     `T` / Widok → „Szachownica na ścianach bez kafla” włącza ją i wyłącza (bez niej te ściany są przezroczyste,
     jak w wersji web); komunikat wczytania mapy to tłumaczy.

645. Pociągi trzymają własny, mierzony obrys burty (`straight_side` przy `coupling`: bez spłaszczania do najszerszej
     stacji, tylko zaostrzenie szczeliny sprzęgu z surowych stacji) — drabinki i pasy desek są w sprincie na 84 px,
     a wagony na 76–80 px, więc spłaszczanie stawiało cały box car na szerokości drabinki. Plan IoU: Box Car 0,9090
     → 0,9261, Train 0,9333 → 0,9338, Train Cab 0,9612 → 0,9616, Train FB 0,9160 → 0,9211; flota 377 713 trójkątów,
     średnie plan IoU 0,9590, wszystkie audyty czyste.
- 646: the oil slick (`objects::animating_oil_8` / `objects::oil_9`) and mines (`objects::mine_10`) go through the
  3D ground-decal path (`IsGroundDecal` → `AddFlatSprite`): they lay flat on the road instead of standing up as
  camera-facing billboards in the behind-the-back view; top-down views unchanged.
647. Edytor: atlas kafli składany wprost z `.sty` (TILE + PALX + PPAL, jak w kunerd/arrie; zrzut grą tylko w
     zastępstwie), trójstronne diagonale (kafel 1023 w wieka) rysowane kaflem ściany bocznej jak w
     `MapRenderer::Draw3SidedDiagonal*`, szachownica na kaflu 0 domyślnie wyłączona (`T` włącza), odsiew po frustum
     na chunkach + `AA_UseDesktopOpenGL` + vsync + linia `[editor3d] GL:` w logu, a plik edycji ma pełny opis do
     analizy: `x,y,level,side,tile,word,kind,mapword,mode,flags,src,stamp` (pierwsze 6 kolumn czyta bake gry).

648. Wraki trzymają skorupę z artu (`straight_side` z `outline=` dla `style == "wreck"`, jak pociągi od t645): mierzona
     burta nie jest spłaszczana do najszerszej stacji, więc zwężenie spalonego środka zostaje (Wreck 9: 92 px na
     końcach, 80 na wierszach 84..117). Plan IoU: 081 0,9167 → 0,9341, 078 0,9226 → 0,9392, 073 0,9544 → 0,9623,
     075 0,9516 → 0,9570, 080 0,9598 → 0,9647, 079 0,9394 → 0,9448, 074 0,9481 → 0,9497 (trzy płytsze wraki
     −0,0004..−0,0006); flota 380 369 trójkątów, średnie plan IoU 0,9597, audyty czyste.

649. Modele drzew wracają do bake'u po t638: `world3d_bake.cpp` znowu rozpoznaje kafle liści (`tileIsFoliage`,
     `REG2_3D_FOLIAGEDBG`), pomija bloki drzew w siatce świata i sadzi modele `tree_0` na stopkach 2×2
     (`SetMapTrees`) — `bil`: 952 bloki → 119 drzew, 352 513 → 349 181 trójkątów.

650. Wóz strażacki (017): skrzynia ładunkowa czyta mierzone stacje (`measured_half_at`) zamiast spłaszczonej burty,
     bez mnożnika 0,97 — sprite rysuje drabinę na 76 z 84 px, a wsporniki na 68, więc spłaszczenie dawało całą
     skrzynię na szerokości kabiny. Plan IoU 0,9270 → 0,9516, trójkąty 3 970 → 4 066; flota 380 465 trójkątów,
     średnie plan IoU 0,9600, audyty czyste.
648. Geometria edytora przeportowana z `MapRenderer.cpp`: wieka diagonali jako pół komórki z właściwymi
     tabelami flag, ukośne trójkąty czworostronnych diagonali, ściany skosów (trapezy) i ściany bloków częściowych.

651. GitHub: 36 otwartych issues i 55 otwartych PR-ów upstreamu zebrane, każdy PR przetestowany scaleniem
     (`git merge-tree`) — plan naprawczy w `docs-3d/PLAN-NAPRAWCZY.md`: 26 czystych PR-ów serii #232–#262 do
     scalenia w kolejności numerów, 4 konflikty z forkiem (#242 `city_map.cpp`, #251 cząsteczki, #261
     `menu.cpp`/`saves.cpp`, #255/#256 `PedGroup.cpp` vs #234), błędy bez PR (#200, #178, #171, #172, #140, #168,
     #228 w warstwie 3D) i triage 24 pozostałych PR-ów. Kodu nie zmieniano.

651. Wbudowane cienie z klasycznego renderera wyłączone przy MODERN LIGHTING: `SceneFaceShade(code, normal)` zwraca 1.0
     dla nie-pionowych ścian (wieka, skosy, spody) — `uModern > 0.5`, a `RenderVerts` w `gbh_api.cpp` daje shade 255
     dla kafli mapy o nie-pionowej normalnej (widok top-down 2D) — więc pochyłe drogi nie są ciemniejsze od płaskich,
     a kafle pomalowane pod łącznikami nie czytają się jako ich cień; ściany i tryb classic bez zmian.
651. Edytor czyta siatkę wprost z gry: `REG2_3D_TRIDUMP` → `load_tridump` → te same chunki co `build_mesh`
     (`<data>/mesh3d_<mapa>.csv` albo `--mesh`); zero reguł kształtów, kształty z Pythona zostają tylko jako
     zastępstwo, gdy dumpu nie ma.

652. Faza A planu naprawczego: 30 PR-ów upstreamu zmergowanych (seria #232–#241, #243–#250, #252–#254, #257–#260,
     #262 czysto; #261, #242, #255, #256 po rozwiązaniu — `menu.cpp`/`saves.cpp` i `city_map.cpp` zachowują nasze
     dodatki, `PedGroup.cpp` zmergował się sam po #234). `upstream_report.py` zwija zmergowane gałęzie PR
     (`refs/remotes/upstream/pr/N`) do syntetycznej bazy (`merged_pr_heads()`), żeby `--check` został zielony.
     #251 (5 plików cząsteczek, item 38) zostaje otwarty — pliki prac innej sesji. Build 278 celów, ctest 8/8,
     ukryty start API 4603 ok, menu rosyjskie rysuje `КАРТА`/`НАСТРОЙКИ`/`ИГРА` i 18 nazw dzielnic.

653. Czołg (054): końce to dwa paki gąsienic z pokładem cofniętym o 10 wierszy artu, nie płaska kapa — kadłub kończy
     się na cięciach art_z(10)=+0,555 i art_z(150)=−0,539, a każdy pak dostaje „prong" (na krok: box TRIM do szerokości
     stępy pod track_top + box PAINT do krawędzi paka), zderzak tylko na czołach paków zamiast belki na całą
     szerokość, usunięte zakopane haki holownicze i oś wydechów kończona na ostatnim pierścieniu kadłuba. Plan IoU
     054: 0,9607 → 0,9835, trójkąty 4 794 → 4 722; flota 380 393 trójkątów, średnie plan IoU 0,9603, audyty czyste.
654. Vulkan: dzień bez przejaśnienia (GI w dzień 1,50/1,58/1,72 → 1,26/1,33/1,44 nieba i 0,85/0,77/0,62 odbicia —
     średnia klatki w południe 73,1/79,1/72,8 przy 72,4/76,1/69,1 w OpenGL), stożki świateł samochodów wzdłuż drogi
     (kąt quada efektu był w TPP ignorowany — `models_sprite.vert.glsl` kręci billboardem gdy `uSpriteSoft > 0.5`,
     więc deszcz, ogień i odłamki też mają swój kąt), halo lamp schowane domyślnie (`REG2_3D_LIGHTHALO=1` wraca),
     stożek wielkości świateł (0,75 × 0,30 zakresu zamiast 2,6 × 0,85). Wydajność: trzy zaczepione od godzin ukryte
     instancje testowe obciążały GPU w 100 % — po ich zamknięciu Vulkan 9,1–9,5 ms/klatkę przy 6,9 ms w OpenGL;
     `eglCreateImageKHR` dostaje `EGL_NO_CONTEXT` (błąd 0x300c → 0x3009, import dma-buf nadal odmawiany).

655. GitHub requesty we własnym kodzie: #214 zoom kamery w grze klawiszami `+`/`-` (`ZoomKeys` w
     `port/src/frame_loop.cpp`, z `AfterStep`: `kZoom` ±1 w widoku top-down, `kCamDistance` ±10 % w widoku 3D,
     powtarzanie co 0,3 s); #172 przywrócenie domyślnego IP serwera (`port/net/menu.cpp`: pusty adres = publiczny
     `37.120.165.27`, Enter na pustym polu i Join go przywracają, podpowiedź w linii statusu). Build OK, test w
     ukrytym biegu: `camera_zoom` 0 → 2, `port_cam_distance` 100 → 120.
655: the Transporter's chrome arch and hitch frame move to the nose (row map flipped to the renderer's order); straight_side flank-rule checks in test_build_car.py
652. Braki obejmują też wieka z kaflem 0 (bil: 5 272) i da się je kliknąć (`ray_pick` przyjmuje wieko bez kafla
     nie-powietrznego bloku); cała mapa `bil` uzupełniona jednym `apply_gaps`: 26 071 braków → 0, gra maluje
     25 964 z 26 072 ścian (108 pominiętych), trójkąty 349 181 → 401 107.
657: pierced_slab — the Transporter's deck is cut open where the sprite's slots, the hitch frame's V and the nose gap are (plan IoU 0.9316 -> 0.9468, 0.9700 origin-aligned); chassis as two rails ending at the hitch frame, rail on the rim band, leg at row 218 up to the deck

656. Requesty z NASZEGO repo (`Kaczi249/reG2-3D`: brak issues, 43 PR-y jochenparma — 42 otwarte): przetestowane
     scaleniem wszystkie głowy PR; 18 scalonych bez konfliktów z plikami innej sesji (#1,3,6,7,8,19,20,21,23,25,26,
     27,28,29,31,34,40,43 — #28×#6 `PlaceRow` gap `2*kArrowGap`, #34 README-3D) i zamkniętych na GitHubie z
     komentarzem; 24 czekają (dotykają `frame3d.cpp`/`pass3d.cpp`, trzymanych przez inną sesję). Dodatkowo:
     MULTIPLAYER usunięty z menu startowego (`net/menu.cpp`, `options_menu.cpp`) i #227 — F9 pokazuje nazwę strefy i
     auta (`PortFrameLoop::InfoKey`). Build 0 błędów, ctest 8/8, ukryty bieg API 4609 ok.
658: the Train FB's flat deck is cut open where the sprite draws its slots (396 art px) — pierced_slab in build_onebox's flatbed branch, square slab, sill and beam moved off the slot columns (plan IoU 0.9211 -> 0.9342, 1640 -> 1512 tris)
659: the Box Car is two wagon shells with the sprite's join pattern between them — couplings and side buffers as PAINT boxes from the art's rows (rows 0..9, 120..135, 246..255), shoulder stations at the art's own half width, floor pan cut at the waist, no bumper bars; plan IoU 0.9261 -> 0.9732, 3496 -> 4122 tris, fleet 381 005 tris, mean 0.9612
660: the Train (loco) has the Box Car's join pattern at both ends — train_join generalised (gap/ends/shoulders/rows), shells from spans, loco body rows 12..246 with coupling + buffer boxes from the art, no bumper bars; plan IoU 0.9338 -> 0.9673, 3754 -> 3846 tris, fleet 381 097 tris, mean 0.9616
653. Braki „lid” tylko dla bloków płaskich, a `build_edit_layer` nie rysuje wieka edycji na skosie/partialu —
     108 takich wierszy (76 part + 32 ramp) wypadło z `edits3d_bil.csv`, które zostało 25 965 czystych edycji.
662: a wreck keeps its measured outline (straight_side's outline branch returned the 3-point average) — ten wrecks rebuilt, eight gain (Wreck 9 0.9341 -> 0.9386, Wreck 6 0.9392 -> 0.9451, Wreck 0 0.9647 -> 0.9691, Wreck 1 0.9740 -> 0.9773), fleet 383 937 tris, mean 0.9618
657. Vulkan: cienie samochodów i pedów wracają — zbiory deskryptorów casterów (modeli i kart sprite) były
     przypięte do ramki passu koloru (projekcja dalekiego słońca: zasięg 280 zamiast 32), teraz jeden zbiór na
     każdy plaster shadow passu (`pass · kShadowSlice`), więc model cienia ląduje w mapie near we właściwej
     skali (ped 0,20 × 0,48 ogniwa). Światło miększe (tylko `REG2_VK_UNIFORMS`): rampa na prześwietlenia powyżej
     0,80 (`min(c,0,80)+0,20·(1−exp(−(c−0,80)/0,20))`), dwa razy szerszy dysk półcienia w dzień (1,6 → 3,2
     texela), `kSunBounce` 0,18 → 0,26; średnia klatki w południe 72,3/78,3/73,0 → 71,9/75,6/70,0 (OpenGL 71,5/75,2/68,8).
- 664: a closer vehicle camera and no self-tilt on ramps/stairs — `sDistanceScale` 2.5 -> 2.2 in a car (3.0 -> 2.7 in
  a tank; resting boom 1.95 -> 1.72 cells, at speed 2.20 -> 1.94); removed `BoomGroundRise`/`sRampPitch` from
  `BuildCamera` (the pitch no longer tilts with the slope: bil Lubyanka ramp car climb pitch -0.059..+0.058 ->
  view -0.060, on foot -0.060); `BoomTerrainLift` in `Clearance` stays; hidden bil run measured, `[camdbg]` wanted
  1.72.
663: the Train FB's deck is the art's body run by run (55 runs of the jagged plank rim) with the join pattern boxes at both ends (rows 0..13, 244..255) — plan IoU 0.9342 -> 0.9582, 1512 -> 1892 tris, fleet 384 317 tris, mean 0.9621
654. Rollback: w `edits3d_bil.csv` zostają tylko spody (13 268) — ściany (7 466), wieka (5 166) i ukosy (65)
     wyrzucone, bo dostawiały kafle na zwykłych elewacjach i dachach. Bake: 13 268 z 13 268, 375 785 trójkątów.
     Następny krok: analiza „tylko pod konstrukcją" (spód przęsła, droga pod nim, ściany w tym cieniu).
665: the Train Cab (coach 060) has the art's join pattern at its rear (rows 0..13: coupling + side + ladder blocks as PAINT boxes, shell capped at row 14) while its front keeps the plain taper — plan IoU 0.9616 -> 0.9816, 3600 -> 3532 tris, fleet 384 249 tris, mean 0.9624

666. Kolejka PR-ów naszego repo skończona: pozostałe 24 PR-y scalone (`fork-prs-queue` worktree, potem ff main) i
     zamknięte z komentarzem po angielsku: #2,4,5,9–18,22,24,30,32,33,36–39,41,42; konflikty #42 (pełne argumenty
     `CaptureSpriteDraw` — naprawia przesunięcie z t633; vk3d: per-pass caster sets main + zmienny zakres
     wierzchołków), t657 vs #5 (scheme main), t664 vs kamera (`OffTheWalls` zostaje, `BoomGroundRise` usunięte).
     Stare leftovery `frame3d.cpp`/`pass3d.cpp`: stash → ff → pop. Plus PR #44 (MODERN LIGHTING: HUD-owe obrazki nie
     czytają już czwartego wierzchołka, `shade < 255` w `RenderVerts`), `a4d4e9f9b`. Build 0 błędów, ctest 8/8, ledger
     zielony, ukryty bieg API 4611 ok. Na GitHubie 0 otwartych PR-ów.
669. Vulkan: klatka CPU (build obu shotów 2,1–2,6 ms → 0,77/0,66 ms) — bloki ModelFrame i SpriteFrame pisane wprost
     w zamapowany bufor (bez zerowanego wektora i drugiej kopii; rysunek sztywny pisze 336 B zamiast 3,4 KB bez
     kości), sąsiednie batche świata o tym samym stanie scalane w jeden `vkCmdDraw` (4 233 → 1 161), test sfery
     przed testem 8 narożników w cullu (lista bez zmian). A/B: `REG2_3D_VKNOMERGE=1`.
655. Analiza „pod przęsłem" z różnicą jednego bloku (bil to dystrykt 3): 45 716 komórek pod pomalowanym wiekiem,
     12 163 dróg/gruntów z kaflem 0, 4 181 ścian z kolizją w tym cieniu + 13 268 spodów = 29 612 edycji
     (`most:droga`, `most:sciana`, `braki:*`); bake maluje 29 612 z 29 612, 408 473 trójkąty.
656. Pod przęsłami dopisane 53 ukośnych ścian (`most:ukos`) → 29 665 edycji; 12 skosów pod przęsłem z wiekiem
     bez kafla zostaje (bake nie przyjmuje edycji wieka na nie-płaskim bloku — trzeba by dodać pochyły quad w loaderze).

671. GitHub (upstream) requesty zrobione u nas: #134 MINIMAP SIZE (70–150 %) i MINIMAP ZOOM (100–200 %, więcej
     bloków) jako opcje HUD (`port_minimap_scale`, `port_minimap_zoom`, `minimap.cpp`); #218 SPEEDOMETER
     (`port_speedometer`, km/h nad nazwami w prawym dolnym rogu, oba style HUD) i #161 DAMAGE FLASH
     (`port_damage_flash`, czerwony puls brzegów przy utracie zdrowia) — nakładki w `hud_sa.cpp` wołane z
     `Hud::DrawGui`. Testy: `REG2_3D_SPEEDTEST`, `REG2_3D_FLASHTEST`, `REG2_HUDDBG`. Build 0 błędów, ctest 8/8.
657. Transporter (066): okucia wewnątrz obrysu sprite'a (dyszel kończy się na wierszach klaksonów, lampy na
     płaszczyznach końcowych — pudło modelu było 5,5 % dłuższe od artu, więc plan czytał każdy wiersz 2 px obok),
     strop kończy się własnymi wierszami artu (36 px w 2..3, 38 w 4..5, 40 od 6; przód 36 px z luką 22..57) i cztery
     tylne palce jako boxy. Plan 0.9468 → 0.9754, 1936 tris; flota 388 535, średnia 0.9657.
672. Vulkan: `Draw` bez 48 macierzy kości (3,5 KB → ~420 B na rysunek; kości tylko dla skina w osobnej liście
     `AddDrawBones`/`GetDrawBones`) — capture walk models 0,34 → 0,22, reflection 0,37–0,44 → 0,22–0,26, near
     shadow 0,46–0,87 → 0,37–0,57 ms; typy pamięci hosta (`kHostDeviceLocal` dla bufora wierzchołków świata i siatek
     modeli → GPU sky+world 1,39 → 1,02 ms, models 0,14 → 0,08; `kHostCached` dla bloków per-shot). A/B:
     `REG2_3D_VKHOSTMEM=0`, podgląd: `REG2_3D_VKHOSTDBG=1`.
673. Dane wypełnień to plik runtime: angielski CSV `facefills_<map>.csv` (`x,y,level,face,tile,rotation,flip,slope,
     kind,source`) czytany przez bake po nazwach kolumn — kafel, pozycja, obrót, odbicie i nachylenie (`flat|ramp`)
     wprost w pliku; `slope=ramp` daje trapez ściany skosu / połać wieka (`RampCornerHeights` w bake,
     `ramp_face_corners` w edytorze); stare `edits3d_<map>.csv` (pozycyjne `x,y,level,side,tile,word`) nadal czyta,
     `assets/facefills/bil.csv` idzie z runtime; bil: 29 665 z 29 665 ścian, test ramp 3 z 3.
674. Build kopiuje całe `assets/` (każdy podkatalog i plik) do `<runtime>/assets` — `facefills/bil.csv` trafia do
     release; bake szuka pliku wypełnień też w `<katalog exe>/assets/facefills/<map>.csv` (`SDL_GetBasePath`), po
     `data/facefills_<map>.csv` i przed starym `data/edits3d_<map>.csv`; test: 29 665 z 29 665 ścian z kopii w release.
675. Reguła wypełnień w edytorze (`deck_above`, `fill_record`, `auto_fill`) i `tools/editor3d/autofill.py`:
     przeskanowane wszystkie 17 map z folderu danych (190 135 ścian), każda ma własny `facefills_<map>.csv` w danych
     i kopię w `assets/facefills/`; reguła odtwarza dotychczasowy `bil.csv` co do bajtu (29 665 wierszy).
676. Spód każdego kształtu: `under_corners` w edytorze i tabelki `kDiagLidIdx`/`kPartRect` w bake (trójkąt
     półkomórki diagonali, prostokąt bloku częściowego, kwadrat skosu) — bil 29 665 → 31 801 ścian (belki
     diagonalne 292 mają spód), wszystkie mapy 198 149; bake: 31 801 z 31 801 (0 pominiętych).
658. Prosta flanka tylko do 1,5 px nad artem (STRAIGHT_SIDE_MAX_LIFT): zwężenie nad dachem nadal prostowane, ale
     prawdziwa talia sprite'a (Limuzyna 033 i Furore GT 083 po 4 px) zostaje; kształty 40s (pontoon_40s, fastback,
     tapered) bez zmiany. 033 0.9374 → 0.9537, 083 0.9371 → 0.9523, 17 modeli, flota 390 339 tris, średnia 0.9662.
659. Wiersze brzegowe sprite'a jako stacje (spec `edge_half_widths_px`, `cars.edge_rows`, `_edge_merged`): średnia
     0.9662 → 0.9698, ale 045/054/062/069 dalej mają crossings (kontur lampy na masce, blok gąsienicy czołgu, płat
     drzwi, burta pickupa). Odłożone: drzewo bez zmian (build_car.py, cars.py i specy wracają do t677), opis w STATUS.
681. HUD współrzędnych mówi, na jaką ścianę patrzysz: `PickResult` niesie blok i bok (`mBlock`, `mSide`), słowo
     mapy i kształt (`LookupMapWord`/`LookupMapShape`), wpis wypełnienia (`LookupFill`: kafel, obrót, odbicie,
     rodzaj) i `mBake`; HUD pokazuje 6 linii (cell/pos, yaw/pitch/eye, see z map|FILL, block+face+shape+word,
     fill, słowa L/R/T/B/lid), a to samo jest w JSON-ie telemetrii (`see`).
682. Vulkan: bloom na ścieżce Vulkana zamieniony na screen-space GI (`post.frag.glsl`: 8 tapów złotej spirali,
     normalna z rekonstrukcji głębi ±1 teksel, dysk 2.1 komórki, `max(around - col, 0)` w własnym barwniku, noc
     ×0.55); post GPU 0.12 → 0.20 ms, dzień: średnio +2.05 poziomu, cienie (0–30) +4.86; `REG2_3D_GI` A/B,
     `BLOOM` = siła GI.
683. Boki konstrukcji nad wolną przestrzenią: ściana z kaflem 0 i kolizją (`0x0c00`) dostaje `beam:wall`
     (ten sam warunek co spód: `has_room_below && under_open_below`); bil 31 801 → 33 410, wszystkie mapy 247 331;
     bake 33 409 z 33 410 (1 pominięty: bok bloku diagonalnego).
684. Wiersze brzegowe sprite'a, druga runda (odłożone): scalenie 12 wierszy + `station_lerp` + koniec szerokości
     z bazowej stacji + czapka płyty maski + `rear_taper` off = 0.9698 (13 w dół, 5 modeli z crossings); + wiersze
     w `zs`/`cargo_zs` kabiny i paki (cabbox) = 0.9703 (8 w dół, te same 5); przycięcie przesunięcia do 2 px =
     0.9688; czapka tylko na dwóch stacjach końcowych = 0.9675 (3 crossings); + `dense_z` na bazowych stacjach =
     0.9667. Drzewo bez zmian (stan t677).
685. Kafel wypełnienia z najbliższego pomalowanego wieka (`nearest_lid_tiles`, BFS po poziomie) zamiast
     najczęstszego w mapie (757 = trawa): 757 w bil 9 477 → 16, drogi pod mostem dostają kafel drogi obok.
686. Spód tylko pod blokiem, który ma własne wieko (`gap:lid`); `gap:suggested` (spód bloku z wiekiem 0, widoczny
     z góry jako płyta w powietrzu) usunięty — bil 33 410 → 24 906, wszystkie mapy 168 416; pliki .gmp/.sty nietknięte.
687. Blok bez własnego wieka dostaje parę: wieko `gap:top` na górze i ten sam kafel jako spód `gap:lid` (2D dla kafla 0
     nic nie rysuje, więc top-down bez zmian; z góry wieko zasłania sufit); bil 24 906 → 41 842, mapy 325 854.
688. Czapka prostej flanki 1,5 → 0,5 art px (`STRAIGHT_SIDE_MAX_LIFT`): spłaszczenie zdejmuje tylko drganie stacji
     (średnia z 3 punktów), a prawdziwe wcięcie kabiny zostaje. Przemiat 0.0..1.5: 1.5 → 0.9662, 0.5 → 0.9677 (czysto),
     0.4 wprowadza crossing (040). Coupe 037 0.9555 → 0.9658, 047 0.9591 → 0.9690, 016 → 0.9731, 083 → 0.9617,
     033 → 0.9631; 20 modeli, flota 392 369 tris, średnia 0.9677.
689. Vulkan: ścieżka capture bez liniowych skanów (`sTextureIndex` w `FindTexture`/`RegisterTexture`, `unordered_map`
     na meshe i grupy tekstur w vk3d.cpp) i strzał koloru nie buduje już bloków casterów, gdy wszystkie slice'y cienia
     są reużyte (`shadowReuse`); `REG2_3D_VULKANFRAMEDBG` drukuje `frame build` (params/reflection/colour). Dzień:
     okres 9.41–10.10 → 6.89–6.99 ms (144 fps), strzał koloru 6.16–6.95 → 2.43 ms (build 0.77), caster models
     0.80–1.20 → 0.01–0.49; noc 16.8 ms (59 fps) — następny cel: `caster models` 2.67 ms przy 18 passach.
690. Para wieko+spód tylko na bloku z teksturą na którejś ścianie (bloki bez żadnego kafla to kotwice sprite'ów:
     kable nad jezdnią, latarnie, kolizje) — bil 41 842 → 26 876 (gap:top 985), mapy 176 794.
691. Android APKs przebudowane (`tools/build-release.sh android`): debug + release-unsigned, arm64-v8a i armeabi-v7a;
     `release/release-android/reG2-android-debug.apk` 44.6 MB, `reG2-android-release-unsigned.apk` 34.4 MB.
693. Android: modele ładowane z APK (`LoadAtStartup(".")` — AAssetManager liczy ścieżki od `assets/`, więc
     `assets/models/...`, a nie `assets/assets/models/...`); przycisk dotykowy CAMERA obok pauzy przełącza kamerę
     2D <-> 3D jak `V` (`PortFrame3D::RequestViewToggle`).
694. `rear_taper` plytszy: `REAR_TAPER_NOSE/TAIL` 0.11/0.10 → 0.06/0.05 (van, bus, wreck, train); 17 modeli,
     034 0.9846 → 0.9878, 052 → 0.9810, 026 → 0.9746; flota 392 377 tris, średnia 0.9677 → 0.9680, 0 crossings.
     Odrzucone: stacja końcowa do surowej (`END_TAPER`=1.0 → 0.9685, ale 5 modeli z crossings: 040/045/059/060/069).
695. Stacje końcowe profilu ściągnięte do zmierzonej (`END_TAPER_MAX_CUT = 5` art px, po `WHEEL_RADIUS`); koniec
     z nadkolem uciętym przez płaszczyznę końca (045) bez ściągania. Przemiat: 1.5 → 0.9686, 2.0 → 0.9687, 4.0/5.0 → 0.9689
     (5.0 czysto, 61 zysków / 8 strat), 6.0 → 0.9690 ale crossings 040/069. 71 modeli, 083 0.9617 → 0.9650, 053 → 0.9791,
     016 → 0.9762, 037 → 0.9688; flota 393 213 tris, średnia 0.9680 → 0.9689.
696. Pomiar bez zmian w modelach: rozkład błędu planu po 16 koszykach długości (końce +0.79/+0.60 px na stronę, kabina
     +0.29/+0.36), ranking wierszy po symetrycznej różnicy (017 782, 059 654, 065 577, 061 561 px²) i wykrycie, że część
     czołówki to artefakt rasteryzacji `plan_iou` (krawędź pudełka równo na granicy wiersza — 059 wiersz 252: 8 trójkątów
     o półszerokości 6 px). Realna reszta: listwa nadkola (+3 px na przednim łuku, 037 wiersz 10) i lampy końcowe.
     Zmierzone i odrzucone: TUB_NARROW 0.985/0.97 (0.9662/0.9608), ranga płaszczyzny kabiny (0.9689/0.9688), chamfer
     `straight_side` 0.0/0.25/0.75 (neutralne), błotnik trzy-bryłowy wg `half_width_at` (bez zmian), listwa nadkola
     przycięta do planu (0.9693, ale 5 modeli z crossings), przycięcie końców do komórki (symulacja +0.0001).
694. Android low profile: skala 3D 0.4 z adaptacją 0.2–0.5 (`UpdateAdaptiveRenderScale`), cienie słońca/lamp
     domyślnie wyłączone (`REG2_3D_3DSHADOWS`), 16 świateł i 2 sloty lamp, mapy cieni 1024/512/256, snap 16, niebo
     2/2, bump/parallax off, drzewa do 90 komórek (`REG2_3D_TREEREACH`), uproszczone shadery GLES (`REG2_LOW`);
     top-down 2D domyślnie klasyczny na Androidzie; GLES software TPP 54.3 → 31.7 ms.
697. Listwa nadkola ograniczona do planu: `ARCH_LIP_PLAN_SCALE = 1.02` × `half_width_at(pz)`, z podłogą
     `ARCH_LIP_MIN_PROUD = 0.6 mm` nad flanką (`arch_lip_faces`). Przemiat: 0.98 → 0.9692 (4 modele z crossings),
     1.0 → 0.9693 (14 strat), 1.01 → 0.9693 + crossing 021, 1.02 → 0.9692 (23 zyski / 5 strat, czysto), 1.05 → 0.9690.
     39 modeli: 079 0.9557 → 0.9595, 019 → 0.9632, 078 → 0.9476, 071 → 0.9473, 017 → 0.9566, 036 → 0.9486; flota 393 213 tris,
     średnia 0.9689 → 0.9692, 0 crossings.
699. Kogut taxi: nowy materiał `car_roofsign` (build_car.py) + świecenie na grze’owym bicie 15
     (`BottomLeftRoofLight_15`, `Car::UpdateTaxiLight`: silnik on i brak pasażera) — żółty glow 1.0 / przyciemniony
     do 0.55 gdy zgaszony; wcześniej `car_lamp` świecił razem z reflektorami. Lakier: paint spec 0.34 → 0.40,
     shininess 64 → 84, shader clear-coat 0.07 → 0.10 i słońce pow 20 → 24 (×1.15), `PaintBlurSigma` 0.55 → 0.85.
     051/056 przebudowane (geometria bez zmian), flota 393 213 tris, 0 crossings.
701. Vulkan GI (post.frag.glsl) bez kopii postaci na kamerze startowej (dist 0.78): tap liczy się tylko na tej samej
     powierzchni (głębia w ±(0.15 z + 0.3)), średnia dzielona przez wagę całego dysku (odrzucone tapy ciemne), wypełnienie
     tylko na ciemniejszych powierzchniach (`1 - smoothstep(0.06, 0.35, lum)`), fade w pierwszych komórkach głębi
     (`smoothstep(1.4, 2.4, z)`); normalna i rekonstrukcja świata usunięte. Dzień: +1.92 średnio, cienie 0–30 +4.17,
     półtony +0.24; start 0.90 bez kopii; post GPU 0.18–0.19 ms.
702. Błotniki i światła w Bug / Big Bug (`build_beetle`): spód błotnika `base + body_h*0.20` zamiast 0.05 (ściana
     błotnika stała obok węższej flanki — „fartuch" wokół kół), linia dachu błotnika `top_frac - 0.10*|along|^2.5`
     (gładki spadek zamiast dziobu na ostatnim przęśle; łuk był 13 mm nad siatką), half każdej stacji przycięte do
     `half_width_at(z) * ARCH_LIP_PLAN_SCALE` (błotnik nie wychodzi poza plan sprite'a), reflektor — rura
     `clamp(width*0.036, 0.011, 0.019)` (max 0.68 połowy szerokości błotnika) na środku błotnika, w rzędzie
     gry'owego `lamp_px` (Bug 21 px, Big Bug 25 px), poprowadzona po cięciwach stacji; `fender()` zwraca stacje i
     offset. Bug 0.9769 → 0.9782, Big Bug 0.9559 → 0.9561; flota 392 905 tris (było 393 213), slivers 16 916
     (było 16 994), 0 crossings.
703. Ściana końca przejścia i sufit nad nim wracają jako wypełnienia: `auto_fill` pisze znów `gap:wall` (ściana
     z kaflem 0 z bitem wall/bullet pod pokładem lub nad otwartą przestrzenią, zwrócona w powietrze — 43..45,99 lvl 2
     bottom → 109) i nowy `gap:ceiling` (spód płaskiego bloku bez wieka, ale z kaflem na ścianie, nad otwartą
     przestrzenią i z pomalowanym wiekiem nad kolumną — 43..45,100 lvl 3 underside → 165); `gap:lid` bez zmian,
     bez `gap:top`/`bridge:road`. bil 6 900 → 12 926 (gap:lid 6 900, gap:ceiling 247, gap:wall 5 779), 17 map
     102 647; w grze `pick` na suficie 165 i ścianie 109 tam, gdzie było `none`; bake 12 926/12 926 (0 skipped).
704. Dach: zmierzony ornament dachu kładziony na koronie kabiny — `build_threebox` zapisuje `BODY.roof_surface`
     (`cabin_wall_y` jako `(x, z) -> y`), `add_measured_details` buduje ornament `roof` przez `add_deck_plate`
     (jak szyld taksówki), po jednej płycie na stronę dla jednostronnego obrysu, `columns=1` dla paska < 5 cm.
     Żebro dachu Rumblra (071): spód 0.313 → 0.297 m (13 mm nad dachem), 5572 → 5556 tris, 0 crossings;
     flota 392 889 tris, średnia IoU 0.9692. Odrzucone: przycinanie długości do pudełka planu (0.9691) i skalowanie
     (0.9612), klip błotników ciągnika 064 (0.9378 → 0.9327).
705–715. PR-y forka #45–#55 przejrzane i scalone (0 konfliktów, 0 otwartych PR/issue): #46 Vulkan blend przy
     zmianie widoku + pula deskryptorów 3/11/1 na set (#5 miał 2/10/2), #48 GI gather liczy cos do własnej normalnej
     z głębi i skaluje wypełnienie częścią dysku, która widzi światło (BLOOM pod VULKANEM + opis r2_544), #49 elektro
     szok (Electrocuted_17) / przewrócone bariery i pachołki / brązowe ślady / ogień w nocy, #50 auta na lawecie
     (CarLift), odznaki na dachu karoserii, antena vana TV na dachu, #51 jedno KeptState (192, evict najdawniej
     niekreślonego) zamiast pięciu tabel, PedGait liczy czas gry, światła uprzywilejowanych równo, #52 strzałki
     PlaceInView3D w DrawArrow, #53 radio/tarcza broni: klawisze w port_PadEvent, PointWithStick, nie otwierają się
     razem, #54 SAVE ANYWHERE: sAir nie liczy w pauzie, #45 ZoomKeys cicho pod mapą pauzy i w czacie
     (port_MenuUsesMouse, port_ChatTyping), #47 fill w grze z menu (gGameSession.GetMapName), auto_fill bez ścian w
     morzu i płyt pod kablami (gap:ceiling z kaflem wieka), 17 map 102 647 → 15 294 (bil 12 926 → 1 564), #55
     bridge:road z węższą regułą (29 804 wiersze, 584 na bil), nearest_lid_tiles bez cache po id(m), puste wieko
     nie podniesione 0.02. Build z Vulkanem 0 błędów, 5 shaderów frag przez glslc, ctest 8/8, ukryty bieg Vulkan
     BLOOM 2: 105 fps, 0 błędów walidacji.
717. Vulkan: macierze szkieletu w osobnym bloku (binding 15, dynamiczny) — `ModelFrame` to już tylko 17 wierszy + attach
     (336 B), a capture dedupuje kości per poza (`sBoneSerial` + `sBoneState` w `ModelUniformMatrix4fv`/`CaptureModelDraw`;
     792 skinned drawy → 145 bloków). Dzień: build strzału koloru 0.75 → 0.49 ms, odbicia 1.28 → 0.61 ms; noc:
     `caster models` 3.01 → 0.30 ms, build odbicia 3.06–3.45 → 1.24 ms (≈2.2 ms CPU mniej na ramę); GL bez zmian.
718. Końce planu: stacja końcowa przycięta do zmierzonej szerokości sekcji końcowej (`sections[0].half_start`,
     `sections[-1].half_end` — średnia z zewnętrznej piątej części wierszy sekcji) w `build_car.py` za ścięciem
     z t694; wyjątek: pociągi i przyczepy (końce to haki sprzęgu — Train Cab 060 dostał 40 par
     car_lamp_rear/car_trim). 58 modeli przebudowanych, średnia 0.9692 → 0.9697, 393 075 tris, slivers 16 868,
     0 crossings; zyski: 075 +0.0034, 042 +0.0026, 050/051 +0.0023; straty: 011 −0.0023, 004 −0.0010.
719. Weryfikacja ściany w przejściu po ręcznym odpaleniu: gra z menu nie miała wypełnień w ogóle — `world3d_bake.cpp`
     brał nazwę mapy z debugowego `mapname` (tylko start bez menu); od PR #47 (t714, `f33982c47`) bierze
     `gGameSession.GetMapName()`. Kopia runtime `~/.local/share/reG2/data/facefills_*.csv` i
     `release/release-linux/assets/facefills/` była z t703 (bil 12 926 wierszy, w tym ściany w morzu na brzegu mapy
     i kafle ścienne na sufitach) — przegenerowana `autofill.py` + `reg2_assets` (bil 2 148: bridge:road 584,
     gap:ceiling 173, gap:lid 643, gap:wall 748; 17 map 29 804 zgodne z HEAD). Ukryty bieg: `map edits: 2148 of
     2148 (0 skipped)`, 353 545 tris; pick na ścianie → 109 `gap:wall` FILL, sufit rampy to własna pochyła
     twarz mapy (703), nad y=100..101 `gap:ceiling` 165; pliki map nietknięte.
720. Committed the leftover edits of the parallel sessions unchanged (Android OPENGL-only 3D + RENDERER row off the
     phone's GRAPHICS page, `REG2_3D_PROF` splits in `Game::Draw`/`DrawAndFlip`, top-down skips the GL post pass,
     `mis2scr.py` `PARKED_CAR`, `tools/testmap/`).
721. Folder move: `git mv Source/3D port/3D` (78 files, `shader/` i `vulkan3d/` bez zmian) — `Source/` zostaje tylko
     z gta2_re i hookami. `port/cmake3d.cmake` (wszystkie `${ROOT}/Source/3D` → `${CMAKE_CURRENT_LIST_DIR}/3D`,
     katalogi include, korzeń GLSL `-I`, `vk3d.cpp`), include'y w `Source/` (`../port/3D/…`), `port/` (`../3D/…`,
     `../../3D/…`) i wewnątrz `port/3D` (`../src/`, `../compat/src/`, `../../Source/Light.hpp`,
     `../../Source/MapRenderer.hpp`), komentarze i narzędzia (`tools/vulkan`, `tools/editor3d`, `tools/testmap`,
     `copilot-instructions.md`), `docs-3d/*.md` (`Source/3D` → `port/3D`), `upstream/*.diff` przegenerowane.
     Clean configure + `tools/build3d.sh`: 329 celów, gta2 + reg2_assets + Vulkan (10 SPIR-V z port/3D), 0 błędów.
722. Znaczniki `reG2-3D` na hunkach z t720 (`Game.cpp` podział budżetu ramy, `winmain.cpp` czas swapu, `mis2scr.py`
     `PARKED_CAR`) — `upstream_report.py --check` znowu zielony; t723: `docs-3d/upstream/*.diff` przegenerowane.
725. Korpusy „obrysowe" (van, bus, APC, ciężarówka, tow, pickup, pociąg, wrak) biorą surowe stacje planu zamiast
     średniej 3-punktowej w `straight_side` (gałąź `outline`); pociągi i pickupy tylko wewnętrzne stacje 2..n-3
     (końce = haki sprzęgu / okucia paki: surowe końce dawały car_lamp/car_trim 40+40 na 059 i paint/trim 14 +
     lamp/trim 11 na 069). 24 pliki przebudowane, średnia 0.9697 → 0.9706, 394 029 tris (+954), slivers 17 004
     (+136), 0 crossings; 004 0.9763 → 0.9837, 052 0.9800 → 0.9857, 027 → 0.9822, 058 → 0.9639, 059 → 0.9777,
     060 → 0.9867; straty: 034 −0.0011, 061 −0.0003.
726. Atlas głównego bohatera jeszcze raz, w wysokiej rozdzielczości: `tools/atlas/player_atlas.py` czyta wprost
     z `.sty` (`--sty`, SPRX/SPRG/PPAL/PALX, remap 25 = `ped_remap_player`), `assets/player-atlas/` przegenerowane
     w ×8 (`player_labelled.png` 2560×9408, `player_anims.png` 5650×8016, `player_native.png` 320×840,
     `manifest.json`); 158 ramek `character_1` (ped 158..315).
727. Schmidt (036, jedyny `hypercar`): `tail_sink` szerokość to już tylko zaokrąglenie czuba (`w = 1 - 0.75*tip²`,
     ogon pełnej szerokości jak w sztuce — wcześniej stożek 0.86*kw^2.2 zwężał ostatnie 10 wierszy do 11-17 px
     przy 20-22 w sztuce); wysokość (boczny teardrop) bez zmian. Wydechy sięgają `tail_z + _reach` (zasięg
     przednich overriderów z `bumper_params(0)`/`bumper_guard_at`) → pudło z powrotem na środku planu (wcześniej
     2 px przesunięcia w tył). Plan 0.9486 → 0.9662, 8264 tris, 0 crossings; flota 394 041 tris, średnia 0.9708.
     Odrzucone: cap do surowej stacji końcowej (średnia bez zmian, crossings 040/069).
727. Vulkanowy „przechód” modeli bez GL: w trybie Vulkan-only pętla modeli/sprite'ów tylko zbiera draw calls, więc nie
     woła już żadnej funkcji GL (`sModelSkipGl`/`SkipGlScope`, `REG2_3D_MODELSKIPGL=0` do A/B) — w pomiarze A/B w
     jednym procesie −0.50 ms/ramkę (near shadow 1.07 → 0.87, reflection 0.67 → 0.52, models 0.61 → 0.46).
     `JointPoseValues`/`PrepareJointPose`: wartości pozy niezależne od stawu (krzywa kroku, zgięcie kolan/łokci, oddech
     w bezruchu) liczone raz na pozę w `BuildBones` zamiast w każdym z 47 stawów szkieletu — budowa pozy w pierwszym
     przejściu ramki 0.40 → 0.04 ms. `REG2_3D_VKFRAMEDUMP=<prefiks>` zrzuca readback ramki Vulkan (z `VKSHARED=0`),
     bo `shot` w trybie Vulkan-only daje biały obrazek (Open item 41 w STATUS-3D).

728. Końce planu zaokrąglone: `END_TIP_ROUND = 1.0` (art px) zdejmowane z obu stacji końcowych korpusów, których
     stacje idą za obrysem sztuki (nie vany/busy/APC/ciężarówki/tow/pickupy/pociągi/wraki — te biorą surowe stacje
     od t725); plus czapka płyty grilla nosa `slab_half = min(width*0.15, end_half_front*0.55)` (Maurice 040:
     reflektor ciął płytę 19 par). 49 modeli, średnia 0.9708 → 0.9711, 394 451 tris, slivers 17 046, 0 crossings;
     zyski: 053 0.9798 → 0.9812, 071 → 0.9497, 012 → 0.9850, 084 → 0.9984; straty: 029 −0.0007, 028 −0.0006.
     Odrzucone: shrink na całą flotę, skala szerokości 0.99/0.98 (0.9693/0.9657), cap błotnika pontonu 0.985 → 1.0.
728. Główny bohater od zera pod nowy arkusz referencyjny (`docs-3d/reference/hero-leather-jacket.png`,
     `hero-leather-render.png`): czarna kurtka skórzana (`ped_jacket`, `ped_sleeve_jacket`, `ped_sleeve_rolled`,
     `ped_zip`, `ped_collar`, `ped_collar_crew`, `ped_placket`, `ped_button`, `ped_watch`), biały T-shirt w V,
     rękawy podwinięte pod łokieć, pas z tylnymi sakwami, kabura z pistoletem i dolnym paskiem na udzie, klapki
     kieszeni cargo, sznurowadła w butach (materiał `ped_shoes_boot`), buzz cut bez dziar scalp (7 rzędów, k 1.036),
     grubsza brew niżej przy nosie, zarost `ped_beard_4_f0..2` po sculpt_offset (0.5 mm, kolor 0.60·skóra +
     0.26·włosy), deltoid gołego ramienia 0.905 → 0.84. Renderer: bity `kPedJacket/kPedRolledSleeves/kPedWatch`
     (0x80000770 dla gracza), reguły T-shirt (kołnierz/koszulka), `mBeard % 5`, wyglądy NPC: kurtka dla 8/10/13/17,
     buty dla 5/6/14/16/22, `REG2_3D_TESTBEARD/TESTFACE`, gracz domyślnie włosy 3 / zarost 4 / twarz 1. 17 024 tris,
     59 prymitywów (było 13 796 / 46). Ukryty bieg 110 modeli 0 błędów, outfit 0x80000770, zrzuty z gry poprawne.
728. Diagnoza `shot` w trybie Vulkan-only (STATUS-3D, Open item 41 + „Turn 728 — `shot` in Vulkan-only mode”):
     kompozyt Vulkan rysuje poprawny piksel do celu (`glReadPixels` po `CompositeVulkanFrame`: 135 154 156 255,
     glError 0), ale `DumpFullFrame` czyta `mFbo`, które przy MSAA trzyma tylko to, co `FinishFrame →
     ResolveMultisample` przepisał już po `EndScene`, a żądanie `shot` nie ustawia `GlShotPending()` w ramce 3D
     (`VulkanOnly()` zostaje włączone, więc passy GL też się nie rysują). Bez zmian w rendererze — sondy usunięte;
     dowody i następny krok w STATUS-3D. Lista pozostałych optymalizacji dla kolejnych tur też tam.
728. Plan na następny dzień (pomiary w STATUS-3D „Car models — next steps”): 1) gęste stacje z wierszy sztuki dla
     falistych obrysów (064 Truck Cab SX 0.9378, 063 0.9492 — zderzak 40 px / pas 36 px / błotnik, tego 25 median nie
     opisuje; przy okazji „stubowe” końce 22/30), 2) ostry skok końca z wierszy zamiast globalnego `END_TIP_ROUND`,
     3) wraki 074–081 (wyrwane krawędzie), 4) pontony — błotnik jako kształt kadłuba, 5) `door_art` (item 37),
     6) detale z blatu sztuki (wenty/ozdoby, szyny pociągów, dwie skrzynie Box Cara), 7) laka i tekstura planu
     (item 26). Średnia floty 0.9711, 394 451 tris.
729. Pełny atlas pędów + zrzut skryptów do `/mnt/Storage/Games/GTA 2/tmp/ped-npc-modelowanie/`: nowy
     `tools/atlas/ped_atlas.py` (3 korpusy: civilian 0 / character 158 / cop 316 × 53 palety z PALB set 3: 0..26
     nazwane looki, 27..52 blokowe; wszystkie 158 klatek; hero w remap 25 ×8 identyczny pikselowo z
     `assets/player-atlas`), `player_atlas.py` dostał argument `base=`; lista animacji poprawiona w t731.
730. Spód wieka nad otwartą kondygnacją (`gap:underlid`): jezdnia wiaduktu widziana z ulicy pod nią nie miała
     tekstury (wieko rysowane tylko z góry, `world_frag_main.glsl:65` odrzuca je jako tylną stronę). Nowa reguła w
     `auto_fill(m, alpha)`: wiersz na poziomie `level + 1`, twarz `underside`, kafel i obrót z własnego wieka
     (`underlid_fill`), tylko dla wieka pełnego (bez alfa w atlasie stylu — `style_alpha`/`tile_cutout`), z płytą
     dalej (sąsiad na tym samym poziomie z tak samo pełnym wiekiem — `slab_continues`), z otwartym bokiem
     (`storey_open`) i z pomalowanym wiekiem pod spodem. Bake: wiersz na poziomie bez bloku to kształt płaski
     (`editShape = 0`), `pEditBlock` strzeżony; to samo w podglądzie edytora (`build_edit_layer`). 17 map
     29 804 → 34 224 (underlid 4 420: bil 908, ste 886, mike1m 719, lorne2e 552), bil 2 148 → 3 056; bil
     `3056 of 3056 (0 skipped)`, tris 353 545 → 355 361; pick z ulicy 106,118 → lvl 2 normal −z tile 754 z 2.98.
731. Jeden wspólny atlas pędów z pogrupowaniem z kodu (`Char::UpdateAnimState`): `ANIMATIONS` w `player_atlas.py`
     przepisane (26 przebiegów: Walking 0..7 / 37..44 / 143..148, Running 8..15 / 45..52 / 135..140, Standing
     53..56 / 139 / 57..64, Punching 115..122 / 123..130, Jump 16..24, carjacking 24..27 / 32..35 / 28..31,
     Exiting 33..36 (36,35,34,33) / 28..31, pulled out 36, knocked 65..72 / 73..80, falling 81..97, leżące
     72/80/156/157, charred 155, electro 151..155; nieużywane 98..114, 131..134, 141..142, 149..150 = 25 klatek),
     `used_offsets()`/`unused_runs()`, `assets/player-atlas` przegenerowany, domyślne `--out` naprawione.
     `ped_atlas.py`: `ATLAS_SECTIONS` + `write_common_atlas`/`write_atlas_description` → `atlas_ped_all.png`
     (4020×3144: 53 looki × 3 korpusy + 32 wiersze stanów × 3 korpusy, offsety nad klatkami) i `atlas_ped_all.md`.
     Paczka ≤10 plików w `/mnt/Storage/Games/GTA 2/tmp/ped-npc-modelowanie/` (8 plików: README, opis, build_ped.py,
     bundle narzędzi, samodzielny `04_ped_atlas.py`, referencja warstw, `06_atlas_ped_all.png`, `07_atlas_hero.png`).

PLAN (następna sesja, t733) — recenzja Gemini paczki pędów (`/mnt/Storage/Games/GTA 2/tmp/ped-npc-modelowanie/`).
Sprawdzone w kodzie: TAK = prawda, CZĘŚCIOWO / NIE = uwaga. Kolejność = kolejność robienia.
  1. ZEGAREK (TAK, `build_ped.py:1631`): tarcza `sphere((0.0116 * girth, wy, 0.0), …)` bez `wr[0]` (+0.062) —
     siedzi w brzuchu, a nie na nadgarstku (pasek używa `Vector((wr[0], wy, 0))`). Poprawić na
     `wr[0] + 0.0116 * girth`. Przebudować 3 GLB, zrzut hero TPP z zegarkiem (look z `kPedWatch`: gracz 0x80000770).
  2. PODESZWA (TAK, `build_ped.py:1772`): `box(..., SOLE, "Foot"+side)` w całości na Foot, a cholewka
     `shoe()` miesza {"Foot": .65, "Toe": .35} → przy zgięciu palców sztywna płyta wychodzi z czubka. Zrobić
     podeszwę loftem 4 przekrojów z tymi samymi wagami co `shoe()` (tył Foot, środek mix, czub Toe) i lekkim
     zadarciem czuba; sprawdzić w biegu (toe-off) zrzutem.
  3. SZWY NORMALNYCH (TAK — brak `normals_split_custom_set` w skrypcie): `ped_skin` i `ped_skin_f0..2` muszą zostać
     osobnymi materiałami (`PedWears`), ale po `bm.to_mesh()` uśrednić normalne na wspólnym pierścieniu
     `CRANIUM[0]` (y = h0 − 0.0120) i zapisać `me.normals_split_custom_set_from_vertices(...)` — znika załamanie
     światła na policzkach/skroni.
  4. GĘSTOŚĆ GŁOWY (TAK: `build_face`/`build_cranium`/`hair_cap` mają `sides=14`, `hair_cap` rows=5, `comb_n` 5..7):
     dać 28 (28 w wierzchołkach obwodu = 14 na przednią półkulę) + 2 pierścienie pośrednie (oczy, usta), `rows` 7,
     `comb_n` 12..16. Budżet: ped 17 024 tris — jest zapas. Po tym ocenić z bliska w `pedpose.py`/model sheet.
  5. FAZOWANE BRYŁY (TAK: `box()` z `smooth=False`, 24 luźne wierzchołki): ładownice, cargo, kabura, klamra,
     szlufki, patki → superelipsa 8–12-kątna loftem z `smooth=True`; tylko tam, gdzie widać z 3. osoby.
  6. ANIMACJE — największa pozycja, robić po 1–5. Obecny ruch w grze jest proceduralny (`port/3D/frame3d.cpp`
     `PedWalk`/`ped_*`, `models3d_draw.cpp`, `uProne` na upadek), a `pedpose.py` powtarza te same krzywe.
     Konwerter od Gemini to generator z ręcznie wpisanych krzywych + metryk pikseli 2D (duplikat tego, co mamy),
     więc NIE wdrażać go hurtem. Realnie brakujące stany, w kolejności widoczności: wsiadanie/wysiadanie
     (24..27, 32..35, 28..31, 36/35/34/33, wyciągnięty 36), powalenia + leżenie (65..72, 73..80) jako łańcuch
     na Pelvis zamiast sztywnego `uProne` wokół kostek, upadek (81..97), porażenie (151..155), `mCharState == 0`
     (135..148). Dla każdego: poza w rendererze, weryfikacja `pedpose.py` + zrzuty w grze.
     Opcjonalnie potem: wypalone `offset → kwaterniony 47 kości` (JSON/binarka wg `baseId`), wybór w C++ po
     `spriteId - baseId` — ten sam generator póz co w grze, więc 2D i 3D się nie rozjadą; szacunek 158 × 47 × 28 B
     < 210 KB (z pominięciem kości tożsamościowych mniej).
  7. MATERIAŁY/UV — NIE dla gry: renderer C++ nie czyta roughness/metallic z GLB (kolor z `ped_looks.hpp`,
     specular z własnej tabeli `uSpecStrength`/shininess), więc tabela `PBR_PARAMS` z recenzji zmienia tylko
     podgląd Blendera (`modelsheet.py`/`pedpose.py`) — zrobić przy okazji punktu 5; UV włosów wzdłuż wzrostu
     (`(sidx/sides*3, t*2)` w `hair_cap`/`hair_lock`) — tak, tanie.
  8. WERYFIKACJA/DOXY: tri/prim counts 3 GLB, `modelsheet.py`/`pedpose.py` zmienionych looków (hero, jackety NPC:
     zaibatsu 8, russian 10, yakuza 13, mugger 17), ukryty test 4599 + `gameapi.py shot` (hero TPP blisko, NPC w
     biegu), STATUS-3D Turn 733 + PLAN + README-3D, commit+push, `upstream_report.py --check`.
  Do rozstrzygnięcia: punkty 1–3 robimy od razu (czyste błędy), 4–5 jako „jakość modelu” jeśli priorytetem jest
  wygląd, a 6 jeśli priorytetem jest ruch w grze; nie brać punktu 6 razem z 4–5 w jednej sesji.
733. (diagnoza + plan, bez zmian w kodzie) Duży prześwit pod wiaduktem w bil: `cell 118,149 lvl 2` — na poziomie 1
     bloki z wiekiem 0 i bez żadnej tekstury ściany (pusty cube), nad nimi na poziomie 2 jezdnia (wieka
     763/764/755/757/765), a w bil nie ma bloków poziomu 0 — płaszczyzna z=2 (na której stoi gracz) nie jest
     rysowana przez nic. `bridge:road` odmawia, bo `room_above` wymaga `slope[j] & 3 == 0` nad wiekiem, a jezdnia ma
     w niskich bitach strzałki; `gap:lid` na wieki poziomu 2 odmawia (`under_open_below` False — pod kolumną nic nie
     ma), `gap:underlid` też (potrzebuje wieka pod spodem). Plan: (1) w grze `pick` w czarny klin + `view 2d`;
     (2) w `auto_fill` dać `bridge:road` nowy warunek „nad wiekiem jest sufit z jezdni" (flat, ściany 0, pełne wieko,
     bez BIT_FLAT, bez patrzenia na `slope & 3`) zamiast `room_above`; (3) kafel z własnego wieka o poziom wyżej
     (763..765) albo najbliższe pełne wieko (pomijać cut-out, np. 88) — użyć `solid_lid`/`tile_cutout` z tury 730;
     (4) opcjonalnie spód wieka poziomu 2 na tej samej płaszczyźnie, jeśli void da się zobaczyć; (5) regeneracja +
     build + weryfikacja (pick z 2.02, zrzut bez czarnego klina, 45,102 i 106,118 bez zmian); (6) sprawdzić ten sam
     wzorzec w ste (2 091), wil (1 147), lorne2e (809), MP2-comp (322), MP5-comp (220); (7) dokumentacja + commit.
734. Model pieszego z recenzji Gemini (punkty 1–5 planu z t732): tarcza zegarka na `wr[0] + 0.0116·girth` (była
     w brzuchu), podeszwa loftem 6 przekrojów wg `boot_bottom(z)` z wagami Foot/Toe jak cholewka (był box na Foot),
     szew twarz/czaszka z custom split normals (`seam_normals`, jedna wspólna normalna — 3–13° → 0,01°),
     głowa 28 boków + 11 pierścieni czaszki + 6 twarzy, `hair_cap` 28 boków / 7 wierszy (buzz 9) + pierścień
     podwinięty pod linię włosów, `box()` = superelipsa 12 boków z fazą (18 wywołań), `MATERIAL_PBR` (tylko
     podgląd Blendera). Pęd 17 024 → 23 436 tris, 59 primitives. Punkt 6 (stany ruchu w rendererze) — następna
     sesja.
735. Traktory z własnego obrysu sztuki wiersz po wierszu: nowe pole specu `row_half_widths_px` (83 specy
     przegenerowane, `cars.py row_half_widths`) + `outline_half_at`/`outline_rail`/`rail_inner` w `build_car.py` —
     błotniki przednie i belki tylne, zbiornik paliwa i stopień (`drum_depth`) idą za obrysem sztuki; pokład do
     `2*rail_inner` (0.68 szerokości), maska 0.35/0.37/0.40, zderzak `min(0.47w, obrys nosa)`, zbiornik do
     `cab_back-0.001`, belka do `z_tail-0.005`, stopień `1.25*r`. 063 0.9492 → 0.9802, 064 0.9378 → 0.9806, średnia
     floty 0.9711 → 0.9720, 404 763 tris, slivers −880, wszystkie audyty 0/0, ukryty bieg 64 0 błędów.
     Odrzucone: udział 0.985 (0.9747), zwężenie belki bez pokładu (348 par paint/trim), taper końca 0.86/0.94,
     stopień 1.05 (4 pary) / 1.55 (0.9778).
736. Atlas broni i pickupów: nowy `tools/atlas/weapon_atlas.py` (zrzut `REG2_3D_DUMPATLAS` → `atlas_user` +
     `atlas_code_obj1`, paleta p2) składa jeden PNG: ikony HUD broni `user_<85+wt>` (20 z artem: wt 0..10, 15..23),
     sprite'y pickupów broni (object 200..210 = wt 0..10, 215..218 = wt 15..18; `model-200` w HandlePickupCollision),
     ikony HUD powerupów `user_<141+pu>` (7 z artem: 3,4,6,7,8,9,11), sprite'y pickupów powerupów (228..240 = 0..12,
     8 klatek); litery-placeholdery (wt 11..14/24..27, HUD pu 0..2/5/10/12..13..16, obiekty 211..214, 219..227,
     241..244) domyślnie pominięte, `--placeholders` dorysowuje; notka „Litery-placeholdery — ciekawostka” w .md
     (oryginalne zaślepki DMA w banku sprite'ów, do czego służą w grze). Wyjście 1432×3628 (z literami 1432×4172) +
     .md + manifest .json z prostokątami. Paczka 10 plików w `/mnt/Storage/Games/GTA 2/tmp/atlas-bron-pickupy/`
     (atlas, generator, build_weapon.py, weapon_sheet.py, modelsheet.py, wycinki renderera 07, docs+enumy 08).
735. Punkt 6 z t732: `Normal_Fall_11`/`Lethal_Fall_12` (81..97) to spadanie w powietrzu, nie leżenie — nowa
     `AirFallAnim` w `models3d_draw.cpp`, `PedFallingInAir` w `frame3d.cpp`, `Instance::mAirFall` +
     `AddPed(..., airFall)` + `PedShadow::mAirFall`; `ProneAnim` dostał `buckle = sin(pi·k)` (kolana zginają się
     w połowie upadku, miednica opada 7.5 cm, tors się zwija — 0 na obu końcach, więc pozy leżące bez zmian);
     `pedpose.py`: `airfall` + odbicie w `prone_anim`. `mCharState == 0` (135..148) pominięte — stan 0 nigdzie
     w `Source/` nie jest ustawiany, a grafika to ten sam flail co upadek. Test: `REG2_3D_TESTPOSE=5,<t>`.
737. Kadłuby po własnych wierszach sztuki: `DENSE_OUTLINE` (wraki + van/bus/apc/train/truck/tow/pickup) bierze
     `row_half_widths_px` jako stacje (konce bez t718/t728 przycięć, `DENSE_PROFILE_TOLERANCE` 0.006); `outline_breaks`
     dodaje pierścienie na załamaniach obrysu w kabinie i skrzyni `build_cabbox`; znaczniki czytają flankę w 5
     punktach; domy lamp pociągu pomijane, gdy nie mieszczą się obok zderzaka sprzęgowego; `STATION_ONLY`
     (7, 41, 58, 69, 86) zostają na 25 stacjach. 006 0.9767 → 0.9916, 059 → 0.9921, 017 0.9567 → 0.9710,
     076 0.9494 → 0.9619, 081 0.9394 → 0.9427; średnia floty 0.9720 → 0.9735, 437 879 tris; wszystkie audyty 0/0.
     Zostaje: dziury w sztuce wraków (081 rozpada się na kawałki na końcach) i 5 ciał na `STATION_ONLY`.
734. Puste kostki pod wiaduktem dostają podłogę (`bridge:road` z `deck_ceiling_above`): w bil 115..118 × 149..157
     na poziomie 1 bloki bez wieka i bez ścian (bil nie ma bloków poziomu 0), nad nimi jezdnia ze strzałkami w
     `slope & 3` — `room_above` odmawiał. Teraz `bridge:road` bierze też sufit z jezdni (płaski lub pochyły blok bez
     ścian z pełnym wiekiem, strzałki ignorowane); `floor_fills` pisze całą grupę stykającą się z pełną podłogą na
     tym samym poziomie, kafel z `floor_lid_tile` (pełne wieko w tym samym rzędzie 1..3 kratki dalej → `nearest_solid_lid`
     → wieko jezdni → wspólny kafel; nigdy z alfa). 17 map 34 224 → 94 054 (+59 830, wszystkie `bridge:road`, nic nie
     usunięte): bil 3 056 → 3 447 (pasy 115..118 × 149..157, 176..181, 188..191), ste 3 992 → 5 080, wil 1 295 →
     1 472, lorne2e 1 130 → 58 412 (cała warstwa ziemi pod miastem, trawa 608). bil 3447 of 3447 (0 skipped), tris
     355 361 → 356 143; pick z 118.33 149.79 → tile 755 normal +z z 2.00 (było niebo); korytarz 45,102 i wiadukt
     106,118 bez zmian; 2D bez zmian.
738. Pontony z własnych wierszy sztuki: błotnik (`cap`, `x_out`) i podest idą po `outline_half_at(z) * 1.0` zamiast
     `measured_half_at/outer_half * 0.985/0.965` — 17 aut zyskuje (000 0.9548 → 0.9823, 010 → 0.9836, 028 → 0.9712,
     014 0.9780 → 0.9961, 056 → 0.9725, 077 → 0.9699, 029 → 0.9769, 035 → 0.9841, 042 → 0.9804), 031 −0.0021;
     średnia floty 0.9735 → 0.9757, 437 883 tris, audyty 0/0, ukryty bieg 0 błędów. Odrzucone: lift płaskiej flanki
     0.25/0.0 (0.9761/0.9764, ale 040 10/6 par przecięć), cap kadłuba na obrysie (+0.008, 001 6 par).
     Zostaje: kadłub przy drzwiach = spłaszczona stacja × 0.84 oraz przesunięcie pudła modelu w planie (−0.71 px).

739. Nocne latarnie w Vulkanie: przejście modeli do cieni latarni chodzi tylko po kaflach, które są „due" — kafel z
     przesuniętym światłem od razu, kafel z samymi poruszonymi kasterami raz na `REG2_3D_VKLAMPPERIOD` klatek
     (domyślnie 4, przesunięte po slotach), a slot pominięty zostaje poza maską capture'u ramki
     (`PortPass3D::SetLampCaptureMasked`/`LampCaptureMask` → `WorldParams::mLampCaptureMask`, `vk3d` rysuje kafel
     tylko z ustawionym bitem). A/B w jednym procesie: etap shadow reflection-zrzutu 2.67 → 2.04 ms GPU (−0.63 ms
     nocy), przejście `lamp shadows` CPU 0.79 → ~0.2 ms, 15 → ~6 kafli na ramkę. `core.glsl`: Vogel-dysk z tabeli
     `kVogelDisk` + obrót na piksel zamiast sin/cos na każdy tap (24 → 2 SFU na lookup) i usunięte martwe zapisy
     `gShadowDbg`; na desktopowym GPU neutralne (2.98 vs 2.99 ms), zostaje pod słabsze GPU.
740. Pęd: włosy od nowa (`hair_flow`: kosmyki na czapce — krótki 26, długi 24 + kurtyna 13, kucyk 24, mop 26, afro
     z dwóch brył), twarz (muzzle 0.016, chin 0.044, czubek czaszki domknięty, nosy +0.02..0.07, wargi 0.42
     wysunięcia z `tuck` w kącikach, uszy z obręczą), dłonie (palma 16 boków, jeden grzbiet knykci, palce 10
     boków z zgrubieniami MCP/PIP i zaokrąglonym czubkiem), buty (5 stacji × 12 boków, nosek, manszeta, 4
     sznurówki, podeszwa 3 mm). Animacje: `mFall`/`mAirFall`/`mClimbT` wygładzone wykładniczo w `frame3d.cpp`.
     Pęd 23 436 → 33 556 tris.
741. QoL menu/sterowanie/HUD: ekrany jednostronicowe (Credits, Hi-Scores, Game Over, wyniki, ładowanie) w mapie
     strony 640×480 z czarnymi pasami zamiast rozciąganej grafiki, poprawiony `Mask3.tga` w Credits (znika duch
     odznaki i cienki pasek obok logo), `gbh_DrawFlatRect` wymusza alfa 255 (suwaki, linie, zaczernienia, wiersze);
     intro wypełnia całe okno (`PresentImage` viewport na cały drawable); HUD ×1.10 (`PortHudUiScale`); CONTROLS
     dostaje HYBRID (klawiatura+mysz = mouse aim, pad = twin stick przez `port_PadMode`); nowa kontrolka 18
     CAMERA VIEW na V / R3 wołająca `PortFrame3D::RequestViewToggle()`; GAMEPAD LAYOUT narysowany od nowa
     proceduralnie z tabel `PadSpec` (Xbox/PlayStation/Nintendo, widok pieszo/auto, etykiety z geometrii).
742. Broń od nowa w detalach (zamknięte rury z czapkami i podziałem na zgięciach, profile jako płyty, normy po
     `recalc_face_normals`, budżet 900; wpn_0..10 poprawione: porty, kolby, dysze, celowniki, chwyty, kompensatory),
     pickupy 3D dla TPP: `export_pickup` w `build_weapon.py` (obj_200..210 + obj_218 w mosiądzu broni auta) i nowy
     `build_pickup.py` (13 medali powerupów 228..240 + car_bomb/oil/car_mines 215..217) w skali sprite'ów
     `code_obj1`; renderer: `kPropPickup` dla 200..210/215..218/228..240 (obrót z fazy animacji obiektu, lewitacja),
     `weaponModel = -1` dla broni nie-ręcznych, materiałom pickupów własny spec/glow/self-lit zamiast grime'u;
     `weapon_sheet.py --pickups` (8 klatek sprite'a nad 8 kątami modelu).
743. Ramię/bark: `deltoid()` w `build_ped.py` to teraz ćwierć łuku o promieniu 0.018 wokół środka 0.018 w głąb
     i w dół od stawu (stacje 90°→0° + pierścień 0.0180), promienie 0.12→1.0; stara rura skręcała ~30° na
     pierścieniu 14.5 mm i składała się przez siebie (rękaw wychodził pod skórą własnego ramienia), stąd gołe
     ramię w każdym ubraniu. Dodatkowy zapas `add` w rękawach usunięty (czysta homotetia 0.84 vs 1.0/1.07).
     Piksele `ped_skin_arm` w górnym pasie sylwetki: chód 59→0, bieg 99→0, celowanie 27→0, bezruch 18→0.
     Pęd 33 556 → 34 156 tris; trzy GLB-y (ped_000/158/316) przebudowane.
744. Vany: `DENSE_OUTLINE` bez van/bus/apc (gęste wiersze dawały ±1 px falę na boku), dach dostaje panel
     (`add_deck_plate` po koronie, PAINT, 5 mm) i ozdoby podniesione na niego (`roof_panel_raise` 0.007). Taksówka:
     kogut 0.242×0.188 → 0.127×0.100 m (`roof_half*0.36`, `length*0.10`). Rumbler: belki dachu w PAINT (nie CHROME).
     Hot dog i lody z proporcji sztuki (88×172) jako zaokrąglone kapsuły (`roof_capsule`, `poly_tube` musztardy).
     Antena TV Vana jako zespół „turret" (maszt + wysięgnik + 3 poprzeczki) obracany kątem `mOffsetRot` załącznika
     `tv_antenna_149` (`frame3d.cpp`: `IsTvVan()` w gałęzi turret, sprite załącznika ukryty). Odznaki gangów ×1.32
     (limity 0.98/0.50). Średnia planu 0.9757 → 0.9754, 433 219 tris, audyty 0/0, ukryty bieg 0 błędów.
     Odrzucone: spłaszczanie boków vanów (max/avg po stacjach: −0.07…−0.14 na 10 autach).
745. Pickupy broni na zielono jak w oryginale i ~25 % mniejsze: materiały `pck_g_dark/mid/light/bright` +
     `pickup_green()` (kolor wg jasności materiału, `flame`/`coil` zostają własne) w `export_pickup()` (obj_200..210),
     obj_218 bez zmian (mosiądz broni aut), `pickup_cells()` 0.30 + (px/64−0.42)·0.55; renderer: `PickupSpec`
     0.30/46 i `PickupSelfLit` 0.44 dla `pck_g`; broń w dłoni (wpn_*.glb) nietknięta.
746. Boki jednościanowych wanów/busów/APC: stacje 3..n-4 biorą średnią z pięciu sąsiednich (pierwsze i ostatnie trzy
     zostają surowe) — ±1 px ditheru sztuki to był 15-stopniowy fałd na całym boku; plan IoU 0.9754 → 0.9745.
     `art_z_of_row` mapował wiersz 0 sprite'a na przód, a to jest tył — hot dog i lody stały na kabinie i były
     lustrzane; wymiary z artefaktu 88×172 (bułki ±23 px / 8.5 px, parówka 14.5 px, rożek wiersze 8..78, gałki
     76..96 / 96..120 / kapanie 127). Panel dachu 0.78 → 0.88. Props w PAINT + `forced_plan_uv()` — niosą rysunek
     ze sprite'a (arkusz to kopia lakieru, więc jasne piksele rysunku dostają sheen: bułka 255,206,60 → 140,115,97).
     15 modeli, 432 372 tris, audyty 0/0, ukryty bieg 563358 tris 0 błędów.
747. Ramię/bark bez prześwitu: `loft()` przenosi ramkę pierścienia ze stacji poprzedniej (`u·u_prev < 0` → `u = -u`),
     bo `up` przełącza się przy |d.y| = 0.9 i ramka odwracała się o pół obrotu między ostatnimi dwoma stacjami
     łuku barku — skręcone quady rękawa i skóry przecinały się (wierzchołek skóry 0.19 mm od krawędzi rękawa).
     Dodatkowo `deltoid()` opuszcza kapturek o `sh[1] − (SHIRT_PROFILE[-1][0] − 0.0006) + 0.0145·arc[0]·1.07·girth`,
     bo półka koszulki (`torso[1] + 0.072`) nie skaluje się z `height_scale`: na buildzie 2 skóra wystawała 1.6 mm
     nad koszulkę. Skan 6 póz × 6 ubrań × 24 widoków: ped_000 / ped_158 / ped_316 czyste (zostało 15 px szpary
     nadgarstka w skoku). 34 156 tris, wierzchołki na swoich miejscach.

749. Pytanie o culling w widoku 3D: już jest — świat per batch (GL: test 8 narożników pudełka o 5 płaszczyzn kamery;
     Vulkan: najpierw sfera, potem pudełko): na `tp 90 96` w kadrze 4164 z 9817 batchy (5653 odrzuconych), modelki w
     passie koloru testem sfery (za kamerą `zf < -rad`), kastery w passach głębi po pudełku światła / zasięgu latarni;
     tylko karty sprite (97) nie mają testu frustum w passie koloru. Mapa trzymana jest raz jako statyczne bufory
     wierzchołków, nie „na ramkę". Zmiana tej tury: `GpuMesh::Look` + `ComputeGpuLook` — wygląd materiału (spec,
     shininess, matKind, metal, selfLit, flagi beacon/glow/glass/bumper/wheel/planPaint/pickup/grime, sloty kolorów)
     liczony raz na mesh w `BuildModel` zamiast ~25 strstr na mesh na przejście. Weryfikacja: zrzut uniformów
     (`REG2_3D_LOOKDBG`) stary vs nowy build — 528 par (model, mesh), 0 różnic. Pomiar (`REG2_3D_MESHTIME`, pass
     koloru ~2100–2300 mesh): materiał 0.150 → 0.045 ms, pętla meshy 0.61 → 0.42 ms, cały `Draw()` 0.68–0.78 →
     0.47–0.51 ms (~0.45 ms/ramkę przez 3 przejścia, Vulkan i GL). Zostaje: pominięcie uniformów fragmentu w passach
     głębi (gałąź cienia czyta tylko `uFade`/`uHasTexture`/`uSheet`) i księgowość `KeepUniform`/`CaptureModelDraw`.
751. Beetle 008/038 (najniższe z nie-wraków): błotniki i kopuła czytają własne wiersze sprite'a — `outline_at(z)`
     (`outline_half_at`, fallback `half_width_at`), `fender_at(z)` daje każdej stacji własny środek i pół-szerokość
     (zewnętrzna krawędź na obrysie, wewnętrzna wewnątrz kopuły), `loft_dome(..., centre_of=z→x)` dla ruchomej linii
     środka (ring, przycięcie łuku z interpolowanym środkiem, czapki), `outline_extent` chodzi po `outline_at`,
     reflektor na `wing_x(z)`. Kopuła: `half_at` z `outline_half_at` + 6 pierścieni na granicach wierszy sztuki z
     każdego końca. Big Bug 0.9585 → 0.9773, Bug 0.9783 → 0.9855, średnia floty 0.9745 → 0.9748, 434 140 tris,
     audyty 0/0, ukryty bieg 565126 tris 0 błędów.

742. Domyślne: HUD STYLE NEW i CONTROLS HYBRID (`ScreenDefault`, `ApplyStyle`, jednorazowa migracja
     `MigrateDefaults` ze znacznikiem `port_defaults_742`). Jedna czerwona belka tytułu na każdej stronie menu:
     `title_bar.hpp` (wiersze 9..44, x 15..640, zaokrąglony lewy koniec r 17.5, kolor 0xBD0818, tytuł (35,11));
     `PortFrontend::Page` (`TitleBarPage`) czerni pas 0..48 w rozciągniętym tle i rysuje belkę w mapie strony dla
     stron portu i oryginalnych z belką w sztuce (2_*.tga, tabele wyników); `DrawPageHeader` w pauzie rysuje ten sam
     pas + belkę + tytuł czcionką tytułu frontendu (`PortMenu::DrawPageTitle`), logo GTA2 na końcu belki.
735. Fork PR #59 scalony („3D view: the city is closed wherever it can be seen from the street”): jedno prawo
     `hidden_faces` zamiast pięciu rodzajów — zalewanie powietrza widocznego z ulicy (w bok i w dół, nie w górę)
     i domykanie tego, z czym się styka bez ściany: `gap:wall` (kafel z `facade_tile`), `gap:ceiling` (`ceiling_tile`)
     i `bridge:road` (`floor_lid_tile`). Nie przechodzi przez ściany, wieka i skosy, nie wchodzi do domu ani w kostkę
     bez pomalowanego gruntu, chyba że prowadzi tam ulica/tor bez kafla (do 12 kratek od dróg) i nic nie blokuje
     kolizją. Wszystkie mapy 94 054 → 57 159 wierszy. Dołożony jeden przebieg `under_deck_floors`: pusta kostka pod
     sufitem z jezdni (bez wieka, bez ścian, bez strzałek w skosie — bil 113..121 × 141..148 pod rampą) dostaje
     grunt tylko na obrzeżu grupy (3 kratki od pomalowanej podłogi albo od komórki wypełnionej przez zalewanie).
     17 map 67 627 (gap:wall 13 660 / gap:ceiling 27 499 / bridge:road 26 468): bil 5 060 (było 3 447), ste 7 336,
     wil 7 138, lorne2e 19 370 (było 58 412). bil 5060 of 5060 (0 skipped), tris 356 143 → 359 369; czarna wstęga pod
     rampą zniknęła (pick 116 146 tile 259 z 2.00), spód mostu nad pasem 115..118 jest.
753. Animacje + twarze: głowa w biegu podniesiona (Neck2/Neck/Head biorą lean z powrotem: +0.10/+0.20/+0.10·run,
     +0.02/+0.03/+0.01·attack; pitch głowy w biegu 26–28° → 3–5°, w biegu z celowaniem 33.5° → 7.2°, w celowaniu
     6.3° → 2.8°); `kTwoHandCarry`/`kTwoHandAim` przeliczone (carry yaw 10.9° → 0°, cant 72.9° → 77.9°, podpora
     11.4 → 1.9 mm; aim cant 87.4° → 90°, yaw 1.5° → 0°, podpora 9.1 → 5.0 mm); kopnięcia strzału zależne od broni
     (shotgun ×1.30, rocket ×1.50, clamp 1.0 → 1.4: przyrost lufy 19.0° pistolet / 25.4° shotgun / 27.6° rocket /
     6.1° SMG). Twarze: grzbiet brwiowy szerszy i mocniejszy (0.66+0.34, 0.072), broda do przodu (0.044 → 0.058,
     muzzle 0.016 → 0.020), nos szerszy (nose_w 0.86 → 1.04, depth 0.72 → 0.70). Pęd 34 156 tris bez zmian.

754. Ogień palącego się samochodu zostaje na samochodzie na rampie: `Object::UpdateMovementAndEffects` (przypadek
     `car_2`, `Source/Object_5C.cpp`) bierze wysokość sprite'a samochodu (`pSprite->mZpos`) zamiast
     `Car::GetZPos()` (`CarPhysics::ComputeZPosition` dodaje cały blok, gdy auto się wznosi — sztuczka warstw
     widoku 2D). Cząstki ognia na zboczu: +0.80..+1.01 nad autem → −0.20..0.00. Przełączniki `REG2_3D_TESTCARFIRE`,
     `REG2_3D_FIREDBG`.
755–757. PR-y forka #56–#58 scalone (#56 `5d7915cde`, #57 `63845169c`, #58 `a82accb3c`), #59 był już w `main` jako t735
     (`d26aba3c5` + `under_deck_floors` z t734) — zamknięty komentarzem. #56: `ViewTransitionVeil()` zwraca 0 bez
     `gGame_0x40` (menu startowe nie bluruje się po zmianie 3D VIEW), `ResetLevel` czyści `sVeilAfter`. #57: ślady
     krwi/opony/buty w widoku 3D (`Tracks`/`Feet` przed wyjściem z `HideSprite`, `AddTopDownQuad` bierze naziemne
     znaczniki w 3D — +0.002 z, depth 0; `OffScreen` po odległości pod `TppActive`, `DrawGround` pomija kałuże,
     płaskie karty nie są pomijane przy oku). #58: prędkościomierz w pociągu (`Car::GetCarLinearSpeed`), w zdalnym
     aucie (`Player::GetActivePed`), w sieci (bez `bStartNetworkGame`), w HUD NEW nad nazwami (+58) i nad tekstem
     misji sięgającym narożnika. Weryfikacja: build z Vulkanem 0 błędów, `ctest` 7/8 (`test_transport` 184 pada tak
     samo na czystym `main`), ukryty bieg GL z `SPEEDTEST=150 FLASHTEST=0.5` — 57 fps, „150 KM/H” nad nazwami i
     czerwona winieta; Vulkan: 0 błędów walidacji (czarny `shot` = znane Open item 41 z t728, tak samo na `main`).
758. `reG2-3D` markery na hunkach `Source/Object_5C.cpp` ze zmianą `PtrSlot_Gone` (65201f0bf) — `upstream_report.py
     --check` znowu zielony. Konflikt `UPSTREAM-3D.md` #57 × t754 rozwiązany (oba wiersze zostają).
760. Światło naturalne: `PostHighlightRolloff` (wspólny dla GL i Vulkana, `post.frag.glsl` — miękki garb powyżej
     0.86 zachowujący barwę, `REG2_3D_TONEMAP=0` wyłącza), kolano blooma GL 0.62..0.92 → 0.86..1.0 i wzmocnienie 1.25 →
     0.85, emisja lamp w `models.frag.glsl` mieszana w kolor lampy zamiast dodawana (znak taksówki i klosze nie
     wypalają się na biało), `sunLobe` lakieru 24°/1.15 → 64°/0.90. Pomiary: GL niebo ≥250 12.4 % → 0.2 %, >250 1.37 % →
     0.00 %, >210 4.83 % → 0.61 %; Vulkan >210 0.48 % → 0.18 %, >250 0.04 % → 0 %.
761. Trzybryłowe nadwozia (car/sports/compact/limo) na własnych wierszach sprite'a: `DENSE_OUTLINE` obejmuje też te
     rodzaje; `smoothed`/`straight_side` nadal prostują bok (cap 0.5 px), a detale pytają o własną flankę kadłuba.
     Wyłączone na 25 stacji (`STATION_ONLY` += 33, 36, 45, 46, 57, 62, 83) — na wierszach ich drzwi lub detal nosa
     przecinał własną karoserię (`--intersect`); potencjał: 033 0.9649→0.9776, 046 0.9790→0.9863 itd. Średnia floty
     0.9748 → 0.9763, 30 aut lepiej, 4 minimalnie gorzej (Taxi −0.0014), trójkąty 434 140 → 432 429, audyty 0/0, ukryty
     bieg 563 415 tris 0 błędów. Odrzucone: wycinanie zatok wraków po obrysie twarzy (chełstwo w 3D albo brak zysku).
762. Stopy na chodniku: podeszwa buta sięgała −0.0196 w ramie riga, a renderer stawia ciało początkiem na jezdni
     (models.vert.glsl: obrót leżącego ciała wokół y = 0) — 22% buta pod drogą, a rysowana wysokość to 95.6%
     długości sprite'a. `ped_spec.json` dostaje `ground_lift: 0.0196`; `build_ped.py` podnosi siatkę i kości,
     `build_weapon.py` dokłada `PED_LIFT` do `wpn_*.glb` (pickupy bez zmian), `SUPPORT_POSED_LIFTED` w kontroli
     podpory; bbox −0.0196..0.3839 → 0..0.4035. Twarz: linia rzęs na górnej powiece (materiał włosów, +168 tris)
     i ucho z antyhelicą + płatkiem (+232 tris). Pęd 34 156 → 34 556 tris.
763. Belka tytułowa do krawędzi ekranu: `title_bar.hpp` liczy margines z szerokości ramki (`kMargin × frameWidth/640`,
     `LeftAt(y, frameLeft, frameWidth)`), a `PortFrontend::Page` i `DrawPageHeader` rysują belkę od zaokrąglonego
     lewego końca do prawej krawędzi ekranu (front i pauza; 4:3 bez zmian). Dźwięk wstrzymany na czas obrazka
     ładowania: `port_HoldAudio(bool)` (`sAudioHeld` w `miles.cpp`) — `PortLoading::Begin` wstrzymuje, a
     `PortLoading::AfterFlip()` (z `Vid_FlipBuffers`) puszcza z pierwszym kadrem gry po `Finish` (po wypieku świata
     3D), z rampą 25 ms i wyzerowanym `sMixedUntil`; `Ramp` wchodzi od zera, więc start próbki/strumienia nie
     trzaska (7.5 ms). Zmierzone 2400×1080: belka do x = 2399 na wszystkich stronach; przechwyt audio 1280×720:
     cisza 3.89–5.59 s, log `Audio: mix released with the first game frame`, pierwszy milisekundowy szczyt 0.0029.
764. Brody: broda pełna (3) i zarost (4) mają teraz ukośną linię brody (per-row `t0` / a0 od 0.58 do 1.30 — kącik
     ust → bokobrody) zamiast prostokątnej łaty; kozia bródka to łata na brodzie (hood ±0.60) a nie kulka; kolor
     zarostu w podglądzie = mieszanka renderera; `ped_beard_4_f3..7` dostały własny MATERIAL_BASE. Fryzura
     `ped_hair_9` (HAIR_RECEDE) z zakolami: `hairline(0.0130, 0.0208, …)` + kosmyk na środku czoła; domyślna dla
     bohatera. Twarze: `blend_face` → 8 kształtów (0..2 bez zmian + 5 mieszanek), materiały `_f0..7`, renderer
     `_f0..7`, hashe `% 8` (twarz) i `% 10` (włosy). Pęd 34 556 → 42 013 tris (80 materiałów).
765. Spritescan: podział szyby z artu łagodniej (`_split_post` kontrast 0.25 → 0.16, pasek 7.5 → 9 %), fallback dla
     pasm syntetycznych po udziale szkła (`_band_glass_share` ≥ 0.18) → 7 nowych splitów (001, 002, 011, 016, 033,
     038, 060); `_rear_band_from_glass` mierzy tylną szybę z artu: Stinger 046 83..86 → 84..95 z podziałem
     (`rw_split` dopuszczony dla bubble), 053 94..98 → 98..114. Garbage 021: skrzynia na ramie (`cargo_bottom`
     26 %), wywrotka z tyłu (pokład niżej o 52 % wysokości, ściany + klapa) → 5 256 tris. `BuildCarSheet`: flanki
     w lakierze (`REG2_3D_CARFLANK`, chroma malowania), 467 texeli na sprite 44. Flota: 0 flag, plan 0.9763,
     433 311 tris.
766. Audyt modeli broni (bez zmian w modelach): IoU sylwetki `wpn_0..10` vs ikony HUD (pełna maska, płótno z
     marginesem, skala mm/px buildera) — 0.83, 0.80, 0.86, 0.78, 0.64, 0.68, 0.82, 0.85, 0.87, 0.72, n/d; rozmiary
     zgodne z ikonami (best scale ×0.99–1.01), molotow/granat o 1/3 węższe celowo (kanał dłoni). Lista do poprawy:
     wpn_9 (grip/well/tył 1 px), wpn_6 (o 1 px za wysoko, kolba 2 px), wpn_3 (tłumik/emiter za chudy), wpn_1
     (góra 1 px), wpn_4/5 (+2 mm szerokości), wpn_0 (iglica/beavertail 3 px), wpn_7 (końcówka/cewka), wpn_8 (zbiornik),
     wpn_2 (rurka 1 px, 8 tri zapasu); zdrowe: open/inverted/degenerate 0, luki SUPPORT 0.06–1.95 mm, brak
     widocznych twarzy współpłaszczyznowych. Arkusz: `/mnt/Storage/Games/GTA 2/tmp/weapon_icon_fit.png`.
767. Parytet oświetlenia OpenGL z Vulkanem: audyt `#ifdef REG2_VK_UNIFORMS` (ambient GI z wypieczoną widocznością nieba,
     bounce i shadow fill lamp, bounce słońca, miękkie stopniowane cienie, garb 0.80) i jedno waga runtime `uVkLook`
     w `core.glsl`/`lighting.glsl` (`REG2_GL_VKLOOK` w `VersionHeader`, `REG2_GL_WORLD` tylko dla programu świata — czyta
     `uAoUp.g`; Vulkan zwija do 1.0, widok top-down do 0.0), `LightUniforms::mVkLook` + `REG2_3D_GLVK` (domyślnie 1).
     Ten sam kadr z obu backendów (`REG2_3D_VULKANBOTH=1`): średnie |diff| GL vs Vulkan 5.28 → 1.23 (południe), 5.01 →
     1.00 (zmierzch), 5.80 → 0.31 (noc); koszt w szumie ±0.3 ms (23.77 vs 23.81 i 24.28 vs 24.02 ms okresu). Zostaje:
     bloom GL (16 próbek) vs wypełnienie GI Vulkana (8) w passie post.
768. Niebo idzie za godziną: `WeatherSky()` (pass3d) tintuje paletę pogody odcieniem zegara (z `sSun.mSky`,
     neutralnie w południe, ciepło o zmierzchu, chłodno w nocy; horyzont całość, zenit 30%, mniej pod chmurami) i liczy
     jasność od pełnego dnia (0.5433 zamiast 0.42 z clampem — równy zanik od 18:00); `EffectiveSun`, GL i Vulkan czytają
     to samo; `sky.frag.glsl`: horyzont ciepły ku słońcu / chłodny z drugiej strony, głębszy zenit po zmroku, chmury
     złote od strony słońca i fioletowe z dala (`duskLit`), tarcza i blask słońca bursztynowe, srebrna obwódka mocniejsza
     o zmierzchu; przejścia: preset pogody to smoothstep 3 s odporny na fps (było 12%/klatkę), auto resetuje rampę,
     easing słońca `1−exp(−dt/0.067)`/s (było 0.22/klatkę), `FogLikelihood`/`StormLikelihood` gładkie dzwony godziny
     (`HourDistance`, mgła 2:00, burza 18:00; `Phase()` usunięte). Pomiar: clear→overcast ~4 s bez szarpnięcia, h 12
     bez zmian, GL vs `vksky` o zmierzchu gain 0.998, korelacja 0.988/0.990/0.987, 55–59 fps. Zostaje: Android,
     krzywa dnia (1 do 18:00, noc od 20:00) bez zmian.

769. Przejazd pod mostem w bil (114..119 x 149..157) zamknięty od północy: ściana to własna południowa ściana rampy
     (113..121 x 141..148 na poziomie 2) — `hidden_faces` dokłada `ramp_side` (bok rampy, którego skos sięga sufitu
     piętra, a sąsiednie piętro jest otwarte i nikt tam nie malował kafla): bil 115..118 x 148 poziom 2 `bottom`,
     kafle 52/52/310/310 z `facade_tile`. Ziemia pod rampą (58 pustych kostek) zniknęła — `deck_ceiling_above` bierze
     tylko płaski dach (rampa jest bryłą od podłogi piętra do skosu, podłoga pod nią jest w środku klina).
     `slope_info` i `RampCornerHeights` czytały tabelę skosów odwrotnie (`lvl = 7 - (idx-9)%8`; `gGmpSlopes` idzie od
     najniższego stopnia: wpis 9 = (1,8,7), z 0..1/8) — poprawione w obu. Fille nie są już wypychane o 0,02, gdy
     mapa tej ściany nie rysuje (tylko gdy zakrywają własną ścianę mapy) — koniec prześwitów na krawędziach.
     17 map 67 627 → 64 287 (`gap:wall` 15 907, `gap:ceiling` 27 386, `bridge:road` 25 194), bil 4 398 (było 5 060);
     ukryty bieg: `4398 of 4398 faces painted`, w grze otwór zasłonięty ścianą 52/310, pas chodnika za nią zniknął.
770. Menu pauzy bez czerwonej belki: `DrawPageHeader` w `pause_menu_gta2.cpp` rysuje już tylko tytuł strony
     (`PortMenu::DrawPageTitle` na `kTitleX`/`kTitleY`) i logo GTA2 na tle — bez czarnego pasa i belki. Strony
     frontendu (belka do krawędzi ekranu) bez zmian.
- 771: remaining libraries — libarchive 3.8.12 (versions.sh + all scripts, deps-mingw64 and deps-android rebuilt),
  Android AGP 9.5.3 (Variant API source dirs, `tasks.register`), Gradle 9.9.4 (wrapper properties, jar kept), NDK
  30.0.16248370; Linux, Windows and Android builds green, workflows re-linted, nothing dispatched.
772. Pick-upy: gęste wiersze cofnięte (falowały boki — decyzja użytkownika), zamiast tego stacje 3..n-4 wzięte jako
     najszersza z nich (`kind == "pickup"`, nie wrak) → proste, smukłe boki; plan 041 0.9707 → 0.964, 069 0.9571 →
     0.947, średnia floty 0.9763 → 0.9761, 432 865 tris. Główka skrzyni pick-upa ma teraz grubość (`head_t`), więc
     znika szachownica z-fight w modelsheet; żebra podłogi mieszczą się w najwęższej ściance na swojej długości.
- 773: Android draw-call diet — world clusters 64 cells + far cut 120 cells (`uFogFar` fog fade), a 100-cell model
  reach, 30 fps adaptive scale window (32/24 ms, aim 26) and an unsharp mask in the upscale; release signing
  (`tools/android-sign.sh keygen|sign|info`, keystore.properties read by Gradle, signed APK from build-release.sh).
- 774: MAP w menu pauzy w pełnej rozdzielczości lidów: `kTexelsPerBlock` 4 → 16 na desktopie (mapa i stylizowana
  4096×4096, 8 na Androidzie, 2 na 3DS), pas krawędzi terytorium = ćwierć bloku (`kTurfEdge`); mapa HUD (minimapa)
  odcięta na własne 4 texele/blok (`kScreenTexelsPerBlock`), więc bez zmian. `BuildMap` 35 ms, `ReadyScreen` 54 ms,
  `BuildStyled` 44 ms; RSS 485 → 610 MB.
- 775: old libraries removed from build/tools (old dl archives, NDK 29, build-tools 35/36, platform 36, cmake 3.31.6,
  Gradle 8.14.8 + AGP 8.13.2 caches, b_deps-android, stale cxx caches; llvm-mingw-win 20261215); Android now compiles
  on platform 37.2 / build-tools 37.0.0 / CMake 4.4.5 (compileSdk 37.2, targetSdk 36 kept); clean Android build green.
- 776: Android launcher name reG2 -> reG23D (`strings.xml` app_name; applicationId unchanged; APK rebuilt and badging checked).
777. Lakier na planie arkusza samochodu (`BuildCarSheet`): texel klasy „paint” (mapa klas, waga G) dostaje płaski
     lakier `paintRgb` × clamp(ratio, 0.84..1.16) mieszany smoothstepem wagi, waga próbkowana bilinearnie
     (`SheetBilinearChannel`, koniec 4x4-bloków) — paski, szkło, chrom, lampy i linie drzwi zostają pikselami
     artu. `REG2_3D_CARPLANLAC=0` wraca do starego wariantu. 37.4 % texeli planu zmienionych, szorstkość planu
     4.32 → 4.21; A/B w grze na Stingerze i Cop Carze: 1.66 średniej różnicy (lakier był już prawie płaski).
     Plan floty 0.9761 (pozostałe luki = dziury w alfie sprite'ów: 071/070/081/078/061 — zmierzone).
775. Celowanie w 3D: asysta (`ResolveAimedPed`) — agresorzy, potem uzbrojeni, na końcu reszta, promień celownika z
     pionem (0.26 rad) i czystą linią (`AimLineClear`), celownik na zablokowanym ciele (`TppAimTarget`), `TppAimYaw` w
     `Aim`/`FreeAimAngle`/`PedControls`; strzały w ciało na innym poziomie (`VerticalAssist` z `Weapon::spawn_bullet` →
     `HandlePedObjectHit`). Zoom pod prawym przyciskiem myszy (`sZoom`: dłuższe wysięgnik + węższa soczewka ×
     `1+0.75·sZoom`); `REG2_3D_NOAIMASSIST`, `REG2_3D_NOZOOM`, API `aim`, `state zoom=`, `mouse … rdown|rup`.
- 778: mapa w menu pauzy z geometrii świata 3D zamiast lidów: `PortWorld3D::MapTriangle`/`MapTriangleCount`/`MapTriangleAt`
  (`port/3D/worldmap3d.hpp`, `world3d.cpp` — trójkąty z `sPickTris`), `PortFrame3D::TilePixels` (`frame3d.hpp/.cpp`),
  `PortMinimap::BuildWorldMap()` (`minimap_data.cpp`) po `BakeWorld` (raz na poziom): rzut z góry trójkątów do góry
  (lidy, skosy, diagonalne, częściowe, fille), od najniższego, texele cut-outów mieszają z warstwą pod spodem. 166 881
  z 358 045 trójkątów, 563 kafle, ~540 ms; żuraw (32,93) to ćwierćblokowy maszt (0xF4), kwadraty cieni zniknęły; fallback:
  mapa lidów z `BuildMap` (kompozycja `sTileCover`, miękki cień z `heightBetween`).
779. Tryb celowania w 3D: kontrolka AIM (19) — na padzie LT, drugi klawisz prawy przycisk myszy (`port_AimHeld`,
     `port_AimPadHeld`, LT zabrane LOOK AROUND; `TppAiming`), celownik widoczny tylko w trybie celowania, nowy
     celownik GTA III + opcja RETICLE (`port_reticle`, domyślnie GTA III), asysta tylko na padzie i w celowaniu,
     zasięg 10 komórek, stożek 0.20 rad, linia bez ścian (krok 0.05, promień 0.06), lead (prędkość celu × czas lotu
     kuli, max 2.5), kamera celowania: wysięgnik −22 %, soczewka −16 %, 0.13 na prawe ramię, sztywny follow 18 ms,
     wejście 0.04 s / wyjście 0.09 s.

780. Sufit z `gap:ceiling` przestał świecić nad ciemnymi ścianami: w bil 43..45 × 100 poziom 3 kafel 165 (cegła
     korytarza) był 2× jaśniejszy od ścian (40.7/29.9/18.6 vs 21.5/17.5/13.3). Trzy przyczyny: `SceneFaceShade`
     dawał 1.0 każdemu poziomemu licu (`abs(normal.z) > 0.2`, reguła z t651 pisana pod lidy) — także sufitowi, choć
     mapa go nie rysuje; bake brał shade z normalnej (poziome → 1.0), więc fill nie mógł nieść koloru ściany, której
     przedłuża; `SceneOcclusion` próbkował wolumen AO „w górę" tylko dla `n.z > 0`, więc sufit miał ao = 1.0.
     Teraz: nowa kolumna `shade` w CSV (grupa `MapRenderer::set_shading_lev`: 0 -x, 1 +x, 2 +y, 3 -y, 4 lid) —
     `ceiling_tile` zwraca ją razem z kaflą, loader bake'u przekazuje `-(grupa+1)` do `CaptureTriangle`
     (`kBakeShadeFromNormal` = brak), `SceneFaceShade` unshaded tylko dla `normal.z > 0.2`, a AO „w górę" liczone
     też dla lic zwróconych w dół. Pomiar: sufit 22.7/16.7/10.4 kontra ściany 21.5/17.4/13.3 i 17.0/13.8/10.5
     (1.06×, było 1.91×); ulice, dachy i ściany bez zmian; 17 map bez zmian liczby rzędów (64 287).

781. Stinger (46, `bubble`) przemodelowany: zamiast stożka kończącego się 26 mm nad klapą (ostra warga z tyłu
     kokpitu) dziewięć stacji `tail_frac`/`tail_station` — linia dachu schodzi `rake(t)` do wysokości pokrywy
     minus 6 mm i ostatni pierścień jest schowany pod klapą; plan trzyma pas tylnej szyby ze sprite'a
     (`rear_band.half_rear` 0.541) i dopiero potem zwęża się do grzbietu — szyba tylna w rzędzie 95 z połową
     0.0743 → 0.1224 (art 0.127). Drzwi wchodzą w ścianę kabiny (`cabin_material`: `band >= 0` i `abs(n.x) > 0.50`
     → `DOOR_FIRST + n`), więc panel drzwi idzie od progu do górnej krawędzi okna (y 0.063..0.281) i niesie swoją
     szybę; korona dachu zostaje lakierem. `bubble_arch` (szersza linia w połowie wysokości, gdy korona stacji
     spadła do pasa) usuwa igłowe trójkąty w ogonie. Listwy błotników (`arch_lip_ring`, wspólne dla
     `arch_lip_faces`/`arch_lip_width`): grzbiet listwy (12.8 mm) schodzi do `offset * 1.25` (5 mm) na
     `ARCH_LIP_END_TAPER = 0.45` rad przy obu końcach pierścienia — koniec z otwartymi „uszami" na błotnikach;
     pierścienie 3.6/6.4 mm bez zmian, promienie pełne (bez igieł). Pomiar: 53 z 83 modeli przebudowane, carcheck
     83 / 0, plan 0.9755 → 0.9755 bez strat, `--intersect` 0, `--overlaps` 335 (bez zmian), `--doors` czysto,
     `test_build_car.py` przechodzi dla 001 i 046.
782. Celownik GTA III jako kółko z kropką (`port_DrawGta3Reticle`: pierścień r 17.5 px, kropka 1.8 px, ciemna otoczka);
     asysta lepiąca (`kAimKeepAngle` 0.34, `kAimKeepRange` 13, lepsza klasa w stożku przejmuje) i wygładzony punkt
     locka (`kAimLockEaseTau` 0.08 s); prawa gałka pada w 3D tylko obraca widok jak mysz — postać obraca się do widoku
     przy ataku/celowaniu i do kierunku marszu (`Aim`, branch TPP bez ax/ay).
- 783: mapa w menu pauzy o połowę mniejsza: `kTexelsPerBlock` 16 → 8 na desktopie (2048×2048, 4 na Androidzie, 2 na
  3DS) — dwa obrazy 4096² to 134 MB RAM, dwa 2048² to 34 MB; RSS po wczytaniu poziomu 540 → 488 MB, z otwartym MAP
  607 → 503 MB, `BuildWorldMap` 517 → 167 ms (`BuildStyled` ~4× szybszy). Najbliższe przybliżenie (20 bloków w pionie)
  jest miększe (~5 px na texel mapy).
784. Dłonie: kciuk na wewnętrznej ściance dłoni zamiast pręta przez jej grubość (`THUMB` w `build_ped.py`, kości
     `Thumb1` 0.0580/0.1754/−0.0040 i `Thumb2` 0.0625/0.1699/−0.0050 w `peds.py`), cztery palce o własnych długościach
     i grubościach (`finger_profile`, `FINGERS`: mały 0.80/0.88), kostki dłoni jako cztery kopułki nad nasadami palców
     (rurka siedziała w środku dłoni i nie była widoczna), zaokrąglony koniec dłoni (dwa dodatkowe pierścienie
     `PALM`), poduszka thenaru pod nowym korzeniem kciuka; otwieranie kciuka 0.35/0.25 rad o x i 0.42 rad o z
     (`JointPose`, `pedpose.py`), `dump_spec` zapisuje `ground_lift`. Pojedynczy model peda 42 013 → 42 741 tris.
- 785: audyt wydajności (CPU/GPU/RAM) i wstępny plan — dokument `AUDIT-OPT.md`. Pomiar (bil, 44.5 102, TPP, dist 4,
   2560×1440): OpenGL 9,35 ms CPU/klatkę dzień i 15,1 noc (`[prof]` passes 11,6–12,0: models 4,3–4,7, lamp shadows
   3,6–3,8 nocą, near shadow 1,7–2,0, reflection 1,3–1,5, world 0,5; 1895 batchy, 3026–5098 drawów); Vulkan GPU
   2,1/2,6 ms, CPU 4,96 ms; RSS 518 MB (`heap` 281 MB: kopie CPU świata ~117 MB); VRAM cienie 604 MB (2×8192² +
   4096²). Plan: etap 0 przyrządy (`REG2_3D_MEM`), etap 1 RAM bez zmiany obrazu (`VulkanRetain` tylko przy
   Vulkanie −89 MB, `sPickTris` 28,6 MB po `BuildWorldMap`, GL VBO/kafle nieużywane w Vulkanie −106 MB VRAM, mapka
   jedna −17 MB, hash sprite'ów), etap 2 CPU (stagger lamp + indeks klastrowy, draw calls modeli, odbicie 1/2,
   fence), etap 3 GPU (niebo po geometrii, sort front-to-back, cień chmur jako tekstura, A/B 8192→4096), etap 4
   pauza/minimalizacja. Kodu gry nie zmieniano.
- 786: release readiness audit (read-only): flow release.yml -> tag -> port.yml -> packages/flatpak/macos/android/signed release; blocker: zero Actions secrets (android release needs the four ANDROID_KEYSTORE_* secrets, else release job is skipped); tag push alone triggers nothing; pins/scripts/workflows consistent; leftover draft release from 2026-12-19 noted.
- 787: vany przeprojektowane na furgony z maską w stylu Opel Blitz: profil `van` dostaje `bonnet` 0.16 /
     `bonnet_top` 0.55 / `rake` 0.215, a `rakes`/`bonnet` buduje `build_onebox` z własnych rzędów sprite'a
     (`windscreen[0]`, `roof[0]` / `art_h`, z clampem 0.11..0.22 / +0.04..0.28); szyba jest więc mniejsza i —
     po dopisaniu 11 vanów do `SPLIT_SCREENS` — dzielona na dwie szyby z lakierowanym słupkiem (post no → yes).
     Szerokość szyby dla vana 0.74·0.90 = 0.67 połowy karoserii. Nowy `add_van_nose` (rama chromowana
     `add_front_ring`, ciemna płyta `rrect_face_fan`, 4..8 chromowanych listew przyciętych do zaokrąglonych
     narożników, okrągłe reflektory z chromowanym pierścieniem i `lamp_dome(..., sides=14)`, kierunkowskazy pod
     nimi, tablica na zderzaku) zastępuje płaską płytę grilla; lusterka na przednim narożniku kabiny. Pomiar:
     12 modeli, 60 200 → 66 590 trójkątów, carcheck 83 / 0, plan 0.9755 → 0.9755, `--intersect` 0, `--overlaps`
     343 (+8), `--doubles` 0, w grze 139 modeli / 0 błędów.
- 788: optymalizacje z audytu (t785) — RAM −101 MB (RSS 513 → 412 MB): `sVulkanRetain = vulkanOn` (kopie CPU
   świata tylko dla Vulkanu, `ReleaseRetained` + przebudowa przy zmianie RENDERER), `PickTriangle` 80 → 40 B
   (14.3 MB), hash sprite'ów (`sSpriteIndex`); nocne `lamp shadows` 3.6–4.1 → 0.63–0.75 ms i CPU/klatkę
   14.84 → 10.78 ms (stagger `VKLAMPPERIOD` także na ścieżce GL); niebo rysowane po świecie z testem głębi
   (`DrawSky`, Vulkan `sky+world` GPU 2.3 → 1.3 ms); pauza pomija całą klatkę 3D (CPU 493 → 93 ms/s,
   `REG2_3D_NOPAUSESKIP=1`); obraz identyczny (A/B zrzuty 0.02/255).
- 789: Medicar (34) przerobiony na autokarową karetkę w stylu Cadillaca 1959: podwójne reflektory
  (`add_van_nose(..., twin_lamp=True)` — para z każdej strony, mniejsza lampa w chromowanym pierścieniu),
  chromowane zderzaki (`bumper_finish`), niższa buda (`height` 0.92 → 0.86), chromowane relingi dachu (dwa
  `poly_tube` na płytkach `add_roof_pad`, `x = ±0.60 roof_half`) i chromowana listwa boczna (`add_rocker_strip`,
  `base + 0.38` wysokości, 14 mm, 24 kroki, przerwana na błotnikach); `add_roof_pad` (nowy) — płytka o spodzie
  wziętym z korony dachu i poziomej górze; `add_roof_extras` ma gałąź `medicar` zamiast belki policji: dwa czerwone
  koguty + chromowany sygnał między nimi + dwa bursztynowe narożne z tyłu dachu. Płetwy z tyłu zbudowane i
  usunięte na życzenie użytkownika. Pomiar: 6 229 trójkątów, carcheck 83/0, 34 plan 0.9883 → 0.985,
  `--intersect` 0, `--overlaps` 343, w buildzie floty zmienia się tylko `car_034.glb`.
790. Tryb spoczynku trzymanej broni: tryb celowania (AIM, t779) podnosi broń do celowania nawet bez spustu
     (`attack = 1` gdy `TppAiming()`, flamethrower czyta własną flagę `firing`), puszczenie AIM spuszcza broń do
     postawy spoczynku — ramię prawie proste, pistolet przy udzie skierowany w drogę (JointPose: bark 0.26 → 0.12,
     łokieć 0.62 → 0.32, oddech 0.018/0.015, wolna ręka macha w 80 %), a celowanie dodaje postawę strzelecką: stopy
     0.052 → 0.118 jednostek modelu, lewa wysunięta, prawa cofnięta, kolana +0.11, miednica 0.005 niżej, wygasa z
     krokiem (`stance = gunAim·(1 − 0.55·amp)`). Nowy parametr `rest` w `AddPed`/`Instance::mRest`/`BuildBones`/
     `PrepareJointPose`, lustro w `pedpose.py` (`rest=`, akcje `rest1`/`rest2`), przełączniki `REG2_3D_FORCEAIM=1`
     i `REG2_3D_TESTREST=1`.
791. Przełączenie RENDERER na VULKAN w pauzie („obraz się rozjechał i przybliżył", zrzut użytkownika): cel GL
     (`mFboTex`) był przemianowywany przez upload sprite'a na 72×72 — w walce Vulkan-only (`sModelSkipGl`, t727)
     `ModelBindTexture` nie woła `glBindTexture`, a `glTexImage2D`/`glTexParameteri`/`glGenerateMipmap` w pięciu
     uploadach (`EnsureEffectTextures`, `UploadSpriteTextures` + class mapa, `SpriteTextureCrisp`, `UploadCarSheet`)
     działały na tym, co zostało związane (cel klatki po `Present`). Nowe `UploadBindTexture` (zawsze wiąże,
     zapisuje to samo śledzenie co `ModelBindTexture`) w tych pięciu miejscach. Ukryty bieg 2560×1440 MSAA 4:
     `shot` 33.19 → 33.39 (Vulkan) → 33.25 (z powrotem GL), cel zostaje 2560×1440 (był 72×72); start w Vulkanie
     33.33 → 33.25 → 33.39. Zamyka otwarty punkt 41 (czarny `shot` w trybie Vulkan-only).
- 792: Medicar — smuklejszy tył i więcej szyb po bokach: `rear_taper` dostaje dla `medicar` długi boat-tail na
  ostatnich 38 % długości (10 % nałożone na narożnikowy tuck → tył 14,5 % węższy niż środek), `body_top` opuszcza
  linię dachu o 10 % wysokości nadwozia na ostatnich 30 %, a `panes_side` dla medicara to szyby drzwi kabiny plus
  dwa stałe okna z każdej strony (t 0.555..0.725 i 0.760..0.930, lakierowany słupek między nimi) w `GLASS`; relingi
  i bursztynowe lampki narożne idą za zwężeniem (`_rail_x(z)`, nowy parametr `roof_half_at` w `add_roof_extras`).
  Pomiar: 6 321 trójkątów, 19 materiałów, plan 34 0.985 → 0.9776, średnia floty 0.9755 → 0.9754, carcheck 83/0,
  `--intersect` 0, `--overlaps` 343, w buildzie floty zmienia się tylko `car_034.glb`.
- 793: biblioteka lakieru w runtime (`port/3D/car_livery.hpp/.cpp`): skan sprite'a (k-means w chroma + log2 lum,
  scalanie odcieni, do 4 segmentów z medianową barwą, mapa piksel/płaszczyzna/detal, BFS najbliższego segmentu,
  kolory regionów bok/dach/przód/tył), `ColourAt` bilinear, `IsLiveryColour`, `SharpenDetail` (unsharp 5-tap tylko
  na detalach po Lanczosie). `BuildCarSheet` (t793): plan lakierowany segmentem własnego piksela, boki kolorem
  segmentu wiersza z rim bandu, przód/tył z wyostrzonego upscale'u z kolorem segmentu końca, dach z `mTop`;
  Medicar 62×114 → krem `0.635 0.573 0.486` (dach/maska/tył) + czerwień `0.376 0.153 0.075` (boki 0.301 0.122 0.060),
  wyostrzanie zmienia 25 013 z 444 969 texeli arkusza; przełączniki `REG2_3D_CARLIVERY=0`, `REG2_3D_CARSHARP=0`,
  `REG2_3D_CARSHARPAMT`, `REG2_3D_CARSEGDBG=1`.

- 794: Fire Truck (17) wg arkusza referencyjnego: `PLAN_ROOF_STYLES = ("fire",)` (pokład dachu nosi własny
  rysunek sprite'a — wąż/drabina, panel pomp, okrągła obudowa działa), `add_roof_extras` dla `fire` buduje
  korugowane srebrne łoże węża (płyta CHROME + 5 żeber z kolumn 27/33.5/41.5/49.5/56, odrzwia PAINT z plan-artem,
  poprzeczki CHROME), nowy `add_fire_cab_roof` stawia na dachu kabiny dwa pomarańczowe koguty (BEACON_AMBER,
  czworokątne soczewki na podstawkach `add_roof_pad`) + chromowany sygnał + wywietrznik, nowy `add_fire_nose`
  (chromowana krata z prętami między dwoma okrągłymi reflektorami), działo wodne w obudowie z arkusza (art. wiersz
  139.5 → z −0.129, chromowany pierścień + ciemna studzienka, `TURRET_PAINT`/`TURRET_CHROME`), schodkowy zderzak z
  dwoma złączami na tyle, szafki sprzętu (szwy + chromowane klamki) i drabina naziemna na boku nad tylnym
  błotnikiem; zderzaki CHROME (`bumper_finish`). Pomiar: 8 874 trójkąty (było 5 958), carcheck 83/0, plan 17
  0.966 → 0.963, średnia floty 0.9754, `--intersect` 0, `--overlaps` 343, w buildzie floty zmienia się tylko
  `car_017.glb`.
- 795: Fire Truck — koła bliżej maski (oś przednia 12 cm do przodu dla `style == "fire"`, 0.484 → 0.604 m za
  nosem; przy 8,5 cm łuk błotnika wchodził w szew kabina/skrzynia i dawał 12 par `car_paint/car_trim`), wyższa
  maska (`hood_top` 0.56 → 0.66 w `STYLE_OVERRIDES[("truck","fire")]`), mniejsza szyba (`ws_half_frac` 0.82 →
  0.68, wcięcie 16 % z obu stron rampy) i **dzielona szyba** wg sprite'a (`SPLIT_SCREENS[17]` False → True —
  skaner czyta szyby po barwie a ten sprite maluje ją prawie białą, więc pas szyby pochodzi z tabeli gry i nie ma
  maski szkła do odczytu słupka; słupek w arcie: 4 px ciemniejszy pas kolumn 40..43 z 84). Pomiar: 9 442 trójkąty,
  carcheck 83/0, plan 17 0.9634 → 0.9646, `--intersect` 0, `--overlaps` 339 (było 343), tylko `car_017.glb`.
796. Brody pieszych per kształt twarzy: `ped_beard_1..4_f0..7` (wąs, bródka, pełna broda, zarost) — 32
     materiały zamiast 4 wspólnych; `face_hair_shell` (dawne `stubble_shell`), `rows_with_rings` (rząd na każdej
     wysokości pierścienia twarzy — skóra próbkuje `sculpt_offset()` tylko tam, więc cienka powłoka między
     pierścieniami chowała się pod płaską ścianką skóry), `beard_angle`/`cheek_rows` (linia brody w x: kąt ust tej
     twarzy → skroń przy 1.52 rad) i `moustache`/`chin_band` dociągnięte do warg (`MOUTH_LIP_Y` −0.0142, dół
     brody −0.0218). Pomiar (przód głowy, 0.1 mm): skóra przed zarostem 3 213 → 60 px (twarz 1), 642 → 3 (0),
     bródka 2 581 → 0 (twarz 2), pełna broda 1 901 → 0; ped 23 570 → 27 204 ściany, 80 → 101 materiałów.
- 797: Romero (0) — smuklejszy tył kabiny jak w Stingerze: w `build_threebox` gałąź `rear_wedge` dostaje dla
  `shape == "tapered"` stożek schodzący na pokrywę bagażnika (`top = lerp(cabin_top, deck - 0.006, rake(t))`,
  spód stacji z pokrywy), 30 % za wierzchołek V z ostatnim pierścieniem schowanym pod klapą, plan zwężony do szkła
  V + słupek C (`(rw_taper_frac(z) + 0.10) * station_half_width`, ramp z szerokości dachu na pierwszych 22 %
  ogona) i 9 stacji zamiast 6. Pomiar: 4 222 → 4 348 trójkątów, carcheck 83/0 (plan 0.9795), `--intersect` 0,
  `--overlaps` 339, w buildzie floty zmienia się tylko `car_000.glb`.
797. Pamięć trybu Vulkan 3D: GL-owe cele cieni (8192² + 8192² + atlas lamp 4096² = 576 MB) nie są w nim tworzone ani
     trzymane — `SetGlShadowTargetsNeeded(!vkOnly)` w `PresentTpp`, `true` w `TopDownLighting` (widok 2D próbkuje
     mapę GL); kopie CPU świata (36 + 24 + 15 MB) zwalniane po uploadzie do Vulkanu (`MarkVulkanUploaded` /
     `VulkanWorldReady`, `malloc_trim`), metadane batchy i kafli zostają, więc cull i rysowanie działają dalej, a
     utrata cache'u Vulkanu przebudowuje poziom (`BakeWorld`). Nowy przyrząd `REG2_3D_MEM=1` (`[mem]` co 120 klatek).
     Ukryty bieg: RSS Vulkan 471–482 → 357–366 MB, VRAM w grze 5364–5761 → 4778–5090 MB, GL bez zmian; obraz vs GL
     dzień 0.18/255, noc 0.05, 2D 0.13; przełączanie RENDERER w obie strony bez błędów.
- 798: Romero (0) — tył kabiny jako stożek, nie namiot z płaską pokrywą: `greenhouse_section(..., round_frac=0.0)`
  (promień krawędzi `h·0.18` → `h·0.80`, łuk na całą pozostałą szerokość `rail_w`, próbki ze ściany na łuk, liczba
  punktów bez zmian — loft dopasowuje pierścienie wierzchołek w wierzchołek), `cabin_section_at` podaje
  `round_frac = cone_t(z)` i `crown = cabin_crown * (1 - ct)`, `cabin_top_scale_at` zamyka płaską pokrywę
  (`lerp(ts, 0.16, cone_t)`); plan to jedna gładka krzywa `hypot(full0 * (1 - t)**1.30, tip)` (koniec igły 0.0235
  i załamania V zniknęły, 15 stacji zamiast 9), szyba tylna `wide=True` (krawędź to najszersza linia przekroju,
  nie brzeg pokrywy; podział i słupek C bez zmian). Pomiar: 4 348 → 4 822 trójkąty, carcheck 83/0 (plan 0.980,
  słupek tak), `--intersect` 0, `--overlaps` 339, `--doubles` 0, slivers car_paint 265 → 147 / car_glass 24 → 57,
  w buildzie floty zmienia się tylko `car_000.glb`; ukryty bieg 139 modeli / 629 262 trójkąty / 0 błędów.
- 799: biblioteka lakieru pojazdów (runtime) — skaner w HSV (`LiveryDistance`, `ChromaVecDistance`), plamy
  odbicia światła wycinane z lakieru (`IsHighlightOf` — test na linii kolor→biel, pass składania kroków połysku
  i cienia, odrzucanie segmentów < 12 %), kolor segmentu jako przycięty szczyt histogramu luminancji ważony
  nasyceniem (mediana ważona nasyceniem); flanka = jeden równy lakier segmentu boku (pasmo krawędzi nieczytane w
  trybie livery), plan i końce zachowują wyostrzone detale; taxi — dach czyta plan (`PLAN_ROOF_STYLES =
  ("fire","taxi")`, przebudowane `car_051.glb` / `car_056.glb`), kratka zostaje. Skan floty: 43/14/1 segmenty
  (27 sprites), Cop Car 58×64 i bus 60×104 3 → 2 segmenty. `REG2_3D_TESTSKINREMAP=0` wybiera `GetRemappedTexture`.
800. Brody sprawdzone (t796 — bez prześwitów skóry na żadnej z 8 twarzy); linia brody na policzku wygięta
     (`cheek_rows`: `t²(3−2t)` przed interpolacją x — z kąta ust prawie pionowo, łukiem przez policzek do baków;
     broda pełna i zarost 4). NPC spogląda za graczem: `HideSprite` liczy kierunek do gracza (do 4 kratek, ±1.05 rad
     od własnego zwrotu, skala z odległością 1→0.45, easing 6.5/s) i podaje nowy parametr `look` przez `AddPed` /
     `Instance::mLook` / `BuildBones` / `PrepareJointPose` (`lookYaw = −look`) do `JointPose` (Neck2 0.20, Neck 0.30,
     Head 0.50); lustro w `pedpose.py`, przełącznik `REG2_3D_TESTLOOK=<rad>`; ped 50 009 tris.
- 801: Romero (0) — boki tyłu kabiny owalne: plan stożka to jedna krzywa od środka dachu
  (`cone_z0 = lerp(roof_front, roof_back, 0.5)`) do zakopanego końca, `cone_half(z) = hypot(cone_half0 * (1 - t²)^0.85,
  cone_tip)` (`cone_half0` = plan dachu w `cone_z0`, 0.176) — stacje dachu za `cone_z0` też biorą owal (koniec
  prostego ścięcia na krawędzi dachu), a potęga 0.85 zamiast ćwierć-elipsy trzyma słupek C sprite'a (0.090 na końcu
  pasma zamiast 0.119); `greenhouse_section` z `round_frac`: łuk bierze do 0.92 wysokości przekroju i
  `rail_w = lerp(radius, half_base - top_w, round_frac)`, więc pionowy pas pod nim znika. Pomiar: 4 822 trójkąty,
  carcheck 83/0 (plan 0.980, słupek tak), `--intersect` 0, `--overlaps` 339 (0 na car 0), `--doubles` 0, slivers
  car_paint 147 → 141, w buildzie floty zmienia się tylko `car_000.glb`; ukryty bieg 139 modeli / 629 262 trójkąty /
  0 błędów.
801. Crash (Vulkan, TPP → top-down w pojeździe): `PortCarLivery::Analyze` (car_livery.cpp) sięgał po
     `members[best]` w bloku percentyli z pustym `kept` — `members.data()` nullptr → SIGSEGV 0x8 (core dumpy:
     `Analyze` ← `BuildLiveryAnalysis` ← `EnsureSpriteEntry` ← `SpriteTextureCrisp` ← `Draw` ← `PresentTpp`). Pusty
     `kept` = sprite z ≥ 24 kandydatami lakieru, których klastry nie przechodzą progu 24 px / 5 % / lum 0.10.
     Poprawka: `if (kept.empty()) return true;` po sortowaniu `kept` (brak segmentów lakieru, ścieżka jak niżej w
     funkcji). Weryfikacja: test jednostkowy (syntetyk 8×8 — przed: SIGSEGV w linii 740, po: ok), w grze ukryty bieg
     Vulkan w widoku 2d z pętlą po sprite'ach samochodów 0..59: przed poprawką pada na sprite 41, po: 60/60, 378
     analiz, 5 × `segments 0`; sprite 41 w TPP → 2d → TPP czysty w Vulkanie i GL.
- 802: Romero (0) — cała kabina wygładzona: `CONE_ARC = 16` (pierścienie 39-punktowe zamiast 23 tam, gdzie przekrój
  jest widoczną powierzchnią), stacje dachu 5 → 9 i ogona 15 → 25, `cone_t(z)` liczony od środka dachu
  (`lerp(roof_front, roof_back, 0.5)`) i wygładzony (`t²(3−2t)`) — plan, zamykanie pokrywy, zaokrąglanie przekroju
  i wygaszanie crown startują od środka dachu bez skoku krzywizny (`cabin_top_scale_at` przebudowane, żeby blends
  działał na każde z), szyba tylna: `col_step = 0.1` (10 kolumn na pane) i `min_half = 0.0025` (koniec V nie zwija
  się do 0.1 mm — zniknęły 2 zdublowane trójkąty szkła). Pomiar: 4 822 → 7 526 trójkątów, carcheck 83/0 (plan 0.980),
  `--doubles` 0, `--intersect` 0, `--overlaps` 339 (0 na car 0), slivers car_paint 147 → 289 / car_glass 57 → 213,
  build floty: tylko `car_000.glb`; ukryty bieg 139 modeli / 631 966 trójkątów / 0 błędów.
803. Broń dwuręczna w spoczynku opuszczona (`kTwoHandRest`, `twoHand()` w `JointPose`: rest→aim dla gracza, carry→aim
     dla pieszych, lewa ręka puszczająca chwyt) i własny charakter ruchu dla każdej broni (`kWeaponMotion[11]` po
     `Instance::mWeaponModel`: restSwing — zamach ręki z bronią w kroku 0.16–0.55 udziału wolnej ręki, runFold —
     podniesienie łokcia w biegu 0.20–0.36 z odkręceniem nadgarstka (broń dalej celuje w drogę), aimSway — 0.016–0.030
     rad dawania celowanej broni z krokiem); klasa rzucana dostaje restStep i tuck; lustro w `pedpose.py`
     (`WEAPON_MOTION`, `TWO_HAND_REST`, `weapon_type=`), tam też zsynchronizowane `TWO_HAND_CARRY/AIM` z C++ (t753).
804. Plan (nic nie kodowane — najpierw plan): (1) **dlaczego strzały lecą w jednej płaszczyźnie** — `Weapon::spawn_bullet`
     (Source/Weapon.cpp:231) startuje pocisk na `mpPed->get_cam_z()` (stopy) i daje mu `SetMovementVector(speed)` (wektor
     biegunowy tylko w x/y), szablony pocisków (254/265/192/193/154, ObjectDefinitions.cpp:52) mają
     `uses_3d_movement = 0` i zerowe width/height/depth → `UpdatePhysicsAndMovement` (Object_5C.cpp:1747) idzie
     `IntegrateHorizontalMovementAndCollisions` (:1264), które nie czyta `mZSpeed`; sonda pocisku
     `AllocCollisionShape(w, 0.25, d)` przy zerowych wymiarach i pudełko pieszego `gDummyZ = 0.25` (Ped.cpp:148) → z ∈
     [pedZ−0.125, pedZ+0.125], więc trafienie tylko na własnym poziomie; test ścian jest już 3D
     (`CheckSpriteMovementRegion` → `IsMovementRegionBlocked(x,y,z,…)`, `uses_bullet_walls = 1`), brakuje tylko ruchu w z;
     `VerticalAssist` (t775, twin_stick.cpp:1138) to obejście (natychmiastowe trafienie w zablokowany cel). Plan: nowy
     moduł `port/src/shot3d.cpp` rejestrowany z `spawn_bullet` (gracz pieszo, TPP, 3D SHOTS on), vz do celu (punkt
     blokady z leadem albo promień kamery), co krok logiki `set_xyz_lazy(x, y, z + vz·dt)` w haku `AfterStep` — kolizje
     robi silnik (płyta z pudełka pieszego/auta, `HandlePedObjectHit`, grunt, ściana), rekord ginie z pociskiem; przy
     wyłączonym 3D SHOTS stare zachowanie zostaje; `REG2_3D_SHOT3D=0` do A/B, `state` → `shot3d=`, `aim` → `shotz=/shotvz=`.
     (2) **Przegląd ustawień** — nowe: AIM ASSIST (`port_aimassist`, OFF/ON, domyślnie ON, zastępuje
     `REG2_3D_NOAIMASSIST`), AIM ASSIST RANGE (CLOSE/NORMAL/FAR — skaluje `kAimKeepRange` 13 kafli i `kAimKeepAngle`
     0.34 rad), AIM LEAD (`AimLeadSpeed`/`ShotLead`), AIM VIEW (`sAimCam` z t779), 3D SHOTS; każde z wpisem w
     settings.hpp, `kNames`/`ScreenName`/`ScreenDefault`/`Requirement`/`Value`/`Help`/`Change`/`Range` i kluczem `r2_NNN`
     w tłumaczeniach (PL+EN); duplikat `kFollowCamera` (CHASE CAMERA na CAMERA i CONTROLS) → zostaje tylko na CAMERA.
     (3) **Grupowanie**: CONTROLS z tytułami grup CONTROLS / MOUSE / AIMING (CROSSHAIR, RETICLE, AIM ASSIST, AIM ASSIST
     RANGE, AIM LEAD, AIM VIEW, 3D SHOTS) / PAD (VIBRATION, ANALOGUE FEEL, STEER DEAD ZONE, STEER CURVE, PEDAL CURVE),
     nowe `kAimGroup`/`kPadGroup`, `kMaxItems` 25 → 32; CAMERA → **2D CAMERA** i **3D VIEW**; DISPLAY → **HUD** i
     **MINIMAP**; GAME z rzędem MODE na górze. (4) **MODE CLASSIC / MODERN / CUSTOM**: `kPresetValues` → `kModeValues[]`
     (12 pozycji grafiki + wszystkie inne cechy: część A t805 z nowymi opcjami celowania i CONTROLS, część B t806 —
     LIGHTING, CLOCK, WEATHER, 3D VIEW, kamera 3D, HUD STYLE, FONTS, MINIMAP, SPEEDOMETER, DAMAGE FLASH, CROSSHAIR,
     RETICLE, AIM CAMERA, STRAFE ANIMATION, SPRINT, WEAPON WHEEL, WHEEL SLOW, PUNCH, gore, FOOTPRINTS, SCORCH, DEBRIS,
     BLAST CLOUD, RADIO DIAL, AUTOSAVE, RETRY, KF RESPAWN); preferencje (język, głośności, HUD SCALE, SAFE AREA, rozmiar
     minimapy, zoom kamery, czułości, VSYNC, FRAME LIMIT, FPS, proporcje, jasność, długość dnia, touch, pada obraz,
     bindy, klucze zapisu) MODE nie rusza; `Change(kMode)` pisze klucze wprost + specjalne przypadki (BLOOD przez
     `SetBloodLevel`, TEXTURE FILTER, BLOOM, AA przez `kEnhancedMsaa`) i jeden `ApplyRenderOptions()` + `sTwinStick = -1`
     + `port_ApplyVsync()` + `PortFrameLoop::ApplySettings()`; `CUSTOM` liczone jak `CurrentPreset()`; welcome
     `ApplyStyle` → `ApplyMode(CLASSIC|MODERN)`; migracja `gl_preset` → `port_mode`, `PresetDefault` bez zmian;
     sprawdzenie: zrzut rejestru przed/po MODERN i CLASSIC, przewrócenie jednej pozycji → CUSTOM, restart trzyma;
     `REG2_3D_MODE=0` do pierwszego A/B. Szczegóły: `docs-3d/STATUS-3D.md`, Turn 804.
- 805: biblioteka lakieru — detal strukturalny: pass grzbietów w `PortCarLivery::Analyze` (piksel farby różny od
  symetrycznej pary sąsiadów wzdłuż jednej z 4 osi; składowa ≥ 5 px → detal, 1–2 px to dither i zostaje lakierem;
  przed BFS etykiet wypełnienia) — żebra vana, pierścienie włazów tankera, korrugacja kontenera, pierścień wieży
  Pacifiera zostają na modelu. Skan floty 111 sprite'ów (77 z specs + 34 specjalne): segmenty bez zmian (67/9/1),
  detal mediana 23.6 → 31.4 %, średnia 26.1 → 31.6 %; taxi bez zmian. Nowy zrzut `REG2_3D_CARLIVDUMP=<dir>` i
  narzędzie `tools/audit/car_livery_fleet.py` (tabela + arkusz porównawczy sprite vs lakierowany plan).
- 806: Cop Car (12) — bez „skrzydełek" na bagażniku (`add_measured_details`: `panel == "trunk" and style ==
  "police"` pomijane — to odbicia na narożnikach klapy), nos z oficjalnego renderu (`add_fire_nose` z nowymi
  parametrami `lamp_frac=0.38`, `lamp_cap=0.034`, `vertical_bars=True`: chromowany pierścień z pionowymi listwami
  i dwie duże okrągłe lampy w chromowanych gniazdach zamiast płaskiego panela i owalnych diod), dwa chromowane żebra
  na masce (`add_deck_plate` na `tub_mesh_lid_y`, kolumny 16..26 i 38..46 sprite'a), belka świetlna jak w spricie
  (`add_roof_pod`: 4 zaokrąglone klosze, niebieskie z lewej, czerwone z prawej, ciemny sygnał w środku, na płycie
  `add_roof_pad(..., z_rows=BODY.roof_zs)` — nowy parametr, bo płyta próbkowana tylko na końcach przecinała łuk
  dachu: 21 par `car_paint/car_trim` → 0), zderzaki CHROME (`bumper_finish`), z nimi chromowane odbojniki.
  Limuzyny (28/32/33): `straight_side` bez limitu podniesienia dla `kind == "limo"` — Sports Limousine (33) stacje
  7..19 0.234/0.219 → 0.250, boki proste (izba sprite'a zwęża 4 px na bok na środku długości). Pomiar: 12 5 252 → 5 988 trójkątów, 33 6 756 → 6 388
  trójkątów, carcheck 83/0 (plan 12 0.9843, 33 0.966 → 0.9402, 28 0.9722, 32 0.9862, średnia floty 0.9754 →
  0.9751), `--intersect` 0, `--doubles` 0, `--overlaps` 339, build floty: tylko `car_012.glb` i `car_033.glb`;
  ukryty bieg 139 modeli / 632 334 trójkąty / 0 błędów.
- 807: drzwi w sprite'ach aut — pełna diagnostyka floty: poprawiony zrzut ramek drzwi (`num_doors` czytane pod
  `num_remaps + 0xE`, 12 aut miało złe zestawy ramek), `atlas_car_deltas.json` (inwentarz slotów animacji),
  `spritescan.py doors` z `measure_door_detail` (rodzaj otwierania, zawias, kąt skrzydła i `open_frac` na ramkę,
  `frames_detail`), `tools/cars/door_report.py` → `docs-3d/DOORS-2D.md`: 83 auta, 172 drzwi (170 z 4 ramkami,
  2 bez grafiki — 42 d2/d3), rodzaje: swing 138 (136 przód / 2 tył), lift 10 (1/35/36/83), slide 15
  (3/11/59/60/67/68), rear-swing 4 (4/7/34/52), ramp 1 (3), hatch 2 (54); nowe `assets/specs/cars/doors.json`.
- 808: modele broni — domknięcie sylwetek do ikon HUD (audyt z t766 w kodzie): wpn_9 0.720 → 0.908 (kolnierz
  r 0.0148 + dłuższa puszka, skrócony zamek, długa `GRIP9`, `weapon_frame(z_bottom 0.0132, y_back −0.0194)`),
  wpn_7 0.853 → 0.937 (rękojeść Ø 14.4 / żebra 15.6 mm, tarcza 18 mm, cewka od kołnierza 4 zwoje, czub 6.5 mm
  krótszy), wpn_0 0.829 → 0.923, wpn_3 0.780 → 0.863, wpn_6 0.818 → 0.857, wpn_8 0.872 → 0.889 (szyna nad
  osłoną, rozdzielony zamek, stożek chwytu przedniego), wpn_1 0.803 → 0.837 (nakrętka lufy Ø 26 mm), wpn_2
  0.861 → 0.884 (rura Ø 31 mm, Venturi 10 mm krótszy); średnia ośmiu 0.817 → 0.890. Bez zmian (świadome):
  wpn_4/5 (13 mm w kanale dłoni), wpn_10, skos chwytu wpn_8. Zdrowie jak w HEAD (0 otwartych / 0 odwróconych /
  0 zdegenerowanych, max 892/900 trójkątów, luki SUPPORT 0.06–1.95 mm), w grze 139 modeli / 0 błędów;
  `/mnt/Storage/Games/GTA 2/tmp/weapon_icon_fit.png` (HEAD | NEW).
- 809: lakier pojazdów — koniec rozmazanych pikseli: blur w `BuildCarSheet` maskowany mapą farby skanera (nie
  starą mapą klas, która nazywa szwy farbą), pass grzbietów w dwóch krokach (reach 1, potem stricter reach 2 na
  pasma 2–3 px — pierścienie tankera domknięte, kontener bez szumu), przejście lakier/detal w trybie livery
  zawężone do `SheetSmooth(0.45, 0.55)`. Skan floty: segmenty bez zmian (67/9/1), detal mediana 31.4 → 35.6%;
  van 26→39%, pociąg 22.8→33%, kontener 32.1→41.6%.
- 810: 3D SHOTS w widoku TPP (`port/src/shot3d.cpp/.hpp`, `Weapon::spawn_bullet` → `PortShot3D::Register`,
  `PortShot3D::AfterStep` w `PortRunGameFrame`, `PortFrame3D::TppAimSlope`) — pocisk gracza pieszo w TPP dostaje pion:
  cel = stopy zablokowanego ciała (płyta z pudełka = `gDummyZ`, nie pierś) albo punkt pod celownikiem (promień kamery
  marszowany `CameraBlocked`, przy patrzeniu w dół do płaszczyzny własnej podłogi — strzał poziomy jak w oryginale);
  `z = z0 + dz·age` przez `set_z_lazy`, kolizje silnika (płyta z ciała/auta, region ściany, grunt) działają jak zawsze;
  clamp 1.2, 32 rekordy, `ResetLevel` czyści; 3D SHOTS off → stary `VerticalAssist`. Tracer (`EmitTracer` w frame3d,
  slot 8 + rdzeń 2, kąt ekranowy i długość z widoku jak belki reflektorów; 0.95×(0.40+0.60·fore) × 0.045, alfa 0.50/0.55
  — pierwsza wersja 1.15×0.09 alfa 0.80/0.90 to była kula ognia) pod GUN EFFECTS; `REG2_3D_NOTRACER`,
  `REG2_3D_TRACERLEN`, `REG2_3D_TRACERDBG`, `REG2_3D_SHOTDBG`, `REG2_3D_SHOTDBG2`. Nowe ustawienia: AIM ASSIST
  (`port_aim_assist`), AIM ASSIST RANGE (`port_aim_range`, CLOSE/NORMAL/FAR × 0.7/1.0/1.4), AIM LEAD (`port_aim_lead`),
  AIM VIEW (`port_aim_view`), 3D SHOTS (`port_shot_3d`); tłumaczenia r2_545..r2_569 (+RETICLE r2_550), PL w
  `pl_ui.txt`, `ui_translations.py check` 0. MODE na górze GAME (dawny PRESET z GRAPHICS): CLASSIC / MODERN / CUSTOM,
  `kModeValues[]` = 12 wierszy presetu + 5 opcji celowania + CONTROLS, `Change(kPreset)` pisze klucze wprost, `ApplyStyle`
  po `kModeValues`, welcome ENHANCED → MODERN; część B (reszta cech w tabeli) w 811. Grupy: CONTROLS → CONTROLS /
  AIMING / PAD (CHASE CAMERA zdjęty z CONTROLS), CAMERA → 3D VIEW + 2D CAMERA, DISPLAY → SCREEN / HUD / MINIMAP,
  GRAPHICS bez PRESET, `kMaxItems` 25 → 32. Pomiar: MODERN→CLASSIC→MODERN w rejestrze (gl_preset, gl_true_colour,
  gl_bloom, gl_msaa, gl_texture_filter, car_headlights, port_3d_shaders, port_motion_blur, port_blood_effects, blood,
  port_controls, port_aim_*), strzały: poziom 0.004/kom., pitch +0.30 → 0.35, pitch −0.50 → −0.01; z 2.30 przy age 5,
  2.90 przy age 15; tracer widoczny w zrzucie.
- 811: Garbage Truck (21) — model zbudowany pod sprite, nie pod arkusz referencyjny: `hopper_len = length * 0.38`
  dla `style == "garbage"` (było 0.115) — koryto to wiersze 13..66 z 172 (38 % długości), a wieko z trzema płatami to
  przód (wiersze 67..91); ściany koryta z wewnętrzną płaszczyzną na `rail_in = width * 0.270` (0.152) — pokład nad
  ścianą do boku karoserii jest PAINT i czyta plan sprite'a (jasna szyna na kolumnach 11..16 i farba dalej), `trough_t`
  znika; dno koryta: własna pokrywa loftu zostaje TRIM, a płyta `add_deck_plate` (wcięta 2 mm, `raise_top=0.004`) jest
  PAINT — plan uv to rzut z góry, więc dno nosi wiersze 13..66 (żebrowane ciemne wnętrze); górna płyta tylnej klapy
  też PAINT (`cargo_material`: TRIM w korycie tylko dla ściany stopnia `n.z < -0.45` i dla płaszczyzn na
  `hopper_floor`); nowy helper modułowy `add_roof_lobe(cx, half, height, z0, z1, y_base, material, rows=13,
  top_scale=0.72, floor=0.20)` (uogólniony `roof_capsule` z `add_roof_extras` o `y_base`) — trzy płaty na wieku
  x −14/0/+14 komórek (±0.109), pół 5 komórek, wys. 0.031, od `art_z(91)` (−0.039) do `art_z(67)` (0.148);
  `add_measured_details`: `panel == "trunk"` pomijane dla `style == "garbage"` (ozdoby bagażnika leżą na linii pasa,
  pod dnem koryta — 40 ścian). Osie tandem odrzucone: dwa bloby kół w `wheels` (wiersze 130 i 141) to lewe i prawe koło
  JEDNEJ osi (kolumny 65.5 / 6.5), a dwa koła r 0.129 w odstępie 0.086 się przecinają. Pomiar: 21 3 673 → 5 323 ściany,
  plan 0.978 → 0.9779, flota 83/0 (średnia plan 0.9751), `--intersect` 0, `--doubles` 0, `--overlaps` 339, build floty:
  tylko `car_021.glb`, ukryty bieg 139 modeli / 634 908 trójkątów / 0 błędów.
- 812: lakier — plamy z odbić światła: w `Analyze` pass "gloss" (jasne punkty w odcieniu i nasyceniu lakieru,
  komponent ≥ 24 px z miękkim rantem → lakier segmentu; linie i obiekty o własnym kolorze odpadają), a w
  `BuildCarSheet` dach w trybie livery zawsze z segmentu `mTop` (stara próbka `mRoofColour` to był refleks).
  Segmentacja bez zmian; detal mediana 35.6 → 30.7 % (Shark 38→17, Eddy 43→22, Dementia Limo 36→16, B-Type 35→20,
  Taxi Xpress 56→45); kompromis: jasny panel Truck Caba (pokrywa z reflektorami) wchodzi w kolor nadwozia.
- 813: lakier — jasny koniec połysku: okno nasycenia gloss 0.75..1.25× → 0.62..1.30×, próg miękkiego rantu 0.50 →
  0.36; chrom/biel (neutralne, sat < 0.15) nadal nietknięte. Skrajne przypadki: Taxi 49→45.2% (jasne żółte plamy na
  masce), Taxi Xpress 44.9→38.6%, U-Jerk 58.2→42.5%, Bulwark 24.9→21.9%, GT-A1 45.8→41.1%, Hot Dog 35.6→29.9%
  (musztarda i parówka zostają); mediana detalu 30.7 → 30.1%, segmenty bez zmian.
- 814: drzwi w modelach 3D — specy dostały zmierzone `door_art` (`cars.py --refresh-doors`: kind, hinge_end, span,
  `slide_cells`, kąt liścia), `door_spans()` bierze zmierzony otwór także dla drzwi podnoszonych i pomija drzwi
  `none` (42 — zniknęły dwa fantomowe paski), materiał drzwi niesie `motion=slide` + `slide=<komórki>`,
  `motion=ramp`, `hinge=rear`, `angle=<stopnie>`, `swing=up`; renderer: `uDoorSlide` (panel jedzie wzdłuż burty),
  rampa składa się o dolną/krawędź (nowy branch `uDoorLift > 1.5`), skrzydło otwiera się własnym kątem ze sprite'a,
  drzwi pociągów otwierają się w końcu (`ReadCarDoors`, dawniej `IsTrainModel` → pusty wskaźnik); wnętrze
  hypercara (36 Schmidt) przycięte do grubości wanny pod nowy, dłuższy tylny otwór (car_paint/car_trim 40 → 0).
  67 z 83 modeli przebudowanych; audyty: `carcheck` 0 flag, `--doors` czysto, `--intersect` 0, `--overlaps` 339,
  slivers 20 318 → 20 248; build + ukryty bieg OK. Otwarte: 54 (2 włazy — sprite rysuje tylko otwarcie w środku
  sylwetki), szyba tylnych drzwi 32 (kabina z tabeli kończy się na 0.44).
- 815: karoserie — `weld_body()` w `build_car.py` (zespawanie wierzchołków o tym samym położeniu i materiale przed
  eksportem) + `me.set_sharp_from_angle(40°)` (gładka powierzchnia gładka po całości, krawędź twarda tylko tam, gdzie
  geometria naprawdę się łamie; panele z `quad`/`box` zostają płaskie). 47 Meteor: wierzchołki 6084 → 4798
  (paint 2163 → 1865), pozycje z twardym szwem 1108 → 785; krawędzie nie-wielokrotne 1299 → 1297. Wszystkie 83 modele
  przebudowane; audyty bez zmian (carcheck 83/0, `--doors` czysto, overhang 0, `--intersect` 0, `--overlaps` 339).
  Zmierzone pod następny krok: drzwi poza pasem kabiny (> 3 cm) tylko 26 (0.140) i 85 (0.139) — wozy „dummy”
  ze sprite’a 20 mierzone własną skalą; wnętrza za drzwiami brakuje w ciągnikach (63, 64) i w czołgu (54);
  `windscreen_bow` do 5.75 px (83, 47, 48, 49, 40, 53, 62) — obecnie łuk to czwarta potęga + liniowy trapez.
- 816: błotniki maski — Medicar (34) i Cop Car (12): nowy `add_bonnet_fenders(deck_y, flank_x, lid_y, z0, z1, x_inner,
  axle_z, rise_base, rise_peak, proud_min=0.0006, proud_max=0.013, rows=9, sink=0.050, wall=4)` — po każdej stronie loft
  z 9 stacji o własnym przekroju: ściana wewnętrzna pionowa na `x_inner`, grzbiet `rise_peak` nad pokrywą nad osią (i
  `rise_base` 2 mm pod nią na końcach, żeby błotnik wtapiał się w panel bez czoła), a ściana zewnętrzna jedzie `proud`
  po własnym boku karoserii (`flank_x(z, y)`, `y` przycięte do krawędzi pokrywy przez `lid_y(z)`) — bez progu; górny
  róg zewnętrzny to łuk `r_out`; PAINT pod `forced_plan_uv`, więc pas boku ze sprite'a (czerwony na 29, granatowy na 11)
  maluje błotnik, a kremowa/biała maska zostaje między nimi (kolumny 13..50 z 64 → `x_inner = width * 0.292`).
  Medicar: `build_onebox`, blok `style == "medicar"`, z od nos + 1 % do cowl (`bonnet * length`) − 1.2 %, `rise_peak`
  0.030 (grzbiet 0.2958 przy pokrywie 0.2686, +27 mm); Cop Car: `build_threebox`, blok `if not pontoon_body:` po
  `add_arch_lips`, `style == "police"`, z od nos + 1 % do `windscreen_base` − 1.2 %, `rise_peak` 0.024. Pomiar: 12
  4 263 → 4 551 ścian, 34 4 321 → 4 613; `--intersect` 0, `--doubles` 0, `--overlaps` 339, slivers bez zmian (pierwsza
  wersja: 81 igieł z łuków 3-stopniowych), carcheck 83/0 (plan 12 0.9843, 34 0.9776 bez zmian, średnia 0.975), build
  floty: tylko `car_012.glb` i `car_034.glb`, ukryty bieg 139 modeli / 635 576 trójkątów / 0 błędów.
- 817: pedy — audyt geometrii, spawanie, z-fighty, dekolt kurtki. `vert()` w `build_ped.py` skleja wierzchołki
  (`_vert_cache`: pozycja do 6 miejsc + posortowane pary kość/waga do 5; `vert_weights` to teraz słownik po BMVert),
  `face()` robi kopie wierzchołków, gdy `bm.faces.new` rzuci `ValueError` (wąs budowany trzy razy na tych samych
  punktach, za każdym razem w innym materiale). UV liczone **na wierzchołek** (`_uv_of[v]` z normalnej wierzchołka;
  włosy: `u` w poprzek, `v` = z), więc eksporter nie dzieli już wierzchołka na szwach UV; `seam_normals()` sumuje
  normalne BMVertów raz na wierzchołek. `jacket_shell(rows, sides=18, neck_rows=())` — `neck_rows` to zwykłe pierścienie
  `(y, pół szerokości, pół głębokości)` prowadzące linię ramion (`0.0314 girth` na `torso[1] + 0.0745`) do
  `0.0250 girth` na `torso[1] + 0.0782`, tuż nad kolorówką koszulki (`ped_collar_crew`, `0.0244 girth`), bez rantu;
  czworokąty plandeki orientowane własnym spadkiem (`radial · d.y − up · (d · radial)`). Dwa z-fighty z audytu:
  klapka kieszeni cargo na `_pk_y + 0.0185` o wys. 0.0150 (góra 2 mm nad kieszeń — obie były na `_pk_y + 0.024`,
  84 par), trzecia stacja zamka `waist + 0.001` zamiast `torso[1] − 0.010` (na buildzie 1 wypadała poniżej poprzedniej
  i loft biegł sam przez siebie, 5 par). Pomiar: wierzchołki 43 059 → 31 216 (−27.5 %), trójkąty 50 009 → 50 081,
  plik 2.64 → 2.00 MB, otwarte krawędzie 32 243 → 9 327 (−71 %), z-fighty 89 par / 363 mm² → 0, niebieski pierścień
  koszulki w dekolcie z góry −36 / −50 / −55 % (kąty −40 / −55 / −70°), buildy 0/1/2 bez ostrzeżeń, ukryty bieg
  139 modeli / 635 070 trójkątów / 0 błędów.
- 818: modele w granicach sprite'a + łuk szyby — `fit_sprite_bounds()` (pośrodkowanie na stopie z tabeli i
  ściśnięcie tylko zewnętrznego pasa osi, która wystaje: w poprzek 5 %, wzdłuż ostatnie 8 % każdego końca) → 0/83
  modeli z wierzchołkiem poza stopą (było 82/83, 0.01–0.19 komórki); `windscreen_arc()` w `build_threebox` — stacje
  szyby idą po eliptycznym łuku od czubka (zmierzone `half_front`) do dachu, 9 stacji, szyba (`ws_taper`) za tym
  samym łukiem; pociągi bez łuku. Audyty: carcheck 83/0, `--doors` czysto, `--intersect` 0, overhangi 0, `--doubles`
  0, `--overlaps` 339 → 353 (ściśnięty pas burty). Wszystkie 83 modele przebudowane.
- 819: gładzenie burty — wszystkie osobówki (47) dostają jeden łagodny przebieg 1-2-1 na wewnętrznych stacjach
  szerokości (3..n-4; dziób i tył zostają zmierzone); średni skok stacji 0.00655 → 0.00632 komórki (−3.6 %),
  wszystkie 83 modele przebudowane, carcheck 83/0. Następny krok: scalanie klocków (zderzaki, lampy, listwy) w
  jedną spawaną siatkę zamiast osobnych brył + cięcie trójkątów.
- 820: pasek na węzłach pasa spodni. Audyt póz bohatera (10 póz × 3 widoki) pokazał pas tkaniny spodni nad paskiem:
  `PANTS_PROFILE` stoi 2.4 mm przed koszulką do `pelvis[1] + 0.022` i zwija się na `+ 0.024`, a pasek kończył się na
  `+ 0.019` — 3 mm pasa było nad paskiem (w biegu szerzej; marynarka tego nie zasłania, bo przy pełnym luzie 0.0042
  wychodzi przed pas spodni dopiero powyżej `+ 0.0205`, a jej dół na `+ 0.0224` miał promień 0.0414 wobec 0.0421
  pasa). Pasek ma teraz pierścienie na tych samych węzłach co pas spodni: `+ 0.006, + 0.008, + 0.020, + 0.022,
  + 0.0236` (`belt_ring(y) = (hip_ellipse(y) + 0.0022) · girth`, czyli 2.3 mm przed spodniami na każdym węźle;
  pierwsza wersja z dwoma pierścieniami `+ 0.006, + 0.0225` była stożkiem i spodnie przechodziły przez pasek
  niebieskimi klinami; górny pierścień `+ 0.0236` leży tam, gdzie pas spodni jest już schowany za koszulką).
  Pomiar: piksele spodni w 12 wierszach nad paskiem 96 / 117 (marynarka idle / bieg) i 167 / 214 (koszulka) → 0;
  pasek 40 → 50 wierszy (13 → 17.6 mm), ściany 27 240 → 27 282, trójkąty 50 081 → 50 165, wierzchołki 31 216 → 31 254,
  z-fighty 0, 8 zestawów ubrań × idle/bieg czyste, ukryty bieg 139 modeli / 635 649 trójkątów / 0 błędów.
- 821: pasy na plecach kamizelki. Trzy poziome pasy `ped_vest_strap` były prostymi `box()`-ami rozpiętymi na plecach,
  które są elipsą — 0.4 mm przed kamizelką przy kręgosłupie i **do 6.1 mm od jej powierzchni na końcach** (z boku
  wyglądały jak luźne klapki). Nowy `vest_band(wy, half_w, half_h, out, inn, stations=9)` prowadzi pas po własnej
  elipsie kamizelki (`hx, hz = (torso_section(wy) + VEST_SLACK)·girth`, `half_ang = asin(half_w / hx)`, 9 stacji,
  przekrój 4 wierzchołki na `wy ± half_h` w odległości `out` 2.4 mm / `inn` −1.6 mm po lokalnej normalnej, oba końce
  zamknięte; pierwsza wersja miała końce odwrócone — zamiatając od `a = π − half_ang` zaczyna się od strony +x — co
  rozdzielało też ich wierzchołki w eksporcie: +48 otwartych krawędzi w indeksie, po poprawie znaku wraca 72 jak w
  siatce źródłowej). Pomiar: końce +6.1 mm → −1.8..+2.7 mm, trójkąty 50 165 → 50 081, wierzchołki 31 254 → 31 212,
  z-fighty 0, otwarte krawędzie 9 327 bez zmian, buildy 0/1/2, ukryty bieg 139 modeli / 635 397 trójkątów / 0 błędów.
- 822: twarze czcionek w `assets/fonts` z literami diakrytycznymi — nowe narzędzie `port/tools/font_face_build.cpp`
  (sloty gry + 120 złożonych liter `PortGlyphCompose`/`PortGlyphPaint` pod kodami U+E000+cp, przez
  `PortFontFace::Build`, ten sam kod co silnik), 27 twarzy bil/fstyle/wil/ste przebudowane (100 liter w fontach z małymi
  literami, 50–51 w samych wielkich; kontury bazowych liter identyczne, nic nie zginęło; 289 → 615 KB);
  `port_FontFaceHasGlyph` w gbh_api.cpp i sprawdzenie w `glyphs.cpp` `GetTexture` — silnik przepisuje twarz tylko, gdy
  plik jej nie ma. Pomiar: biegi pl/ru/uk/tr — w logu już tylko 3 twarze `digits_*` (wcześniej `bil_f1` ×5, `fstyle_f4`
  ×8 w samym PL), wszystkie diakrytyki rysowane z konturu twarzy.
- 823: cieniowanie — arkusze `modelsheet.py` cieniują teraz normalnymi z pliku (`NORMAL`, tak jak gra); wcześniej
  płasko na trójkąt, więc gładkie powierzchnie wyglądały na „klocki". Ustalone: eksporter glTF ignoruje flagę
  `smooth` na ściance (build z wszystkimi ściankami smooth daje identyczny md5), twarde krawędzie ustawia wyłącznie
  `set_sharp_from_angle(40°)` z t815 — gra od dawna rysuje gładko. Sprawdzone: arkusz 047 wygląda teraz gładko;
  grubsze siatki szkła canopy (036) odrzucone (szkło wpada w kopułę: 60 + 108 par przecięć).
- 824: Medicar (34) i Cop Car (12) — maska i błotniki wymodelowane od nowa w przekroju nadwozia (belki z t816
  usunięte): nowy `wing_top_section(base, half, y_bot, y_top, ts, k, x_edge_frac, crest, crown=TUB_CROWN)` —
  przerabia górny ciąg punktów `rounded_section` na profil błotnika (stroma ściana zewnętrzna od barku do grzbietu
  `crest` nad krawędzią maski na 0.86 i 0.95 półszerokości, ściana wewnętrzna do zgięcia na `x_edge_frac` półszerokości,
  potem własna koronowana maska do środka), mieszane przez `k`; liczba i kolejność punktów jak w bazie. Cop Car:
  `police_wings` (`style == "police" and shape == "finned_50s"`), `wing_x = 0.58`, `wing_crest = 0.026`,
  `tub_section_of` jako `section_of` loftu tub, `tub_ring_section` przez nią; Medicar: `medicar_wings`,
  `wing_x = 0.60`, `wing_crest = max(0.024, (car_height − base) * 0.090)`, `onebox_section_of` jako `section_of`
  loftu i w `box_section_of`. Wygaśnięcie `wing_k` 22 % z każdej strony; dodatkowe stacje na maskę tylko poza pasem
  arch (`|z − z_front_wheel| > arch_radius + 0.016`) — pierwsza wersja zdwoiła igły (12 `car_paint` 179 vs 158,
  `car_chrome` 84 vs 68). Pomiar: 12 4 617 → 4 518 ścian, 34 4 613 → 4 755; `fit_sprite_bounds` bez zmian
  (0.7143/0.5197, 0.4062/0.5491); `--intersect` 0, `--doubles` 0, `--overlaps` 0/15; igły 12 162/68/28 (baza 158/68/20),
  34 49/40/70 (baza 35/40/60); carcheck 83/0 (plan 12 0.9611 → 0.9608, 34 0.9241 → 0.9234, średnia 0.9572 bez zmian);
  build floty: tylko `car_012.glb` i `car_034.glb`; ukryty bieg 139 modeli / 635 471 trójkątów / 0 błędów.
- 825: cholewka buta wchodzi w but. Audyt butów (przycięcie y 0..0.09, 4 kąty) pokazał jasny pas tkaniny spodni
  wokół kostki: nogawka to jedna rura, której dół zawija się na `ankle[1] − 0.0002` (pierścień 0.0132, półszer. 0.0125)
  po pełnym promieniu 0.0150 na `ankle[1] + 0.0013` — to dobrze wygląda nad niskim butem (`ped_shoes_low`), ale
  cholewka buta zaczynała się dopiero na `ankle[1] + 0.006`, 3–5 mm nad górną powierzchnią buta (0.0148 w podbiciu,
  0.0163 na pięcie), więc rąbek wisiał w szparze. Nowa dolna stacja cholewki na `ankle[1] − 0.0012` (0.0156·girth)
  i `+0.006` (0.0158·girth) — dół cholewki wchodzi w but (czapka ukryta w środku), rąbek jest w środku cholewki na
  każdej wysokości; niski but bez zmian. Pomiar: piksele spodni w przycięciu kostki 6 911 / 4 854 / 9 041 / 6 905 →
  4 / 2 / 0 / 4; ściany 27 204 → 27 228 (+24), trójkąty 50 081 → 50 129, z-fighty 0 na pięciu zestawach ubrań,
  buildy 0/1/2 bez ostrzeżeń, ukryty bieg 139 modeli / 635 615 trójkątów / 0 błędów.
- 826: Romero (0) — biały pas i pomarańczowy połysk na bagażniku w lakierze. Test „gruby + na oświetlonym lakierze"
  (połysk o twardej krawędzi, 1.30× jasności lakieru w ±2 px) plus wchłanianie **wypłowiałego rantu** (t 0.20..0.99,
  odchyłka ≤ 0.15 od linii lakier→biel), tylko brzeg — co najmniej 2 z 4 sąsiadów to lakier z etykietowania
  (`glossFlat`), więc biały/pastelowy pas obok złożonego połysku zostaje (auto 56x64, sprite 64: 36.2 % → 29.0 % → 36.2 %).
  Pas grzbietu pomija złożone piksele, a wchłanianie idzie jeszcze raz po nim (`refill`). Romero 22.6 % → 18.9 %
  (lakier 68.8 → 72.5 %, 77 px), flota 132 sprite'y: 42 zmienione, segmenty bez zmian, mediana detali 34.4 → 34.3 %;
  Taxi 45.2 → 44.5, Hot Dog 29.9 → 28.7, Cop Car 40.2 → 36.0, Ice-Cream 30.7 i Medicar 25.0 bez zmian.
- 827: decyzja — maks. detal ze sprite'a: zmierzone bloby (parts.details, 608 rekordów w 83 autach) budują tylko
  1–2 na auto, a limit 6 nigdy nie jest trafiany (060/067/068: dodatkowe ornamenty po 6 = chrom cięty w lakier,
  24/10/10 par `car_chrome/car_paint`; limit podniesiony i próg pola obniżony → +504 trójkąty w 13 autach, same
  ornamenty → cofnięte). Lusterek (`parts.mirrors`, 30 aut) nie da się użyć 1:1: szerokości do 1.0 to pas, a zmierzone
  z often wpada w szybę. Następny krok (wybrany): relief z cieniowania sprite'a (`height_field` w spritescan) jako
  geometria górnych powierzchni — potrzebny zrzut atlasów (REG2_3D_DUMPATLAS).
- 828: zrzut kodu modelowania pojazdów do recenzji zewnętrznej — `/mnt/Storage/Games/GTA 2/tmp/reG2-3D-modelowanie-aut/`
  10 plików `.py` (build_car.py w 4 częściach po granicach funkcji: 1–2908, 2909–5716, 5717–8502, 8503–11792; dalej
  spritescan, carparts+atlas, cars+vehicle_types+build_models, sprite_study+spriteanalysis+door_report,
  modelsheet+modelviewer+render_model, carcheck+audit_car_models+test_build_car), 22 002 linii, nagłówki `# FILE:`
  (oryginalne pliki nietknięte, zrzut poza repo).
- 829: osobny plik planu i całego dziennika modeli aut — `docs-3d/CARS-PLAN.md` (12 212 linii, 328 sekcji): `## Plan`
  (cel, mapa pipeline'u, stan po t828 z liczbami bramki, otwarte P1–P8 w kolejności, komendy bramki) + `## Dziennik`
  (286 obrotów / 328 sekcji / 11 084 linii skopiowane dosłownie z STATUS-3D.md, t43–t828; w tym `### Turn 82–145,
  162` jako osobne pozycje i 14 obrotów tylko-dokumentacyjnych o autach). Od t829: obrót o modelach aut dopisuje
  pełną sekcję `### Turn <N>` w CARS-PLAN.md, w STATUS-3D.md/PLAN-3D.md tylko jedną linię.
- 830: MODE ma trzy wartości — CLASSIC (klasyczne sterowanie i HUD, bez shaderów i pogody), RE-G2 (domyślne ustawienia
  portu: nowy HUD, cykl dzień-noc, hybrydowe sterowanie, celowanie 3D, autosave) i MODERN (wszystko na maksimum: bloom 5,
  AA 8, FAR, pogoda, minimap, gore 100 %, RANDOM); jedna tabela `kModeValues[]` z trzema kolumnami, `SetMode()` pisze
  całą kolumnę, `ScreenDefault` bierze kolumnę RE-G2, a świeży profil (bez żadnego klucza) startuje w RE-G2; strona
  pierwszego startu z prawej to RE-G2.
- 831: recenzja zewnętrzna → kopuła pokryw (`LID_STEP_FRACTIONS` 3 punkty na bok w `rounded_section`/
  `greenhouse_section`, `Section.lid_edge`, `loft_lid_y`/`tub_dome_y`, pady dachu/wipery/włazy APC na kopule),
  przód lat 40./50. w `wing_top_section` (grzbiet błotnika pod środkiem maski, catwalk, policzek + kopuła maski,
  zwężenie 0,40→0,60 / 0,42→0,62, pełny profil od zderzaka), Cop Car bez płetw i bez chromowanych sztab, Medicar
  `bonnet_top` 0,61. Flota 553 711 trójkątów (było 450 790); bramka: carcheck 83/0 (plan 0.9572), doors czysto,
  overhang 0, doubles 0, overlaps 357, intersect 58 (nowe 6 glass/paint na 40), slivers 20 630. Pełny wpis:
  `docs-3d/CARS-PLAN.md` (plan: „Stan po t831" + „Po recenzji zewnętrznej" R1–R10).
- 832: modele broni — z bloków („brushes") na siatki: nowe helpery `_rrect`, `slab(round_r, segs, end)`,
  `bevel_box`, `prism_z` (magazynek jako jeden loft), `profile_x(edge_steps=2/3)` (zaokrąglony bok, gładkie pasy),
  `pin` (nity/śruby na obu bokach), `flank(c)`, trigger guard jako jeden zaokrąglony profil, wygięty spust,
  `sights` jako `bevel_box`; budżet 900 → 2400 trójkątów. Trójkąty 6 768 → 14 920 (2.2×), IoU bok vs ikona HUD bez
  regresji (0.923/0.840/0.883/0.862/0.649/0.709/0.858/0.936/0.884/0.908/0.579; molotov 0.641→0.649, granat
  0.680→0.709), luka SUPPORT wpn_6 1.95 → 1.39 mm; zdrowie: 0 otwartych / 0 odwróconych / 0 zdegenerowanych,
  kontaktowe krawędzie 21 (wpn_5, gładkie żebra) i 12 (wpn_9, kołnierz/puszka); w grze 139 modeli / 0 błędów;
  pickupy przebudowane (zielone, te same rozmiary), arkusz `/mnt/Storage/Games/GTA 2/tmp/weapon_icon_fit.png`.
- 833: recenzja §4 → `weld_body` na `bmesh.ops.remove_doubles` per materiał + `unify_paint_normals` (normalne
  lakieru i drzwi lakierowanych liczone razem, union-find po kącie 40°, `normals_split_custom_set`; na car_001
  szew 23 pary identyczne + 8 załamań, „pomiędzy" 0); R1 (pierścienie domykające) wypróbowane i cofnięte
  (801 chrome/paint itd. — detale na płaszczyźnie końca), R6 zmierzone (przód 3,30 cm / tył 2,19 cm przekroczenia
  stopy; lamp 79, lamp_rear 74, bumper 73, trim 60), R10 (car_040) otwarte. Flota 553 710 trójkątów / 458 855
  wierzchołków; bramka bez zmian (carcheck 83/0, intersect 58, overlaps 357). Pełny wpis w `docs-3d/CARS-PLAN.md`.
- 834: lakier jednym płaskim kolorem na segment (bez modulacji 0.84..1.16 — w arkuszu Taxi 145,92,19 to teraz 67.4 %
  kafla planu zamiast 2.6 %), pierścień sylwetki lakierowany z `mFillLabel` (178 px na Taxi — koniec jasnych kropek
  wokół sylwetki), przebieg połysku: „fade rim" ≥ 0.20 dla ≥ 24 px i „modest" ≤ 1.50× jasności z rampą ≤ 0.50 od 4 px
  (24 elementy / 815 px w 9 sprite'ach; Taxi 44.5 → 35.1 %, Hot Dog 28.7 → 21.5 %, Taxi Xpress 36.9 → 35.0 %; emblemat
  czaszki 30x24, wysięgnik 58x80 i musztarda Hot Doga zostają), arkusz 16x (881x1341 na Taxi), bez rozmycia lakieru w
  ścieżce livery → budowa 146 → 66 ms; nowy przełącznik `REG2_3D_CARGLOSSDBG`.
- 835: water more realistic (256² 5-octave ripple map, 4 warp layers + 3 swells, facet-grid sun glitter, crest foam, backlit scatter, sharper fresnel), the map's own specular map (`PortTileRelief::mSpec`, GL+Vulkan) and environment cube map (`PortScene::EnvCubeMap`, GL world unit 14; water + glossy tiles + puddles), and our own 3D lighting under the shaders (`SceneFaceShade` unshaded in modern, `EffectiveSun` own ambient at the level's brightness with our tint; `REG2_3D_OWNLIGHT=0` A/B) — lamps keep the level's colours/brightness, 2D unchanged; measured baseline t833: water day |diff| 18.4, street day +28 %, night +17 %.
- 836: P3 „pusty środek" — `door_interior` w `build_tractor` (63/64: shell za drzwiami kabiny, widać w arkuszu
  `--doors`) i w `build_tank` (54: shell za włazami `hatch`, ściany po `loft_surface_half(hull_used,
  hull_sections)`); flota 553 930 trójkątów / 459 111 wierzchołków (+220 / +256), slivery 20 629 → 20 737 (+108
  w car_trim — cienkie czworokąty podłogi/sufitu shellu); bramka bez zmian (carcheck 83/0, intersect 58,
  overlaps 357). Pełny wpis w `docs-3d/CARS-PLAN.md`.
- 837: BULLET MAGNET (nowe ustawienie `port_bullet_magnet`, w MODE RE-G2/MODERN 1, CLASSIC 0) — strzał oddany z
  namierzeniem kieruje się w locie na ciało (3,5°/krok, tylko gdy cel jest z przodu) i żyje tyle kroków, ile trzeba
  (timer 25 → do 90); wcześniej pocisk 0,2 komórki/krok ginął po 25 krokach = 5 komórek, choć namierzanie sięga 10.
  Prowadzenie (`ResolveAimedPed`) liczone iteracyjnie (3 przebiegi), limit `kAimLeadMax` 2,5 → 4,5 komórki, zniesione
  wygładzanie punktu blokady (0,08 s opóźnienia w ruchu = 0,15 komórki dla biegacza). Teksty r2_574..576; komenda API
  `weapon <rodzaj> [<ammo>]` do testów celowania. Pomiar: pokonany cel (zdrowie 50 → 0) tam, gdzie wcześniej 20
  strzałów nie trafiło. Kod wszedł w commicie `4b97059d6` (t835, woda) przez wspólny staging sesji.
- 838: AIM LEAD tylko dla MODERN (`kAimLead` w tabeli MODE 0/0/1 zamiast 0/1/1); migracja `port_aimlead_838` dla
  starych profili RE-G2 (zapisane 1 → 0 raz, MODERN zostaje 1), `gl_preset` czytany z -1 (odczyt brakującego klucza
  zapisuje domyślną wartość — kClassic przypinał świeży profil do CLASSIC przed zgadywaniem), `kAimLead` pomijany
  w zgadywaniu trybu. Pomiar: świeży RE-G2 → aim lead 0, stary RE-G2 → 0, MODERN → 1.
- 839: 16x arkusz — naprawiona tabela wag Lanczosa (16 faz zamiast 8; fazy 8..15 czytane poza tablicą → śmieciowe
  wagi i klamp przeciw-ringingowy dawały z powrotem bloki — mozaika „za dużych pikseli" na lakierze; arkusz Taxi
  różni się w 218 224 z 1.18 M texeli, krok koloru na szachownicy `145 158 241 233 233 233 233 255` → `145 159 255`).
  Krawędzie segmentów lakieru w `ColourAt`: wagi bilinearne wzmocnione smoothstepem 0.45..0.55 → kontur ~2 texele
  zamiast ~20 (Medicar: taśma mieszania czerwony↔kremowy 159 457 → 20 268 texeli, −87 %).
- 840: R10 domknięte — szyba three-box czyta ścianę pod zwichrowanym z (`follow=True` w `screen_panel`) i wipery
  tak samo (`add_wipers.screen_pt`); `--intersect` 58 → 52 par (car_040 10 → 4, tylko drzwi), `--overlaps` 357 →
  367, `--slivers` 20 737 → 20 754 (nowe: koplanarne dolne wiersze szyby `car_glass`), carcheck 83/0 plan 0.9572
  bez zmian; 24 modele (te z `windscreen_bow`). R6 zmierzone i odrzucone w wersji post-process (lampy +18 % głębi
  ale plan 0.9557 i Medicar flagowany; sama strefa dla detali → tysiące par przecięć). Pełny wpis w
  `docs-3d/CARS-PLAN.md`.
- 841: P7(b) — drugi przebieg 1-2-1 na stacjach szerokości (`for _pass in range(2)`): plan średnio 0.9572 →
  0.9570 (carcheck 83/0), `--intersect` 52 → 44 par na 3 autach (car_040 4 → 0), `--slivers` 20 754 → 20 551
  (−203), flota 553 930 → 553 078 trójkątów / 459 081 → 458 612 wierzchołków. Pełny wpis w
  `docs-3d/CARS-PLAN.md`.
- 842: modelviewer pokazuje lakier z runtime'u (nowy `tools/audit/car_sheet_dump.py` zrzuca 77 arkuszy 16x —
  `livery_<sprite>.rgba`; viewer czyta `TEXCOORD_0`, próbkuje arkusz na ścianach `car_paint*`, przycisk **Livery** / `L`,
  siatka 83 aut z własnymi arkuszami w 1.6 s). Oglądnięte 24 auta: lakier równy, detale na miejscu (Taxi, Medicar,
  Hot Dog, Fire Truck, GT-A1, Hachura, Pacifier, Romero, Van); Container/Tanker — to dither sztuki (1851 z 2098
  pikseli detalu Containera pochodzi z przebiegu grzbietu). Dostrojenie: `SharpenDetail` próbkuje sąsiadów o jeden
  piksel źródła (`reach = scale`, było `scale/2`): arkusz Taxi 16x — 18.2 % texeli zmienionych o > 12, ramp krawędzi
  szachownicy 17 → 15 texeli, jasnych 7 760 → 11 718; lakier nietknięty.
- 843: radar i pasek sprintu nad dialogiem (brief) — `PortMinimap::BriefBandTop()` (pas briefu w layoucie 640x480:
  twarz 412..474, linie tekstu od 480 w górę o interlinię 25; powrót/ześlizg 0,15 s), radar trzyma 6 j. marginesu nad
  pasem, zniesione przyciemnianie do 0,3 alfa; pasek sprintu przeniesiony z góry na dół na środek (80x6, ten sam
  margines 6, nad pasem briefu — pasuje do klasycznego i nowego HUD); nowy HUD: grupa w prawym górnym rogu +10 %
  (`kGroupScale` 1,10, `MakeGroupCanvas` w hud_sa.cpp), klasyczny HUD nietknięty; API `brief <key>` do testów układu.
  Pomiar 2560x1440: radar 1130 -> 800 px przy 4-liniowym briefie, pasek 1400..1420 px bez briefu, pasek zdrowia
  135 -> 148 px.
- 844: haptyka pada — rumble powierzchni podczas jazdy (`port/src/haptics.cpp`: `mBlockSpec` + typ bloku: chodnik /
  trawa / ziemia / metal / drewno, droga cicho; skala od prędkości, pełna przy 85 km/h; 70 ms „kerb" przy zmianie
  powierzchni; miks z drganiami zdarzeń w `pad.cpp`: `port_SurfaceRumble` + `port_Rumble`) i adaptacyjne triggery
  DualSense (`pad.cpp` `port_SetAdaptiveTriggers` — bloki efektów 11 B w raporcie 0x02 przez `SDL_SendGamepadEffect`,
  tylko pad PS5: RT hamulec ciągły wg prędkości i przyczepności, LT wg prędkości + wibracja przy zablokowanych
  kołach/hamulcu ręcznym; na piechotę w 3D: próg LT dla AIM i „spust" RT; `GTA2_TEST_PAD=54c:ce6` loguje efekty
  wirtualnego pada jako `GTA2_INPUT: triggers`; `REG2_3D_HAPTICSDBG=1`). Pomiar: droga 56,9 km/h → 0/0 i R 0x70;
  chodnik 58,2 → bump 0,161/0,081 i R 0x60; trawa 58,2 → bump 0,231/0,115 i shake 0,205/0,069; 25 raportów triggerów.
- 845: pas kabiny Stretch Limousine (32) zmierzony ze sztuki zamiast z tabeli gry (`spritescan.SpriteParts.
  _band_from_profile` + `_band_off_doors`, `door_rows` z doors.json w cars.py): Windscreen/roof/rear window
  53..59/60..167/168..175 -> 66..76/77..189/190..192, szyby w glb −0.453->−0.351 i 0.500->0.634, `SPLIT_SCREENS[32]
  = False`, clamp z t842 usunięty. carcheck 83/0, `--intersect` 44, `--slivers` 20 553, car 032 +34 tri.
- 846: `SharpenDetail` limitowany własnymi pikselami sprite'a (pSource; 3x3 zakres ŹRÓDŁOWYCH pikseli, nie
  upscale'u): bez czarnych obwódek wokół cienkich detali i ciemnych rimów wokół jasnych; Taxi 18,0 % tekseli
  zmienionych (p1 4->24), Tanker 15,7 % (p1 45->48), Container 23,5 % (p1 17->39, p99 184->159). Pomiar taboru
  (63/83 aut, 122 760 nieprzezroczystych px): detal 35 846 (29,2 %), z czego ridge 14 109 (39 %) — Container 1 841 z
  2 098; dither Containera i pierścień Tankera nie do rozdzielenia progiem/kontrastem/sąsiedztwem (zmierzone, opis
  w STATUS-3D) — otwarte.
- 847: haptyka dostrojona — chodnik (i blacha/drewno) w impulsach: `SurfaceFeel` z częścią ciągłą i impulsową
  (jedno uderzenie na płytę ~1,25 m, rytm od prędkości, cykl w całych krokach 30/k Hz: 7,5 Hz przy 35,7 km/h, 10 Hz
  przy 41–48 km/h; obwiednia `(1−phase)^sharp` bez wygładzania, faza odpoczywa na gładkiej nawierzchni); triggery
  zależne od pojazdu i jego prędkości: `MaxSpeedKmh` = udział we własnej prędkości maksymalnej (`GetMaxSpeed`,
  spada z uszkodzeniami), `MassShare` z `GetMass` (Bug 0 … Bus 0,61 … Tank 1); gaz
  `12 + (18 + 78·load)·grip + 52·weight·(0.35+0,65·speed)`, hamulec `10 + (85+65·weight)·speed`, wibracja przy
  blokadzie `120+45·weight` / Hz `34−10·weight`. Pomiar: Romero na szczycie 120/112, Bus 128/128, Bug 112/96,
  GT-A1 na szczycie 120/104 a przy 52,6 km/h tylko 64/56.
- 848: P4 — pas kabiny Hot Dog Dummy 3/4 (26, 85) = pas sztuki (sprite 20): `cars.shared_cabin_bands` +
  `SpriteParts(cabin_rows=...)`, 59..62/63..120/121..125 -> 28..35/36..161/162..170 (26), 52..56/... -> to samo (85);
  poprawione mapowanie wierszy drzwi z t845 (`z0/z1` -> wiersze sztuki); nowy test `carcheck.py` `door_band_off`
  (26 0.169, 85 0.128, 32 sprzed t845 0.041 → dziś 83/0); flota 553 082 tri, `--slivers` 20 649.
- 849: glinty na lakierze zwijane w lakier (Analyze, po ridge): wyspa detalu ≤3 px w całości w lakierze, ≥1,20x
  jaśniejsza i nie bardziej nasycona niż segment panelu -> lakier; 63 sprite'y: detal 51 050 -> 50 905 px (26 aut,
  max -20 px); G4 Bank Van 4 -16 (biała kropka na dachu, dwie niebieskie), Truck Cab 57 -14 (jasne okruchy przy
  lampach), Cop Car 11 -9; kropki lamp Anistona 2 zostają (przylegają do obrysu).
- 850: triggery spięte z wibracjami — `UpdateTriggers` dostaje `low + high` z kroku (`AfterStep`): RT `+ 90·shake`,
  LT `+ 72·shake` (sztywny) / `+ 45·shake` (blokada kół); na chodniku opór „odbija” w rytm impulsów 7,5/10 Hz
  (33,2 km/h: RT 80 → 72 → 64, LT 88 → 80 → 72), trawa 55,5 km/h: RT 96 / LT 128; na piechotę bez oporu przy
  celowaniu (LT) i spust RT tylko z bronią (`GetCurrPlayerWeapon`, pięści nic). Nowa opcja DUALSENSE (`kDualSense`,
  `port_dualsense`, domyślnie 1, CONTROLS → PAD obok VIBRATION; VIBRATION = rumble, DUALSENSE = triggery), teksty
  r2_577..579 w `kTranslations` i 7 plikach `_ui.txt`, `ui_translations.py check` 0 problemów; `port_dualsense = 0`
  → 0 raportów triggerów, 54 raporty rumble.
- 851: the original renderer's light cut from both views under MODERN LIGHTING — our own ambient (`PortDayNight::OwnAmbient`, map's `mAmbient`/`SET_AMBIENT` no longer read; white day, warm dusk, cool moonlit night at `REG2_3D_NIGHTAMBIENT` 0.30, `REG2_3D_OWNLIGHT=0` A/B) fed to the 3D `uAmbientLight` and the 2D `uAmbient`, and the 2D scene shader drops every baked face colour on all tile faces (`gbh_api.cpp` RenderVerts `shade = 255`), as the 3D `SceneFaceShade` already did in t831; lamps keep the level's colours and brightness. Measured vs clean HEAD (TPP street, `REG2_3D_WEATHER=clear`): day 0.1, dusk 0.7, night 0.1 /255 against t835's look; Vulkan night equal to GL.
- 852: "jasniejsze plamy" zwijane: komponent detalu ≤64 px, którego średni kolor to odcień farby panelu (hue
  ±0,15 rad, nasycenie 0,80..1,20x, luminancja 0,95..1,60x) albo wszystkie piksele są białawe (sat ≤0,18, ≥1,25x)
  -> lakier; 71 sprite'ów: detal 56 701 -> 53 750 px (-5,2 %), 58 aut (Box Truck 7 -174, T-Rex 51 -147, Aniston 2
  -131, Medicar 29 -79). Przód Anistona czysty, zniknął biały pasek i kropki.
- 853: P1 — relief z cieniowania sztuki jako geometria: `spritescan.relief_rows()` (25×5 high-pass) → `spec["relief"]`,
  `build_car.py` `LID_RELIEF` 0.006 m + `rounded_section(lid_relief=…)` (three-box tub i one-box), fade końców 5/14 %,
  `deck_surface`/`surface_x` podążają; 83 przebudowane, carcheck 83/0, `--intersect` 44, `--overlaps` 371,
  `--slivers` 20 642, flota 553 082 tri. Atlasy robocze w `build/atlas-dump` + `build/atlases` (poza gitem).
- 854: broń strzela dopiero po przejściu blokady spustu (DualSense): `pad.cpp` `GunTriggerDown()` czyta efekt prawego
  triggera (sekcja 0x02 = blokada pistoletu, 100..140 = oś 12849..17987) i w twin sticku na piechotę atak wciska się
  dopiero powyżej końca sekcji + 1,5 % skoku (18467), puszcza poniżej końca - 1,5 %; pięści, `port_dualsense = 0`,
  inny pad i klawiatura po staremu (próg 12000). `GTA2_INPUT` włącza `SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS`, bo w
  ukrytym oknie bez fokusa SDL gubił wychył triggera/pręta wirtualnego pada. Zmierzone: RT 0,45 (14745, w blokadzie)
  → attack 0; RT 0,60 (19660) → `gun trigger down at 19660`, strzał `attack 1 reload 20` w następnym kroku; puszczenie
  → `attack 0`; pięści 0,45 → `attack 1`; `port_dualsense = 0` 0,45 → `attack 1`; klawiatura DIK_LCONTROL działa.
- 857: P1 dalej — dach kabiny three-box bierze relief (`greenhouse_section(lid_relief=)`, `cabin_section_at`),
  21/83 aut z przesuniętym dachem (max 5,1 mm), pad lightbara Cop Cara `columns=24`; carcheck 83/0,
  `--intersect` 44, `--overlaps` 376, `--slivers` 20 608, flota 553 221 tri. Zmierzone i odrzucone: cab-box/
  traktor/czołg (sprzęt na pokrywie: 695 par), pociąg (alias żeber), beetle/przyczepa (kopuła 3-punktowa).
- 858: przejazd pociągiem = kamera top-down i zablokowana (`RideInTrain` w frame3d.cpp: ped kamery w aucie z
  `IsTrainModel`), bo tory biegną na poziomie 2 (tunele) i na estakadzie; `sRide`/`sRideTopDown` w `PollToggle`
  (`sTppOn = sView3DOn == 1 && !sRideTopDown`), wjazd z widoku 3D = nurkowanie V w dół (lądowanie w `PresentTpp`
  ustawia `sRideTopDown` zamiast wyłączać 3D VIEW), w trakcie jazdy V i przycisk kamery nic nie robią, przełącznik
  3D VIEW w menu tylko zapisuje wybór, wyjście wraca do wybranego widoku nurkowaniem; karty rekwizytów widoku 3D pod
  `sTppOn`; `REG2_3D_TRAINTPP=1` (A/B), `REG2_3D_RIDEDBG=1`; API `trains [board]` + `state` `view/ride`. Pomiar:
  22 wagony w bil, wejście Enterem i `trains board` → `view=2d ride=1`, V×3 bez zmiany, `port_view_3d` nadal 1,
  wyjście → `view=tpp ride=0`.
- 859: koszt klatki nocnej, cienie lamp i iskrzenie specular (zgłoszenie: "światła migoczą, cienie aut przeskakują,
  wydajność słaba") — lustro wody tylko gdy woda jest na ekranie (`waterShowing = WaterInView() && WaterVisible()`,
  `reflection` 0.8–5.0 → 0.02–0.03 ms), kafelki cieni lamp rankowane (najbliższe co klatkę, ten sam budżet
  `ceil(tracked/period)`; `deferred 9 z 13`, `drawn 4`), anty-alias specular z przechyłu reliefu
  (`bumpDev` skaluje gloss), przełączniki `REG2_3D_TILESPEC=0` / `REG2_3D_ENVCUBE=0`; zmierzone: brak migotania w
  statycznej klatce (0.4/255), fps 54/52 bez `shot`, GPU 100 % zajęte przez inne sesje.
- 858: P2 pierwszy kawałek — znak taksówek (51, 56) i belka SWAT Vana (52) jako zaokrąglone światła
  (`add_roof_pad` + `add_roof_pod` + rurka); bevel `box()` odrzucony (+49 752 tri / +16 212 sliverów), szwy drzwi
  na 0,6 mm odrzucone (13 aut, 240 par). 3/83 modeli zmienione; carcheck 83/0, `--intersect` 44, `--overlaps` 376,
  `--slivers` 20 608, flota 553 359 tri.
- 859: gałka ruchu na padzie skręca postacią na piechotę w widoku 3D — kamera podąża za jego własnym zwrotem
  (`frame3d.cpp`, gałąź kamery bez auta: `sYaw += diff * (1 - exp(-dt / kFootFollowTau))`, `kFootFollowTau` 0,85 s,
  bramki `port_MoveStickDeflected()` (nowe w `pad.cpp`: drążek/d-pad pada, nie W/A/S/D), `sLookAgo > kFootFollowIdle`
  0,35 s (zerowane w `PollMouse` przez prawy drążek i mysz), `mVelocity > 0`, `!TppAiming()`), `REG2_3D_NOFOLLOWPAD=1`
  (A/B). Zmierzone: `pad.leftx = 1` → `yaw` −1,7 rad/s, koło ~1,25 komórki co 3,6 s; + prawy drążek → −2,7 rad/s
  (podążanie wyłączone); + LT → `aim=1.00`, `yaw`/`rot` stoją; klawiatura i `REG2_3D_STRAFETEST`/`WALKTEST` bez
  zmian (`yaw 0.000`); `REG2_3D_NOFOLLOWPAD=1` → stary strafe.
- 860: R4 — półszerokość sylwetki z pokrycia alfą (sub-piksel): `row_half` w cars.py + `SpriteParts.alpha`;
  zygzak floty 0.00384 → 0.00290, 83 specy i modeli; carcheck 83/0 (plan 0.9574), `--intersect` 44 → 30,
  `--overlaps` 373, `--slivers` 20 501, flota 546 640 tri (−6 719).
- 861: lakier nigdy na szybie — `isClassGlass` (klasa szkła ORAZ nasycenie ≤ 0,40; ciepłe plamy czytane jako
  szkło zostają lakierem), wyjątek połysku nie omija już klasy szkła, przebiegi gloss/foldWashOut/glint/light-patch
  pomijają szkło. 77 sprite'ów: szkło w lakierze 1 628 -> 798 px, detal 57 480 -> 58 226; Tank 156 -> 0,
  Truck Cab 122 -> 12, Garbage 49 -> 2, 54 33 -> 0, 38 32 -> 0.
- 862: kogut nigdy lakierem — `isBeacon` (materiał 7, waga farby < 0,5) blokuje wyjątek połysku, pętlę kandydatów
  połysku, foldWashOut i przebiegi glint/light-patch; 77 sprite'ów: piksele lampy alarmowej w lakierze 151 -> 0,
  detal 58 226 -> 58 442 (Cop Car +163, G4 Bank Van +38, SWAT Van +23). Pełny veto na klasy nie-farb (chrom/trim/
  soczewki) odrzucony: 8 488 px wraca jako detal = powrót jasnych plam (mapa klas czyta połysk jako chrom/soczewki).
- 863: R9 — filtr odblasków w `parts.details`: `DETAIL_DIFFUSE_GRADIENT = 0.25` (gradient obwodu plamy vs kontrast
  lakieru) i `DETAIL_ORNAMENT_PEAK = 0.0` (ozdoba musi być jaśniejsza od lakieru 2–3 px dookoła); zniknęło 17 ozdób
  i 18 wlotów (Box Car 6 dach/skrzynia 231/197 px, Tanker 55 dach, hot dogi, pociąg 60, Truck Cab 63 opona, Meteor 48
  lampy), 19 specy, 3 modele (006, 055, 078). carcheck 83/0, plan 0.9574, `--intersect` 30, `--overlaps` 373,
  `--slivers` 20 493, flota 546 584 tri.
- 864: stożek światła auta na wysokości reflektora z modelu (`Model::mLampFront`/`mLampRear`,
  `PortModels3DDraw::HeadlampNear`, `GatherFrameLights` podnosi beam z ziemi na lampę: 2.00 → 2.12–2.21),
  wielkość stożka z wysokości lampy (`wide = 2·lampAbove·mist`, 0.70 → 0.29–0.49), a światła samochodów znów
  rzucają cienie (2 najbliższe snopy w promieniu 14, `tan` 1.8; `REG2_3D_BEAMSHADOW=0`); koszt cieni lamp
  0.70 → 0.95–1.02 ms, fps bez zmian (144), brak `ring gfx timeout`.
- 865: skrzydła maski (`wing_top_section`) — profil na stałych punktach `u = (j+1)/(n+1)` zamiast próbkowania po
  długości łuku (wierzchołki nie wędrują już przez grzbiet i dolinę), `lid_edge` = wierzchołek najbliżej `x_edge`;
  nowe `wing_fade_rows()` daje stacje co 2,2 cm tam, gdzie skrzydło wraca do zwykłego przekroju (Medicar
  `MEDICAR_WING_FADE = 0.36`, Cop Car `WING_FADE = 0.22`) zamiast 11 rzędów z t824. Medicar 34 5 645 -> 5 442
  twarzy, Cop Car 12 6 098 -> 6 040; carcheck 83/0, plan 0.924 / 0.961, `--slivers` 166 -> 161 i 340 -> 353.
- 864: szyba nigdy nie jest dekoracją — komponent klasy szkła biegnący przez karoserię (4-spójny, ≥ 40 px, wiersz
  ≥ 35 % szerokości nadwozia) traci bit detalu i dostaje lakier panelu; detal 58 442 -> 54 033 (-4 409, 21 aut).
  Odrzucone: ignorowanie każdego piksela klasy szkła (7 146 px) — model czyta szare elementy (kołowrót Fire Trucka
  104 px / 29 %, kratki vanów) jako szkło i lakier wychodził w kropki.
- 867: R6 zmierzone i odrzucone (wpis w CARS-PLAN): „sztywny koniec" w `fit_sprite_bounds` daje detalom pełną
  głębokość (grill 12.9 -> 24.8 mm, `--slivers` 20 220) ale zwęża nos na 45/83 autach (pierwsza stacja: 78
  174 -> 125 mm wobec 173 sztuki), plan 0.9574 -> 0.9564; klamrowanie osi koła (45: 0.9723 -> 0.9580,
  7: 0.9694 -> 0.9509). Kod bez zmian.
- 868: P6 krok 1 — `screen_bow_warp` bez wymogu `windscreen_measured` (bow jest mierzony w tych samych wierszach, z
  których budowniczy stawia szybę): łuk szyby dostało 10 aut z pasem z tabeli (32 bow z artu 3,50 px -> model
  0,0125 m, 7 2,95 -> 0,0079, 33 1,00, 86 1,00, 56 0,62, 34/41/18 0,50, 75 0,38, 17 1,31); three-box w loftcie
  kabiny, cabbox/onebox szyba `follow=True`. carcheck 83/0, plan 0.9574, `--intersect` 30, `--overlaps` 373,
  `--slivers` 20 493 -> 20 514, tri bez zmian.
- 868: (1) `closedPaint` — połysk zamknięty w farbie (≤ 32 px, brzeg ≥ 80 % lakier, ≥ 1,45× jaśniejszy) zwijany do
  segmentu: detal 54 033 -> 52 875 (Pickup 36 -29 = jego dwa złote chevrony na masce, Spritzer -111, Bus -88);
  (2) kolor lakieru = średnia własnych pikseli klastra w HSV (kołowa średnia odcienia, średnie nasycenie i
  jasność, waga sat^2+0,01, okno 25..85 percentyla jasności), `HsvToRgb` zamiast mediany kroku histogramu: Bug
  88,51,42 -> 129,86,66, Cop Car 34,59,93 -> 61,91,137. Razem detal 54 033 -> 52 372 (-1 661).
- 869: światła aut — soczewka = pas wierzchołków przy przodzie/typie (`kLampBand`, `mFrontZ`/`mBackZ`), źródło
  promienia wysunięte przed maskę (`bodyAhead + kHeadlampClear` 0.10) żeby auto nie cieniowało własnego światła;
  kamera: `kCameraDistance` 0.78 -> 0.74, na piechotę `kFootPitchRaise` +0.04 (oko 0.507 -> 0.475), w aucie boom
  1.72 -> 1.63; świat: tekstury batchy w tablicach zamiast `std::map` na batch w każdym przebiegu (world 0.36–0.43
  -> 0.26–0.29 ms, 0.19 ms/3690 batchy; fps 140 -> 218 przy vsync off).
- 870: lakier skrzydeł maski wg sprite'a — `wing_edges()` (dolina `x_edge` + grzbiet `x_crest`) i
  `BodyState.wing_zone` zapisywane przez Medicara (34) i Cop Cara (12); `bake_plan_uv()` daje górnym twarzom na
  zewnątrz doliny rolę `flank` (lakiier boku — czerwony/navy pas sprite'a), a ścianie doliny przy masce rolę `roof`
  (kremowe). Geometria bez zmian (ta sama liczba trójkątów), carcheck 83/0, plan 0.9236 / 0.9609, audyty bez zmian.
- 871: P2 lusterka — `add_mirror_head` (4 pierścienie zaokrąglonego prostokąta, podstawa `max(flank)+0,6 mm`,
  czapka 0,60) zamiast pudełka wiszącego 1,5 mm od burty; 27 aut (onebox/cabbox/ciągnik/beetle), three-box ma
  własną płytkę. Pierwsza wersja czytała burtę punkt po punkcie i cięła lakier (8/21/38/41/58/63: 8/121/36/32/16/8
  par) → płaszczyzna `max(flank)` wróciła do 0. R7 zmierzone i zamknięte: 12 pontoonów bez `hood_shape` nie ma
  catwalku (dołek 0,10–0,49 przy u 0,19–0,77, krawędź koloru 0,01–0,34; ten sam detektor myli się na autach ze
  zmierzonym catwalkiem). carcheck 83/0, plan 0,9574, `--intersect` 30, `--overlaps` 373, `--slivers` 20 514,
  flota 548 624 tri (+2 268).
- 872: P2 tablice — `add_plate`: 8-punktowy zaokrąglony prostokąt (cięcie 0,5 krótszego boku) z ręczną czapką
  (prostokąt + 4 trójkąty narożne + 4 pasy); czapka-8-kąt dawała +2 slivery na tablicę (igła 97 x 5 mm) i 20 590
  sliverów, ręczna wraca do 20 502. 72 modele, +1 548 tri / +1 720 vert; carcheck 83/0, plan 0,9574, `--intersect` 30,
  `--overlaps` 373, `--doubles` 0. Odłożone: zaokrąglenie końców zderzaków (~+4 000 tri).
- 873: P2 grille trójbryłowe — generyczny nos z ciemnego `box()` na chromowaną ramkę (`add_front_ring`) + ciemną
  płaszczyznę (`rrect_face_fan`) + 3–5 pionowych listew; 19 aut. Trzy poprawki od sliverów: listwy pionowe (poziome
  60 x 2,2 mm po `fit` = igła), ramka >= 8,5 % półszerokości grilla (5 mm na 131 mm = 0,0197), promień narożnika >=
  ramka + 4 mm. carcheck 83/0, plan 0,9574, `--intersect` 30, `--overlaps` 373, `--slivers` 20 502, flota +2 268 tri.
- 874: P2 końce zderzaków — `curved_bumper`: 3 dodatkowe pierścienie na koniec (|s| 0.934/0.97/1.0) i zwężenie
  **tylko wysokości** belki na ostatnich 12 % (`end_scale = 1 − 0.48 t²`). Wersja zwężająca też głębokość spadła
  w planie (0,9574 -> 0,9570, 14 Eddy 0.9887 -> 0.9862); tylko-wysokość trzyma plan co do 1e-6. 75 modeli, +7 056 tri;
  carcheck 83/0, plan 0,9574, `--intersect` 30, `--overlaps` 373, `--slivers` 20 502, `--doubles` 0.
- 875 (3D silnik): frustum i occlusion culling w jednym miejscu (`port/3D/cull3d.*`, `PortCull3D`): widok +
  test sfery/pudełka 8 narożników, siatka okluzji 96 x 54 (maski = wypukłe powłoki rzutów brył masy, głębokość
  najdalszego narożnika; chowa tylko pudełko w całości za bliższą masą), bramka klastrów 32-komórkowych
  (44 z 64 w widoku) i moc (6 203 z 72 743 komórek, 1 086 pudełek). Siatka off w widoku top-down (izometryczny
  rzut 2D). A/B on/off = szum klatek na 16 widokach (GL i Vulkan). Bilans: 84 z 5 787 batchy mniej (1,5 %),
  koszt siatki 0.045 ms/klatkę — neutralnie; zysk wymaga drobniejszych batchy (bake). Przełączniki:
  `REG2_3D_OCCLUSION=0`, `REG2_3D_NOCLUSTER=1`.
- 876: P2 lusterka three-box — `add_flank_plate` 8 x 7 mm → `add_mirror_head` (18 x 10 mm, 4 pierścienie, czapka
  0,60) z `ground = mirror_ground`; stopka tylko na lakierze (nad szybą drzwi cięła: 005/013/035/036/037), podstawa
  z siatki 7 x 5 (081 zagięcie ściany); 48 modeli, +3 596 tri. carcheck 83/0, plan 0,9574, `--intersect` 30,
  `--overlaps` 373, `--slivers` 20 502, `--doubles` 0.
- 877 (światła): ta sama obróbka dla świateł — `GatherFrameLights` (frame3d.cpp) testuje każdą latarnię listy
  `PortCull3D::SphereInView` (zasięg + 1,5 komórki na halę) i `SphereOccluded` przed rankingiem; snopy (reflektory)
  bez testu, widok top-down bez testu. Noc: zebrane 1 753 -> 1 092 poza widokiem, 0 za masą, 661 zostaje; lista
  shadera nadal 256 (widocznych latarni jest więcej), sloty cieni lamp 4/16 jak wcześniej; CPU 16,08 -> 15,42 ms
  z kręcącą się kamerą; Vulkan bez zmian; A/B nocy (6 klatek uśrednione) w szumie migotania lamp. Przełączniki:
  `REG2_3D_LIGHTCULL=0`, `REG2_3D_LIGHTCULLDBG=1`; `PortPass3D::ActiveDynLightCount()`.
- 878: sześć aut z szklaną kopułą (Beamer 5, Minx 12, Morton 34, Maurice 35, Arachnid 38, T-Rex 51) — przejście
  t864 „szyba to nie dekoracja" przepuszcza teraz **kanopię** (komponent klasy szkła ≥ 25 % długości nadwozia
  w wierszach i ≥ 0,70 jasności farby), zostaje detalem; nowe `Analysis::mRoof` = kolor kafla dachu = średni kolor
  taśmy kanopy × mShade (było mTop = brąz karoserii); detal 52 372 -> 54 384 (+2 012, tylko te sześć).
- 879: wibracje działają na każdym padzie (Xbox/XInput też) — cały tor drgań (zdarzenia `port_Rumble` i ciągły
  `port_SurfaceRumble`) idzie przez `SDL_RumbleGamepad` bez testu typu pada (SDL na Windows: XInput `XInputSetState`,
  low→`wLeftMotorSpeed`, high→`wRightMotorSpeed`); tylko efekty adaptacyjnych triggerów (`port_SetAdaptiveTriggers`
  wymaga `SDL_GAMEPAD_TYPE_PS5`) i próg strzału z blokady triggera (`GunTriggerDown`) są DualSense-only. Zmierzone
  (ukryty bieg, bil, wirtualny pad bez `GTA2_TEST_PAD` = typ STANDARD): upadek z `tp 44.5 102 9` →
  `[haptics] event 0.285 0.228 for 120 ms` → `GTA2_INPUT: rumble 18431 15359 at 3308` → `rumble 0 0 at 3318`,
  zero raportów `triggers`.
- 880: sześć aut z miękkim dachem (Beamer 5, Minx 12, Morton 34, Maurice 35, Arachnid 38, T-Rex 51) — taśma
  nie jest szybą: staje się własnym **segmentem lakieru** (kolor = średnia własnych pikseli taśmy: kołowa średnia
  odcienia, średnie nasycenie i jasność, okno 25..85 percentyla jasności) i płaskim lakierem na planie; `mRoof`
  = ten sam kolor. Detal 54 384 -> 52 372 (-2 012), paint +2 012 — tylko te sześć; `MedianOf` usunięte.
- 881: ramka wokół miękkiego dachu (6 kroków w głąb pikseli detalu od taśmy) też znika — piksele dostają lakier
  karoserii (mLabel = mFillLabel, mPaint 255, mDetail 0); detal 52 372 -> 51 129 (-1 243) na tych samych sześciu
  autach: Beamer 5 -100, Minx 12 -228, Morton 34 -224, Maurice 35 -263, Arachnid 38 -217, T-Rex 51 -211.
- 882: ostatnie przecięcia `--intersect` 30 par (17: 8, 22: 14, 30: 8) → **0**: `tub_edge_half(z)` (ściana kabiny na
  cięciwie kadłuba, `cabin_base_half = min(tub_half, tub_edge_half)` — Land Roamery 022/030) i stacje kabiny przed
  osią w `zs` paska archu `build_cabbox` (Fire Truck 017; wariant „wszystkie stacje" dawał 17 → 28 `--overlaps`);
  51 modeli, +645 tri / +583 vert, plan 0,9574, `--overlaps` 373, `--slivers` 20 516 (+14), `--doubles` 0, `--doors`
  czysto.
- 883 (Android): bez miękkich cząstek na telefonie (`SoftFxDistance` 0 na Androidzie — znika blit głębi 3D
  targetu; models 1,04–1,08 -> 0,76–0,95 ms), daleki LOD siatek (`REG2_3D_MESHLOD` Android 20, desktop 0;
  siatki < 1/8 największej siatki modelu pomijane w kolorze: 747 instancji / 1 710 drawów -> 1 435, -17 %,
  A/B w szumie klatek), budżet quadów efektów (`REG2_3D_FXREACH` 60 / `REG2_3D_FXCOUNT` 900 na Androidzie),
  `REG2_3D_MESHDBG=1`.
- 884: `--overlaps` 373 → **131** (−242): tył vana — szew/klamki/listwa pasa (12 aut, 190 par, każdy detal 1 mm
  dalej od tyłu) i dach lodziarni 027 (52 pary, gałki +1/1,6/2,2 mm); 12 modeli, tri bez zmian, carcheck 83/0,
  plan 0,9574, `--intersect` 0, `--slivers` 20 516, `--doubles` 0.
- 885: włosy. (1) `hair_cap()` — wysokości rzędów z easem `ty = 1 − (1 − t)^1.25`: sekcje czerepu maleją szybko
  (0.433·s przy 0.0302 → 0.14·s przy 0.0337), a równo rozłożone rzędy zostawiały jeden czworokąt na całą kopułę,
  którego cięciwa wcinała się do 1 mm w skórę z tyłu — na długiej fryzurze (hair 1) skóra prześwitywała w koronie
  (+0.79 mm na 21 komórkach siatki 1 mm → −0.40 mm, 0 komórek; wszystkie fryzury mają teraz ≥ 0.4 mm zapasu).
  (2) nowy `hairline_curve(points)` — monotoniczny spline Hermite'a (Fritsch-Carlson) przez punkty kontrolne;
  `_RECEDE_EDGE` (bohater, hair 9) na 11 punktach: 13.0 płasko do 24°, szczyt 19.6 przy 56°, 3.0 przy 82°, kark −17.0
  — zaokrąglony zakole zamiast cięcia V (stara linia: 20.7 przy 52°, 8.8 przy 68°, 1.6 przy 75°).
  (3) hair 8 (mop): linia włosów 0.0156 / 0.0086 / −0.0040 / −0.0250 (było 0.0138 / 0.0042 / −0.0080 / −0.0275),
  grzywka 0.0062 → 0.0042 (z taperem 0.0024), zamek przy skroni 12 → 7 mm: grzywka kończy się 1.3 mm nad brwią,
  brwi znów widać. (4) hair 5 (kucyk): boczne pasma przy głównym (x 0.0056 / 0.0100 / 0.0114 / 0.0092, promienie
  0.0026 / 0.0036 / 0.0028 / 0.0009), główne 0.0066 / 0.0062 / 0.0048 — kucyk to jedna kępa, nie trzy zęby.
  Pomiar: trójkąty bez zmian (50 129), wierzchołki 31 236 → 31 259, 0 zdegenerowanych / duplikatów / non-manifold,
  krawędzie brzegowe 9 327 → 9 375 (hair 8 +50, hair 9 −2), z-fighty 0 na pięciu zestawach, buildy 0/1/2, ukryty
  bieg 139 modeli / 765 962 trójkątów / 0 błędów.
- 884 (streaming): audyt `REG2_3D_FRAMELOG` (mediana 6.94 ms; reszta to przeskoki vsync) — jedyny pewny zator to
  ładowanie poziomu: 770–780 ms ([stream] level). Cache binarny programów shaderów (`glGetProgramBinary`, klucz =
  źródła + nagłówek + atrybuty + stringi sterownika, `~/.local/share/reG2-3D/shadercache`): 213 ms kompilacji -> 5.4 ms
  (bez cache Mesa, jak na telefonie); prewarm w `GLRenderer::BeginScene` (`stream3d.*`, 4–13 ms na pierwszej klatce);
  Android low profile: bez reliefu (`BumpEnabled` = `!PortShader::LowProfile()`) i bez mapy specular (`Config::mSpec`)
  — relief 334 -> 25 ms, ładowanie 780 -> 445 ms (−43 %), obraz ten sam (A/B: 0 px na znaku, reszta szumu);
  budżet przebudów arkuszy aut `REG2_3D_SHEETBUDGET` (3 ms).
- 887: pickupy z generatora skryptu (dźwig/kruszarka) — `IsModelledPickup` obejmuje także definicje bazowe
  64..108 (klony 200..244: `PickupModelIndex` = +136; `kDecidePowerupGenTypes` = 65..73 bronie 1..9 i 94..103
  powerupy 2..11 to wszystkie nagrody kruszarki) i obiekt 175; nowy model `obj_175.glb` (walizka, `animated_2`,
  `code_obj1` 10..14, 148 trójkątów, 0.25 komórki) w `build_pickup.py`; w grze 140 modeli / 0 błędów,
  `REG2_3D_TESTOBJ=97,175` i `65,70,102` → moneta $, walizka, smg i strzelba jako modele 3D.
- 888: `--overlaps` 131 → **45** (−86): Transporter 066 (reling stoi na decku, stopa ramy haka 1,4 mm pod
  podłużnicami), Tank 054 (nieparzyste koło jezdne 0,6 mm głębiej), podłoga wnętrza drzwi 0,6 → 1,2 mm nad podłogą
  kadłuba (067/068/059 vs pasek archu); 17 modeli, tri bez zmian, carcheck 83/0, plan 0,9574, `--intersect` 0,
  `--slivers` 20 514, `--doubles` 0.
- 889: kask (policyjny/wojskowy, 5 looków na ciele 316). Audyt warstw ubrań w zbliżeniu: rondo kasku było muszlą —
  pierścień rantu `1.230·skull + 5.6 mm` u boków (35.5 mm przy 24.3 mm czaszki, 11 mm przed nią) i daszek
  `0.0090·cos⁵(a)·(1−2.5t)` (14 mm na rincie) z obniżeniem `−peak·0.30` (4.2 mm): przedni rant spadał do 6.97 mm nad
  stawem głowy, **poniżej górnej krawędzi brwi (8.8 mm)** — brwi były schowane pod rantem, oczy ucięte u góry, profil
  czytał się jak daszek czapki. Teraz pierścienie `(-0.22, 1.180, 0.0032), (-0.06, 1.200, 0.0040), (0.08, 1.185, 0.0028),
  (0.28, 1.180, 0.0022), (0.52, 1.200, 0.0022), (0.76, 1.250, 0.0020), (1.00, 1.320, 0.0018)`, daszek `0.0036`, bez
  obniżenia y: 8.5 mm przed czaszką u boków, rant z przodu na 11.15 mm (2.4 mm nad brwią), zasięg przodu rantu
  53.75 → 43.7 mm. Trójkąty bez zmian (50 129), z-fighty 0 na pięciu zestawach, buildy 0/1/2, ukryty bieg z testem
  `TESTPEDMODEL=316 TESTPED=0` — twarz i brwi widoczne pod rantem, kask od tyłu to gładka kopuła.
- **Turn 890 — pomiar bez vsync i kadencja kaskady near.** Przy `port_vsync = 0` (1440p, TPP 44.5,102, dzień): **414-422 fps** (2.41 ms, GPU 2.49 ms — gra jest GPU-bound), noc 333 fps (3.01 ms), sufit CPU ~700 fps (`REG2_3D_RENDERSCALE=0.4`), profil Androida 909 fps. Największy pojedynczy pass to kaskada near (8192², 0.73 ms = 28 % klatki), rysowana co klatkę, bo ktoś na ulicy zawsze się rusza. `PresentTpp` (`frame3d.cpp`) ogranicza teraz jej redraw **częstotliwością** — `REG2_3D_NEARSHADOWHZ` (domyślnie 160, `0` = co klatkę): rama mapy (box, słońce, świat) rysuje się od razu, a zmiana samych casterów czeka na tick. Klatka 2.71 → 2.41 ms, **370 → 414-422 fps (+12-14 %)**, GPU −29 %; tryb Vulkan-only bez zmian. Mniejsza mapa 4096 odrzucona (8 % pikseli w południe).
