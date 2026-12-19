# Next session plan (written at the end of turn 259f, 2026-12-19; items 1,2,3,4,7,12,13 done in turn 260, item 5 in turn 261, items 8 and 10 in turn 262-263)

The user's list for tomorrow, in their order, with what this session already found about each item and the notes
that will save time in a fresh context. Everything here is still **open**; the 3D docs (`STATUS-3D.md`,
`README-3D.md`, `PLAN-3D.md`) are up to date through turn 259f (commit `893e520eb`).

## 1. [DONE — done turn 260: `Instance::mAlwaysDrawn` + `Add(..., true)` for the crane mast] Crane mast drawn only from close (draw range)

The mast model (`obj_137.glb`, drawn by `AddCraneArt` in `Source/3D/frame3d.cpp`) appears only when the player walks
right up to it. Cause to check first: the model pass in `Source/3D/models3d_draw.cpp` fades/culls every instance by
`FadeAt(viewDist)` (the game's own ~10.6-cell body drawing range) — only map trees skip it
(`pModel->mKind == 4`), see `fade = (pModel && pModel->mKind == 4) ? 1.0f : FadeAt(viewDist);` around line 5257.
The crane art (flat sprites, `AddFlatSprite`) is not affected, so only the model part vanishes → give the crane mast
(and any future static map decor model) an exemption, e.g. a `Model::mKind` for objects or a per-instance
`alwaysDrawn` flag set by `AddCraneArt`. Verify with the test crane from ~10–20 cells (`REG2_3D_TESTCRANE=<x>,<y>,<a>`).

## 2. [DONE — done turn 260: tailgate panel with lip/hinges/handle/ribs, split rounded front and rear screens, pickup height 0.72] Pickups (41 Pickup, 69 U-Jerk Truck) — body work

- **Tailgate**: it is a flat `TRIM`/`PAINT` face now (`build_cabbox` in `tools/models/blender/build_car.py`, the pickup
  block added in turn 259). Build a real tailgate: a hinged panel with thickness, a top lip, hinges and a handle,
  standing proud of the bed's rear wall.
- **Screens**: rounded corners (the band measurement / `glass_band_params` default), and these two carry **two panes**
  — split the front and rear screens in the middle (a centre pillar), as the sprite shows.
- **Cockpit too tall**: lower the cab of both pickups (`cab_top` / `setup["height"]` in `build_cabbox`); the user
  dislikes the current proportion.

## 3. [DONE — done turn 260: cabbox/tractor screens via `add_screen_glass_panel`, split posts for truck/tractor/beetle/buggy, band cap 0.90, all 83 rebuilt] Rounded screens on every car (asked more than once)

- Round **all** screens on **all** 83 models — the box/cab/tractor builders still square off (the turn 258 default of
  `GLASS_CORNER_DEFAULT = 0.22` only covers what goes through `glass_band_params`).
- Re-read the car sprites for the front screens: put the **dividers/pillars** (przedziałki) where the art has them.
- Shrink screens that are stretched over the whole edge (`glass` bands measured too wide).
- Do a full pass over the roster with `tools/models/modelviewer.py` / `tools/models/render_model.py` and
  `tools/cars/car_anatomy.py --doors`; `tools/audit/audit_car_models.py` is the offline check.

## 4. [DONE — done turn 260: `tail_sink` smooth taper + rounded tip, fins/diffuser/exhausts follow the tail surface, tail lamps on the sunk tail] Schmidt (which car number — look it up in `tools/cars/vehicle_types.py`) — finish and smooth the tail

The tail needs completing and smoothing (the user's words: "trzeba uzupełnić i wygładzić").

## 5. [DONE — done turn 261: `arch_liner` radius `arch_radius + max(18 mm, 5 % width)` clamped above ground, `dense_z(reach_scale=wheel_scale)` in onebox, arch stations + bed-side arch cut (`bed_bottom`) and cargo arches in cabbox; 8 pre-existing trailer overhangs only] Wheels and wheel arches on every vehicle

Lots of cars have wheels sinking into / overlapping the arches. Audit all 83: `arch_radius`, `wheel_scale`,
`wheel_radius = car_wheel_radius(...)` and the arch lip (`add_arch_lips`) — the builder computes the arch from the
wheel radius and the stations, so a shared fix in the wheel/arch helpers should cover most of the roster.

## 6. Another sprite pass: details and ornaments per car

Focus on the bonnets/grilles ("maski"), extract what the sprite draws and give each car its own features. The details
must sit on the body (no floating trim) — remember turn 258 removed the belt strip, the measured vent plates and the
belt-height mirror box for exactly that reason; do not reintroduce detached pieces.

## 7. [DONE — done turn 260: `BlurPaintTexture` after the Lanczos upscale (sigma 0.55 source texels x scale, `REG2_3D_CARBLUR`)] Lacquer (paint) — next step

Upscale the car sprite texture as far as possible, then apply a **stronger blur**, then use that as the paint
texture, so single pixels are blended away. Code: `PortModels3DDraw`'s car texture planning (`PlanTiers`,
`UploadSpriteTextures`, `CarTextureScale`/`CarTextureTier`) plus `REG2_3D_CARPAINT` / `REG2_3D_CARTEXSCALE`.

## 8. [DONE — done turn 262: `BestBoomPitch` takes the smaller of the lift/duck turns (no lift-first hand-over), the fit offset always eases, new `BestBoomYaw` slides the boom up to 0.12 rad along a grazing wall (`CameraYaw()` includes it), switches `REG2_3D_DISTSCALE` / `REG2_3D_NOYAWFIT` / `REG2_3D_FITYAW`] Camera through narrow passages

The camera still jumps in narrow gaps. `frame3d.cpp` has the bisection-based duck/distance search
(`kCameraDuckMax`, pitch bisection around line 1639) and the easing added in turn 258 — look at the per-frame target
jumps in tight geometry and smooth the distance/pitch instead of clamping hard.

## 9. NPC down states

NPCs still stand after being shot, thrown out of a car or hit; in the top-down view the sprite falls. There is
`PedIsDown` (reads the animation state) and `ProneAnim` (turn 258: arms now roll in the body's plane instead of
raising). Remaining: trigger the prone pose from every knockdown source (death, car exit throw, collisions) and fix
arms still detaching from the body in that pose. Test switches: `REG2_3D_TESTPEDMODEL=<ped>`,
`REG2_3D_TESTPRONE=<fall>[,<dir>[,<pose>]]`.

## 10. [DONE — done turn 263: vest, placket and buttons weighted per spine bone (like the shirt), placket recessed to ~1.5 mm, vest hem 2 mm deeper; measured shirt-outside-vest verts 16/27 → 0/1] Player model and the vest

The hoodie/sweater shows through the vest while walking (mesh interpenetration between the torso layers). Check the
ped rig (`tools/models/blender/build_ped.py`) and the vest geometry / offsets, or the walk animation's spine bend.

## 11. Weapon hold and walk animation — more bones

One pass was not enough; the body is too stiff. Add more skeleton joints (spine, shoulders/upper arm twist, wrists)
in `BuildBones`/`JointAnim` (`Source/3D/models3d_draw.cpp`, around lines 3900–4800) so the arms and torso bend
instead of the whole body swinging as one block.

## 12. [DONE — done turn 260: `EnsureOcean` water ring at the level water height drawn with the water material] TPP map edge — the void where the border wall was

The border collision wall was removed in turn 259 (user request). Now the edge shows empty space; the user suggests
an endless water plane to the horizon. The level already has water (tile 608..619) and a water mirror plane
(`SetWaterSurfaceZ`); an "ocean" quad at the map edge (or a horizon ring) in front of the sky pass is the way to go.

## 13. [DONE — done turn 260: `NoteTppCar` skipped for the player ped's `get_car()`] Vehicle sprite above the radar

Do not draw the "car you are in" sprite in that HUD preview, even when the camera looks at the car — find where the
HUD vehicle sprite is chosen (`Source/3D/tpphud.cpp`).
 
## 14. Optimisation and a Vulkan migration assessment

Analyse and give a plain answer: would moving to Vulkan break the work so far? What would it gain? (The renderer is
`port/renderer/gl_renderer.cpp` + `Source/3D/pass3d.cpp`, OpenGL 3.3 core through a small function table
`gl_funcs.hpp`, so the drawing is already batched and shader-driven.)

## 15. What is the top-down engine written in, and which libraries can be upgraded?

Answer for the user: the game logic is the original GTA2 C++ (reG2 decompilation), the port layer is
`port/` (SDL3, OpenGL, Enet, SDL3_image, bzip2 = SDL3_image's dependency, zlib, libarchive, unshield), 3rdParty has
the rest. Check `port/CMakeLists.txt` and `3rdParty/` for pinned versions and list what can be bumped.

## 16. 3D documentation review

Re-read `docs-3d/STATUS-3D.md`, `README-3D.md`, `PLAN-3D.md`, `TEST-API.md`; update them and check what of the
status is still open.

## 17. Windows build with MinGW

The user has MinGW on Linux. Check whether the toolchain file exists (`port/toolchain-mingw64-clang.cmake`), then
which external libraries need to be fetched/built for Windows (SDL3, Enet, zlib, libarchive, unshield, bink?). Try a
cross build and document what is missing.

## 18. Code review — propose further improvements

Read our code (the 3D layer) and propose what else is worth doing; the user wants to know what is recommended.

## Notes carried over from this session (turn 259 / 259b–259f)

- **Top-down water still needs a real verification**: the water flag now comes from the tile number
  (`PortWorld3D::IsWaterLidTile` → `kGbhFlagWater` → `RS_WATER`, `MapRenderer.cpp` +
  `port/renderer/gbh_api.cpp`), and `SceneWater` lifts its Fresnel floor when `uReflectionOn` is 0. Measuring with
  `REG2_3D_WATERDBG=1` still printed `0 water` for the pond at Ukita (the tiles it draws are 600..660, none of them in
  the water list 608..619) — so either that pond is not "water" art in the game's own tile spec, or the 2D draw path
  is still missing something. Find a spot where the 2D view really shows the sea and confirm the counter.
- **Mirrored texture**: the gantry-mounted box near cell 147,18 level 3 — in TPP the sprite shows the art from the
  other side, in top-down it is right. Look for an object sprite drawn as a mirror/flipped quad (or a model with
  mirrored UVs).
- **Colour parity 2D ↔ TPP**: `tools/audit/audit_colour.py` still cannot match the two views (match < 0.45); 3D is
  about 1.2 × brighter and bluer. Fix the matcher first, then the colour.
- **Bridge/overpass clearance is exactly one cell**: the bake puts the deck's underside at the road top of the level
  below, so a truck only clips if it is taller than a cell. Trucks were lowered in turn 259 (Truck Cab 0.68, Bus
  0.78 of a cell). If a truck still clips somewhere, raise the deck's soffit (thin the deck slab), not the truck.
- **Ledger check reads committed state** (`git diff <merge-base> HEAD`), so run
  `python3 tools/repo/upstream_report.py --check` **after** committing, not before.
- **Build**: `ninja -C build-cmake reg2` (binary `build/reg2`, assets staged into `build/assets`);
  `tools/models/blender/build_crane_mast.py` builds `obj_137.glb`; car models are rebuilt with
  `blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- assets/specs/cars/car_spec_NNN.json assets/models/cars/car_NNN.glb`
  (loop over all 83, then copy to `build/assets/models/cars/`).
