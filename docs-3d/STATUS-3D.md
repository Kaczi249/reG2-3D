# STATUS — reG2-3D

Status as of 2026-12-12. Working document; `README-3D.md` says *how*, this file says *what and at what stage*.

## Done

- ✅ **`reG2-3D` = a copy of reG2**, `Source/` untouched (55 MB).
- ✅ **Build works**: `cmake -S port -B build-3d -G Ninja` with `toolchain-linux64-clang.cmake`,
  311/311 targets, `build-3d/reg2` (5.2 MB). Dependencies: `unshield` (pacman), SDL3, clang 23.
- ✅ **The game starts and runs**: 2560×1440, OpenGL ES 3.2 (Mesa) on RX 9070 XT, `.bik` intro,
  PipeWire sound, exit via "Autosave: save and quit" with code 0.
- ✅ **Assets prepared**: `GTA2 DATA/addons/` — 77 `.glb` models + `index.json` (22 MB) and
  `atlas-bil.png` (24 MB), 45 MB total.
- ✅ **Model diagnosis** (Blender 5.3.1, headless): `car_000.glb` = 1 mesh `Body`, 2500 tris,
  10 materials, 2 embedded images 248×256 and 32×64, **410/2500 faces with normals facing away from
  the centre** — this is the source of the culling bug in RNC2.
- ✅ Old RNC2 documents moved to `RNC2/_old/` (so the topics don't get mixed up).

## Models: actual state (2026-12-12, Blender 5.3.1)

- ✅ **77 cars + 3 peds** in `GTA2 DATA/addons/models/` (28 MB after the fix; originals in `/tmp/orig3d/`).
  `index.json` (76 cars — models 9 and 15 do not exist in the style) + `ped_index.json` (3).
- ✅ **Peds exported for the first time** with the `gta2/tools/PedModelExporter.java` tool
  (`RNC2/src/main/java/gta2/tools/`). The graphic type is a **multiple of `PED_BLOCK = 158`** —
  civilian (0), character (158), cop (316); the styles have exactly these three. The first approach
  exported 256 "types", because `PedArt.measure` reads further into the car and object runs.
- ✅ **Peds: 1440 tris, 6 materials** (`ped_shirt`, `ped_pants`, `ped_skin`, `ped_hair`, `ped_shoes`,
  `ped_sleeve`), dimensions 0.234 × 0.12 × 0.424. The `Icosphere` mesh was removed from the files
  (80 tris, 0 materials, 2×2×2 — an authoring artifact of the generator, not part of the body).
- ✅ **Peds have perfect topology**: 0 inconsistent edges, 0 open — a closed manifold.
- ✅ **Cars fixed**: 76 of 76 had inverted islands (10 418 edges "in the same direction"
  out of 342 531, ~3%, plus ~1290 open borders). `bmesh.ops.recalc_face_normals` per island →
  **0 remaining**, all 79 files rewritten.
  **This was the culling bug in RNC2** — the winding, not the normals, so culling must go by the normals.
- ⚠️ **Atlas without a manifest**: `atlas-bil.png` is **4096×3968**, consistent with the `RemasterTool`
  layout (4096 page, 128 px tiles = 2× resolution, sprites shelf-packed), but the repo **does not have
  `remaster.json`**, which describes the sprite rectangles. Without it the models cannot be re-UV'd
  onto the atlas — the pack has to be generated (`gta2.tools.RemasterTool --district bil`) or the
  layout reconstructed from the same code.

## 3D renderer: first working pass (2026-12-12)

- ✅ **Loader works in the game**: `[models3d] 79 models, 195454 triangles, 0 failed` in the startup log.
  `models3d.{hpp,cpp}` (693 lines) — own glTF/JSON parser, no dependencies; reads `addons/models/*.glb`,
  tags by file name (`car_NNN` / `ped_NNN`), `FindCar`/`FindPed` by number.
- ✅ **`models3d_gl.{hpp,cpp}`** — own pass with a **depth buffer** (colour + `GL_DEPTH_COMPONENT24`
  as textures, because the port's `GLFuncs` table has no `glRenderbufferStorage` or depth/cull setters —
  they stay at the GL defaults). Culling: `GL_CULL_FACE` with backface disabled — now **correct**, because
  the meshes have recalculated normals (winding was broken in 76/76 cars).
  The pass draws to its own FBO and composites the result as **one quad** through `IRenderer::DrawTriangles`,
  so the rest of the renderer stays untouched.
- ✅ **Hooks (2, approved)**: `GLRenderer::Funcs()` in `gl_renderer.hpp` (access to the GL table)
  and `PortView::CameraParams()` in `view.hpp/cpp` (projection parameters). Besides that one line in
  `EndScene()` and one in `BeginDraw()`, plus `src/models3d_frame.cpp` added to the source list in
  `port/CMakeLists.txt` (two lists: Windows and Linux).
- ✅ **`src/models3d_frame.cpp`** — gathers instances once per frame: the player's car model (or ped when
  on foot) at its sprite's position, angle from `mRotation`. Loads addons lazily from `.`, because the game
  starts in its own folder.
- ⚠️ **To calibrate**: ped scale `4.2` (the authored rig is 0.42 high), cars `1.0`; the 2D sprites
  still draw, so the model will have to be drawn **instead of** the sprite some day, not under it.

## Headless test, no interference (2026-12-12)

- ✅ **Menu skipped**: in `GTA2 DATA/gta2_registry.ini`, section `[...\GTA2\Debug]`, `skip_frontend`,
  `mapname=bil.gmp`, `stylename=bil.sty`, `scriptname=bil.scr` are set — the game starts straight on the map.
  Without these three names the game tries `data\style.sty` and crashes.
- ✅ **Test script** `src/models3d_frame.cpp`: a file from the `REG2_3D_SELFTEST` variable, one line
  per point `x y [z] [frames]`; the player is teleported to each point, after the last one the game closes
  and writes `<file>.report.txt`.
- ✅ **Measured run**: 4 points × 40 frames → `160 frames, 160 composites with models`,
  `79 models loaded, 195454 triangles`. So the 3D pass draws **every** frame, not just the first.
- ⚠️ `mGraphicType` in reG2 is a **kind index** (0 civilian, 1 character, 2 cop), while the files are
  named by the RNC2 offset (0/158/316) — matching is by order (`FindPedByOrdinal`).

## TPP + replacing sprites with models (2026-12-12)

- ✅ **Behind-the-back mode** (`PortModels3DFrame::ApplyCamera`, called from the port hook `PortTwinStick::AimCamera`):
  the camera stands 7 units behind the character and 2 above it, aims 4.5 units in front of it, `mScreenScale` = 1500.
  Zero changes in `Source/` — `twin_stick.cpp` is part of the port.
- ✅ **Replacement, not overlay**: in TPP the player's car/ped sprite is **not drawn** by the 2D pass
  (`PortModels3DFrame::HideSprite`, one `#if defined(GTA2_PORT)` block at the start of `Sprite::Draw`),
  but the model is. In top-down mode `TppActive()` is false → sprites stay, no models.
- ✅ **Enabling**: `REG2_3D_TPP=1` enables TPP; the test mode (`REG2_3D_SELFTEST`) always has it enabled.
- ✅ **Running without a window**: `SDL_VIDEODRIVER=offscreen` + `REG2_3D_SELFTEST=file` — the run ends
  by itself, the window never reaches the desktop. Measured: `160 frames, 160 composites with models`.

## V toggle and object sprite inventory (2026-12-12)

- ✅ **V toggles the mode**: `SDL_GetKeyboardState` in `models3d_frame.cpp` (own edge detection), log
  `[models3d] view: behind the back (3D models)` / `top-down (sprites)`. `REG2_3D_TPP=1` sets the initial
  state, the test mode starts in TPP.
- ✅ **Inventory of style `bil`** (`ObjectSpriteProbe`, a new tool in RNC2): 2089 sprites in five runs —
  TILE 0, SPRITE 77, PED 551, **CAR 1103..1192**, **MAP_OBJECT 1193..1365 (173 sprites)**, FONT 1366.
  So the phone booth, pickups, crates and the rest of the "small things" are **173 sprites** to model.
- ⚠️ **RNC2 has no object model generator** — only `SpriteCarModel` and `SpritePedModel`. Objects and
  pickups require a new tool in the same style (silhouette from several sprite frames → solid + UV).

## First authored model from Blender (2026-12-12)

- ✅ The loader knows `obj_NNN.glb` (kind 2) + `FindObject(spriteIndex)`.
- ✅ **Phone booth** built procedurally in Blender (`bpy.data` + `bmesh`, not UI operators):
  1008 tris, 4 materials, dimensions 0.6 × 0.46 × 1.9 in game units, normals recalculated.
  Saved as `addons/models/obj_0.glb`, the game swallows it: `[models3d] 80 models, 196462 triangles`.
- ✅ Authoring rules described in `README-3D.md` (names, units, pivot, normals, export).

## Textures from the original atlas (2026-12-12)

- ✅ **UV remap onto the sprite strip** — `tools/models/blender/atlas_remap.py`. The model gets the atlas texture
  (`atlases/car.png`, `ped.png`) and UVs recalculated into its sprite's rectangle:
  `u' = (x + u·w)/atlasW`, `v' = 1 − (y + (1−v)·h)/atlasH`. These are **original pixels**, not a reconstruction.
- ✅ The conversion is reversible: `--inverse` undoes it without loss (used on `car_000` when it was
  necessary to go back to the state before the first manual remap).
- ✅ **79/79 models** rewired, 0 errors, each has UVs and materials; the game loads unchanged:
  `[models3d] 80 models, 196462 triangles, 0 failed`. Model size 29 MB → 39 MB (the atlas is in every GLB).
- ✅ Mapping `model → sprite` taken from the `CARI` table (`Sty.carSpriteOf`), not guessed:
  model 10 → sprite 9, model 24 → sprite 20 (shared with 25 and 26), model 83 → sprite 76.
  Peds: `77 + offset + PedArt.STANDING(53)` = 130 / 288 / 446. Saved in `atlases/atlas_map.json`.
- ✅ Copies from before the remap: `assets-backup/models-crop/`.
- ⬜ the sides and front of the car / back of the character have no original pixels — `author_textures.py` there.

## TPP camera fix: `Fix16` was scaling twice (2026-12-12)

Symptom: `SIGFPE` in `Hud_Arrow::UpdateScreenPos` on the first frame in TPP (even without teleport),
`div %r15d` with a zero divisor. The cause was not in the HUD:

- `Fix16(s32)` takes a **number of whole cells** (`mValue = value << 14`), and the port code gave it an
  already scaled value: `Fix16(x * 16384.0f)` → `x * 16384 << 14`. The camera landed at Z = 65536
  cells, `mScreenScale` at −1073741824, and the HUD multiplied by that and divided by zero.
- Fix in `port/src/models3d_frame.cpp`: `Fix16(4.0f)` instead of `Fix16(static_cast<s32>(4.0f * 16384.0f))`,
  in the camera **and** in the waypoint teleport (the same bug corrupted the test coordinates).
- ✅ After the fix: `camZ = 65536` (4.0 cells), `scale = 24576000` (1500), the test passes to the end:
  `160 frames, 160 composites, 80 models, 196462 triangles`, `exit 0`.
- ⚠️ The earlier claim "TPP works" was false — everything that relied on the camera was getting garbage.
  The framing and ped scale (4.2) require visual assessment only now.

## Audit: what was really broken (2026-12-12)

Instead of "looks good" — a frame screenshot from GPU memory (`REG2_3D_SHOT`) and a measurement. Four things came out:

1. **Axes.** glTF is Y-up, the game world is Z-up. The renderer took `aPos.z` as height, so **every model
   lay face down** — hence the "top-down blob" instead of a character. Fix: rotation by −90° around X in the vertex shader
   (and in the shadow shader, so the shadows don't escape).
2. **Scale.** `kPedScale = 4.2` was chosen for the wrong axis. The ped model is 0.422 units tall, so 1.2
   gives ~0.5 cell — the same as the sprite.
3. **`Fix16`** (described above) — camera at Z = 65536 cells, `SIGFPE` in the HUD.
4. **Screenshot without an alpha channel.** `glReadPixels` + PPM lost transparency, so the "black background" turned out to be
   a dump artifact, not a bug. The dump is now RGBA (`tools/audit/rgba_to_png.py`).

What the audit **did not** confirm, and what is a real limitation: the game has no world geometry, so
shadows can fall only on models and on water — not on the street (for now there is nothing for them to fall on).

## Shading and lighting (2026-12-12)

- ✅ Own shaders in `port/renderer/`: `shader_common` (compilation, shared GLSL), `scene3d` (camera + sun
  + light base), `water3d` (water), `models3d_gl` (models + shadow map).
- ✅ **A real perspective camera** (right/up/fwd basis, `tanHalfFov`, near/far) instead of the trick
  `gl_Position = vec4(px, py, zndc * d, d)`.
- ✅ **Textures from the atlas**: `addons/atlases/{car,ped}.rgba` (`tools/atlas/atlas_to_rgba.py`), mipmaps, trilinear
  filter, UVs from the remap. The fragment is discarded at `alpha < 0.4`, so the sprite silhouette stays.
- ✅ **Sun from the level clock** (`PortDayNight::Hour()`): sunrise 6:00 orange, noon neutral,
  sunset 18:00 orange, night = moon (0.08, 0.09, 0.14). Measured for 0/3/6/9/12/15/18/21 h.
- ✅ Lighting: Lambert + hemispheric ambient (sky/ground), Blinn-Phong specular, ACES + sRGB,
  fog to the sky colour.
- ✅ **Shadow map**: 2048², orthotropic from the sun direction, PCF 3×3 with angle-dependent bias, front cull
  in the depth pass.
- ✅ **Water**: 2889 cells from `gmp_block_info` (`IsWaterTile`), three waves analytically, Fresnel (Schlick),
  sky reflection, sun glint, shadow from the same map.

## Mouse in TPP (2026-12-12)

- ✅ Mouse movement rotates the camera **and** the character: one `sYaw` feeds both the camera and the
  sprite's `mRotation`, so the crosshair and the view cannot diverge.
- ✅ `SDL_SetWindowRelativeMouseMode` — the pointer does not escape the window; vertical limited to −0.95..0.85 rad.
- ✅ Verification without a mouse: `REG2_3D_YAW` / `REG2_3D_PITCH`. Frames for yaw 0 / 1.6 / 3.1 differ by
  148 881 and 235 674 pixels respectively, so the rotation really works.

## Why the character was green, headless, and the map wasn't drawing (2026-12-12)

Three separate bugs, all found by measurement, not guesswork:

1. **Green character and missing head** — the peds have **degenerate UVs**: all vertices point to one texel
   (`u 0.1602, v 0.4172`). The renderer sampled the sheet with that single point, and when it hit a transparent texel,
   `discard` cut out the entire mesh — hence the missing head. Peds are **colour-only** models (material = sprite palette).
   Fix: `Model::mHasUv` (UV spread > 1e-5) and texturing only when the UVs make sense.
2. **The map wasn't drawing** — `ApplyCamera` lowered the game camera to `ped z + 2`. The tile renderer computes the visible
   block range from `z_distance = camera z - layer + 8`, so a camera at height 4 instead of ~20 collapsed the city
   to a few blocks around the player ("only water, the rest grey"). Fix: the game camera **untouched**;
   the TPP view is its own perspective camera `PortScene3D`.
3. **Block height** — measured on the game data: **block level = one cell, lid at `z = level + 1`**
   (level 1 → street at 2.0, level 2 → pavement 3.0, water level 0 → 1.0). Water stood at `level * 0.25`
   and was one cell too low.

Side effect: water is now **disabled by default** (`REG2_3D_WATER=1`), because a 3D overlay over a flat,
top-down world cannot agree with it — it waits for a 3D map.

## What blocks real TPP

The game draws the world as **flat sprites from a top-down projection**; there is no geometry. The TPP camera therefore cannot
"handle the whole map" without rewriting the map blocks into meshes. Everything for that is already measured:

- cell 1×1, level = 1 cell of height, lid at `z = level + 1`,
- block shape: `gmp_block_info` (`mLid`, `mLeft/mRight/mTop/mBottom` + bit `block_face::wall`),
- textures: `gTextureCache_15D8->mTileTextures[tile_idx & 0x3FF]` (`STexture`).

To do: the map geometry pass (lid + walls, batch by texture), UV from the tile index, culling by
cells, and then the TPP camera looks at that instead of the sprites.

## TPP mode in the engine: full implementation (2026-12-12)

The world is now drawn as **3D geometry**, not sprites. New files:

| file | role |
| --- | --- |
| `port/src/map3d_frame.cpp` | map blocks → meshes: every level of every cell, lid + walls, UV from the tile index |
| `port/renderer/map3d.cpp` | map pass: batch per tile, tile texture, sun, shadow, fog |
| `port/renderer/models3d_gl.cpp` | TPP: sky instead of transparency, map → water → models, opaque presentation |
| `port/renderer/sdl_gl_context.cpp` | presentation just before `SwapWindow` — the only place the game no longer writes to |

Measured: **84 893 lids, 30 674 walls, 693 402 vertices, 768 batches** for `bil`.

### Three bugs that were blocking it

1. **The game's sampler objects.** The renderer binds `glBindSampler` on texture units; the sampler overrides
   the texture parameters and broke sampling — the whole map and models were uniformly grey. Every 3D pass
   must do `glBindSampler(0, 0)` / `(1, 0)`.
2. **The draw target.** The game draws to its own FBO, and `Present()` moves it to the window at the end of the frame.
   An overlay drawn to the window earlier is erased by that transfer, and one drawn to the FBO is overwritten by the
   MSAA resolve. That is why the 3D presentation now sits in `SwapBuffers()`, after everything.
3. **Flush order.** `DrawTriangles` only queues; the world flushed *after* the GL state change was drawn with our program.
   The flush must be **before** the 3D pass, and `InvalidateState()` after it.

### Verification (no window, no sound)

```
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy REG2_3D_SELFTEST=/tmp/selftest.txt ./reg2 --data "…"
done: 160 frames drawn, 160 composites with 3D, 160 model instances, 80 models loaded, 196462 triangles
```
160 frames in ~1 s. `REG2_3D_MAXFRAMES=N` truncates the test; the earlier "timeouts" came from the lack of a frame counter
after moving the presentation to `SwapBuffers`, not from performance.

For viewing: `REG2_3D_HOUR=12` (time of day), `REG2_3D_CAMDIST`/`REG2_3D_PITCH`/`REG2_3D_YAW` (camera),
`REG2_3D_FULLSHOT=… REG2_3D_FULLSHOT_FRAME=N` (frame screenshot, `tools/audit/rgba_to_png.py`).

### Remaining limitations

- **The HUD is covered in TPP** — the overlay goes at the very end, so the minimap and counter disappear. Fix:
  hand the HUD over above the 3D layer (requires a composite in the game's target buffer *after* the MSAA resolve).
- ✅ 3D presentation flipped on the Y axis (the frame is saved bottom-row-first).
- ✅ **Side walls**: counter 30 674 → **64 014**. Two reasons: blocks without their own lid also have walls
  (previously `continue` lost them), and the winding was taken "as it came" — now `EmitQuad` computes the normal from the geometry
  and reverses the order if it doesn't match the wall normal.
- ✅ **Culling**: by the nearest point of the chunk, not the centre (a chunk is 32 cells, so the centre was discarding
  whole quarters whose walls were still in frame).
- The camera has no collision — in narrow alleys it goes into walls.
- NPCs and street traffic are not yet instanced as models (only the player's vehicle/ped).

## "Perspective only" attempt (mode 7) — measured and rejected (2026-12-12)

Idea: don't touch the map rendering or data, only pass the finished game frame through a perspective projection.
Implemented (`REG2_3D_WARP=1`): a copy of the world frame before the HUD, a shader computing the ray/ground-plane
intersection, the HUD attached from the frame difference. **It doesn't work and it's known why:**

- the game's 2D camera shows **~8 cells** (measured: **129.8 px per cell**, `scale 908.8`, `d = 7`),
- the TPP camera stands 3.4 cells behind the character and looks further, so **most rays land outside the frame** —
  the world collapses into a narrow strip at the bottom of the screen,
- even zoomed out, mode 7 won't show **building sides** — it is still one plane.

**Fixed after that attempt:**

- the mapping source now comes from the **actual drawing projection** (`gViewCamera->ProjectWorldToScreen_4B90E0`),
  not from a static copy in `PortView` — measured **25.96 px/cell**, i.e. ~39 cells in frame,
- the image width is widened through `mScreenScale.x` (the camera overrides it every frame anyway, so the division is
  stable), not through `mCurPos.mZoom`, which is only an input to the camera update,
- **the block mesh is OFF by default** (`REG2_3D_MAPMESH=1` enables it) — it was the one causing wrongly rotated
  textures, because it did not handle the tiles' `flip_and_rotation` bits. The map in top-down stays untouched.

**What's left (measured):** the copy of the world frame comes out **black** — the warp has nothing to sample. Two
suspects: the copy timing (at the HUD hook the world may still be in the renderer queue) or the blit source
(`mFbo` vs `mMsFbo` with `EXT_multisampled_render_to_texture`). Next step: copy right after
`gpMapRenderer->Draw()`, or sample `mFboTex` a frame later.

Until this works, **TPP is disabled by default** (`REG2_3D_WARP=1` / `REG2_3D_MAPMESH=1` enable it),
and the level plays normally in top-down — the map untouched.

## Analysis: whether the engine allows a behind-the-back camera without touching the map (2026-12-12)

Checked in the code and by measurement, not assumed.

**The game's projection is vertical.** `Camera::ProjectWorldToScreen_4B90E0`:

```
scale = 1 / ((8 − z) + camZ)
px    = (x − camX) · screenScale · scale + centreX
py    = (y − camY) · screenScale · scale + centreY
```

There is **no azimuth or pitch** in it — the camera looks straight down, and the only "3D" is division by the height
distance. A tile, a sprite and a model are always projected downwards. Therefore:

- **lowering the camera** (`camZ` smaller) gives stronger perspective foreshortening, but you still look from above
  at the player — and the screen is filled by the nearest wall (measured: at `camZ = ped z + 5` and `+10` the image is a wall),
- **lowering `camZ` breaks the map**, because the tile renderer computes the visible range from `camZ − layer + 8`; compensating
  with zoom (`mZoom × newRange/oldRange`) keeps the range, but doesn't add a viewing angle,
- **flipping the finished frame** (mode 7) can only tilt the image: the frame has ~8 cells at normal
  zoom (129.8 px/cell), and after widening `mScreenScale` ~39 cells (25.96 px/cell). It doesn't rotate the view
  and doesn't reveal building sides.

**Conclusion:** real TPP requires one of two things — map geometry (rejected, breaks textures) or
frame reprojection (limited, no sides). Changing the camera alone in this engine won't do it.

Until a decision, **everything is off by default**: the level draws exactly as the game draws it,
the map untouched. Experiments: `REG2_3D_TPP=1` (models + hiding sprites), `REG2_3D_LOWER_CAMERA=1`
(lowered camera), `REG2_3D_WARP=1` (mode 7), `REG2_3D_MAPMESH=1` (block mesh).

## Analysis of the "Epic GTA2 Map Editor" (2026-12-12)

Version 0.6.6602 Beta (2014), `MapEditor.exe` PE32 (Win32, 1.3 MB), SDL + SDL_image + GLEW, skybox from 6 TGAs.

**How it fetches data** (from contiguous strings in the binary):

- reads `GTA2/data` and `.sty` files (e.g. `bil.sty`) — the same ones the game and our port use,
- builds **tilemaps** ("Generating tilemaps…", `load_fast_tilemap`, `padded_tile_textures`),
- generates **padded tiles** and sends them to the GPU ("Generating padded tiles… Sending to GPU"),
- has water support (`randomize_water_tiles`, "Blend transparent tiles edges").

**How it renders:**

- `gluPerspective` + `glRotatef`/`glTranslatef`/`glScalef` → a **free 3D camera**, not a top-down projection,
- "Camera Pos: (%.2f, %.2f, %.2f)" in the UI confirms a camera in space,
- skybox (east/west/north/south/top), so the scene has a sky, not a background,
- **"Generating vertex data for flats…" and "…for non-flats…"** — i.e. exactly what our mesh path does:
  blocks → vertices, separately flat (lids) and non-flat (walls),
- GLEW + `glCreateShader`/`glCompileShader` and the `use_2d_render_shader` option → shaders are **optional**
  and auxiliary (2D); shading is mostly fixed-function (lighting, fog, `glFogf`).

**Conclusion for us:** the editor is proof that full 3D can be built from the original data — and it does so
with the same method we abandoned after the rotated-texture bug. That bug **is not a flaw of the method**, only
a lack of handling of the `flip_and_rotation` bits; and their semantics are **described in the game sources**:
`MapRenderer::TransformTriangleUVs` and `TransformTriangleUVsThreeSided` (mask `block_face::flip_and_rotation_mask
= 0xE000`, cases 0x2000…0xE000). Nothing needs to be decompiled — it is enough to move that table into our mesh.

Shaders and shading: the editor has them rudimentary. Our port already has the sun from the level clock, a PCF shadow
map and a water shader — i.e. **more than the editor**. Left to do: per-vertex/pixel lighting on the map
and shadows on the map geometry (they only have something to fall on with the mesh).

## The editor exports the map to Blender — and we do the same in the game (2026-12-12)

`Epic GTA2 Map Editor` has "Export map 3d model…" → **COLLADA (.dae)** with a Blender technique, i.e. it builds
the full map geometry from the original data. It is the same method we have in the engine — and it just **worked**:

- **The `flip_and_rotation` bits handled.** The table from `MapRenderer::TransformTriangleUVs*` moved to
  `PortMap3DFrame::OrientUv`: 0x2000/0x4000 are two mirrors, 0x6000 both, 0x8000 and above — axis swap
  (90° tile rotation). **The wrongly rotated textures are gone** (verified with a screenshot: buildings, roofs, bricks,
  grass — all with correct orientation).
- **Camera basis fixed**: `right = fwd × worldUp`, `up = right × fwd` — the previous order inverted
  `up`, which made the ground land above the sky.
- **Model projection = game projection** (`uCam`, `uCamScale`, `uCentre`), so the model stands exactly where
  the sprite stood; the game screen has Y down, so the model is flipped only at the transition to clip space.
- **TPP draws the map as geometry by default**; top-down stays untouched (the game's sprites, zero changes).

Measured: 84 893 lids, 64 014 walls, 8665 batches (after chunking), 8665 → ~1.7 thousand after culling.

**Screenshot verification** (as in the editor screenshot): camera 11 cells behind the character, angle −0.30 rad — you can see
streets, fences, building facades in the distance and the character in the centre of the frame. The map geometry matches what the editor
shows with "Export map 3d model…".

**Remaining:** HUD under the 3D layer, camera collision, NPCs and street traffic as models, raising the ped scale
(the characters are tiny), a bottom strip with no ground at a very low angle.

## Editor algorithms — decompilation (2026-12-12)

I decompiled `MapEditor.exe` (Ghidra 12 headless, Java script `DumpStrings.java`/`DumpFuncs.java`;
project in `/tmp/gh`, output `/tmp/gh/decompiled.c` and `/tmp/gh/geom.c`).

**What is confirmed in the editor code:**

- the export is COLLADA (`.dae`) with a Blender technique: `FUN_0049d760` prints "Generating vertex data for
  flats…" and "…for non-flats…" and calls `FUN_0049c4e0` (save mesh) twice — **flat (lids) and non-flat
  (walls) are separate sets**,
- geometry is built by `FUN_0048d840(x, y, z, …)`: for a block it iterates **5 faces** (0..4 — lid + four sides),
  and for each calls `FUN_0048cae0` with tables `DAT_00542388 + i*7` (vertices/UV/normal per face),
- the tile's UV and orientation are in those tables; our implementation uses the table from the **game sources**
  (`TransformTriangleUVs`), which is the same logic.

**Practical conclusion (implemented):** we draw a wall whenever the block has a tile for it — that's what the editor does.
Previously I also required the `wall` bit, which left holes in kerbs and steps.
Vertices: 893 442 → **1 017 708**.

The blue patches that remain are cells **with no lid at any level** — the game also has no
geometry in those places (it shows haze there); for us the sky colour shows, because there is no skybox yet.

## To do — in order

1. ✅ `models3d` loader — done.
2. ✅ `models3d_gl` + hooking — done; what remains is **hiding the sprites** for objects with a model.
3. ⬜ **object and pickup models**: a new `SpriteObjectModel`/`ObjectModelExporter` in RNC2 for the 173
   sprites of the MAP_OBJECT run (phone booth first), export to `addons/models/obj_NNN.glb`.
4. ⬜ `texture_atlas.{cpp,hpp}` — district atlas: mipmaps, anisotropy, UVs from the atlas.
4. ⬜ per-fragment lighting instead of flat in the `models3d_gl` shader.",1)
6. ✅ **world geometry** — done: the map drawn from blocks, with tile textures.
7. ⬜ HUD above the 3D layer in TPP (see limitations above).
8. ⬜ TPP camera collision with walls.
9. ⬜ NPCs and street traffic as models.
7. ⬜ `twin_stick.cpp`: the crosshair points in the movement direction; `W` goes north (at this stage).
8. ✅ fixing normals in the models: `bmesh.ops.recalc_face_normals` + a `flipped == 0` check
   on all 77 files, export back to `addons/models`.
9. ⬜ generate `remaster.json` (`RemasterTool`), and then re-UV the 248×256
   and 32×64 materials onto `atlas-bil.png` — that's the "greater detail".

## Later

- dynamic lighting and shading (`port/renderer/lights_dynamic.cpp`): vehicle lights,
  street lamps, day/night — reG2 already has `day_night` and `lights`, the new module is to replace them with a physical model.

## Known pitfalls

- `run_in_blender.py` from the skill doesn't return `@@JSON@@` on the first call — what works is
  `blender -b --factory-startup --python skrypt.py -- arg`.
- Models have **mixed winding**; culling must go by the normals.
- `Source/` must not change — otherwise replacing with a newer reG2 is painful.
- `Fix16(s32)` shifts by 14 — pass **cells**, not raw. `Fix16(4.0f)`, not `Fix16(4*16384)`.
- The game in the background **without sound**: `SDL_AUDIODRIVER=dummy` (`SDL_VIDEODRIVER=offscreen` alone leaves
  pipewire and the game tries to play to the speakers).
- Full test without a window:
  `SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy REG2_3D_SELFTEST=/tmp/selftest.txt ./reg2 --data "…/GTA2 DATA"`

## Synchronisation with upstream reG2 — 2026-12-13

Upstream reG2 moved forward (the `reG2/` directory got new sources, ~1115 files). reG2-3D is a copy
from 2026-12-08, so we synchronised it **in full** and recreated the hooks.

**How**: `robocopy reG2 -> reG2-3D /E` (overwrites everything, doesn't delete files upstream doesn't have),
then the hooks from the table in `README-3D.md` recreated by hand. Build: `port/CMakeLists.txt` = upstream
+ 3 files of the 3D module in both source lists.

**What arrived from upstream** (new files): `blood_effects.*` (blood, tyre marks), `gun_fx.*` (shell casings),
`glyphs.*` + `glyph_compose.*` + `languages.*` (own glyphs and translations: nl, pl, pt_BR, pt_PT, ru, tr, uk),
`hud_screen.*` (HUD drawing groups), `minimap_look.cpp`/`minimap_threats.cpp`,
`resources/translations/*.txt`, `port/tools/ui_translations.py` + `glyph_sheet.cpp`,
`deps.sh`/Gradle for Android, `--stack,8388608` for Windows.

**What broke during the replacement and how it was fixed** (everything detected by compilation, not guesswork):

1. `PortDayNight::Hour()` — upstream removed it during the clock refactor (`DayFraction` is now in
   an anonymous namespace). Restored as a hook in `day_night.hpp/.cpp`: `24.0f * DayFraction()`.
2. `GLFuncs` — upstream cut 8 entries it doesn't use itself (`glDepthMask`, `glColorMask`,
   `glDepthFunc`, `glCullFace`, `glGetTexLevelParameteriv`, `glTexParameterf`, `glGenerateMipmap`,
   `glDisableVertexAttribArray`). The 3D module uses them → entries restored to the table.
3. `GLRenderer::BindSceneTarget()` — now takes `mTargetsSamples ? mMsFbo : mFbo`, just like upstream's
   `BindTarget()`, so the overlay doesn't vanish in the MSAA resolve (the path is unused anyway: `PresentCached`).

**What upstream didn't change that concerns us**: `STexture` (fields `field_14_original_pixel_data_ptr`,
`field_18_pPaltData`, `field_E_width`, `field_10_height`), `mTileTextures[1024]`, `gmp_block_info`,
`block_face`, `Camera::ProjectWorldToScreen_4B90E0`, `Ped::mGraphicType`, `Player::GetCameraModePed`,
`Sprite::set_xyz_lazy`. The changed `Camera.cpp`, `MapRenderer.cpp`, `Draw.cpp`, `TextureCache.cpp`
arrived with new features and don't conflict with the hooks.

**Compilation verification**: 42 translation units (all of `port/renderer/`, the 3D module, `view`, `twin_stick`,
`day_night`, `hud_screen`, `glyphs`, `glyph_compose`, `gun_fx`, `blood_effects`, `languages`, `minimap*`,
`frame_loop`, `game_hooks` and `Source/{sprite,Hud,Draw,TextureCache,MapRenderer,Camera,Ped,winmain}.cpp`)
compiled without errors with clang (`zig c++`, `-std=gnu++20`, `x86_64-linux-gnu`, flags from `build.ninja`).
What's left is running on a machine with the toolchain (table below).

**To do after this synchronisation**: rebuild `build-3d` and run the selftest; expected log
`[models3d] 80 models, 196462 triangles, 0 failed` and in the report `160 frames ... 160 composites with 3D`.
If `languages.cpp` refuses to compile, that means clang is older than 19 (`__has_embed`).

## Windows build (MSYS2 clang64) + runtime verification — 2026-12-13

A separate build, next to the Linux `build-3d`: native clang from MSYS2 (clang 23.1.7, cmake 4.5.1, ninja 1.13.2),
SDL3 3.4.22 from pacman, libarchive 3.8.11, unshield 1.6.2 from source. Directory: `build-3d-win`, nothing
touches `build-3d`.

```sh
pacman -S --needed mingw-w64-clang-x86_64-toolchain mingw-w64-clang-x86_64-cmake \
    mingw-w64-clang-x86_64-ninja mingw-w64-clang-x86_64-sdl3 mingw-w64-clang-x86_64-libarchive
# unshield 1.6.2: BUILD_STATIC=ON, MD5 renamed to unshield_MD5* (like port/packaging/deps.sh),
# md5c objects added to libunshield.a, install to the clang64 prefix.
cmake -S port -B build-3d-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL3_DIR=/clang64/lib/cmake/SDL3 \
      -DGTA2_UPDATE_CHECK=OFF "-DCMAKE_CXX_STANDARD_LIBRARIES=-lz -luuid -lole32"
```

| workaround | why |
| --- | --- |
| `GTA2_UPDATE_CHECK=OFF` | vendored `naett_win.c` doesn't compile on clang 23 (`-Wint-conversion` → error) |
| `-luuid` | `IID_IUnknown` in `compat/src/dinput.cpp`; the Linux version has it in `compat/include/windows.h` |
| `-lz` | static `libunshield.a` needs zlib (only the library is linked, without its dependencies) |

Result: `build-3d-win/reg2.exe` (8.5 MB) + `SDL3.dll`. Running: OpenGL 3.3 core on AMD RX 9070 XT,
GLSL 4.60, 2560×1440.

### Verification: 3D models and TPP work after the upstream update

```
[models3d] 80 models, 196462 triangles, 0 failed
[water] 2889 water cells, lowest level 0, 17334 vertices
[map3d] bounds (0.0 0.0 1.0)..(256.0 256.0 7.0), 1017708 vertices
[map3d] 84893 lids, 84725 walls, 8957 tile batches
[atlas] ./addons/atlases/car.rgba: 1024x502
[atlas] ./addons/atlases/ped.rgba: 1024x326
[selftest] done: 80 frames, 80 composites, 80 instances, 66 sprites hidden
```

Report (`<file>.report.txt`): `80 frames drawn, 80 composites with 3D, 80 model instances, 66 sprites
hidden, 80 models loaded, 196462 triangles, 2889 water cells`, `exit 0`. Frame screenshot
(`REG2_3D_FULLSHOT`) shows the city mesh and the **ped model in its place** — see `build-3d-win/shot4.png`.
Top-down without `REG2_3D_TPP`: 90 frames, 0 instances, sprites as before, `exit 0` — no regression.

### Three real bugs found by this verification (fixed)

1. **Models invisible in TPP.** The model shader **always** projected with the game projection (`uCam/uCamScale/uCentre`),
   and `SetLevelCamera` was called only under `REG2_3D_LOWER_CAMERA` — so in TPP `sCam` stayed zero
   and the models landed outside the frame. Added: `uPersp` + a `ProjectWorld` branch from `PortShader::kCameraGlsl`
   in the model vertex shader; in TPP the models use the same perspective camera as the map.
2. **`Source/3D/models3d.cpp` didn't compile on Windows** — the `_WIN32` branch used
   `FindFirstFileA`/`WIN32_FIND_DATAA` without `#include <windows.h>`.
3. **The selftest report wasn't created on Windows** — the port redirects `fopen` to `port_fopen`, which turns an
   absolute path to a **non-existent** file into `data\<path>` (protection for games from a disc);
   a new report file won't be created that way. In `models3d_frame.cpp` there is `#undef fopen`: the report is a host
   path, not a game path.

The map numbers differ from the earlier notes (walls 64 014 → **84 725**, batches 8 665 → **8 957**),
because the counter now covers all wall tiles; the vertex count matches (1 017 708).

## HUD above the 3D layer in TPP (2026-12-13)

Until now the 3D pass presented itself in `SwapBuffers`, i.e. **after** the HUD — the minimap, bars and text
disappeared. Now the 3D composes into the **game's own frame**, in the `Hud::DrawGui` hook, i.e. under everything
the game draws afterwards.

- `PortModels3DGL::ComposeUnderHud()` (replaced the dead `PresentCached`): `FlushPending()` → `Render()` →
  `PresentToScreen()` → `SetClipRect(full screen)` → `InvalidateState()`. The order matters:
  flush the game queue **before** the 3D pass, and after it take the state cache off so the HUD binds its own.
- `PresentBeforeSwap()` now does **only** the `REG2_3D_WARP` path (perspective frame flip);
  the meshes are already in the game frame, so nothing is left to do at swap.
- **Orientation**: the game frame has rows in the reverse order compared to the 3D pass FBO (`Present` samples it
  with `mUniFlipY = 1`). The composition shader got `uFlipY`: `-1` for the game target, `1` for the window.
- **Scissor**: the composition disables `GL_SCISSOR_TEST`, so `SetClipRect(0,0,LogicalW,LogicalH)` is called after it,
  otherwise the first HUD draw that doesn't set its own rectangle would come out unclipped.
- **Ped scale**: `kPedScale` 1.2 → **2.2** — the rig is 0.42 units tall, so 2.2 gives ~1 cell,
  i.e. the same as the sprite the model replaces.

Verification (Windows, `build-3d-win`): `tpp-hud2.png` — 3D city + ped model with crosshair + full HUD
(bars, weapon, clock, cash, hearts, minimap, text, face). 4-waypoint selftest: `80 frames,
80 composites, 80 model instances, exit 0`. The pause and the city map draw in `DrawGui` after the hook, so they are above
the 3D too.

## 3D render rewritten from scratch (2026-12-13)

The old TPP pipeline (`map3d`, `models3d_gl`, `scene3d`, `water3d`, `map3d_frame`, `water_frame`, `models3d_frame`)
was **removed**. It wasn't patched — it was replaced by new files: `pass3d`, `world3d`, `models3d_draw`, `frame3d`,
`world3d_bake`.

### Why the old one could not work

1. **Wrong tiles.** `mTileTextures[idx]` taken straight from the block index, without `Gtx::GetTile()` — that is, without the
   tile remap that the district style does. Hence "the textures got screwed up".
2. **Wrong shapes.** Geometry derived by hand ("lid + four walls on each level") doesn't know partial
   blocks, diagonal walls, slopes or `flat` bits.
3. **Wrong heights.** The bake set only `gZCoord`. `RenderBlockAt` also reads `sZCoordFp` and `gZCoordTop`, which
   `MapRenderer::Draw` sets **per level**. With the old `gZCoordTop` all roofs landed at one height — exactly what was
   visible in the screenshot (buildings "levelled with the street").

### How the new one works

- **Bake** (once per level): all blocks and levels go through `MapRenderer::RenderBlockAt` with capture
  enabled. `RenderVerts` — the one place every map primitive goes through — stores a triangle
  instead of drawing it: corners in **world coordinates** (`gTileVerts[4..7]`), UV already after `TransformTriangleUVs`,
  texture is the `STexture` the game would sample.
- Each level is set up by the same code as in `Draw()` (hook `MapRenderer::PortBeginLayer`): `gZCoord`,
  `sZCoordFp`, `gZCoordTop`, scales and depth reciprocals.
- **Drawing**: batches per tile, one perspective camera, sunlight + hemispheric ambient, fog
  to the sky colour, ACES tonemap (the same GLSL as the models). No shadows and no water — to be restored separately.
- **Composition** into the game's own frame with `uFlipY = -1` (the game frame has reversed rows), right under the HUD; after
  composition `SetClipRect(full)` and clearing the state cache so the HUD binds its own.

### Verification (Windows, build-3d-win)

```
[render3d] world bounds (0.0 0.0 1.0)..(256.0 256.0 7.0)
[render3d] baked 261627 triangles, 889 tiles
[render3d] world: 261627 triangles, 889 batches, 889 tiles (0 skipped), 784959 vertices
[selftest] done: 80 frames, 80 composites, 80 instances, 79 hidden   -> exit 0
```

Screenshots: `build-3d-win/hero.png` (view from behind the back: townhouses with roofs, pavement, kerb, ped model on the pavement, HUD), `build-3d-win/top_center.png` (ped ~1 cell, building with a roof at the right height),
`build-3d-win/street4.png` (street level: brick elevations, stained-glass windows, kerb, grass).
Top-down without `REG2_3D_TPP`: 60 frames, 0 composites — the game draws as before.

**New test switches**: `REG2_3D_NOMOUSE=1` (the mouse doesn't move the camera — needed for screenshots),
`REG2_3D_FLAT=1` (geometry flat, without textures — for checking the mesh alone).

## Turn 2: V, peds from sprite, weather (2026-12-13)

### `V` did not toggle — what was wrong

Checked with a simulated key (`WM_KEYDOWN` to the game window): **it toggles and bakes the world**, log
`[render3d] view: behind the back (3D)`. In practice two things failed:

1. you have to **rebuild the build** (`build-3d` on Linux and `build-3d-win` here) — the old one doesn't have this code,
2. missing models (a folder without `addons`) did an early `return` and **killed the whole 3D view** instead of only the model.
   Now models are optional: the world always draws, without models only the player's body is missing.

### Ped: size and colours

- Scale computed from the drawn sprite: `mpVisualShape->mHeight / 0.422`. Ped sprites are ~16–18 px, i.e.
  0.25–0.28 of a cell — the model at scale 2.2 was **~3× too big** (exactly what was visible).
- Material colours sampled from the sprite texture (`GetSpriteTexture`): a 5×5 window around torso / legs / head /
  top / feet / arm, most frequent colour **without the black outline**. Important detail: the palette goes to GL as
  bytes **R,G,B,A in little-endian order**, so we read channels as `&0xFF`, `>>8`, `>>16` — reverse
  order gave a black model.
- The head is in the mesh (bone `Head`, materials `ped_hair`/`ped_skin`); earlier it "disappeared" because the whole model was white.

### Weather

New state in `pass3d`: `Weather` (clear / overcast / fog / rain / auto), interpolation ≈2.5 s, automatic cycle every
3 min, gradient sky (zenith + horizon) drawn before the geometry. `REG2_3D_WEATHER` sets the preset.
Verification: `build-3d-win/fog.png` — milky sky, clear fog on distant buildings, weaker sun.

### Plan for further (order)

1. **Holes in the sky** — cells without a lid at any level have no floor; add a plane/fill.
2. **Shadows** (shadow map returns on the new pipeline), then **water**.
3. **Full weather**: rain particles, skyboxes from cloud textures, transitions driven by the clock/district.
4. Camera collision, models for objects and NPCs.

## Turn 3: GTA III camera, end of the sprite layer, NPCs and cars as models (2026-12-13)

### What was wrong (measured, not guessed)

1. **Camera too far.** TPP framing stood at 11, then 6 cells from the character. At the map scale (1 cell ≈ 5 m)
   that's 33 m — a bird's-eye view, not TPP. Now 1.9 cells, pitch −0.18, look-at point 0.5 cell.
2. **Camera went into walls and onto roofs.** `FindGroundZForCoord` returns the **roof** of the building the camera
   stands on — after adding the floor the camera jumped to Z 7.35 (roof) and the city was visible from above. The floor is now
   the character's foot level; in addition `Clearance()` (march along the segment backward, step 0.2, min 0.7) and `IsSolidAt()`
   (`mLid & 0x3FF`) keep the camera in front of the wall.
3. **"Only shadows visible".** `Sprite::Draw` draws the shadow (`pgbh_DrawQuad(8576, …, diff 0xA0000000)`) **before**
   the body. The body went to the game frame as opaque and the 3D composition replaced it, but the shadow is a quad
   with blending — it landed in the queue and was flushed **after** the composition. Hence black blobs without characters.
   Now in TPP `Sprite::Draw` ends immediately: no body, no shadow.
4. **NPC and car models.** Previously only the player got a model. Now the instance is registered in the same
   call in which the game would draw the sprite — position, angle and type come from the game, so **the logic is shared**
   for top-down and TPP, and only the rendering differs.
5. **Peds: size and colours.** The scale `sprite / 0.422` gave 0.25 cell (~1.1 m) — the character was too small.
   The sprite is a top view at ~45°, so we divide by `0.422 * 0.70` → ~0.4 cell (~1.8 m). Colours:
   bands computed relative to the sprite's **silhouette** (not the rectangle) and three selection modes (dominant / warmest
   for skin / darkest readable for hair). Each instance has its own palette — several different NPCs can stand
   on screen.
6. **Cars: stripes on the body.** `TEXCOORD_0` in the car `.glb`s are a few dozen pixels in one atlas cell
   (a material colour sample), not a UV map — drawing that as a texture gave stripes. The car now takes three
   colours from **its own sprite** (paint / dark / light) and maps them by material name.

### Verification (Windows, `build-3d-win`)

| test | result |
| --- | --- |
| TPP, 320 frames, mission start | 261 653 map triangles, 889 tiles, 1 812 instances (≈5.7 per frame — NPCs and cars) |
| TPP frame | 3D city, player model with head and colours from the sprite, **zero** sprite shadows, HUD on top |
| `REG2_3D_TESTMODEL=5` (car) | body, window glass, rims — correct shapes and colours |
| top-down (without `V`) | 0 composites, 0 instances — the game draws its sprites untouched |
| `V` from the keyboard (PostMessage 0x56) | `reG2-3d.log`: `view: behind the back (3D); models 80, world 0, pass 0`, then bake and camera |

### New switches

`REG2_3D_TESTMODEL=<n>` (model in front of the camera), `REG2_3D_NOMODELS=1`, `REG2_3D_MODELDBG=1`,
`REG2_3D_FULLSHOT(_FRAME)` (frame screenshot), log `reG2-3d.log` in the data directory.

### Plan for further

1. **Models for objects and pickups** — `Sprite::Draw` now also handles `mObject2CPtr`; needed: `FindObject`
   and `.glb` files (there is only `obj_0.glb`).
2. **Shadows under models** (shadow map in the new pipeline), then **water**.
3. **Full weather**: rain particles, skyboxes from cloud textures, transitions driven by the clock/district.
4. **Ped animation** — the model has a rig (15 bones, skin in the file); currently drawn in bind pose.

## Turn 4: crosshair, mouse, shadows and test build with sprites (2026-12-13)

### Crosshair and controls

| mode | crosshair | mouse | movement keys |
| --- | --- | --- | --- |
| TPP | always the screen centre (`mScreenPxCenterX/Y`) | rotates the camera **and** the character (`Aim()` in 3D mode sets the aim to `CameraYaw()`) | in the camera frame: W = where the camera looks |
| top-down | movement direction when the mouse is idle and the player walks on keys | aim = cursor, like in a twin-stick | as in the original (screen) |

- The character is no longer "pinned" to the mouse every frame (`pSprite->mRotation = sYaw` removed): **the game** turns it
  at its own pace, because the aim is set to the camera direction. The model reads the sprite's rotation, so it stays consistent.
- In top-down `SetAim()` puts the aim 3 cells in front of the character in the key direction, and `DrawReticle` projects that point
  through `PortView::GroundToScreen` — thanks to that the marker is on the right side regardless of the screen axes.
- `PlayerPed()` now also lets the 3D mode through, so TPP works also with CONTROLS = CLASSIC.

### Shadows and lighting

- New pass `PortPass3D::BeginShadow(centre)` / `EndShadow()`: 2048² depth texture, FBO without colour
  (`glDrawBuffers(GL_NONE)`), box 60×60 cells around the character, near/far ±45 cells along the sun.
- Vertices in both passes project through `ProjectLight()` from `shader_common` (shared GLSL), so the depth map
  and sampling in `Shadow()` cannot diverge.
- `UploadLight` supplies real `uLight*` and `uShadowTexel = 1/2048`; previously there was `0`, so shadows were
  off. `REG2_3D_SHADOWSHOT` saves the map (`.pgm`) — verified: the map shows the city from the sun's side.
- The sun direction comes from the level clock, so shadows are **dynamic depending on time of day**.
- Measured: 15:00 at the same spot — with shadows average brightness 65.7 / without 77.5 (76% of pixels differ).

### Test build: rendering from TPP, sprites instead of models

- `REG2_3D_SPRITES=1` — instead of models the **game's sprites** are drawn: `Sprite::Draw` registers a flat quad
  at the 3D level (`PortModels3DDraw::AddSprite`), with a texture from the game palette (`GetSpriteTexture`), rotated like the sprite.
- `REG2_3D_TOPDOWN3D=1` — the same plus the camera at the game's angle (pitch −1.42 rad, 7.5 cells, yaw 0), i.e.
  a **top-down view drawn by the 3D pipeline**. Used for a 1:1 comparison with the game's image.
- The sprite program is a separate shader (quad + alpha test + the same light, shadow and fog).

### Verification

| test | result |
| --- | --- |
| TPP, frame | crosshair exactly at (1280, 720), character under it, NPC/car models |
| top-down, `V` blocked, W/S | no 3D composites, game sprites; the marker follows the key direction |
| shadows 12:00 vs 15:00 vs 17:00 | different shadow layout, at 17:00 the courtyard is in the buildings' shadow |
| `REG2_3D_TOPDOWN3D=1` | 3D level from tiles, player as a **sprite** (head/shoulders from above), HUD and crosshair |
| top-down without switches | 0 composites, 0 instances — the game's image untouched |

### To do further

1. Sprites in TPP should be billboards (now they are flat — in the top-down test that's an advantage).
2. Shadows: PCF filter larger than 3×3, stabilisation (snapping) of the box during movement, shadow under clouds.
3. Models for objects/pickups, water, rain particles.


## Turn 5: test camera, culling, geometry, shadows, driving (2026-12-13)

### What was fixed

1. **Top-down test camera is locked**: `REG2_3D_TOPDOWN3D=1` sets pitch −1.42 / 7.5 cells / yaw 0
   **every frame** (previously once, so the mouse could throw it off), the mouse is disabled, and `V` still toggles between
   the game's image and this view (checked: log `view: top-down (sprites)` → `view: behind the back (3D)`).
2. **Culling**: a tile batch has a box and radius; drawing rejects first by frustum, then by **line
   of sight** marched over the `solid` cell grid (bit per cell and level, 64 KiB, filled in the bake from `mLid`).
   `REG2_3D_NOCULL=1` disables this for comparisons.
3. **Why textures were "missing" in the centre**: geometry was not missing, only **the floor plane lay at
   z = 1.0 — the same height as level 0 lids** and with `GL_LESS` it won against them (equal depth is rejected),
   so whole cells came out as a flat grey rectangle. The plane moved down to z = 0.94.
   In addition the bake prints how many lidded blocks gave no geometry (642 of 85 657 — all with tile index 0,
   i.e. empty in the map data).
4. **Geometry detection system**: after building the mesh it reports degenerate triangles (and rejects them),
   normals not belonging to any family (axes, diagonals, slopes), UVs outside the tile, vertices outside the level's
   eighth-cell grid and non-finite values. Last run: 0 UV out, 0 out of grid, 0 non-finite, 3429 degenerate.
5. **Shadows**: offset along the normal in the depth pass (0.04 cell for the map, 0.02 for models), PCF 5×5
   with smaller bias and 1.25-texel spread — no acne and no stair-stepping on edges.
6. **Driving in TPP**: the camera follows the car's direction (`kChaseFollow = 0.09` per frame), so steering isn't blind;
   the mouse can still look around, and the view returns behind the car.

### Known

- 7227 triangles (2.8%) have a normal outside the families — these are **gradient slopes** (GTA2 has 8 slope steps), the metric
  is informational, not an error.
- Sprites in TPP are flat (test build); billboards are the next step.


## Turn 6: why the user had no models (2026-12-13)

Symptom: black sprite shadows from top-down and no models. Cause: when **models fail to load**, the old code
left the game's sprite layer — and the 3D composition erases bodies, so only the blended shadows remained.
Plus there were no models because `addons` was searched only in the working directory.

Fixes:

1. **The sprite layer always disappears** when the 3D view works. Without models, **billboards from
   the game's sprites** take its place (separate shader; visible from every side, also from the TPP camera, where a flat quad would lie on the ground
   and be invisible).
2. **`addons` search** also in the `.exe` directory (`SDL_GetBasePath`), and the result is logged:
   `models: N from <katalog>; sprites stand in yes/no`.
3. **Build stamp** in the log: `reG2-3D build Dec 13 2026 19:33:26` — you can see at once whether the running file is fresh.
4. `PortModels3DDraw::Ensure` builds the sprite program **independently** of models (previously without models there was
   no program and the fallback couldn't work).

Verification: with `addons` → `models: 80 from ./addons; sprites stand in no`, 120 instances / 50 frames, player as a
model; without `addons` (directory renamed) → `models: 0 from (none); sprites stand in yes`, player visible as a
billboard, **no black shadows**.


## Turn 7: models in TPP, cut-out tiles, camera behind the car (2026-12-13)

1. **TPP = models, top-down = game.** Removed the "no models → sprites in 3D" fallback. When there are no models, the 3D view
   doesn't turn on at all (log: `no models: the 3D view stays off`), so there are no black shadows or invisible
   characters. Sprites in the 3D pipeline remain only for `REG2_3D_SPRITES` / `REG2_3D_TOPDOWN3D`.
2. **addons search**: `REG2_3D_ADDONS`, the game directory, `..`, `./GTA2 DATA`, `../GTA2 DATA`, the `.exe` directory —
   the first hit is logged as `addons found under …`.
3. **Cut-out tiles**: the alpha flag is taken from the **game's draw flags** during capture, batches split into
   opaque/cut-out, and the shader tests alpha only for cut-outs. Street lamps, fences and frames stopped being black.
   Tile loading preserves palette alpha (previously it forced 255).
4. **Camera behind the car** computes the direction from **car movement** (`atan2(dx, dy)` of two positions), not from
   the sprite angle — thanks to that it doesn't matter which way the angle rotates in the data, and reversing doesn't rotate the view. This also removed
   the feeling of "inverted steering": A turns left because the game does so, and the camera follows the movement.
5. Day/night cycle: sun, ambient, fog and sky follow `PortDayNight::Hour()` every frame (without `REG2_3D_HOUR`),
   and the shadow map is redrawn with the new sun direction — the lighting is dynamic.


## Turn 8: V, crosshair, addons search (2026-12-13)

1. **V works again without models**: removed the hard "don't enable 3D without models". No models → billboards from sprites
   (the view works, nothing disappears), plus a loud log `no models under any addons folder: sprite stand-ins`.
2. **addons search is recursive** (`PortModels3D::SearchAndLoad`, BFS up to 3 levels from `.`, `..`, `../..`,
   the game directory and the `.exe` directory). Checked: addons moved to `..\deep\addons` → `addons found from ..: 80 models`.
3. **Crosshair in top-down can be moved again**: "the mouse is in use" is decided by the **frame of the last mouse movement**
   (`port_MouseMovedFrame`, threshold 30 frames), not by comparing cursor positions (a quantised position read as
   "idle" and blocked the aim). Two markers are drawn: the mouse crosshair (always) and a smaller walk-direction marker
   (only when a movement key is held) — the "W shows the direction" requirement without taking away mouse control.
4. Fixed the crosshair drawing condition: previously it required `sMouse || sAimSteps`, so on first launch
   (mouse not yet used, no pad) the crosshair didn't appear at all.


## Turn 9: control and model diagnostics (2026-12-13)

1. **Drive keys in the log**: `drive keys` (what the game listens to: `2 = left`, `3 = right`) and `drive alt keys`
   (W/S/A/D from the port layer). On a clean install it outputs `left 0xCB / right 0xCD` and `left 0x1E (A) /
   right 0x20 (D)` — so the mapping is correct; if a player has it differently, it's visible at once.
2. **`REG2_3D_STEER_INVERT=1`** swaps the two keys in the game registry, without touching the logic.
3. **The car model is not rotated**: checked by rendering at angle 0 and π — at 0 you see the rear (window glass + tail
   lights), at π the front (bonnet). Fitting the model to the driving direction is correct.
4. **Missing models no longer leave 2D sprites**: if the model program fails to build, **billboards from sprites** are drawn
   in the 3D view (the sprite program builds independently and earlier). The message
   `models program failed to build: the sprites stay` goes to the log.
5. The startup log also contains `[render3d] models: N from <katalog>; sprite stand-ins no|yes` — one glance
   tells whether models are there or not.


## Turn 10: skybox, holes in tiles, controls (2026-12-13)

1. **Controls in TPP**: automatic camera following behind the car was the source of the "inverted steering" feeling
   (the world rotates opposite to the turn). Off by default; `REG2_3D_CHASE=1` enables it.
   The keys are correct (`drive keys` in the log: left 0xCB / right 0xCD, alt A/D).
2. **Holes in the map**: alpha cut-out was enabled for every tile the game marked with the `COLOUR_KEY` flag, even
   when its pixels had not a single hole — hence gaps in walls. Now the bake checks **the tile's pixels**
   and cuts only those that actually have transparent points (batches 888 → 909, i.e. split into healthy pairs).
3. **Dynamic skybox**: the sky is now a gradient + **sun disc with glow** + **cloud layer** (Fbm, drifting with
   time), drawn from camera rays, so it rotates with the view. Sun direction and colour come from the game clock,
   cloudiness from the weather (clear 0.22 → rain 1.0), so the sky changes with time of day and weather.
4. Lighting is computed for each map from its own clock (`PortDayNight::Hour()`), and the shadow map is
   redrawn every frame.


## Turn 11: ped skinning, skybox, holes, controls (2026-12-13)

1. **Skeletal animation**: the loader reads the skin (bones, inverse bind, rest transform from the node tree) and weights;
   the shader gets a palette of 16 matrices and blends position/normal. Procedural walk cycle with knee and elbow bends,
   torso and head sway. Verified by render — the character has bent arms and a stride instead of bind pose.
2. **Dynamic skybox**: gradient + sun disc with glow + Fbm clouds drifting with time, depending on time of day
   and weather (cloudiness 0.22 clear → 1.0 rain).
3. **Holes in the map**: alpha cut only when the tile really has transparent pixels (909 batches).
4. **Controls**: the camera in a vehicle no longer turns by itself (that read as inverted steering);
   `REG2_3D_CHASE=1` enables chase.


## Turn 12: menu option, object sprites in 3D (2026-12-13)

1. **CHASE CAMERA as a menu option** (`PortSettings::kFollowCamera`, registry `port_follow_camera`, default OFF,
   group CONTROLS). `REG2_3D_CHASE=1` remains as a shortcut for tests.
2. **Sprites in 3D mode**: every sprite that is not a car or a character with a model — pickups, street lamps, street
   lights, decorations — is drawn as a **billboard from the game sprite** (texture from the game palette, size from
   `mpVisualShape`, rotation from the game). A vehicle/character without a model also gets a billboard, so there are no holes in TPP.
   Every sprite is therefore either a model or a billboard — the 2D layer disappears completely.
3. Model regeneration (peds + 76 cars, high detail) — **not done**; that's a separate stage with a geometry generator.


## Turn 13: sprite extractor and atlases (2026-12-13)

- `REG2_3D_DUMPATLAS=<folder>`: at startup **all** game sprites come out, one page per type
  (`car`, `ped`, `object`, `code_obj1`, `code_obj2`, `map_obj`, `user`, `font`) plus JSON manifests with rectangles.
  Saved in `RGBA` format (magic, w, h, pixels), read by `tools/audit/rgba_to_png.py`.
- Checked: `atlas_ped` 1024×419 (peds, weapons, effects), `atlas_car` 1024×876, 512 entries each.
- This is the input for the model generator: names `typ_indeks_paleta` link a model to a specific top-down view graphic.
- Model generator (peds + 76 cars, high detail) — next stage, on these atlases.


## Turn 14: ped generator — prototype (2026-12-13)

- `tools/models/peds.py`: writes a `.glb` with a rig (16 bones, the same names and proportions), weights, `inverseBindMatrices`
  and six ped materials. The model **loads in the game and animates** (checked: render in TPP).
- **Not installed**: the procedural geometry came out cruder than the existing hand-made files (763 vertices,
  868 triangles, visible angular hands and simplified head). I left the originals in `addons/models`,
  and the script as a generator skeleton — reusable: rig, weights, glTF exporter and material mapping.
- Conclusion for further: the generator must get better shapes (profile loops instead of single cylinders, head from
  a profile, hands as 5 fingers or a chamfered block), or models made in Blender, with the script only deriving
  colours/UVs from the atlases.


## Turn 15: new ped models — installed (2026-12-13)

- `tools/models/peds.py` rewritten to use **lofts** (tubes through profiles): torso with 5 cross-sections, arms and legs with 3–4,
  collar, head with jaw/nose/ears/hair cap, hands with thumb, feet with toes.
  `ped_000/158/316.glb` at **1184 triangles** each (was 868), 863 vertices.
- Render comparison (old vs new, same camera): the new one has a smooth torso, distinct arms with hands, a neck and
  a head with details; the old one was angular. **New versions installed** in `addons/models` (both copies).
- Rig unchanged (16 bones, the same names), so the walk animation works as before; colours still taken from the sprite.


## Turn 16: remaps, damage atlas, user.png colour (2026-12-13)

1. **`atlas_damage`** (a new page): all car damage textures from `GetCarDamageTexture` — 64 entries, 1024×612.
   This is the input for the damage model (wheel arch/door masks to overlay on the body).
2. **Remaps (NPC clothes, car paint)**: the dumper iterates 3 palettes × 16 remaps, but `GetSpriteTexture` returns
   **the same texture and palette** for a remap — variants are created only in `Gtx::GetTruePalette`, called when drawing.
   Trying to call it in the dumper crashed the dump (0 pages), so I went back to the stable version; solving remaps is
   the next step (via `GetTruePalette` with a proper palette range).
3. **`user.png` has wrong colours — confirmed.** Comparison: the old `addons/atlases/user.png` (1024×641) has faces in
   sepia, white lettering and colourless icons; the new `atlas_user` (1024×932) from the extractor shows the same faces,
   weapons and fonts in true colours. The bug was in the old pipeline, not in palette decoding.

## Turn 17: remaps closed, headless tests, screenshots from the game (2026-12-13)

1. **Remaps work.** The error was in my reading of the API: `palette_type` in `GetSpriteTexture` is not a palette number
   (0–2, of which 0 and 1 return NULL), but a **palette type** (`sprites_2`, `car_remaps_3`, `ped_remaps_4`, … from
   `palette_types_enum`), and `remap` is a variant within the set. The dumper now reads directly
   `RemapTextureSet::GetRemappedTexture(index, remap)` from `mCarRemapTextures` / `mPedRemapTextures` /
   `mCodeObj…` / `mMapObj…` / `mUser…`, with ranges from `mTextureCount / mRemapsPerSprite` (without going outside the
   array — the earlier crash came from exactly that) and names entries `typ_indeks_p<prawdziwa paleta>_r<remap>`,
   where the palette comes from `Gtx::GetTruePalette(mPalType, remap)`.
   Result: `atlas_ped` **25 634 entries (24 648 with a remap, palettes 3118–3170)**, `atlas_car` **3 361 (2 772,
   palettes 3081–3117)** — i.e. all NPC clothes and all car paints are in the atlases.
   In the game colours were already per-instance anyway: `frame3d` takes `pSprite->mPaletteType, pSprite->mRemap` and that's
   exactly the same variant that goes to the atlas.
2. **Headless tests**: `REG2_3D_HIDDEN=1` — `ShowWindow` does nothing, so the window stays hidden from creation
   (the GL context and frame buffer are real). Together with `REG2_3D_MAXFRAMES` the run ends by itself.
3. **Screenshots straight from the game**: `REG2_3D_FULLSHOT=<plik>.png` (+ `_FRAME`, `_EVERY=n` for a series). The screenshot is read
   from the **renderer's own target** (`mFbo`, `mTargetW×mTargetH`), not from the window — the window only gets a letterboxed
   copy at presentation, which isn't there when the window is hidden (the first attempt gave a 1280×720 image in the corner
   of 2560×1440). PNG is written by zlib in the game, without `rgba_to_png.py`.
4. **The sky finally depends on the clock**: `EffectiveSun` took the sky colour only from the weather (`mSkyHorizon`), so
   at 23:00 the sky was daytime and every hole in the map glowed like a white blotch. Now weather gives the tint, the clock —
   the brightness (scale from `sSun.mSky`), the same for `glClearColor` and the sky gradient. The bottom of the celestial sphere (rays
   below the horizon) is darkened, so empty map cells read as a shaded distance, not as a hole.
5. **The fallback floor plane didn't draw — fixed.** `REG2_3D_FLOORDBG=1` (red colour) didn't leave
   a single red pixel: the quad at `kFloorZ = 0.94` went without its own VAO, on state left over from the game renderer,
   where our attributes aren't enabled. Now it has its own `sGroundVao` with pointers set, and after the fix
   it covers exactly the places where the sky used to glow.
6. **Where those holes come from in the first place**: the top-down view shows a **ceiling** in that spot (wooden, with the inscription "RE-VERSE"),
   and the TPP camera stands under it. Our bake takes from each cell what the game renderer draws (i.e. the top), so
   there's no floor under the roof in the mesh. To do separately: for cells with a roof above the camera, draw the level
   below. The fallback plane is a stopgap for now, but it no longer glows.


## Turn 18: wall culling, atlases with correct colours, states and scaling (2026-12-13)

1. **Culling rewritten to use the view volume.** The old version tested the batch **centre** against the camera cone, so
   a wall running across half the screen (centre outside the cone) and the floor the camera stands on dropped out of drawing —
   hence the missing walls. Now a batch is rejected only when **all eight corners** of its box
   lie outside one of the five view planes (near, left, right, top, bottom). Additionally **line-of-sight clipping
   is off by default** (`REG2_3D_OCCLUDE=1` enables it): a wall panel lies in a cell that is "solid",
   so the ray to its centre ended in its own cell and the wall culled itself.
   Result in the log: `culling: 610 batches drawn, 296 dropped by the camera test` (previously 752/154 — less drawing,
   but without vanishing walls).
2. **Atlases with correct colours, variants, states.** The new `tools/atlas/build_atlases.py` takes the dump from the game
   (`REG2_3D_DUMPATLAS`, colours as the renderer samples them) and builds a set for `addons/atlases`:
   - **separate runs for states**: `ped_stand` (16 768 entries) and `ped_lie` (8 866) — a lying/dead NPC doesn't mix
     with standing frames, so height and silhouette can be taken from them; `car_body` (3 265), `car_door` (96, open
     doors) and `damage` (64 damage masks),
   - `state` = frame position in the eight-block (the animation frame the game plays), `pose` = `stand|lie|body|door`,
   - every entry has `palette` and `remap`, so NPC clothes and car paints are distinguishable without comparing pixels,
   - **2× upscaling** (Lanczos) of the `ped_*`, `car_*`, `damage` pages — models are built from these textures; the remaining
     pages (font, user, code_obj, map_obj) stay at 1× as reference material,
   - duplicates (the same graphic under many palettes) are composed once and entries point to the same rectangle.
   The `ped.rgba` / `car.rgba` pages loaded by the 3D pass are written from the base (palette 2, remap 0) at 1× — a texture
   larger than the driver limit simply wouldn't load.
   The set was replaced in `build-3d-win/addons/atlases` and `GTA2 DATA/addons/atlases` (13 manifests, 35 PNG, 2 RGBA).
3. **Verification**: `ped_stand.png` shows peds in various clothes (pink, blue, olive, purple,
   green) at 2×; after the swap the game loads `car.rgba 1024x788` and `ped.rgba 1024x336` and renders TPP unchanged.

## Turn 19: plan of next steps (2026-12-13)

- New `PLAN-3D.md` with the order of work. Priority: **wall textures in TPP** — the user's diagnosis is accurate and
  is confirmed in the code: top-down draws **one tile at a time through a shared 128×128 texture**
  (`TextureCache::mpSharedTexture`, 0x1544), re-pointed to other data for each tile. In GPU memory there is therefore
  only what the top-down view asked for; vertical walls and interiors aren't drawn, so their textures never
  reach the GPU. Plan: own tile cache (`tiles3d`), the set needed in a frame from the bake, streaming with a budget and LRU,
  a material instead of a white texture until loaded, diagnostics `tiles: resident/missing/unresolved`.
- Further in the plan: culling (finish: batch per region instead of per texture, occlusion by boxes, `CULLDBG`),
  floor under roofs, car model generator (paint variants, doors, damage from `damage`), ped models from the
  `ped_stand`/`ped_lie` states and `state` frames, performance measurement and tidying `build-3d-win`.

## Turn 20: tile measurement — the "missing textures" hypothesis refuted (2026-12-13)

- Tile diagnostics added to `world3d`: counters of uploaded/unresolved/single-colour batches and
  `REG2_3D_TILEDBG=1` (texture, size, first pixel, box, `vert`) per batch.
- **Measurement:** `[render3d] tiles: 906 uploaded, 0 unresolved, 3 flat, 559 of 906 batches are vertical`.
  So every texture the geometry refers to (559 batches are walls — vertical) **is in the GPU**; none is
  missing, 3 are single-colour. Tile streaming by itself won't fix the missing walls.
- Batches have boxes for the whole map (`6,56,2 .. 244,181,4`), because they group vertices of one texture from the whole level —
  this confirms the need to split into clusters (culling rejects almost nothing).
- **Changed the order in `PLAN-3D.md`**: the main suspect is now **wall texture assignment in capture**
  (`PortBeginLayer`/`RenderVerts` take the texture from the current layer state). Step 1: store the tile index
  from the block together with the vertices and take the texture from the index. Cache with LRU (streaming) stays as point 3 — needed,
  because 906 textures sit in the GPU permanently and nobody evicts them.

## Turn 21: tiles measured, suspect rejected, per-level planes (2026-12-13)

1. **Capture takes the texture from the specific primitive**, not from the "current layer state" — in `RenderVerts`
   `pTexture` from the draw call goes to `PortWorld3D::CaptureTriangle`. The turn 20 hypothesis falls: wall textures
   are correct, confirmed by the measurement (`0 unresolved`). **The problem is not in textures or in culling.**
2. **A screenshot at `REG2_3D_YAW=90` shows where the holes really are**: the large grey area next to the player is
   **the fallback floor plane**, not the sky — i.e. at this spot the bake has no floor tiles.
3. Cause: the game renderer **ends drawing the block at the first visible surface**. For a cell under a roof
   it returns only the roof and doesn't descend to level 0, so the interior floor never gets into the mesh. This is the same as
   point 3 of the plan ("floor under roofs"), just named on the renderer side, not the map data side.
4. **Done**: instead of one fallback plane there is **one per each of the 8 levels** (`z = level + 0.94`,
   48 vertices in one VBO). A camera under a roof now sees its own level's plane, not the sky — the hole
   stops glowing, but there is still no real floor there.
5. **Next step (new point 3a in the plan)**: force the bake capture of **all levels of a block** — when stepping
   a block, call `RenderBlockAt` for levels 0..7 even when a higher level has a roof (e.g. by temporarily zeroing
   the "visible from top" flag for levels above the target), then merge: the roof stays, the interior floor is added.

## Turn 22: per-level bake measurement — floors are there, holes are map "void" (2026-12-13)

- A **per-level** triangle counter added to the bake:
  `level 0: 5382, 1: 79260, 2: 51634, 3: 50541, 4: 36016, 5: 22332, 6: 13188, 7: 0` and
  `geometry check: 85657 lidded blocks, 624 without geometry (0,7 %), 20687 faces without geometry, 12481 empty
  cells, 258353 triangles`.
- Conclusion: **the bake is complete** — level 7 has nothing (the map doesn't use it), level 0 is the base under the road, and
  the street and courtyard surface is **level 1** (lid drawn at z=2). This matches the camera at z≈2.8.
- The grey field next to the player is therefore **cells without a lid at level 1** — in top-down the game fills them with its own background.
  This is not missing streaming or culling: there simply is no tile in those cells. The fallback plane is meant
  to cover them, but its colour (light grey) reads like a missing texture.
- Next step: **void in the game's background colour** — instead of one grey colour take the background colour with which the game draws empty
  cells (`Draw`/clear of top-down), and darken it with distance; optionally tile with the last known
  tile from the cell's neighbourhood. Criterion: empty cells look like the top-down background, not like a hole.

## Turn 23: "void" stopped looking like a hole (2026-12-13)

- The fallback plane (empty map cell) gets **grain** in the shader (`uFlat`): colour modulated by a hash of
  position (`vUv * 512`, range 0.78–1.22) and passed through `FogAndFade`, so it reads like concrete/asphalt in the distance,
  not like a flat grey panel; far away it blends into the fog.
- Checked with the screenshot `dumped/void1.png` (`YAW=90`, 12:00): the area without a lid at level 1 now looks like
  pavement, not like a missing texture.
- Still a stopgap: ultimately (plan point 3) empty cells are to take a tile from the neighbourhood or the top-down background colour.

## Turn 24: empty cells paved with a real tile (2026-12-13)

- The bake picks the **largest flat batch of the level** (road/courtyard) and its texture becomes the surface
  of the fallback plane: `sVoidTexture`, plane UVs `0..256` (one tile per cell, `GL_REPEAT`).
  When there is no such batch — return to flat shadow with grain.
- Log: `[render3d] void paving: a real road tile`.
- Effect (`dumped/void2.png`, `YAW=90`, 12:00): the area without a lid looks like concrete pavement with joints, not like
  a grey panel or a missing texture.
- Left to do (plan point 3): take the tile **from the neighbourhood of a specific cell**, not one for the whole map —
  then pavement slabs and asphalt will match what's beside them.

## Turn 25: paving empty cells from the neighbourhood — rolled back to debugging (2026-12-13)

- Done: for an empty cell (`mLid == 0`, no geometry) the bake adds a quad with the texture of the **neighbouring tile**
  (`prevTexture` from the last cell that produced geometry), at `z = level + 0.97`.
- **Didn't work out**: with paving enabled the image got a duplicated ceiling (planes at levels 2–6 above
  the camera) and the build ended with an access violation after level 1. An added condition "only above a cell with a lid" reduced
  the count from 2914 to 240, but the crash remained — cause unidentified.
- **Delivery state**: paving **off by default** (`REG2_3D_PAVECELLS=1` enables it); the plane with the road
  tile from turn 24 works instead. Absence of the crash and of the duplicated ceiling confirmed by screenshot (`dumped/void5.png`).
- To do: find the source of the crash (suspicion: `prevTexture` from `GetTexture()` isn't the same object as
  the key in `sByTexture`, so a batch is created with a texture the loader doesn't know) and only then enable it again.

## Turn 26: paving empty cells works — walking level only (2026-12-13)

- Source of the crash and the "duplicated ceiling" from turn 25: **all levels** were being paved. Restricting to
  **level 1** (the street/courtyard surface the camera stands on) removes both: `bake level 1: 79740
  triangles, 240 empty cells paved from a neighbour`, no crash.
- Empty cells get a quad with the texture of the **neighbouring tile** (`prevTexture` from the last cell with geometry,
  `GetTexture(mLid)` from the game cache), at `z = level + 0.97`; the rest of the map still uses the level plane.
- Effect (`dumped/pave2.png`): the area without a lid looks like a concrete plaza slab with joints, matching the pavement next to it.
- Enabled **by default**, disabled by `REG2_3D_NOPAVECELLS=1`. To do later: paving higher levels
  requires a "visible from the camera" condition (today it gives mirror planes above the roof).

## Turn 27: batches cut into 16×16 regions — culling starts working (2026-12-13)

- `world3d` now splits the vertices of each tile into **16×16-cell regions** (`kClusterShift = 4`) and creates
  a separate batch per region (`batchOf(...)`). Previously a batch covered the whole level, so the box was the size of the map and
  the camera test couldn't reject anything.
- Measurement: `world: 258833 triangles, 907 batches, 907 tiles` → after splitting **16 659 batches**, of which
  `culling: 5043 drawn, 11616 dropped (70 %)`.
- Image unchanged (screenshot `dumped/cluster1.png`): wall textures, ped models, paved void — nothing vanished.
- Cost: ~5 thousand draw calls per view pass (plus shadow pass). Next step: trim the shadow pass to the light box
  and measure frames (`REG2_3D_STATS`), possibly enlarge the region to 32×32 if draw calls start to
  dominate.

## Turn 28: shadow pass trimmed to the shadow map range (2026-12-13)

- The sun pass no longer draws all batches: a batch is dropped when its **box** is farther than 45 cells from
  the camera (`kShadowReach`), because beyond that nothing will hit the shadow map. The counter in the log distinguishes the passes:
  `culling (sun): 2011 batches drawn, 14648 dropped` (88% less work than 16 659).
- View pass unchanged: `culling: 5043 drawn, 11616 dropped`.
- Image and shadows unchanged (screenshot `dumped/shadowcull.png`).
- To do: a more precise light box (from `LightCentre`/`LightExtent` in `pass3d`) instead of a radius of 45,
  and `REG2_3D_STATS` with times to judge whether 5 thousand view draw calls are already a problem.

## Turn 29: draw cost measurement, 32×32 regions (2026-12-13)

- `REG2_3D_STATS=1` now measures the actual cost of the view pass:
  `stats: world draw X ms/frame, N batches/frame` every 60 frames.
- Measurement for **16×16** regions: 8.4–9.1 ms/frame at 5043 batches — i.e. ~50% of the 60 fps budget for drawing
  the city alone. Draw calls, not triangles, were the bottleneck.
- Change `kClusterShift` 4 → **5 (32×32 regions)**: **4.7–5.4 ms/frame**, 2927 batches (~45% drop),
  `culling (sun): 1318 drawn, 7604 dropped`. Image unchanged (`dumped/cluster32.png`).
- Note: with `MAXFRAMES=260` one run ended with an access violation (didn't repeat at 120 frames) —
  to be investigated separately, doesn't look related to the statistics.

## Turn 30: intermittent crash fixed (GPU leak on re-bake) (2026-12-13)

- Crash from turn 29 reproduced: it ended **right after `world bounds`**, i.e. inside `Build()`, and only on longer
  runs.
- Cause: `Reset()` cleared the batch and texture lists, but **didn't free GPU objects** (`glDeleteBuffers` /
  `glDeleteTextures`) and skipped `sBatchAlpha.clear()`. Every re-bake (map/district change) added thousands more VBOs and textures,
  until the driver stopped accepting them.
- Fixed: `Reset()` frees the VBOs and textures of the previous bake (`sGl` saved at `Build`) and clears all
  parallel arrays.
- Verification: a **400-frame** run ends cleanly (`EXIT=0`); previously 260 frames gave an access violation.
## Turn 31: “punchy" colour grading attempt — reverted (2026-12-13)

- Goal: TPP looks flat compared to top-down. Attempt 1: albedo without `ToLinear`/`Tonemap` — came out **too dark and green**
  (Shade expects linear albedo). Attempt 2: stay with the current pipeline and boost saturation/contrast after
  `ToSrgb` — the pass ended with an access violation (–1073741819), the image could not be verified.
- **Delivery state**: the shader is back to the baseline version, a 140-frame pass is clean (`EXIT=0`).
- Conclusion for the next turn: do not guess parameters. First a **comparison harness**: the same frame in top-down and in
  TPP (`REG2_3D_FULLSHOT`), then compute the mean brightness and saturation of both images (histogram in HSV), and only then
  tune exposure/saturation/tonemap so that TPP hits the top-down values.

## Turn 32: TPP colour grading measured and matched to top-down (2026-12-13)

Measurement instead of eye: the same frame in top-down and in TPP (`REG2_3D_FULLSHOT`), world area (without HUD and Napis),
HSV statistics over 256×144.

| image | brightness (V) | saturation (S) | RGB |
| --- | --- | --- | --- |
| top-down | 0,252 | **0,209** | 61,1 / 60,4 / 54,7 |
| TPP (before) | 0,234 | **0,072** | 56,5 / 57,5 / 58,3 |
| TPP (after 1st iteration, S=2,35) | 0,254 | 0,157 | 59,9 / 59,9 / 60,3 |
| TPP (after 2nd iteration, S=3,10) | 0,268 | **0,220** | 58,6 / 60,7 / 62,0 |

- Cause of the “flatness": TPP saturation was **3× lower** than in top-down (0,07 vs 0,21) — the
  `ToLinear → Shade → Tonemap` pipeline ironed out the colours, even though the tiles have their own shading in the pixels.
- In the world shader, after `ToSrgb`, a correction was added: saturation boost (`mix(luma, kolor, 3,10)`) and a warm tint
  `(1,07, 1,01, 0,93)`. TPP saturation 0,220 vs top-down 0,209, brightness 0,268 vs 0,252.
- Screenshots: `dumped/cmp_top.png`, `dumped/cmp_tpp3.png`.
- Note: the measurement covers different content (TPP sees more sky), so RGB still comes out cooler — the next step
  is a “world geometry only" mask (skip sky pixels) to also match the colour balance.

## Turn 33: TPP colour balance matched (“material only" mask) (2026-12-13)

Measurement with mask `V < 0,55` (skips sky and bright background, i.e. compares the material itself):

| image | V | S | RGB | R−B |
| --- | --- | --- | --- | --- |
| top-down | 0,212 | 0,219 | 52,1 / 50,1 / 44,3 | 7,8 |
| TPP before this step | 0,205 | 0,214 | 48,0 / 46,1 / 45,0 | 2,9 |
| TPP after tint correction | 0,237 | 0,229 | 56,2 / 55,0 / 50,3 | 5,9 |

- Saturation and brightness already matched; what was missing was **warmth** — top-down has a clear R>G>B bias (7,8), TPP was almost
  neutral (2,9).
- Shader correction: tint `(1,10, 1,03, 0,88)` after the saturation boost. Warm bias 5,9 vs 7,8 (difference ~25 %),
  brightness 0,237 vs 0,212 — within the frame content difference (TPP sees other parts of the city).
- Screenshots: `dumped/cmp_top.png`, `dumped/cmp_tpp4.png`. Further tuning would take ~0,95 exposure.

## Turn 34: shadow pass trimmed to the light box (2026-12-13)

- Instead of a radius of 45 from the camera, the sun pass uses the **actual shadow map box**:
  `PortPass3D::ShadowCentre()` / `ShadowExtent()` (`kShadowExtent = 30`, +8 margin for tall walls protruding
  from outside). A batch is dropped when its box lies outside that range.
- Measurement: `culling (sun): 971 drawn, 7951 dropped` (was 1318/7604), `world draw 4,9 ms/frame` (was ~5,0–5,4).
- By the way: the accessor definitions had to move out of the anonymous namespace, otherwise the linker could not see them
  (`undefined symbol PortPass3D::ShadowCentre`).

## Turn 35: exposure — attempt reverted, measurement requires a fixed clock (2026-12-13)

- Attempt to lower brightness (tint 0,99/0,93/0,79) **worsened** the result: R−B dropped from 5,9 to 1,5 with almost
  unchanged brightness (0,233 vs 0,237).
- Cause: each pass starts at a **different time of day**, and the sun and sky depend on the clock — comparisons between
  passes are burdened with a variable I do not control.
- **State**: tint returned to the measured version `(1,10, 1,03, 0,88)` (S 0,229 vs 0,219; R−B 5,9 vs 7,8), control
  pass 130 frames clean (`EXIT=0`).
- Condition for further colour tuning (added to the plan): **fixed clock** `REG2_3D_HOUR` and fixed weather
  (`REG2_3D_WEATHER=clear`) in both comparison frames, otherwise one measures noise, not the difference.

## Turn 36: TPP colour grading matched to top-down on a controlled pair of frames (2026-12-13/14)

Condition from turn 35 met: **fixed clock** `REG2_3D_HOUR=12`, `REG2_3D_WEATHER=clear`, same point, mask
`V < 0,55` (material only).

| image | V | S | RGB | R−B |
| --- | --- | --- | --- | --- |
| top-down (reference) | 0,212 | 0,219 | 52,1 / 50,1 / 44,3 | 7,8 |
| TPP before tuning | 0,270 | 0,287 | 66,1 / 60,2 / 50,8 | 15,2 |
| **TPP after tuning** | **0,215** | **0,204** | **52,1 / 49,5 / 46,0** | **6,0** |

- Conclusions from the measurement: with a fixed clock TPP was **too bright, too saturated and too warm** — the previous “matching"
  measured different times of day and was accidental.
- New values in the world shader: `mix(luma, outv, 2.40)` (saturation) and tint `(0.84, 0.81, 0.75)` (exposure
  and warmth). Brightness hit exactly (0,215 vs 0,212), saturation 0,204 vs 0,219, warmth 6,0 vs 7,8.
- Screenshots: `dumped/ctl_top.png` (reference) and `dumped/ctl_tpp2.png`.
- Procedure for the future (for the plan): evaluate every colour/lighting change **only** on a frame pair with
  `HOUR=12`, `WEATHER=clear`, mask `V < 0,55`; otherwise the result is random.

## Turn 37: sprite texture on the model in real time (2026-12-13/14)

- The function **already existed and worked**: `PortModels3DDraw::SpriteTexture(gl, pKey)` takes the sprite from game memory through
  the loader (`LoadSpritePixels`, i.e. `STexture` + palette + remap of that instance), uploads it to GL and keeps it in the
  `key → GLuint` cache. No asset files along the way.
- Connected to **models**: when drawing an instance, if `mSpriteKey` is set, that texture is bound instead
  of the sheet (`sSheets`), so the model gets its sprite's texture on the fly.
- **Disabled by default** (`REG2_3D_SPRITETEX=1` enables it): with the mode enabled the pass ended with an access
  violation (–1073741819) — most likely the sprite loader is called from the drawing loop for keys the
  billboard path never touched before. With the mode disabled: 130 frames, `EXIT=0`.
- To do: determine which `mSpriteKey` values blow up the loader (log the key before the call), and then enable by default.

## Turn 38: crash does not come from the sprite texture (2026-12-13/14)

- Key logging added to `SpriteTexture` (`REG2_3D_SPRITETEXDBG=1`).
- The pass with `REG2_3D_SPRITETEX=1` **printed not a single `[spritetex] key …`** and ended with
  –1073741819 → the loader call was never reached, so the access violation is **elsewhere**.
- This is the same intermittent crash that appeared already without this function (turn 31: 130 frames, turn 29: 260 frames) —
  most likely at a map/district transition. Conclusion: it cannot be attributed to the function until there is a stack trace.
- **To do (highest technical priority)**: a diagnostic build with **ASAN** (clang64 supports
  `-fsanitize=address` on Windows) or a minidump via `MiniDumpWriteDump` in the exception handler; then the crash will show the file
  and line instead of just the error code.
- Delivery state: the `SpriteTexture` feature on models stays (opt-in `REG2_3D_SPRITETEX=1`), key logging stays under
  `REG2_3D_SPRITETEXDBG=1`, default pass 130 frames clean (`EXIT=0`).

## Turn 39: exception filter + cause of the intermittent crash (2026-12-14)

1. **Exception filter** (`main.cpp`): `SetUnhandledExceptionFilter` logs the exception code, address and **stack**
   (`CaptureStackBackTrace`, 32 frames) to the log before the process dies. Build with symbols: `build-3d-dbg`
   (`RelWithDebInfo`, exe 52 MB). Without it the crash gave only `-1073741819`.
2. **Established**: the access violation (`0xc0000005`) happens **in a DLL outside our module** (addresses 0x7FF7…/0x7FFA…,
   not in `reg2.exe` at 0x140000000+) — i.e. in the driver/SDL, called from our drawing. It is not a pointer bug
   in the game code, but **use of a deleted GL object**.
3. **Cause and fix**: `Reset()` (on map change) deleted the batch textures but left **`sVoidTexture`** —
   the identifier of the paved floor. The first pass after a map change bound the deleted name in the floor pass
   and the driver crashed. Now `Reset()` zeroes `sVoidTexture`.
4. **Verification**: 420 frames with `REG2_3D_SPRITETEX=1` → `no crash`, `EXIT=0`.
5. By the way, confirmed: the sprite texture on models (`SpriteTexture`) was not the source of the crash — the key log
   showed the loader was never reached at all.

## Turn 40: handoff documentation (2026-12-14)

- New **`HANDOFF-3D.md`** — starting point for a new session: where things are, build commands (`build-3d` Release,
  `build-3d-dbg` with symbols), windowless test procedure + in-game screenshot, complete state of affairs (what works, with numbers),
  table of **disabled switches with reasons**, order of 7 next tasks with criteria, and working rules
  (measure before changing, frame pair `HOUR=12`/`clear`, log instead of guessing).
- `PLAN-3D.md` got a reference to the handoff at the top; details and acceptance criteria stay in the plan.
- Delivery state: `build-3d-win\reg2.exe` + DLLs + `addons` (80 models, 2× atlases), `GTA2 DATA\reg2.exe` the same
  build. Last control pass: 420 frames, `EXIT=0`, `world draw ~4,9 ms`, `culling (sun): 971/7951`.

## Turn 41: Linux portability + final verification (2026-12-14)

- **`pass3d.cpp`**: `_stricmp` (MSVC) replaced with a character-by-character comparison when detecting `.png`.
- **`main.cpp`**: exception filter under `#if defined(_WIN32)` (on Linux: `gdb` / `-fsanitize=address`); fixed
  `\\n` to `\n` in the crash log (previously lines ran together).
- Control pass after the changes: the frame screenshot was saved correctly, but the process **sometimes** ends with an access
  violation already after `exit() called before the game returned` — i.e. during exit cleanup, not drawing.
  The same symptom without our switches (140 frames → crash, 420 frames → `EXIT=0`). Noted in the handoff as a
  known issue to be caught on Linux by ASAN.
- `HANDOFF-3D.md` got a **“Portability: Linux build"** section: what is already fixed, what remains
  (`-lz -luuid -lole32` only for Windows, `window.cpp`/`kernel.cpp` Win32, data paths, `python3`).

## Turn 42: Linux build + cause of the crash on exit (2026-12-14)

- **The Linux build works**: `build-3d-linux`, clang 23 + lld, SDL3 3.4.22, Mesa 26.3 (Radeon RX 9070 XT).
  Three portability fixes:
  1. `renderer/world3d.hpp`, `renderer/world3d_capture.hpp` — `size_t` without `#include <stddef.h>`; MSVC pulled it in
     by accident, clang did not.
  2. `compat/src/pad.cpp` — `port_ControlKey`/`port_AltControlKey` defined as `DWORD`, declared in
     `port_platform.hpp` as `unsigned long`; on Linux (`__LP64__`) `DWORD` is `unsigned int`, so it was a
     clash of “functions differing only in return type". The definitions are now `unsigned long`, like the declarations
     (on Windows both types are `unsigned long`).
  3. `port/CMakeLists.txt` — zlib: `pass3d.cpp` (PNG screenshot) calls `compressBound`/`compress2`/`crc32`. For
     `NOT WIN32` there is `find_package(ZLIB REQUIRED)` and `target_link_libraries(gta2gl PRIVATE ZLIB::ZLIB)`; Windows
     still takes `-lz` from `CMAKE_CXX_STANDARD_LIBRARIES`.
- **The toolchain must be the one from the repository**: `-Wl,--no-dependent-libraries` and `-Wl,--error-limit=0` are lld options,
  and `port/toolchain-linux64-clang.cmake` adds `-fuse-ld=lld`. Configuration without that file fails at system `ld` linking,
  which does not know these options.
- **Verification**: 130 frames, `REG2_3D_FULLSHOT` (2560×1440) saved and inspected — TPP with HUD, the same numbers
  as on Windows: 258 833 triangles, 2927 batches, `culling (sun): 971/7951`, `world draw 0.60 ms/frame`.
- **Crash on exit — cause found and fixed** (ASAN, `build-3d-linux-asan`). `compat/src/dinput.cpp`
  kept devices in a static `std::vector<Device*> sDevices`. The frame limit calls `exit()` **in the middle of drawing
  a frame**, and then glibc runs static destructors in an order we do not control: the vector was already
  destroyed when the static destructor `InputRecorder_67F8B0` released the devices, and `Device::Release()` did
  `erase` on freed memory. ASAN: `heap-use-after-free` in `dinput.cpp:373`, stack
  `exit → InputRecorder_67F8B0::~InputRecorder_67F8B0 → free_input_devices → Device::Release`.
  Now the list lives on the heap for the whole process (`Devices()`), so destructor order no longer matters.
- **Fix verification**: 5 × 140 frames, 240 and 420 frames → `EXIT=0`; ASAN without `heap-use-after-free`.
  Four `global-buffer-overflow` remain in the game code (`KeyboardLayout::GetLayout` reads 4 bytes from a 3-byte
  `"  "`, `DrawTextureScaled`) — that is how the original is, harmless, we do not touch it (matching).
- **How to run ASAN** (on Linux): build with `-fsanitize=address -fsanitize-recover=address`, pass with
  `ASAN_OPTIONS=detect_leaks=0:alloc_dealloc_mismatch=0:halt_on_error=0`. `alloc_dealloc_mismatch=0` is necessary
  because `Source/crt_stubs.cpp` replaces `operator new/delete` with `crt::malloc/free`; `-fsanitize-recover` — because without
  it the first (harmless) report in the game code ends the process before it reaches exit.

## Turn 43: car model generator from game data (2026-12-14)

- **Measurement before the change: car table from the game.** New switch `REG2_3D_CARDBG=<file>` dumps the whole
  `car_info` table (to JSON), one line per car: `sprite` (sprite index in the `car` run), `w`/`h` in pixels
  (64 px = 1 cell), `front_wheel`/`rear_wheel`, `front_window`/`rear_window`, `doors`, `remaps`, flags.
  Result: **83 entries**, sprite 0–75 — i.e. **one car = one sprite** (and not 8 rotation frames as the
  plan assumed: 416 entries in the atlas are the same sprite under many palettes/remaps). `num_doors` is read via offset
  (`num_remaps + 0xE`), because in this structure `remap[]` has variable length.
- **`tools/cars/cars.py`** — generator modelled on `peds.py`, but without a skeleton (a car is one solid):
  - **silhouette from the atlas**: the car outline is `car_body` (palette 2, remap 0) cropped to the **outline of opaque
    pixels** and stretched to `w × h` from the table (the sheet itself has margins — without cropping the model came out wider
    and IoU dropped from 0,92 to 0,57),
  - **body** lofted through 40 stations along the length with a smoothed width profile and height profile
    (bumper → bonnet → window glass → roof → rear), rounded section with a slightly narrowed roof,
  - **cabin** (window glass) as a separate solid on the roof plateau — between stations where the profile has full height,
    so it does not stick out over the boot (the first version “floated" above the car),
  - **wheels** at `front_wheel`/`rear_wheel` from the table, radius 0,105·length, rim 48 % of radius (a full disc
    read as a white wheel),
  - materials named as the renderer reads them (`car_paint`, `car_glass`, `car_trim`, `car_chrome`, `car_lamp`,
    `car_lamp_rear`, `car_underbody`, `car_tyre`, `car_rim`) — paint still comes from the instance's live sprite,
  - no UV (one constant): the renderer samples the texture only when UVs spread, so the car is painted with the
    material colour, without stripes from the atlas.
- **Criterion measured**: `--check` rasterises the solid in top-down projection and compares it with the sprite mask (IoU).
  76 cars: **min 0,806, mean 0,903**, 1668 triangles per car.
- **In-game verification**: the whole generated set in `addons/models`, `REG2_3D_TESTMODEL=0` (screenshot
  `dumped/car000-v8.png`, comparison with RNC2 in `dumped/car000-compare.png`), 420-frame pass → `EXIT=0`,
  131 328 model triangles. Then the set was **withdrawn from the installation**: it is faithful to the atlas silhouette, but geometrically
  simpler than the RNC2 models (flat cabin, rims read as white wheels), so `addons/models` went back to RNC2
  — verified: the screenshot with the restored models is **pixel for pixel** the same as before the turn
  (`dumped/car000-restored.png` vs `dumped/car000.png`).
- **Two sets lie side by side**: `assets-backup/models-cars-rnc2/` (previous state, installed today)
  and `assets-backup/models-cars-regen/` (generated). Installing the generated ones is one `cp car_*.glb` to
  `addons/models` (or `python3 tools/cars/cars.py … --out "GTA2 DATA/addons/models"`).
- Next step, if generated cars are to go in permanently: improve wheel readability (rim vs tyre vs black underbody) and give a faster, less “boxy" cabin profile — today they meet the criterion, but look worse.

## Turn 44: model viewer, “holes" view and telemetry for the agent (2026-12-14)

**1. `tools/models/modelsheet.py` — models without the game.** Orthographic rasteriser on numpy (no GL, no window): 12 views
per model (8 rotations + top/bottom/front/side), contact sheet `views_<model>.png`, `sheet_<set>.png` with one
view of each model, `report.json` with measurements. Analysis: triangles and vertices, dimensions in cells, material
share, degenerate triangles, **edges used once** (holes in the surface), edges used >2 times,
**triangles with inverted winding** relative to normals, whether UVs are spread, and — with `--cars`/`--atlases` —
**silhouette IoU in top-down projection against the sprite**.

```sh
python3 tools/models/modelsheet.py --models "GTA2 DATA/addons/models" --out dumped/model-views/rnc2 \
    --cars dumped/cars.json --atlases "GTA2 DATA/addons/atlases"
```

Results of the first pass (6 cars, both sets): RNC2 `car_000` — 2500 tri, plan IoU 0,874; generated —
1668 tri, plan IoU 0,924. **Two defects found immediately by the tool:**
- `ped_000`: **1076 of 1184 triangles with inverted winding** relative to normals (the renderer does not enable backface
  culling, so it was not visible — but it spoils the shadow and every future pass with culling). To check
  in `tools/models/peds.py`.
- generated cars: 234 of 1668 triangles with inverted winding (loft bug) → `write_glb` in `cars.py`
  now flips the triangle when the dot product of the geometric normal and the average normal is negative;
  after the pass **0 inverted**. By the way: the wheels were hidden in the solid (car 0 width 0,50 — wheels at the very
  edge), so the body is 7 % narrower than the silhouette and the tyres stick out — visible from the side, still within the sprite outline
  (IoU 0,924 → 0,921).

**2. “Holes" view: cells that block but are not drawn.** The bake now computes which cells any captured triangle covers
(`MarkGeometryCells`), and builds from it a bitmap grid of “solid but without geometry".
The count goes to the log (`[render3d] solid cells with no geometry at all: 738`), to telemetry and to CSV
(`REG2_3D_DUMPHOLES=holes.csv`, format `level,x,y`). `REG2_3D_DEBUGVIEW=holes` draws these cells as
**semi-transparent magenta boxes** in the camera pass (a separate GL program, blend, no depth writes).
`untextured` draws batch frames without texture. To view a specific cell: `REG2_3D_CAMAT=x,y,level`.

Distribution of the 738 holes: level 1 — 417, 2 — 104, 3 — 141, 4 — 45, 5 — 17, 0 — 14. So the holes are mainly on
the walkable level, not “everywhere": this matches the report that walls/floors without texture have collision.
Methodological note: the first version counted “a block emitted nothing" and gave **20 687** hits, because walls
are drawn by the neighbour that owns the wall — coverage by geometry (and not a per-block difference) is the correct measure.

**3. Debug panel and telemetry (for the agent, not for the player).**
- `REG2_3D_DEBUGMENU=1` — a panel on the frame (HUD font, 640×480 layout): batches drawn/dropped, pass cost
  and shadow cost, tiles (uploaded/not found/one-colour), **number of holes**, model instances, camera, ms/fps, `view` flag, switches. Short lines so they do not wrap.
- `REG2_3D_TELEMETRY=<file>` — one JSONL line per frame (or per `REG2_3D_TELEMETRY_EVERY=n`): frame, ms, fps, camera,
  yaw/pitch, the whole `world` block (batches, drawn, dropped, shadow, triangles, tiles, holes, times), `models`,
  `flags`. This is the input for offline analysis — after a pass you know **what** changed and **when**.
- `REG2_3D_DUMPHOLES=<csv>` — list of holes once per bake; `REG2_3D_CAMAT=x,y,z` — camera at a cell.

Implementation: `Source/3D/debug3d.cpp` (`BeginFrame`/`DrawOverlay`/`Json`/`WriteTelemetry`/`WriteHoleCells`),
counter in `world3d.cpp` (`GetStats()`), panel drawn at the end of `Hud::DrawGui` (above the HUD).

**Verification:** release 140 and 420 frames → `EXIT=0`; ASAN 140 frames with panel, holes view and telemetry →
`EXIT=0`, no `heap-use-after-free` (4 known reports in the game code remain); telemetry saved, CSV 738 entries.

## Turn 45: sprite analysis and a model for every car (2026-12-14)

**1. `tools/cars/spritescan.py` — sprite broken down into parts.** Input: car sprite (palette 2, remap 0). Steps:
1. **orientation** — longer side to vertical, so row 0 is the front of the car (one convention for the whole codebase),
2. **k-means (5 clusters) on pixel colours** → roles **relative** to the sprite's brightness median: much darker =
   dark parts (tyres, window glass, dividing lines), much brighter = chrome/lamps, the rest = paint. Thanks to this, black
   and yellow cars go through the same logic,
3. **wheels**: dark components touching the left/right edge, offset from the axis — with rectangle and radius,
4. **window glass**: cabin from **`car_info` offsets** (`front_window`/`rear_window`), because from above the window glass and bonnet have
   similar shading — trying to determine the cabin from pixels alone put it in the wrong place on half the cars
   (tested: share of dark pixels by rows, darkest blob, “bluish" blob). Within the cabin:
   **roof** = rows brighter than the cabin median, **window glass** = dark pixels; without `info` a row-wise fallback remains,
5. **lamps**: bright blobs in the extreme 14 % of the length, wider than tall, max two per end,
6. **relief**: `0.55 + 0.45·(distance from edge)^0,5` (the body is a solid, not a needle) + sprite brightness as detail
   (±0,12, faded at the edge), window glass lowered by 0,06, the whole thing smoothed (the mesh is raster),
7. **debug**: image `sprite | role | parts | relief` per sprite + `parts.json` with measurements.

```sh
python3 tools/cars/spritescan.py --atlases "GTA2 DATA/addons/atlases" --cars dumped/cars.json --out dumped/parts
```

**2. A model from every sprite.** `cars.py` now builds the solid from the **sprite height field**: the top surface
is a 2 px grid (approximated to the mask), **the side is one continuous wall along the contour** (outline + Chaikin; a per-cell wall
left a comb of gaps), window glass per game table offsets + relief threshold, wheels and lamps from the analysis (with fallback to the
table), body 7 % narrower than the silhouette so the tyres are visible. Result: 79 cars = **every `car_info` entry has a
model**; `index.json` got the missing 80–82 (cars 9/15/20/43 have no sprite, hence no model — and they are not in the index).

`--check` measurement: **IoU 0,795–0,98, mean 0,893**, 2,6–8,7 thousand triangles per car. In game: 83 models,
501 468 triangles, 240 frames `EXIT=0`.

**3. What was dropped and why (so as not to come back blindly).** The attempt “flat body + raised cabin" (structural model:
threshold 0,55 and cabin 1,0 with window ramps) gave for `car_000` a **flat platform with a wedge at the front** —
the cabin position from the table falls differently than in the graphics on half the cars (van, tow truck, limousine). The “dome + detail from the graphics" version stayed, because it does not guess a place one perspective does not show.

**4. Limitation that remains.** The sprite is top-down only: there is no information about height, body side or
interior. So the model **faithfully reflects the plan and relief from above**, not the side appearance. Further quality improvement means
more iterations on `spritescan.py` (e.g. detecting the “cabin" by roof brightness per car, masks for turret/bed types),
not changes in the generator.

## Turn 46: simplifying model construction + wheels (2026-12-14)

**Problem.** The models from turn 45 were “mangled": the per-pixel height field turned every dither and every glint
into geometry (top surface in humps, edge in a zigzag), and the cost was 2,6–8,7 thousand triangles per car (501 thousand
in the whole set). The wheels were hidden in the solid or read as white discs.

**What was done — construction instead of relief:**
- **body = loft through 15 stations** along the length; station width from the silhouette (smoothed, 3-tap), “tube" height
  `belt = 0,56·H` with a gentle lowering at the ends, rounded section with a narrowed roof; body 10 % narrower
  than the silhouette (tyres are the widest part of the sprite), and at the axles an extra 6 % (wheel arch),
- **cabin = separate solid (greenhouse)** from `front_window` to `rear_window` from the `car_info` table: window glass on walls
  and slopes, **painted roof** — the roof decision by **height**, not by normal (the rounded roof shoulder
  has a tilted normal and the whole roof came out as window glass, giving a black “cap"),
- **wheels rebuilt**: tyre as a closed ring (10 sides: tread + two walls) + hub 0,42·r only on
  the outer wall, seated at `front_wheel`/`rear_wheel` from the table, radius from the detected tyres in the sprite (fallback
  0,105·length), outside the body — visible from the side and from the front,
- **lamps** from the analysis blobs (fallback: two per end), **floor** of the right width (the previous version had
  `width·1,7` and stuck out at the sides as a black sheet).

**Effect (measured):** 888–900 triangles per car (**75 132** in the whole set, was 501 468), IoU plan
**min 0,866 / mean 0,935** (was 0,795 / 0,893), no NaN in vertices, `index.json` unchanged apart from 79 cars.
In game: 83 models, 75 132 triangles, 240 frames `EXIT=0`. Previews: `dumped/model-views/regen/views_car_000.png`,
in game `dumped/game-cars-simple.png`.

**What is deliberately absent:** per-pixel relief (it came back only as 0,12 amplitude in the details, but the generator no longer
uses it for the solid), animated wheels and doors (the loader ignores `nodes[].mesh` — item 2 of the plan). Sprite analysis
(`spritescan.py`) still provides masks, wheels and lamps; that is what to work on if the solid is to be richer.

## Turn 47: lighting (ambient + headlights) and tile mipmaps (2026-12-14)

**Measurement before the change** (HOUR=12, sheltered courtyard, mean “V" of the 3D frame): **0,329** with shadows vs **0,382**
without shadows — i.e. the shadow pass took 14 % of the brightness, and walls in shadow dropped to ~1/3 of the lit brightness.
Night (HOUR=22): **0,108** — practically black, because the renderer has no bounced light or any lights other than
sun/moon. In addition, tiles were sampled `NEAREST` without mipmaps, so at a distance they “shimmered" (this reads as
a texture that fails to resolve); in the log the tiles are complete: `907 uploaded, 0 unresolved, 3 flat`.

**What was changed:**
1. **Ambient** (`SunForHour`, `frame3d.cpp`): upper/“ceiling" and lower (ground bounce) light roughly doubled in daytime,
   and night has its own floor (moon + sky) instead of zero. Measured effect:
   day with shadows **0,383** (was 0,329), without shadows 0,435 (was 0,382); night **0,149** (was 0,108).
2. **Dynamic lights**: the shared shader (`shader_common.cpp`) got **6 point lights** per frame
   (`uDynPos/uDynColour/uDynRange`, quadratic falloff + back-light 0,30), `PortPass3D::SetDynamicLights()` picks
   those with the greatest impact (range/distance). The source is the **headlights of cars visible in the frame**
   (`PortModels3DDraw::CarAt`): two per car, at height 0,36, 0,62 cell ahead of the bonnet, 0,17 to the side; the driven car
   has stronger (2,1) and longer-reaching (15) lights than the others (1,2 / 11). Strength increases as the sun fades — at noon there is
   no artificial light, at night the cars light the street.
3. **Tile mipmaps** (`world3d.cpp`): `glGenerateMipmap` + `MIN_FILTER = LINEAR_MIPMAP_LINEAR`, magnification
   still `NEAREST` (pixel art up close without blur). End of distant tile shimmering.

**Verification:** 140 and 420 frames → `EXIT=0`, no shader errors; screenshots: `dumped/new-h12.png` (day),
`dumped/night-lights-crop.png` (night, car lit by headlights). The lights cost nothing beyond the shader — a 6-iteration
loop per pixel, draw calls unchanged.

**To do next:** street lamps as light sources (they are sprites, need to be collected by tiles),
headlights for AI traffic in more than 6 (today the 6 most important are picked), light from fires/explosions.

## Turn 48: “walls have collision, no textures" — three separate causes found (2026-12-15)

The question was: since everything draws in top-down view, the problem is in culling/drawing, not in the data.
Measured and separated — these were **three different bugs**, each with its own symptom, all in the same place on screen
(brownish-grey patch = sky seen through a hole, not a “wall without texture").

**Tools without which this cannot be established** (all in `README-3D.md`): `REG2_3D_PICK=u,v` (ray from the camera
and the answer “which triangle, which tile, which batch, whether this triangle is in that batch"), `REG2_3D_PIXELDBG=u,v`
(pixel colour after sky / world / models — tells which pass was at fault), `REG2_3D_MAPDBG`, `REG2_3D_HOLEREPORT`,
`REG2_3D_DUMPTEX` (tiles + alpha channel).

### 1. Batching was shifting triangles at the area boundary (main cause)

`world3d.cpp` split vertices into 32×32 cell areas **vertex by vertex**. A triangle whose corners
fell on two sides of the boundary left one corner in each area — and from that point **every subsequent triple of vertices in both areas was shifted by one corner**
and drew triangles nobody built: holes in the road where surface was missing, and stretched tiles next to them. Proof: `PICK` pointed to a triangle that
`world3d` could not find in any batch (“owner batch" not printed), although it was nearby 54 vertices.
Fix: we split **by whole triangles**, by their centroid cell (`for (v = 0; v + 2 < size; v += 3)`).
Effect: of 103 hole cells in one view (street + roadside) **not a single one** remained; the black patches still visible
are cells where **the map has no block** (`MAPDBG`: “no block") — the original also draws a black
void there, and ours is now dark (point 3).

### 2. The game renderer skipped walls and lids its own camera does not see

The bake passes blocks through `MapRenderer::RenderBlockAt`, and in each drawing function it has the condition
`if (gTileVerts[0].x > gTileVerts[1].x) return;` — that is **isometric projection backface culling**. In 3D the camera goes
around, so those walls simply do not exist. Now the bake **also rebuilds the missing surfaces from block data**:
- wall (`word & 0x400`, tile ≠ 0, not `flat`) on a cell edge when the neighbour on the same level is not solid,
- lid (`lid & 0x3FF != 0`) when `CoveredLid()` says there is **no** vertex of that cell at height `level+1` in the captured triangles.
Log: `faces rebuilt from the block data: 36466 on 17356 blocks`; the world grew from **258 833** to **295 299**
triangles, batches are **9295** (was 9097). Also fixed a misleading log: `world: N triangles, N batches from N tiles`
— previously the number of tiles was printed there, not batches, and that is where “907 batches" came from.

### 3. The substitute floor was painting cells that are **invisible** in the data

`HOLEREPORT` showed that **all 738** “solid without geometry" cells have `lid` with tile index **0** — these are
invisible collision volumes (ceilings, invisible walls), which the original does not draw either. Our substitute floor
painted them flat in sky colour (*light-grey sheet* = exactly what reads as a “wall without texture").
Now the substitute floor is created only for cells whose `lid` has a **real** tile (`SetFloorBits`); today that is
**0 cells**, so there is no sheet at all.

In addition, the sky **below the horizon** now darkens to ~7 % (was 30 % and only at a steep angle): looking almost
horizontally through a hole in the terrain shows darkness, as in the original, not a bright horizon pretending to be a wall.

**Verification:** 140 and 420 frames → `EXIT=0`; ASAN (140 frames) → `EXIT=0`, only 4 known, harmless
overflows in the game code (`KeyboardLayout`, `RollingDigitCounter`, HUD `RenderVerts`). Screenshots: `afterfix4.png`
(road complete), `sweep2.png` (three directions), `fixed2_small.png` (courtyard: walls all present, black hole
where the map has no block). Log: `world: 295299 triangles, 9295 batches from 984 tiles (0 skipped)`.

**Note on measurement:** `PICK` works only when `REG2_3D_PICK` is set **from startup** — it then keeps a copy of the
batch vertices (26 MB), because `sCaptured` is freed after building the mesh.

## Turn 49: double-layered ramps, missing walls, light range, steering, decals, corpses (2026-12-15)

**1. Slopes/ramps had two layers.** The lid fix from turn 48 added a horizontal quad at height
`level+1` to **every** block “missing a lid" — but a block with its own shape (gradient, diagonal, part)
draws its top as a slope, so it got a second, flat layer on top. Measurement: **10 482** lids, all on
sloped blocks (`lidded blocks: 72415 flat, 13242 sloped`). Now a lid only for a flat block
(`GET_SLOPE_BITS == 0` or `0xFC`) — in the log `0 flat without their top`, lids rebuilt **0**.

**2. Missing walls.** The condition was “the block drew nothing" (`after == before`), so a block that rendered its lid
and lost one wall was left with a hole. Now **coverage is computed per wall**
(`PortWorld3D::CoveredBox(before, after, …)` — whether any triangle has its centre in the box of that wall). Sloped blocks still
not fixed when they drew something (a slope + flat wall is the same double layer); fixed only when they rendered
nothing. Log: `faces rebuilt … 37176 wall triangles on 16547 blocks; 3592 wall triangles on sloped blocks` (not built).

**3. Light range.** The shadow box had **30** cells in each direction — half the street in shadow, half in sun. Now
`kShadowExtent = 60`, depth ±70, map **4096** (≈34 texels per cell, as before at 2048/30). Sun pass:
`2390` batches drawn (was 971).

**4. Steering in TPP.** The keys are correct (`drive keys` in the log), so the inversion came from the **camera**: without
following the car, the camera stays at the angle left by the mouse, and after the first turn the car drives “the other way across the screen".
The previous workarounds (`REG2_3D_CHASE=1`, `REG2_3D_STEER_INVERT=1`) were **opt-in**, so the player did not have them. Now: the camera
**follows the car's heading** (angle from the car sprite, the same as the model), enabled **by default**
(`port_follow_camera_follow`, default 1 — key renamed so old saved `0` does not disable it);
`REG2_3D_NOCHASE=1` disables it. For measurement: `REG2_3D_STEERTEST=1` (+ `REG2_3D_STEERPROBE=1`) presses forward, then
forward+left and logs the sign of the sprite rotation; in the headless pass the player never gets into a car (inCar 0 for 900 frames), so
measurement requires a session with a car — the instrument itself is in the code.

**5. Blood and tyre marks on the floor.** Every sprite the game does not draw as a body/car went as a **billboard**
(`HideSprite` → `AddSprite`). Now sprites the game lays on the ground are recognised (`IsGroundDecal`: track
objects 116–121, 124–126, 144–147, 250 and the blood puddle `code_obj2` = `mDef112BaseSpriteIdx + 191`) and drawn as a
**flat quad in the world plane** (`models3d_draw.cpp`: new `uFlat` uniform in the sprite shader, rotation in X/Y axes and
lift by 0,02). Preview without running anyone over: `REG2_3D_TESTDECAL=1`.

**6. Corpses.** `PedIsDown()` (state `dead_9`/`immobilized_8`, or `ped2_dead_15`, `lying_on_floor_22`,
`knocked_down_25`, `knocked_fatal_26`, `falling_19`) — a body with a model gets a new pose: `AddPedLying` (`uProne` uniform
in the model shader: rotation by 90° around its own side axis + lift by 0,13 so it lies on the ground, not in
it). When there is no model, the corpse sprite goes flat on the ground like decals. Preview: `REG2_3D_TESTMODEL=80
REG2_3D_TESTPRONE=1`.

**Verification:** 140 and 420 frames → `EXIT=0`; ASAN 140 frames → `EXIT=0` (4 known, harmless reports in the game code).
Screenshots: `prone_cmp.png` (model lying), `verify.png` (ped standing, walls complete). World: **296 009** triangles,
8933 batches, 0 skipped tiles.

## Turn 50: steering (really), model shadow, ped head (2026-12-15)

**1. Steering in TPP — fixed where the key turns into steering.**
The previous suspect (camera not following the car) was only part of it: `REG2_3D_STEER_INVERT=1` called
`port_SwapControlKeys(2,3)`, i.e. **swapped keys in the game's registry**. That works only for arrows — because arrows
reach the game as raw DIK codes and the game maps them through the registry. The keys the player really uses (W/A/S/D),
the game gets as an **injected DIK code** (`port_PushKey(KeyFor(control))`), and after the registry swap `KeyFor(2)` = DIK_RIGHT
is mapped back to control 2 — so the swap did nothing. That is why the player “asked 3 times".
Now the swap is on the **control**: `Press(control)` in `pad.cpp` swaps 2↔3 (`SteerControl`), and the raw
keyboard path swaps the code (`port_SteerDik`, in `dinput.cpp`). Enabled when the 3D view is on
(`port_SetSteerInvert(sTppOn)` in `PollToggle`), and **only in a vehicle** (`port_InVehicle()`) and only in gameplay
(menu and chat have their own arrows — `port_MenuUsesMouse()`/`port_ChatTyping()`). `REG2_3D_STEER_INVERT=0` disables it.

**2. Shadow from models.** Models were in the sun pass, but the shadow was invisible: the **bias** in `Shadow()` was up to 0.007
in shadow map depth units, and the map after scaling to 140 units is ~1 whole depth unit — it ate the shadow
of everything lower than a wall. Checked with `REG2_3D_SHADOWVIEW=1` (new preview: the shadow term alone, white = light,
black = shadow — on it the pedestrian *had* a shadow, only in the final image the difference was 4/255). Fixes:
bias `0.0006 + 0.0020*(1-ndl)` (was `0.0016 + 0.0035*(1-ndl)` up to 0.007), and shadow also takes part of the ambient
(`ambient *= mix(0.52, 1.0, shadow)`, previously ambient stayed whole, so ~60 % of light remained in shadow).
Measurement on a square with a pedestrian (HOUR=12): in shadow **53.2** vs next to it **65.4** (was 61.1 vs 65.4 with zero difference).
Full-frame brightness 92.0 (was ~92.5 — unchanged).

**3. Ped head and appearance** (`tools/models/peds.py`, 1184 → **1620** triangles): skull from 5 rings, jaw, face plate,
**brows, eyes, nose, mouth** (`ped_hair` material = the darkest of the six sprite colours, so the face
reads from a distance), ears, **hair only on top and at the back** (the old “visor" wrapped the whole head and looked like a cap
pulled over the face), belt at the waist and rounded shoulders on the torso (in the original rig the shoulder bones are at
head height and only the animation lowers them, so the ball on the bone rode up). The face is on the model's **-Z**; the renderer does
`(x, -z, y)`, so -Z → +Y, i.e. the movement/crosshair direction — the player model looks where it aims (checked
`REG2_3D_TESTMODEL=80 REG2_3D_TESTANGLE=3.1416`: face visible; in game hair visible from behind).

**Verification:** 140 and 420 frames → `EXIT=0`; ASAN 140 frames → `EXIT=0` (4 known reports in the game code).
Screenshots: `pedcmp3.png` (face from the front, player from behind), `shopen3.png`/`shview_s.png` (pedestrian shadow),
`acne_s.png` (no shadow acne on walls).

## Turn 51: mouse camera in a car, patchwork from neighbouring tiles, longer light range (2026-12-15)

**1. In-vehicle camera like GTA San Andreas.** Until now the mouse fought with camera following (it added to `sYaw`,
chase pulled it back). Now it is an **orbit**: `sOrbit` is the angle from the car's heading, the mouse changes it (±2,8 rad, almost
all the way around), and `sYaw` approaches `heading + sOrbit`. The orbit **returns to zero when the car drives** (rate from speed: ~0,4 %
per frame when stationary, ~3,4 % at full speed), so the camera sets itself behind the car like in SA. Outside the car
`PollMouse` works as before (free rotation), and the orbit is zeroed. `REG2_3D_NOCHASE=1` disables following.

**2. Gaps in textures — patching from neighbours on the render side.** Measurement: **22 413** walls and **764** lids
have **tile index 0** in the map data — these are surfaces the original never drew (invisible walls
and ceilings “for collision only"), invisible in top-down projection, but in 3D a wall-shaped hole. Now the bake borrows
a tile from a neighbour (radius 1–4, same wall side / same height) and builds the surface: **7 069 walls**
and **31 lids**. Lids borrow only when they stand on a solid block (floor in a solid), not hanging in the air
— otherwise the “roof" over the courtyard from turns 42/48 would come back. World: 296 009 → **310 209** triangles, 9076 batches.

**3. Light range and “global" fill.** Shadow box **60 → 96** cells (depth ±90, map still 4096;
~21 texels per cell), sun pass 2390 → **4460** batches. `Shade()` got **fill from the anti-sun side**
(`0.16 * max(dot(n, -sunDir), 0)`, attenuated in shadow) — a cheap substitute for light bounced off the street: a shaded wall
has colour instead of flat grey.

**Verification:** 140 and 420 frames → `EXIT=0`; ASAN 140 frames → `EXIT=0` (4 known reports in the game code).
Screenshots: `gi1_s.png` (courtyard after patching), `nb_cmp.png` (street + courtyard).

**To do next (separate turn):** car models — solid and **texture from sprites**. Today the car model has flat UVs
and is painted from three colours read from the sprite (`ReadCarLook`); to convey the vehicle's character, the
UVs of the top surfaces (roof/bonnet/boot) need to be based on the sprite and the car's sprite texture passed to the shader (like
`SpriteTexture` for pedestrians). That is a change in `cars.py` (UV), `models3d_draw.cpp` (uniform + sampling) and
`frame3d.cpp` (`AddCar` with sprite key).

## Turn 52 — cars: solid with details and texture from the sprite

**1. Car solid.** `cars.py` got the elements missing from the constructive model: **bumpers** (dark strip at both ends),
**plate and grilles** (light/dark rectangle on the nose and tail), **B-pillar** in the window glass material
(divides the glazing in the middle, as in sedan sprites) and **mirrors** at the A-pillar. Model: 888 → **984 triangles**
per car, IoU plan unchanged (min 0.866, mean 0.935) — the details fit within the sprite silhouette, they don't bulge the
solid. The mirrors after the first attempt were too big and too high (in the preview they stuck out like little wings) — reduced
to 0.020 × 0.012 × 0.010 and lowered to 18 % of the cabin height.

**2. Texture from the sprite — the heart of this turn.** The car was painted from three colours read from the sprite, so every
vehicle looked “generic". Now the car model samples **its own sprite**: 
* `cars.py` — `Mesh.apply_plan_uv()`: each upward-facing wall (normal y > 0.7) gets UVs equal to
  the car plan (u across, v along, front = v 0), with a **1.5 px inset** from the art edge, because the outer ring of
  the sprite is its black outline and smeared across the roof looked like dirt. Other walls get UV **−1** =
  “this wall is not from the sprite plan".
* `models3d_draw.cpp` — new uniform `uPlanTex` and a rule in the FS: a wall with `vUv.x < 0` takes the material colour, a wall
  from the plan samples the sprite; a transparent pixel on the plan (art corner) also returns to the material colour instead of making a hole
  (`discard` was left only for billboards). The instance has a new field `mPlanKey` and an overloaded
  `AddCar(..., const void* pTexture)` — `mSpriteKey` still means “this is a billboard", so the chase camera
  (`CarCount`/`CarAt`) works as before.
* `frame3d.cpp` — `AddCar` gets the vehicle's `pSpriteTexture` (the same one `ReadCarLook` reads colours from).

Effect: roof, bonnet and boot show **the art of their own sprite** — window glass, stripes, shading, panel outlines — while sides,
wheels and bumpers keep the material colours. Switch: `REG2_3D_NOPLANTEX=1`.
**3. New agent switch: `REG2_3D_TESTSKIN=<sprite index>`.** `REG2_3D_TESTMODEL=<car>` kept the car in front of the
camera without a texture; now `TESTSKIN` fetches the sprite from the game cache (`GetSpriteTexture(car_2, n, sprites_2, 0)`) and feeds
it to the model — you can evaluate the model **together with its own art** without searching for the car in the city.

**Verification:** Release + ASAN build, 140/420 frames → `EXIT=0`, ASAN 60 frames → `EXIT=0` (the same 4 known reports
in game code). Screenshots: `/tmp/shot_skin2.png` (car 030 with its own texture), 12-view preview: `modelsheet.py`.
79 cars rewritten into `GTA2 DATA/addons/models`.

## Turn 53 — light from headlights instead of a "bulb over the player", patching the last holes

**1. The culprit behind the flat, brightened image: not ambient, but the headlights.** In `frame3d.cpp` the dynamic
lights were built as "first car on the list = the driven one" — and when the player walked on foot, that first
parked car it found got **strength 2.10 and range 30 cells**, i.e. a headlight floodlight that washed the whole street
white at any time of day. `dim` (switching lights on with sunset) dropped to 0 only at full sunshine, so at 18:17
it still shone at 77 %. Fixes:
* the driven car is now **the car closest to the player, and only when `port_InVehicle()`** (on foot there is no
  "driven" car at all),
* strength `1.00` (driven) / `0.45` (foreign), range `18` / `12` — instead of 2.10/30 and 1.20/22,
* `dim = ((0.30 - luma)/0.22)^2`: the headlights come on only when the sun really is setting.
* **New: brake lights.** With the brake pressed (indicator 1) or the handbrake (6), two red lights come on at the
  rear of the driven car (`0.85,0.055,0.03`, range 5.5).

**2. The setting sun was below the horizon.** `elevation` computed from `toSun.mZ` dropped below zero around 18:00,
so `dot(n, toSun) = 0` on every surface and **the directional term together with the shadow simply switched off** —
only ambient was left, which is exactly the "flat light from nowhere" you mention. Now the sun keeps a **grazing
angle of 0.10** (preserving the azimuth: sunset from the west, sunrise from the east), and the lower intensity bound
rose `0.16 → 0.50`. Effect visible on `dusk_fix2.png`: the left wall of the courtyard is golden from the setting
sun, the right one is in shadow — the image has a direction.

**3. The last black rectangles.** A wall for which neither its own block nor any neighbour within radius 4 provided
a tile was simply **skipped** — and in its place the camera saw the emptiness of the level (a black rectangle in the
middle of the street). Now the bake computes the **most frequent wall and lid tile in the whole map** (wall 109 —
3038 cells, lid 757 — 3681) and uses it as a last resort. Nothing is invented and nothing goes back into the map
data. Measured: **2650 walls** got this tile (previously: a hole). World 310 209 → **315 509 triangles**.

**Brightness measurement** (centre of frame, no HUD): noon **(78.0, 70.1, 57.9)** — the top-down reference render is
**(76.7, 74.5, 66.8)**, so still close; sunset 18:17 **(35.2, 33.3, 29.2)** — darker, because the sun is grazing.

**Verification:** Release + ASAN, 140/90 frames → `EXIT=0` (the same 4 known reports in game code).

## Turn 54 — street lamps from the map light table and smooth lighting

**Where the street lamps stand is known from.** They are not in the atlases (I examined `map_obj`/`object` — they are
mostly font glyphs), and among the objects drawn by the game across 10 map points there was not a single tall, narrow
sprite. But the map has its **own light table**: `gMap_0x370->mpLightData`, `mNumLights = 1646`, entries
`gmp_map_light {argb, x, y, z, radius, intensity, shape, onTime, offTime}` — exactly what the original passes to
`Light::Init_469010` (`Map_0x370::UpdateLights`). Unit: `Fix16::ctor(s16)` shifts by 7, so **1 cell = 128**
(`x 29696 → 232.0`). The colour is `0x00RRGGBB` (`MAKE_RGB`). This is the source of truth for street lamps.

**Filter: which lamp is a post.** Measured height histogram (z − ground, `FindGroundZForCoord`) for 1646 entries:
`0.75:242, 1.5:327, 2.75:62, 3.75:8, 4.75:10`. Posts stand at **exactly 1.5 cells** above the ground (327 of them) —
lower ones are edge highlights, taller ones are roof signs. Filter: `post ∈ [1.4, 5.0]`, `z ∈ [1.5, 7]`,
`radius ∈ [1.2, 14]` → **416 street lamps** in the whole city.

**Models.** `tools/lamps.py` generates `lamp_0.glb` (post 3.15 cells: base, tapered shaft, housing, glass) and
`lamp_1.glb` (with an arm over the road, 60 triangles). New model kind: name `lamp_*` → `mKind = 3`,
`PortModels3D::FindLamp(variant)`. The post is **stretched to the height of the light** (`scale = postHeight / modelHeight`)
and placed on the ground — thanks to this the head always matches the light position from the table and neither
hangs nor buries itself in a roof. Posts stand **day and night**; only the light is night-time.

**Light from the street lamp.** Colour, range and position from the map table, strength `dim * 1.15`, range ×1.7
(authored 3–4 cells is not enough to reach the edge of the pavement), clamped to 6–15. Dynamic light budget raised
**6 → 16** (shader `kMaxDynLights`, `pass3d.cpp`), selection by `reach / distance`.

**Smoothness — an end to the jumps.** Two things jumped: (1) lights switched on the moment an object appeared,
(2) the "best 6" list changed between frames. Now `SmoothLights()` keeps a **buffer of 32 lights across frames**:
a new light fades in from 0 (`dt*6`), a disappearing one fades out (`dt*4`) and is removed only after that, and a
retained one is matched by position (±1.5 cells). There is no "on/off" switching between frames — light builds up
and fades away. `dim`, in turn, is a continuous function of the sun colour (`(0.42 − luma)/0.26`)².

**Night brightened.** Night ambient was so low that the street existed only where a street lamp stood:
`upSky` 0.075→0.175, `downGround` 0.03→0.08. The city reads by moonlight, and the street lamps add their own pools of light.

**Duplicates in the table.** In a normal (windowed) run `mNumLights` is sometimes 3292 instead of 1646 — the level is
loaded twice and the old array remains. Reading the table now filters out street lamps within 0.3 cells of an
already accepted one, so that two posts do not stand in one place and waste two slots of the light budget.

**Verification:** Release+ASAN build, 80 frames at 22:00 → `EXIT=0`, ASAN 45 frames → `EXIT=0` (the same 4 known
reports in game code). Screenshots: `/tmp/lamps_night5.png` (courtyard in the light of the map's red street lamps),
`/tmp/lamps_noon4.png` (daytime, posts standing). New switches: `REG2_3D_MAPLIGHTS=1` (map light table),
`REG2_3D_OBJDBG=1` (which object sprites the game draws), `REG2_3D_LAMPDBG=1` (what is lit and where the posts stand).

## Turn 55 — cause of the crash (light buffer overflow), street lamps only by the road, gait from distance

**1. Crash/hang: `sLights` overflow in `SmoothLights`.** Diagnosed and **confirmed with ASAN on the code before the
fix**: `SmoothLights(pOut, &count, dt)` wrote to the caller's buffer as many lights as had accumulated in the
smoothing buffer (up to 32), while `sLights` in `PresentTpp` has **16** slots (448 B). ASAN:
`global-buffer-overflow ... 0 bytes after global variable 'sLights' ... in SmoothLights frame3d.cpp:514` — 10
reports in one run (waypoints at 22:00, when street lamps come on and fade out). That is why the game lived for a
moment and then crashed, and crashed immediately when getting into a car (an extra 2–4 lights). Fix:
`SmoothLights(..., int capacity)` and writing only when `out < capacity`; call with 16. After the fix: **0 SmoothLights
reports**, the same 4 known reports in game code remain.

**2. Street lamps only by the road.** `IsRoadTile()` in the game checks only `tile_spec::road_junction_special`
(junction corner), so it gave 1 post per city. A road in GMP is a cell with **traffic arrows** (`mArrows != 0`) — that
is how `CarAI` recognises it. Filter: the lamp cell or one of its 4 neighbours has `mArrows != 0` (or `IsRoadTile`) →
**198 posts** (was 416, including courtyard and roof lamps). Measurement: the ground-level distribution of all
candidates is `0:6 1:321 2:66 3:9 4:11` — i.e. "street" in this map is level 1, and the respawn courtyard too.

**3. "Wedged into the ground" — the post foot.** The ground was computed with `FindGroundZForCoord`, which under a
lamp on a raised pavement returns the level one lower — the post had its foot in the slab and only the head stuck out.
Now the foot stands on **top of the block the lamp is on** (`level + 1.0`, `level = round(groundZ) - 1`). In addition,
the model was built with **z as height**, while glTF and the renderer have **y as up** (glTF→world mapping:
`(x,−z,y)`) — the street lamps lay flat on the road; the generator swaps the axes on output. The model was redesigned:
from a needle (0.05 cell diameter, after scaling to 1.5 height) to a post of 0.15 diameter, a head 0.36×0.50 and a
base 0.34 — `lamp_0` 52 tri., `lamp_1` 64 tri., 1.57/1.65 cells, scale `postHeight / modelHeight`.

**4. Gait: fast and enabled for standers.** `AddPed` computed the cycle from the clock (`sClock * 6.5`) for **every**
pedestrian, so a standing NPC windmilled its legs ~1 cycle/s. Now `Instance` has `mWalkPhase`/`mWalkSwing`, and
`frame3d` measures the **sprite displacement** (`PedGait`, keyed by sprite pointer, with `sWalkDt` from
`SDL_GetTicks`): `phase += distance * 7.5`, amplitude `swing` from speed (0 below 0.25 cells/s, 1 above 1.6),
smoothed. A teleport (jump > 1.5 cells) adds no phase. Measurement: in a sample of 200 draws **80 walking, 120
standing** — standing ones have `swing 0.00` (legs in place), walking ones have `phase` growing with distance.

**Verification:** Release + ASAN. ASAN stress (10 waypoints, 22:00) → `EXIT=0`, **0** reports in our code.
Screenshots: `/tmp/street_night3.png` (row of street lamps by the road, heads glowing), `/tmp/street_crop.png` (from
before the axis fix — a street lamp lying flat). New switches: `REG2_3D_GAITDBG=1`, `REG2_3D_ENTERTEST=1`.

## Turn 56 — street lamps on the pavement (not on the traffic island) and a lower, closer TPP camera

**1. Why the street lamps stood in the middle of the road.** The light table says where the light **is** — and a
street lamp's light hangs over the road, so the entry sits in the middle of the lane (measurement: `MAPDBG` around
x=221, y=90 shows the road at x=218–220 and 222–224 with `arrows`, and x=221 is a **traffic island** with `arrows 00`
and grass). A post placed at that point landed on the island. Now the post looks for a **kerb**: within a radius of up
to 4 cells (the width of two roads — the kerbs are at x=217 and 225) it picks a cell that is not a road, is open
above and has a road on **one** side; a cell with a road on two opposite sides is an island and is rejected. The light
stays at the table position, the post stands at the kerb: `post 0: at 217.50 90.50 …, light at 221.50 90.50 z 3.50`.
Screenshot `/tmp/kerb2.png`.

**2. TPP camera lower and closer.** `kCameraDistance` **1.9 → 1.35**, `kDefaultPitch` **−0.18 → −0.06** (looks less
from above, more over the shoulder). Screenshot `/tmp/cam_low.png`: the character is larger in frame, the horizon in
the middle.

**Verification:** Release + ASAN (110 frames, waypoint on the street) → `EXIT=0`, only 4 known reports in game code.
`MAPDBG` got `arrows` in the printout. The game on the desktop (PID 67366) is still a build from before this turn — it
needs a restart to see the changes.

## Turn 57 — build clean-up

Removed build directories: `build-3d` (31 MB, 00:14), `build-3d-dbg` (148 MB), `build-3d-win` (216 MB),
`build-3d-linux-asan` (184 MB) — about 579 MB in total. **`build-3d-linux`** remains (24 MB, Release, `reg2` from 11:53).
`README-3D.md`: build commands point to `build-3d-linux`, the ASAN variant is described as **on demand** (commands to
recreate it, we do not keep it on disk), and a note about ASAN on Windows was added (MSVC/clang-cl x64 yes, this
cross-mingw32 no).

The builds from `HANDOFF-3D.md` (`build-3d-win`, `build-3d-dbg`) are on the **Windows machine** (`D:\Games\GTA 2\…`) — I did
not touch them, it is a different drive.

## Turn 58 — smooth day/night cycle, weaker headlights in front of the hood, reverse lights

**1. Where the jumps came from: a hard branch in `SunForHour`.** The function had `if (elevation < -0.08) { …moon…;
return; }` — the moment the sun went that low, the direction jumped to the moon, the colour from warm to blue, and
ambient along with it: one step at sunset and another at dawn. Add to that the artificial "grazing" (clamp 0.10),
which was also discontinuous. Now **the whole day is one curve**: day weight `day = smoothstep(-0.24…0.26, height)`,
`night = 1 − day`, dusk bell `dusk = 4·day·(1−day)`, and colour / ambient / sky are a **blend of three presets**
(day, dusk, night) with these weights. The light direction is a blend of the sun direction (kept at 0.10 so it does not
go below the horizon) and the moon direction with the same weight — nothing can break anywhere. The weight is returned
from the function as `sSunDayWeight` and **it** turns on street lamps and headlights (not the colour brightness, which
at dusk is warm and high — which is why headlights switched on too late).
Add to that a second filter: `sSun` is **smoothed between frames** (`k = 0.22`, ~⅓ s) — the game clock gives ticks at
its own pace, and the sun approaches them instead of jumping; same for `sSunDayWeightEased`.
Measurement (`REG2_3D_SUNDBG=1`, 48 samples every half hour): the graph is smooth, without a threshold; the largest
colour change per sample, 0.48, falls in the dusk band and is continuous (2 h for the whole transition, as much as
`Daylight()` in top-down). Screenshots `/tmp/day_17.6.png` (dusk) and `/tmp/day_6.2.png` (dawn) — symmetric, warm,
without a jump.

**2. Headlights.** Strength **reduced**: driven 1.00 → **0.55**, foreign 0.45 → **0.26**; range 18/12 → **16/11**.
Sources shifted **in front of the hood**: `head` 0.62 → **0.86** cells ahead of the centre, sides ±0.17 → **±0.24**,
height 0.36 → 0.34.

**3. Reverse lights.** An angle is not enough to recognise reversing, so for the driven car I compute the **speed
along the nose** from the position difference between frames (`sWalkDt`); below −0.25 cells/s a pair of **white
reverse lights** at the rear switches on (0.78,0.78,0.72 × (0.30+0.70·dim), range 4.5), and the **red brake** lights
go out then so they do not overlap.

**Verification:** Release, stress 400 frames over 10 waypoints at 22:00 → `EXIT=0`, 2467 instances, 198 street lamps.
New switch: `REG2_3D_SUNDBG=1` (the whole day every half hour, to check by arithmetic). No ASAN build was created — it
was removed in turn 57, commands in README.

## Turn 59 — slimmer arms, shoulders in line with the torso, new skeleton and gait

**1. Skeleton: 16 → 22 bones.** The old rig had `Root, Pelvis, Torso, Head, UpperArm/ForeArm/Hand .L/.R,
Thigh/Calf/Foot .L/.R` — 16, exactly the shader limit. New:
`Root → Pelvis → **Spine** → **Chest** → **Neck** → Head`, `Chest → **Shoulder**.L/.R → UpperArm → ForeArm → Hand`,
`Pelvis → Thigh → Calf → Foot → **Toe**.L/.R`. Renderer: `uBones[16]` → **`uBones[24]`**, `bones[24*16]`,
`global[24][16]`, limit in `BuildBones` 16 → 24.

**2. Shoulders: it was the joint position, not the sphere.** `UpperArm` sat at **head** height (y 0.339 with the top
of the torso at 0.308) — hence every arm geometry started above the shoulder and looked like a slab. Now
`Shoulder` is at the height of the torso top (Chest + 0.066), `UpperArm` just below it (+0.004), and the deltoid is a
small sphere **r 0.023 sunk into the torso** (centre x 0.052 with torso radius 0.052), instead of a sphere r 0.030 at
x 0.070. It now hangs correctly: elbow at belt level, hand at half-thigh height (previously the whole arm was raised).
Geometry: 1309 vertices, **1700 triangles**.

**3. Arms.** Radii: upper arm 0.030→**0.021**, elbow 0.023→**0.017**, forearm 0.020→**0.0155**, wrist
0.016→**0.012**, hand 0.017→**0.013**, thumb 0.010→**0.008**. The torso is split into two lofts (**Spine** lower,
**Chest** upper, shared ring at the belt) — the body twists at the belt instead of turning like a block; the collar and
neck are weighted to **Neck**, the shoe tip to **Toe**.

**4. Gait — new cycle.** `JointAnim` now computes everything from phase and amplitude (`amp` = 0 for a stander):
thigh `sin(legPhase)`, knee **only** bends (`max(0, sin(legPhase+1.35))`), foot **counter-rotates**
(`−(swing+knee)·0.85`) so the sole stays horizontal, toes roll at push-off, the arm swings **opposite** to the leg
of the same side, the elbow bends with the arm movement, **hips sway** (`Pelvis` roll + **downward offset**
0.0075·amp·(1−cos 2φ) — the body drops on each step), `Spine` counter-rotates, `Chest` rotates the shoulders,
`Neck/Head` stabilise the head. Each bone now has its own role; previously `Torso` was a single Z rotation, and
`Calf` computed phase from `swing`. A fix along the way: `Chest` composed two rotations by calling `MatRotationX/Z`
twice on the same buffer — the second cancelled the first; now `MatMultiply`.

**Verification:** Release; 140 frames (gait: 84 walking, 116 standing), 12-view preview
(`/tmp/pedviews2/views_ped_000.png`), two gait poses `/tmp/walk_compare.png` (phase 1.6 vs 4.7 — arms and shoulders
in different positions). New switch: `REG2_3D_TESTWALK=<phase>` with `REG2_3D_TESTMODEL=<ped index>` (peds are 81–83,
after the cars and lamps) — the model at a given gait phase in front of the camera.

## Turn 60 — cars: softer joins, details, less blurred texture

**1. Bumper with a "lip" and narrower than the body.** There was one rectangle wider than the bodywork (×1.02) — it
read like a shelf glued to the end. Now: a strip **0.98** of the body width (does not stick out past the corners) + a
**lower lip** (×1.86, 10 % height) under it — a step that reads like a bumper on the bodywork, not a plank on top.

**2. Belt line (belt trim).** In one place two lofts (hull and cabin) meet — the join showed a seam. Now a thin dark
strip (`TRIM`, 8 mm outside) runs along both sides of the cabin at belt height — it covers the seam and is what the eye
reads as the window frame.

**3. Wheel arches.** Above each wheel a dark "lip" (TRIM): `tyre_width*0.50 × radius*0.60 × radius*1.95`, at height
`1.70·radius`. The first version was a box over the whole wheel (`0.86·radius`, `2.30·radius`) and in side view
looked like a black disc stuck to the flank — narrowed to the upper half.

**4. Texture inset from the sprite proportional.** It was a fixed 1.5 px; now `clamp(3.5% min(w,h), 1, 3)` px — it
took too much from a small sprite and too little from a large one, and the outer ring of the art is its black outline.

**Measurement:** 79 cars, **1080 triangles** (was 984), plan IoU **unchanged: min 0.867, average 0.935** — the details
sit inside the sprite silhouette. 12-view preview `/tmp/carviews3/views_car_000.png`, in-game `/tmp/car_new.png` (car 030
with its own texture, visible wheel arch, bumper with lip and belt line).

## Turn 61 — TPP camera to the reference frame (character at half screen)

**Measured, not guessed.** Reference frame (GTA III): top of head at **49 %** of screen height, feet at **97 %**
(character occupies ~half). Computed from projection: camera `eye = focus − fwd·d`, vertical FOV 1.05 rad (tan 0.577).
The first attempt (d 0.70, pitch −0.10, aim 0.40) gave the head at 0.60 and feet at 0.96 — because **the character in
view is 0.315 cells, not 0.40**: `ReadPedLook` computes the scale from the sprite height (`cells / (0.422·0.70)`), so
0.422·0.95 ≈ 0.40 is the height of the *rig*, not of what is visible (0.389 in glTF × 0.95 ≈ 0.37, plus the renderer maps
an axis). Calibration on the observed frame gave h ≈ 0.315 and the **solution: d = 0.55, pitch = −0.06, aim = 0.31
(chest)**.

**A trap this exposed:** `Clearance()` had a hard floor of **0.7** — any `kCameraDistance` setting below 0.7 ended up
at 0.70 anyway, so the frame did not change. The floor dropped to **0.45**.

Changes in `frame3d.cpp`: `kCameraDistance` 1.35 → **0.55**, `kDefaultPitch` −0.06 → **−0.06** (unchanged),
`kFocusHeight` 0.40 → **0.31**, `Clearance` min 0.7 → **0.45**. The camera in the car has its own `focus.mZ = z + 0.5`
(unchanged).

**Measurement on the screenshot** `/tmp/cam_frame2.png`: top of head **≈ 0.49**, feet **≈ 0.96** — matching the
reference (0.49 / 0.97).

## Turn 62 — audit: contribution to the sources, 3D render, clean-up

### A. Contribution to files shared with upstream (`reG2/` vs `reG2-3D/`)

Computed md5 + `diff -w` on 1133 files that exist in both trees:

* **found and removed false noise**: 13 files in our tree had **CRLF** line endings (LF upstream) —
  `MapRenderer.cpp` showed 3800 changed lines, `sprite.cpp` 2914, `menu.cpp` 2133, `gl_renderer.cpp` 1866,
  `gbh_api.cpp` 1809, `twin_stick.cpp` 1061. After normalising to LF **the real change is 23 files, +354 / −25 lines**.
* Largest contributions: `port/compat/src/pad.cpp` +83/−4 (vehicle control swap, `sMouseMovedFrame`),
  `port/src/twin_stick.cpp` +64/−6, `renderer/gbh_api.cpp` +27, `compat/src/main.cpp` +27, `compat/src/dinput.cpp`
  +19/−8, `renderer/gl_renderer.hpp` +18, `Source/MapRenderer.cpp` +18 (capture hook), `Source/Hud.cpp` +11,
  `Source/sprite.cpp` +8, `settings.*` +17/−3, `day_night.*` +9, `port/CMakeLists.txt` +8, the rest ≤ 6 lines.
* **The rest are new files** (frame3d.cpp, world3d*.cpp, models3d*.cpp, pass3d.cpp, shader_common.cpp, debug3d.cpp,
  tools/*.py, README-3D/STATUS-3D/HANDOFF-3D).
* To tighten further (if needed later): `pad.cpp` (the control mapping could live in `port/compat`, the `Press` hook
  via pointer), `MapRenderer.cpp`/`sprite.cpp` (capture hook to `port/compat`), target < 200 lines.

### B. 3D render and models — measurements and conclusions

* World: **315 509 triangles, 9080 batches from 958 tiles**; main pass **3001 batches (0.59 ms/frame CPU)**,
  sun pass **6545 batches drawn, 2535 rejected** (shadow box 140 cells + 8 margin).
* Culling is there: frustum (test of the batch bounding volume), visibility (sight line), separate culling for the sun.
  Shadow: 4096² map, PCF 5×5 (25 samples), angle-dependent bias.
* Dynamic lights: 16 slots, smoothing buffer 32, street lamps from the map table (198 on posts).
* Holes: **708 cells with collision but no geometry** (0 of them has a lid that the map paints) and 222 with sides —
  they are invisible by definition and cost nothing in drawing.
* **Done in this turn:** `getenv()` in the drawing path (world3d, pass3d, models3d_draw) was called every frame
  in ~10 places — `getenv` scans the whole environment; now `static const bool`. Built and checked
  (315 509 tri., 0.59 ms/frame).
* **Worth considering further (not critical):** (1) the sun pass draws 2.2× more batches than the main one — smaller
  shadow range or a cascade; (2) 3001 draw calls per main frame — merging batches with the same texture and a similar
  wall angle could reduce them 2–3× (0.6 ms is little today); (3) ped 1700 tri. with no LOD.

### C. Clean-up

`assets-backup/` (72 MB: `models-crop`, `models-cars-rnc2`, `models-cars-regen`) holds old iterations of the models — to
be removed if not needed. `3rdParty/` (856 MB) and `docs/images` (23 MB) are from upstream. One build remains:
`build-3d-linux` (24 MB).

## Turn 63 — verifying the optimisations from the audit

**1. Per-batch state in `PortWorld3D::Draw` — done and measured.** The drawing loop called on **every** batch
(× two passes: main and sun): `glActiveTexture`, `glUniform1f(uAlphaTest)`, `glBindTexture`,
`glEnableVertexAttribArray(0/1/2)` ×3, 3× `glVertexAttribPointer`, `glBindBuffer` — i.e. ~9500 times per frame.
Hoisted before the loop: `glActiveTexture(GL_TEXTURE0)` and `glEnableVertexAttribArray(0..2)` (this is VAO state, it
does not change between batches); cached: `glBindTexture` (only when the texture differs from the previous one) and
`uAlphaTest` (only when the flag differs). **Result: world draw 0.59 → 0.35 ms/frame (−41 %), the same 3001 batches.**

**A trap caught by measurement:** the first texture cache started from `boundTexture = 0`, while the floor pass leaves
the `sVoidTexture` texture on unit 0 — a batch without a texture (index 0) "hit the cache" and sampled the void
plan. This showed up in a screenshot comparison: 4 % of pixels differed. After changing the sentinel to `~0u`: **0 %
difference in the world** (the difference screenshot `/tmp/audit_diff.png` shows only the animated HUD banner and one
sprite — and two runs of the same binary produce **0 differing pixels**).

**2. Rejected after verification (deliberately):**
* **smaller shadow range / cascade** — the sun pass draws 6545 of 9080 batches, but that is *exactly* the shadow box
  (140+8 cells); shrinking it = cut-off shadows at the edge, i.e. an image regression. It stays.
* **merging batches into one VBO** — 3001 draw calls is 0.35 ms CPU today; the gain is not worth the risk of changing
  the draw order and states.
* **pedestrian LOD** — 1700 tri. per pedestrian, there is no measured problem.

**3. Top-down checked:** a run without `REG2_3D_TPP` (the original 2D renderer: `gbh_api.cpp`/`gl_renderer.cpp`, **not
touched** in this turn) — 120 frames, `EXIT=0`, screenshot `/tmp/topdown_check.png` looks like the original.
The changes in this turn are only in `Source/3D/world3d.cpp`, i.e. in code drawn only in 3D mode.

**3D renderer stack (answer to the question):** there is no engine — it is a **custom OpenGL renderer** written in this
port: context and window via **SDL3** (`sdl_gl_context.cpp`: OpenGL 3.3 core on desktop, OpenGL ES 3.0 as fallback; on
Windows ES 3.0 via ANGLE → D3D11 when there is no desktop GL), GL functions loaded via `SDL_GL_GetProcAddress`
(`gl_funcs.hpp/.cpp`), GLSL 330/300 es shaders kept as strings in C++ (`world3d.cpp` — world, `models3d_draw.cpp` —
models and sprites, `pass3d.cpp` — sky and shadow pass, `shader_common.cpp` — shared `Shade()`).

## Turn 64 — decision: we are not raising the minimum OpenGL version

State: 90 GL functions loaded from `SDL_GL_GetProcAddress` (`gl_funcs.hpp`), all within **GL 3.3 core / ES 3.0**
(no compute, indirect, SSBO, DSA). Context: 3.3 core on desktop, ES 3.0 (ANGLE→D3D11 on Windows) as fallback — the
latter exists precisely for machines without desktop GL and for Android. Extension checking is already there
(`gl_renderer.cpp`: `GL_NUM_EXTENSIONS` + `glGetStringi`).

What newer versions would give: **4.0/ES 3.1** — `glDrawArraysIndirect` (merging 3001 + 6545 draw calls into a few),
**4.3** — compute/SSBO (clustered lights — unnecessary with 16 lights), `KHR_debug` (named objects and real messages
instead of error codes), **4.4** — `glBufferStorage` (our buffers are static, baked once), **4.5** — DSA,
`glClipControl` (reversed-Z), bindless. Visual effects we do NOT get from the version: SSAO, bloom, volumetric fog,
SSR — all of these are FS in 3.3; tessellation (4.0) is not applicable in a city of blocks, mesh shaders (4.6) will do
nothing with 315 thousand triangles. The GPU bottleneck is rather the 25 PCF samples at 4096² and 16 lights per pixel —
that changes by algorithm, not by API version.
Conclusion: **we stay on 3.3/ES 3.0**, and if we do anything from this list, it is as paths enabled after checking
capabilities (indirect when GL ≥ 4.0/ES 3.1, KHR_debug when present).

## Turn 65 — colour grading to match top-down and one folder for assets

**1. Grade in the shader recomputed to top-down statistics.** Measured on the same frame (centre of the image without
HUD, hour 12, respawn courtyard): top-down **(69.2 70.4 65.4)**, saturation **20.0**, luminance p10/p90 **17.7/142.5**;
our 3D **(63.3 59.1 49.8)**, saturation **24.5**, p10/p90 **39.7/87.8** — i.e. a quarter warmer in R:B, darker,
more saturated and with lifted shadows. The grade (`world3d.cpp` FS and both FS in `models3d_draw.cpp`) was
`mix(luma, c, 1.02) * (1.07, 1.05, 0.94)`; now `mix(luma, c, 0.94)`, then `(c − 0.074) · 1.75`, then
`* (1.02, 1.08, 1.09)`. Two iterations with measurement (the first lowered brightness to 54): **result (70.5 69.2 63.0),
saturation 22.7** — brightness and hue within the top-down error; contrast p10/p90 35.3/121.5 (shadows stay brighter
than in top-down, because there is no ambient in shadow there at all). Screenshot `/tmp/grade3.png`.

**2. One folder for assets: `reG2-3D/assets/`** (`models/` — 85 glb + indexes, 7.8 MB; `atlases/` — 50 files,
140 MB). `cp -a` from `GTA2 DATA/addons`. In `port/CMakeLists.txt` target `reg2_assets` (ALL) with
`cmake -E copy_directory_if_different`: on every build it copies **what changed** to `<build>/addons/{models,atlases}`
and to `../GTA2 DATA/addons` (when that folder exists; the path can be overridden with `-DREG2_DATA_DIR=`). Cost: **0.1 s**.
Checked: a change to a file in `assets/` reaches both places after `cmake --build` (probe `_sync_probe.txt`), and the
game still loads 85 models and `./addons/atlases/car.rgba`. Upstream `reG2/` untouched — the assets are in our tree.

## Turn 66 — crosshair above the head

The game's crosshair is drawn at the **exact centre of the screen** (0.50), and with the previous frame the top of the
head was at 0.49 — the ring landed on the hair. Aim raised: `kCameraDistance` 0.55 → **0.63**, `kFocusHeight` 0.31 →
**0.37** (pitch unchanged, −0.06). Computed for a character of 0.315 cell: head **0.57**, feet **0.99** (the whole
figure below the centre, feet at the bottom edge). Measured on the screenshot `/tmp/cam_ret.png`: head ≈ 0.58,
crosshair 0.50 — there is ~8 % of the screen of gap, previously it overlapped.

## Turn 67 — holes filled, camera in the car, windows blended into the bodywork

**1. Holes (both screenshots).** The bake counts **708 cells with collision in which it drew nothing** — top-down did
not see them, and from the 3D camera they were black windows into void (by the kerb, under the overpass). Now each gets
a **closed box**: top and **bottom** in the most frequent map lid tile (visible from below too, as you wanted), sides
in the most frequent wall tile; only walls behind which there is air (the neighbour at this level is not solid). World
315 509 → **319 131 triangles**, +17 batches. This required `ContinueCapture()`: the hole bits are counted **after**
`EndCapture()`, so the capture is opened again without clearing.
```
[render3d] holes dressed: 708 cells, 1811 faces
```

**2. Camera in the vehicle.** `sDistanceScale = 2.5` when the player is in a car (`kCameraDistance 0.63 → 1.57`
cells) — with an on-foot frame the camera was in the boot.

**3. Cars: windows blended into the bodywork + door handles.** The cabin (glass) was 5 % narrower at the ends and
started just below the belt line — a clear ledge around the cabin. Now the base ring has the hull width at that
section (`taper 0.95 → 0.98`) and goes **10 % of the belt height down, into the hull**, so there is no gap on any
side. Plus **door handles** (4 boxes) under the belt line. 1080 → **1116 triangles**, plan IoU min 0.871 / avg. 0.936.
Everything generated in **`reG2-3D/assets/models`** and synced by the build to `GTA2 DATA/addons`.

## Turn 68 — map audit tool and water shader

**1. `tools/audit/audit_map3d.py` — 3D audit of the whole map.** The script generates a grid of waypoints (by default every
32 cells), runs the game in the background with `REG2_3D_SELFTEST` (teleport), `REG2_3D_FULLSHOT_EVERY` (screenshot at
each stop) and `REG2_3D_HOLEVIEW=1` (sky below the horizon in magenta), then counts pixels: **magenta** = you can see
through a hole, **dark** = floor of the void. Result: `report.csv` (x, y, magenta, dark, frame) + a list of the worst
cells. Run: 64 stops × 5 frames, 1.5 million magenta pixels — the worst at the **map edges** (16,16 / 208,16 /
240,176), i.e. the outer void, not a hole in the city. Metric fixed: it counts the **middle band of the frame**
(frame 320×180 → crop 60..260 × 40..120), because the bottom is always filled by void/sky and masked the real holes.

**2. Water shader.** `gGtx_0x106C->IsWaterTile` → 12 water tile textures recognised in the bake (via `GetTile` +
cache) and passed to the renderer (`PortWorld3D::AddWaterTexture`); a batch with such a texture gets `uWater = 1`,
and the world shader (FS) waves the **normal** and slightly tints the surface as a function of world position and time
(`uTime`): `n = normalize(n + vec3(sin(x·6.5 + t·1.9) + sin(y·5.1 − t·1.4), cos(x·4.3 − t·1.1) + cos(y·7.3 + t·1.6), 0) · 0.16)`,
`albedo = mix(albedo, (0.055, 0.105, 0.135), 0.18)`. No UV wrapping — it works on any texture layout.
Per-batch state (like `uAlphaTest`) is cached, `uTime` set once per frame.

**Verification:** clean build, 90 frames → `[render3d] water: 12 tile textures`, `world: 319131 triangles`,
`EXIT=0`.

**Not yet done from this list** (for the next turn): lowering the road relative to the pavement — without tessellation,
in the bake (lowering the lids of cells with `mArrows` by ~0.04 and a kerb strip), plus NPC heads and extra bones.

## Turn 69 — kerb: road lower than the pavement (without tessellation and without map changes)

**Idea:** tessellation is not needed for this and would raise the GL requirement, and the map must not be touched — so
the unevenness is done by the **bake**, on the already captured geometry. A cell with **`mArrows != 0`** (traffic
arrows) is a road.

**1. `PortWorld3D::LowerRoadSurfaces(drop, isRoad)`** (new API in `world3d_capture.hpp`) — walks the `RawTriangle`s
and lowers **only horizontal triangles lying exactly on top of their cell** (`z = level + 1`) whose cell is a road.
Walls and ramps (`slopeBits != 0` and `!= 0xFC`) stay untouched — a slope is made of
several quads at different heights, so lowering it would cut a step into it.
```
[render3d] kerb: 32317 road triangles lowered by 0.030
```

**2. Kerb strip.** The lowered road meeting a cell that *has a lid* at this level would leave a black gap the width
of the street. In the same `ContinueCapture()` where the holes are dressed, a **thin vertical strip** (`0.03` high)
is created in the **lid tile of the road itself** (`resolveTile(pB->mLid)`, fallback = most frequent map lid). Only
where the neighbour has a lid — at a wall or air the difference is already masked by the wall.
```
[render3d] kerb faces: 10541
```
World 319 131 → **340 213 triangles**, 9 107 batches (was 9 097).

**3. Actors do not float.** The step (0.03 cell ≈ 10 % of ped height) would be visible under the feet on the road, so
`SpriteZ(p)` in `frame3d.cpp` (used in 6 drawing places and in the **camera focus**) subtracts the drop when the sprite
stands on a road cell: `floor(x), floor(y), lround(z) - 1` → `PortWorldBake::RoadCell`. The camera descends along with
the character, so the frame does not drift. `REG2_3D_NOKERB=1` disables it all (A/B: road and actors at pavement
height) — `sKerbDrop` = 0 causes `KerbDrop()` to return 0 and the compensation is disabled too.

**Verification:** clean build; 140 headless frames → `kerb: 32317`, `kerb faces: 10541`,
`world: 340213 triangles, 9107 batches`, screenshot OK. A/B on the car park by the spawn (player on the pavement,
camera in the same position): difference 4 717 px in a narrow band **at the road edge** (1 px shift at a distance of
~10 cells), with no black seams and no artefacts. Audit `tools/audit/audit_map3d.py --step 40 --frames 4` before/after:
magenta 245 985 → 246 135 (+0.06 %), dark 10 293 → 10 669 — the increase is only at stops where the teleport puts the
camera into geometry (there every geometry change alters how much void is masked), no new hole.
Top-down untouched: changes only in `renderer/world3d*.cpp`, `src/world3d_bake.cpp`, `src/frame3d.cpp` (3D drawing
path).

## Turn 70 — NPC heads, skeleton and gait cycle

**1. Head (`tools/models/peds.py`).** The previous head read like a **mask**: a face plate wider than the skull
(`skull_r * 1.42`) and two black boxes instead of eyes, i.e. glasses. Now:
- **skull vault** with 7 rings (was 5), widest at temple height, closed at the top;
- **jaw** tapering to the chin (a cone instead of a box) + a small chin;
- **eye sockets**: a dark recess → **white** (new material `ped_eye`, outside the six palette slots, so the renderer
  keeps its colour from the file: 0.84,0.84,0.80) → **pupil** → eyelid and eyebrow in the hair colour (eyebrows
  separated, previously they merged into one black bar);
- **nose** as a cone sticking out of the face (4 rings) instead of a box, **mouth** as a line + lower lip;
- **ears** all in skin (the dark crease read like ear muffs);
- **hair**: a cap of 5 rings **clearly larger than the skull** (1.06 → 0.34) — with a 4 % difference the top of the
  head looked bald with a thin rim, and the "hairline" bar on the forehead gave a headband (removed), plus a **back
  plate** as wide as the whole skull (`1.86 r`, on its surface) and **sideburns** in front of the ears.
- **shoulders**: the top sleeve ring lowered and narrowed (`0.0145 r`), the shoulders (`Shoulder` sphere 0.019) tucked
  in — the shoulder line slopes down instead of forming a shelf at the height of the sleeve top ("coat hanger").

**2. Skeleton.** The bones in question (elbows = `ForeArm`, knees = `Calf`, hips = `Thigh` + `Pelvis`) **already exist**
since turn 59 together with `Shoulder.L/R`, `Toe.L/R` and `Spine`/`Chest`; the rig has 22 bones, the shader takes **24**
(`uBones[24]`), so there is room for two — unused for now (there was no need: every joint that needs to move has a
bone).

**3. Animation (`JointAnim`, `models3d_draw.cpp`).** Added: a new `MatRotationY` (vertical twist) and
`MatTwistAndRoll(yaw, roll, lean)` composing three rotations; **the pelvis twists** (`yaw 0.10·amp`) and **shifts
weight**, the **waist** takes half the twist back, the **chest** twists opposite to the hips (`-0.13`) — that is the
movement that was missing. In addition: the knee of the supporting leg bends slightly (`0.11`), the foot has **heel
strike** (`0.16·amp`), the arms keep a little away from the torso, the shoulder rises with the arm, the **wrist**
stays behind (`Hand`), the neck and head **counter-rotate** the chest movement (the head stays stable), the head nods
twice per cycle. `Pelvis`/`Spine`/`Chest`/`Neck`/`Head` use a composition of three rotations — previously `Chest` had
two, now all of them do.

**Verification:** `peds.py` → 2156 triangles per model (was 1700), size 0.158×0.397×0.116, `mats 6` (7 entries in the
file), 85 models in the game, `0 failed`. Preview `modelsheet.py --size 900`: the head from the front is clear
(hair, eyebrows, whites and pupils, nose, mouth, ears), the back is all hair. In the game: `REG2_3D_TESTMODEL=83`
(`ped_158`, array index, not model number), `REG2_3D_TESTWALK=0.0` vs `1.57` — arms clearly in different positions,
4254 px difference, the model does not fall apart. In-game screenshot 2560×1440 OK.

**For the next turn:** polishing the lighting (wet road, reflections, night/dusk balance) — the only remaining point
on the list.

## Turn 71 — lighting: night balance and water reflection; tree and bush models

### Lighting

**1. Night is no longer navy.** The pavement looks up, so it gets the **whole** sky ambient without attenuation — with
`nightSkyAmb 0.175/0.205/0.280` the whole street glowed blue, and the walls went to black. Now
`nightSkyAmb = 0.152/0.172/0.216`, `nightGroundAmb = 0.076/0.071/0.078`, `nightColour = 0.120/0.135/0.185`, and the
street lamps have `strength = dim * 1.30` (was 1.15) — the night should carry the lamps' light, not the sky's.
Measurement on the same frame (hour 22, spawn): luma **35.5 → 30.5**, mean (34.0, 36.1, 36.2) → (30.3, 31.0, 28.5) —
less blue, not darker than necessary (day unchanged: luma 86.0 before and after).

**2. Water reflects.** `uWater` gets a **Fresnel**: `fres = pow(1 - dot(n, view), 4)`, `albedo = mix(albedo, uSkyColour,
fres*0.55)` — a canal at eye level reads as a canal, not as a blue floor; plus a real highlight
(`specular 0.85`, `shininess 140` instead of 0.02/24) on the normal wave, so the sun, moon and sky catch a reflection.

### Trees and bushes (`tools/trees.py`)

**What the game really has.** Scanning the whole map (`REG2_3D_OBJDBG` across 100 stops, plus `object` in the
printout): in this district **one** object is drawn — 201 (weapon), and `MPMapObjects` has **0** entries; the map
object definition table has 24 entries (`0..23`) in sizes `0.12–0.56` cells, i.e. small stuff (boxes, stands), not
trees. In the game's object enum there is only `bush_11` and `moving_bush_123` — **trees do not exist in GTA2 as
objects**, they are painted with map tiles. Hence: bushes hook onto objects, and trees are ready to be placed (the next
step).

**Generator.** `python3 tools/trees.py assets/models` → `tree_0` (deciduous: trunk + 3 branches + 5 foliage clumps,
785 tri), `tree_1` (fir: 4 cones, 144 tri), `tree_2` (palm: curved trunk + 8 fronds, 300 tri), `bush_0` (600),
`bush_1` (642). Materials `veg_bark`, `veg_leaf`, `veg_leaf_dark` — **sRGB**, because the renderer decodes the
material colour just like a texture (`ToLinear`): the first values were linear and every trunk came out black. Height
2.2 cells for trees, ~0.4–0.7 for bushes, base at y=0.

**Hooking up.** `TagFromFileName`: `tree_` → kind 4, `bush_` → kind 5; `PortModels3D::FindTree/FindBush`; in the
sprite hook `Object* pObject = p->AsObject2C()` → `bush_11` draws `bush_0`, `moving_bush_123` → `bush_1`, the rest
remains a billboard. `REG2_3D_TESTMODEL` supports both new kinds (tree/bush as a static model in front of the camera).

**Verification:** 90 models, `0 failed`; `modelsheet.py`: no inverted triangles except one in `bush_1`;
in the game all five models inserted with `REG2_3D_TESTMODEL=87..89,0,1` — clear, colours muted after correction.

**To decide for the next step:** since trees in the map are tiles, they need to be recognised somehow in the bake
(e.g. by the textures of foliage tiles) and `tree_N` placed in those cells instead of the flat tile — or trees placed
directly from a list of cells (e.g. along pavements in the district). Your decision.

## Turn 72 — bushes: replacing sprites with models (and what is really in the object pool)

**Checking the object pool.** A new switch `REG2_3D_POOLDBG=1` walks `gObject_2C_Pool`
(`GetFirstUsed()` → `mpNext`) and prints **everything** the level holds — not what the camera happens to see:

```
[pooldbg] 172 sprites in the list; by sprite type: 1:24 4:148
[pooldbg] by object idx: 139:12 141:12 163:3 176:3 178:6 180:6 201:7 202:11 203:8 204:7 205:5 206:9
                          208:7 209:8 216:3 217:3 230:5 231:5 232:7 233:5 234:5 235:7 236:4 237:5 239:4 286:15
```
In this district (Industrial, mission start) there is **not a single bush**: the 172 objects are weapons (201–209),
power-ups (230–239), icons (286), cranes (139, 141) and phones (163–180). The earlier sweep of 100 camera stops saw
only object 201 — because only it stood close. `gObject_5C->mSpriteList` is empty, because it holds only definitions
from `instance_limit_kind::sprite_list_3` (the ones the game has to clip) — that is why we count from the pool.

**Replacing sprites.** The hook in `frame3d.cpp` (from turn 71) catches both vegetation objects of the game:
`bush_11` → `bush_0.glb`, `moving_bush_123` → `bush_1.glb`; everything else remains a billboard. Checked finally in
the game: `REG2_3D_TESTBUSH=1` creates a real `objects::bush_11` object in front of the camera
(`gObject_5C->NewPhysicsObj`, `FindGroundZForCoord`), the game draws it through the sprite hook and in the frame
stands a **bush model** (not a sprite) — log `[render3d] test bush: spawned at 44.50 103.80 z 2.00`.

**Trees** we leave alone — in GTA2 there is no tree object (only `bush_11` and `moving_bush_123`), so the models
`tree_0..2` stay in `assets/models` waiting for somewhere to place them.
## Turn 73 — shaders: grass, tile relief, wet road

Everything in the world fragment shader: **no changes to map data or geometry**, each effect has a switch for
A/B comparison.

**1. Grass (`uGrass`).** At bake: tiles that the tile set itself marks as `tile_spec::grass_dirt_floor` (via
`gGtx_0x106C->mSpec[t]`) go to `PortWorld3D::AddGrassTexture` → the batch gets `uGrass = 1`.
```
[render3d] grass: 12 tile textures, 6174 cells
```
The shader adds two procedural layers onto the tile: **grain** (fine streaks, `sin(x·37)·sin(y·41)`) and **tufts**
(`sin·sin` with a period of ~1 cell) plus **wind** — a slow wave with a period of several cells that sways brightness and normal.
The first version had no distance scaling and **aliasing** produced streaks on distant lawns — now
`foot = length(dFdx(vWorld))`, `near = clamp(0.055/foot, 0, 1)` fades the fine layers with distance, wind stays.
`REG2_3D_GRASSDBG=1` prints the first cells with grass (67,25 lvl 1 — there the screenshots were taken).

**2. Relief from the tile itself (`uBump`).** A GTA2 tile has its own shading (brick, mortar, cobbles). Taking its
brightness as height and taking the surface derivative (`dFdx/dFdy` in world space, tangent basis from the normal),
the shader tilts the normal — joints sink in, brick faces come out and catch the sun. Without an extra texture and
without touching the mesh. `grad` is clamped to ±0.6 so the tile silhouette at a wall doesn't make a black blotch.
`REG2_3D_NOBUMP=1` disables it. A/B on the same frame: the brick wall clearly reads as relief, the roof and further
buildings unchanged.

**3. Wet road (`uRoad`).** Bake marks textures of cell lids with `mArrows != 0` (73 tiles) and the batch gets
`uRoad = 1`. Shader: `puddle` from world noise (period ~1.5 cells), `damp 0.42..1.0`, `albedo *= 0.90+0.10·damp`,
`specTint += 0.22·damp`, `shininess 24 → 90` — darker, glossy patches where water would stand.
Contrast deliberately low (at noon the street should look like in top-down). `REG2_3D_NOROADWET=1` disables it. A/B: 453 985 px
difference, mean 3.98/255.

**SMG pickup check (object 201).** The substitution applies only to `bush_11` and `moving_bush_123`; checked in a run
with `REG2_3D_OBJDBG` + `REG2_3D_TESTBUSH` near the pickup (44.5, 105.5):
```
[objdbg] object 201 type 4 sprite 27 palette 2 remap 0: 0.38 x 0.28 cells at 44.5 105.5   ← sprite, as it was
[objdbg] object 11  type 5 sprite 24 ... at 44.0 104.8
[objdbg] object 11 drawn as bush model 0 at 44.0 104.8                                    ← only the bush
```
The `objects::bush_11` threshold cannot be confused with the weapon (201) — it's a different id, and the code checks only those two.

**Verification:** clean build, 90 models `0 failed`, world 340 213 tri, 2560×1440 screenshots OK, no shader errors.

## Turn 74 — shadows through cut-out tiles + diagnosis of "mixed up" roofs

### Shadows: light passes through cut-out fragments

The shadow pass (`uShadowPass`) returned white right away, so **every** tile — including the one the game draws with
a cut-out (mesh, railing, scaffolding, lamp with a hole) — cast a shadow like a full block. Now in the world FS, when
`uShadowPass && uAlphaTest`, the tile is sampled and `texel.a < 0.5` goes to `discard`; opaque tiles
use the fast path and don't touch the texture. Same in the sprite FS (a billboard casts the shadow of its own
outline, not of a rectangle). `REG2_3D_NOCUTSHADOW=1` restores the old behavior for comparison.
A/B at the power plant (scaffolding, 10 o'clock view): **167 717 px** difference, bbox (775,343)-(2531,1439).

### Why the roofs look "mixed up" — it's not a texture blending error

Report: on the tower roofs there is a **beige-brown triangle** crossing the red shingles. Diagnosis (with tools,
not by eye):

1. `REG2_3D_PICK` into that triangle: the nearest triangle is the **horizontal lid** of cell (67,27) at level 2, `z = 3.0`,
   tile **0x1a8** (424), `alpha = 1`. UV at pixel (14.45, 46.57) → **transparent** in the tile.
2. `REG2_3D_CUTVIEW=1/2`: those pixels belong to the batch with cut-out and go to `discard` (CUTVIEW=2 paints them cyan,
   CUTVIEW=1 — after alpha test — not anymore). So the lid **lets the view through**.
3. `REG2_3D_SOLOBATCH` (binary search over 9107 batches, 14 runs): the pixel is drawn by **batch 3932** — triangles
   of **another building**: x 45..64, y 40..52, `z 4..7`, tile 64×64, `alpha 0`. `REG2_3D_POSVIEW` confirms:
   `fract(x) 0.729` → x = **50.7**, y = 43.2, z = 4..5 (so not 67.7, as appearances suggested!).
4. Tile 0x1a8 (424) is a **strip** — 12 % opaque pixels (8 of 64 rows), the rest transparent.

So: textures **are** applied as in the map (same tile, same rotation from bits `top_word >> 13`, same
uv as in `MapRenderer`). The beige triangle is the **roof of a distant building seen through the cut-out ridge tile**
of the tower. In top-down you look down: through the hole you see the roof tile underneath. In 3D from the street you look up: through the same
hole you see the sky and further buildings — hence "mixed-up textures".

**Attempted fix and why I didn't keep it.** Closing such lids with the tile from the cell
below (`CloseCutOutLids`) — what top-down shows through the hole. It works for the ridge (84
links), but the same tile (0x240, 9 % transparency) also stands as a **railing over the street**:
closing it with the tile from below (grass) drew a grassy ceiling over the whole street (1063
links, visible in the screenshot). Reverted — the world is again 340 213 triangles. To
decide: close only ridges (e.g. by shape — strip tile + walls + roof underneath), or leave as it is.

### Fixed tool bug

`PickScreen` walked along the ray **backwards**: after a hit it set `lastT = bestT * 0.999`, so the next loop
looked for hits *before* the nearest one and always returned the same triangle (which made "what is behind the hole"
unanswerable). Now the lower bound grows (`hitT <= lastT` rejects), and pick prints successive layers.

**New switches:** `REG2_3D_CUTVIEW=1|2`, `REG2_3D_POSVIEW=1`, `REG2_3D_SOLOBATCH=lo:hi`,
`REG2_3D_BATCHDBG=<n>`, `REG2_3D_NOCUTSHADOW=1`.

## Turn 75 — texture test: 3D from above vs original top-down

Tool `tools/audit/audit_textures.py`: walks the map cell by cell, takes a screenshot **from above in 3D** and **the same stop
in the original top-down**, compares crops and prints the worst stops (`report.csv`,
`pair_NN_x_y.png`). The map and tiles are assumed correct — we're looking for places where the **3D renderer** puts the wrong tile,
rotates it wrongly or shows a different one.

### What had to be fixed for the comparison to make any sense

1. **The 3D top-down camera was rotated.** `BuildCamera` with a vertical projection has a zero cross
   product and the basis has to be named by hand. The first version gave an image **shifted vertically**
   (+y axis up), the second — **rotated by 180°** (signs on walls read backwards). Correctly:
   `right = (cos yaw, -sin yaw, 0)`, `up = (-sin yaw, -cos yaw, 0)` — i.e. `+x` right, `+y` down the screen, as
   in `MapRenderer` (`screen_y = (y - camY) * scale + centerY`). The basis is then **mirrored**
   relative to the one the usual cross product computes (because the map has `y` growing southward), but
   nothing is culled, so the world is drawn correctly. The TPP view (normal, not vertical) stays untouched.
2. **Walking the map in 2D must be one process per stop.** The character moved to a new place
   is often taken over by a mission script: after two–three teleports in one run the screen
   shows the district welcome screen ("So you made it to the Industrial District…") or the wall
   "GET STUCK IN REVERSE", not the map. `run_2d_stop()` accounts for that: one run = one stop.
3. **Position and height are determined, not guessed.** A tile in 2D is
   `mScreenScale.x / (camZ + 8 - z)` pixels (checked on road lanes: 243.5 px vs 243.4 from the formula, sprite at `z = 2.00`). From
   this number comes the 3D camera height; as a check `REG2_3D_GRIDDBG=1` places four flat markers one
   cell from the feet, so the 3D image scale can be **measured** (≈240 px/cell — agrees within ~2 %).
   The comparison now looks only for residual zoom (0.97–1.03) and offset; after the pass the line is
   printed: `alignment: cell X,Y … zoom Z, offset …` — zoom != 1 or offset != 0 means the camera is not
   where it should be, and no stop below may be read as a tile difference. A stop where the game moved
   the character or the camera is not above it (±0.2 cell) is **rejected**. Stops without structure
   (asphalt, roof — brightness spread < 10) are listed but not ranked: there is nothing to compare there.

**Note about a metric bug that was eating results:** the window in the game image was 128/96 wider than the template, and
both were cut with the same image fraction — the comparison read that ratio as a constant zoom error (0.75) and "calibrated" the camera forever. Now the template is always the same size, and `zoom` says directly how many times wider the window
in the game is (i.e. how many times bigger the cell is in 2D than in
3D).

### New switches

* `REG2_2D_SELFTEST=<plik>` — walking stops in the original top-down (lines `x y z frames`).
* `REG2_2D_SHOT=<baza>.png` — screenshot of the game's logical frame at the stop (`baza_0000.png`).
* `REG2_3D_TOPDOWN3D=1` + `REG2_3D_TOPDOWNDIST=<ogniwa>` — 3D camera vertically above the character (without `Clearance`,
  with the basis as above).
* `REG2_3D_OPENSTEP=<krok>` — cells that have pavement at the character's level and **nothing above it** (only those can be
  compared from above).
* `REG2_3D_GRIDDBG=1` — four flat markers one cell from the feet: a ruler to measure the 3D image scale.
* Log `[topdown-audit] stop N at X Y wanted A B cam CX CY z CZ zoom Z scale S` — where the game really placed the
  character and where the camera ended up.

### First results (31 stops, step 32, 18 o'clock)

Median match 0.64, best 0.79 (stops matching tile for tile — e.g. `176,16`: the "GOLD MINES" and
"MAX PAYNT" signs in the same places and the same size). Weakest:

* **`144,240` (0.13)**, **`176,80` (0.16)**, **`240,48` (0.20)** — at `176,80` 3D shows
  **brick** where the game shows **pavement slabs** (same layout, different texture) —
  to check via `REG2_3D_PICK` and `MAPDBG` whether 3D takes the tile from the right level.
* `176,80` and `144,240` also have the mission text on screen (HUD) in 3D — that's a test artifact, not a texture error.
* `240,48` (0.23) and `176,80` (0.43) are **the same difference**: 3D draws the pavement with **brown
  brick**, the game with **grey slabs** (same layout, different tiles). This is no longer zoom or
  brightness: the third stop to check via `REG2_3D_PICK` / `MAPDBG` (which tile and which level the bake takes).
* Brightness differences (3D darker) and **parallax**: 3D from above is perspective (camera
  4.2 cells above the character), so crates and walls are shifted outwards relative to orthodox
  top-down — at stops with tall objects (e.g. `144,240`, crates) this alone lowers the score.

Run:

    python3 tools/audit/audit_textures.py --step 32 --out /tmp/texaudit --keep

## Turn 76 — pass over the map: what 3D still dresses itself (missing tiles and their rotation)

`REG2_3D_TILEDUMP=<csv>` during world baking: every surface that **the game itself did not draw** and 3D had to
dress. Baking goes through 256×256×8 cells anyway, so this is a pass over the whole map — the list gets
`x,y,level,side,tile,mode,reason`:

* `tile` — tile number from the map (0 = wall without a tile, just `wall` in the word),
* `mode = word >> 13` (0xE000) — **exactly the number `MapRenderer::TransformTriangleUVs` switches on**
  (tile flip / rotation),
* `reason` — 2 = the map names a tile that is missing from the cache, 3 = borrowed from a neighbour, 4 = fallback tile
  (most common in this map), 5 = hole that the bake closed on its own.

Pass result (whole map, 1 run):

    [render3d] fallback tiles: wall 109 (3038 cells), lid 757 (3681 cells)
    [render3d] holes dressed: 708 cells, 1811 faces
    [render3d] tiledump: 10588 dressed faces (unresolved 0, borrowed 7100, fallback 2650, holes 838)
    [render3d] tiledump modes: none 10528, 35 4 10 7 3 1 0

So:

1. **Missing textures (reason 2) are absent entirely** — every tile the map names, the cache returns.
   Holes in 3D are not missing textures but surfaces that **the game did not draw** (wall bit without a tile:
   10 588 surfaces; 7100 borrowed from a neighbour, 2650 on the fallback tile).
2. **60 surfaces have `mode != 0`** — a tile from the map with flip/rotation, and the bake patches put the tile **straight**
   (`{0.5,0.5}..{63.5,63.5}`). That's the "wrong rotation" that was reported. Most of them are `tile 0`
   (the map has no tile there, so rotation changes nothing), but **9 are holes with their own map tile**:
   `11,124 lvl2 tile 635 mode1`, `173,218 lvl3 tile 794 mode1`, `168,220 lvl3 tile 794 mode1`,
   `8,224 lvl3 tile 937 mode5`, `47,63 lvl4 tile 588 mode1`, `8,238 lvl5 tile 939 mode1`,
   `44,238 lvl5 tile 939 mode1`, `8,239 lvl3 tile 937 mode4`.
   There the bake inserted the fallback tile instead of the map tile — and straight.

**What remains to fix (in order):**

1. Holes with their own map tile: use **that** tile (and its `mode`), instead of `pFallbackWall/pFallbackLid`.
2. Teach the bake patches to rotate UV the same way as `TransformTriangleUVs` (7 variants of `word >> 13`).
3. `tile 0` + wall bit (10 588 surfaces): this is not a texture error, just a missing tile in the map — 3D is entitled
   to borrow a tile from a neighbour; one could only improve the *choice* of the neighbour (today always the same direction).

**New switches:** `REG2_3D_TILEDUMP=<plik csv>`.

## Turn 77 — tile fix: own map tile in holes and rotation from bits 0xE000

Two things from the turn 76 pass, purely on the renderer side (world baking in `Source/3D/world3d_bake.cpp`):
no changes in game logic, map data or assets.

1. **Holes take their own map tile.** When closing a hole (`holes dressed`), every wall and cell lid now has
   its **own map word** (`mLeft/mRight/mTop/mBottom/mLid`): if it names a tile the cache returns,
   it is used — with its own flip/rotation mode. The fallback tile (most common in the map) remains only for cells
   whose words have no tile at all. Of 838 closed walls **212 have their own tile** (43× tile 11,
   18× 16, 15× 132, 11× each 667, 9× 729, 9× 699…), of which **8 with flip/rotation** — previously all these
   walls got the fallback tile flat.
2. **Rotation from `word >> 13` is respected.** New function `TileUv(mode, u, v)` reproduces the seven cases
   of `MapRenderer::TransformTriangleUVs`: bit 0x2000 is mirroring in `u`, the two bits above it are quarter rotation to the right.
   Checked on game cases: `0x2000` → `(u,v)→(64−u,v)`; `0x4000` → `(v,64−u)` (90° rotation);
   `0x8000` → `(64−u,64−v)` (180°); `0xC000` → `(64−v,u)` (270°); `0x6000/0xA000/0xE000` = mirroring + rotation.
   Applied to wall patches, lids and holes, but **only when the word names its own tile** — with `tile 0` those three bits
   are not rotating anything, and a borrowed neighbour tile should go the way it does at the neighbour.

Check after the change: the world builds the same — **340 213 triangles, 9107 batches, 0 skipped tiles**
(the triangle count doesn't change, because only the tile choice and UV change).

**Left to do from point 3 of turn 76:** `tile 0` + wall bit (10 588 surfaces) — 3D borrows a tile from
a neighbour; today always from the same direction, one could choose the best coverage. This is not a texture error, just a missing
tile in the map.

## Turn 78 — car destruction system in the 3D model (first step)

The damage state is in the game: `Car::mDamage` (0..32001, 32001 = wreck) and `Car::mDamagedAreas` (32 bits: lamps
`FrontRightHeadlight_6`, `FrontLeftHeadlight_23`, `BottomLeftRoofLight_15`, doors `Top*Door*`). The 3D model **reads**
it and writes nothing — game logic stays untouched.

* `PortModels3DDraw::AddCar(..., float damage)` — new overloaded version, field `Instance::mDamage` (0..1).
* `frame3d.cpp`: `damage = clamp(Car::mDamage / 16000, 0, 1)` goes to the instance together with color and sprite.
* Model shader: `uniform float uDamage` — with `uDamage > 0.01` in world space (not in UV, so that
  scratches stay on the body when the car turns and don't repeat across a row of identical cars) **scratches** appear (short strokes in two directions, with exposed metal
  `albedo*0.40 + (0.24,0.23,0.21)`) and **paint dulling**
  (`albedo *= mix(1.0, 0.80, uDamage)`).
* `REG2_3D_TESTDAMAGE=0..1` + `REG2_3D_TESTMODEL=<nr auta>` — preview without wrecking a
  car. A/B on model 2: `damage 0` clean paint, `damage 0.9` — clear scratches with metal and darker paint.

**Next steps (destruction system):**
1. `mDamagedAreas` → extinguished lamps / removed roof rack (separate material for glass and lamps: today the shader
   recognizes glass only by `material.mBaseColor[3] < 0.85`).
2. Dents: slight vertex perturbation in the shader (without changing the mesh) — a dent at the impact point.
3. Smoke / sparks from a damaged engine (`mDamage` above threshold) — on the effects side, not the model.

## Turn 79 — damage: broken lamps from `mDamagedAreas`

`Car::mDamagedAreas` (BitSet32, `GetRaw()`) goes to the model instance as `Instance::mDamageBits` — again only
**read**, the game knows nothing about it.

* Model shader: `uniform float uLampBroken` — at 1 `albedo *= 0.16`, i.e. glass and lens go dark.
* Which material is a lamp: **by name** (`car_lamp`, `car_lamp_rear` — that's how `tools/cars/cars.py` writes them) and
  by transparency from the file (`mBaseColor[3] < 0.85`). Transparency alone was too little — the test car model
  has no material with alpha, so the first version did nothing; names solved it.
* Bits: `FrontRightHeadlight_6` (1<<6), `FrontLeftHeadlight_23` (1<<23), `BottomLeftRoofLight_15` (1<<15).
* `REG2_3D_TESTLAMPS=0x800040` + `REG2_3D_TESTDAMAGE` — preview without wrecking a car. A/B: the clean left one has bright
  front lamp strips, the right one (bits 6 and 23) has them dark.

**Next:** dents in the shader (vertex perturbation without changing the mesh) and smoke from a damaged engine.

## Turn 80 — cars: lamps and bumpers in the body, different cabin (regeneration of all 79)

`tools/cars/cars.py`, all `car_NNN.glb` regenerated (79 units, plan IoU min 0.871, mean 0.936):

* **Lamps set into the nose.** The lamp box previously stood 8 mm *before* the end of the body (and
  the body narrows at the ends), so from any other angle it looked like a hanging strip. Now the lamp
  is set into the end of the hull (`z = ±(L/2 − 0.004)`, thickness 0.020 — a third inside) and its
  width is limited to the **end** width of the body (`end_half * 0.80`), not the full width of the car.
* **Bumpers from the end of the body, not a board in front of it.** They were 2 % wider than the end
  and stood in front of it. Now: width = hull end × 0.99, set into the body (half thickness inside),
  two levels (bar + strip) and a license plate / blank recessed into the bumper (`z = ±(L/2 − 0.018)`).
* **Cabin**: flat roof in the middle (t 0.30–0.70), front and rear windows **equally inclined** to the
  beltline (`sin`, 6 stations instead of 4), and the cabin narrows towards the top (0.94 in the
  middle, 0.90 at the ends) — previously it ran just as wide as the hull, which turned every car into a van.
* Preview:
  `tools/models/modelsheet.py --models "GTA2 DATA/addons/models" --out /tmp/mview --only 2 --cars dumped/cars.json` (sheet of 12 views per model: front/rear/sides/top/bottom/oblique).
* The game loads the new models: `[models3d] 90 models, 103703 triangles, 0 failed`.

**Still to do (for the next turns):**

1. **Texturing from sprites** — the plan (roof/hood) already samples the car's sprite (`mPlanKey`), but the sides are flat
   paint; need to take stripes, intakes, trim strips and windows from the sprites and apply them as separate materials/strips on
   the body, so that at first glance you can see what you're getting into.
2. **Wheels in wheel arches** — dark "wedges" above the tires still look like glued-on blocks; wheel arches should be
   a cut-out in the hull.
3. Cabin: A/C pillars as a separate material (today only the B pillar), mirrors on a stalk.

## Turn 81 — cars: hull and cabin cross-section, wheel arch attempt (in progress: research)

* `loft(..., top_scale)` — the cross-section is no longer the same for everything: **the hull stands almost vertical (0.94)**,
  like 1950s–60s bodies, and **the cabin narrows towards the roof (0.78)** — this gives both a shoulder/beltline and raked windows without
  separate geometry.
* Wheel arch: I tried a ring (wheel of radius 1.14 R, 12 sides, dark) — **reverted**: a ring larger than the tire
  reads like a black balloon covering the wheel. What remains is a cut-out in the hull (`station_half_width` narrows
  it at the axles) + just the wheel.
* 79 cars regenerated, plan IoU min 0.870, mean 0.936.

**In progress:** research (agent `research`) on the proportions of 1950s–60s cars, cross-sections, wheel arches and pillars — results
are to go in as numbers into `cars.py` (hood/cabin/trunk proportions, beltline height, wheel arch radius,
A/C pillars, fins) in the next step.

### Research: what the 1950s–60s car generator should look like (result of the `research` agent)

Numbers (1957 Bel Air: 5.08 × 1.88 × 1.52 m, wheelbase 2.92 m = 57.5 % L):

* **Three volumes**: hood 28–32 %, cabin 36–40 %, trunk 28–32 % of length; flat roof 25–30 % L.
* **Beltline** 0.64–0.66 H (≈1.0 m); **cabin** 33–36 % H (higher in the early 50s).
* **Window** 40–50° from vertical; **tumblehome**: roof 0.72–0.80 body width.
* **Overhangs**: front 18–19 %, rear 24–25 %.
* **Cross-section** 12–20 points: floor; sill undercut 8–10 % half-width; max width at 0.45–0.55 H;
  **shoulder crease** 2–4 cm at 0.64 H; windows enter the roof; **roof crown** +2–4 cm.
  Superellipse with exponent 2.5–3 = soft crown, 6+ = hard shoulder.
* **Wheel arches**: semicircle at the axle, radius **1.10–1.20 × R tire** (40–70 mm clearance at the top), 5–7 sides;
  at runtime skip the side quads at `axis ± R`, add a wheel arch ring and recess 6–10 cm into a dark wheel well.
* **Cabin**: A pillar 40–50°, B thin or absent (hardtop), C wide in a sedan; window 1–3 cm deep,
  frame 2–3 cm; drip rail 1–2 cm; roof crown 2–5 cm.
* **Period details**: fins — rear fender rises 5–15 cm to a sharp edge; chrome strip 1–2 cm at
  0.45–0.55 H; two-tone paint split at the belt/strip with a chrome divider (from 1955–56).
* **Sprite → mesh**: two projection planes — **plan** from the top sprite `(z,x)`, **side** from colors at
  silhouette edges `(z,y)` plus a dark window band; blending by normal: `wUp = Ny⁴`,
  `wSide = |Nx|⁴ + 0.4|Nz|⁴`.

Sources: [Carfolio – Bel Air](https://www.carfolio.com/chevrolet-bel-air-sedan-309232),
[Wikipedia – Car body configurations](https://en.wikipedia.org/wiki/Car_body_configurations),
[Indie Auto – greenhouse evolution](https://www.indieauto.org/2025/01/28/how-the-greenhouse-on-us-cars-has-evolved-from-the-late-40s-to-present),
[Ate Up With Motor – design terms](https://ateupwithmotor.com/terms-technology-definitions/automotive-design-terms),
[80 Level – wheel arches](https://80.lv/articles/this-blender-tools-lets-you-create-perfect-wheel-arches),
[vehicle loft contract (reference)](https://raw.githubusercontent.com/scottstts/Threejs-Awesome-Graphics-Agent-Skills/HEAD/skills/threejs-procedural-geometry/references/vehicle-loft-and-projector-contract.md).

### What went in this turn (Turn 81 cont.)

* `belt` 0.56 → **0.65** of height (cabin = top 1/3, as in the era).
* **Three volumes**: cabin length pulled to **0.36–0.40 L** around the center from the car table (previously it could come out
  20 % or 55 %); front overhang ≥ 0.18 L, rear ≥ 0.19 L.
* `top_scale`: hull **0.94** (almost vertical sides), cabin **0.78** (tumblehome ≈ 0.76 body width).
* 79 cars regenerated: plan IoU min 0.868, mean 0.936; 1132 triangles per car (was 1180).

**Next step (from the numbers above):** skipping side quads at `axis ± R` + a 6–10 cm wheel well (a real
wheel arch), roof crown 2–5 cm and shoulder crease 2–4 cm in `rounded_section`, A/C pillars, chrome strip,
fins, and finally a two-plane side projector from the sprite (formula for `wUp/wSide` above) — this is the part
that will make the cars look like "what I got into".

### Turn 82 — body cross-section in period proportions

`rounded_section` (numbers from the research, see above):

* **sill undercut** — floor narrowed to 0.90 half-width (`sill`), side goes out to full width at
  0.28 of the section height (max width ≈ 0.5 H of the body) and comes back under the roof;
* **roof crown** — arc with 6 segments instead of 4 (soft crown ~2–4 cm);
* floor as one quad (two 0.72 points removed) — fewer triangles, no flat "step" under the car.

Effect: 79 cars regenerated, plan IoU min 0.868 / mean 0.936, 1308 triangles (was 1132 — arc segments added).
Front/rear view is now rounded (crown + undercut), not rectangular.

**Next step:** skipping side quads at `axis ± R` with a 6–10 cm well (real wheel arch — numbers:
radius 1.10–1.20 R, 5–7 sides), then A/C pillars, chrome strip and fins.

### Turn 83 — real wheel arches (cut-out in the hull + wheel well)

* `loft(..., arches=[(z_os, y, promien), ...])` — **side** quads (`|n x| > 0.55`) within the wheel arch radius
  around the axle are **skipped**; the upper part of the side above the wheel stays. Radius 1.15 × tire radius (research: 1.10–1.20).
* Behind the wheel a dark **wheel well panel** (`box` 0.012 thick, recessed ~half a tire deep, 2.15 × 2.30 radius) —
  the cut-out reads as a fender with a wheel well, not as a hole in the middle of the car.
* Plan IoU holds (min 0.868, mean 0.936), 1208 triangles per car.

**Next step:** A/C pillars in paint, chrome strip at 0.45–0.55 H, rear fins, then side projector from the sprite.

### Turn 84 — cleanup in the car generator (from external AI review)

1. **Shared module `tools/atlas/atlas.py`** — `PIXELS_PER_CELL`, `art_box()`, `load_atlas()` moved out from
   `cars.py`; `spritescan.py` no longer imports the generator (the inverted dependency is gone).
   `regen_cars` keeps the `art_box`/`load_atlas` aliases, so the rest of the code is unchanged.
2. **`BodyProportions` (dataclass) + `PROPORTIONS`** — all body proportions in one place with description
   and research numbers: `belt_ratio 0.65`, `cabin_min/max 0.36/0.40`, `overhang_front/rear 0.18/0.19`,
   `tub_top_scale 0.94`, `cabin_top_scale 0.78` (tumblehome), `cabin_height_ratio 0.93`, `tub_narrow 0.90`,
   `arch_radius 1.15`, `base_clearance 0.025`, `height_per_width 0.80` (+min/max). Magic numbers from `build_car`
   are gone.

**Check:** `--check` before and after the refactor **identical to the digit** for all 79 cars
(min IoU 0.868, mean 0.935) — the refactor changed nothing in geometry.

**Left from the review (to do):**

1. Splitting `build_car` (~150 lines) into `build_tub`, `build_greenhouse`, `add_lamps`, `add_bumpers`,
   `add_wheels`, `add_details`.
2. Wheel arches: `continue` in `loft` leaves an open topology — make real holes (a wheel arch ring
   closing the cut-out).
3. `sprite_parts`: validation of `front_window`/`rear_window` against the silhouette, adaptive `k` in k-means,
   better fallback for vans/pick-ups.
4. Tests: `rounded_section`/`loft` (closed mesh, normals outward), materials (roof != glass, tires = TYRE),
   triangle range 400–1200, IoU snapshots for 4 car types.
5. Type hints (`from __future__ import annotations`) in both files.
6. `multiprocessing.Pool` when generating the whole list (cars are independent).

### Turn 85 — closed wheel arches (well sleeve)

From the review, point 2: `continue` in `loft` cut the side, but left an open edge (the hole was covered only by
the panel). Now behind each wheel there is a **well sleeve**: a cylinder of wheel arch radius (`arch_radius = 1.15 R`), 12 sides,
recessed 0.30 of tire width deep and reaching to half its width — the cut-out is closed and reads
like a fender with a wheel well, and the tire stays visible (the first attempt with a ring *in front of* the wheel covered it).
1400 triangles per car, plan IoU 0.981 for the test car, 79 cars regenerated.

### Turn 86 — A and C pillars on the cabin

`glass_material` painted only the B pillar (0.56 of cabin length) in paint — the window was one canvas of glass from the beltline to
the roof and the cabin read like a bubble. Added **A pillar** (band 0.07 of cabin length from the front, ±0.022 L) and
**C pillar** (0.10 from the rear, ±0.030 L — wider, as in a 1950s sedan). All in `glass_material`, the rest unchanged.
79 cars regenerated, IoU unchanged (min 0.868, mean 0.935).

### Turn 87 — splitting `build_car`: `build_greenhouse`

First step from review point 1: the cabin block (windows, roof, A/B/C pillars, `glass_material`) moved out of `build_car`
into a nested function `build_greenhouse()`, called as `cabin_width, cabin_top = build_greenhouse()`.
Behavior identical (same triangle numbers and IoU: car 082 — 1408 tri, IoU 0.956; 79 cars min 0.868 / mean
0.935). Next blocks to extract: lamps, bumpers, details (strip, handles, mirrors), wheels.

### Turn 88 — `build_car` split into blocks (end of review point 1)

`build_car` is now only assembling parts; each part has its own function (nested, because it uses numbers
computed once per car):

| function | what it does |
|---|---|
| `build_greenhouse()` | cabin: windows, roof, A/B/C pillars, material `fallback` |
| `add_lamps()` | lamps from sprite glints (or two at the end), set into the nose |
| `add_bumpers()` | bumpers from the body's end ring, plates, blank |
| `add_details()` | belt strip, handles, mirrors |
| `add_wheels()` | wheels in wheel arches + well sleeve, returns radius |

**Verification:** `--check` **identical to the digit** with the turn 87 reference (79 cars, same triangle numbers and
IoU — car 082: 1408 tri / 0.956, min 0.868 / mean 0.935). Models regenerated.

### Turn 89 — chrome strip along the side (period details)

In `add_details()` a **chrome strip** was added at 0.50 of side height (`base + (belt-base)*0.50`, material `CHROME`,
thickness 0.006, length 0.78 L) — at the widest section (`max(smoothed) * tub_narrow`). Research: a 1–2 cm strip
at 0.45–0.55 H is the detail that turns a flat side into a 1950s body.
79 cars regenerated; plan IoU min 0.870 / mean 0.939 (was 0.868 / 0.935), 1424 triangles per car.

### Turn 90 — rear fins

In `add_details()`: a wedge on each rear fender edge — two side triangles + an inclined top per side,
material `PAINT`. Research: rear fender rises 5–15 cm to a sharp edge (here `rise = 0.12 H`, starting 0.26 L
before the end). **The first version started from the beltline (`belt`) and the fins hung over the trunk** — now they start
from the hull's own top in the rear station (`tub_top(1.0)`), so they sit on the trunk lid.
79 cars regenerated, ~1432 triangles per car.

### Turn 91 — roof rule: height **and** normal

From the review (point "roof material counted only by height"): `glass_material` additionally checks
`n[1] > 0.55` — a wall with an upward normal is roof, regardless of the height at which it was cut.
With a very rounded roof, walls just below the height line previously came out as glass.
79 cars regenerated; limousine preview (car 011, 2.0 cells): 1480 tri, 9 materials.

### Turn 92 — step 1/2 towards Blender: `--dump-spec` (car spec without geometry)

`cars.py --dump-spec <katalog>` saves `car_spec_NNN.json`: everything measured from the sprite, without a single
triangle — `sprite`, `size_px` / `art_px` / `cells_per_px`, `table` (`front_window`, `rear_window`,
`front_wheel`, `rear_wheel`), `station_half_widths_px` (15 sections), `wheels`, `lamp_front`, `lamp_rear`.
This is the input for the Blender builder (art stays in the atlas — the builder takes it by `sprite`).

Checked on car 002: 4 wheels, 1 front lamp, 2 rear; width band 0.177…0.203 cells in the first stations;
`sprite 2`, art 74×128 px. `--dump-spec` does not write GLB (0 files), so it doesn't touch models.

**Next step:** `tools/models/blender/build_car.py` — bmesh from the spec (bridge profiles → wheel arches by boolean → wheels,
lamps, strips; UV on the sprite plan) + mid-poly stack per the skill (Bevel + Weighted Normal), GLB export.

### Turn 93 — first car builder in Blender (`tools/models/blender/build_car.py`)

    blender -b --factory-startup --python tools/models/blender/build_car.py -- car_spec_002.json out.glb

What it does (prototype, checked on car 002 — 222 walls, GLB 57 kB):

* reads `car_spec_NNN.json` from `cars.py --dump-spec` (measurements only, no geometry),
* **hull**: `bmesh` bridges 12-point cross-sections through 15 silhouette stations from the sprite; the cross-section has a sill
  undercut (0.90), a full side in the middle and narrowing towards the roof — the same proportions as in `BodyProportions`,
* **cabin**: 6 stations from `front_window`/`rear_window` of the table, roof 0..30 % and 70..100 % inclined with `sin`,
* wheels: 12-sided cylinders on axles from the sprite's `wheels`,
* materials by names the renderer already knows (`car_paint`, `car_trim`), smooth walls,
* **mid-poly stack from the skill**: Bevel (angle 30°, clamp, harden_normals) + Weighted Normal (FACE_AREA, keep_sharp),
* axes: front = Blender +Y, up = +Z (exporter gives glTF: front −Z, up +Y — as the game reads).

**What's still missing (next turns):** UV on the sprite plan (material with `car_glass/car_lamp/...` and atlas), wheel arches
by boolean (cutters collection), lamps/chrome strip/fins, and hooking the output into `index.json` instead of
`cars.py`. For now `build_car.py` is a parallel path, not a replacement for the generator.

### Turn 94 — sprite upscaler: Real-ESRGAN x4 (ONNX, local venv)

* `tools/.venv-upscale` (Python 3.14, local): `onnxruntime 1.32.0`, `numpy`, `pillow`. `realesrgan-ncnn-py`
  via pipx **does not install** — no wheels for `cp314` (the system has only Python 3.14).
* Model: `assets/upscale/RealESRGAN_x4plus_anime_6B.onnx` (9 024 810 B, sha256 `d1b82f79…`, BSD-3-Clause,
  opset 17, input `input` [1,3,H,W] float32 0..1, output `output` [1,3,4H,4W]).
  **Not in `assets/models/`** — game models live there and go into `addons`.
* `tools/upscale_sprites.py` — reads the atlas (`car_atlas.load_atlas`), upscales 4× and saves
  `assets/upscaled/sprite_NNN.png` (alpha transferred by a separate resize — the net is 3-channel). Run
  from the venv interpreter: `tools/.venv-upscale/bin/python tools/upscale_sprites.py --only 2` — 74×128 px →
  296×512 in ~1 s on CPU.
* Preview of sprite 002 after upscale: the window strip, hood line and wheel arch outline are visible — material for `sprite_parts`
  to extract details into `car_spec.json`.

**Next step:** `spritescan.py` reads `assets/upscaled/` (if the file exists) instead of the original, so
stripes/windows/intakes are measured at 4×; then `car_spec.json` → `tools/models/blender/build_car.py`.

### Turn 95 — measurement on 4x sprites: `--upscaled` switch (off by default)

`cars.py --dump-spec <katalog> --upscaled` measures the **upscaled** sprite (`assets/upscaled/sprite_NNN.png`),
scaling the offsets from the car table (`w/h/front_window/rear_window/front_wheel/rear_wheel`) by the same
factor along the way — all measurements stay in cells, only the resolution seen by the analysis changes
(e.g. 74×128 → 296×512, factor 4).

**Important:** `sprite_parts` **is not yet calibrated** for the net output: on the upscaled sprite 002 it finds
**2 wheels of 4** and **0 lamps** (on the original: 4 wheels, 1 front lamp + 2 rear). The detector thresholds pixel-art colors, and the net smooths edges and blurs lamp glints. That's why the mode is **behind the `--upscaled`
flag**, the default path (original art) is
unchanged.

**Next step:** shift the detector thresholds (wheels and lamps) to 4× — e.g. count a glint as a local luminance maximum
with a relative threshold instead of an absolute one — then `--upscaled` will give the same wheels/lamps, but with a more accurate boundary; then stripes and windows from the upscale into
`car_spec.json`.

### Turn 96 — detector at 4x: constants rescaled, segmentation still not

`sprite_parts.SpriteParts(art, info, scale)` — constants computed in pixels scale with the art
size ("edge contact" radius 2 px → 2·scale, closing hole size 24 px → 24·scale², min lamp blob 4 px →
4·scale²), and `regen_cars --upscaled` passes `scale = factor` (4). Result: **still 2 wheels of 4
and 0 lamps** on sprite 002 from the net. So it wasn't about pixel constants — at 4× k-means
divides the smoothed colors differently (more intermediate shades, the lamp glint stops being a separate
cluster, the tire merges with the shadow). Need to change the **role segmentation** itself
(dark/bright/paint) to features resistant to blur: local contrast / maximum gradient instead of a cluster
luminance threshold, and edge closing by morphology. That's the next step; `--upscaled` stays off.

### Turn 97 — `--upscaled` with safe fallback

Until the detector is adapted to the smoothed 4×, `--dump-spec --upscaled` computes parts **twice**:
on the upscaled art and on the original, and takes the 4× result **only if it finds at least as many**
(wheels + lamps) as the original; otherwise it falls back to the original (and to its resolution in the spec).
Checked on car 002: `--upscaled` → art [74,128], 4 wheels, 1+2 lamps (so the fallback worked);
without the flag — no change.

### Turn 98 — roles at 4x: wheels are back, lamps not yet

`_segment` with `scale > 1` doesn't trust k-means clusters (on a smoothed image they divide gradients, not parts),
and computes the roles directly from luminance relative to paint: `dark = lum < paint_lum*0.72`, `bright = lum > paint_lum*1.35`.

Result on sprite 002 (4×): **wheels 2 → 4** (fixed ✓), lamps: front 0, rear 1 (original: 1 and 2)
— glint detection is still missing (at 4× a blurred glint no longer has the sharp boundary
`w >= h*0.6` / `h <= 0.20 L`, and the threshold `1.35 × paint_lum` catches too much chrome at once).
`--dump-spec --upscaled` still falls back to the original (4 wheels, 1+2 lamps) — the fallback works.

### Turn 99 — lamps at 4x: attempt and result (still 0+1)

In `_find_lamps` with `scale > 1` the brightness threshold went down to `1.20 × paint_lum`, and the shape test relaxed
(`h <= 0.28 L`, `w >= 0.35 h`). Result on 002: **still 0 front lamps, 1 rear** (original: 1 + 2).
Reason: at 1.20 the glint merges with the brightening of the hood (one large bright region → rejected on `h`), and at 1.35
only chrome remains. So raising the threshold alone is not enough — need to **split bright regions into
sub-glints** (watershed / local maxima with radius) and only then classify. The fallback to the original
in `--upscaled` is still active, so the spec result is correct (4 wheels, 1+2 lamps).

### Turn 100 — splitting bright regions under 4x (lamps: 2+1 instead of 0+1)

`_find_lamps` with `scale > 1`: if a bright region is too tall (`h > 0.28 L`), it stops being rejected —
it computes its row profile and splits into bands around **local maxima** (band ±0.02 L), and each band
goes through the shape test separately. Result for 002: **2 lamps front, 1 rear** (original: 1 and 2). Wheels: 4 = 4.

So the direction is right, but the lamp count does not match (front one too many, rear one too few) —
the bands catch the chrome next to the lamp. The reverse run in `--dump-spec --upscaled` compares the **sum** of wheels+lamps (here equal: 7 = 7),
so the 4× spec is already in use. This does not touch the models in the game (those are still built by `regen_cars` from the original art),
but before switching to Blender the bands have to be tightened (e.g. maxima with a minimum gap of 0.05 L and a
brightness threshold computed locally within the band).

### Turn 101 — lamp positions from game deltas (`PortLights::LampPixel`)

From the hint: reG2 draws the car's lights from **sprite deltas** (delta 6 = glowing headlight; `Car::SetHeadlightDeltas`
sets bit 6 and 23). The same delta gives the **lamp centre in sprite pixels** — without brightness thresholds and without
the upscaler.

* `port/src/lights.hpp/.cpp`: new `bool PortLights::LampPixel(s32 spriteIdx, u8 delta, bool mirrored, s8& px, s8& py)`
  — wraps `FindLampCentre` on the delta (with `GetSpriteTrueIndex(car_2, sprite)`), defined outside the anonymous namespace
  (otherwise the linker does not see the symbol).
* `DumpCarInfo` (`REG2_3D_CARDBG`): `cars.json` gained `"lamp_px": [[found, px, py], [found, px, py]]` for both
  headlight sides.
* Result: `[render3d] car info: 83 cars written`, in `dumped/cars.json` (old copy as `cars.json.bak`).
  Car 002: `[[1, 11, 30], [1, -13, 30]]` — two headlights ±11 px from the centre, 30 px towards the front.
  **61 of 79 cars** have a lamp pixel detected from the delta (the rest have no headlight delta — they keep the old detection).

Next step: `cars.py` / `build_car.py` take lamp positions from `lamp_px`, not from `sprite_parts.lamp_*`.

### Turn 102 — `lamp_px` in the car spec

`cars.py --dump-spec` adds a `lamp_px` field to `car_spec_NNN.json` from the car table (what the game printed from deltas):
`[[found, px, py], [found, px, py]]` — pixels from the sprite centre, front towards +y.
Checked: 002 `[[1,11,30],[1,-13,30]]`, 005 `[[1,11,27],[1,-12,27]]`, 011 `[[1,12,62],[1,-14,62]]`
(the longer the car, the further from the centre — 62 px at 2.0 cells).

**Next step:** `tools/models/blender/build_car.py` places lamps from `lamp_px` (two flat coils/boxes sunk into the nose
and tail) instead of any image-based detection — and only then are the lamps in the model exactly where the game draws
the light cones.

### Turn 103 — lamps in the Blender builder from `lamp_px`

`tools/models/blender/build_car.py` now places a headlight on each side for which the game delta has `[found, px, py]`:
a cuboid at `(px/64, py/64, 0.86·belt)` with dimensions `(0.16·width, 0.05·width, 0.05·height)`, material
`car_lamp` (the name the renderer already switches off on `uLampBroken`). Without any brightness threshold — these are the same pixels
on which top-down draws the light cones.
Run: `blender -b … build_car.py -- car_spec_002.json out.glb` → GLB 60 616 B (was 57 320 — lamps added).

### Turn 104 — windows in the Blender builder (`car_glass`)

`tools/models/blender/build_car.py` splits the material by which part of the bmesh a wall comes from: the body wall counter
(`tub_faces`) before building the cabin and `cabin_end` after it. Walls in that range with a side-facing normal
(`-0.35 < n.z < 0.55`) get the **`car_glass`** material (a name known to the renderer), the cabin top stays paint
(`car_paint`), the bottom and floor — `car_trim`. GLB 62 156 B (was 60 616 — a third material added).

### Turn 105 — tidy-up in `tools/`: names say what they do

| was | is |
|---|---|
| `car_atlas.py` | `atlas.py` (shared: `PIXELS_PER_CELL`, `art_box`, `load_atlas`) |
| `sprite_parts.py` | `spritescan.py` (sprite analysis) |
| `regen_cars.py` | `cars.py` |
| `regen_peds.py` / `regen_trees.py` / `regen_lamps.py` | `peds.py` / `trees.py` / `lamps.py` |
| `render_models.py` | `modelsheet.py` (12 views + `report.json`) |

Imports and references in the documentation fixed (`car_atlas` → `atlas`, `sprite_parts` → `spritescan`,
`regen_cars` → `cars`). `cars.py --check`: **79 cars, IoU min 0.870 / mean 0.940** — no geometry changes
(the difference 0.939→0.940 is fins from Turn 90, not the refactor).
Unchanged: `upscale_sprites.py`, `audit_textures.py`, `audit_map3d.py`, `build_atlases.py`,
`atlas_to_rgba.py`, `rgba_to_png.py`, `tools/models/blender/*`.

**Next step:** `blender/build_ped.py` reproducing the current peds 1:1 (comparing `report.json` before/after),
then trees and lamps to Blender.

### Turn 106 — step toward Blender: `peds.py --dump-spec`

`python3 tools/models/peds.py --dump-spec assets/specs/ped_spec.json` saves the **ped numbers** without geometry:
`rest_pose` (22 bones, name → xyz), `bones`, `builds` (`number/build/girth/height_scale`:
0 → 1.00/1.00, 158 → 1.16/0.97, 316 → 1.08/1.03). This is the input for `tools/models/blender/build_ped.py`
(the body is to be built from the same primitives: capsules, loft, sphere, boxes — the same as in `peds.py`).
File in `assets/specs/` (next to `atlases`, `models`, `upscale`).

**Next step:** `tools/models/blender/build_ped.py` + comparison `modelsheet.py --only 0,158,316` before/after.

### Turn 107 — first `tools/models/blender/build_ped.py` (draft, not parity)

`blender -b --factory-startup --python tools/models/blender/build_ped.py -- assets/specs/ped_spec.json out.glb [0|1|2]`
→ GLB 64 528 B (ran without errors). What it does: reads `ped_spec.json`, for the selected build scales height
(`height_scale`) and girth (`girth`), places **a capsule for each of the 16 bone pairs** (Pelvis–Spine–Chest–Neck–Head,
arms, thighs, calves) in `bmesh`, material by names the renderer knows (`ped_body/skin/shirt/trousers/hair`),
axis: game = glTF (up +Y, front −Z) → in Blender `(x, -z, y)`, finally `recalc_face_normals`, vertex groups
with bone names, Bevel (0.006, 35°) and GLB export.

**This is not yet 1:1 parity** with `peds.py`: there are separate solids (capsules with `taper`, torso loft, head sphere,
foot boxes), and here 16 capsules. Next step: port `build_ped()` from `peds.py` primitive by primitive (reading `peds.py`
as the template) and compare `modelsheet.py --only 0,158,316` (tri/bbox/materials) — only after parity do we replace the ped
files.


### Turn 108 — peds in Blender 1:1 with `peds.py`

`tools/models/blender/build_ped.py` is no longer a draft (16 capsules): it now builds **the same model** as `peds.py` —
torso lofts (Spine/Chest/Pelvis), collar and neck, skull, jaw, maxilla, face, eyes (5 boxes per eye),
nose, mouth, ears, hair with sideburns and back of the head, belt, shoulders (deltoid + loft), forearms, hands with thumb,
legs and feet. The shared `add_face()` helps: every wall is flipped to an explicit "outward" vector, so the winding
always agrees with the geometry (the old `peds.py` had inverted tubes — modelsheet showed `inv 1932`).

**Rig:** `peds.py --dump-spec` now also writes `parents`, and `build_ped.py` builds an **armature** (22 bones named from
the rig, vertical, roll 0, parent from `parents`), vertex groups per bone and exports the skin (`skins[0]`, 22 joints,
`inverseBindMatrices`, `JOINTS_0/WEIGHTS_0` in 6 primitives — identical rest transforms and IBM as in the
`peds.py` files). A vertical bone with roll 0 has local X axis = the model's left-right axis, which is what `JointAnim` expects.

**Measurement (`modelsheet`, build 0):** 2116 tris (was 2156 — 40 degenerate triangles on the poles of the shoulder
spheres disappeared), 0 degenerate, `inv 2` (was 1932), size 0.158×0.397×0.116 identical, materials
shirt 544 / skin 828 / hair 308 / pants 364 / shoes 48 / eye 24 (same as before minus duplicated slivers), 6
materials with `ped_eye` 0.84/0.84/0.80. **In the game:** screenshot `REG2_3D_TESTMODEL=84 REG2_3D_TESTWALK=1.2` looks the same
as with the old file; `[models3d] 90 models, 0 failed`.

### Turn 109 — cars in Blender: full model instead of a draft

`tools/models/blender/build_car.py` rewritten from the previous draft (tube + cabin + cylinders) into a **complete** port
of `cars.py`: 15-station body loft (`rounded_section`, wheel arch cut-outs), floor, greenhouse with 6 stations and
materials (roof/pillars/windows), wheels + arch liners, lamps (front from `lamp_px`, rear from sprite blobs), bumpers,
plates and grille, fins, chrome strip, sill strip, door handles, mirrors, plan UV (exact: error < 1e-7
relative to the `cars.py` formula, `uv_spread` in each of the 79 cars). `cars.py --dump-spec` adds `canvas_px` and `art_rect`.

While at it, two bugs that only surfaced because I wrote a wall-direction verification:

1. **The "outward" test compared a normal in Blender space with a vector in model space.** The rotation
   `(x,y,z)→(x,−z,y)` preserves the dot-product sign only when both vectors are rotated — before, I rotated
   only the normal. Effect: some walls (those with a ±Y normal in the model) had a zero test and random winding. Now
   `add_face()` converts `outward` itself; check: 0 inconsistent edges in trees/bushes, in cars only
   edges of open arches.
2. **`wheel()` in `cars.py` had the sides of the left wheel swapped** (`inner/outer` by x coordinate): the left wheel
   had its hub on the inside and inverted wall normals. In Blender `outboard = x + sign·w/2`.

Also removed a duplicated section point (`(-half_width, y_top - r)` appears twice in the arc loop) — that was what gave
12 degenerate quads along the left side. Result: **79 cars, IoU min 0.871 / mean 0.939** (the same as
`cars.py --check`: 0.870/0.940), 1376–1480 tris, **0 degenerate**, 9 materials. Installed in `assets/models`
and `addons/models` (`[models3d] 90 models, 121919 triangles, 0 failed`); screenshot in the game with `REG2_3D_TESTMODEL=4
REG2_3D_TESTSKIN=2` shows the Sprite on the roof and bonnet (plan UV) and headlights on the nose.

### Turn 110 — trees, bushes and street lamps in Blender + a single driver

- `tools/models/blender/build_tree.py` — `tree_0/1/2`, `bush_0/1` (trunk pipe with frame, leaf clumps with jitter, fir cones,
  palm leaves); dimensions identical to `trees.py`, 0 degenerate and 0 inconsistent edges.
- `tools/models/blender/build_lamp.py` — `lamp_0/1`, `LampMetal` + `LampLens` (alpha 0.8 → `alphaMode: BLEND` in GLB), post
  with closed caps.
- **`tools/models/build_models.py`** — a single driver: `peds.py --dump-spec`, `cars.py --dump-spec`, then 89 Blender builds
  in parallel (`build_ped.py`, `build_car.py`, `build_tree.py`, `build_lamp.py`) into `assets/models`
  (6–7 s on this machine).
- Removed `tools/trees.py` and `tools/lamps.py` — their shapes are in the Blender builders; `cars.py` and `peds.py`
  remain (spec + IoU measurement; `cars.py --check` runs after `build_car` anyway).
- `README-3D.md`: the "Assety 3D" and "Modele aut" sections now describe the Blender pipeline + `build_models.py`.

### Turn 111 — ped heads, vehicle types (83 cars from real types)

**Peds — mismatched heads.** `tools/models/build_models.py` passed the ped number (0, 158, 316) to `build_ped.py` as the build
index: `skull_r = 0.0325 * (1 + 0.03 * build)` grew with the sprite number (0.396 / 0.722 instead of 0.16), and
`info` fell back to build 0. The driver now has `for build_index, number in ((0,"000"),(1,"158"),(2,"316"))`,
the `--only` filter scans all job arguments, and `build_ped.py` throws an exception on an unknown build. The three peds
again have reference dimensions (0.158×0.397×0.116 / 0.164×0.387×0.135 / 0.161×0.407×0.125).

**Vehicle types.** `tools/cars/vehicle_types.py`: model id → (name from `nyc.gci`, `kind`, `style`), 83 entries.
`kind`: car/sports/compact/limo/wreck/van/bus/apc/buggy/train/truck/tow/pickup/tractor/trailer/tank;
`style`: saloon, coupe, convertible, race, roadster, muscle, hatch, bug, jeep, micro, limo, van, hotdog,
hotdog_noprop, icecream, bank, swat, medicar, tv, box, fire, garbage, pickup, tractor, tanker, container,
transporter, tank, apc, buggy, loco, coach, flatbed, boxcar, wreck, taxi, police.

- `frame3d.cpp DumpCarInfo`: loop `0..86` (was `get_number_of_cars()` = 83) — the records 83–86 pulled in
  (Furore GT, Special Agent Car, Hot Dog Dummy 4, Karma Bus), `dumped/cars.json` has 83 entries.
- `cars.py --dump-spec` adds `name`, `type`, `style`; `assets/models/index.json` +4 entries.
- `tools/models/blender/build_car.py` rewritten around types: `build_threebox` (car/sports/compact/limo/wreck), `build_onebox`
  (van/bus/apc/buggy/train/tractor), `build_cabbox` (truck/tow/pickup/wreck), `build_trailer`
  (container/tanker/transporter), `build_tank`; shared `add_lamps`, `add_simple_bumpers`, `add_wheels`,
  `add_roof_extras` (hot dog bun+sausage, ice cream, taxi sign, police/medic/swat lightbar, fire ladder,
  garbage truck, tractor fifth wheel, train couplings, tank turret+MG+tracks). Lofts carry a section "band", so
  the windows of one-box bodies are a material band, not a separate box. All 83 cars rebuilt from
  Blender: IoU min 0.831 (Fire Truck), mean 0.931, 452–1480 tris, 0 degenerate, `uv_spread` true everywhere.
  Game: `[models3d] 94 models, 112641 triangles, 0 failed`.

### Turn 112 — map: ramps, road under the viaduct, undersides, no phantom walls

TPP screenshots showed three classes of holes, all from the same cause: the GTA2 map stores only those walls that
the game's isometric camera sees, and its renderer additionally culls them. Every fix applies only to faces that
**have collision / a face word in the map** — a wall without a word in the map is a "phantom wall" (no collision, just blocks
the view, e.g. the entry under a viaduct).

- **Ramps (gradient slope).** `world3d_bake.cpp` reads `gGmpSlopes[idx]` (direction, `mZposLower`, `mZposHigher`) and
  computes the surface height at the 4 cell corners (`cornerH[2][2]`); the ramp side wall is a trapezoid between `z0`
  and that height (with UV skew `v = 63.5 - h*63`, as in `MapRenderer::DrawLeftSide`). Base cells without height
  are skipped, a zero-area triangle is not emitted. A ramp wall with its own `wall` word is built also
  when the neighbour has a ramp with `mLid` (before, `solidAt` ate it — hence black triangles above ramps).
- **Road under the viaduct.** A lid without a tile (`mLid != 0`, `tile_idx == 0`) under another block (`covered` — an
  overpass deck stands above it) now borrows a tile from a neighbour, and when the block has `mArrows` (road), it first looks for a neighbour
  with traffic (so as not to borrow a pavement). This is how 4 road cells under the railway track got filled (x115–118, y177–180,
  level 1, `mLid=0x400`) — before, a black hole "under the bridge over the road". Raised `lidsBorrowed`: 31 → 655.
- **Kerb next to a ramp.** `RoadCell()` returns `false` when any neighbour (same level or 1 higher) has
  a non-flat slope: lowering the road by `kKerbDrop` (0.03) next to a ramp end opened a 3 cm gap along
  the ramp–road junction. `kerb: 31910 road triangles` (was 340-something).
- **Undersides.** A block with a roof under which the cell below has no surface (air) gets
  an underside at `z = level`, facing down (`(0,0,0)→(0,1,0)→(1,1,0)`), from its own lid / neighbour's / fallback — but
  **only** when at the level below at least 2 of 4 neighbours have a floor (a span over a street); interiors of empty
  buildings are not visible from below anyway, so they do not bloat (5.9k tris instead of 68k).
- **Phantom walls — removed.** The attempt to synthesise walls on sides without a word in the map (`shell walls`) covered
  the road under the viaduct with brick ("you covered the road with a texture, and there is no collision there"). Reverted: we count only walls
  whose `wall` word is in the block (or a ramp trapezoid when the block has the word — because that is what gives the wall collision).
- **Underside borrowed by a ramp neighbour.** If a block with a `wall` word stands next to a ramp (the neighbour has `mLid`
  and a gradient), the wall **is** built (there is open air above the ramp surface) — this fixed a black
  triangle at the corner by the ramp (x≈108, y≈175).
- Numbers after the changes (`bil.gmp`, Industrial): `world baked: 349760 triangles, 890 tiles`, `solid cells with no
  geometry: 97 (0 with a painted lid)`, `faces rebuilt: 69379` (62k walls, 1.3k lids), `undersides: 5960`.
- New switch `REG2_3D_BLOCKDUMP=<csv>` (in `world3d_bake.cpp`) — a dump of `x,y,level,lid,left,right,top,bottom,
  arrows,slope` for each non-empty block; the whole ramp/viaduct analysis rests on it (`/tmp/blocks_industrial.csv`).

**Epic GTA2 Map Editor (what is worth implementing).** The editor (closed-source, VC++/OpenGL, 0.6.6602 Beta) exports
`.ply` (+ `_flats.ply`) / COLLADA `.dae` + atlas `.tga` (not OBJ). It iterates over all 256×256×8 blocks and 5 face
words, and takes the shapes of ramps/diagonals/"partials" from a 68×5 table (coordinates normalised to
[-0.5, 0.5]) instead of from the game's draw calls; it skips the same faces as GTA2 (some sides of ramps 9–40 and diagonals),
does not weld vertices, and has no undersides and no mirrors. GMP format: block 12 B (left/right/top/bottom/lid u16, arrows u8, slope u8),
8 levels, slope: bits 0–1 ground type, bits 2–7 code (0 none, 1–8 ramps 26°, 9–40 ramps 7° (8 levels), 41–44
ramps 45°, 45–48 diagonal walls, 49–52 3/4 diagonal sides (lid 1023 → shapes 64–67), 53–61 partials, 62
reserved, 63 slope in the block above). Conclusions for us: take supplementary geometry from raw GMP words + the height
table (as we did with ramps), resolve tiles 992–1023 through the `ANIM` chunk, handle flat/transparent
faces separately.


### Turn 113 — cars: sprite from game memory projected in the renderer, not in the models

The user likes the "stretched" look of the textures from sprites, but the model must not expose anything from the original assets
outwards — so the UV mapping derived from the sprite layout must not be baked into the `.glb`.

- **`tools/models/blender/build_car.py`**: removed baking of the sprite UV (function `sprite_uv`, loop over walls);
  all `TEXCOORD_0` are now `(-1,-1)`. Materials get their own base colours (`MATERIAL_COLOURS` in
  `build_car.py`, the same as in `cars.py`: glass window, dark tyre, warm lamp, red rear).
- **`Source/3D/models3d_draw.cpp`**: sprite mapping in the shader — varyings `vLocal`/`vLocalNrm`
  (model space) and function `PlanUv(p, n)` + uniforms `uPlanRect` (u0,v0,du,dv), `uPlanSize` (width, length,
  height), `uPlanPaint` (only the `*paint*` material). `SpriteTexture()` computes the sprite's alpha bounding box at upload
  (0.75 px inset) and keeps it in `SpriteTex::mRect`; model height from mesh bounds; footprint
  `car_info.w/h / 64` from the game.
- **`Source/3D/frame3d.cpp`**: `AddCar(... planWidth, planLength)` (`w/h` from `get_car_info_4BF1F0`), the test model
  too; `ReadCarLook` computes a **fourth** colour (rear lamps — `kReddest` from the rear sprite band), `CarSlot`
  distinguishes `lamp_rear`; `Instance::mCarColours[4][3]`.
- **Missing models**: start log `car models: 83 vehicles in the table, 0 without a model` (loop over
  `car_model_enum::none`) and a one-time log `car model N has no 3D model` at runtime. Karma Bus (model 86) has
  `car_086.glb` and is drawn as a model (test `REG2_3D_TESTMODEL=84 REG2_3D_TESTSKIN=26`).
- **Verification**: 83 cars, 0 degenerate, plan IoU 0.831–0.966 (mean 0.931), `uv_spread` 0/83 (i.e.
  zero sprite layout in the files); screenshots with dynamic mapping (Karma Bus, Fire Truck) look like
  the earlier ones with baked UV.

### Turn 114 — connector floor from the ceiling, tractor, car textures, lighting from the game

**Connector floor above the ground (`world3d_bake.cpp`).** Top-down paints nothing on a ground cell whose block has no
`lid` word (0) — and such a cell is sometimes a pavement under a viaduct or in a connector (bil: strip y=160, x=111..120, level 1,
lid 0000, slope 0x03). New rule: `groundNoLid = flat block && mLid == 0 && type != AIR`; if above it (level+1..7)
there is a block with a tile, its tile goes onto that floor (`recordDressed(..., pCeiling->mLid, 5)`). Log: `3707 lidless
ground floors filled from the ceiling above (0 of them with a neighbour's tile instead)`; world 349760 → 357382
triangles. `REG2_3D_TILEDUMP` has reason 5 = ceiling. Checked in TPP (x=111..113 green roof tile, x=114..119
road tiles 2f3/2f5 — the tunnel floor is there).

**Tractor (`tools/models/blender/build_car.py`).** `build_tractor()`: long bonnet (loft), chrome grille with bars and
bumper, front fenders, cabin with windows in `extra_levels` bands (door + sleeper window), flat rear wall,
windscreen, roof lights, two stacks, chassis frame, tanks, fifth wheel, rear fenders and three axles
(front + tandem at ±0.10·length, twin tyres at the rear). Moved out of `build_onebox`. Car 63/64: 1190 tris,
plan IoU 0.905→0.914. Fire truck: ladder moved onto the body roof, IoU 0.831→0.883, length 1.94 cells.
Rebuilt `car_063`, `car_064`, `car_017` (+ `reg2_assets`).

**Car textures (`models3d_draw.cpp`).** Sprites are uploaded at 4× (Catmull-Rom, `UpscaleSprite`) with a
`GL_LINEAR` filter; new `uPlanTexel` computes a 5-tap sharpening (unsharp 0.85) + contrast/saturation 1.10 + model grain
(0.955..1.045) only on walls painted by the sprite (`planPaint`). Shader grading colour changed to
`(1.02, 0.99, 0.95)` (less cyan).

**Time of day from the game (`day_night.hpp/.cpp`, `frame3d.cpp`).** `LevelLighting` + `Lighting()`/`LightingAtHour(h)` +
`DaylightAtHour`: NOON → ambient 1/1/1, day 1, lights 0; DUSK (or network, no `gpRng`) → ambient = `sAmbient`
(maps), day 0, lights 1; cycle → the same formula and the same tint as `SetAmbient` (one formula, so top-down and 3D
cannot drift apart). `SunForState(hour, light, centre)` replaced `SunForHour`: day/dusk/night weights from
`light.mDay` (not from sun elevation), sky ambient 0.255·level / ground 0.165·level, colours: sun
{0.24,0.236,0.225}, dusk {0.20,0.155,0.11}, moon {0.056,0.064,0.079}, sky {0.46,0.53,0.64} /
{0.34,0.25,0.20} / {0.030,0.038,0.060}. Per frame: `PortDayNight::Lighting()`, hour from `PortDayNight::Hour()`
(constants: 12:00 / 18:50), log `[render3d] lighting: hour …, day …, lights …, ambient … (LIGHTING CYCLE|fixed, game
lighting N)`.

Verified on the cycle (the real registry is `~/.local/share/reG2/gta2_registry.ini`, not the copy in `GTA2 DATA`;
`day_length 15`, `day_start` set to 6/12/19/21/0, a pair of screenshots top-down + TPP at the same waypoint)
— mean V brightness (top-down / TPP): 6:00 0.208/0.223, 12:00 0.277/0.294, 19:00 0.213/0.219, 21:00 0.150/0.153,
0:00 0.150/0.159; night tint green in both (top-down 0.119/0.195/0.140, TPP 0.114/0.232/0.133). Fixed modes:
NOON 0.277/0.294, DUSK (ambient 0.1) 0.104/0.150.

**Lights come from the game, not from our own model.** `port_FrameLights()` (`Source/3D/frame_lights.hpp` + `gbh_api.cpp`)
returns `gLights[256]` — exactly the list that top-down sums in `LightSum`: map lamps (with `Light::PoolUpdate` flicker),
port lamp glows (`port_LampLight`), headlights and brake lights of cars, fire, explosions. In 3D:
`DynamicLight` got `mCeiling` and a radius (`mDirX/mDirY/mWidth/mBeam`), the `Shade` shader computes the same as `LightSum`
(linear falloff `(r−d)/r`, `below = 1 − smoothstep(ceil, ceil+0.4, z)`, beam cone + glow, `min(spots, 0.6)`),
and `frame3d.cpp` takes up to 16 lights from the list (score = range·brightness / distance) and passes them through `SmoothLights`
(which now also carry ceiling and radius). Removed: the `mpLightData` table in `frame3d.cpp` (`MapLight`,
`ReadMapLights`), own headlights/brake/reverse in 3D and multipliers `1.30`/`1.7`/min 6 — `dim` is now the light share
from `LevelLighting::mLights`. Effect: a lamp, headlight and explosion have the same colour, range and height in both views.
Measurement: 21:00 at (110,153) the game returns 0 lights (top-down is dark too), at (43,94) 7 lamps (colours 0.87/0.62/0.31,
0.19/0.24/0.85, 0.88/0.15/0.22 — the same as in top-down).

**Street lamp models removed.** `assets/models/lamp_0/1.glb` (and copies in `addons/models`), `tools/models/blender/build_lamp.py`,
the job in `tools/models/build_models.py`, `PortModels3D::FindLamp` and `lamp_` in `models3d.cpp` — deleted. The street lamp post
is a game sprite (billboard in 3D, `HideSprite` → `addBillboard`), and the light comes from the game's light list at head height
(from the map: 1.5–4.5 cells). Game: `[models3d] 92 models, 112453 triangles, 0 failed` (was 94).

**Switches:** `REG2_3D_LAMPDBG=1` now prints the frame's light list (light share, position, colour, range,
ceiling, radius) plus the first 4 from `gLights`; `REG2_3D_MAPLIGHTS=1` unchanged (the `mpLightData` table).


### Turn 115 — lighting as in the original, cars closer to sprites, damage, windows, peds

**Lighting rewritten to top-down arithmetic (`shader_common.cpp`, `pass3d.*`, `frame3d.cpp`).** `Shade()` now computes
what the 2D renderer does: **art × (level ambient + lights)**, in the colour space in which the art is drawn —
without `ToLinear`/ACES/`ToSrgb` and without "grade" (saturation mixing, `(x−0.074)·1.75`, tint). Ambient is
`LevelLighting` from the game (the same number that `port_SetAmbient` gives tiles: NOON 1/1/1, cycle 19:00 0.592/0.539/0.501,
21:00 0.095/0.098/0.106). The sun remains only as a **shape** on that light: `uShadeLo` (0.70–0.86) for a wall facing
away from the sun, `1` for one facing it, `ndl·shadow` in between, `uSunColour` = tint with brightness ≈1 (day
1.00/0.99/0.97, dusk 1.06/0.99/0.90, night 0.90/0.95/1.04). `Sun` now has `mAmbient`, `mShadeLo`, `mColour`,
`mSky`; weather scales ambient (mAmbientScale) and softens the shape (mShadeLo) instead of "multiplying the sun".

Removed all "pixel layers" overlaid on textures: relief from tile luminance (`uBump`/dFdx), wet patches on
the road (`uRoad`), grain/grass/wind (`uGrass`), grain on car paint (`grain` in `models3d_draw.cpp`). Remaining:
water (`REG2_3D_WATER`), fog and our own sun glare (specular).

**Frame lights = the game's light grid (`Source/Light.cpp`: `LightGrid::CollectLightsInArea`).** 3D takes lamps
from the same grid in which the game keeps them (the same `Light` objects: `PoolUpdate` flicker, radius, colour), in a circle
30 cells around the 3D camera, and adds to them the `port_FrameLights` list (headlights, brake lights, port lamp glow, fire,
explosions) with duplicates filtered out by position. Thanks to this, a lamp shines in 3D regardless of where the 2D camera
stands (the selftest teleports the player, so before, the list came from a different part of the map). Night measurement (110,153, 21:00):
top-down (0.062, 0.133, 0.091), 3D (0.063, 0.120, 0.088); day: 0.277/0.295 vs 0.292/0.261 (brightness/saturation).

**Cars: dimensions closer to sprites (`tools/models/blender/build_car.py`).** `TUB_NARROW` 0.90 → **0.97**; heights of
one-box vehicles and trucks lower: van 1.08→0.92, bus 1.08→0.95, apc 1.00→0.88, buggy 0.86→0.80, train/wreck
1.02–1.05→0.94, truck 1.16→1.00, tow 1.02→0.90, pickup 0.92→0.84, tractor 1.22→1.04, trailer 1.04→0.94,
tank 0.74→0.70; ice cream on the van roof 2.9·r → 1.95·r. Wheels from our own sprite measurement: radius = `ry·cells_per_px/2`
(clamped to 0.85–1.30 margin), outer tyre wall flush with the sprite outline (`plan_half − 0.45·tyre`), tanker tub
fills the plan (`min(0.47·w, 0.46·h)`). Examples: Ice-Cream Van height 0.938 → **0.733**, Hot Dog Van
0.851 → 0.741, Fire Truck 0.781 → 0.683, Box Truck 0.616 → 0.531, Bus 0.675 → 0.594 (IoU 0.906 → **0.994**).
All 83 cars: plan IoU min 0.810 (Schmidt), mean 0.928; 0 degenerate.

**Damage model (`models3d_draw.cpp`).** Vertices: `uDent` (vec4 — front-right, front-left, rear-right, rear-left)
computed from the game's `mDamagedAreas` bits (`FrontRightHeadlight_6`, `FrontLeftHeadlight_23`, `BackRightBrakeLight_5`,
`BackLeftBrakeLight_22`) × `damage`; in the VS a dent presses the mesh in along the normal within a radius ~0.8·model width
plus a ripple (sin), and with `damage > 0.3` and no bits all four corners are dented (0.55×). Fragment:
soot in large patches at `damage > 0.55`, cracked window at `damage > 0.35`, lamps off
(`uLampBroken`), scratches as before. Preview: `REG2_3D_TESTDAMAGE=0..1` (+ `REG2_3D_TESTLAMPS=0xC00060`).

**Windows (`uGlass`).** A material with "glass" in its name gets glass: dark tint + sky reflection with Schlick
fresnel (0.05 + 0.95·(1−N·V)⁴, 62 % blend), so the window is black head-on and mirror-like at an angle; it is still lit by
`Shade` (street, sun, lamps), and `uShininess=180` gives a sharp glint.

**Peds (`build_ped.py`, `models3d_draw.cpp`, `frame3d.cpp`).** `loft()` got `width`/`depth` — the cross-section in
game space, so the torso is now a ribcage (1.22 × 0.78), not a barrel; pelvis 1.16 × 0.84. Thinner limbs:
upper arm 0.018/0.0155 → 0.0145/0.0118, forearm 0.0145→0.0108, hand 0.013→0.0098, thigh 0.034→0.0285, calf
0.024→0.0185/0.0158, foot 0.028×0.026×0.044 → 0.023×0.021×0.040, smaller shoulders (0.019→0.0145) and rear hair.
Rest pose: knee slightly bent (0.07), elbow 0.18, upper arm 0.085 from the torso. **Player**: `kPlayerScale = 0.92`
(the player model smaller than the peds around), and the camera pulled back by the same ratio (`kCameraDistance = 0.63/0.92`), so
the framing (head in the centre, feet at the bottom edge) stays.

**Blood splats and tracks (`frame3d.cpp`, `IsGroundDecal`).** The blood connector (`ParticleManager::SpawnBlood`, state 39) runs
through **six** sprite frames (191–196), and only 191 was a decal — hence the splat flickered between a flat decal and a standing
billboard as it grew. Now all six are ground decals (like tyre tracks: `*_skid_*` objects).

**Switches:** `REG2_3D_TESTDIST=<cells>` — distance of the test model from the camera (default 1.6).

**What remains (top-down compliance audit):**
- **Doors and entering/exiting** — unchanged: the car model is a single mesh and the renderer has no part nodes, so
  door animation requires splitting the body into separate primitives (L/R doors, bonnet, boot) with names in the GLB and
  per-part transforms in `models3d_draw.cpp`; entering/exiting is the player moving to the door (the game already has its own
  `EnterCar`/`ExitCar` — we would only need to animate the position instead of teleporting).
- **Port's own blood effects** (`port/src/blood_effects.cpp`: footprints, splats) are drawn only in 2D via
  `pgbh_DrawQuad` — they are not visible in TPP; what is needed is the same as for the game splat: `AddFlatSprite` per marker.
- **Blood on car body** (`blood_effects.cpp` 973) — 2D; in 3D the same can be done with a patch on the paint.
- **Ped dimensions**: player 0.92, NPC 0.95–1.0 (from `ReadPedLook`); the ped model has a head slightly large relative to the torso
  (skull_r 0.0325) — next step, if the silhouette still does not sit right.

### Turn 116 — full start (intro + menu) and a separate registry for tests

The game started straight on the map because in the **port registry** (`~/.local/share/reG2/gta2_registry.ini`, per-user game folder)
there was a block from early tests:

```
[HKLM\SOFTWARE\DMA Design Ltd\GTA2\Debug]
mapname = sz:bil.gmp / scriptname = sz:bil.scr / stylename = sz:bil.sty
skip_frontend = dword:00000001
```

`bSkip_frontend` (`Source/debug.cpp`: `Debug_Setting_Exists("skip_frontend")`) cuts `bDoFrontEnd`, so the game
enters the level straight away. In the repo and in the build there is no registry — that was the state of this machine.

- The `[Debug]` block removed from `~/.local/share/reG2/gta2_registry.ini` and from the unused copy
  `GTA2 DATA/gta2_registry.ini`. Checked: a start with nothing in the environment gives `Movie C:\Movie\intro.bik`,
  `First frontend frame presented`, `Sound bank fstyle` — i.e. intro and menu.
- Tests have their **own game folder**: `/tmp/lv/game` (symlinks `data`/`player`/`test` to the per-user folder) and their own
  `gta2_registry.ini` with a `[Debug]` block; the wrapper sets `RECOMPLAUNCHER_DATA=/tmp/lv/game` (GameFolder takes
  this path in `port/setup/setup.cpp:GameFolder`). Thanks to this the headless test still enters `bil.gmp` directly,
  and a normal game launch never depends on the test state.

### Turn 118 — windows measured in sprites and window on cabin slopes

Complaint: "cabins and windows look bad, measure the pixels responsible for the windows so they can be covered with texture". Two
causes, both fixed.

**1. The window on the slope was painted.** `glass_material` in `build_car.py` returned `PAINT` for every wall with
slope `n.y > 0.55`, and the windscreen slope (38°) has `n.y ≈ 0.79` — the whole front and rear windscreen got
the bonnet/boot colour, only the flanks were glass. On top of that, **the cabin stood ~20 rows too far back**:
`build_threebox` took `front_window`/`rear_window` from the game table as cabin edges, and those are offsets of the **side**
windows (the game uses them in `Car::SpawnDamageFireEffect` to set fire near windows; compared with the art: B-Type table
15/−21 → rows 34/106, the art has a window at 10–13 and 81–86, a constant difference of ~20 rows = 10 px of the table).

**2. Window measurement (`tools/cars/spritescan.py`, `_measured_windows`).** Along the sprite's centre line (middle third
of the width, no tyres), brightness and chromaticity are computed for each row. Roof = the longest bright band
(`L ≥ 0.80·ref`, 16 % of length, 8 % from the ends); window = a band of **a different colour than the paint** (chromaticity
distance from the paint > `max(0.16; 0.55·max)`, `L < 0.90·ref`), adjacent to the roof at the front/rear (gap ≤ 6 %
of length). Chromaticity (not brightness) is what separates the window from the dark bonnet — the bonnet is the same paint
in shadow. Convertible/roadster (no bright roof, a dark cool band in the middle) → `canopy`: the whole cabin is glass,
the ends of the band are slopes. **Result: 72/83 cars measured** (4 canopy: Beamer, Minx, Arachnid, T-Rex); the rest — buses,
trains, tank, some vans — stay on the game table, because the art gives no bands there.

**3. Spec and geometry.** `cars.py --dump-spec` writes `glass: {roof, windscreen, rear_window, canopy}` and `doors`.
`build_threebox`: cabin with 11 stations (slope 0/22/50/78/100 %, roof 35/70 %, rear window slope), `y` along the curve
`0.40t + 0.60t²` (the window leaves the bonnet flat and wraps into the roof); the slope has a **floor** of length
`max(0.03·length, 0.75·cabin height)`, because the art shortens the window to 3–4 rows; station width from the local
silhouette width (0.92). Material: slopes and sides = `car_glass`, roof = `car_paint`, A/C pillars on the slope sides,
B pillar for `doors ≥ 4` in the middle between `front_window` and `rear_window` from the table. `add_roof_extras` gets
`roof_front..roof_back` (not the whole cabin).

**4. The window wears the sprite (`models3d_draw.cpp`).** `uPlanPaint` also turns on for `*glass*` materials; in the glass branch
`albedo = mix(albedo, uColour, 0.55)` before the fresnel — the window reads its own window pixels from the sprite, but
pulled down to the dark window colour, because the model's window is longer than the band in the art and stretched onto the bonnet must
read as glass.

**5. Rebuild and measurement.** 83 cars rebuilt (`tools/models/build_models.py --only car_`); `modelsheet.py`: 92 models,
125 855 triangles (was 116 545), silhouette IoU min 0.809 (car_036), mean 0.931 (was 0.810 / 0.928), no car
has inverted walls or degenerate triangles. Game: `92 models … 0 failed`, TPP screenshots without GL errors.
Checked in the game with `REG2_3D_TESTMODEL=50/2/62` + `REG2_3D_TESTSKIN`: windows dark with reflection, sprite on the roof
and sides unchanged.

**What remains (windows/cabins):**
- **vans, buses, pickups** (`build_onebox`, `build_cabbox`, `build_tractor`): the windscreen is still a thin
  boxy `box` in front of the front wall — the bodies are rounded, but the window is a flat rectangle; those cars have a
  measured `roof` in the spec (e.g. Van 44–85, Hot Dog 40–118, Truck Cab 57–87), so a slope like
  in threebox can be made from that.
- **doors, entering/exiting** — unchanged (one mesh per car, no part nodes; described in turn 115).

### Turn 119 — sprite analysis into sections and models from averaged sections

Starting point: "some cars still look like boxes; write tools to analyse the sprites of all cars,
separate sections, compare results with each other, and build models from averaged sections, not pixel by pixel".

**Tools (new).**
- `tools/cars/spritesections.py` — cuts the art into **sections** along the length: `nose` (bonnet / van cap), `windscreen`,
  `roof`, `rear_window`, `tail` (boot/bed); art without measured bands (bus, train, tank) = a single `body`.
  A section has `row0/row1`, `fraction`, `half` + `half_start/half_mid/half_end` (in cells) and `taper`; plus
  `corner` (how many rows from the end to 95 % of the width — rounding radius) and `axles` (wheel offsets from the game table as
  a share of the length). Functions: `sections(parts)`, `layout_of(parts)`, `describe(measured)`; the CLI prints the measurement
  (and `--json`).
- `tools/cars/sprite_study.py` — a study of the whole list: aggregate per car type (section layout, median + quartiles of each section's
  share, median `corner` and `axles`), a **list of outliers** (section ±>10 pp from the type median —
  a hint to look at the art, not a verdict), `montage_<type>.png` with sections overlaid on the art and labels,
  `sections.json` / `report.txt` / `outliers.txt`. `--prior-out` saves the median table per type
  (`assets/specs/sections_prior.json`), `--prior-in` validates a run against the prior, `--compare A B` shows what
  shifted between two detector runs (algorithm tuning).

**Detector — fix from comparison.** `spritescan._measured_windows`: the roof band is **pulled up to the windows**
(from the end of the front window to the start of the rear one), because the bright band ended 2–4 rows before the glass and left gaps
in the layout. State: **72/83 cars measured** (11 without bands: 2 trains, tank, bus, some vans/trailers),
types `car` 12/14, `sports` 21/22, `compact` 8/9, `van` 11/12, `limo` 3/3, `pickup` 2/2, `truck` 4/5.
Outliers (to review in `outliers.txt`): among others Cop Car (12 — bright paint, brightness confuses roof detection),
wrecks (dark), Panto 16, Wellard 1, Beamer 5.

**Spec.** `cars.py --dump-spec` adds `sections` (from `spritesections.sections(parts)`).

**Model — body from sections (`build_car.py`).** Instead of 15 raw silhouette rows (quantisation: half-width
jumps between a few values, the last row of the art is sometimes a single pixel → 0.069 instead of 0.24) stations
take the **profile from the sections**: within a section half-width is linearly `half_start → half_mid → half_end`, with the middle clamped between
the ends (art noise does not create a hump), a station outside the sections takes the extreme width of the nearest
section. First attempt (parabola through start/mid/end) made a hump on the van and widened the rear of the B-Type (IoU 0.914 →
0.875) — rejected.

**One-box vehicles ("boxes") — cabin with a slope.** `build_onebox` (van, bus, apc, buggy, wreck, train) had a flat
top along the whole length and the window as a flat `box` on the front. Now: `cab_rake` per type (van 0.17 · bus 0.07 ·
apc 0.13 · buggy 0.20 · wreck 0.15) lowers the top from `cowl_top` (0.44 of height) to the roof along a smoothstep, and
the inclined part of the top (the flat part, `|n.x| < 0.55`) gets `car_glass` — the windscreen is a slope of the body.
The rear analogously, but only when the art measured a rear window or it is a bus (the van has doors there).

**Result.** 83 cars rebuilt: 115 940 triangles (was 116 344), silhouette IoU **min 0.814 / mean 0.931**
(was 0.809 / 0.931), 0 inverted walls, 0 degenerate. Game: `92 models … 0 failed`. Vans and buses now have
a cabin slope and a rounded body instead of a cuboid; width profiles are smooth (no quantisation
jumps). Tool description: README-3D.md "Car sprite sections".

**To do next:**
- `build_cabbox` (pickup, truck, tow) and `build_tractor` — still a body with a box window on the front; the same cabin
  slope can be put there (they have a measured `roof`: Pickup 64–91, Truck Cab 57–87).
- Use `corner` and `sections_prior.json` in the builder: today `corner` is only measured and the prior is not
  read by anyone yet — candidate: missing sections (bus, train) and rounding of the ends (extra stations
  for front/rear along an ellipse).
- Cop Car (12) and other bright cars: roof detection by brightness gets confused (the whole art is bright) — roof detection
  would benefit from an edge/contour signal, not just luminance.

### Turn 120 — side profile: heights from a single table per type (guessing + analysis)

Note: "in vans, trucks etc. they have flat high sills; you have to guess the window heights a bit — I know there's
a problem with the sides, since we only see the top, but you need to develop a method and mix guessing with analysis".

**Diagnosis.** The sprite's top has not a single height pixel. Signals I checked to support the guessing: brightness
across the width (the "roof plateau") and a cool tint of the band near the edges (side windows)
— both fail (for van 68 the roof plateau ratio is 0.05, for vans 4/52 the whole art is cool, so the tint test lights up
everywhere). Heights are therefore **guessed**, but that guessing was scattered as literals across builders:
the van had the window band `belt 0.44 → win_top 0.74` (like a bus) and 44 % of a flat slab under it, the truck cab
`0.46 → 0.80`, the tractor `0.50 → 0.80`, each separately.

**Method ("measure the plan, guess the side, tie one to the other").**
- `tools/cars/vehicle_profiles.py` — a **single table** `PROFILES` per car type (`van`, `bus`, `apc`, `buggy`, `train`,
  `wreck`, `truck`, `tow`, `pickup`, `tractor`, `trailer`, `tank`, `car`, `sports`, `compact`, `limo`) and
  `STYLE_OVERRIDES` (`truck/fire|garbage|box`, `van/hotdog|icecream`). Keys: `height` (×width), `sill`
  (top of the dark sill), `belt` (bottom of the window), `win_top` (top of the window / roof line), `top_scale` (tumblehome),
  `window` (`cab`/`full`/`slit`/`none`), `rake`/`rear_rake` (cabin/rear window slope as a fraction of length),
  plus `cab_top`/`cargo_top`/`cab` for truck/tow/pickup and `hood_top` for the tractor. Rationale for every number in
  the docstring; `python3 tools/cars/vehicle_profiles.py` prints the table.
- `cars.py --dump-spec` puts the profile into the spec (`profile`); `build_onebox`, `build_cabbox`, `build_tractor` and
  `build_threebox` read heights and bands from it (fallback: old literals, so an older spec still builds).
- New values for vans: `sill 0.11, belt 0.55, win_top 0.80` (window in the upper quarter, not 44–74 %); bus `0.08 /
  0.48 / 0.74`; truck cab `0.12 / 0.52 / 0.82`; tractor `0.12 / 0.52 / 0.82` (hood 0.56); pickup `0.12 / 0.50 /
  0.84`, convertible… (see the table).

**Geometry.** `clamped_levels` allows levels below 0.28 of the height (that is where `sill` sits), and `rounded_section`
sorts the flank by y so that the sill level does not reverse the point order. `loft(..., extra_levels=(sill, belt,
win_top))`: sill band → `TRIM`, body → `PAINT`, windows (`band == 1`) → `GLASS`. The van/bus got a dark sill band
near the ground, so the side reads as sill + body + window + roof.

**While at it: the lost tractor window.** `build_tractor` had a cabin with 4 stations and a B-pillar test in the middle of the wall
(`z_mid` in the middle of the cabin → always in a pillar gap) — the whole flank was paint. The cabin now has 9 stations, the
driver window and sleeper window are back (`car_glass` triangles in tractors 63/64: 12 → 32).

**Result.** 83 cars rebuilt (after profiles): 83 car models, **117 648 triangles**, silhouette IoU **min 0.814 /
mean 0.931** (unchanged), 0 inverted walls, 0 degenerate. Game: `92 models, 127 159 triangles, 0 failed`.
Description: README-3D.md "Profil boczny".

**To do next:**
- there is no automatic test yet whether the profile "looks good" — assessment is `modelsheet.py` + an eye; one could
  add a proportion measurement to `modelsheet.py` (window height / body height) and compare with the table.
- `build_cabbox` (pickup/truck/tow) still lacks a cabin slope (like `cab_rake` in onebox) — still a box with
  a window on the front; the profile already has `belt/win_top/sill`, `rake` is missing.
- minor: `PROFILES` has entries for `wreck` in the cabbox/onebox builders that are dead (kind `wreck` goes to
  threebox) — clean up while at it.

### Turn 121 — car side from the sprite edge ("rim") and band analysis

Question: since the sprite is seen almost from the top, the **last few pixels near the silhouette are the visible car side**
(shoulder shadow, doors, bumpers at the ends) — can the side texture be built from them instead of smearing the plan onto the side
(roof and bonnet). Yes, it can: the band has variable depth (wider on the shoulder, narrower on the bonnet) and is
legible.

**Measurement (`tools/cars/spriterim.py`, new).** For each row of the artwork, the band depth from the left and right:
the row's base brightness = 85th percentile (the roof is the brightest), we walk from the silhouette edge inward until the
pixel is darker than 0.8·base; limit 45% of half-width, a fully dark row → 15%, minimum 1 px.
`rim(parts)` → `{depth_px, half_px, ratio, rows}`; `side_strip()` folds the band into 16 columns (0 = outer
pixel, 15 = boundary with the roof), `strip_image()` draws both sides next to each other; the CLI writes `rim_NNN.png` +
`rim.json`. Measured `ratio` 0.15–0.57: B-Type 50 → 13 px of 33 (0.39), van 68 → 16/40 (0.40), bus 11 →
14/40 (0.35), tractor cab 63 → 6/40 (0.15; narrow silhouette, thin band), buggy → 0.57.

**Renderer (`Source/3D/models3d_draw.cpp`).** Bands are built **when the sprite is loaded** (no artwork
pixels enter the models): `BuildRimStrip` (32 columns = left 16 + right 16, row per row of the artwork) and
`BuildEndStrip` (32 rows = front 16 + rear 16, column per column of the artwork) → `SpriteTex.mRimId`/`mEndId`
(`GL_RGBA8`, `LINEAR`, `CLAMP_TO_EDGE`), in `SpriteTexture()`. Shader: `PlanRimUv(p, n)` returns uv and kind — 0 for
roof/mask (the existing `uSheet`, `q.y > 0.7`), 1 for flank (`uRimTex`), 2 for front/rear (`uEndTex`).
Along the height `t = y / uPlanSize.z`: sill (t = 0) → column 0 (outer pixel), roof (t = 1) → column 15;
front: t = 0 → the frontmost row of the artwork (bumper), t = 1 → row 15 (further into the mask). Unsharp mask only for
`rimUv.z < 0.5`. Switch `REG2_3D_NORIM=1` (A/B on the old plan sampling). Texture units: 0 sheet,
1 shadow map, **2 rim, 3 end** (samplers 2 and 3 reset under models).

**Analysis.** `tools/cars/sprite_study.py`: column `rim px/share` per type (median `depth_px` and `ratio`, min/max),
`rim` in `sections_prior.json` (`--prior-out` pass with no changes to sections), `--render` draws
`rims_<typ>.png` (artwork + unfolded band next to it). `cars.py --dump-spec` appends `rim: {depth_px, half_px,
ratio}` to `car_spec_NNN.json` (83/83 specs; geometry unchanged — model 50 still 1690 tri).

**Verification (no window, `/tmp/lv3/reg2.sh`, `REG2_3D_TESTCAR` + `REG2_3D_TESTSKIN`).** B-Type 50, van 68,
cab 63, bus 11, with `REG2_3D_NORIM=1` and without: without the band the side of the car is a bright "smear" of the roof/mask (the B-Type
cab looks like a solid slab in the roof colour), with the band the side reads like a side — dark paint with details, side window
as a dark stripe, front as bumper/grille (B-Type: row 0 of the artwork is a lavender-grey bumper stripe, and that exact
colour lands on the front of the model). Truck cab (63) — thin band (6 px), change less visible.

**Note on `REG2_3D_TESTMODEL`.** It is an index into the models vector (`readdir` order), **not the car number** — index 50
is `car_046`. Added `REG2_3D_TESTCAR=<number>`, which looks up the model by number (`PortModels3D::FindCar`).

**To do next:**
- windows on slopes (windscreen/rear window) with a steep slope (q.y < 0.7) take the end band instead of the window
  rows in the plan — the glass tint dominates the colour anyway, but they could be kept on the plan;
- `rim` in the spec is not yet used by the builders (e.g. sill band width or shoulder slope);
- in `rims_<typ>.png` one could draw how the band landed on the model height (column 0 → sill, 15 → roof).

### Turn 122 — the front of the car is at the bottom of the artwork (180° rotation), smoothing of edge bands

**Report:** "as if the texture were rotated 180° relative to the model, i.e. the front is on the boot; the whole atlas has
these textures oriented one way".

**Cause (confirmed in the game code, not by eye).** `Draw::DrawFigure` (Source/Draw.cpp) builds the sprite quad
with vertex 0 at `(-half_w, -half_h)` and **uv (0, 0)** — i.e. the first row of the artwork lands on the **rear** end
of the car, and the last one on the front. The light pixels say the same: `PortLights::LampPixel` (delta 6 = head lamp) gives
for B-Type 50 `py = +28` out of 64 game rows → row 92 of 128 of the artwork (bottom half), and `car_info.front_window_offset`
is positive toward the front (used in `Car::SpawnDamageFireEffect` as +y local of the car). The tools assumed
"row 0 = front" — so **the geometry and the plan texture were rotated 180° together**: the model drove "rear-end first",
with the rear at the front and the bonnet at the back (that "V" at the bottom of the artwork is the front radiator grille, not the boot).

**Changes.**
- `tools/cars/spritescan.py`: `SpriteParts.__init__` flips the artwork rows once (`rgb[::-1]`, `mask[::-1]`) — from that
  point on `row 0` = front everywhere: sections, windows, lamps, `row0/row1` in the spec, `build_car`. `_measured_windows`
  (band before the roof = windscreen), `_table_cabin_rows` (`row = (h/2 - offset)/h`), `_find_lamps`
  (bright spots at the top = headlights) were already written for "row 0 = front", so they worked unchanged.
- `Source/3D/models3d_draw.cpp` (shader): `PlanUv` and `PlanRimUv` compute `along = 0.5 - p.z / uPlanSize.y`
  (was `+`), the slope fallback swapped sides (`q.z <= 0` → lower rows of the artwork), and `PlanRimUv` for the front
  takes the second half of the end band (`facing = q.z <= 0.0 ? 1.0 : 0.0`; `BuildEndStrip` has in its first half the band
  under the first row of the artwork = rear). The `u` axis unchanged (u grows with model x on both sides).
- Smoothing: edge band depth averaged over 5 rows — `_smooth_depths` in `tools/cars/spriterim.py` and
  `SmoothDepth` in `BuildRimStrip`/`BuildEndStrip` (B + E ran 2 new passes: measuring all rows/columns,
  then resampling with smoothed depths). The per-row sill depth jitters by 1–2 px (seam, highlight, dither) and every
  depth jump was a visible step on the side of the model.
- Regeneration: `cars.py --dump-spec` (83 specs, new rows), `build_models.py` (91 Blender builds),
  `sprite_study.py --prior-out` (new medians: `nose` 42.4% / `tail` 15.6% for type `car` — because `nose` is now
  really the bonnet).

**Result.** Silhouette IoU **min 0.881 / mean 0.934** (was 0.814 / 0.931); 92 models, 126,979 triangles, 0 failed.
B-Type (50): `nose` 32%, `windscreen` 4.7%, `roof` 52%, `rear_window` 3.1%, `tail` 7.8%. In game (no window,
`TESTCAR=50 TESTSKIN=44 DIST=2.6 ANGLE=2.4 PITCH=-0.40`): bonnet with grille and headlights at the front, cabin behind it,
short rear; van 68, tractor 63 and bus 11 also have the front where the artwork draws it. After smoothing the edge bands
no longer descend in "steps" along the side.

**Note on older entries:** the section descriptions in STATUS-3D (turn 119–121) called `nose` the front based on
the flipped artwork — the numbers were then computed from the rear; the direction was fixed in this turn.

**To do next:**
- `lamp_front` (bright spots at the top of the artwork) are now correctly headlights, but in the B-Type it is mostly the bright grille —
  the lamps from the game delta (`lamp_px`) are still better, and those are already used.
- the end band (front/rear) still stretches 16 rows of the artwork over the whole wall height (the grille becomes tall) —
  it could be limited to the body strip (like `sill`/`belt` in the profile).

### Turn 123 — the edge band has a size measured per sprite (not a fixed 16)

Note from the previous turn: "the end band stretches 16 rows of the artwork over the whole wall height". The fixed 16 was
a temporary solution: sprites have different sizes and shapes, so the band (how many pixels by the silhouette really
belong to the side/front of the car) must be computed **for each piece of artwork separately** and only from pixels whose measurement is
reliable.

**What was added in the renderer** (`Source/3D/models3d_draw.cpp`, "on the fly" from the game pixels when a sprite is first
drawn):
- `BandSize()` — band width in texels = **median** of the measured depths (rows for the side, columns for the
  ends), clamped to 2–24 px. A few odd rows no longer set the width for the whole artwork.
- `ClampDepth()` — a single row/column whose depth differs from its neighbours (seam, highlight, short corner)
  is clamped to 2× the local median (window 11), and only then `SmoothDepth` (window 5). This is the "check
  of which pixels can be safely stretched": only what agrees with its neighbours enters the band.
- `BuildRimStrip` returns `rimColumns`, `BuildEndStrip` — separately `endRear` and `endFront` (rear and front have different
  bands); textures have variable size (`2*rimColumns` × height, width × `rear+front`), and the sizes go to
  `SpriteTex` and to the shader as `uRimBand = (rimColumns, endRear, endFront)`; `PlanRimUv` computes uv from these values
  (end: `base`/`band` depending on the side, `total = rear+front`).
- Measured bands (Python, `spriterim.rim` → `band_px`, `end_rear_px`, `end_front_px`, the same in the spec): B-Type 50 —
  13 / 4 / 2; van 68 — 15 / 4 / 6; tractor 63 — 6 / 21 / 24; bus 11 — 13 / 4 / 4; city cars (2, 70) — 12 / 2 / 2.
  So the end band is usually 2–6 px (bumper), not 16 rows; the tractor has a wide band (tall grille).

**Tools.** `tools/cars/spriterim.py`: `_clamp_depths` + `band_size` (the same rule as `ClampDepth`/`BandSize`),
`rim()` adds `band_px`, `end_rear_px`, `end_front_px` (measured by the same method on transposed arrays);
`cars.py --dump-spec` writes them into the spec's `rim`. `_smooth_depths` computes after clamping.

**Result.** The model with a 2-pixel band at the front (B-Type) has a smooth grille gradient instead of a tall grille of 16
rows; van 68 and tractor 63 (band 21/24) keep a richer front. Sides: band 13–15 px on cars and the van, 6–8 px on
small ones (44, 57). Verification: in-game screenshots without a window (`TESTCAR/TESTSKIN`, `DIST=2.6 ANGLE=2.4 PITCH=-0.40`) for
50/63/68, `[models3d] 92 models, 126979 triangles, 0 failed`.

### Turn 124 — housekeeping: file layout, upstream change registry, 3D code in separate files

`reG2` stays the base (untouched), `reG2-3D` the fork. This turn: (1) all files and scripts in one clear place
with portable paths, (2) as much of our code as possible moved from upstream files into new ones, and every
remaining change in an upstream file marked and entered in the registry, so that raising the base version is easy.

**Layout (see `../README.md` and `docs-3d/HANDOFF-3D.md`).**

- 3D documentation in `reG2-3D/docs-3d/` (`README-3D.md`, `STATUS-3D.md`, `PLAN-3D.md`, `HANDOFF-3D.md`,
  `UPSTREAM-3D.md`, `upstream/*.diff`) — only what upstream has stays in the fork's root.
- `dumped/` (screenshots + `cars.json`…) moved to `reG2-3D/dumped/`; references in tools and documentation
  fixed (`../dumped` → `dumped`). `tools/models/blender/make_phonebooth.py` no longer has an absolute path
  (computes `assets/models/obj_0.glb` from its own location).
- To `_archive/` (next to the trees) went: the old `README.md` and `CONTEXT.md` (old `Native/`+`Research/` layout), `RNC2/`,
  `atlas-bil.png`, the empty `3rd_tools/`, `reG2-3D/assets-backup/` (72 MB of old models) and `reG2-3D/tools/.venv-upscale`
  (182 MB venv — `upscale_sprites.py` now says any venv with onnxruntime is enough).
- **`tools/build3d.sh`** — the whole Linux build in one command (`configure` on first run + `reg2` +
  `reg2_assets`), paths computed from the script location (`--build-dir`, `--clean`, `--target`). Tested from scratch
  in a fresh directory.
- **`tools/repo/upstream_report.py`** — compares `../reG2` with the fork: table of modified files (how many lines, whether
  every hunk has the `reG2-3D` marker), list of added, "missing from the fork" (there must be none),
  `--check` (exit code 1 on a hunk without a marker), `--patches docs-3d/upstream` (one `.diff` per file).

**3D code extracted from upstream files (new files in the fork):**

- `port/cmake3d.cmake` — 3D sources (`frame3d.cpp`, `world3d_bake.cpp`, `debug3d.cpp`, `lights3d.cpp`,
  `maprenderer3d.cpp`, `day_night3d.cpp`, `compat/src/crash_report.cpp` via `target_sources`), `find_package(ZLIB)`
  and asset staging (`REG2_DATA_DIR` now also looks for `GTA2 DATA` one level up). `port/CMakeLists.txt` has
  **one** added line: `include(cmake3d.cmake)`. By the way: the previous 3 3D files in two long
  `add_executable` lists went back to upstream text.
- `Source/3D/lights3d.cpp` — `LightGrid::CollectLightsInArea` + `LightGridCells` (was in `Source/Light.cpp`;
  `Source/Light.cpp` is now **identical** to upstream, in `Light.hpp` only a guard with the declaration remains).
- `Source/3D/maprenderer3d.cpp` — `MapRenderer::PortBeginLayer` (was in `Source/MapRenderer.cpp`, that file is also
  identical to upstream; in `MapRenderer.hpp` only the declaration).
- `Source/3D/day_night3d.cpp` — `Lighting()`/`LightingAtHour()` (was in `port/src/day_night.cpp`); the upstream
  `day_night.cpp` now has only the number sources: `Hour()`, `AmbientLevel()`, `DaylightAt()` (3 lines each).
- `port/compat/src/crash_report.cpp/.hpp` — Windows exception filter (`port_InstallWindowsCrashFilter()`), `main.cpp`
  gets an include + one call instead of 26 lines.
- `port/renderer/gl_funcs.hpp` — extra GL entry points gathered at the end of the `GTA2GL_FUNCS` list in one hunk
  (previously 5 scattered insertions).

**Markers in upstream files.** All 22 modified files have `reG2-3D (docs-3d/UPSTREAM-3D.md): …` at every hunk;
`upstream_report.py --check` passes (0 unmarked). Registry with a description of each change and the upstream upgrade
procedure: `docs-3d/UPSTREAM-3D.md`, differences: `docs-3d/upstream/`.

**Verification.** `tools/build3d.sh` with an existing build and from scratch (fresh `--build-dir`), `[models3d] 92 models,
126,979 triangles, 0 failed`, headless TPP run of 40 frames without errors, `cars.py --check` after moving
`dumped/` computes IoU as before (min 0.881 / mean 0.934).

### Turn 125 — the missing wall "under the sprite": gaps in the elevation (and tools to point them out)

Report: in 3D mode the building wall shows a rectangular hole ("missing texture under the sprite"), through which
the sky is visible; in 2D this is not there, walls draw normally; it is visible in different places.

**What was determined (before anything was changed).** New check after bake (`REG2_3D_WALLCHECK=<csv>`): for each block at
each level it checks whether the wall that the map gives a tile to is covered in the mesh (centre in a triangle), and counts
related cases. Result on `bil.gmp`:
- `uncovered` with an open neighbour and a flat block: **0** — i.e. no ordinary wall with a tile goes missing;
- `notile` (wall word with tile 0): 22,413 — those the bake dresses from a neighbour or with a fallback tile (in the log `rebuilt with a
  neighbour's tile` / `with the map's most common one`);
- **`gap` — 2,918 walls**: a side of a block that **has a roof** (building mass is there), but **the word has no wall at all**,
  and a wall in the same plane runs further on both sides (`+1` at the joint) and there is air in front of the side;
- `well` — 3,946 empty cells surrounded by walls on 2+ sides (edge of movement/street, not an elevation).

`gap` is exactly the picture from the screen: **2D never looks at this side (the roof hides it), so the map can leave it
empty — and a 3D camera from the street sees the empty interior of the building and the sky through it.** The wall does not "lack a
texture" — it was not in the mesh. (By the way: the building is hollow, so through the hole one sees further than the street.)

**Fix (bake, `Source/3D/world3d_bake.cpp`).** We close such a wall with the tile of the wall standing next to it in the same
row (the same side of the `±1` neighbour along the plane), with its rotation/mirror mods. Conditions are tight so as not to
return to "ghost walls": the block has a roof, is not a roadway cell (`mArrows == 0`), there is air in front of the side
(`!solidAt`), and the neighbouring cell along the wall has a wall **with a tile** on the same side (to resolve the tile). An arch/entrance
left in the map (there the cells are air, no block) is not touched. Switch for A/B: `REG2_3D_NOGAP=1`.
On `bil.gmp`: **2,779 walls closed** (`wallsGap` in the log `faces rebuilt from the block data: ...`), world
**357,382 → 360,028 triangles** (+7,292 or 2 walls × 2 triangles, some at joints with already existing ones).

**Tools added in this turn.**
- `REG2_3D_WALLCHECK=<csv>` — as above (`uncovered` / `notile` / `gap` / `well`, with `level,x,y,side,word,tile,mode,
  slope,lid,neighbour_lid`); this is the first place to start looking for a missing wall.
- `REG2_3D_POOLDUMP=<csv>` — level objects with position and sprite (`x,y,z,object,sprite_type,sprite_idx,...`) —
  so that a thing seen on screen can be found in the map by sprite instead of walking around.

**What could not be closed.** The specific building from the screen was not located (user: "I see these artefacts in
different places", without coordinates): in the map there are several places with similar architecture, and `bil.gmp` has 2,918
gaps, so looking "by eye" at screenshots from the camera (scenario render + teleport the `REG2_3D_SELFTEST` way) did not
hit it. That is why the fix is **for the whole class** (`gap`), not for one place. To check: if after this
turn a hole remains somewhere, run with `REG2_3D_WALLCHECK=/tmp/wc.csv` + `REG2_3D_TELEMETRY=/tmp/t.jsonl` at that
place — a `gap`/`well`/`notile` row from the vicinity will give the level and sides.

### Turn 126 — coordinate frame in TPP (for reporting places from screenshots)

On the 3D screen, in the top-right corner (below the clock and cash, above the hearts/bars), three lines are drawn:

```
cell 110,153  lvl 2        <- cell and level where the player stands (i.e. what goes to REG2_3D_CAMAT / the report)
pos 110.0 153.0 2.4        <- same position with fraction
yaw 115 SE  pitch -17      <- view direction (0 = N = +y, 90 = E = +x, as on the minimap) and camera pitch
```

- The numbers are the same as in the debug panel (`cam`, `yaw`, `pitch` in the telemetry JSON) and in the log `cam: eye … focus …`, so
  a report from a screenshot is enough: `cell 110,153 lvl 2` = `REG2_3D_CAMAT=110,153,2`.
- `cell`/`pos` are the camera **focus** (`PortFrame3D::Focus()`), i.e. the player position — and when `REG2_3D_CAMAT` is active, that
  cell the camera is looking at (so that teleport screenshots also describe themselves).
- Drawn directly after the HUD (before the debug panel), right edge aligned to the 640-pixel HUD layout; line
  width is computed by `Frontend::GetMaxTextWidth` from the game font table, so nothing escapes off screen.
- Switch: `REG2_3D_COORDS=0`. In 2D the frame is not drawn (verified: a run without TPP unchanged).

Code: `Source/3D/debug3d.cpp` (`DrawCoords`, lines 16..18 of the line buffer so they don't collide with the panel) and
`Source/3D/frame3d.cpp/.hpp` (`Focus()`). Build 284/284, `[models3d] 92 models, 0 failed`, headless TPP and 2D runs OK.

**Next step (reported "stretched textures"):** without a location — with the new frame a screenshot with `cell …` is enough.
To check first: whether it is not a result of closing gaps from turn 125 (`REG2_3D_NOGAP=1` at the same
place as A/B) — there the wall gets the neighbour's tile, so in a corner of the elevation the tile may be stretched across the whole
width.

### Turn 127 — crosshair as wall probe (`see …`) and cut-out flag for walls added by bake

Report: "there are still errors, this time I found unnecessary stretched textures" + screenshot with the frame
(`cell 170,109 lvl 2`, `pos 171.0 109.8 2.3`, `yaw 123 SE`, `pitch 12`). The screenshot still cannot be reproduced 1:1:
headless runs from `REG2_3D_SELFTEST` at `171 109.8 2` with the same `YAW`/`PITCH` give the same scene, but seen
clearly from a further camera (the building in the screenshot fills ~44% of the width, in my runs ~12%), and the minimaps in
both images show different quarters — so instead of guessing from the picture, a tool arrived that **names** the wall
under the crosshair.

**1. `see` in the coordinate frame (crosshair probe).**
- `PortWorld3D::PickAt(u, v, PickResult*)` — the quiet version of `REG2_3D_PICK`: camera ray, nearest captured
  triangle, point, normal, texture pointer, cut-out flag and **tile number from the map**.
- Triangles for picking are now kept **always** (`CaptureTriangle`), not only with `REG2_3D_PICK` — otherwise a bake
  performed before enabling the switch would leave the probe empty.
- Tile number: the bake registers the whole table once (`Gtx::GetTile` + `TextureCache::GetTexture`, **993 of 1023**
  numbers resolve to a texture) — `RegisterTileNumber`. Thanks to this the probe says `tile 545` instead of a pointer.
- Fourth line of the frame: `see 178,105 lvl 4 -y tile 545 cut` — cell, level, side (normal axis), tile number
  and `cut` when the tile is cut out (grating, lamp, fence). The same in telemetry as
  `"see":{point,normal,tile,cut}`. Drawn with the same right alignment (lines 16..19 of the line buffer).

**2. Fix: walls added by bake now have the cut-out flag.**
`CaptureTriangle` from bake (wall/cover repairs, bottoms, gap patching, holes, paving) always got
`alpha=false`, while capture from the game sets it from the draw flag (`FLAG_COLOUR_KEY`/`BLEND_ALPHA`). A wall added
with a grating/fence tile was therefore drawn **in full** — and the transparent part of the artwork became a solid
rectangle of the background colour (a black rectangle in front of a grating, a lamp on a wall).
Now the bake computes once per tile whether its pixels contain palette index 0 (`tileCutOut`, the same definition the game
uses) and passes the result to every `CaptureTriangle`. The renderer checks `sTileHasHoles` anyway, so a tile without
holes will not be cut out.
- Effect: **145** walls built by bake have a cut-out tile (log: `…; 145 of the faces this bake built carry a
  tile the game draws with a cut-out`), cut batches 2,061 → **2,428**.
- `world: 359,837 triangles, 9,328 batches of 942 tiles`, `tile numbers: 993 of 1023 resolve to a texture`.
- Verified with headless runs (TPP `171 109.8 2`, yaw 2.15, pitch 0.21): scene identical to before the change,
  the frame shows `see 178,105 lvl 4 -y tile 545 cut`, telemetry has `see` with sensible numbers.

**What this is for from now on:** to locate a "black rectangle / stretched texture", it is enough to aim the
crosshair at that place and read the `see …` line — I then get the cell, level, side and tile number, i.e. a
specific entry in the map (`blocks.csv` / `REG2_3D_WALLCHECK` / `REG2_3D_TILEDUMP`), not a description of a picture.
Candidates from the vicinity (170..182, 101..114) to review after such a report: `notile` (word `0c00` = wall without a tile)
in `178,103` lvl 3–4 and `179,102`/`180,101`, and `uncovered` on sloped blocks `177,103` lvl 4 side 3
and `178,103` lvl 5 side 0.

### Turn 128 — game in **wil.gmp**, not `bil.gmp`; closing holes in the elevation behind cut-out panels (lamps, ladders)

**1. The user's screenshots are district `wil` (`wil.gmp`), not `bil`.**
Comparing the minimap and camera (the same `pos 174.0 115.8`, `yaw 47`, `pitch 22`) showed that my previous
test runs (the `/tmp/lv3/game` registry forced `mapname sz:bil.gmp`) were viewing **another quarter** of the same
city — hence the "unreproducible" screenshots from turns 126–127. After replacing the registry (`mapname sz:wil.gmp`,
`scriptname wil.SCR`, `stylename wil.sty`) the scene matches building for building, ladder, billboards:
`[render3d] world: 301,876 → 302,248 triangles`, and the crosshair probe returns the same numbers as the user
(`see 176,117 lvl 3 x tile 565 cut` vs `-x tile 565 cut`).

Registry files per district: `/tmp/lv3/game_wil`, `/tmp/lv3/game_ste` (+ `game` = bil), run with
`/tmp/lv3/reg2m.sh <game-dir>`; in `docs-3d` this is now the new way of reproducing screenshots. `ste.gmp` = Residential
("WORMLEY"), `wil.gmp` = district with flyovers and billboards.

**2. What turned up at the fire-escape ladder ("sticking out above the mass").**
Map data: block `(175,117)` lvl 3 has **all four walls with tile 565** (and lvl 2 — with tile `0x23d` etc.), while
`(176,117)` **has no block at levels 2, 3 and 5** (only lids at 4 and 6). The facade wall in the same plane
(`x=176`) exists further on at `(176,118)` (tiles 163/170/179). So: in the map the elevation has a *hole* behind the ladder, and the ladder tile is **cut out** (`flat` + palette with index 0), so 3D looks through it into emptiness → **sky**.
The gap closing from turn 125 only rescued cells that *have* a block with a lid (hence the holes were filled at
levels 4 and 6, and remained at 3 and 5).

**3. Fix: closing planes of empty cells in the elevation + a cut-out panel does not occlude.**
- In the bake, an "empty" cell (no block or a block of only zeros) gets a wall on the plane where a wall stands at a neighbour **along** the plane, provided: the cell is inside the mass (at least 2 sides occupied by
  neighbours' walls — an anchor; without it the rule placed walls in the middle of streets: +33k triangles),
  and the cell in front does not occlude the plane: it is either empty, or its wall is of a **cut-out** tile
  (`tileCutOut`), or it has only a cut-out `flat` panel (ladder, fence, sign).
- The same condition ("a cut-out wall in front does not occlude") was given to the gap closing from turn 125.
- Effect on `wil.gmp`: gaps closed **1,298 → 4,110**, world **297,618 → 302,248 triangles**,
  and around the reported spot were added: `176,117 lvl 3 side 0 tile 163` (wall behind the ladder), `176,117 lvl 2 side 0
  tile 179`, `175,118 lvl 2/3 side 2` — after the change the ladder stands on a wall, not on sky (screenshot `v7_stairs.png`).
- Check: duplicate walls (two quads in the same plane) 515 → 526 only; views `bil` (171,109.8)
  and `wil` (174,115.8) unchanged apart from the ladder vicinity (diff 1,449 px, all in the HUD).

**4. Tools added in this turn.**
- `REG2_3D_TRIDUMP=<csv>` — all triangles of the bake (bbox, normal, tile number, alpha). Diff of two bakes
  from different camera positions: **they differ only in winding** (same walls, opposite normal) plus *hidden* walls
  (neighbour with a lid) — i.e. the geometry does not lose walls because of the camera, which ruled out the hypothesis
  "bake depends on the camera → random holes".
- `REG2_3D_TRIDBG` now reports the **tile number** (`tile N`) alongside the pointer and the `alpha` flag.

**To check further:** if a hole in the elevation remains anywhere — crosshair on it and the `see …` line
(cell, level, side, tile) is enough; for `wil.gmp` in the vicinity (175..180, 115..120) there are still
`uncovered` on sloped blocks (`177,117` slope b0/ac, `178,118` slope 03) — those are still not rebuilt
(the `wallsOnSloped` rule), so if the hole is on a sloped corner, that is the lead.

### Turn 129 — rollback of the faulty elevation patching + "object" lids (lamps) stand on the wall

**1. Rolled back: closing planes of empty cells from turn 128.**
It was my regression: in `wil.gmp` at cells `177,134` and `177,135` (empty on lvl 2–4) panels appeared
1 cell **in front of** the recessed elevation (`x=177`, when the real wall stands at `x=178`) — i.e. exactly
"textures go to shit under the lamps": a stripe of a different tile in front of the elevation. The rule "neighbour's wall along the plane"
does not distinguish a gap in the elevation from a **recess** of the building. The whole pass (reason 7) and the condition "a cut-out wall in front
does not occlude" in gap closing (turn 125) removed — return to the turn 127 state:
`wil: 297,729 triangles, 1,298 gaps` (was 302,248 / 4,110). Verification: diff `q_wil` vs `after_rev` shows the
disappearing panels on the facade (`drev.png`), nothing else.

**2. What is really visible on this building: lamps painted with a tile on a lid.**
`176,136` lvl 3 has *only* a lid with tile 736 (`52e0`) — the tile is a **hanging lamp** (64×64, 79% transparent,
another tile of this class is e.g. 573/737/etc.). In the 2D game such a lid is drawn flat, and the isometric projection
makes the picture read like a lamp hanging from a wall. In 3D the same quad lay horizontally at `z=4` and from the street
looked like a black plate stuck to the elevation (this is the "attached lamp from a sprite").

**3. Fix: object lids stand on the wall they hang on.**
- `StandUpObjectLids()` (`Source/3D/world3d_capture.hpp` + `world3d.cpp`): the level triangles of such a lid are
  replaced by a vertical quad in the middle of the cell, in a plane parallel to the wall (wall direction from the record),
  1 cell high, top at the lid height, with the same UV (top of the picture = v 0.5), the same texture and the same
  cut-out flag. Pick/probe get the same list (`sPickTris = sCaptured`), so the crosshair does not lie.
- The bake recognises them by: there is a lid, no wall words, the tile is cut out and **more than 50% transparent** (i.e. an
  object picture, not a roof/fence), and a neighbour has a wall facing this cell (hence the `dx,dy` direction).
- `wil`: **1,649 of 2,020** object lids stood up (the rest have no wall nearby or the game did not emit their triangles). Switch: `REG2_3D_FLATLIDS=1` (old, flat look).
- Effect: the lamp at `176,136` now hangs on the wall and reads like a lamp (screenshot `lamps2.png`), not like a black
  plate; on other buildings the same small lamps on elevations also straightened up.
- Check: views `wil` (174,115.8) and `bil` (171,109.8) without new artefacts; `wil` world 297,729 → 301,035
  triangles (+3,306 = 1,649 lids × 2 triangles − 1 level one).

**Lessons for the future (for the bake rules):** "a neighbour's wall in the same plane" does **not** mean "a wall is missing" — a building may be recessed by a cell. Before such a rule adds anything, it must distinguish a gap from a step;
the most reliable signal is the absence of any wall in the cell *in front* (i.e. the facade front plane), not the neighbourhood
along.

### Turn 130 — object tiles (lamps, ladders, grilles) are decoration, not mass

Report: "no improvement, the sprites are to blame, it renders them incorrectly and creates or deletes extra walls".
After reproducing in `wil.gmp` (`cell 173,138`, lamp at `176,136`) exactly this is visible: **around cells with a lid painted
with an object tile the bake added walls, and cut out the wall behind the lamp**.

Cause: `solidAt()` in the bake only asked `pNeighbour->mLid != 0`. A cell with a lamp (`176,136` lvl 3: only
lid `52e0` = tile 736, 79% transparent) was therefore a **solid** for the bake:
- wall `L` of the building behind it (`177,136`/`177,133` lvl 3, word `0e30`, tile 560) was considered occluded and was not
  built → a **hole** (the same was reported by `REG2_3D_WALLCHECK`: `uncovered,3,177,136,0,0e30,560`),
- gap closing (turn 125) treated it as a cell with a roof and **added walls** at the sides
  (`gap,3,176,136,2/3` → `176,136,3,2/3,560,reason 6`).

Fix: new predicate `tileIsObject(tile)` — a cut-out tile **more than 50% transparent** (an object picture, not a
roof/fence). Excluded from "mass":
- `solidAt()` — the lamp does not occlude the wall; the wall behind it is built (`uncovered` in that area: gone),
- gap closing condition — a cell with only a lamp is no longer an elevation to catch (`gap` rows gone),
- `sSolidBits` (used by visibility/occlusion) — a cell with a lamp is not solid.

Numbers (`wil.gmp`, view 173.6/138.6): `faces with a tile the mesh does not cover` **2040 → 996**,
`world: 302,707 triangles` (was 301,035), crosshair on the same wall gives `tile 568` (not 560 of the added wall).
View with architecture unchanged: the facade is now smooth (no rectangular cut-outs and no extra stripes), and the lamps
hang on it as flat, double-sided quads (the same `StandUpObjectLids` mechanism, without one-side culling — shadow + normal flipped in the shader `gl_FrontFacing`).

Check: `wil` at (174,115.8) — wall behind the fire-escape ladder complete, additional grilles/ladders and lamps on elevations
are also visible; `bil` at (171,109.8) — no artefacts, `world: 364,054` triangles; `object lids: 1649/2020` (wil)
and `1484/2135` (bil) stood up.

Note for the future: `mLid != 0` does not mean "this cell is a solid" — in this map a lot of lids are pictures of
objects. Every rule that asks about "mass" (wall visibility, closing, occlusion) must go through `tileIsObject`.

### Turn 131 — 3D camera is no longer mirrored (left lane = left lane); steering inversion removed

Report: "in top-down I'm in the left lane, and in 3D in the right one — as if everything were rotated; maybe that's the earlier steering problem". That is exactly how it was.

**Cause: camera `right` vector computed as in a right-handed world.**
The map is stored with `+x` east and `+y` **south** (that is how its own top-down view draws it: `+x` right,
`+y` down). `BuildCamera` computed `right = fwd × worldUp`; with `fwd = -y` (looking "up" the map) this gave
`right = -x`, whereas the top-down view has `+x` on the right then — **the image was a mirror reflection**. The top-down audit camera
already had a workaround for this (`right = (cos,-sin)`, `up = -y`), so the 2D/3D comparison matched, but TPP did not.

**Fix:** `right = worldUp × fwd`, `up = fwd × right` (for `fwd = -y`: `right = +x`, `up = +z` — consistent with
top-down). Side effects, also fixed:
- mouse: "right" is now **decreasing** yaw (`sYaw -= dx * kMouseYaw`, likewise `sOrbit -= …`), because in this
  orientation positive yaw rotates the view to the left;
- **steering inversion in a vehicle removed** (`port_SetSteerInvert`, `port_SteerDik`, `SteerControl` in `pad.cpp`,
  the call in `dinput.cpp`, declarations in `port_platform.hpp`, `REG2_3D_STEER_INVERT` from README) — it existed solely
  to compensate for this mirror ("steering is reversed"). `pad.cpp`/`dinput.cpp`/`port_platform.hpp` are
  back closer to upstream, the ledger `docs-3d/upstream/*.diff` regenerated (22 files),
  `upstream_report.py --check` passes.

**Verification (headless runs, `wil.gmp`, same place 174.4/138.2):**
- TPP with `yaw 180` (looking "up" the map): pink building on the **right**, fence and brick building on the left;
- top-down audit from the same place (`REG2_3D_TOPDOWNDIST=12`): exactly the same arrangement of sides — consistent;
  before the change TPP gave a mirror reflection.
- `world: 302,705 triangles` — no geometry changes (the change concerns only the camera).

To check in game: driving a car in 3D (steering without inversion), mouse left/right on foot, and whether
`see …`/minimap agree with what is visible at the sides of the screen.

### Turn 132 — on-foot movement keys in the camera frame (A = left)

After fixing the mirror (turn 131) the vehicle already steers correctly, but **on foot** `A` went right. The cause is the same
handedness flip in a second place: `PedControls` (`port/src/twin_stick.cpp`) rotates the movement keys (and the pad stick) into the camera frame:

```
wx = mx * fy - my * fx      // right = (fy, -fx)
wy = mx * -fx - my * fy
```

`(fy, -fx)` was the "right" vector of the **old, mirrored** camera (`fwd × up`). Now the camera has `right = up × fwd =
(-fy, fx)`, so the right key must go in `(-fy, fx)`:

```
wx = -mx * fy - my * fx
wy =  mx * fx - my * fy
```

Arithmetic check: at `yaw = 0` (looking in `+y`) the right key gives `(-1, 0) = -x`, exactly what the camera `right` is
(`up × fwd = (0,0,1) × (0,1,0) = (-1,0,0)`), and `W` gives `(0, +1)` = `fwd`.
(A headless run is not suitable for measuring this: `REG2_3D_SELFTEST` teleports the peds to the waypoint every frame, so
movement is not measurable; `REG2_3D_STEERTEST` logs only rotation, and in TPP the crosshair keeps the character facing the camera.)
To check in game: `A/D` on foot, `W/S` along the view, pad stick in the same direction.

### Turn 133 — peds: silhouette, colours from sprites, gait; jump and vault animations; cars without protruding parts

Report: "hips/pants at the waist too wide, arms too close to the torso, 3D ped colours closer to the sprites,
fix the walk animation, add jump and vehicle-vault animations; cars more faithful, without elements sticking out to the sides".

**1. Ped silhouette (`tools/models/blender/build_ped.py`).**
`loft()` got `width`/`depth` per ring, so torso, pelvis, belt and hips are now quoted directly as half-width (x) and half-depth (z) instead of "radius × something" factors:
- **torso**: widest at chest height **0.050** (was 0.0695 — `0.057 × 1.22`), waist 0.042, at the bottom 0.045;
- **pelvis (pants)**: 0.049 at the hip joints (was 0.058), 0.046 at the belt;
- **belt**: 0.0466 — **it was the widest element of the body** (0.0643), now it is just above the pants;
- **thigh**: 0.0248 at the top (was 0.0285 → the thigh outline was wider than the hips);
- **shoulder**: the sphere moved to the joint and shrunk (0.0138), **sleeve material `ped_sleeve` for the whole arm** (before, upper arm and forearm were `ped_shirt`/`ped_skin`, and the `ped_sleeve` slot — which maps the sleeve colour from the sprite — was not used at all).
Effect: forearms and hands are visible beside the torso, the body narrows at the waist, and in the front silhouette there is a gap
between arm and chest (`modelsheet`: `ped_000` 2116 tri, 7 materials).

**2. Ped colours from sprites (`frame3d.cpp`, `SamplePedColors`).**
The previous sampler read **row bands from the frame the game is drawing right now**. But the ped artwork is
**rotated with the character** (eight directions × eight frames), so the band at the top was sometimes the head, sometimes the legs: out of 512 sprites
**177 peds got green skin** (hand in the "face" band), **154 blue hair** (shadow instead of hair),
for **252** the "shirt" was almost black, and 172 were missing shoes. Fix:
- colours are sampled from **frame 0 of the same variant** (`GetSpriteTexture(ped_3, 0, ped_remaps_4, remap)`) — the
  same character, same rotation, the clothing is in the palette; the size still from the frame the game draws;
- each element reads a **colour family** (`SamplePedFamily`): the most numerous colour group (chroma in 5×5×5 buckets,
  so that shadows and light of one fabric land in one family) and its **brightest shade** — the dark sides are then drawn by the model shading;
- skin: predicate `IsSkinColour` (r>g>b with proportions) instead of "warmest pixel", and clothing bands skip skin pixels (a hanging hand does not make the sleeve flesh-coloured);
- fallbacks: no pants → shirt, no shoes → pants, no sleeve → shirt, no hair → shoes;
- in the shader `uSelfLit` (0.62 for peds): `lit = mix(Shade(...), albedo·(0.80 + 0.30·n.z), 0.62)` — the sprite palette
  is already lit from above, so the body keeps its colour at any time of day, while the sides still shade.
Check (`game_wil`/`game_ste`/`game`): `ped look` logs e.g. `shirt 0.72 0.28 0.00` (orange overalls),
`0.25 0.34 0.56` (blue), `0.18 0.56 0.20` (green), hair always `0.25 0.16 0.01` — zero green skin
and blue hair. Preview: `REG2_3D_TESTMODEL=86 REG2_3D_TESTPED=<remap>` (new switch).

**3. Gait: three sign errors (`models3d_draw.cpp JointAnim`).**
While writing the pose preview (`tools/models/pedpose.py`, below) it turned out that the walk cycle was **anatomically reversed**:
- **knee** and **elbow** bent the other way (`+knee` / `−elbow` with the bone hanging along −Y) — in the preview the leg straightened forward and the arm bent backward; now `−knee`, `+elbow`;
- **the arm moved in phase with its own leg** (`armPhase = leg + π`, and then another minus before wrapping — the two minuses cancelled); now `armSwing = 0.40·amp·(−sin(leg))` with no extra minus;
- **the "arms away from torso" roll went the other way**: for the left arm a positive roll moves the hand outward (checked numerically: hand `x` 0.062 → 0.0727 at +0.085), and the code gave −0.085, i.e. **pressed both arms into the torso by ~1.1 cm** — that was half of the report "arms too close to the torso".
Additionally: the heel rises at contact (0.20·sin(leg−0.35)), the toes roll at push-off (0.34·sin(leg−2.95)),
the knee has a second, smaller bend in the stance phase (0.17·sin(leg+0.62)) and a larger one in swing (0.92·sin(leg+1.42)).

**4. Jump and vehicle vault (`JumpAnim`).**
The game has its own jump: `Char::DoJump()` sets `Char_B4_state::Jumping_15` + `Char_Anim_state::Jumping_5` and plays five
frames (`mAnimationFrame`), and `Char::mJumpOverTimer` opens the **bonus vault over a vehicle** (the player runs into a car).
`AddPed(..., jump, vault)`: `jump` = `(mAnimationFrame+1)/6` (0..1), `vault` = `mJumpOverTimer > 0`. The pose is a
separate function (not mixed with the gait) and **enters/exits through `sin(π·t)`**, so the first and last frame of the
jump is again a standing body: legs pulled up (thigh 0.95, knee 0.95), feet extended, arms bent forward
(0.60), torso leaned (~0.3 rad total). In the vault the legs go **to the side** (roll −0.30/−0.12), the body leans more
(0.20 + 0.18), the leading arm is extended onto the bonnet (1.15, elbow almost straight), the other to the side for balance.
Verification: `REG2_3D_TESTJUMP=<0..1>` (+ `REG2_3D_TESTVAULT=1`) in game and `tools/models/pedpose.py … jump|vault`.

**5. Cars: nothing sticks out to the sides (`tools/models/blender/build_car.py`).**
Measurement of "what is wider than the body" over all 83 cars: **62 of 83** had elements outside the paint. Sources:
- **mirrors**: `box` at `station_half_width + 0.010` with width 0.020 → **+2 cm** on each side (the widest
  element of the car, "wings" in side views); now on the cabin side (0.010 × 0.011);
- **cabin**: half-width 0.95 of the body width — the cabin was almost equal to the mass ("slab on slab"); now
  **0.86**, and the roof 0.74 (`cabin_top_scale`);
- **headlights**: `box` at the edge `end_half_front·0.80` at belt-line height, i.e. **on the rounded corner** (you could see lights hanging beside the car); now `lamp_y = belt − 0.38·(belt−base)` (on the side), and `cx`
  and `w` are clamped so that the lamp end stays within the outline;
- **underbody**: `width·0.90` (up to +2.5 cm outside the paint) → 1.76·max(station) (within the outline);
- **chrome trim**: cut at the widest station and run across the whole length; now only the middle 52% of the
  length and the width from the **narrowest** middle station;
- **door handles**: at `station_half + 0.004` (+0.9 cm) → on the side (×0.94), smaller;
- **wheels**: `plan_half − 0.45·tyre` (outer face **outside** the outline by 5% of the tyre) → `min(half/TUB_NARROW,
  half + 0.10·tyre)`, and the width computed with the **interpolated** width at z=axle (the nearest station is sometimes wider);
- **waists at the wheels** (`station_half_width` × 0.94 at the axles): removed — the arches cut the side walls anyway, and
  the narrowing left the tyre sticking out of the dented side.
Result: **5 of 83** cars have anything outside the paint (tank: tracks +3 cm, tanker: tank, 63/64: exhaust pipe),
and plan IoU returned to **0.812 min / 0.927 mean** (was 0.810 / 0.928).

**6. Tool: `tools/models/pedpose.py`.**
`modelsheet.py` draws a .glb in the rest pose — enough for a car, not for an animated body. `pedpose.py` skins the model with the same joint math as `models3d_draw.cpp` (`JointAnim`/`JumpAnim` + `BuildBones`) and rasterises
the result with the modelsheet renderer: a strip of walk, jump or vault frames, without building the game and without a window.
It is what showed the reversed knees/elbows (turn 133.3).

**To check in game:** ped gait up close (knees, elbows, arms beside the torso), player jump (SPACE/"jump")
and vault over a car bonnet, ped colours by day and at night (self-lit), cars from the side (mirrors, wheels, lamps).
**Remaining:** "more visually faithful" cars are still primarily the **sprite projection onto the model surface**
(`PlanUv`/`uRimTex`) — the geometry itself already matches the plan (IoU 0.93), and what is visible on the body in game
is the sprite stretched over the roof and sides; further fidelity is work on that projection (edge bands, cabin), not on
the mesh. Ped hair the same colour as clothing happens in 3 of 54 variants (on the sprites they have the same
shade) — acceptable.

### Turn 134 — cars: sprite texture without stretching and without blur (all in the renderer, in memory)

Report: "focus on better texture mapping — currently they are horribly stretched and therefore very blurry;
this is to be done with shaders/rendering, in game memory, without modifying the sprite files". Plus a question whether
NPCs (colours, position, direction, movement) are synchronised with the ped in top-down.

**1. Where the blur came from: fourfold Catmull-Rom + linear filtering.**
`SpriteTexture` (`models3d_draw.cpp`) scales the sprite in memory **4× with a Catmull-Rom filter**, uploads it as a texture and
samples it `GL_LINEAR` in both directions. The game artwork is drawn at the density of the map tiles (**64 px per cell** — car
0 is 62×64 px per 0.5×1.0 cell), and on screen in TPP it can be magnified ~5×, so a blurred pixel magnified five times is a smear. The walls next to it are filtered **`GL_NEAREST` when magnifying** (`world3d.cpp`: `MAG_FILTER = NEAREST`,
`MIN_FILTER = LINEAR_MIPMAP_LINEAR`) — and that is the same look the cars were missing.
- Sprites (plan, edge band, end band) now go to GL **in their own native resolution**, with mipmaps
  (`glGenerateMipmap`) and **`MAG_FILTER = GL_NEAREST`**, `MIN_FILTER = LINEAR_MIPMAP_LINEAR`. `UpscaleSprite`,
  `CatmullRomWeights` and `mTexel`/`uPlanTexel` (darkening with the unsharp mask) removed — the mask existed only to
  undo the upscale blur, and on sharp pixels it only produced a halo. Effect: a car pixel = a block of the same size
  as a wall pixel next to it (`car_after2.png` vs `v_before30.png`).
**2. Where the stretching came from: a 2–6 texel band across the whole side height.**
The shader mapped `t` (0 = sill, 1 = roof) onto the **entire** measured edge band: 6 sprite columns stretched across a side
0.34 cells high, i.e. ~20 texels — the side columns turned into vertical streaks, and the front (a 2-row band)
into a "barcode". Now `PlanRimUv` computes how many world texels the band spans (`pasmo × texel`, where `texel` is
`plan size × 1 texel / sprite rectangle`) and **lays them out at true scale from the sill upward**, leaving the rest of the side
to the band's last column (where the side ends and the top surface begins — i.e. the body colour, which changes along the car anyway).
The band is no longer stretched 3–7×.

**3. Where the "flat" window came from: wall vs window glass.**
`PlanRimUv` decided the band by **normal** (`q.y > 0.7` → plan). The windscreen is inclined ~50°, so
the normal has `q.y ≈ 0.5` → it fell into the **front band** and the window got bumper pixels stretched over the glass.
Now the **distance from the silhouette edge in texels** decides (`insideX`/`insideZ`): a wall is a band only when
it lies in the last band of texels at the outline; everything deeper inside the silhouette (hood, roof, glass, wheel arch) reads
the **plan** — and there the sprite has drawn the glass itself.
Additionally, glass: `uGlass` mixed 55 % dark tint and added fresnel ×0.62 — on a flat window `ndv` is
small, so the **whole window** fell into the bright end of the fresnel and turned into a grey plate (the art has no grey there).
Now tint 30 %, fresnel ×0.12, and `spec` of glass/lamps 0.55 → 0.18 (`shininess` 180 → 96): the window reads like the window
from the sprite (`v8_pair.png`).

**4. The question about NPCs — yes, everything comes from the same sprite (and it's not copied, only read).**
`HideSprite` (`frame3d.cpp`) registers the pedestrian model from **exactly the numbers the game sprite has**:
- **position**: `ToF(p->mXy.x), ToF(p->mXy.y), SpriteZ(p)` — the same as in top-down (the same `SpriteZ`),
- **direction**: `ToF(p->mRotation.rValue) * kAng16ToRadians`; the model has its front at −Z, the shader rotates it so the front
  points along `(sin, cos)` of the angle — and that's the game's own convention (`Ang16::sine/cosine` in `SetFromPolar`, `ShotLead`),
- **movement**: `PedGait` (keyed by the sprite pointer) computes the phase from **distance travelled** (7.5 rad/cell) and the amplitude
  from speed, so a standing ped stands, a walking one swings its legs — in the rhythm of its own motion, not a clock,
- **colours**: 6 colours from the ped's **own variant** (`ped_remaps_4`, remap; frame 0), see turn 133,
- **scale**: from the sprite's `mpVisualShape->mHeight` (shorter/taller ped = different height).
Verification: `REG2_3D_PEDSYNC=1` prints the same numbers on every pedestrian draw
(`sprite 0x… at 165.50 136.20 z 2.00, facing 0.0 deg (0.00 1.00) … gait phase 0.00 swing 0.00`); the same ped
in two consecutive frames = the same position and angle, and a walking one has an increasing phase. Only the
**sprite animation frame** is *not* synchronised (2D plays its own 8 frames) — in 3D the animation is done by the gait cycle, so the ped "walks" in the same
place and direction, but not in the same drawing frame.

**To check in game:** cars up close and from a distance (sharp pixels, dark glass), no streaks on the sides and front,
whether there is no flickering when zoomed in (mipmaps), and whether pedestrians walk "in agreement" with top-down (position/direction).
**Remaining:** the edge band still has only as much information as the artist drew (2–12 px of the car's side) — further
fidelity is work on the band measurement itself (`BandSize` takes the median: car 0 has 12 px in the tool, 6 in the game) and on
the fact that the car sprite is a top-down projection, so the sides physically aren't in it.

### Turn 135 — car wheels and wheel arches, ped hair, walk/run with a weapon, GTA SA-style camera, smooth model appearance

Report: (1) cars should stand **on their wheels**, with the chassis above the ground, wheels and wheel arches to improve; (2) peds had a "semicircular patch of skin" instead of hair at the back of the head; (3) walking/running animations **with a weapon**; (4) camera like in GTA San Andreas (standing — orbit around the character, moving — it returns behind the back by itself); (5) characters and cars should have "their own draw range" and **fade in and out smoothly** with distance.

**1. Cars: chassis above the ground, weight on the wheels, round wheel arches** (`tools/models/blender/build_car.py`, 83 cars).
- `BASE_CLEARANCE` 0.025 → **0.048**: the sill/wheel arch sits two pixels higher, and the `underbody` (beam under the engine)
  got a raised floor (`base*0.46` at `base*0.78`) — previously the bumper and tub touched the ground while the tyres did not.
- wheel: radius `0.085·length` → **`0.062·length`** (limit from width `0.13·width`, min 0.040) — until now the wheel was
  larger than the wheel arch and came out **from under** the car. Measured: paint/door handle/grille bottom y = 0.048, chassis 0.026,
  tyre reaches y = 0 — the car stands exactly on its rubber.
- **the wheel arch is now a circular cut-out**, not a rectangle: `loft` cuts out a ring with the test `(z−az)²+(y−ay)² < ar²`
  (`ARCH_RADIUS` 1.15 → 1.35), and the three-box tub and single solid get `dense_z(sub=2)` (29 width stations)
  and extra levels at 0.34/0.52/0.72 of the sill height, so the arch has a round edge instead of a jagged one.
- Verification: `modelsheet` (8-sided views) and **plan IoU unchanged**: min 0.811 / mean 0.927.

**2. Ped hair as a "hood" instead of a patch** (`tools/models/blender/build_ped.py`).
The old version had a cap only on the top of the skull, a box at the back and sideburns — the box and cap **fought for depth**
with the head (z-fighting), and a bare semicircular patch of skin was left at the back. The new function `hood(rings, material, bone,
t0, t1, sides)` is an arch lofted along the head profile (`0.79, 0.97, 1.05, 1.03, 0.92, 0.68, 0.34` × `skull_r`)
from the nape over the crown, closed at the crown, open at the front (angle 0 ± 50°) — the hair is a single surface
lying **on** the head, from nape to forehead. Three ped models rebuilt (ped_000/158/316.glb, 1268 triangles),
rear/side/front view clean.

**3. Run and weapon in the rowing cycle** (`Source/3D/models3d_draw.cpp`: `JointAnim`/`BuildBones`).
- `Instance` got `mWeapon` and `mAttack`; `AddPed(..., weapon, attack)` (`frame3d.cpp` reads
  `pPed->mSelectedWeapon->GetWeaponType()`: 2 = two-handed (SMG, shotgun, rocket, flamethrower, dual), 1 = pistol,
  0 = unarmed; `attack = pPed->mBf21C.bAttacking`).
- **run** is the same gait phase, just with a bigger stride: `run` = amplitude from 0.45 to 0.95 → up to 1; longer
  step, stronger knee bend, bent elbows, torso leaning by 0.22 rad.
- **weapon**: the swing of the weapon-holding arm ×(1−0.8) (the arm doesn't row), the right arm lowered with a slight forward
  extension (0.22 + 0.15·attack), elbow **bent** 0.80 (0.30 more when firing); with a two-handed weapon the left arm
  crosses in front of the torso (roll −0.30) with elbow 0.30 + 0.75 and a slight extension — the hand supports the weapon.
  Torso twists are smaller while running with a weapon.
- Windowless preview: `REG2_3D_TESTMODEL=<ped> REG2_3D_TESTWALK=<faza> REG2_3D_TESTWEAPON=<0|1|2> REG2_3D_TESTATTACK=1`.
  The first version had the arm at 0.55 + 0.55·attack — the hand went **over the head** (`pose_weapon.png`); after lowering
  to 0.22 the hand is at the side, and the elbow holds it at waist height.

**4. GTA SA-style camera: orbit around the character + return behind the back** (`Source/3D/frame3d.cpp`, `port/src/twin_stick.cpp`).
Problem: in TPP the crosshair is at the centre of the screen, so `Aim` rotated the body toward the view direction **every frame** — the mouse
turned both the view and the character at once, making it impossible to walk around the character to the front. Now:
- `twin_stick.cpp`: `sAimHeld = pPlayer->mNowAttackPressed` (set in `PedControls` by `Aim`), and the TPP branch
  in `Aim` **returns early** when `!sAimHeld && !ax && !ay` — standing without attacking the body keeps its `mRotation`,
  and the view orbits around it.
- `frame3d.cpp`: on foot (the `else` branch of the chase block) `sOrbit` stays 0, and when the player **walks** (> 0.06
  speed, step < 1.5 cells — ignores teleports, requires `!topDown3D`, `PortSettings::FollowCamera()`)
  `sYaw` is pulled toward `pPed->GetSprite()->mRotation` at rate `0.020 + 0.075·speed` (max 0.06 rad/frame).
  Effect: you stand — the mouse views the character from every side; you move — the camera goes behind your back by itself (with a delay,
  so there's no jerking).

**5. Smooth fade-in and fade-out with distance** (`Source/3D/models3d_draw.cpp`).
The game draws the ped/car sprite only within its own range and in 3D the model **popped in and disappeared in a single frame**.
New uniform `uFade` (`oColour.a = uFade` in the model shader; the billboard shader stays at 1.0) computed per
instance from `FadeAt(dist)` to `PortPass3D::GetCamera().mEye`: **1 up to 9.0 cells, smoothstep down to 0 at 10.6**
(edge measured with `REG2_3D_FADEDBG=1`: scene instances sit 0.8–10.3 cells from the eye; `REG2_3D_FADEDIST`
changes the band width). Instance drawing then goes with `glEnable(GL_BLEND)` +
`glBlendFuncSeparate(SRC_ALPHA, ONE_MINUS_SRC_ALPHA, ONE, ONE_MINUS_SRC_ALPHA)`, and the **shadow pass stays without
transparency** (the shadow doesn't vanish with the model).

**Checked in game:** `wil`/`ste`/`bil` run without errors (302 705 / 346 625 / 364 015 world triangles — unchanged),
`wil` screenshot identical in the 3D scene; car 30 in the engine stands on its wheels with a round wheel arch; ped at
8 cells visible, 10+ already transparent; `upstream_report.py --check` — 22 upstream files, all marked
(marker added above `sAimHeld` in `twin_stick.cpp`), 22 patches in `docs-3d/upstream`.

**Remaining:** crouch/lean when firing long weapons, a separate turn-in-place animation (now the character
"slides" when returning to the view direction), a fade band depending on scene density (the constant 10.6 cells is
the farthest instance the game hands over — in dense traffic it may be closer).

### Turn 136 — car anatomy and roof fix (taxi), animated doors, damage model, smooth sides, hairstyles and running lean, shared shader

Report: (1) "the taxi has half a roof on a horizontal hood" — analyse the construction of all car types and their appearance,
do a graphics review and comparative analysis (glass, hood, boot, roof) and an **internal specification**;
(2) the models still have no damage model, add **animated doors**; (3) the textures overlay well, but
sideways stretching looks poor; (4) NPCs: more hairstyles, when running the character should lean forward;
(5) **one shared shader for both modes** (dynamic light, shading, water, ambient, specular), preferably a separate file, without touching the port's original files.

**1. Where "half a roof on the hood" came from (taxi 56).**
`spritescan._measured_windows` looks for the roof as the longest bright run along the art's centreline. The taxi has
a **roof sign** (a dark box in the middle), so the bright run breaks into two: 36–47 and 70–103. The algorithm took the longer
one (70–103) and placed the cabin in the rear half: hood 55 % of length, cabin 45–84 %, roof 55–84 %. The game table for the same
art says: side windows 25–81 %.
- `spritescan._reconcile_cabin` (new): **the game table places the cabin end** (`front_window`/`rear_window` — the same
  offsets at which the game smashes windows), **the art refines the glass** if its band falls in that end
  (tolerance 3 % of length). Roof = between the windows; if it comes out shorter than 35 % of the cabin, the proportions are taken
  from the table. `canopy` (convertible) stays only when it covers ≥ 60 % of the table's cabin.
- bands matched from the table are marked (`synthetic` in `cabin`, `glass.windscreen_measured` /
  `glass.rear_window_measured` in the spec) — that's a position, not proof of glass, which is why `build_onebox` takes the rear glass
  from `rear_window_measured` (a van doesn't get a rear window from the table).
- result for 56: `nose 0–25 %`, `windscreen 25–28 %`, `roof 28–82 %`, `rear_window 82–85 %`, `tail 85–100 %` —
  the sign sits in the middle of the roof, hood = 25 % (was 55 %). Similarly fixed: Taxi Xpress 51 (roof 30–80 %),
  B-Type 50, Wreck 5 77, Wreck 2 74, Miara 37, Furore 83, limousines, vans.

**2. Internal specification: `docs-3d/CARS-3D.md` + `tools/cars/car_anatomy.py`.**
The tool measures, for each of the 83 cars, five sections (`nose`, `windscreen`, `roof`, `rear_window`, `tail`) as a fraction
of length + art rows, compares with the game table (`front_window`..`rear_window`), writes JSON
(`assets/specs/cars/car_anatomy.json`) and **generates a document** with: the method, a median table per vehicle type, a side-profile
table (`vehicle_profiles.py`), a table for each car and a list of places where the art wasn't enough
(66 of 83 cars have at least one glass from the table — because top-down windows are 2–8 rows and are sometimes obscured by the drawing).
Status: 83 cars, all with full anatomy (11 previously "plain" — without bands — got a cabin from the table).

**3. Animated doors.**
The game has its own door state: `Car::mDoors[4]` (`Car_Door::mState`: `opening_2/open_1/closing_3/closed_6` and
`mAnimationFrame` 0..4), animated when boarding/exiting. 3D reads it (doesn't write it).
- `frame3d.cpp` → `AddCar(..., const float* pDoors)`; `DumpCarInfo` adds `door_px` (`door_info` rx, ry
  offsets from the car table — the same ones at which the game places the pedestrian at the door).
- `build_car.py`: `add_doors()` puts a **panel** on the side (material `car_paint_door_0..3`, one per door) and
  a **dark opening** (`car_trim`) behind it; the geometry follows the side width at both ends (`flank_panel`), because
  the car's side is not a plane. Doors sit where `door_px` is (4-door sedan: 2 pairs; van: 4; the
  third door from the table outside the silhouette is skipped).
- renderer: `GpuMesh.mDoor` (door number from the material name), `mDoorHinge`/`mDoorSide` from the mesh bounding box (hinge
  at the front edge, on the car's side), the shader rotates the panel by `uDoorAngle = opening × side × 1.3 rad` around the vertical
  axis, and `vPaintLocal` (position **before** rotation) keeps the sprite projection, so the doors have the same pixels as
  the side they cover.
- preview: `REG2_3D_TESTCAR=56 REG2_3D_TESTDOORS=1`.

**4. Damage model.**
It existed (dents from `uDent`, cracked glass, smashed lamps, soot) — now strengthened and more legible:
- dent 0.055 → **0.075**, crease 0.010 → 0.014;
- **crushed end**: a corner/end with `uDent` (front-right/left, rear-right/left from `mDamagedAreas`) shortens the body
  toward the impact (`local.z ± 0.065`), widens it (`local.x × 1+0.055`) and lowers it (`0.02`) — the nose after a head-on crash
  is shorter and wider, as if dented;
- paint scratches sparser and cut into pieces (`step 0.86/0.70`, extra `gap`) — instead of a "barcode"
  across the whole car.

**5. Sides: end of band stretching.**
Above the edge band (what the sprite drew as the car's side) the side has no art at all — previously the
band's last column went there and that gave vertical streaks. Now `PlanRimUv` returns a fourth component (`above`: 0 in the band,
1 at the roof line), and the fragment **averages the band across** (7 samples ±3 texels along the row/column) and blends to
that average with `smoothstep(0.03, 0.55, above)` — the side reads as a panel under light, with band pixels at the sill
and at the ends where the art actually drew them.

**6. NPCs: hairstyles and running lean.**
- `build_ped.py`: three hairstyles in one model, each with its own material (`ped_hair_0` short, `ped_hair_1` full,
  `ped_hair_2` peaked cap). Colour still from the pedestrian sprite palette (`PedSlot` catches "ped_hair"). The renderer
  draws only the selected one (`Instance.mHair`), the pedestrian gets a hairstyle from the hash of the sprite address — random on the street, fixed
  for one pedestrian, without adding state to the game. Preview: `REG2_3D_TESTHAIR=0|1|2`.
- run: to the existing torso lean (0.22 rad) were added pelvis (0.05) and spine (0.09) — about 19° in total
  above the legs, i.e. a runner's silhouette from the side.

**7. One shared shader: `Source/3D/scene_shader.hpp/.cpp` (new file).**
Common GLSL core of both modes: `SceneLightContribution` (falloff, ceiling, radius + glow), `SceneAmbient`,
`SceneSpecular`, `SceneWater`, `SceneFog`. Injected with the `SCENE_CORE` marker (`PortScene::WithCore`).
- `shader_common.cpp` (`kLightingGlsl`, 3D world + models) calls these functions; declarations `uEye/uSunDir/uSunColour/
  uAmbientLight/uSkyColour/uFogDensity` moved to the core;
- `world3d.cpp`: water = `SceneWater`;
- `gl_renderer.cpp` (top-down view, upstream file): **3 changes**, all marked
  `// reG2-3D (docs-3d/UPSTREAM-3D.md)` — `#include "scene_shader.hpp"`, `SCENE_CORE` substitution in `CompileProgram`
  and `LightSum` calling `SceneLightContribution` on the grid lamp. The grid (per-cell binding) stays.

**Checked:** 83 cars rebuilt (`tools/models/build_models.py --only car`), `modelsheet` contact sheets (taxi: cabin
with roof in the middle), in game taxi doors closed/open (`door0/door1`), damage 0.8 + smashed lamps (`dmg2`),
car side after smoothing (`side_after`), hairstyles (`hair`), 3D in `wil/ste/bil` unchanged (302 705 / 346 625 /
364 015 tri), top-down renders correctly after the shared shader (`top_after.png`),
`upstream_report.py --check` green (22 files, 22 patches refreshed), `reg2_assets` synchronised.

**Remaining:** the doors have a dark opening instead of the cabin interior (no seats or headliner — looking into an open door
you see a dark slab); damage doesn't change the silhouette enough to tear off a bumper or hood; the hairstyle from the address
hash changes when the game assigns the pedestrian a different sprite; `SceneWater` is in the core, but the top-down view doesn't
call it (fidelity to the original).

### Turn 137 — door glass, cabin panels on sprite rows, plan projection for slopes

Report: "the body model elements don't match the sprite texture, doors should have windows too".

**1. Where "mismatched with the texture" came from.**
Two things, both computed from scratch:

* **The glass in the model was longer than the bands in the art.** `build_threebox` forced the windscreen slope ≥ `max(3 % of length,
  0.75 · cabin height)` and the rear window slope ≥ `max(3 %, 0.60 · height)`, and `roof_front`/`roof_back` were additionally
  offset by 5 %/4 %. For the taxi, the glass band in the art is rows 32–35 (3.1 % of length), while the model had glass as far as
  20 % of length: the upper part of the "window" lay on the hood rows. So the model got **hood** pixels on the window
  (yellow, with a chequer pattern), not window pixels. Now the slope = the measured band (`screen_floor = max(0.012·length, 0.22·height)`
  only as a lower bound so the window isn't a wall): measured — `car_glass` in the model lies at 0.250–0.836 of length
  for the taxi, i.e. **exactly** on rows 32–107 of the art (Romero: 0.312–0.844 = rows 40–108, B-Type:
  0.266–0.828 = 34–106).
* **`PlanUv` for slopes read the sprite's end band.** The windscreen is a wall with a nearly horizontal normal
  (`q.y ≈ 0.3`), so `PlanUv` fell into the "end" branch: `v = v0 + sv − t·0.26·sv`, i.e. the front strip rows
  of the sprite (bumper/hood), regardless of the window's position. Now the **depth inside the silhouette** decides (the same
  test as in `PlanRimUv`): the cabin slope lies deep → it reads the plan at its own z, and the end band goes only to the
  real end of the solid.

**2. Doors with glass.**
`add_doors()` adds a second panel on the door: glass from the belt line to the top of the side window
(`window_top`, `cabin_half` from the builder — the cabin is narrower than the tub), material `car_glass_door_0..3`, mounted
on the same hinge. Renderer: `BuildModel` **unifies the hinge per door index** (the tile farthest in x + bottom
z), so `car_paint_door_n` and `car_glass_door_n` rotate around one axis and the glass doesn't drift away from the skin;
`glass` materials get `uGlass` (darkening + fresnel). Preview: `REG2_3D_TESTCAR=56 REG2_3D_TESTDOORS=1`.

**Checked:** 83 cars rebuilt, `wil/ste/bil` unchanged (302 705 / 346 625 / 364 015 tri), taxi: the windscreen
shows the dark window band from the sprite (not the hood), van and sedan unaffected, open doors carry their
glass, `upstream_report.py --check` green (no new changes in upstream files).

### Turn 138 — camera after firing, running lean reversed, specular map from art brightness

Report: (1) "the TPP camera stopped working, it doesn't point along the walking direction"; (2) "the character leans
while running, but backward not forward"; (3) "what about that shader? I didn't see any effects".

**1. The camera didn't follow the walking direction — the aim counter stayed on after the first shot.**
`PedControls` (twin_stick.cpp) computes the turn as `Diff(aiming ? sAim : move, rotation)`, where `aiming = sAimSteps > 0`.
In TPP, `Aim` with a non-attacking player **returns early** (turn 135: while standing it doesn't rotate the body toward the view), and
`sAimSteps--` is **only in the top-down branch** — so after the first shot (or when the game sets a target) the counter stayed
> 0 forever: `aiming` true, while `sAim` was the old shot direction. The character turned toward it, not toward the walking
direction, and the camera (which chases `mRotation`) followed a body that doesn't go where it goes. Now the TPP branch
zeroes `sAimSteps = 0` on early exit. Checked with `REG2_3D_WALKTEST=1` (new switch: holds DIK_UP,
prints `yaw`/`body`/`diff` every 10 frames): after the fix `diff` drops 3.14 → 0.00, and when turning while walking the camera
keeps up (0.58 and closes to 0.00 when the key is released).

**2. Running lean: the sign was reversed.**
A rotation by +angle around X maps +Y → +Z, and the model's front is −Z (the ped's face at −Z, `face_z = -skull_r`), so a
**positive** angle tilts the torso (which stands along +Y) **backward** — the hanging limbs (lying along −Y) then go forward, and
that's why the same convention was correct for thighs, knees and elbows. The torso had positive values from the start (0.05 walk,
0.22 run), and turn 136 added pelvis 0.05 and spine 0.09 — 20° backward in total. Now negative: pelvis −0.05,
spine −0.09, chest −(0.05·amp + 0.22·run + 0.05·attack), and the neck and head (which played a "stabilising" role)
have flipped signs (0.03 / 0.02). Same in `JumpAnim` (jump and vault over a car: pelvis −0.10/−0.20,
spine −0.10, chest −0.08/−0.18, neck +0.10, head +0.12).

**3. About the shared shader — and what wasn't visible.**
The core (`Source/3D/scene_shader.cpp`, turn 136) is **a single source of truth**, not a new effect: the 3D world already had
sun, shadows, dynamic lights, specular and water; the top-down view now calls the same lamp function (`LightSum`),
so looking the same, it computes the same. That's why "there were no effects" — there weren't supposed to be any.
What actually came from the core now (visible in 3D): **specular map from art brightness** — `SceneSpecularMap(art,
base)`: bright sprite pixels (chrome, lamp lens, painted highlight) reflect the sun, dark ones (rubber, shadow under the
car) hardly. `models3d_draw.cpp` computes `shine` from this and passes it to `Shade` instead of the constant `uSpecStrength`.
(Water and specular were not added to the top-down view — that would change the original's faithful look.)

**Checked:** `REG2_3D_WALKTEST=1` (camera catches up with the body while walking and turning), pose at `TESTWALK=1.5708`
(forward lean), `wil/ste/bil` unchanged (302 705 / 346 625 / 364 015 tri), `upstream_report.py --check`
green.

### Turn 139 — shadows you can see (bias, box, jitter, hemispheric ambient), doors cut out of the car body

Report: (1) "the shader should have dynamic shadows and better ambient lighting, buildings and models must cast
shadows"; (2) "doors should be part of the vehicle body instead of extra tiles — cut the model and let its fragments
open as doors".

**1. The shadows existed, but you couldn't see them — three numbers.**
The shadow in the shader is `shape = uShadeLo + (1 − uShadeLo)·N·L·shadow`, so a shadow only *reduced* light down to
`uShadeLo`. Three things combined to make nothing visible:
- `mShadeLo` = **0.70** in daytime → a shadow is a 25 % drop, which the eye reads as nothing. Now **0.46** in daytime (`0.46 + 0.36·night`,
  at night still soft);
- shadow box **±140 cells** (280 across) and 260 along the light: texel 27 cm, and the bias in normalised depth units
  (`0.0006..0.0025`) is **0.15–0.65 cells** — more than the height of a car (0.35) and a pedestrian
  (0.39), so thin objects couldn't cast a shadow at all. The box is now **±60 cells** and ±80 along the light
  (texel 9 cm), and the bias is **computed from the slope**: `(2·extent·texel)·(0.9 + 3.0·tan)·/ range`, i.e. a few cm on a
  roof and more only at an angle — instead of a constant that had to cover the worst case;
- PCF 5×5 without jitter on a flat road gave regular stripes (moiré). The taps are now rotated by a per-pixel hash.
Checked with `REG2_3D_SHADOWVIEW=1` (hour 15:00): a real building shadow across the whole street is visible, without stripes.
`REG2_3D_HOUR=…` sets the hour for checking.

**2. Hemispheric ambient in 3D.** `SceneAmbient(n)` from the core was written but unused — `Shade` took a flat
`uAmbientLight`. Now ambient goes through `SceneAmbient`: roof gets the sky light in full (×1.04), wall less
(×0.92), bottom the bounce from the road (×0.80). Together with the stronger shadow, this gives a clear separation of planes instead of
a flat wall.

**3. Doors cut out of the body (three-box: car / sports / compact / limo / wreck).**
Instead of added planes (`flank_panel` — "tiles"), the doors are **a fragment of the car's own surface**:
- `door_spans()` computes from `door_px` (game table) the range of each leaf once, **before** building the body;
- `with_stations()` inserts loft stations at every door edge (tub and cabin), so no wall crosses
  a seam;
- `tub_material` gives the side walls within the door range material `car_paint_door_<n>`, and `cabin_material` — the side window
  above them `car_glass_door_<n>`: the rotating fragment is skin + door glass, with no extra planes;
- **dark interior** (`box` of `car_trim` inside the tub): with the door open you see the interior, not a hole in the background
  (the solid is closed and its inner walls are culled by backface);
- the remaining types (van, truck, tractor) still get panels (`add_doors` returns early for three-box) — their bodies
  are built with a different loft.
Preview: `REG2_3D_TESTCAR=56 REG2_3D_TESTDOORS=1 REG2_3D_TESTDOORIDX=1` (single leaf).

**Checked:** 83 cars rebuilt (`modelsheet` car_056: 2914 tri, 17 materials — door skin and glass as
separate ranges), taxi in game with closed doors and with one leaf open, `wil/ste/bil` unchanged
(302 705 / 346 625 / 364 015 tri), `upstream_report.py --check` green.

### Turn 140 — shadows from lamps (dynamic light sources at night), not only from the sun

Report: "dynamic shadows cast by the sun and other light sources at night, buildings should cast shadows, and models".

The sun (and moon) already had its shadow map (turn 139: ±60 box, slope-based bias, jitter). A **second
map was added: from the frame's strongest lamp** — perspective, looking along the light.

- `Source/3D/pass3d.cpp`: `BeginLampShadow()` picks a lamp from the frame list (`sDynamicLights`, the same one the
  shader already sums): a beam (headlights, spotlight) within range wins over a regular lamp, otherwise the one closest to the
  eye with the largest headroom; 1024² depth map (`CreateLampTarget`), 60° cone for a beam, **146° for the street lamp**
  (the lamp hangs 1.5 cells above the road and shines 5 cells across — at 60° the shadow covered only 2.5 cells of its
  pool), `far = range × 1.15`.
- `shader_common.cpp`: `ProjectLamp` (in VS next to `ProjectLight`) and `ShadowLamp` (in FS). `uShadowPass` now has three
  values: 0 view, 1 sun, **2 lamp** — the same shader and the same geometry (blocks + models) go to both maps.
  In `Shade` the lamp shadow multiplies only that one lamp's contribution (`i == uLampIndex`): the rest of the light stays.
- `frame3d.cpp`: after the sun pass `BeginLampShadow() → Draw(world) → Draw(models) → EndLampShadow()`; with no lamp
  nearby (daytime) nothing is drawn.

Three bugs along the way (all caught on screenshots, not guessed):
1. `ProjectLamp` had `w = 1` with depth clamping — a wall passing over the lamp left a depth triangle across
   the whole map. Now full perspective (`w = z`), the GPU clips everything behind the light itself;
2. the world's "void floor" plate (added in `PortWorld3D::Draw` at every level) lay 0.5 cells under the lamp and
   smeared out the whole street — the lamp pass skips it too;
3. bias: the depth pass shifts the surface by 0.04 cells along the normal (as for the sun), while the bias was smaller
   than that → the entire light pool was "in shadow". Now bias computed in cells: `(texel×1.6 + 0.06)/range`.

In addition, the **cull in the lamp pass** computes a sphere around the lamp (`LampShadowCentre`/`LampShadowReach`), not the camera
frustum — the lamp pool lies below/next to the camera, outside its frustum, so a camera-based cull put nothing into the map.

Previews: `REG2_3D_LAMPSHADOWVIEW=1` (lamp shadow thermal view), `=2` (depth from the map), `REG2_3D_LAMPSHADOWDBG=1` (which
lamp), `REG2_3D_LAMPSHADOWSHOT=<pgm>`, `REG2_3D_NOLAMPSHADOW=1` (pass disabled).
Checked: standing under a street lamp with a car beside — in the shadow thermal preview you can see the car's shadow on the road, in night colour
a dark patch beside the car; without the pass there is no patch; `wil/ste/bil` unchanged (302 705 / 346 625 / 364 015 tri),
`upstream_report.py --check` green.

### Turn 141 — shadow and light range, 3D target arrow only near the target (no player position arrow)

Report: (1) "the drawing range of light and shadows needs to be significantly increased, buildings must cast shadows too";
(2) "rework the HUD for TPP only: the purple arrow that points to the mission target and to the player's position while driving under a bridge — for targets put the arrow on the target, it should activate only near the target, and disable the one showing the player's
position; in top-down we leave it as before".

**1. The sun shadow covers the whole view.** The box from turn 139 (±60 cells) fixed the bias, but the box's own edge
fell one and a half blocks from the character: the shadow vanished (fade `smoothstep(0.78, 1.0, edge)`) already ~47 cells away, so
the far half of the street was in sun and the near half in shadow. Now:

- `Source/3D/pass3d.cpp`: `kShadowExtent` 60 → **130** cells, depth along the sun **±(extent+20)** (was ±80).
  At 4096² the texel is 6 cm, and the bias in the shader is **computed from the texel** (`2·extent·texel·(0.9+3·tan)/range`), so
  the bigger box doesn't return to the self-shadowing the old ±140 had (the constant bias was to blame there, not the size).
- `REG2_3D_SHADOWEXTENT=<cells>`: shadow range is a single switch (default 130) — `ShadowExtentCells()`,
  from which `uLightExtent`, `mLightDepth` and the sun pass cull take their values (`world3d.cpp`: `ShadowExtent() + 8`).
- `REG2_3D_SHADOWEXTENT=60` vs `130` in `REG2_3D_SHADOWVIEW=1` (HOUR=10): at 60 the building's shadow ended on the road
  in a fade arc, at 130 it reaches the frame edge; measured: shadow pass 0.63 → 0.94 ms (2414 → 6294
  batches), frame 9.0 → 10.0 ms.

**2. Light range.** The frame light list took lights from the game grid within a square of **±30** cells from the character and
rejected those farther than 30 (`frame3d.cpp`). Now `kLightReach = 64` cells (square ±64, filter 64²), buffers 256 → 1024
(`grid`, `frameLights`, `order`, `score` — as `static`, so as not to put 40 KB on the stack). The selection of the best 16
(`score = radius·bright/(dist+0.5)`) is unchanged, so closer street lamps still win; farther streets stopped being
lit by ambient alone after dusk. Checked with `REG2_3D_LAMPDBG=1` (HOUR=23): 16 lights, including those
15–30 cells from the character.

**3. HUD in 3D mode: target arrow on the target, only near it.**
- `Source/3D/frame3d.cpp`: `TppArrow(target, character, &screenX, &screenY, &sin, &cos)` — projects the target through its own
  3D camera onto HUD pixels (`ProjectToHud`, the same space in which `ProjectWorldToScreen_Hud_4B90E0` draws)
  and returns the sprite's "up" axis in those pixels (character→target direction, as in top-down). `false` when the target is
  farther than `REG2_3D_ARROW_RANGE` cells (default **30**), behind the camera or off-screen — then in 3D the arrow simply
  isn't there (the compass shows the direction anyway, and the ring around the character behind the head says nothing).
- `Source/Hud.cpp` (`Hud_Arrow::Service`, hunk marked): when `PortFrame3D::TppActive()`, instead of the ring
  around the player we set `mScreenPosX/Y` from `TppArrow`, and `mRotation = atan2_fixed(sin, cos)`; `mTargets.mIsVisible`
  only then. The top-down path is unchanged.
- `Source/Hud.cpp` (`Hud_UnderRoofArrowMarker::Update`): in 3D `mPedUnderSolid = false` — there is no player position
  arrow under a bridge roof (the model under the roof is visible; in top-down it still is).
- `Source/3D/frame3d.cpp`: `REG2_3D_ARROWDBG=1` prints the arrow state on every change ("7.8 cells away, shown at
  535.4,374.0" / "36.8 cells off … hidden" / "behind the camera: hidden" / "off the screen …").
- `port/src/minimap.cpp`: `REG2_3D_WAYPOINT=x,y` sets a waypoint from the environment MAP (hunk marked) — the only
  way to test the arrow without clicking on the map. Note: `port_minimap_only=1` in the registry (`HidesArrows()`)
  hides the waypoint arrow in 3D too; mission arrows (`mArrows.DrawArrows`) are not affected.

Checked (test registry with `port_minimap_only=0`): waypoint 7.8 cells ahead of the character → cyan arrow on the
road, parallel to the camera axis (screenshot); 36.8 cells → `hidden`; behind the camera → `hidden`; top-down → ring around the
character as before. `wil/ste/bil` unchanged (302 705 / 346 625 / 364 015 tri), `upstream_report.py --check`
green (23 patches in `docs-3d/upstream`).

### Turn 142 — TPP brightness matched to top-down: eye-facing normal instead of `gl_FrontFacing`, sun shape relative to a flat surface

Report: "the 3D render is too dark compared to top-down, first match the TPP colour palette to top-down, e.g. compare
brightness and colour of textures in the same places at the same time of day".

**Measurement first.** New tool `tools/audit/audit_colour.py`: the same stops in 3D top-down (`REG2_3D_TOPDOWN3D`) and in a
game frame (`REG2_2D_SHOT`), crops matched by search with `audit_textures.compare`, mean RGB and the 3D/2D ratio
per channel. On the old code: **0.36–0.50** at every hour (8:00 0.39, 12:00 0.39, 15:00 0.39, 18:00 0.42 —
ratio identical at every hour, channels equal, so the problem isn't in hue or the sun).

**Cause: `if (!gl_FrontFacing) { n = -n; }` in `Shade`.** The world has normals computed from winding (the sign "whatever came
out" from block capture, `world3d.cpp`) and relies on the shader flipping them toward the camera — while the 3D camera has
a **mirrored basis** (`right = up × fwd`, see `BuildCamera`), so `gl_FrontFacing` says the opposite of "toward the camera" here.
Effect: **every** visible surface had its normal pointing away from the eye → `ndl = 0` → `shape = uShadeLo` (0.46) over
the whole image: the level darkened by half at every hour, and the sun shape and shadows never reached the colour at all
(only `REG2_3D_SHADOWVIEW` saw them, because that path doesn't flip the normal). Same for models
and glass fresnel (`models3d_draw.cpp`).

- `Source/3D/shader_common.cpp`: `Shade` flips the normal **toward the eye** (`dot(n, uEye - world) < 0`), regardless of the
  view handedness; same in `models3d_draw.cpp` for glass.
- Same file: the sun shape is measured **relative to a flat, lit surface**, not relative to the sun's own
  angle: `sunShape = ndl · shadow / max(uSunDir.z, 0.02)`, `shape = uShadeLo + (1 − uShadeLo)·clamp(sunShape,
  0, 1.2)`. A flat surface in sun = 1.0 **at every hour** (previously with the sun at 0.1 the whole street was at
  0.51 of top-down brightness), a wall facing away from the sun and a shadow = `uShadeLo`, a wall facing a low sun up to 1.1.
- `Source/3D/scene_shader.cpp`: `SceneAmbient` — roof exactly 1.0 (was 1.04), wall 0.93, bottom 0.84; only
  this one shader calls `SceneAmbient` (top-down doesn't), so the top-down view is unchanged.
- `Source/3D/frame3d.cpp`: `mShadeLo` 0.46+0.36·night → **0.70+0.14·night** (at 0.46 a shadow is a 54 % drop, and 0.46 was
  chosen earlier when the whole image sat on the floor anyway); minimum sun elevation 0.10 → **0.35** (`sMinSunZ`,
  `REG2_3D_SUNZ`): at 18:00 — the hour the game clock starts at — a sun at 0.10 put the whole street in the shadow of its own
  buildings, which top-down (flat, without shadows) never shows. Switches for measurement: `REG2_3D_SHADELO`,
  `REG2_3D_SUNZ`, `REG2_3D_LIGHTDBG` (what the shader actually gets).

**Checked** (`tools/audit/audit_colour.py --step 48`, stops matched): 12:00 → **1.01**, 15:00 → 0.93, 8:00 →
0.91, 18:00 → **0.82** (before: 0.36–0.50). With `REG2_3D_SHADELO=1.0` (without sun shape) 18:00 → **1.03–1.04**, i.e.
the constant matches top-down, and the remaining 18 % is shadow (0.70) over about 30 % of the streets. Shadow in colour is now visible
(ratio of shaded to lit asphalt 0.53–0.60 in the 18:00 screenshot); `REG2_3D_SHADOWVIEW=1` unchanged. Daytime
in TPP looks like top-down (asphalt, pavement, walls), the car and pedestrian are brighter than they were (same `Shade`). Night (3:00)
without regression: lamps shine, ambient cold as in top-down (0.095 0.098 0.106). `wil/ste/bil` unchanged
(302 705 / 346 625 / 364 015 tri), `upstream_report.py --check` green (no `Source/` file this turn).

### Turn 143 — two lighting modes for both views: shared sun core, modern top-down, missing texture under the balcony (checked)

**1. "Missing texture under the balcony" — in this build the wall is closed.** The report (screenshot: cell 156,160
lvl 2, `see 157,161 lvl 2 z tile 64`) was checked at the same place and the same hour: `REG2_3D_TRIDBG` on
(158,161)/(157,162) lvl 2 shows a wall with door tile 538 and borrowed 522/524 at the corner,
`REG2_3D_HOLEVIEW=1` gives **0 magenta pixels** in that frame, and `REG2_3D_WALLCHECK` in `wil`/`ste`/`bil` finds
**no** flat wall with an open neighbour without a texture (all 5591 walls without a tile have a
covering). The minimap in the user's screenshot and in ours is the same (same region, same kind); our frame has a
textured door at that spot. The black patch in the user's frame has exactly the colour of "sky below the horizon"
(`colour *= 1 − 0.93·smoothstep(0, 0.06, −ray.z)` in `kSkyFS`) — i.e. a geometry hole that the current build doesn't
have. To be re-checked on a fresh binary; if it returns: `REG2_3D_WALLCHECK=<csv>` + position from the HUD.

**2. New lighting mode, two levels: `classic` / `modern` (`Source/3D/lighting3d.cpp`).** `REG2_3D_LIGHTING`
(default `modern`) reads a single switch, and both views ask about it in the same place
(`PortLighting::Modern()`). `classic` is the original's flat light: no sun, no shadows, no specular and no
water rippling — in TPP and in top-down (`uModern = 0` in `SceneSpecular`, `SceneSunTerm` then returns 1.0).

**3. The core took over the whole sun block.** `Source/3D/scene_shader.cpp`: declarations
`uShadeLo/uModern/uLight*/uShadowMap/uShadowTexel` moved above `SceneSpecular`, so core functions can
use them; `ShadowCoord`, `SceneShadow` (5×5 PCF, angle-based bias, edge fade) and the new
`SceneSunTerm(n, world, out ndl, out shadow)` are now in the core and **both** views call the same function.
`shader_common.cpp`: `Shade` calls `SceneSunTerm`; `world3d.cpp` (`SHADOWVIEW`) calls `SceneShadow`;
`pass3d.cpp/.hpp`: `LightUniforms` got `mModern` (filled by `UploadLight` from `PortLighting::Modern()`).

**4. Top-down in modern mode** — new `PortFrame3D::TopDownLighting()` (called from `gbh_BeginScene` →
`GLRenderer::BeginScene`, i.e. **before** the frame's first tile, because `PresentTpp` is too late):
- `UpdateLighting(focus)` — the same hour, sun, weather as in TPP (one function for both views; extracted from
  `PresentTpp` already this turn);
- its own sun depth pass over the blocks (`BeginShadow` → `PortWorld3D::Draw` → `EndShadow`) and `BakeWorld()`,
  so top-down has something to shadow, and **buildings cast shadows in the top-down view too**;
- the "eye" for Fresnel and the half-vector is the GTA2 camera (south of the character, ~45° down, north at the top) —
  set only for those values (`SetCamera`), the tile projection stays the game's;
- `gl_renderer.cpp`: `kSceneFS` calls, in modern mode, `SceneSunTerm` (normal from
  `cross(dFdx(vWorld), dFdy(vWorld))` — a tile is a quad in the world, so a wall has a horizontal normal),
  `SceneSpecular` and, for water tiles, `SceneWater`; the tile light (`LightSum` + `uAmbient`) is multiplied by
  `uSunColour · shape`;
- the light block goes to the scene program through **the same** `PortPass3D::UploadLight` (units: 1 = shadow map,
  2/3 = AO, 4 = AO bake, 5/6 = light grid — nothing clashes), and during the 3D pass `uModern` is zeroed in the scene
  program so a stale block from TPP doesn't light the map;
- water in top-down: `RTexture::mWater` (new field) set in `gbh_api`'s `Resolve` via
  `IRenderer::SetTextureWater` (`renderer.hpp`, method with an empty default body) based on
  `PortWorld3D::IsWaterTexture` — the same list the 3D world takes from; the scene program gets
  `uWaterTile` on every draw (it's per-draw state, not per-batch);
- `BeginScene` restores state after the shadow pass (`BindTarget`, `ApplyClip`, `glDisable(GL_DEPTH_TEST/CULL_FACE)`)
  — the pass leaves its own FBO, 4096² viewport, depth test and disabled scissor;
- **the top-down shadow box is 26 cells** (`kTopDownShadowExtent`, `PortPass3D::SetShadowExtent`; the 3D pass
  returns to 130) and is centred on a whole cell, and the map is drawn **only when the character enters another
  cell or the sun moves** — the blocks don't move, so the image is still accurate, and the depth pass
  disappears from almost all frames. Measured (240 frames, offscreen): **5.0 ms/frame** in modern top-down
  vs 2.3 ms in classic (the difference is 5×5 PCF `SceneShadow` on every tile pixel), plus ~1.3 s one-off for the bake
  and world upload on the level's first frame;
- new switch `REG2_3D_TDSHADOWVIEW=1`: top-down shows **its own** numbers instead of the image
  (R = sun shape, G = shadow, B = N·L), so that "why is this wall dark" has an answer in this view.

**5. Water telemetry**: the bake now logs `water: 12 tile textures, 4860 cells (first 54,0 lvl 0)` (previously only
the texture count) — without a cell with water there's no way to look at the rippling.

**Checked** (headless runs, `SDL_VIDEODRIVER=offscreen`): `world baked: 302 996 triangles, 820 tiles`
identically in TPP and top-down (the same number in both modes = the bake didn't change when it was moved to the start of the
frame; `water: 12 tile textures, 4860 cells`). A measurement note: **between runs the district and tile style change** at
the moment of the screenshot (same waypoint, different image — the game loads the district after a teleport), so means
from two different runs aren't a comparison; all pairs below are from one material (60 frames):
top-down `modern` vs `classic`: means **86.8 vs 88.1** (the difference is the sun shape on walls, not base
brightness); with `REG2_3D_SHADELO=1.0` (without shape) **89.2 vs 88.1** — the constant matches the classic one. Shadow: in
`REG2_3D_TDSHADOWVIEW=1` at 8:00 channel G (shadow) has a mean of 26.7/255, 50 % of the image in shadow, the building's shadow crosses
diagonally across the street, and the building's top is in sun; previously (130-cell box) the same preview gave
blurry patches. TPP without regression: `modern` vs `classic` mean diff 2.48, 90 thousand px > 8 (identical to before this
turn). `tools/audit/audit_colour.py` (both views modern, 15:00): 3D/2D brightness ratio **1.05** (stops 1.04 /
1.02) — TPP isn't darker than top-down in the new mode either. Three registries (`game_wil`, `game_ste`, `game`)
in modern top-down: `exit 0`, zero shader errors, 302 996 / 347 381 / 365 106 triangles. `upstream_report.py
--check` green (24 patches in `docs-3d/upstream`).

**To view manually**: water rippling in top-down (a cell with visible water is needed — the first one from the registry is
54,0, but it's hidden by buildings).

### Turn 144 — "Bug" (model 8) reworked from a van into a Beetle: new `beetle` type, a dome instead of three solids; `modelsheet` previews with game textures

Report: "this car from above looks like this [sprite], and in reality it should look more like a Beetle, but
you made a van out of it, fix this model". Model 8 ("Bug", sprite 8, 30×52 px) went through `build_threebox` with the type
`compact`: tub + vertical cabin with a flat roof + separate boot — hence "van".

**Sprite measurement.** Rows in the spec are in the `spritescan` frame (art flipped, row 0 = front of the car): hood 11..33 %,
windscreen 35..41 %, roof 41..84 %, rear window 85..89 %, tail 90..103 %. The plan (15 stations) has 0.201 half-width
over the wheels and 0.188 in the middle — the wheel arches are already in the sprite silhouette.

**1. New `beetle` type** (`tools/cars/vehicle_types.py`: `8: ("Bug", "beetle", "bug")`, `tools/cars/vehicle_profiles.py`:
`beetle {height 0.88, belt 0.62, top_scale 0.38, …}`) and `build_beetle()` in `tools/models/blender/build_car.py`:
- **one dome** (`loft_dome`) from the hood to the rear bumper — no tub, no separate cabin, no boot; the roof
  line is given by `smooth_profile` (monotonic Fritsch–Carlson cubic) through points from the sprite bands: front
  0.36 → hood → screen 0.63→0.90 → peak 1.00 at 60 % of length → rear window 0.88→0.72 → tail 0.33;
- **egg-shaped cross-section** (`dome_section`): widest at 42 % of height, narrowed upward (crown 0.38 half-width)
  and undercut at the bottom (`sill` 0.72). `rounded_section` from previous versions is a box with rounded upper
  corners — on a Beetle it reads like a "hat on a box";
- **wheel arches** are separate lofts on each wheel (reaching 0.995 of the sprite silhouette), trimmed so they don't run
  onto the doors (`door_lo`/`door_hi` from `DOORS`), with **round headlights** (tubes, `LAMP`) on the front and small
  tail lights on the rear; sills between the wheel arches; thin bumpers; doors cut out of the dome's mantle
  (materials `car_paint_door_*` / `car_glass_door_*`), as in `build_threebox`.
Result: `assets/models/car_008.glb` 4098 tri, 0.409 × 0.412 × 0.823, 13 materials, plan IoU **0.950**
(was: 2726 tri, 0.398 × 0.371 × 0.828, van). Game: `[models3d] 92 models, 197471 triangles, 0 failed`.

**2. `tools/models/modelsheet.py`: previews with game textures** (`views_<model>_tex.png`). Until now the sheet coloured
materials (paint red, glass navy…), so the shape was decided "dry". Now from
`--cars`/`--atlases` a second sheet is produced, in which the model is textured with **the same sprite, by the same plan
projection the renderer uses** (`models3d_draw.cpp`: `PlanUv`/`PlanRimUv`) — the `SpritePainter` class: the top reads the
sprite as a plan (`u = x/width + 0.5`, `v = 0.5 − z/length`), the sides the sprite's outermost columns (edge band) with
a blend into the panel colour, the front/rear the first and last row; a transparent texel leaves the material colour.
The side strip is approximated here by the sprite columns alone (the renderer adds its own rim/end textures) — for judging the
silhouette and where the windows, roof and lamps land, not as a second renderer implementation. The whole set (92 models)
passes without errors, min. plan IoU among cars 0.832; for `car_008` 0.950.

Checked: build clean, `upstream_report.py --check` green (no `Source/` or upstream file was touched this turn),
the game loads 92 models without errors. Further shape iterations are done using only `modelsheet.py` (without launching the game, as noted).
### Turn 145 — doors from the game code and from its own animation: `tools/cars/doors.py`, `atlas_car_open` cells, hinges in `extras`, panels in vans/buses

Report: "check in the code how many doors a given vehicle has and where they are, a bus for example also has flaps at
the back. every car sprite has a door-opening animation in various frames and every car has it, and in that place I want doors added to the model,
from the sprite you can also determine exactly where the hinges are and how long the doors are".

**1. What the code says (`Source/`):**
- door count and positions: `car_info.num_doors` + `door_info {char_type rx, ry}` via
  `gGtx_0x106C->get_car_door_data(idx)` (already in the specs as `doors` / `door_px`);
- `Car::GetDoorWorldPosition`: `rx` is the side (px from centre), **wrapped by one cell** — `|rx| >= 64` → `rx ±= 64`.
  That's why `rx = 64` (vans, box truck, medicar, SWAT van) means doors **in the rear wall** (after wrapping 0), and `rx = 84`
  in the bus is the side of the 40-pixel sprite;
- door animation in 2D is a **delta on the sprite**: `Car_Door::AnimateOpening/AnimateClosing` set the bits
  `kDoorFirstDeltaIdx_61A808 = {7, 24, 11, 28}` (4 frames per door), and `DamageAreaFlags::ApplyDamageDeltas` applies
  `sprite_delta::ApplyToPixels` (bits < 22) or `ApplyMirroredToPixels` (bits ≥ 22 → doors 1 and 3 use the same
  mirrored graphics, `delta_idx - 17`). So the door graphics **exist for every car** and are a picture of the door
  opening — from them follows the door length and which end the hinge sits on.

**2. Dumping the door frames** (`DumpAtlases`, `Source/3D/frame3d.cpp`): new pass `atlas_car_open.*` —
`open_<model>_d<door>_f<frame>` (714 entries): base + delta applied to its pixel side (256-wide, like
`CopyPixels`), through the base palette (`PlacePaletted`). There is no frame 0 — the closed body is in `atlas_car`.

**3. `tools/cars/doors.py`**: measures from the frames (f4 = fully open): pixels changed inside the silhouette = the
**door opening** (row range), pixels changed outside the silhouette = the leaf — the end of the opening closest to the leaf is the
**hinge**. It outputs `assets/specs/cars/doors.json`, which `cars.py --dump-spec` puts into the spec as `door_art`
(together with `z0`/`z1`/`hinge_z` in cells; `row 0` = rear of the car, because that's how the game draws it).
Measured: 167 of 175 side doors (8 without a delta: 32, 33, 42 — those stay with the old estimate), plus 5 doors in the
rear wall. Examples (cells): Bug 8 → −0.094..0.109 hinge at the front; Taxi 56 → front −0.156..0.047 and rear
0.062..0.281, both hinges at the front; Bus 11 → front door −0.620..−0.109 **hinge at the rear**, rear left
0.139..0.574 hinge at the front; Van 68 → −0.289..−0.122 and 0.106..0.319; Karma Bus 86 → rear door hinge at the rear.

**4. Model**: `door_spans()` in `tools/models/blender/build_car.py` now takes the opening and hinge from `door_art` (the old
estimate stays for doors without a delta), and `side = 0` means a door in the rear wall (`REAR_DOORS`). `add_rear_doors()`:
two leaves `car_paint_door_<n>` on both sides of the axis, just behind the rear wall, each under its outer edge.
Bug fixed: `build_onebox` **did not set `belt_line`**, so `add_doors()` returned early — vans and buses
had no doors in the model at all (after the change they do: 068, 011, 004 get door panels and glass).

**5. Hinge in the renderer** (until now `models3d_draw.cpp` always assumed the front edge: `mDoorHinge = mMin[2]`):
- `tools/models/blender/build_car.py`: doors from `hinge_rear` get `extras.hinge = "rear"` on the `car_paint_door_<n>` /
  `car_glass_door_<n>` materials (export with `export_extras=True`);
- `models3d.hpp/.cpp`: `Material::mHinge` read from `extras.hinge`;
- `models3d_draw.cpp`: hinge end from `mHinge` (`mMax[2]` vs `mMin[2]`), and merging panel+glass into one hinge
  also groups by the **sign of x** of the hinge (`slot = (door & 3) * 2 + (x < 0)`) — the two leaves of the van's rear doors have
  separate hinges and open outwards (`mDoorSide`).

Checked: 83 cars rebuilt (`build_models.py --only car`), `modelsheet` 92 models without errors, 0 inverted
winding, plan IoU min 0.832 / avg 0.930; `[models3d] 92 models, 199917 triangles, 0 failed`; `upstream_report.py
--check` green. Cars with `doors > 0` without door panels: only **Tank (54)** — `build_tank` doesn't build with `add_doors`
(to be done together with the rest of the tank shape).

**6. Window glass (user's decision: follow the body shape, have their own highlight).** `models3d_draw.cpp`:
- glass on a **vertical wall** (side window) takes the **glass colour** (`uColour`), not the sprite plan — the sprite from above
  draws only the front and rear windows, and the sides are a band of body edge, so the side windows were painted in the
  body colour;
- glass gets its own, tight highlight (`spec 0.18`, `shininess 96`) **by material name** (`glass`) — previously
  the condition looked at transparency in the file (`baseColorFactor.a < 0.85`), but the builder writes glass with alpha 1.0, so
  the windows had the paint's highlight. The sky Fresnel stays (0.12).

**Left for later (from the same request):** first the outline from the sprite silhouette, then the heights; a review
of the remaining types (trucks, taxi, beetle as templates); tank doors (54) — `build_tank` doesn't get them.

---

## Turn 146 — door glass together with the doors, outline from the silhouette (plan) for the tank, tanker and all cars

Request: "doors also have glass, so the side windows should follow the doors when opening" + continuation of the outline
from the sprite silhouette ("first the outline, then the heights").

**1. Glass in the doors.** In the models the doors are already two panels: `car_paint_door_<n>` and `car_glass_door_<n>`, both in
the same z range (the window band above the belt line). The renderer (`models3d_draw.cpp`) recognises doors **by name**
(`strstr(name, "door_")`) and merges the hinge by `slot = (door & 3) * 2 + (x < 0)`, so the door glass rotates by the same
`uDoorAngle` around the same hinge as the paint — otherwise the glass "slid off" the panel. Checked for all cars
with doors: 068, 011, 056, 008 have pairs `car_paint_door_n` + `car_glass_door_n`; the only doors without glass are **Tank
(54)** (no windows — correct). Cars with no doors at all: 006/061 (trains), 055 (tanker), 065/066 (trailers),
072–081 (wrecks and dummies) — their sprite has no door-opening frames, so it should stay that way.

**2. `tools/models/modelsheet.py --doors`** — a preview of open doors **without running the game** (rule: we judge models
with offline tools). `open_doors()` in modelsheet repeats the renderer's rule: hinge = outer wall of the panel
(`x` from the edge, `z` from `extras.hinge`), slot by the car's side, rotation `0.72 × 1.30 rad × side`, and it rotates all
primitives named `*door_<n>*` (paint + glass). Result: `views_<model>_doors.png` (13 views, like the normal sheet).
In `report.json` the fields `door_materials`, `door_glass_materials`, `doors_opened` (hinges of each leaf) were added.
Door materials got a colour from the family (`car_paint_door_0` → `car_paint`, `car_glass_door_0` → `car_glass`), because in
the file they have a white `baseColorFactor` and the sheet showed them in white.
Checked: Taxi 56 — 4 leaves, in the top view they open symmetrically outwards, the glass travels with the paint;
Bus 11 — 3 leaves (front with hinge at the rear); Bug 8 — 2; Van 68 — 4.

**3. Outline from the silhouette (plan) — worst cars.**
- `TUB_NARROW` 0.97 → 1.00 in `build_car.py` (the body was 3% narrower than the sprite — blue bands on
  `plan_*.png`); after the change average IoU of cars 0.9353 → **0.9369**.
- **Tanker (55)**: new `loft_dome` with `dome_section` computed the radius from the height (`min(half, (h−base)·0.46)`), so the
  plan was 20% narrower than the sprite (IoU 0.823). The barrel is round: radius = **half width from the silhouette**
  in a given row, the height follows from it (`centre_y = base + 0.7·wheel_r + 0.92·r_max`). IoU 0.823 → **0.973**.
- **Tank (54)**: the hull took the `smoothed` stations (without ×0.94) and got doors on the sides (`flank_panel`, hinge in
  `add_doors` from `door_art`) — it has 7 materials (was 5, now with `car_paint_door_0/1`), IoU 0.933.

**4. Body width = sprite silhouette, not fitted sections.** `build_car.py` took the half width of a station from
fitted sections (`half_start/half_mid/half_end`), which smoothed out real silhouette changes: the Jefferson (31) waist
from 0.144–0.17 cell turned into a straight roof taper (0.76 instead of 0.84 at the front), the flatbed (58) cargo box was
4% too narrow. Changes:
- `tools/cars/cars.py sample_rows`: station = **median** of art rows between two neighbours (not a single row — that
  hit a notch and dented the side; the median keeps the waist and dither drops out); **25** stations instead of 15
  (`STATION_COUNT`), because the silhouette ends narrow in the last two rows;
- `tools/models/blender/build_car.py`: the body stands directly on those stations (the fit block from sections and the functions
  `section_profile`/`section_half_width` removed, `cuts` only for reading the art). Sections stay in the spec
  (`tools/cars/spritesections.py`, `tools/cars/sprite_study.py`).
Change measured on 15 cars before rebuilding the whole pool (IoU fitted → 25 stations): 058 0.877 → 0.920,
017 0.900 → 0.933, 031 0.899 → 0.921, 038 0.889 → 0.925, 055 0.973 → 0.981, 056 0.972 → 0.978, 008 0.949 → 0.954,
007 0.907 → 0.918, 068 0.913 → 0.923, 035 0.901 → 0.905, 011 0.972 → 0.973; unchanged 003/052/054/064.

**State after the turn:** 83 cars rebuilt (`cars.py --dump-spec` + `build_models.py --only car`), average plan IoU of cars
**0.941** (was 0.937; min 003 Pacifier 0.886, 078 wreck 0.887, 036 0.894, 052 0.898, 006 0.899, 064 0.903);
`cmake --build build-3d-linux` + headless smoke: `[models3d] 92 models, 267155 triangles, 0 failed` (triangles
more by 1/3 — 25 stations instead of 15); `upstream_report.py --check` green.

**Next (from the same request):** 003 Pacifier (0.886) and 078 wreck — end shapes (ears/cuts) from `--plan`;
then heights from the side profile and a review of types (truck, taxi, beetle as templates) and glass where the
sprite has no window texture.

---

## Turn 147 — cars: silhouette without "halo", peds: muted colours and 7 haircuts, sound from the TPP camera, stronger shadows

**1. Cars — outline from the silhouette the game really sees (`tools/atlas/atlas.py`).** `art_box()` took the bbox of the alpha channel > 0, and
the sprites have their **own soft shadow** around the car (alpha 2..54, RGB 0) — for the game that's transparent (`SpritePixel`:
< 0x80 = no colour, so `SpriteBounds` counts only the silhouette). The model therefore got ~6% extra length
from the "halo" and the plan was longer than what top-down draws (red bands on `plan_*.png` — 003, 052, 036, 078).
- `atlas.art_box`: bbox by alpha **≥ 128** (`ALPHA_SOLID`); `cars.py` recalculates `art_px`/`cells_per_px` from it
  (silhouette → full car outline from the table, just as the renderer does in `FindSpriteTexture`: rect = wrapped
  ≥ 0x80 → `uPlanRect`), so the UV map on the roof matches the model to the texel;
- `tools/models/modelsheet.py`: `sprite_art()` with the same threshold, **and the fixed z-axis flip** in `plan_overlay`/
  `plan_iou` — the art has **first row = rear of the car**, and the model has the front at −z (renderer: `v = 0.5 − z/length`),
  so the comparison was mirrored along the car (van waist "at the rear" instead of the front). Now consistent with the renderer;
- `tools/cars/doors.py`: door rows counted from the top of the silhouette (not the canvas) — the doors shifted by ~1–2% (Taxi 56
  front −0.172..0.047, rear 0.047..0.281; hinge −0.164 and 0.055);
- 83 cars rebuilt (`cars.py --dump-spec` + `build_models.py --only car`).

**Measurement after the fix (83 cars, plan IoU vs silhouette ≥ 0x80, z axis consistent with the renderer): average 0.962**
(min 061 train-flatcar 0.907, 059 locomotive 0.928, 066 transporter 0.929, 038 Big Bug 0.932, 036 0.933,
006 0.933, 070 0.936, 017 0.937). The previous "0.941" was calculated on mirrored art with halo — the cars were better
than that measurement showed; the metric fix didn't change the models for the worse (average for the same models:
0.941 → 0.956 after just the axis flip → 0.962 after the bbox ≥ 128).

**2. Peds — muted colours.** `models3d_draw.cpp`: the ped slot colour (shirt, pants, sleeve 0.42; shoes 0.50;
skin 0.82; hair 0.90) is pulled towards its own grey (luminance) while keeping the hue, ×0.94 brightness;
`REG2_3D_PEDMUTE=<0..1>` (1 = sprite colours unchanged) for comparisons. The sprite palette is poster-like, on a shaded
body in daylight it screamed.

**3. Peds — 7 haircuts (`tools/models/blender/build_ped.py`, `ped_hair_0..6`).** There were 3 (short, long, cap), now:
0 short, 1 long, 2 cap with visor, 3 **buzz cut**, 4 **afro** (ball of hair over the crown), 5 **ponytail**
(tail at the back, loft), 6 **mohawk** (bare sides, crest along the crown). Renderer: `variant <= 6`, `mHair % 7`;
`frame3d.cpp`: hash `% 7`, player defaults to short hair, `REG2_3D_PLAYERHAIR=<0..6>` selects his style.
Ped model: 3296 tri (was 2478), 14 materials. Checked: `modelsheet --hide` (new switch: hides
materials by name) — 7 sheets, each haircut different; in the game `REG2_3D_PLAYERHAIR=4/6` shows afro/mohawk.

**4. Sound — listener is the TPP camera (`port/compat/src/miles3d.cpp`, `frame3d.cpp`).**
- `Miles3D_SetListenerPose(active, x, y, height, fwd, up)` — at the 2D listener SET by the game (character on
  the map plane) the game submits sounds; the TPP camera stands elsewhere and looks elsewhere, so the listener position
  in OpenAL is the **camera**: `(dx, height − 5, dy)` and orientation with vector `at = −M(fwd)`, `up = M(up)` (the map of game axes→OpenAL
  is a reflection, hence the minus at `at` — otherwise left/right are swapped). Volume still comes from the 2D distance
  in the plane from the character (`mPlaneDistance`, `AL_ROLLOFF_FACTOR=0`) — the player hears what is close to the character, not
  the lens;
- `frame3d.cpp`: the call after `BuildCamera` (from `pPed->get_car()`/`get_cam_x/y()` like `InterrogateAudioEntities`),
  reset in `TopDownLighting` when the 3D mode disappears; TPP **enables** 3D sound (game option `do_3d_sound`) for the duration of its
  operation and restores the player's state when switched off; `REG2_3D_SOUNDDBG=1` logs the listener pose (every 60 frames).
- Smoke: `3D sound: OpenAL Soft with EAX reverb`, `[sound3d] listener at camera: rel 0.00 −0.68 (height 2.41),
  fwd 0.00 1.00 −0.06, up 0.00 0.06 1.00, 3d sound 1`.

**5. Shadows — stronger and without eating short shadows (`Source/3D/scene_shader.cpp`, `frame3d.cpp`).**
- **Biasing to the receiver plane**: `SceneShadow(world, n, ndl)` computes for each of the 25 PCF samples the depth
  of the plane the fragment lies on: `z + du·kx + dv·ky`, `kx = −(n·R)·2E/(n·F)` in depth-range units.
  The old bias grew with slope (`texel·(0.9+3·slope)/range`) and at sun 0.35 ate every shadow shorter than
  ~0.5 cell (kerb, fence, legs, low wall); now the bias is 4.5 cm. (The first version had `kx` without dividing
  by `range` — the roof was half in shadow; caught by comparing with `REG2_3D_NOSHADOWS=1`.)
- **Sun shape**: `mShadeLo` 0.70 → **0.50** in daytime (0.82 at night); a shadow is half the brightness, not 30%.
- **Sun track**: instead of a fixed tilt `y=−0.45` and `z=sin` with clipping — elevation `0.20 + 0.58·sin(h)` (noon
  0.78, not 0.91), azimuth rotates east→south→west; the shadow at 12:00 is ~0.8 building height (was 0.45),
  at 15:00 ~1.4, at 17:00 ~2.7. The sun still doesn't go below 0.35 (`REG2_3D_SUNZ`).
- Verification: top-down 3D at 16:00, `REG2_3D_FULLSHOT` with/without `REG2_3D_NOSHADOWS=1` → the difference shows shadows
  cast onto the road east of buildings and **clean roofs** (no self-shadowing).

**State:** 92 models, 269517 triangles, 0 errors; `upstream_report.py --check` green (markers in `miles3d.cpp/.hpp`,
26 patches in `docs-3d/upstream`).

---

## Turn 148 — character size: scale from the type reference, not the frame; haircuts with a hairline

Report: "sometimes when I launch the game the player character becomes smaller or bigger; you need to keep an eye on the sizes of npcs and other models and their scale relative to the world".

**1. Cause (measured).** `ReadPedLook` computed the scale from the height of **the shape of the frame the game is currently drawing**
(`pSprite->mpVisualShape->mHeight`), and in the sprite table `sprite_index` the height is **per frame**. A dump of
`REG2_3D_PEDSCALEDBG=1` for the ped type (3): frames 0..39 are 0.16–0.34 cell (0.16 = body on the ground, 0.25 =
standing, 0.31–0.34 = jump/pose with weapon, 0.22 = stride). The result was stored in the type cache **for the whole session**, so
the first frame the game drew after start determined the character size until the end of the game — and it could differ between
runs (0.16..0.34 → scale 0.54..1.15).

**2. Fix.** `PedReferenceHeight(type)` in `frame3d.cpp`: the **reference** height of the type from the same table —
the **mode** of the heights of the first 64 frames (for `ped_3` = **0.250** cell, the same as the standing frame). `mScale =
cells / (0.422 * 0.70)` is computed from it, not from the frame; the frame is only a fallback when the table has nothing. The scale
is therefore constant over time and identical between runs (log `[render3d] ped look: scale 0.85`). All kinds of peds
have `mSpriteTypeEnum = ped_3` (`sprite_types_enum`), so they all get the same 0.25 → **NPCs and the player are the same height**.
- `kPlayerScale` 0.92 → **1.0** (`kCameraDistance` = 0.63, as before with 0.92·0.63=0.685 → the camera frame keeps the
  comment "head in the centre, feet at the bottom").
- **Scale guard**: after computing the scale, log `[render3d] ped scale off: …` once per session when the body falls outside
  0.30–0.45 cell (0.422·0.846 = 0.357 ✓ within norm).
- Screenshot from the game: the player character with dark hair and a hairline, size like the peds around, `scale 0.85`.

**3. Hairline (visible by the way).** `hood()` in `tools/models/blender/build_ped.py` took **one** start angle for
all rings (0.9 rad from the front), so the crown above the forehead was bare — short hair at the front looked like
baldness (the player in default haircut 0). Now `t0` can be a per-ring list: the lower rings stay open to
the face (0.9), the upper ones turn to the hairline above the eyebrows (0.24–0.30); fixed all 6 covering haircuts
(0 short, 1 long, 2 cap, 3 buzz, 4 afro, 5 ponytail) — mohawk 6 unchanged. Peds rebuilt (3 builds), `modelsheet --hide` front sheets: hair visible from the forehead on every haircut; in the game the player by default has haircut 0 with hair.

**State:** 92 models, 269517 tri, 0 errors; 3D sound + listener from the camera work; `upstream_report.py --check`
green.

---

## Turn 149 — verification of the "cut" stained-glass windows (church 65,133) and ped proportions

**1. Stained glass in the church (65,133, plane y=133).** Verified from the data up — the **3D pipeline neither loses nor
distorts a tile**:
- blocks: lvl 2 `mTop = 0x2cb1 → tile 177` (x=65) and `0x2cad → 173` (x=66), lvl 3 `0x2ca7 → 167` and `0x2cac → 172`,
  both `mode 1` (bit 13 = mirror U, like `DrawTopSide` in the game: `kTopSideFlags[1]`), lvl 3 has `slope 0xFC`
  ("slope in the block above" — and there is no block on lvl 4, so treated as flat);
- `REG2_3D_TRIDUMP`: on that wall there are exactly **8 triangles** (one pass per wall, proper tiles,
  `alpha 1` for 167/177) — there is no second layer nor a duplicated tile;
- `REG2_3D_PICK` on the dark fragment of the arch: point (65.74, 133, 3.41) → `uv (16.73, 37.81)` of tile 167, and the tile texel at that place (read from `REG2_3D_TILESHOT=167`) is (167,155,139), after lighting (130,120,105) = the pixel
  in the screenshot. Sampling matches to the texel;
- **the cause of the look is in the art itself**: the stained glass is a collage of 4 tiles (167 + 172 / 177 + 173), with a diagonal painted seam
  in the middle (the assembly `167 over 177` gives exactly this "cut" image); from above the game has the same seam,
  but masks it: **the isometric projection draws 1 wall level as ~1.41 cells vertically** (measurement on a 2D screenshot:
  window 115–120 px wide by 240 px high at ~80 px/cell, i.e. ~90 px per level = 64·√2), while the 3D view draws the
  wall 1:1 (1 level = 1 map cell) → the same tile is in 3D ~1.4× shorter, so the diagonal pattern seam shows
  and the window looks "cut". Nothing in the data or the shader is cut; it's the difference in projection proportions
  (I'm not touching the wall geometry without a decision — changing the vertical proportion of walls changes the look of the whole city).

**2. Diagnostic tools (new):** `REG2_3D_TILESHOT=<tile[,tile…]>` — dumps tile art to PPM (palette
from `PalEntry::mRaw`, offset after `m565`/`mRgba`), `REG2_3D_WALLDBG=<x0,y0,x1,y1>` — for each wall patches: word,
tile, mode, slope, how much geometry the capture gave and whether the bake adds the wall. Both stay in the build, zero cost without env.

**3. Ped proportions ("bow-legged").** `tools/models/blender/build_ped.py`: chest wider (half width 0.050 → 0.0545,
and hips narrower 0.0492 → 0.0484), waist more tapered (0.0422 → 0.0412), head smaller (skull radius 0.0325 →
0.0305 ≈ 1/7 of height, was ~1/5.4). Model: 2102 tri without haircuts, `modelsheet` front/side: clear shoulder outline above
the hips, visible neck; in the game the player: wider figure, smaller head, same height (0.357 cell, scale
0.85 — turn 148).

**State:** 92 models, 269517 tri, 0 errors; `upstream_report.py --check` green.

---

## Turn 150 — GLOBALLY: TPP walls have exactly the same tile as top-down (the game's UV rule, not our own)

Report: the stained glass in the church (65,133) still looks "cut", and it's on the TPP rendering side. Instruction: find
the cause and fix it **globally** (a rule, not patching one place).

**Cause (found from the data).** In `Source/3D/world3d_bake.cpp`, walls the game didn't draw during baking
(isometric projection culling — the church is on the other side of the camera) are built by the bake and get UVs from
`TileUv(mode)`: **bit 0x2000 = mirror u, higher bits = quarter-turn rotation**. This model is true for **lids**
(`TransformTriangleUVs`/`kLidFlags`), but **not for walls**: the game picks flags from a table depending on the wall side
(`MapRenderer::kLeftSideFlags/kRightSideFlags/kTopSideFlags/kBottomSideFlags`, e.g. for the same three
bits `kTopSideFlags[0] = 0x41`, `kBottomSideFlags[0] = 0x02`) and applies `gbh_DrawTile` (`DrawTileImpl`):
rotation from bits `0x60`, then flips (`0x08` u, `0x10` v; `0x40` = half turn as two flips). For `T`/`B` walls
"bit 0x2000 = mirror u" gives **exactly the opposite mirror** from the game (bake `mode 0` = game `mode 1`): at the church
cells 64 (mode 0) + 65 (mode 1) form a symmetric window in 2D (left half mirrored + right normal), while in 3D
they were mirror/normal **swapped** → the two halves of the same window wrong relative to each other = "cut" stained glass.
In addition, the bake had its own order of wall corners (on 3 of 4 sides different from the game), so the rotation alone wasn't enough.

**Verification of the rule on game data (not by eye).** `REG2_3D_TRIDUMP` got coordinates and UVs of **every corner**
plus a `bake` marker (`REG2_3D_BLOCKDUMP` gives map words):
- lids (125750 triangles from the game): rule `kLidFlags` + `DrawTileImpl` = **100% match**;
- walls (53333 triangles from the game, B/R sides visible from the camera): **53333 ok / 0 bad** (apart from 66 triangles of diagonal
  walls `draw_triangle`, different code);
- after the change: walls built by the bake with their own tile: **43895 ok**, the rest are tiles from an empty word (tile 0,
  borrowed — surfaces top-down doesn't draw) or blocks with `slope` 0xF0 (diagonal shapes — built
  as a flat quad, also our surface).

**Fix (global, in one place):**
- `kTileFlagsSide[4][8]` = copies of the `kLeftSideFlags/kRightSideFlags/kTopSideFlags/kBottomSideFlags` tables,
  `kTileFlagsLid[8]` = `kLidFlags`, `ApplyTileFlags(flags, uv4)` = `DrawTileImpl` transform,
  `TileFaceUv(side, word, uv4)` = base 0.5..63.5 → table by `(word >> 13) & 7` → transform;
- `faces[f].mCorner` in **game order** (DrawLeftSide/DrawRightSide/DrawTopSide/draw_bottom, flat branch);
- flat wall (`flatBlock`) uses `TileFaceUv`; ramp wall (trapezoid) stays with the height-based pattern
  (`v = 63.5 − h·63`) and the old `TileUv`;
- lids: `TileFaceUv(4, lidWord)` (identical to the former `TileUv` for all 8 modes — checked);
- word without a tile (`tile_idx_mask == 0`) → `word = 0` (mode 0), as before.

**Effect:** TPP at the church (screenshot 66.5,131.5 yaw 0): the windows are full symmetric stained glass, like in 2D,
the arch and mosaic run across both cells and both levels. Bake triangle count unchanged (302996),
`upstream_report.py --check` green.

**New in diagnostics:** `REG2_3D_WALLDBG=x0,y0,x1,y1` (already in turn 149), `REG2_3D_TRIDUMP` now has columns
`vax..vcz,ua..vc,nx,ny,nz,tile,alpha,bake` (per corner), `REG2_3D_TILESHOT` (tile art dump).

## Turn 151 — ped models: face, clothing, haircuts

Report: "fix my character models, fix the faces, skin, add elements to the clothing, the game even has face sprites, you can use them, mix them and make various variants. also work on the haircuts, I really don't like the player's haircut".

**Face.** The old face was a ball with two flat boxes (eye and eyebrow) and a nose made of boxes — from any side other than
the front it read like a mask, and with a narrow head it came out as a ball anyway. Now (`tools/models/blender/build_ped.py`):
- `head_shell()` — a stack of elliptical cross-sections (height, half width, half depth, forward offset):
  chin pushed forward of the neck, cheekbones widest, forehead, crown; cross-section **narrower than deep**
  (0.80 s × 0.95 s vs 1.00 s × 1.00 s before — the head stopped being a ball). `loft()` isn't suitable for this:
  it places rings perpendicular to the path, so a cross-section shifted forward for the chin tilted the next one.
- `skull_at(y)` — reads the cross-section table between two rings; hair, eyebrow and ears take from it instead of
  guessing radii.
- eyes: eyeball (`ped_eye`) + iris (`ped_iris`) + pupil under the eyelid (a skin cape over the upper half of the eye) +
  eyebrow (`ped_hair`); the eyeball stands ~1 mm in front of the skin, because the face is a closed shell without an eye socket — an eye hidden in it
  would simply be invisible,
- nose: loft from the root (0.050 s) through the tip (0.080 s) to the base (0.090 s), wider in x, narrow in z; nostrils
  (`ped_lip`) under the tip,
- mouth: upper and lower lip (`ped_lip`) along the jaw arch + dark mouth line (`ped_hair`) — smaller than in the first
  approach (half width 0.20 s), because lips of 0.30 s read like an open mouth,
- ears: flattened spheres on the sides, sticking out ~2 mm.

**New materials and their colours.** `ped_lip`, `ped_iris`, `ped_buckle`, `ped_sole` added to `MATERIALS` /
`MATERIAL_BASE`; in `models3d_draw.cpp` (branch `mKind == 1`) they are **shades of the ped slots**: lip = skin (slot 2)
pulled towards darkness and towards red (`0.42·luma + 0.52·colour` with corrections), iris = hair (slot 3) × 0.85,
sole = shoe (slot 4) × 0.45, buttons and buckle = brass. So one face doesn't get another person's lips.
`tools/models/modelsheet.py` has these four names in `MATERIAL_COLOURS`.

**Clothing.** Collar: `hood()` (the same arc as hair) around the neck, open at the front (t0 0.66), with two ends
at the neck (`box(..., tilt=)` — new parameter `box()` rotates the plate vertically); button placket on the chest with four buttons,
belt buckle (brass), sleeve cuffs, rolled trouser legs (a wider ring above the shoe), soles (a plate under the shoe,
wider than the upper). Neck: radius 0.021 → 0.0175 at the top, because at 0.021 it was **wider than the jaw** and the chin
stood hidden in it — the face had no jaw.

**Haircuts (9 instead of 7).** Each style is `hood()` along the skull cross-section: `hair_ring(y, k)` = `skull_at(y)` × k, and `t0`
per ring is the hairline (back of the head at the nape → front above the eyebrows). `hood()` got a protruding `t1`: without `t1`
the arc closes symmetrically (`2π − t0`); a fixed `t1 = 5.38` with a `t0` list left a **52° gap** on the right
side (crown skin came through the hair — caught by a ray test down through the mesh; found and removed).
Styles 0..8: 0 short (player), 1 long with mass on the nape, 2 cap with visor, 3 buzz cut, 4 afro (ball over the crown),
5 ponytail, 6 mohawk (crest of plates on the crown ellipsoid), 7 watch cap (two `hood`s: dome from the brim up and sides
under the brim), 8 fringe/mop. The hairline must stay to the side of the eye: at t0 = 0.28 at eye height the hair covered
10 mm of the eye (`sin(t0)·rx > 15 mm` is the condition for the eyes to stay visible).

**Beards — face variants.** On top of that, four beard variants (`ped_beard_0..3`: shaved, moustache, goatee, full beard),
hidden like haircuts (`mBeard`, `strncmp("ped_beard_", 10)`): `frame3d.cpp` takes the same sprite address hash
12 bits deeper (`(hash >> 29) % 8`; 0..4 = shaved, 5 = moustache, 6 = goatee, 7 = beard — 5/8 peds without facial hair),
player defaults to 0, `REG2_3D_PLAYERBEARD=<0..3>`. The colour comes from that ped's hair (×0.92), so a redhead has a red
beard. The goatee is a sphere on the chin, the full beard is a `hood` along the jaw (ends **under** the lower lip so the mouth stays
a mouth) + two patches on the cheeks; the moustache is a separate loft above the lip.

**Render/index:** `mHair % 9`, visibility `ped_hair_0..8` (`variant <= 8`), `frame3d.cpp` hash `% 9`,
`REG2_3D_PLAYERHAIR=<0..8>` / `REG2_3D_TESTHAIR=<0..8>`; plus `mBeard` / `REG2_3D_PLAYERBEARD=<0..3>`.

**Trap in the tools:** `blender -b --python X.py` **returns exit code 0 after a Python exception**, so a failed build
left the old `.glb` in `assets/models`, and `build_models.py` reported success (that's how the first version of the beard got through:
`NameError: hair_ring` because the block was inserted before the definition). `build_models.py` now calls Blender with
`--python-exit-code 1`.

**Verification:** `python3 tools/models/build_models.py --only ped` (3 builds), `tools/models/modelsheet.py` sheets with
`--hide ped_hair_1,...,ped_hair_8` for each style + face close-ups (originally 18, 158, 316 builds), headless
smoke: `[models3d] 92 models, 274989 triangles, 0 failed`, `upstream_report.py --check`
green. Ped model: 5084 triangles in the file (9 haircuts + 4 beards, the renderer draws one haircut and one beard),
24 materials.

## Turn 152 — three ped face shapes

Report: "ok, please" to the proposal to add 2–3 head shape variants.

**Three heads, common skull.** `FACE_SHAPES` in `build_ped.py` = three cross-section tables + own nose, nostrils and
mouth width: 0 base, 1 square jaw (jaw 0.72/0.55/0.40 instead of 0.66/0.46/0.26, flat chin,
wider and shorter nose, wider mouth), 2 long narrow face (0.60/0.38/0.22, longer chin −0.0315, longer and narrower
nose, narrow mouth). From the hairline height (`−0.012`) up, all three have **identical** cross-sections
(`CRANIUM`), so the 9 haircuts, 4 beards, eyes, eyebrows and ears are shared and fit every head — otherwise you'd have to
triple all the hair. `hair_ring()` computes the cross-section from `skull_at_widest(y)` (widest of the three), so the hood doesn't
cut into the square jaw; the mouth line from `face_z(x)` along the jaw's own cross-section, so the lips sit on every face.

**Materials and renderer.** Each head has its own skin and lips: `ped_skin_f0..2`, `ped_lip_f0..2` (the name still contains
`ped_skin`/`ped_lip`, so the colours come from the ped slots). `FaceShape()` in `models3d_draw.cpp` reads the `_f<N>` suffix and
skips triangles of shapes the instance doesn't have (`mFace`, like `mHair`/`mBeard`); `frame3d.cpp` computes
`(hash >> 21) % 3`, player 0, `REG2_3D_PLAYERFACE=<0..2>`.

**Verification:** build of 3 peds, `tools/models/modelsheet.py` sheets with `--hide ped_skin_f1,ped_lip_f1,...` (three faces in
front/3-4/side view) and combinations face×haircut×beard (1/8/3, 2/8/3, 1/8/2, 2/0/1) — no hair or beard intersections;
headless smoke: `[models3d] 92 models, 278673 triangles, 0 failed`; `upstream_report.py --check` green.
Ped model: 3816 faces, 234 KB.

## Turn 153 — Z-Type: front windscreen on the roof, fastback shape

Report (with a screenshot from the game and an official Zaton B-type render): "the front window overlaps the vehicle's roof, that darker arch, you need to shorten the roof and add a real windscreen"; "I'd like our model to look similar";
"what you learn from this example can be used for other cars".

**What was going on.** `build_threebox` took the glass bands from the sprite axis measurement and put a **flat roof across the whole `roof` band**
(for Z-Type 59..100 = 33% of length), with a rear window of 5 rows and a flat boot behind it. In the art the front window is an **arch**
(in the middle rows 52..58, at the pillars up to 63), so the band from the axis ends 5 rows too early and the upper, thick part of the arch was painted on the front
edge of the roof. In addition, the whole silhouette base was a three-box sedan, not a 1940s fastback from the reference.

**Fix (let's go back to a rule, not patch one car):**
- `tools/cars/vehicle_types.py`: table `BODY_SHAPES` (42 A-Type, 70 Z-Type → `fastback`) + `body_shape(model)`;
  `tools/cars/cars.py` writes `"shape": {"body": ...}` to every car's spec.
- `tools/models/blender/build_car.py` (`build_threebox`), when `fastback`:
  - roof edge pulled back by 14% of the roof band length — the roof is the **chord of the window arch**, so the arch lands on
    the window slope, not the roof (this is the "shorten the roof" from this report),
  - behind the rear window the cabin doesn't end with a flat boot: 4 extra stations descend from the rear window to the end
    of the body (fastback sweep), glass = `GLASS` only in the `rear_window` band, the rest of the sweep is paint (paint from the plan),
  - nose: a high, narrow chrome grille (from the bumper to the bonnet height at the nose — not above it, because in side view
    it stuck out like a plate) with three vertical ribs and two vertical bumper overriders,
  - window sides (pillars) count into `rear_window_base`, not `roof_back` (longer side windows in the sweep).
- `tools/cars/spritescan.py`: `SpriteParts(..., trust_art=True)` (for cars with a declared shape) — the art is the
  shape, the game table only adds the missing band. Reason: on A-Type the `front_window` offset from the table lies 16
  rows before the sprite's window; with the default reconcile the model had **a window on the bonnet and roof on half the car**
  (spec: `windscreen [35,39]`, `roof [40,108]`) — now `windscreen [51,55]`, `roof [56,108]`.
- Considered and **rejected** alternative: extending glass bands with a test "what fraction of the width is glass" on
  all cars. The test scans all 30+ cars with measured bands and changes the bands for almost everyone (Pacifier
  31..36→26..36, Bus 13..25→5..33, Meteor 24..44→12..48) — shadow noise on the bonnet gives "glass" where there is none.
  Therefore the arch correction is a shape feature (roof = chord), not a detector change.

**Verification:** `python3 tools/models/build_models.py` (91 builds), `tools/models/modelsheet.py` sheets (with `--plan` and with
sprite painting) for 70 and 42: the window arch lies on the window slope, the roof on the `roof` band, the sweep on the rest; the side
silhouette is a fastback (roof → sweep to the rear); specs of the other cars unchanged (`0, 8, 11, 41` checked); headless
smoke: `[models3d] 92 models, 279121 triangles, 0 failed`; `upstream_report.py --check` green.

## Turn 154 — Schmidt: up-opening doors, hypercar shape, spoked wheels

Report: "let's work on the Schmidt model... first of all it has doors that open upwards, not to the side"; a
reference render and a Gemini script ("don't use it blindly, look at what's actually useful, and what from this knowledge
can also be used to improve the remaining models").

**How we know the doors go up.** The game's own art: door-opening frames (`atlas_car_open`, dump
`REG2_3D_DUMPATLAS=/tmp/lv9/dump`) draw the Schmidt panel as a **flat rectangle moved outwards, with a visible
bright underside** (9 × 19 px), and on Romero/Bug/Z-Type as a thin line (14 × 6). The measure in `tools/cars/doors.py`
(`measure_door`): step `outside = changed & ~opaque`, rectangle side `out_w`, `out_h`; `lift = out_h > out_w and
out_w >= 5 and area >= 5 * out_h`. Across the whole list it flags 1, 5, 36, 83 (Wellard, Beamer, Schmidt, Furore GT) —
`lift` ends up in `doors.json` and `door_art` in the spec as evidence from the measurement, and **which model really lifts its doors** is told by the
`DOOR_SWINGS` table (`tools/cars/vehicle_types.py`: 36 = Schmidt) saved in the spec as `shape.doors`.

**Door rendering.** `models3d.hpp`: `Material::mLift`, `models3d.cpp`: reads `extras.swing == "up"`,
`models3d_draw.cpp`: `GpuMesh::mLift`; for lifting doors `mDoorHinge` is **(x, y)** (outer wall and top of the door = `mesh.mMax[1]`),
`mDoorSide = 1`; in the vertex shader `uDoorLift > 0.5` → rotation around the z axis
through `(x, y)` (`local.x = hx + rel.x·dc ∓ side·rel.y·ds`, `local.y = hy + rel.y·dc ± side·rel.x·ds`, normal likewise),
instead of rotation around the vertical hinge (`uDoorAngle` × side). `build_car.py` puts `swing = "up"` on
`car_paint_door_<n>` and `car_glass_door_<n>` (glass travels with the panel). `tools/models/modelsheet.py --doors` does the same rotation
offline. Checked in the engine: `REG2_3D_TESTCAR=36 REG2_3D_TESTDOORS=1 REG2_3D_YAW=90 REG2_3D_PITCH=-28` → panels
rise to the sides like wings (`/tmp/lv9/shots/schmidt_crop.png`), Romero (`car 0`) still opens to the sides.

**The `hypercar` shape (Schmidt).** Until now "compact/saloon" (box height 0.297). Now `BODY_SHAPES[36] = "hypercar"`:
height 0.58·width (0.206), `belt` 0.58, `canopy` forced (the whole cabin above the belt = glass), `cabin_top_scale`
0.52 (teardrop roof), `tub_top_scale` 0.88; splitter with canards, diffuser + 4 ribs, two exhausts (pipes), two fins
at the rear. Taken from Gemini: the idea of cross-sections with wheel arch humps and a canyon teardrop → here as `canopy` + narrow roof;
splitter/diffuser/fins/exhausts as a list of details; **rejected**: PBR materials (the car is painted by the sprite via UV plan),
subdivision/bevel (export after the game), scale in metres, camera/light.

**Spoked wheels (all cars).** `wheel()`: rim ring (`RIM`) + 5 spokes + hub instead of a flat
disc. +19680 triangles across all 79 cars.

**Verification:** `python3 tools/cars/doors.py --dump /tmp/lv9/dump --out assets/specs/cars/doors.json`,
`python3 tools/models/build_models.py` (91 builds), `cmake --build build-3d-linux`, Schmidt sheet with `--doors`
(`views_car_036_doors.png` — panels horizontal), Romero with `--doors` unchanged, screenshot from the engine (doors raised),
headless smoke: `[models3d] 92 models, 298801 triangles, 0 failed`; `upstream_report.py --check` green.

## Turn 155 — "why are there no shadows in top-down": the pass is there, there's no sun over the street; slimmer cars (−36% triangles)

Report: (1) "why are there no shadows in top-down mode? I asked for that shader to be applied there too"; (2) "further
improvements to vehicle models and geometry optimization would come in handy".

**1. Shadows in top-down — the shader IS there, since turn 143.** The modern pass draws in top-down view the same
`SceneSunTerm`/`SceneShadow` from the core, and the sun shadow map is rendered **from top-down**
(`TopDownLighting` → `SetShadowExtent(26)` → `BeginShadow` → `PortWorld3D::Draw` → `EndShadow`), so there's nothing to "apply". Proof from numbers, not by eye: `REG2_3D_TDSHADOWDBG=1` prints what the map was made of —
`[tdshadow] box 159 139 sun -0.324 -0.563 0.760 shadeLo 0.500 extent 26 batches 7873 shadow 773/7100`.
The top-down view (13:00) has **shadow = 0** on the street, while roofs and walls get 1 (walls facing away from the sun never
query the map) — so the map isn't empty and isn't misaligned.

So where does the "lack of shadows" come from: the top-down view shows **~6 × 8 cells** (screen centre = `vWorld`, checked with
`REG2_3D_TDSHADOWVIEW=3`), and in this area the whole street lies in the shadow of buildings. Checked independently of the shader —
`tools/audit/suncheck.py` (new tool) casts rays from the bake triangles (`REG2_3D_TRIDUMP`) towards the sun:

| sun (sin elevation) | 13:00 — street in the field of view | 18:00 |
| --- | --- | --- |
| 0.35 (default floor `REG2_3D_SUNZ`) | 0% | 0% |
| 0.50 | 0% | 0% |
| 0.62 | 1.5% | 0% |
| 0.76 (13:00) | 6% | 13% |
| 0.90 | 43% | 38% |

The shadow is ~2.4 cells (median), 90th percentile ~5 cells — with a street 6–9 cells wide and buildings 1–3
levels higher, **the whole visible street is in one shadow**. In TPP it's the same (the same street has black on the road in `SHADOWVIEW=1`), only there you also see roofs and further walls, so "something shines". For the shadow to *look* like a shadow, the light boundary must cross the field of view: at sun 0.9 (`REG2_3D_SUNZ=0.9`) it's visible in top-down
instantly (`/tmp/lv9/shots/top_sunz9.png`). That's a look decision (raising the sun floor = shorter shadows in both
views), so it's left for choice, not changed quietly.

**What got fixed along the way (measured).** Comparison of the shader with `suncheck` on pixels (13:00, street at
level 2): the shader reported **0%** sunlit pixels where the sun ray actually reaches (6%).
Cause: the map is drawn with geometry offset only 0.04 cell from the surface, and kerbs horizontally are 0.10 apart — the road compared with the kerb next to it and read it as an occluder. `SceneShadow` now computes
the position in the map **with an offset along its own normal** (`world + n*0.07`) — the offset is across
the surface, not along the light, so shadows don't shorten. Measured: root-mean-square error vs rays drops from 0.058 to 0.052, and in TPP (13:00) the road by the character finally has sun (average frame difference 7.3/255).

**Tools and switches (stay as "why is it dark here" tools):**
* `tools/audit/suncheck.py --tridump <csv> --level <n> --box x0,x1,y0,y1 --sun x,y,z` — what percentage of the level floor
  the sun reaches and how long the shadow is (ray casting into bake triangles; 1.6 s for the whole map);
* `REG2_3D_TDSHADOWDBG=1` — what the top-down map was made of (box, sun, extent, batches in the map);
* `REG2_3D_TDSHADOWVIEW=<1|2|3>` — 1: shape/shadow/N·L, **2**: map depth vs receiver depth (whether the map holds
  the same surface), **3**: world position in the pixel (x/256, y/256, z/16) — so that `suncheck.py` could cast
  a ray from exactly that point. Numbers now go into the image **without multiplying by tile art** (previously
  `oColor = t*c`, so "R=shape" was shape times texture and couldn't be read);
* `REG2_3D_SHADOWSHOT` / `REG2_3D_LAMPSHADOWSHOT` — on the **OpenGL ES** context (which the game gets) the depth attachment can't be
  read back (`glReadPixels` there only takes colour formats — `GL_INVALID_OPERATION`), so the dump wrote a **white page**, which reads as "the pass drew nothing". Now one `WriteDepthMap` checks the error
  and says `[render3d] shadow map readback unsupported on this context` instead of lying with an image.

**2. Car geometry optimization: −36% triangles, silhouette unchanged.** The body profile had **one ring per
each measured sprite row** (25 for a coupe), and `dense_z(sub=2)` added another as many — 49 rings × 20 quads.
Meanwhile the sprite outline is a straight line to half a pixel: `simplify_profile()` (Ramer–Douglas–Peucker on (z, half
width), tolerance 0.004 cell ≈ half a pixel) leaves on average **44%** of 25 stations (across 83 cars: 4067 → 1741),
and `dense_z` now densifies **only** within the wheel arch span (the arch is cut by a circle in the middle of the wall — there density
is needed). The second profile — **roof height** — is computed separately (`dense_z(top_of=…)`): without it the van/bus
lost the window rounding and the roof came out as a wedge (Ambulance 34: front from 3254 to 1272 triangles, but silhouette like
before — plan IoU 0.991 unchanged).

| | before | after |
| --- | --- | --- |
| all models | 298 801 | **190 467** (−36.3%) |
| cars (83) | 276 594 | 168 260 (with `top_of`: peds 19 044, trees/objects 3 163) |
| Romero 0 | 4102 | 2386 (plan IoU 0.976) |
| Schmidt 36 | 3988 | 2752 (plan IoU 0.929) |
| A-Type 42 | 4230 | 2796 (plan IoU 0.964) |
| Ambulance 34 | 3254 | 1272 (plan IoU 0.991) |

Verification: `modelsheet.py --only …` on the old and new `assets/models` — `plan_iou` identical to a thousandth,
image difference 0.03–0.27/255 (Ambulance 0.27: window rounding), 83 builds without error,
headless smoke: `[models3d] 92 models, 190467 triangles, 0 failed`, `upstream_report.py --check` green.

**Next turn (agreed with the user on 16.12): shadows in top-down should be VISIBLE after launching the game and sprites should cast them.** The user launched the game (default 18:00) — "there were no shadows", which matches the measurement: at sun floor
0.35 the whole visible street is in shadow, so there's nothing to show. To do:
1. **top-down: shadow visible under default conditions** — either a higher sun floor (`REG2_3D_SUNZ`, 0.9 gives 38%
   sunlit street), or — better — a shadow from small objects (lower), because they cast short shadows even at low sun;
2. **sprites cast shadows** (environment decorations: fences, grates, fences, street lamps, trees, signs, benches) — today the top-down depth pass
   (`TopDownLighting`) draws **only** `PortWorld3D::Draw`, i.e. world blocks; no decoration sprite/model gets into the map. In TPP tree/bush models go into the map through `PortModels3DDraw::Draw`,
   but top-down draws the game's sprites, so the shadow must come from the **sprite quad with alpha test** (like `uAlphaTest`
   in the world pass) — **light must pass through transparent parts** (fence, grate, crown gaps),
   i.e. the outline from the art's alpha (`tools/atlas/atlas.py`, sprite A channel), not the whole rectangle.
3. To check along the way: the receiver sprite should also take shadow (sprite shader in top-down), not just the tile.
Left for later: peds — 3 models at 6348 triangles each, most of which is 9 haircuts and 4 beards in one mesh.
## Turn 156 — shadow in top-down immediately visible, sprites cast shadow with alpha test; weapon, punch, throw, and jump-over-car animations

**1. Shadow in top-down under default conditions (completion of turn 155).** Measured with `tools/audit/suncheck.py` on the box
`156,162,136,142` (level 2): with the old floor `sMinSunZ = 0,35`, sunlit road was 18,4 % at noon, 8,0 %
at 13:00 and **0 %** at 15:00–18:00 — the entire visible street lay in building shadow, so the shader had nothing to show.
The sun floor in `SunForState` (`frame3d.cpp`) is now **0,78** (still `REG2_3D_SUNZ`): 18,4 % / 13,8 % during the day,
12,6 % at 15:00–18:00. Default screenshots (`REG2_3D_FULLSHOT`, without `HOUR` and `SUNZ`): building and gate shadow
reads on the street immediately, at 12:00 and at 18:00 (`tdshadow box 159 139 sun … 0.780`).

**2. Second reason for missing shadows: full ambient disabled the entire modern shader.** In `gbh_api.cpp RenderVerts`
`lit = (flags & FLAG_LIGHTING) && (!fullAmbient || …)`, and during the day `SetAmbient` gives 255 → `lit=false`,
`perPixel=false`, while sun, shadow and water are computed only in `if (uPerPixel != 0 && vLit > 0.5)`. Now with
`mPerPixelLighting` enabled, the `lit` path stays open even under full ambient (hunk marked
`reG2-3D (docs-3d/UPSTREAM-3D.md)`). After this fix `REG2_3D_TDSHADOWVIEW=1` gives true channels (R=shape,
G=shadow, B=N·L), rather than ambient alone.

**3. Sprites as shadow casters in top-down.** New module `port/renderer/tdsprites.*` (+ `tdsprites_api.hpp` —
a bridge without renderer headers, because `frame3d.cpp` cannot include them due to type collision with game headers):
`HideSprite` in top-down view intercepts sprites with `Sprite::CastsShadow()` (pedestrians, cars, objects with `mHasShadows` —
fences, grates, decorations) as cards (centre, `SpriteZ` = layer from `RoundZToLayer`, angle, `mpVisualShape` w/h,
alpha texture from the new `port_ResolveAlphaTexture()` in `gbh_api.cpp`). `Commit()` returns a hash of the card set — the shadow
map is also redrawn when sprites change (hash in a static next to "box/sun moved"). `DrawShadow` draws the
cards into the sun map using the program from `LIGHT_GLSL`, with an **alpha test** (`textureLod(uTex, vUv, 0).a < 0.5 discard`), so
light passes through the transparent parts of the mesh/grate. Receivers (tiles and sprites) are in the same shadow
pass, because the `lit` fix opens the modern shader for them during the day as well. Verification: `REG2_3D_TDSHADOWVIEW=1`
with `REG2_3D_TDNOSPRITES=1` vs default at 13:00/`SUNZ=0.9` — G differs by 495 pixels within the player card;
`[tdshadow]` now logs `sprites N`. New switches: `REG2_3D_TDNOSPRITES=1`.

**4. Flamethrower, grenades and molotovs in TPP — verified in the engine.** A test rig was added in `frame3d.cpp`:
`REG2_3D_GIVEWEAPON=<type>` (`Player::AddWeaponWithAmmo` + `mCurrWeaponIdx`), `REG2_3D_FIRETEST=<on>:<off>`
(DIK_LCONTROL), `REG2_3D_JUMPTEST=<on>:<off>` (DIK_SPACE), `REG2_3D_WPNTEST=1` (log `[wpntest]`: weapon, `attack`,
state/animation/frame, `reload`, `throwCharge`, `top/col/jumpover`, instances). Results:
* **flamethrower (8)** — `state 7` (Firing), `bAttacking=1`, flame grows from 1 to ~21 instances (segments
  `code_obj2_8` go through `HideSprite → addBillboard`), a stream is visible in front of the character, hands with the two-handed weapon in
  aim pose; recoil: no `mReloadTimer` → continuous jitter 0,38+0,14·sin(35t) while the trigger is held;
* **molotov (4)** — charging grows `GetThrowCharge() 6→14`, release in frame ~48: `Punching_4` frames 1–5,
  `reload 4`, the bottle flies as a billboard, then `code_obj2` fire/flames and light (sprites 2→11);
* **grenade (5)** — the same charging and throw (`Punching_4`, `reload 4`), grenade as an object billboard;
* normal shot (pistol 0): `mReloadTimer` 0→20 in the shot frame (and 1→20 on the second), recoil caught as an increase
  of the counter; shells/flash (`sprites 3→8`) are `gun_fx`/`shot_flash` billboards — they work.
Things for possible further work: no weapon models in hand (there is a pose, not an object), the flamethrower flame in
front view obscures the character (also in the original).

**5. Ped animations: weapon, punch, throw, recoil, jump and jump over a car.** `JointAnim` in `models3d_draw.cpp` has weapon
classes (1 pistol, 2 two-handed, 3 thrown), `punch` (`Punching_4` progress), `recoil`, `attack`; `Instance` and `AddPed`
got `mPunch`/`mRecoil` (default -1/0 — old calls unchanged). `frame3d.cpp` reads this from the game:
`mAnimationState == Punching_4` → `punch = (frame+0.5)/8`; `mSelectedWeapon->GetWeaponType()` → class (molotov/grenade
= thrown, two-handed list as before); `bAttacking` → `attack` (while charging a throw `GetThrowCharge()>0`
raises the hand); `recoil` from a per-ped jump tracker of `mReloadTimer` (SMG/silence/flamethrower 0,45, rest 1,0; decay
6,5/s according to `SDL_GetTicks`, clamp dt 0,2 s; flamethrower/shocker jitter). Jump: `jump = clamp((mAnimationFrame+1)/9)`
(the game plays frames 0..8), and **jumping over a car** is `mForceTopLayer || mCollidedEntityType == 1` (car collision)
— `mJumpOverTimer` removed from the condition, because it also opened a normal jump against a wall/crate. Verified in the engine
with films `REG2_3D_FULLSHOT_EVERY`: punch (`Punching_4`, arm extended), pistol/shot with recoil, jump
(`state 15`, `Jumping_5`, frames 1–7), molotov/grenade (throw = `Punching_4`). `tools/models/pedpose.py` updated to
the new `JointAnim` and new modes (`punch`, `throw`, `gun1`, `gun2`, `throwwalk`, `recoil`, `run`) — offline strips
match the prototype; in `frame3d` the model test has `REG2_3D_TESTPUNCH`, `REG2_3D_TESTRECOIL`, `TESTWEAPON=3`.

**Verification:** `cmake --build build-3d-linux`, hidden smoke `[models3d] 92 models, 190467 triangles, 0 failed`,
`python3 tools/repo/upstream_report.py --check` green (marker `lit` moved closer to the hunk, ledger `gbh_api.cpp`
69→85 lines, new files `tdsprites.*`, `scene_shader.*`, `lighting3d.*`). Screenshots and strips in `/tmp` (to be cleaned up).

## Turn 157 — why 3D shadows are blurrier and less detailed than in top-down: near sun cascade + sprites in the 3D depth pass

**User report:** top-down shadows are good (the individual light leaks are fine), in 3D they are in the same places, but
blurrier and less detailed. Verified — two causes, both in the code and both measured.

**1. The same 4096 map, but a 5× wider box in 3D.** `SceneShadow` in `scene_shader.cpp` is shared by both
views and has the same 5×5 PCF (samples every 1,25 texel, per-pixel rotation). Top-down sets `SetShadowExtent(26)`
(`kTopDownShadowExtent`), while 3D leaves the default 130 (`kShadowExtent`). Box side: 52 vs 260 cells → texel
**1,27 cm vs 6,35 cm**, PCF radius ~4,5 cm vs ~22 cm. At 3D close range (4 cells from the camera, 1440p, FOV 1,05)
a 6,35 cm texel is ~22 px, so edge blur reached ~200 px — hence "the same shadow, just soft". (Measured
not with `tools/`, pure arithmetic: `2·extent/4096`; image: `REG2_3D_NONEARSHADOW=1` vs default, 854 thousand pixels
of difference in the TPP view with `PITCH=-0.65`, while `NONEARSHADOW` gives an image practically identical to the pre-change one: 474 px,
those are animation/sprite leftovers.)

**2. The 3D depth pass skipped sprites.** `models3d_draw.cpp` drew `sSpriteProgram` only when `!shadowPass`,
so decoration objects (those that in top-down cast shadow through `PortTdSprites` if `CastsShadow()` is
true) cast nothing in 3D. Added: the sprite card in `uShadowPass` is now a **vertical card at the sprite's
angle** (`uAngle`, local +X = (cos, −sin) as in `RotateByAngle`) with alpha test `texture(uSheet,vUv).a < 0.4 →
discard`, instead of a camera billboard. `AddSprite(..., castsShadow)` takes `Sprite::CastsShadow()` from the game (consistent with
top-down), `mFlat` decals do not cast. The lamp pass also gets cards (previously it drew sprites in visible mode with
`uShadowPass = 0` — now it has its own correct pass).

**Fixes:**
* `pass3d.cpp/.hpp`: second 4096 sun map — `BeginShadowNear`/`EndShadowNear`/`ShadowNearPass`/`ShadowNearTexture`,
  box `kNearShadowExtent = 24` cells per side, depth range ±44 (better precision), same direction/centre as the
  far map (`SetShadowLightBasis` factored out). Shared `LightUniforms` get new: `uLightNearExtent`,
  `uLightNearDepth`, `uShadowNearMap` (**unit 7** — units 5 and 6 in top-down belong to the light grid),
  `uShadowNearTexel`. `UploadLight` enables the near map only
  when `ShadowExtentCells() > 48` (i.e. in 3D; top-down stays on one map). During the near pass
  `ShadowExtentCells()` returns 24 — `world3d` culling and `ProjectLight` (via `UploadLight`) switch to the
  near box as well.
* `scene_shader.cpp`: `ShadowCoordAt` + `ShadowTaps(sampler2D, ...)` (one PCF code for both maps, `textureLod(...,0)`),
  `SceneShadow` computes the far shadow and blends the near one with weight `1 − smoothstep(0.80, 0.96, edgeNear)` — the centre of the box
  has top-down density, the edge smoothly returns to the far map. `gShadowDbg` and `TDSHADOWVIEW` views unchanged
  (top-down has no near map — `uShadowNearTexel = 0`).
* `models3d_draw.cpp/.hpp`: `Instance::mSpriteShadow`, `AddSprite(..., bool castsShadow = true)`, vertical card in
  `kSpriteVS` for `uShadowPass > 0.5`, sprite pass also in `shadowPass`/`lampPass` with alpha test, binding
  `ShadowNearTexture` on **unit 7** in model/sprite programs; `world3d.cpp` binds unit 7,
  while `gl_renderer.cpp` (top-down) does not touch that unit at all — units 5/6 in top-down are the light grid
  (`kLightCellUnit`), so the earlier binding of the near map on 5 overwrote the lights. `REG2_3D_NOSPRITECASTERS=1`
  disables the cards (for comparison).
* `frame3d.cpp`: after the far map it calls `BeginShadowNear(focus)` + `PortWorld3D::Draw` + `PortModels3DDraw::Draw` +
  `EndShadowNear`; `REG2_3D_NONEARSHADOW=1` skips the cascade, `REG2_3D_NEARSHADOWSHOT=<pgm>` dumps its map (desktop).

**Verification in the engine (hidden, `sz:wil`, 12:00, 1024×768 logical / screenshot 2560×1440):**
* top-down **pixel for pixel the same** as before the change (diff 0 on `td_now.png` vs `td_new.png`) — the near cascade does not
  touch top-down;
* TPP `PITCH=-0.65 CAMDIST=4`: `REG2_3D_NONEARSHADOW=1` vs default → 854 419 changed pixels; the comparison
  shows a sharp building shadow edge in the upper right area (new) vs blurred (old); `NONEARSHADOW` vs the screenshot
  from before the changes = 474 px (practically identical, so the improvement is the cascade, not other changes);
* sprites in 3D: `REG2_3D_SPRITES=1` (substitutes sprites for models), `HOUR=9` (character in the sun), `PITCH=-0.65`,
  `NOSPRITECASTERS=1` vs default → 24 762 px difference in the shadow band under the player sprite; at 12:00 the player stands in
  building shadow so there is no difference (verified: 0 px), and with `SPRITECASTBIG` (temporarily ×8) the card casts shadow
  correctly; shaders compile without errors on GLES offscreen;
* performance (`GTA2_PRESENT_LOG`, offscreen): median frame 3,49 ms with the cascade vs 3,46 ms without — in this environment within
  noise (2 million triangles, 4096²); on a GPU with real hardware the second pass is ~773 batches (the ±24 box
  cuts out the rest), so the expected cost is on the order of a fraction of a ms;
* `REG2_3D_SHADOWSHOT`/`NEARSHADOWSHOT` on this context: `readback unsupported` (GLES), so verification was done
  via the `SHADOWVIEW=1` view / image comparison and the `[sprcast]` log (temporary, removed before commit).

**Files:** `Source/3D/pass3d.cpp/.hpp`, `Source/3D/scene_shader.cpp`, `Source/3D/models3d_draw.cpp/.hpp`,
`Source/3D/world3d.cpp`, `port/renderer/gl_renderer.cpp` (the `reG2-3D` marker was already there — no new
upstream hunks), `Source/3D/frame3d.cpp`, `docs-3d/README-3D.md`. Tests: hidden smoke `[models3d] 92 models, 190467
triangles, 0 failed`, top-down/TPP/night, `upstream_report.py --check` green. Test files `/tmp/lv3` removed.

## Turn 158 — TPP camera collision with walls, light leaks in the shadow (pushing the caster along the normal), near map on unit 7

**User reports:** (1) the 3D camera enters under/behind textures — it should instead move closer to the player;
(2) after adding the near cascade there remained minor light leaks in the shadow, especially right next to walls; check
in top-down view so both the source and the end of the shadow are visible (previous 3D screenshots were not of those walls).

**1. TPP camera does not enter geometry (`frame3d.cpp`).** `Clearance()` walks from the viewpoint backwards along
`-fwd` with step `kCameraStep = 0,05` cell and radius `kCameraRadius = 0,16`: `CameraBlocked(p)` checks
`IsSolidAt` at the point and at 6 axis neighbours offset by the radius. The returned distance is `min(requested,
allowed)` measured from the first wall hit — **without the 0,45 floor**, which used to push the camera into the wall.
`BuildCamera` stores `sCameraDistanceNow` (the global `kCameraDistance` remains the default value), and the lower
eye height limit changed from `feet + 0,3` to `feet + 0,06`. In `HideSprite` player branch: when
`sCameraDistanceNow < kPlayerHideDistance = 0,30`, the player model is hidden (first-person at a wall/floor).
`REG2_3D_CAMDBG=1` logs in `PresentTpp` every 15 frames `[camdbg] distance/wanted/eye/focus`.

*Tests (hidden, `sz:wil`):* start at `159.5,139.5`, `YAW=π` (wall behind the back), `CAMDIST=3` → `distance 0.30`
(the old 0,45 floor would jam the camera into the wall), eye `y=139.80`; `YAW=0` in the open → 3,00; `PITCH=0.8`,
`CAMDIST=1.0` → 0,25 (eye z=2,19, does not go under the floor); default `CAMDIST=0.63` at start → 0,60 (wall within
radius); `WALKTEST=150` frames → 0,60 stable; screenshot at the wall (`cam_wall.png`) clean, player hidden
below 0,30.

**2. The near shadow map must not sit on unit 5.** Top-down keeps the light grid on unit 5
(`kLightCellUnit`, with 6 for cell indices; 2/3 AO, 4 occlusion, 0 tiles, 1 shadow). Binding `ShadowNearTexture` on 5
in `pass3d.cpp`, `models3d_draw.cpp`, `world3d.cpp` and `gl_renderer.cpp` overwrote the lights; moved to
**unit 7** (free in both views), and `gl_renderer.cpp` stops touching that unit altogether. Top-down after
the change is pixel for pixel the same as the baseline.

**3. `REG2_3D_SHADOWVIEW` debug on walls.** In `world3d.cpp` the `uShadowView` branch flips the normal towards the eye
(`if (dot(sn, uEye - vWorld) < 0.0) sn = -sn;`), so the shadow view also works on walls, not only on the floor.

**4. Light leaks at walls — cause and fix (`world3d.cpp`).** Checked in top-down: harness with
`REG2_2D_SELFTEST` (200 frames per stop so the game camera can catch up) and `REG2_3D_TDSHADOWVIEW=1` at start
`159.5,139.5`, 12:00. In the shadow mask (`tdmask_0000.png`, 2560×1440) there were **vertical strips partially lit
in the middle of full shadow** (x≈663–688, y≈973–1145: max G 181 against background 61; second strip x≈177–209, y≈1094–1142: max 181).
The same strip was visible in 3D TPP (top-down view at `156.3,141.2`). Cause: the sun depth pass in
`kVS` (`world3d.cpp`) pushed every surface by `aPos + aNrm * 0.04` — a wall shifted sideways by 4 cm from
the floor edge and corner, opening a **gap at the foot of the wall**, through which a thin sun ray leaked.
The push came from the times when the sun could drop to height 0,35 (grazing); now `sMinSunZ = 0.78`
(turn 156), so there is nothing to fix. Set `shadowPos = aPos` (no push).

*Verification:* top-down shadow (settle 200, 12:00): strip x≈663–688 `maxG 181 → 98`, mean `119,4 → 61,1` (shadow background);
second strip `181 → 91`; full lit image: 130 292 px difference, of which 99 782 brighter and 30 654 darker — the changes
sit on shadow edges (a slight 0,04 shift), no darker spots/acne on roofs. 3D TPP:
view `156.3,141.2` (the same one where the strip was visible): 138 697 px difference, the strip **disappeared** (shadow continuous); view of the
wall at `159.5,139.5` (`PITCH=-0.5`): 328 528 px, changes only along shadow edges and railing bands, 12 376
darker. Top-down 15:00: 127 355 px, 106 461 brighter / 20 894 darker (same pattern — edges,
no acne). 3D top-down view of roofs (`TOPDOWN3D`, distance 12): roofs clean, no self-shadowing.
`REG2_3D_SHADOWVIEW=1` near vs `REG2_3D_NONEARSHADOW=1`: near cascade sharp, far blurred as in turn 157.

**Files:** `Source/3D/frame3d.cpp`, `Source/3D/pass3d.cpp`, `Source/3D/models3d_draw.cpp`,
`Source/3D/world3d.cpp`, `port/renderer/gl_renderer.cpp`, `docs-3d/STATUS-3D.md`, `docs-3d/README-3D.md`.
**Verification:** `cmake --build build-3d-linux`, hidden smoke `[models3d] 92 models, 190467 triangles, 0 failed`,
`python3 tools/repo/upstream_report.py --check` green (no new upstream hunks). Test files `/tmp/lv3` removed.

## Turn 159 — cars in top-down cast shadow with a 3D model instead of a sprite card

**User report (top-down screenshot, 15:xx, road with a yellow and a purple car):** car shadows are
odd — jagged, "assembled" blobs instead of the shape of a car; request: simulate them as if they were 3D models.

**Cause.** In top-down `HideSprite` (the `!tpp` branch) recorded every shadow into `PortTdSprites` as a **vertical
card** of the sprite (`mWidth x mHeight` from `mpVisualShape`, alpha test). For a car the sprite is a top view: a card
as tall as the sprite, thrown towards the sun, gives a stack of texture rows → a stepped rectangular block instead of the
car's silhouette (visible on the road, because the shadow is long and on a clean background).

**Fix.**
* `models3d_draw.hpp/.cpp`: new type `CarShadow` (model, position, scale, angle, plan from the game table, `mDamage`,
  `mDamageBits`, `mDoors[4]`) and API like in `PortTdSprites`: `BeginCarShadowCapture`, `CaptureCarShadow`,
  `CommitCarShadows` (hash of fields — car change/movement/door opening redraws the map), `ClearCarShadows`,
  `CarShadowCount`, `DrawCarShadows(gl)`. Drawing uses **the same model program** as the 3D view: inside
  `BeginShadow`, `uShadowPass` turns it into a depth pass, so the model has doors, dents and the car plan; instances
  are swapped into `sInstances` only for the duration of drawing (top-down clears `sInstances` every frame, which is why the caster
  list lives separately).
* `frame3d.cpp`: in `HideSprite` (top-down) a car with a model (`PortModels3D::FindCar`) goes to
  `CaptureCarShadow` instead of the sprite card (doors and plan read by the new helpers `ReadCarDoors` /
  `ReadCarPlan`, the same as in the TPP branch — the TPP branch now uses these functions). A car without a model or
  `REG2_3D_SPRITES=1` falls back to the card. `TopDownLighting`: `CommitCarShadows()` next to the sprites' `Commit()`, the car hash
  enters the map redraw condition (`castersMoved`), in the sun pass after `PortTdSprites::DrawShadow` it calls
  `PortModels3DDraw::DrawCarShadows(gl)`; `REG2_3D_TDNOCARMODELS=1` skips car models (comparison), and in the
  TPP/classic branch it clears the caster list. `TDSHADOWDBG` appends `cars M`.
* `README-3D.md`: behaviour description + switch `REG2_3D_TDNOCARMODELS=1`, `TDSHADOWDBG` with `cars M`.

**Verification (hidden, `sz:wil`, `REG2_2D_SELFTEST`, stop 156,152 — road with traffic, 15:00):**
* `[tdshadow] … sprites 10 cars 4` — four cars in the shadow map as models (before the change all as cards,
  `cars 0`);
* before/after screenshots (same stop, 6 waypoints, 120 frames each): the shadow of the red and blue car is
  now a smooth model silhouette (shorter, rounded, matching the car's height), instead of a vertical, stepped
  rectangle; difference in the road frame 40 086 px (cars additionally shifted minimally between runs);
* `REG2_3D_TDSHADOWVIEW=1` at the same stop: in the shadow mask the cars have a compact, rounded shape;
* `REG2_3D_TDNOCARMODELS=1`: `[tdshadow]` still `cars 4` in the counter, but the cars are not drawn into the map;
* no regression: hidden TPP smoke `[models3d] 92 models, 190467 triangles, 0 failed`; top-down with the other sprites
  unchanged (fences, street lamps, pedestrians still as cards); top-down frame time (offscreen, `GTA2_PRESENT_LOG`):
  p50 7,48 ms with car models vs 7,56 ms without — within noise.
**Files:** `Source/3D/models3d_draw.hpp/.cpp`, `Source/3D/frame3d.cpp`, `docs-3d/STATUS-3D.md`,
`docs-3d/README-3D.md`. `python3 tools/repo/upstream_report.py --check` green. Test files `/tmp/lv3` removed.

## Turn 160 — camera does not enter walls (collision with wall words, not only with lid)

**User report:** "fix the camera so it doesn't fall behind walls and textures". The previous fix
(turn 158) checked only the block lid (`mLid & 0x3FF`), while building walls in the map data sit on blocks with
`mLid == 0`: `mLeft/mRight/mTop/mBottom` have the `wall`/`bullet_wall` bit, and the lid is empty (e.g. `(159,136)` level 2:
`mLid 0000`, `B 0ca0`; `(156,139)` level 2: `L 0c00`, `R 20ad`, slope `c0`). Effect: at yaw 0 the camera stood 3
cells north **inside the building** (a close-up wall filling the whole screen), similarly in other directions.

**Fix (`frame3d.cpp`, around `CameraBlocked`/`Clearance`):**
* collision is now an **ellipsoid**: horizontally **0,40 cell** (wider than the 0,35 near plane — a wall closer than the near
  plane is clipped and looks like passing through the texture), vertically 0,16 (the viewpoint is only 0,37 above
  the feet, so the floor under the character cannot block; vertical 0,16 catches ceilings/ramps);
* a block is solid when it has a lid tile, is a ramp/stair (`GET_SLOPE_BITS` 1..0xB3) or a partial block
  (0xD4..0xF4) — cell box test;
* walls are the words `mLeft/mRight/mTop/mBottom` with `(word & wall) != 0 && (word & flat) == 0` — **also with tile
  index 0** (`0c00`, `0cc0` etc.; bake lends them a neighbour's tile or the most common one, so the geometry exists); face
  test as a rectangle (plane + range of the second axis and Z);
* diagonal walls (slope 0xB4..0xD0) as a segment in the cell (point projection onto the diagonal + Z), instead of blocking
  the whole cell;
* `Clearance()` now tests `wanted` exactly as the last step (no rounding down to multiples of 0,05 — the default
  0,63 gives 0,63, not 0,60);
* `kPlayerHideDistance` 0,30 → **0,50**: the player is hidden before the model enters the 0,35 near plane (at 0,30 it disappeared
  piece by piece).

**Verification (hidden, `sz:wil`, `sz:wil` start 159.5,139.5, 12:00, `REG2_3D_CAMDBG=1`):**
* yaw sweep every 45°, `PITCH=-0.18`, `CAMDIST=3` (before → after): yaw 0: 3,00 (camera in the building, bare wall) → **1,10**
  (view of the square with the character); 45°: 3,00 → **1,55**; 90°: 3,00 (wall filling half the screen) → **2,45** (street); 135°/180°/225°:
  0,45/0,30/0,45 → **0,10** (first-person, player hidden, camera 0,40 from the wall); 270°: 3,00; 315°: 3,00 → **1,55**.
  Screenshots: no giant walls from the near plane, no view from inside a building;
* pitch: `PITCH=-1.1 CAMDIST=3` → 0,55 (roof/stairs overhead), `PITCH=0.6 CAMDIST=3` → 0,35 (eye 0,17 above
  the floor, without going under the map), default `CAMDIST=0.63` → **0,63**;
* narrow alley (`156.3,140.8`, `CAMDIST=2`): yaw 0/90 → 0,50 (player visible up close), yaw 180/270 → 2,00 (open
  space); screenshots without see-through walls;
* `REG2_3D_WALKTEST=1` 160 frames: `distance 0.63 wanted 0.63` stable, `yaw/body diff 0.000`;
* hidden TPP smoke: `[models3d] 92 models, 190467 triangles, 0 failed`; top-down untouched (this branch does not use
  `BuildCamera`/`Clearance`).

**Files:** `Source/3D/frame3d.cpp`, `docs-3d/STATUS-3D.md`, `docs-3d/README-3D.md`. `upstream_report.py --check`
green. Test files `/tmp/lv3` removed.

## Turn 161 — car sprite in top-down does not shadow itself (shadow query lifted to the roof)

**User report:** vehicles in top-down look as if a shadow were constantly overlaid on the bodywork;
fix it, but sprites should still respond to lighting.

**Cause.** Since turn 159 a car in top-down casts its shadow with its own 3D model. The car sprite is drawn on the ground
exactly under that model and receives the same sun shadow (`SceneSunTerm`/`SceneShadow` in `gl_renderer.cpp`), so
the query from the sprite's position hit the car model above it → the bodywork was always in shadow.

**Fix (shadow computed from the roof, lighting unchanged).**
* `renderer.hpp`: new field `f32 carLift` in `RVertex`.
* `gl_renderer.cpp`: attribute 8 `aCarLift` → `vCarLift`; in `kSceneFS` the shadow query goes from
  `sunWorld = vWorld + vec3(0,0,vCarLift)` (0 = unchanged). Sun shape (`ndl`, `uSunDir.z`), sun colour,
  lamps (`LightSum`), ambient, AO and specular are still computed from `vWorld`/`n` — sprites still respond to
  lighting; only the shadow query is lifted.
* `tdsprites_api.hpp/.cpp`: `SetCarSpriteShadowLift(lift)` / `TakeCarSpriteShadowLift()` — pending lift
  for the next lit sprite.
* `frame3d.cpp` (`HideSprite`, top-down): zeroes the lift for every sprite; for a car with a model it computes
  the model height (`mMax[1]` from `PortModels3D::Get`, fallback 0,50) and sets `modelTop * kCarScale + 0,08`.
* `gbh_api.cpp` (`RenderVerts`): under `perPixel` (and not `FLAG_SOFT_SHADOW`/blit) it takes the pending lift and
  writes it into `RVertex.carLift`; `DrawColouredQuad` zeroes it. The shadow mask (`FLAG_SOFT_SHADOW`) does not consume the lift,
  so the car's main quad gets it. Other sprites (pedestrians, objects) have 0 — unchanged.
* `docs-3d/UPSTREAM-3D.md`: `reG2-3D` markers on new hunks in `gbh_api.cpp`, `gl_renderer.cpp`,
  `renderer.hpp`; number table refreshed (26 files, missing rows added, incl. `renderer.hpp`).

**Verification (hidden, `sz:wil`, waypoints onto road 156,152, `REG2_3D_TDSHADOWVIEW=1`):**
* `TDSHADOWVIEW=1` (G = shadow): over the car sprite area **G = 255** (light), and the model's shadow band on the road
  next to the car has **G = 0** — the bodywork is no longer shadowed by its own model, and the model's shadow is still on the road;
* 15:00: cars bright (red/blue), shadow beside on the asphalt; 18:00: bodywork in dusk colour (warmer,
  darker — they respond to sun colour/ambient); 22:00: car lit by street lamp light (bright bodywork in a dark scene) — sprites respond to lighting;
* `[tdshadow] … sprites 14 cars 4` unchanged; hidden TPP smoke `[models3d] 92 models, 190467 triangles, 0 failed`;
  `upstream_report.py --check` green (markers on all hunks).
**Files:** `port/renderer/renderer.hpp`, `port/renderer/gl_renderer.cpp`, `port/renderer/gbh_api.cpp`,
`Source/3D/tdsprites.cpp`, `Source/3D/tdsprites_api.hpp`, `Source/3D/frame3d.cpp`,
`docs-3d/STATUS-3D.md`, `docs-3d/README-3D.md`, `docs-3d/UPSTREAM-3D.md`. `/tmp/lv3` cleaned up.

### Turn 162 — lighter and sharper cars, TPP camera does not hide the character or jam into walls, A/D = strafe

**1. Car geometry (−31 % triangles, same outline).** `tools/models/blender/build_car.py`: `rounded_section` default
`arc` 6→3, `dome_section` (beetle) 8→5, `wheel` `sides` 10→8, wheel pad `sides` 12→8 and `hub=False`
(the hub is hidden anyway), pipes 10/12→8, thin exhausts 8→6, `PROFILE_TOLERANCE` 0,004→0,0055. All 83 cars
rebuilt from the same specs (Blender 5.3): **168 260 → 116 288 triangles (−31 %)**; `modelsheet.py --check`
on 0/8/50: `plan_iou` unchanged (0,976 / 0,958 / 0,955), `open` 300/316/300 → 164/172/164. Hidden smoke:
`[models3d] 92 models, 138495 triangles, 0 failed`.

**2. Texture from the sprite: 4× Lanczos-3 + anisotropy (new method, sharper than blocks and without blur).**
`SpriteTexture()` (`models3d_draw.cpp`) scales the game sprite (56×64 px per car) **4× with a Lanczos-3 filter** on
premultiplied colour, adds a **light 0,40 unsharp** on 4× texels (radius 1 texel = 1/4 art px — no
halo), does the same for the `BuildRimStrip`/`BuildEndStrip` strips, sets `GL_LINEAR` on magnification and
**8× anisotropy** (max up to 16 when `GL_EXT_texture_filter_anisotropic`) on mipmaps. `mRect`/`mTexel` stay
in units of the original art; the panel smoothing shader takes `uPlanTexel` instead of `1/textureSize()` (the texture
is 4× bigger). The source is exclusively the original sprite's pixels (nothing in `.glb`). A/B
`REG2_3D_SPRITEUPSCALE=1` vs the default 4 on `TESTCAR=50 TESTSKIN=44` (hid, frame with the car from 1,2 cells): native —
blocks ~5 px, 4× — readable hood/window/roof details and sharp edges; anisotropy keeps the flank sharp at an angle.

**3. TPP camera: the character never disappears, the camera does not enter walls.**
- Player hiding in `HideSprite` removed (`kPlayerHideDistance`); the player model is drawn whenever the game draws
  it.
- `BuildCamera`: instead of only shortening the boom, it looks for a clear position around the character — in the requested direction, then
  **rotation of the boom around the character** (up to ±2,8 rad, nearest first), then **pitch raise** (up to −1,57),
  with damping (immediately up/out, gentle return; every intermediate frame checked with `BoomClear`,
  otherwise a jump to a clear position). Minimum visible distance `kCameraMinDistance = 0,55`; the distance never
  drops to 0,02.
- `Clearance`: the ellipsoid radius grows with distance (0,05 over the first 0,10 cell — the player may stand a few
  cm from a wall — then up to `kCameraBoomRadius = 0,42`; the horizontal boom is wider than the 0,35 near plane, so the wall is not
  clipped). When the 0,42 boom does not fit (angle), `BuildCamera` tries 0,28 and 0,14, and finally a vertical
  camera above the character at the shortest distance `Clearance` allows.
- Collision fixed for **partial blocks** (`PartialBlockBox`: 3/8 or 5/8 of a cell — previously a full cell
  blocked the camera everywhere and at a partial block the boom collapsed to 0,02) and **gradient ramps**
  (`GradientHeight` — solid only below the surface; previously a full cuboid blocked above the ramp).
- Wall predicate `HasWallTile` reverted to **`wall && !flat`** — exactly `wordWall` from `world3d_bake.cpp`; the tests
  `word != 0` and `wall` with `flat` blocked the camera on surfaces that do not exist in this renderer (e.g. `0x005b`,
  `0x12f6`) and moved the boom into empty cells, giving a "wall on screen" picture. The `near plane` stayed 0,35 (an attempt at 0,05 with
  clamp `z=max(view.z,near)` in `shader_common.cpp` gave streaks from geometry behind the camera; changing `w=view.z` broke
  projection — both reverted).
- World sprite cards (posters, street lamps, signs) have no collision: `models3d_draw.cpp` in the colour pass
  skips a billboard whose sphere `0,5·√(w²+h²)+0,25` touches the eye (the shadow pass still draws it — the shadow does not flicker).

**4. TPP: A/D is strafe, S = backpedal, no camera rotation via keys.**
`twin_stick.cpp` (`PedControls`): in TPP the body rotation target is the **camera heading** (`Angle(fx,fy)` from `CameraYaw()`),
not the movement direction; `turn` without the `kTurnStep` limit in TPP; `sMove` movement remains the key direction in the camera frame
(A = sideways, S = backwards, W = forwards). Jumping (`jumping`) also turns towards the camera heading. `frame3d.cpp`: removed the
slaving of `sYaw` to walk direction on foot (that was what turned A/D into rotation). `CameraYaw()` returns
`sYaw + sCameraYawOffset` (the actual boom heading), so keys and crosshair are in the frame of what is visible.
Added `REG2_3D_STRAFETEST=1` (only A 10–70, then only S 70–130, log `[strafe]`).

**Verification (hidden, `sz:wil`, `REG2_3D_TPP=1`):**
- yaw sweep `0,45,…,315°` at `159,5,139,5` (`CAMDIST=3`): distances 0,55–3,0 (no 0,02), every frame with the character;
  at `CAMDIST=0,63` all 8 directions 0,55–0,63, character visible (the former "first-person" 135/180/225° is
  now boom rotation along the open street, not looking at the ceiling).
- `REG2_3D_STRAFETEST=1` yaw 90°: A (frames 10–70) — `x` holds 159,50, `y` 139,50→137,8 (sidestep), body 1,571 =
  camera; S (70–130) — backpedalling without view rotation (body follows the actual heading after the boom is pushed out);
  `REG2_3D_WALKTEST=1`: yaw holds 1,571, body 1,571, position grows along the camera.
- wall-hug `159,06,138,01` (wall corner): `distance 0,63`, eye 158,68,138,51 — character visible, camera beside the wall;
  strafe filmstrip (every 10 frames) — all frames with the character, minimum distance 0,55, clean (no geometry
  smears on screen).
- hidden smoke `[models3d] 92 models, 138495 triangles, 0 failed`, exit 0; `upstream_report.py --check` green
  (twin_stick.cpp 109 lines, markers on new hunks).

**Files:** `tools/models/blender/build_car.py`, `assets/models/car_*.glb` (83), `Source/3D/models3d_draw.cpp`,
`Source/3D/frame3d.cpp`, `port/src/twin_stick.cpp`, `docs-3d/{STATUS,README,UPSTREAM}-3D.md`,
`docs-3d/upstream/twin_stick.cpp.diff`. `/tmp/lv3` cleaned up.

### Turn 163 — TPP camera as a simple spring arm (no boom rotation), bushes as models at ground level

**What hurt.** In turns 161–162 the camera at walls looked for free space by **rotating the boom around the character**
(up to ±2,8 rad) and raising the angle with separate dampings. Effect: the camera "went haywire" — jumped sideways and changed
the view direction, and right at a wall geometry behind the eye smeared across the screen. Second problem: the sprites of
floating bushes were supposed to be models, but the old `bush_0/1.glb` were ~2× too wide (0,70 cell) and had
no base at all, so they looked like a green blob hanging above the ground.

**Camera (simple spring arm).** In `frame3d.cpp` all boom rotation, raise with damping
(`sCameraYawOffset`, `sCameraLift`, `FindBoom`, `BoomClear`, `CameraPitchAtLift`, radius thresholds) and `CameraYaw()` damping
were removed. Now `CameraYaw()` = `sYaw`. `BuildCamera` computes `distance = Clearance(focus, fwd, wanted)` in
the requested mouse direction and places the eye at that distance — **the camera simply moves closer to the character** when behind it
there is a wall/obstacle. When distance < `kCameraReadableDistance = 0,25`, it raises **only pitch** (same yaw,
step 0,04 rad up to 1,55 rad, not below −π/2), until it fits ≥ 0,25; otherwise the base boom. `Clearance()` walks
with step `kCameraStep = 0,03` with a small eye ellipsoid: `kCameraWallRadius = 0,06` (horizontal), `kCameraVerticalRadius
= 0,08` (vertical). Blocks/walls/ramps/diagonal walls unchanged from turn 162.

**Blurring at the wall (the real cause).** `ProjectWorld` in `shader_common.cpp` clamped `z` to near,
and then used it as `w`, so geometry behind the eye got a positive `w` and was projected across the whole screen.
Now `w = view.z` (without clamping), `clip.xy` without multiplying by z — hardware clips near correctly. `uNearFar`
in `pass3d.cpp` changed from (0,35, 220) to **(0,05, 220)**, so the camera can approach closer to a wall without
texture penetration.

**Bushes.** `tools/models/blender/build_tree.py` → `build_bush()` rewritten: `bush_0` (`objects::bush_11`) is a low
bush ~0,34×0,30 cell (bounds x −0,174..0,163, z −0,157..0,158, y −0,002..0,295), 353 tri; `bush_1`
(`moving_bush_123`) ~0,38×0,44 with trunk and branches, 370 tri. Both have visible stumps/branches and bottom
vertices on the ground (`y = −0,002`) — they do not float. Models installed in `assets/models/bush_0.glb` and
`bush_1.glb`; the sprite→model swap in `frame3d.cpp` (`HideSprite` → `FindBush(0/1)`) was already from an earlier
turn and now works on the correct models.

**Verification (hidden, `sz:wil`, `REG2_3D_TPP=1`):**
- yaw sweep at start (8 directions): distances 0,42–0,63, every frame with the character, no black/blurred frames;
- filmstrip `REG2_3D_STRAFETEST=1` at a wall: min distance 0,27, camera moves closer / looks from above, zero
  yaw rotation sideways, character visible in every frame;
- `REG2_3D_TESTBUSH=1`: log `[render3d] test bush: spawned ...`, `[objdbg] object 11 drawn as bush model 0`,
  `[models3d] 92 models, 138176 triangles, 0 failed` (319 tri fewer from the bushes); screenshots from the side and from above — the bush
  stands on the ground by the wall, size like the character;
- hidden smoke exit 0; `python3 tools/repo/upstream_report.py --check` green (no changes to upstream files in this
  turn — `twin_stick.cpp` unchanged since turn 162).

**Files:** `Source/3D/shader_common.cpp`, `Source/3D/pass3d.cpp`, `Source/3D/frame3d.cpp`,
`tools/models/blender/build_tree.py`, `assets/models/bush_0.glb`, `assets/models/bush_1.glb`,
`docs-3d/{STATUS,README}-3D.md`. `/tmp/lv3` cleaned up.

### Turn 164 — sprite orientation as in the original `Sprite::Draw`, phone booth as a 3D model

**Report.** The phone booth in TPP looked rotated by 180° (and twisted). It was necessary to check in the
original reg2 how the sprite should be drawn, say what the restoration changes, and replace the booth with a 3D model.

**What the original does (`reG2/Source/sprite.cpp`).** `Sprite::Draw` (approx. 1127–1190) does not draw a billboard: it takes
`mpVisualShape->mCorners`, which `SpriteShape::UpdateRotatedBoundingBox` (2518–2640) sets in the **map
plane** (XY, `z = RoundZToLayer(mZpos)`), rotating the corners by `mRotation` (`RotateByAngle` from `Fix16_Point.hpp`:
`x' = x cos + y sin`, `y' = -x sin + y cos`; `Ang16` has 1440 steps per revolution, `sin(a)` positive at 90°). UVs
(`SetTileVertUVs`, sprite.cpp:133): corner 0 (world `(-w/2,-h/2)` at rot 0, i.e. north-west) gets
`u,v = (0.3,0.3)` — the top-left pixel of the art; 1 = top-right, 2 = bottom-right, 3 = bottom-left. The top-down screen
(`ProjectWorldPointToScreen`) has +x right and +y down, so at rot 0 the top of the art points north (`-Y`),
and at 90° (`Ang16 = 360`) the art is rotated **counter-clockwise** on screen (top of art → west).
The original never "stands up" a sprite and never rolls it around the view axis — rotation is always in the ground plane.

**What our billboard did (`models3d_draw.cpp`, `kSpriteVS`).** The camera quad (`uRight/uUp`) rotated the art
in the screen plane **with the same formula** as the original in the world, but in a screen coordinate system with y up — i.e.
the opposite way from the original in the world with y down; in addition `v=0` (row 0 of the sheet = top of the art) sat on
the bottom corner of the quad, so the art was **flipped vertically**. Effect: at rot 90° (phones in `wil` have rot 360)
the image differed from the original by **180°** (exactly what the user reported), and at rot 0 it was mirrored top-bottom.
Screenshot comparison: the game's own 2D frame (`REG2_2D_SELFTEST`/`REG2_2D_SHOT`, phone 158.5,138.5) vs our
`REG2_3D_TOPDOWN3D=1 REG2_3D_TOPDOWNDIST=6` — in 2D the orange handset is on top, in ours at the bottom.

**Fix (restoring the original orientation).**
- `models3d_draw.cpp` sprite quad: the top of the quad (`aCorner.y=+0.5`) now has `v=0` (sheet row 0), the bottom `v=1`;
- `kSpriteVS`: when the camera is near-vertical (`down = clamp(-uFwd.z,0,1)`, `smoothstep(0.80,0.95,down)`) the art
  rotates in the billboard plane as in the original (`turn = (x·c − y·s, x·s + y·c)`, i.e. +angle in the screen
  y-up system = counter-clockwise), and in a side view (TPP) it stands upright (`turn = corner`). The object's angle
  remains a rotation in the map plane — as in the original — and not a screen roll;
- `uFlat` (ground decals): world = `(x·c − y·s, −x·s − y·c)`, exactly the original's `RotateByAngle` on (art
  right, art up = `-y`); previously decals were rotated by 90° and flipped due to the wrong `v`;
- shadow card in the depth pass: `vec3(c, -s, 0)·x + vec3(0,0,1)·y` — after the `v` fix the top of the art is at the top of the
  card (previously the silhouette was upside down); rotation in the ground unchanged.
The change applies to all billboards (objects, pickups, car/ped fallbacks, `REG2_3D_SPRITES=1` mode) and decals;
in the 3D top-down view (audit) it restores consistency with the game's own frame. In TPP the art stands upright instead of lying down
at the object's angle; in 2D top-down nothing changes (the game draws its own layer).

**Booth model (`tools/models/blender/build_phone.py` → `assets/models/obj_0.glb`).** The old `obj_0.glb` (script
`make_phonebooth.py`, 1008 tri) had its origin at half height, 1,9 cells tall (4,5× the pedestrian, 0,42)
and was offset 0,58 cells from the centre — once hooked up it would stand like a tower half buried in the ground. New model:
0,48 × 0,46 × **0,61** cells (footprint within the sprite's 0,50 × 0,47 and the object collision, a head taller than the
player), bottom at `y=0`, 420 tri, 6 materials: `booth_frame` (frame/plinth/panels/canopy/side signboard),
`booth_glass` (glass in the sides and back with vertical posts), `booth_dark` (phone housing, cord), `booth_steel`
(keypad, handle), `booth_sign` (roof signboard and strips), `booth_handset` (handset). **The front is open**
(no glass) — the phone and handset are visible inside; previously the full glass panes were opaque and the booth read
as a single block. `make_phonebooth.py` removed.
`models3d.cpp`: `obj_NNN` is the hook object slot (`FindObject(0)`, kind 2), not a sprite index.

**Hookup in TPP (`frame3d.cpp`).** `IsPhoneObject(objectIdx)` covers all 17 states of the four colours
(163,164,174,176–181,184–191); `HideSprite` → `FindObject(0)` → `AddObject(..., angle)` with `ReadPhoneLook`
(from the sprite the game would show in that state: dominant colour → `booth_frame` = gang colour, reddest →
`booth_handset`, as in the art: beige for a non-ringing phone, orange-red for a ringing one;
states 510/511/512 gave frame 0,39/0,65/0,84 and handset 0,52/0,37/0,31 vs 0,98/0,34/0,20 respectively).
`models3d_draw.cpp`: `AddObject` (colours in `mColours`) + `ObjSlot` (`frame`/`handset` materials take slot 0/3)
+ switch `REG2_3D_PHONEDBG=1`. The `REG2_3D_SPRITES=1`/`TOPDOWN3D` mode still draws the billboard (the hook is after
the sprite-mode return), so 2D comparisons remain possible.

**Verification (hidden, `sz:wil`):**
- 2D game frame vs `TOPDOWN3D` after the fix: phone 158,5,138,5 (rot 360) in both with the orange handset at the top,
- TPP start `YAW=3.93`: booth as a model (`[objdbg] object 164 drawn as phone model 85`), `[models3d] 92 models,
  137588 triangles, 0 failed` (137492 → 137588 = +96 tri for the new obj_0), exit 0;
- TPP `CAMAT=158,138,2 YAW=4.712` (camera from the open front): visible frame, signboard, open portal with the phone
  (dark housing + steel frame), orange handset on the left post, handle; the booth stands on the ground,
  height ~1,5× the player;
- `REG2_3D_SPRITES=1` TPP: exit 0, billboards stand upright; `TOPDOWN3D` exit 0;
- `python3 tools/repo/upstream_report.py --check`: green (no changes in upstream files in this turn).

**Files:** `Source/3D/models3d_draw.cpp`, `Source/3D/models3d_draw.hpp`, `Source/3D/models3d.cpp`,
`Source/3D/frame3d.cpp`, `tools/models/blender/build_phone.py` (new), `tools/models/blender/make_phonebooth.py` (removed),
`assets/models/obj_0.glb`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv4` cleaned up.

### Turn 165 — cables over the street do not fall apart in 3D (wire tiles stay flat)

**Report.** In TPP looking up (pos. 156,1 147,1, yaw 177°, pitch 42°) black streaks hung across the sky,
torn into pieces at various angles (screenshot: two horizontal lines near the sun + several oblique ones lower down + vertical
"forks" on the walls). These were not models or sprites — `NOMODELS=1` changed nothing, and `POSVIEW=1` coloured
those pixels like world geometry. `PICK` on the pixel of a line hit a lid triangle at z=5,00 (cell 156,145,
`tri 201305`, vertices (156,145,5)-(157,146,5)-(156,146,5)); the position from `POSVIEW` confirmed it (156,22 145,73
5,00).

**What it is.** `REG2_3D_MAPDBG` (extended from levels 0–3 to **0–7**, because cables sit on level 4) showed on
cells 155–157 × 143–145 level 4 lids with tiles: `0x9092` (tile 146 + rotation `0x8000`), `0x9096`/`0x1096`
(tile 150), `0x911d/0x911e/0x911f` (tiles 285–287). `REG2_3D_TILESHOT` of these tiles: transparent backgrounds (opaque
0,8–11 %) with thin lines and insulators — **cables/wires over the street**, that's how GTA2 draws them: a transparent
overlay laid flat high above the map (level 4 → z=5), arranged in a run across neighbouring cells.

**Cause.** The "object lids" pass from turn 129 (`StandUpObjectLids` in `world3d_bake.cpp`) took every
transparent, mostly empty lid that has a wall beside it (and has no wall words of its own), and stood it
upright on that wall. A wire tile met this condition when there was a building wall next to it — so a piece of cable
stood upright on the wall (z=4..5), while the neighbouring piece without a wall stayed flat at z=5: one wire tore
into streaks in the air. `REG2_3D_FLATLIDS=1` (no standing up) glued the cables back together — that confirmed
the cause.

**Fix.** In `world3d_bake.cpp` (object lids pass): after finding a wall, the 4 neighbours in the same
level cell are checked — if any of them has a lid on a block without wall words and its tile is also an object tile (`tileIsObject`,
cut-out and `opaque*2 < total`), then the tile is a **run** (wire overlay), not an isolated object: it stays
flat and does not go onto the standing-up list. Only an isolated object (street lamp, traffic light, sign) stands on a wall.
Log: `object lids: 382 of 412 stood up ... (1608 overhead cable tiles kept flat; REG2_3D_FLATLIDS=1 keeps them all
flat)` — previously `1648 of 2020` (i.e. 1266 wire tiles were wrongly stood up). World: 302996 → 300457
triangles (duplicate triangles of stood-up lids disappeared). Cable tiles are still drawn and have cut-out
(looking from below you see lines and insulators against the sky as in the original top-down).

**Verification (hidden, `sz:wil`):** the same view (156,1 147,1, yaw 177°, pitch 42°) after the fix: the two upper wires
run continuously from the bracket on the left wall to the bracket on the right, the lower oblique ones — from the bracket on the lower building
to the right wall; nothing hangs broken in the air. The view matches `REG2_3D_FLATLIDS=1` (there the cables are also
continuous), except that by default street lamps/traffic lights (382) stand on walls as before. `bil`: `168 of 259 stood
up (1876 overhead cable tiles kept flat)`, exit 0. Hidden smoke `wil` (3×): exit 0, `[models3d] 92 models, 137588
triangles, 0 failed`. `upstream_report.py --check`: green (fork files only).

**Files:** `Source/3D/world3d_bake.cpp` (run rule + MAPDBG 0–7), `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv5`
cleaned up.

### Turn 166 — flying scraps in the air are the "undersides" of transparent lids (the cause, not the symptom)

**Report.** After turn 165 the cables are continuous, but in the air (view 156,3 144,6, yaw 168°, pitch 36°) there remained
short loose streaks; in top-down they are not there and should not be. The cause must be verified, not patched.

**Cause verification.** `PICK` on the pixel of the scrap (500, 357) hit triangle `242100`: vertices
(156,00 141,00 5,00)-(157,00 142,00 5,00)-(157,00 141,00 5,00), **normal (0,00 0,00 −1,00)** — that is
an **underside** (downward-facing surface), not a lid (those have normal +1). `REG2_3D_MAPDBG=151,140,162,150`
(levels 0–7) showed that cell 156,141 has at level 5 `lid 0xf11e` = **tile 286** (a transparent wire tile,
opaque 0,8 %), and at level 4 `lid 0000` — there is no solid mass there, only a transparent overlay at
height z=5..6. `POSVIEW=1` confirmed the pixel position (156,88 141,35 5,00). The scrap is therefore the **underside** of a level-5 block:
the "undersides" pass in `world3d_bake.cpp` (line ~1298) for every block with a lid (`hasTop`) that
hangs over an empty cell and has ≥2 neighbours with floor at the level below, adds downward-facing triangles and paints them with
**the same tile art as the lid**. For a wire tile this means a second copy of the cable on an invisible ceiling
one storey lower — from the street it looks like broken streaks in the air. In top-down the underside of a cell is never visible
(the camera looks from above), hence the 2D vs 3D difference.

**Fix (the cause).** In `world3d_bake.cpp` before the undersides pass: `lidIsObject = (mLid & tile_idx_mask) != 0 &&
tileIsObject(faceTexture(mLid))`. An object tile (wire, hanging street lamp, sign) is decoration, not mass
(`tileIsObject` says the same in the comments since turn 130) — a block with such a lid is not an overhang and does not get
an underside. Log `wil`: `undersides` **2078 → 2006** (removed 36 triangle pairs = 72 triangles; world 300457 → 300385).
`bil`: exit 0, `world baked 362114 triangles`, `168 of 259 stood up (1876 overhead cable tiles kept flat)`.
`PICK` on the same pixel after the fix: `no captured triangle and no solid cell on that ray` — the scrap is gone;
the main wires (upper flat lids at z=5/z=6) remained continuous and match the game's 2D frame.

**Verification:** screenshot from the same position: wires run uninterrupted from the brackets on the walls, zero
loose streaks; the 156,1 147,1 view from turn 165 still clean; hidden smoke `wil` exit 0 (`92 models, 137588
triangles, 0 failed`). `upstream_report.py --check`: green.
**Files:** `Source/3D/world3d_bake.cpp`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv6` cleaned up.

### Turn 167 — open booth with a visible handset inside; only the handset glows and only when ringing

**Report.** Fix the booth model: it should be open, add a handset inside and let only it glow when the
phone rings.

**Model (`tools/models/blender/build_phone.py` → `assets/models/obj_0.glb`).** Instead of a glass box with panes
(which in TPP were opaque anyway and read as a closed booth) the booth is now **open**: plinth,
four posts, a full rear wall and low side panels (down to y=0.20), front and upper parts of the sides open, roof with
a sign. Inside on the rear wall: apparatus (dark housing), steel keypad with 12 buttons, coin mechanism,
shelf, and on the cradle the **handset** (handle + two ends, material `booth_handset`) with a cable — visible from the front and
sides. Materials: `booth_frame`, `booth_dark`, `booth_steel`, `booth_sign`, `booth_handset` (without `booth_glass`).
456 tri (+36), 0.48 × 0.46 × 0.61 cell, bottom at y=0. Colours as before from the sprite (`ReadPhoneLook`).

**Handset glow.** `Instance::mGlow` (new field), `AddObject(..., glow)`; in `frame3d.cpp` `HideSprite`
computes `ringing` only for the four ringing states (`blue_phone_164`, `red_phone_177`, `yellow_phone_179`,
`green_phone_181`) and `glow = 0.72 + 0.28·sin(frame·0.30)` (0 outside them). In `models3d_draw.cpp`: `uGlow` is
set only for the mesh with material `ObjSlot == 3` (`booth_handset`) — frame/housing/keypad/sign get
0 — and the fragment shader adds emission `lit += vec3(1.0,0.45,0.14) * (0.55+0.45·g)·g`. So only the
handset glows, and only in the ringing state; in the non-ringing state the handset has the colour from frame 510 (beige) and zero
emission.

**Verification (hidden, `sz:wil`, TPP):**
- ringing phone at start (object 164, sprite 511/512): `[phonedbg] ... handset 0.52 0.37 0.31, ringing 1
  glow 0.80 / ... handset 0.98 0.34 0.20, ringing 1 glow 0.46`; front screenshot (`CAMAT=158,138,2 YAW=4.712`):
  open booth, apparatus, keypad and a bright orange glowing handset visible; background/frame unchanged;
- non-ringing: `REG2_3D_TESTPHONE=1` (new hook: object `blue_phone_not_ringing_163` in front of the camera):
  `[phonedbg] object 163 sprite 510 ... handset 0.59 0.50 0.43, ringing 0 glow 0.00` — beige handset, no
  emission, whole booth dark; side view (`YAW=1.5708`) shows the open interior and the low side panel;
- `[models3d] 92 models, 137624 triangles, 0 failed`, exit 0; 2D/top-down unchanged (there the game draws sprites).

**Files:** `tools/models/blender/build_phone.py`, `assets/models/obj_0.glb`, `Source/3D/models3d_draw.{hpp,cpp}`,
`Source/3D/frame3d.cpp`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv7` cleaned up.

## Turn 168 — shimmering cut-out texture takes priority over the wall, taller Schmidt, car textures scaled on the fly, camera on ramps

**1. Shimmering wall (cut-out priority).** Report: in the 3D view at a specific spot the texture shimmers, in
top-down it's fine; "priority has to be given". Screenshot HUD: `cell 146,14 lvl 2`, `pos 146.0 14.4 2.4`, `yaw 47`,
`pitch 28`, `see 147,15 lvl 3 +x tile 62 cut`. Reproduced in `wil` with waypoint `146.0 14.4 2.0`, `YAW=0.8203`,
`PITCH=0.4887`: on the wall there is a diagonal band of **stippling** (black-green checkerboard) around the "DAMN DOOR"
sign and the fan, and `CUTVIEW=1` shows it is a cut-out tile (tile 61/62). `MAPDBG=146,13,149,16`: cells
146,14/146,15 lvl 3 (empty air) have `R 0x1c3d` / `0x1c3e` = cut-out decoration on plane x=147, and
block 147,14/147,15 lvl 3 (solid) has `L 0xdea` = its own wall **at the same x=147**. The 2D game simply paints the
decoration on the wall; in 3D both walls are coplanar and with `GL_LESS` randomly the first or
the second wins (depth interpolation of different triangles gives differences at pixel boundaries) — hence the band that flickers as the camera
moves. `PICK` in the band: hit 0 at `tri 135409` (x=147, normal +x, `alphaTest 1`, tile 62 cut), hit 1
at x=148 `alphaTest 0` (wall).
**Fix:** in `world3d.cpp` (`Draw`) cut-out batches in the colour pass (not in shadow passes) are drawn with
`GL_POLYGON_OFFSET_FILL` and `glPolygonOffset(-1, -2)` enabled — the decoration takes priority over the wall under it, just
like in top-down; `glPolygonOffset` added to `gl_funcs.hpp`. The flags are toggled only when the batch state changes, and
disabled at the end of `Draw`. **Verification:** the same frame after the fix — the band is gone, sign and fan
clean, wall unchanged; `TOPDOWN3D=1 TOPDOWNDIST=6` at this spot unchanged; `PICK` and `TRIDBG` the same
triangles.

**2. Cars: taller Schmidt (proportions like in sports cars).** The Schmidt model (#36, `shape.body = hypercar`) had
a height of 0.58·width = 0.206 cell, i.e. 0.55 height-to-width, while all sports cars have
0.64 (measurement `modelsheet.py --no-sheets` on 83 cars; Schmidt was the lowest on the whole list). `build_car.py`:
hypercar `height` 0.58 → **0.66**, `belt` 0.58 → **0.60**, lower clamp 0.20 → 0.22. Rebuilt `car_036.glb`:
1882 tri (was 1858), dimensions 0.378 × **0.234** × 0.865 (h/w 0.62 — consistent with sports 0.64, still a low, wide
wedge with a teardrop roof). Sheet `modelsheet.py --only 36`: the side profile reads like a sports car, not a
flattened prototype.

**3. Car textures: on-the-fly scaling (`CarTextureScale`).** `SpriteTex` now keeps the original artwork pixels
and the rim/end strips cut from them (`mSource`, `mRimSource`, `mEndSource`); `UploadSpriteTextures()` builds from them
the plan, rim and end at the requested scale (Lanczos-3 + light unsharp, premultiplied alpha — as before) and swaps
the textures under the same sprite key (old GL names deleted). `CarTextureScale()` computes from eye distance,
`mTanHalfFov`, viewport height and the car footprint (`mPlanHeight`) the required density
(`px/cell · planHeight / (sourceH · mRect[3])`) and picks the threshold **2× / 4× / 8×** with ~20 % hysteresis at the boundaries
(and a 1024 px limit on the longer edge). The draw loop (`models3d_draw.cpp`) calls it for each car
(`mPlanKey`) in the colour pass, before binding the texture; `PlanUv`, `uPlanRect`, `uPlanTexel` remain in
units of the original artwork, so only the density under the shader changes. `REG2_3D_CARTEXSCALE=<1..8>`
forces a fixed scale, `REG2_3D_SPRITEUPSCALE=<1..4>` disables the on-the-fly selection (A/B), `REG2_3D_CARTEXDBG=1` logs
`[cartex] <key> <w>x<h> scale <old> -> <new>`.
**Verification** (`TESTCAR=36 TESTSKIN=31 CARTEXDBG=1`): `TESTDIST=0.9` → `38x56 scale 0 -> 4` and `4 -> 8`;
`TESTDIST=1.6` → stays 4; `TESTDIST=5.0` → `4 -> 2`; close-up screenshot — mask, windows and roof sharp (8×),
rim/end strips still sit on the sides (same uv layout).

**4. Camera on a ramp.** Report: while driving up a ramp the camera buries itself in the car and nothing is visible.
Cause: the gradient ramp block has a lid tile, so `CameraBlocked()` first checked it as a **full
cube** `[x,x+1]×[y,y+1]×[z,z+1]`; the look point (0.37 above the ramp surface) and the whole boom lie inside
that cell → `Clearance()` returned 0.02 from the first step. Additionally, on the descent the horizontal boom enters
rising ground half a cell behind the car. **Fix:** (a) `CameraBlocked()` excludes gradient ramps from the
cube test (`gradientSlope = IS_GRADIENT_SLOPE && !IS_AIR_TYPE`) — their volume is described only by `GradientHeight`;
(b) `RampGradientAt()` computes from the gradient of the block under the feet the ground slope in `+x`/`+y` (it also checks the level
below when the feet are on a seam), and `BuildCamera` adds to pitch `atan(gradX·sin(yaw) + gradY·cos(yaw))` with
smoothing (0.5 when increasing, 0.2 on return) — the boom tilts with the ramp and the eye stays 0.37 above
its surface along the whole length. **Verification (hidden, `wil`):**
- 8-cell uphill (x=21..28, y=36..39, lvl 2, `slope 0x71`, block with lid `0x2b3`): waypoint `25.5 37.5 2.44`,
  `CAMDIST=1.575`: in both directions `distance 1.58 wanted 1.58` (before the fix 0.02), eye 0.53 above the ramp
  surface in both directions, screenshots show the road and horizon without burial into car/ground;
- steep 1-cell ramp (86,15 lvl 1): `distance 0.66` up and `1.17` down (previously 0.02), without entering
  under the surface;
- wall regression (alley `156.3 140.8`, `CAMDIST=2`, yaw 0/90/180/270): 1.02 / 1.02 / 2.00 / 2.00 (unchanged);
  flat ground `146.0 14.4`, `CAMDIST=0.63`: 0.63 (unchanged).

**Other:** `[models3d] 92 models, 137648 triangles, 0 failed` (wil and bil, exit 0), `car models: 83 vehicles,
0 without a model`; `tools/repo/upstream_report.py --check` green. **Files:** `Source/3D/world3d.cpp`,
`port/renderer/gl_funcs.hpp`, `Source/3D/models3d_draw.cpp`, `Source/3D/frame3d.cpp`,
`tools/models/blender/build_car.py`, `assets/models/car_036.glb`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv8` cleaned up.

## Turn 169 — more open phone booth rotated like the sprite; car body details computed from cross-sections

**1. Phone booth (`tools/models/blender/build_phone.py` → `assets/models/obj_0.glb`).**
Report: "design the booth model more open like the sprite and rotate it accordingly, so it faces the same
side as the sprite". Comparison with the 2D frame (`REG2_2D_SELFTEST`/`REG2_2D_SHOT` at 158.5,138.5, sprite 510/511):
from above the sprite is a **U** of blue frame — a thick strip at the back (north), two side strips to the front edge,
an open hole to the **south** with apparatus, keypad and a **horizontal handset high on the rear wall** visible inside;
there is no roof or plinth, and the previous model (456 tri: plinth, 4 posts, low panel, roof slab + sign blocking
the top view) read as a closed booth and was **rotated by 90°** — at rot 360 (90°) its front (-z)
fell to the east (+x), while the sprite has the opening to the south (+y).
New model (408 tri, 5 materials): full rear wall (0.60 high, 0.07 thick — the frame strip in the sprite),
two side walls (0.045 thick, 0.54 high) reaching the front, **no roof and no plinth** (interior visible
from top and front); on the rear wall apparatus, steel 4×3 keypad with buttons, coin mechanism, shelf;
**handset horizontally at the top** (handle + ends + cradle + cable); narrow sign on the front face of the rear wall
(from above a blue edge remains like in the sprite). Authoring space = glTF (x depth, y up, z width),
**open front at -x**: the shader rotates `(x·c+y·s, −x·s+y·c)`, so at rot 360 -x lands at **+y (south)**,
and the wall with apparatus and handset at -y (north) — consistent with the sprite. Volume: 0.48 wide × 0.455 deep × 0.62 high.
Hidden verification (`wil`): TPP `CAMAT=158,138,2 YAW=3.14159` (camera from the south) — open front visible,
keypad, coin mechanism and orange-glowing handset; top view above the booth — U with a blue back to the north
and the handset on it; `[models3d] 92 models, … 0 failed`; `REG2_3D_TESTPHONE=1` (non-ringing state) unchanged —
beige handset, no emission.

**2. Vehicle body details (`tools/models/blender/build_car.py`, all 83 cars).**
Report: "more detail while keeping optimization, without too many protruding and uneven elements —
work it out properly". A common detail set computed from the **exact cross-section that the loft built**
(`section_half_at` + `rounded_half_at` / `dome_half_at` with the same `half_width`, `y_bottom`, `y_top`,
`top_scale`; builders supply their own `flank(z, y)`):
- **rocker strip** (`add_rocker_strip`) between wheel arches — a 3-segment strip, 0.003 above the side (12 tri);
- **arch lip** (`add_arch_lips`) — a thin ring around the opening cut by the loft, same centre
  `(wheel z, wheel radius)` and `arch_radius`, 5 segments of the upper arch (40 tri);
- **door handles** (`add_door_handles`) — one per `DOORS` wing (wing end per `hinge_rear`), on the door panel
  (`+0.013` for `flank_panel` wings, 0 for those cut from the loft); in threebox they replaced the old approximation
  `station_half_width*0.94` (12–48 tri);
- **mirrors** (`add_mirrors` + `mirror_base`) — a small head 0.008 × 0.010..0.018 × 0.013..0.022 on the A-pillar,
  `max(flank, half+0.010)` only when the window wing reaches that z; protrusion ≤ 0.019 cell (24 tri);
  mirrors were also given to onebox/cabbox/beetle/tractor (previously only threebox);
- **side markers** (`add_side_markers`) — amber front / red rear, 0.085 length from the end,
  0.006 thick, at lamp height (48 tri);
- **plate** (`add_plate`) — 0.24 wide (max 0.11) × 0.018..0.030, 0.009 before the end, on the bumper (12 tri);
- **grille** (`add_front_grille`) — dark plate + chrome strip on the nose, width `min(0.34 width, 1.3 half-nose)`
  (24 tri);
- **exhaust** (`add_exhaust`) — a short 6-sided pipe under the rear bumper on the right; skipped for the hypercar
  (it has two), tractor (chimneys), tank, trailer and train (24 tri).
Beetle: handles, mirrors, plates, exhaust (fenders and treads were already there); tractor: handles, mirrors, front
plate; train/tank/trailer/tank unchanged (train: 0 tri difference). Measurements (`modelsheet.py --no-sheets` on 83
cars): **116,312 → 126,296 tri (+8.6 %**, still 24 % less than 168,260 before turn 162), median +100, max +232;
degenerates 0, inverted winding 4, open surfaces 0 — unchanged; external width grows by at most
**0.033 cell** (Box Truck mirror, median 0.003), length max +0.016 (plate/exhaust), height 0.
Visual verification `modelsheet.py --size 512` on 0/8/23/34/36/41/63/79: strips and arches sit on the side,
handles on the door panels, mirrors by the A-pillar, markers and plates at the ends — nothing stands beside the body.
**Other:** hidden smoke `[models3d] 92 models, 147584 triangles, 0 failed` (`wil`, exit 0),
`car models: 83 vehicles, 0 without a model`; `upstream_report.py --check` green.
**Files:** `tools/models/blender/build_phone.py`, `assets/models/obj_0.glb`, `tools/models/blender/build_car.py`,
`assets/models/car_*.glb`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv9` cleaned up.


## Turn 170 — improved water shader and procedural specular map

Report: "can you improve the water shader and add a specular map to the shader?". Water in both views is still the
world tiles that `PortWorld3D::IsWaterTexture` marks as water; the shared core function `PortScene::SceneWater`
(`Source/3D/scene_shader.cpp`) got a new body, so 3D and top-down compute the same water.

**Shader (`scene_shader.cpp`).** Instead of two waves and a flat normal:
- **6 directional wave trains** — a long swell (0.090 / 2.6) and 5 chops (0.060 / 4.1; 0.036 / 6.7;
  0.020 / 10.3; 0.013 / 13.9; 0.010 / 17.3) in different directions and at different speeds; `h` and gradient `g` computed
  analytically (sum of sines, not a shifted wave), normal `n + (-g·0.22) + micronormal·0.14`;
- **procedural specular map** `PortScene::WaterSpecularMap(gl)` — 128×128 RGBA8, tiled, linear mipmaps,
  lazily created and kept in a static cache: **RG** = ripple normal, **B** = glint intensity,
  **A** = crests (harmonics with integer frequencies, so the texture doesn't drift at the edges).
  `SceneWater` samples it twice in motion (scale 0.37 and 0.93 cell, shifted over time): RG gives the
  micronormal, and `specMap = clamp(0.30 + 0.50·w1.b + 0.25·(w2.b−0.5) + 0.30·smoothstep(0,35;0,85;artLuma),
  0, 1.15)` combines the map cells with the artwork brightness (painted white-water crests glint stronger). From this come
  `specTint = 0.20 + 0.32·specMap` and `shininess = mix(110, 290, specMap)` into `SceneSpecular` — the glint is
  tight and strong on bright map cells, soft and weak on dark ones;
- **colour**: the tile artwork stays (multiplier `0.86, 0.94, 1.00` × `0.95 + 0.08·hn`), troughs darker (`deep`
  mix 0.14..0.23), crests brighter (`shallow` +0.05..0.13), only the highest crests get a thin foam
  (mix ≤ 0.12 — the artwork already has foam, so it isn't painted over);
- **Fresnel Schlick** `0.02 + 0.98·(1−N·V)^5` with sky reflection along `reflect(-viewW, outNormal)`: horizon
  brighter (white mix 0.45) than zenith (0.20), mix ≤ 0.55 — water reflects the sky at an angle, it doesn't glow
  uniformly everywhere.

**Hooking up the map (unit 8).** `scene_shader.hpp`: `kWaterSpecMapUnit = 8`, declaration `WaterSpecularMap`;
the core declares `uniform sampler2D uWaterSpecMap`. `world3d.cpp`: `uWaterSpecMap` in `EnsureProgram`, in `Draw`
binding `WaterSpecularMap` to unit 8 alongside shadows/lamps/near cascade (`glBindSampler(8, 0)` + return to
unit 0). `gl_renderer.cpp` (upstream file, only inside existing blocks
`// reG2-3D (docs-3d/UPSTREAM-3D.md)`): `uWaterSpecMap = 8` in `CreatePrograms` and binding the map to unit 8
in the top-down modern lighting block (`TopDownLit()`), so top-down samples the same map as 3D.

**Classic mode.** The README says that `classic` has no water waves, but the water branch in the 3D world shader did not
check `uModern` (top-down did) — after strengthening the water the difference would be visible. The condition in `world3d.cpp`
is now `if (uWater > 0.5 && uModern > 0.5)`: in classic mode water in both views is the flat original artwork
(checked: `bil` screenshot, `REG2_3D_LIGHTING=classic` — tile without waves, texture only).

**Tuning.** The first version (gradient 1.05, micronormal 0.30, `specTint` up to 1.05, `shininess` 64..190,
Fresnel ×0.80) produced sharp white streaks across the whole surface. After reducing amplitudes (gradient 0.22,
micronormal 0.14), narrowing the glint (110..290), reducing Fresnel (0.55) and adding 2 chops that break up
the banding of the glint, the water has fine, scattered glints and readable crests, while the artwork (white crests) stays.

**Diagnostics.** `REG2_3D_WATERDBG=1` in `Source/3D/world3d_bake.cpp`: prints the first 16 water cells, bbox
and the number of water cells per 32×32 block (≥48). Results: `bil` — 12 water textures, 2231 cells (first 56.0 lvl 0),
dense blocks y 0..31, x 32..223; `wil` — 12 textures, 4860 cells (first 54.0 lvl 0).

**Verification (hidden):**
- 3D `bil`, port `CAMAT=100,8,0 YAW=3.14159 PITCH=-0.35 CAMDIST=7` (and 5): water with fine glints, crests
  and sky reflection, tile artwork and white foam visible; no shader compilation errors in the log;
- motion: frames 30 and 55 (same view) differ in the water area by 25,499 px > 12 (glints and crests flow);
- classic mode (`REG2_3D_LIGHTING=classic`): water flat, without waves (as per README);
- top-down: shared `SceneWater`, the pass draws without errors in `wil` and `bil` (top-down in this harness has the
  camera at `z = 1`, so city level 1 covers water at level 0 — water itself can't be captured in top-down here without changing camera
  height, but the scene program, lighting and tiles draw correctly);
- smoke `wil`/`bil`: `[models3d] 92 models, 147584 triangles, 0 failed`, exit 0; `water: 12 tile textures…`;
  `tools/repo/upstream_report.py --check` green (26 upstream files, all hooks `ok`).
**Files:** `Source/3D/scene_shader.cpp`, `Source/3D/scene_shader.hpp`, `Source/3D/world3d.cpp`,
`port/renderer/gl_renderer.cpp`, `Source/3D/world3d_bake.cpp`, `docs-3d/{STATUS,README}-3D.md`.

## Turn 171 — smaller phone booth, continuous flamethrower stream in TPP, car optimization

**1. Phone booth too large relative to NPC (`tools/models/blender/build_phone.py` → `assets/models/obj_0.glb`).**
Report: "the 3d model is too large relative to npc". Measurements: the phone sprite has a 32 × 30 px canvas (0.50 × 0.47
cell), but the **opaque artwork** in it is 25 × 29 px = **0.39 × 0.453** cell (alpha bbox from the `code_obj1` atlas,
frame `510`), and the 3D pedestrian stands **0.36** cell tall (`ReadPedLook`: rig 0.422 × 0.85). The previous booth
(0.48 wide × 0.455 deep × 0.62 high) was 1.7× taller than the character and 23% wider than the artwork. `add_box` now scales
the authoring dimensions by (depth 1.0, height 0.72, width 0.8125): volume **0.39 × 0.455 × 0.446** cell
(rear wall 0.45 high, side walls 0.39 high, thickness 0.036), 408 tri unchanged, 5 materials, open front
and rotation axis unchanged. Verification (`bil`, `REG2_3D_TESTPHONE=1`, TPP screenshot): booth ~1.25 pedestrian heights, still
fits within the object's collision box (0.50 × 0.47).

**2. Flamethrower in TPP: continuous stream (`Source/3D/frame3d.cpp`, `Source/3D/models3d_draw.{hpp,cpp}`).**
Report: "it should be a continuous stream". `Particle_4C` particles of state 31 (`EmitFlameStreamSegment`) go over
frames `mDef112BaseSpriteIdx + 73..88` (in `bil` sprites 379..393, dimensions 0.03..0.19 × 0.25..0.50 cell).
`HideSprite` drew them as ordinary lit billboards (dark cards covering the shooter). Now
`IsFlameStreamSprite` recognises this family of frames (type `code_obj2_8`, frame 73..88) and calls
`PortModels3DDraw::AddFlame`: an **additive billboard, without lighting or fog** (`uEmissive` in the sprite shader,
`oColour = texel.rgb · 0.55`, `GL_SRC_ALPHA, GL_ONE`), width `0.45·h`, height `0.62·h`. The flame pass is
in `Draw()` **after the models**: depth test on (the player occludes the rear part of the stream), depth write off
(particles add up, don't occlude each other), blend and `uEmissive` restored after the pass. Positions, frames and
particle count remain the game's — the change is purely presentational. Checked in `bil` (`GIVEWEAPON=8`,
`FIRETEST=20:55`, frames 24..52): the stream from the hands to the target is continuous (yellow core, orange edges), without
black cards and without streaks; also visible in classic mode.

**3. Optimization: the stutters were caused by car textures, not geometry (`models3d_draw.cpp`, `build_car.py`).**
Measurement in hidden TPP (`bil`, llvmpipe, `GTA2GL_STATS=30`): `gpu wait` 11.6 ms/frame unchanged, `REG2_3D_NOSHADOWS=1`
2.5 ms (shadows are the main rasterization cost in this environment — not models), `REG2_3D_NOMODELS=1` 11.49 vs 11.63 ms
(models cost **0.14 ms** — cars are not the fill-rate bottleneck). However telemetry `REG2_3D_TELEMETRY`
(every frame, 300 frames) showed stutters in frames where the car texture was rebuilt: **50.7 ms**
in frame 2 and **29.7 ms** in frame 236. The causes in the dynamic code from turn 168:
- `UpscaleLanczos()` called `Lanczos3()` (two `sin()` on `double`) for **every tap of every texel**: benchmark
  124×128 px: 26.8 ms at 4×, ~107 ms at 8× — on the main thread;
- the `SpriteTex` entry is shared by all cars of the same type, and the scale threshold was chosen by each
  instance separately from `entry.mScale`; additionally hysteresis was overridden by the base thresholds (2.75/5.5), so 2↔4 and 4↔8
  switched at lower thresholds than intended, and two cars of the same type at different distances could
  rebuild the texture back and forth **every frame**;
- the draw loop had `getenv()` per instance/material (`CARTEXSCALE`, `FADEDBG`, `FADEDIST`, `PEDMUTE`).

Fixes:
- **`UpscaleLanczos`**: Lanczos weights precomputed per phase (`LanczosTable`, there are `scale` phases for an integer scale),
  the source row unpacked once into premultiplied floats, no `sin()` in the loop, unsharp without copying the whole buffer;
  benchmark: **4× ~8 ms (3.4× faster), 8× ~29 ms (3.7× faster)**.
- **One scale per sprite per frame**: `EnsureSpriteEntry` creates the entry without upload; before the model loop of the colour pass
  it collects the plan sprite keys, computes the largest `CarTextureExact` over **all** instances carrying a given
  sprite and picks `CarTextureTier` with real hysteresis (2→4 > 3.3; 4→2 < 2.2; 4→8 > 6.6; 8→4 < 4.4; limit 1024
  px). Shadow passes neither create nor upload textures (the depth shader doesn't sample them). Effect: the car immediately
  gets the right threshold (`[cartex] 60x104 scale 0 -> 2` instead of `0 -> 4` and `4 -> 2`), and the jump of **29.7 ms in frame
  236 is gone** (16.6 ms); 10 scale changes in 300 frames → 9.
- **Instance culling in the colour pass**: `GpuModel` computes a bounding sphere in the level's local axes; an instance behind
  the eye / outside the camera frustum / outside the game's range (`FadeAt = 0`) is not sent to the driver (shadow passes unchanged,
  so the shadow doesn't disappear). `getenv` in the loop replaced with a static cache.
- **Fewer car materials**: in `build_car.py` materials with an identical shader state were merged — `car_tyre` and
  `car_underbody` → `car_trim` (dark slot), `car_rim` → `car_chrome` (bright slot); doors and lamps stay separate.
  All 83 cars rebuilt: **1057 → 828 primitives** (average 12.7 → 10.0, max 17 → 14), triangles unchanged
  (**126,296**), appearance identical (screenshot of test car 36 before/after). That's ~230 fewer draw calls per pass (colour
  + 3 shadow passes, when cars are in view).

**Verification:** hidden smoke `bil`/`wil`: `[models3d] 92 models, 147584 triangles, 0 failed`, `car models: 83
vehicles in the table, 0 without a model`, exit 0; no shader errors in logs; `REG2_3D_CARTEXSCALE=1` and
`REG2_3D_SPRITEUPSCALE` work; `tools/repo/upstream_report.py --check` green (0 changes in upstream files in this
turn); screenshots: booth vs player (`phone_after.png`), flame stream (frames 24..52), test car 36 with plan texture,
wil after culling. **Files:** `tools/models/blender/build_phone.py`, `assets/models/obj_0.glb`,
`tools/models/blender/build_car.py`, `assets/models/car_*.glb`, `Source/3D/frame3d.cpp`,
`Source/3D/models3d_draw.cpp`, `Source/3D/models3d_draw.hpp`, `docs-3d/{STATUS,README}-3D.md`.
`/tmp/lv11` cleaned up.

## Turn 172 — plates above water, visible water shader, booth in the sprite's rotation, trees instead of floating bushes

**1. Erroneous "ground" plates above water by the bridge (`Source/3D/world3d_bake.cpp`).**
Report (`bil` screenshot 155,8 lvl 2, bridge on the Lubyanka): beside/under the balconies in 3D there are floating
colourful ground plates visible that don't exist in top-down. `REG2_3D_PICK` on the plate hit cell 154,7 at z = 1.97, batch
9324 — that's `paveCells` ("replace an empty level-1 cell with `prevTexture`"), whose condition was
`pBelow->mLid != 0`, and under the bridge at level 0 there is **water** (tile 608), so every empty cell above water
got a random tile from the previous cell. Now `belowWater = PortWorld3D::IsWaterTexture(faceTexture(pBelow->mLid))`
and a cell above water is not paved (above solid ground the mechanism stays). Verification: bridge view
(`CAMAT=155,8,2 YAW=0.0175 PITCH=-0.314 CAMDIST=4.2 NOCAMCOLLIDE=1`) — floating plates gone, top-down unchanged
(2D draws its own layer).

**2. "There is no water shader at all" (`port/renderer/gbh_api.cpp`, `Source/3D/scene_shader.cpp`).**
Two causes:
- **top-down wasn't getting the water flag**: `Resolve` in `gbh_api.cpp` called `SetTextureWater` only in the upload block
  (`if (pData->mDirty[variant])`), and the water list (`PortWorld3D::IsWaterTexture`) is filled by the 3D bake, which in top view may run
  **after** the first upload of tiles — then `RTexture::mWater` stayed `false`
  and top-down drew water without the shader. Now the flag is set on **every** `Resolve` (after upload);
- **in 3D the waves were too subtle from typical angles**: by the bridge (camera ~3.7 above water, looking down ~20°) the water
  hardly differed from classic (pixel comparison: average difference 20/255, mainly darkening),
  because Fresnel/normals gave little and the sun glint landed elsewhere. `SceneWater` in `scene_shader.cpp`:
  normal tilt `(-g·0.38) + micronormal·0.26` (was 0.22/0.14), colour modulation `0.90+0.20·hn`
  (was 0.95+0.08), troughs `mix(deep, 0, 0.16..0.36)` and crests `shallow·(0.05..0.17)`, foam ≤ 0.16;
  Fresnel `0.06 + 0.94·(1−N·V)^4` with mix `0.12 + 0.58·fres` (≤ 0.68), horizon brighter (white 0.60),
  zenith cooler (blue 0.55) — waves reflect between these colours even when looking from above; wider glint:
  `specTint = 0.20 + 0.34·specMap`, `shininess = mix(36, 120, specMap)` (was 110..290).
  Verification: bridge view — clear, flowing bands of waves and brighter crests (as in the port); port
  (`CAMAT=100,8,0 YAW=3.14159 PITCH=-0.35 CAMDIST=5`) — still not blown out, glints and waves readable;
  classic mode still flat.

**3. Phone booth: size like the rotated sprite (`tools/models/blender/build_phone.py`, `assets/models/obj_0.glb`).**
Report: "its size should be the same as the sprite". The phone carries rot 360 (90°; `kAng16ToRadians =
2π/1440`), and the sprite's opaque artwork is 25 × 29 px (0.39 × 0.453 cell): after rotation the 25-pixel side
(depth from the opening to the wall) goes to **world y**, and the 29-pixel one to **world x**. Turn 171 had these axes
swapped (0.39 wide × 0.455 deep). Now `DEPTH_SCALE=0.8585`, `WIDTH_SCALE=0.9440`, `HEIGHT_SCALE=0.72`
→ volume **0.453 wide × 0.39 deep × 0.446 high** (glTF x = 0.391 deep, z = 0.453 wide), 408 tri, 5 materials,
open front at -x unchanged. Checked `REG2_3D_TESTPHONE=1` in `bil` — booth ~1.25 pedestrian heights.

**4. Trees from the map instead of floating bushes (`Source/3D/world3d_bake.cpp`, `Source/3D/world3d.cpp`,
`Source/3D/frame3d.cpp`, `Source/3D/models3d_draw.cpp`).**
Report: "provide tree models instead of floating bushes". Cause: in GTA2 a tree is a **volume of blocks** —
2×2 cells of flat lids with cut-out branch artwork at crown level (`bil`: tiles 219/220, `wil`: 856) and
sloped blocks above them (`slope c4/c8/cc/d0`, lid 1023, walls with the same leaf artwork — `bil` 220, `wil`
849). In 3D those pictures of branches lying flat/on walls read as floating bushes (in `wil` you could see
"Christmas trees" of crown blocks above the bush model). Solution:
- `tileIsFoliage` in `world3d_bake.cpp` recognises leaf artwork by pixels (cut-out, < 50% opaque,
  dark olive green: average brightness < 60, `g ≥ r`, `g−b ≥ 15`, `g−r ≤ 15` — rejects grilles, pipes, wood and
  bright green roofs `wil` 111/121/123);
- `blockIsTree` treats a block as a tree when any of its faces (lid or wall) has a leaf tile; such a block
  is skipped in the bake loop: `PortWorld3D::TruncateCapture(before)` discards what the game drew for it,
  and the bake builds no repaired walls/lids for it;
- after the bake, tree blocks are grouped into 2×2 stands (dense groups split by a 2×2 grid), each gets one model
  `tree_0` (`AddMapTreeModels` in `frame3d.cpp`), with its base on the highest non-tree surface below
  (`groundZ`) and scale from the highest crown level `(maxLevel+1+0.10−groundZ)/2.25` (0.40..1.35, ±6% from hash,
  random rotation). Result: `bil` 952 blocks → **119 trees**, `wil` 576 blocks → **72 trees**;
- tree models don't fade with `FadeAt` (scenery, visible like world tiles — `pModel->mKind == 4` in
  `models3d_draw.cpp`), and in top-down they enter the shadow map through `PortModels3DDraw::Draw` in `BeginShadow`
  (so parks still cast shadows after the crown blocks are removed). 2D top-down view unchanged.
Verification: `wil` (`CAMAT=45,15,1 YAW=0.7854 PITCH=-0.25`) before: bush model + hanging "Christmas tree" of blocks,
after: three full-size trees with trunks, no bushes/Christmas trees; `bil` (`CAMAT=182,193,3`, courtyard) — trees
visible in the background; `REG2_3D_NOMODELS=1` in `wil`: trees disappear (they were models), previously blocks
remained.

**Final verification:** hidden smoke `bil`/`wil`: `[models3d] 92 models, 147584 triangles, 0 failed`,
`car models: 83 vehicles in the table, 0 without a model`, `world baked: bil 359272 / wil 298557 triangles`
(~1.6–2.8 thousand fewer tree-block triangles), exit 0; `GTA2GL_STATS=30`: `bil` 66.4 fps / `gpu wait` 10.5 ms,
`wil` 65.5 fps / 11.8 ms (no regression vs turn 171); modern top-down (`REG2_2D_SELFTEST` on the bridge) — bake
passes, no shader errors; `tools/repo/upstream_report.py --check` green (26 upstream files, `ok`).
**Files:** `Source/3D/world3d_bake.cpp`, `Source/3D/world3d.cpp`, `Source/3D/world3d_capture.hpp`,
`Source/3D/scene_shader.cpp`, `port/renderer/gbh_api.cpp`, `Source/3D/models3d_draw.cpp`,
`Source/3D/frame3d.cpp`, `tools/models/blender/build_phone.py`, `assets/models/obj_0.glb`,
`docs-3d/{STATUS,README}-3D.md`. `/tmp/lv12` cleaned up.

## Turn 173 — fixing model loading in TPP, water as a rippling sheet with world reflection (no stripes)

**1. "All models stopped loading in TPP view" (`Source/3D/models3d_draw.cpp`).**
Regression from turn 172: in `TopDownLighting` (top-down shadow pass) we called `PortModels3DDraw::Ensure(gl)` for
tree shadows, and that happens on the first frame — **before** `PresentTpp` does `Load(".")` and loads addons
(`PortModels3D::Count() == 0`). In that situation `Ensure` built only the sprite program and set `sReady = true`
without the model program (`sProgram.mId == 0`), so later, when models were loaded, `Ensure` returned immediately
"ready" and **every model in TPP was skipped** (log: `[modeldbg] start: … program 0 ok 0`). Now:
- the sprite program build block has the condition `if (sSpriteProgram == 0)` (doesn't rebuild on subsequent calls),
- the `PortModels3D::Count() <= 0` branch returns `true` **without** setting `sReady`; the next `Ensure` after addons are loaded builds the model program and only then sets `sReady`.
Checked in normal TPP start (`REG2_3D_TPP=1`, without selftest, `bil`, `REG2_3D_TESTPHONE=1`): the phone and
character are models again; top-down start (`REG2_3D_MODELDBG=1`) builds the model program (`program 36 ok 1`) even
before the switch; smoke `bil`/`wil`: `92 models, 147584 triangles, 0 failed`.

**2. Water: rippling sheet instead of diagonal stripes + world reflection (`scene_shader.cpp`, `pass3d.{hpp,cpp}`,
`world3d.cpp`, `models3d_draw.cpp`, `shader_common.cpp`, `frame3d.cpp`).**
Report: "water shader looks striped, more like a rippling sheet — diagonal stripes look artificial" and
"more realistic with world reflection". Causes: (a) `SceneWater` composed the normal from 6 directional sine trains with fixed directions — on the sheet they gave parallel diagonal bands;
(b) the `WaterSpecularMap` map was also built from directional harmonics;
(c) water reflected only the procedural sky.
- **`WaterSpecularMap`**: generated from **isotropic, periodic value noise** (octaves 5/11/23/41,
  amplitudes 1.0/0.55/0.30/0.16, deterministic hash) — RG = normal from gradient (`−∂h·11`), B = glint (low
  + high octaves), A = crest. No direction = no stripes.
- **`SceneWater`**: two slow swells (`ph1/ph2`, opposite directions) give an overall rocking sheet, and three
  map layers (scales 0.105 / 0.245 / 0.56 cell, different drifts, each bent by the previous one's normal) give
  clumps of waves; normal `n + gs·0.40 + micro·0.46`; `hn` from layer A + waves; `specMap` from B of layers 2/3 + artwork
  brightness → `specTint = 0.12 + 0.20·specMap`, `shininess = mix(36, 110, specMap)`; colour: modulation ±10%
  (`0.94 + 0.10·hn`), foam ≤ 0.06.
- **Planar world reflection**: in `PortPass3D` a reflection target was created (RGBA8 + depth, frame size,
  `BeginReflection`/`EndReflection`/`ReflectionTexture`, `ClearColor 0,0,0,0`), and `frame3d.cpp` renders into it
  the world, models and sprites from a camera reflected about the water plane `PortWorld3D::WaterSurfaceZ()` (from the lid of water cells;
  in `bil`/`wil` z = 1.0), after the shadow maps and before the main `Begin`. The world, model and sprite shaders have
  `uReflectionClipOn`/`uReflectionClipZ` (in `CameraGlsl`) — they clip everything below `waterZ + 0.02`, so water
  doesn't reflect itself, and the target background stays transparent (alpha 0). `SceneWater` samples the target from unit 9
  (`uReflectionTex`, `uScreenSize`), offsets the sample by the wave normal (`warp = outNormal.xy·(0.022 + 0.016·fres)`)
  and blurs it with three taps in premultiplied alpha, blending with the sky reflection weighted by coverage; the final mix
  `0.16 + 0.70·fres` (≤ 0.82). Classic mode and top-down don't draw this pass (`uReflectionOn = 0`).
  Cost (`harbor`, `GTA2GL_STATS=30`): 9.61 ms with reflection vs 8.78 ms without (~0.8 ms/frame).
- **Diagnostics**: `REG2_3D_NOWATERREFLECT=1` (A/B without reflection), `REG2_3D_REFLECTIONSHOT=<png>` (preview of
  the reflection target).
**Verification:** screenshots `harbor` (port view) and `bridge` (bridge 155,8) in `bil`: water without diagonal stripes —
organic, moving clumps/patches of waves and reflection of wall/sky (harbor), calmer sheet with reflections (bridge);
no shader errors; `REG2_3D_TPP=1` normal start: models are back; top-down start without errors; smoke
`bil`/`wil`: `92 models, 147584 triangles, 0 failed`, `car models: 83, 0 without`, exit 0;
`tools/repo/upstream_report.py --check` green. **Files:** `Source/3D/models3d_draw.cpp`,
`Source/3D/scene_shader.cpp`, `Source/3D/pass3d.{hpp,cpp}`, `Source/3D/world3d.cpp`,
`Source/3D/world3d_capture.hpp`, `Source/3D/shader_common.cpp`, `Source/3D/world3d_bake.cpp`,
`Source/3D/frame3d.cpp`, `docs-3d/{STATUS,README}-3D.md`. `/tmp/lv13` cleaned up.

## Turn 174 — decorations flat like in top-down, 32 night lights without flicker, more booth details

**1. Lamps/decorations rotated 90° and hanging in the air — removing the "standing up" of object lids
(`Source/3D/world3d_bake.cpp`, `Source/3D/world3d.cpp`, `Source/3D/world3d_capture.hpp`).**
Report (`wil` screenshot, cell 199,240 lvl 2, tile 737): two lamps on the wall stood vertically, rotated 90°
and raised to the middle of the wall; in top-down the game draws them **flat** on the level lid. Cause: the
`StandUpObjectLids` pass from turn 129 (fixed in 165/166) took every cut-out, mostly empty object lid
that had a wall next to it and stood it vertically on the wall with the top at lid height. Turn 165 excluded only
cables (sequences of adjacent lids), so isolated lamps, awnings and signs were still rotated and hung in the air.
Now the **whole pass is removed** (`StandUpObjectLids` together with `ObjectLid` and `REG2_3D_FLATLIDS`): all cut-out
objects stay flat, exactly where and in the same orientation the game/top-down draws them (like cables since
turn 165). `tileIsObject` still excludes them from walls/undersides; the log `object lids: ... stood up` is gone.
**3D renderer audit vs top-down** (what 3D adds or reads differently and why it stays):
- deliberate exceptions stay: lowering the road by 0.03 (`kerb`), paving empty cells over solid ground
  (`paveCells`, without water), cell undersides (`undersides`), closing elevations from the neighbour (`wallsGap`), ground without
  a lid taken from the ceiling above it, repairs of tile 0 from the neighbour/shared, boxes over holes, `tileIsFoliage` with
  tree models instead of crown blocks;
- removed: the only wrong orientation transform — `StandUpObjectLids` (vertical rotation of decorative lids).
2D top-down (`gl_renderer`) unchanged. `wil`: world **297,793** tri, `bil`: **358,936** tri. Verification:
`REG2_3D_TOPDOWN3D=1 REG2_3D_TOPDOWNDIST=8` at 199.2 240.1 — lamps lie flat under the roof edge like the overlay
in top-down (previously vertical posts on the wall), TPP with `CAMAT` at 200,239 — no hanging objects.

**2. Night lights suddenly switching on/off — limit 16 → 32 and selection stabilization
(`Source/3D/shader_common.cpp`, `Source/3D/pass3d.cpp`, `Source/3D/frame3d.cpp`).**
Cause: a frame collected hundreds of lights within radius 64 cells and kept the **16** best, and `SmoothLights`
had 32 entries and on overflow skipped new lights or clipped active ones when writing the output (buffer
16) — without selection hysteresis two lights with a similar score swapped places when the player moved by a pixel,
which in the shader looked like a flicker/switch. Now:
- `kMaxDynLights` in GLSL and `kMaxDynamicLights` in `pass3d.cpp` = **32**, `sLights[32]`, selection of up to 32;
- `SmoothLights`: buffer of **64** entries, output first **all active** lights, only the remaining slots
  go to fading ones; when the buffer is full a new light takes over the slot closest to expiring instead of being skipped;
- hysteresis: lights selected in the previous frame (within radius 2 cells) get a 1.25 score multiplier, so the
  ranking doesn't oscillate at the 32 threshold.
Verification: `wil`, `REG2_3D_HOUR=23 REG2_3D_LAMPDBG=1` — `[lampdbg] lights share 1.00, 32 lights`, full list
of 32 lights, no shader errors, exit 0, night screenshot correct.

**3. More details and "textures" in the booth model (`tools/models/blender/build_phone.py`, `assets/models/obj_0.glb`).**
Report with a blue public payphone proposal: details from the reference added, without changing the outline (0.453 wide × 0.39
deep × 0.446 high), the front at -x or the open alcove: **1104 tri** (was 408), **9 materials** (new
`booth_label`, `booth_ink`, `booth_steel_dark`, `booth_key`):
- shell: a canopy above the rear wall (a stepped strip, not a roof over the whole interior), reinforced side corners,
  external panels with 4 screws per side, two steel mounting brackets with bolts on top;
- apparatus: dark frame and background, brushed steel face plate, 12 light keys in a dark socket,
  steel coin mechanism plate with a dark slot, label plate (2 lines), left instruction (4 lines), bottom
  instruction (2 lines), steel coin-return box with a dark recess and strip, lock panel, 4 corner screws,
  steel shelf with two brackets;
- handset: graduated orange/beige (game colour) handle with two ends (cup + cap), dark
  forks, coiled cable with 6 links and a lead to the housing; sign on the front strip of the canopy.
Still **only** material `booth_handset` glows (slot 3), the frame takes the gang colour (slot 0). Verification:
`REG2_3D_TESTPHONE=1` in `wil` from the front (camera at -x) — canopy, keypad and label plate, coin-return box,
shelf, handset visible; `[models3d] 92 models, 148280 triangles, 0 failed` (+696 tri = 1104−408).

**Final verification:** build `cmake --build build-3d-linux -j16` clean; hidden smoke `bil`/`wil` normal
TPP start (`REG2_3D_TPP=1 REG2_3D_MAXFRAMES=60`): exit 0, `92 models, 148280 triangles, 0 failed`,
`car models: 83 vehicles in the table, 0 without a model`, `world baked: bil 358936 / wil 297793`;
`REG2_2D_SELFTEST` on `wil` — exit 0; top-down 3D on the lamps — flat; `tools/repo/upstream_report.py --check`
green (26 upstream files, 33 forks). **Files:** `Source/3D/world3d_bake.cpp`, `Source/3D/world3d.cpp`,
`Source/3D/world3d_capture.hpp`, `Source/3D/shader_common.cpp`, `Source/3D/pass3d.cpp`,
`Source/3D/frame3d.cpp`, `tools/models/blender/build_phone.py`, `assets/models/obj_0.glb`,
`docs-3d/{STATUS,README}-3D.md`. `/tmp/lv14` cleaned up.

## Turn 175 — assets in sections, SHADERS/3D VIEW options, night shadow and light range, stable 3D audio

**1. 3D assets organized in sections and copied at build (`assets/`, `port/cmake3d.cmake`,
`Source/3D/models3d.cpp`, `tools/`).** `assets/models` is now split into `cars/` (83 cars + `index.json`),
`peds/` (3 peds + `ped_index.json`), `objects/` (`obj_0.glb`) and `vegetation/` (3 trees + 2 bushes); specs go to
`assets/specs/cars/` (`cars.json`, `car_spec_NNN.json`, `car_anatomy.json`, `doors.json`, `sections_prior.json`) and
`assets/specs/peds/ped_spec.json`. `PortModels3D::ListGlb` reads `addons/models` recursively
(`recursive_directory_iterator`, relative paths sorted), `modelsheet.py` too; `build_models.py` writes to
`models/{cars,peds,vegetation}` and `specs/{cars,peds}`. `reg2_assets` copies the whole tree to `<build>/addons` (next to
the binary) and `GTA2 DATA/addons`; checked: 92 `.glb` files in both places, `[models3d] 92 models, 148280 triangles,
0 failed`, `car models: 83 vehicles in the table, 0 without a model`.

**2. Two new menu options in a separate module (`Source/3D/options3d.{hpp,cpp}`, `settings.{hpp,cpp}` hooks only).**
- **SHADERS** in GRAPHICS (default ON, registry `port_3d_shaders`): `PortLighting::SetModern` switches at runtime
  modern lighting/shadows/water in both views; `REG2_3D_LIGHTING` remains a measurement switch.
- **3D VIEW** in GAME (default ON, registry `port_view_3d`): start in TPP/3D, `SetView3D` changes the view, `V`
  toggles and saves the choice. (There is no FPP mode in the code — the option controls the existing 3D/TPP view.)

**3. Night lighting and shadow (`frame3d.cpp`, `pass3d.cpp`, `scene_shader.cpp`).** 3D shadow box range
130 → **180** cells, near cascade 24 → **32** (sharp shadow up to ~26 cells, crossfade 25.6–30.7), light collection
64 → **96** cells (32 shader lights unchanged). Fixed `lowSun`: the condition caught full night (`day=0`,
`mLights=1`) and tinted night warm; now warm only at dusk/dawn (`day` 0.05..0.5), night cool like in
top-down. Top-down still has 26 cells of shadow.

**4. 3D sound without disappearing sounds (`frame3d.cpp UpdateSound3DMode`, `port/compat/src/miles3d.cpp`,
`Source/sound_obj.cpp`).** Removed disabling `Set3DSound(0)` when returning to top-down (reinitialization
`Terminate/Reset3DSamples` cut playing voices); the 3D provider turns on once and stays on, and top-down only
zeroes the listener pose. `AIL_start_3D_sample` always plays the buffer/loop (`SetLoopState`) without relying on the source
state, `AIL_set_3D_sample_info` rejects empty samples; `sound_obj::AddSampleToRequestedQueue` synchronizes
`mnEmittingVolume` with `mnVolume` also for 2D samples in 3D mode.

**Verification:** `tools/build3d.sh` clean; smoke `wil` (without `REG2_3D_TPP`): default TPP starts, 92 models,
`3D sound: OpenAL Soft`; option `port_3d_shaders=0` → classic mode without error; `port_view_3d=0` +
`REG2_2D_SELFTEST` → top-down start, screenshot saved; `tools/repo/upstream_report.py --check` green (all hunks
marked); `/tmp/lv15` cleaned up.

## Turn 176 — clean runtime (binary + libraries + assets), larger shadow range and 64 lights in 3D

**1. Runtime next to CMake (`tools/build3d.sh`, `port/cmake3d.cmake`, `Source/3D/models3d.cpp`).**
CMake now builds in `../build-3d-linux-cmake` (cache, `CMakeFiles`, `build.ninja`, static libraries, generated
`reg2_commit.h`/`reg2_version.h`), and the runtime output lands in `../build-3d-linux`: only `reg2`, runtime libraries
copied by POST_BUILD (if present) and `assets/` (`models/` + `atlases/`). `tools/build3d.sh` cleans any
old CMake files/headers/static libraries from the runtime and the old `addons/` in the runtime when `assets/` is already there.
`reg2_assets` copies the repo `assets/` to `<runtime>/assets` and `../GTA2 DATA/addons`. The loader looks for both
`addons/models` and `assets/models` (recursively, together with sheets from `<root>/atlases`).
**Verification:** `find build-3d-linux` = `reg2` + `assets/{atlases/**, models/**}` (18 MB, 0 cmake/.h/.a files);
`build-3d-linux-cmake` 15 MB; smoke from the runtime (without `addons` in the game folder):
`addons found from .../build-3d-linux/: 92 models`, `models: 92 from .../build-3d-linux/assets`,
`sheet .../assets/atlases/{car,ped}.rgba`, exit 0.

**2. Shadow range and light limit in 3D (`Source/3D/pass3d.cpp`, `shader_common.cpp`, `Source/3D/frame3d.cpp`).**
3D sun box `180 → 280` cells (fade 218–280; the whole camera plane 220 without shadow fade), near cascade
`32 → 48` cells (crossfade 38.4–46.1), light collection `96 → 160` cells, dynamic light limit
`32 → 64`. The shader packs lights into three `vec4` arrays (`uDynPosRange`, `uDynColourCeil`, `uDynDir`), and
`SmoothLights` has a buffer of 128; top-64 selection via `std::partial_sort` on 4096 candidates (collection buffers 1024 →
4096). Lamp-to-shadow mapping has 1.25 hysteresis for the previous lamp, so the shadow doesn't jump between similar street lamps.
**Verification:** `REG2_3D_HOUR=23 REG2_3D_LAMPDBG=1`: `[lampdbg] lights share 1.00, 64 lights`,
no shader errors, night screenshot correct, exit 0. `/tmp/lv16` cleaned up.


## Turn 177 — cause of "shadows that load before your eyes" at night: one lamp map + model shadow without fade

**Cause (found in the code and in screenshots, not by further increasing the range).**
1. `PortPass3D::BeginLampShadow` drew **one** perspective map for **one** lamp chosen by
   `range/(distance+1)` with hysteresis. All other lamps shone in `Shade` without a shadow (`i == uLampIndex`
   only for one), and when the selection jumped to another lamp, its shadow appeared at once across the whole pool, and
   the old one disappeared. Increasing `SHADOWEXTENT`/the light limit couldn't fix this — a lamp shadow is not a sun shadow and still existed
   only for one light.
2. `PortModels3DDraw::Draw` in the depth pass (sun/lamps) didn't compute `FadeAt`: a model faded at the edge
   of the game's draw range (9–10.6 cells), while its shadow in the map had full strength immediately, so it appeared before
   the model. In addition, lamp passes didn't cull models by the lamp sphere, so each slot drew the whole street.

**Fix.**
- `Source/3D/pass3d.cpp/.hpp`: lamp depth atlas **2×2 (4 slots of 1024²)**; `BeginLampShadows()` selects up to
  4 lamps (range `range+16`, penalty for lamps behind the camera) and assigns them to fixed slots with 1.25 hysteresis, so a
  street lamp stays in its slot as long as it is in range. `BeginLampShadowPass(slot)` renders only the slot tile
  (viewport + scissor clear), `EndLampShadowPass()` ends it; `LampShadowCentre/Reach` refer to the current slot.
  `LookUpLight`/`UploadLight` send arrays `uLampPosA...uLampNearFarA` per slot (queries `[s]`, because the port
  has no `glUniform*fv`), and `uLampShadowTexel`/`uLampShadowMap` are shared across the atlas.
- `Source/3D/shader_common.cpp`: `ShadowLampSlot(world, slot)` maps local uv to the atlas tile
  `(tile + uv) * 0.5` and computes bias at tile resolution; `Shade` multiplies each lamp by its slot if it has
  `uLampIndexA[s] >= 0`; `LampShadowDepth(world, slot)` for preview. Preview `REG2_3D_LAMPSHADOWVIEW=1` shows
  the minimum of members of all active slots, `=2` the depth of slot 0.
- `Source/3D/models3d_draw.cpp`: the model depth pass computes the same `FadeAt` as colour; the model
  shader in `uShadowPass` discards world-space stipple fragments when `uFade < 1`, so the car/pedestrian shadow fades
  together with the model instead of popping. `sCarShadowDraw` disables this fade in the top-down car pass
  (`DrawCarShadows`), so the top-down shadow map still gets all cars. Lamp passes cull models and
  sprite cards by the lamp sphere (`LampShadowReach + radius`), so 4 slots don't multiply drawing the whole street.
- `Source/3D/frame3d.cpp`: loop over lamp slots (`BeginLampShadows` → `BeginLampShadowPass` → world+models →
  `EndLampShadowPass`).
**Verification:** `tools/build3d.sh` clean; nightly smoke `wil` (23:00): `[lampshadow] 4 slots active` with four
different street lamps in the slots, no GL errors (`[modeldbg] err 0`), `REG2_3D_LAMPSHADOWVIEW=1` shows shadows of
several lamps at once, `FULLSHOT` screenshot correct; 350-frame run down the street without shader errors; `tools/repo/upstream_report.py
--check` to be checked at the end; `/tmp/lv17` cleaned up.

## Turn 178 — B-Type roof and generators, coordinate HUD (F5), shadows independent of camera rotation, audit and optimizations

**1. B-Type: roof overlapping the window (`tools/cars/spritescan.py`, `tools/models/blender/build_car.py`).**
Cause: `_reconcile_cabin` accepted the window bands measured from the artwork only when the offset from the game table
(`front_window`/`rear_window`, side-window positions) fell into the band with a tolerance of 3% of the length. For B-Type
the artwork gives window 41..46, roof 47..113, rear 114..117, while the table gives 34/106 — both bands were rejected and replaced
with synthetic 34..37/38..101/102..106, so the roof started 9 rows too close to the bonnet and covered the painted
window. The match window tolerance is now 10% of the length (it still rejects bands from the end of the car, e.g. Taxi Xpress
76..77 vs 34), and for B-Type/Furore GT/GT-A1/Michelli Roadster the artwork bands are used. The roof in `build_threebox`
is now an arc (`0.045·sin` across three stations) with a smooth `smoothstep` on the windows instead of a rectangular plate,
and `cabin_station` no longer lets fastbacks (A-Type/Z-Type) flip the cross-section at the rear deck — the audit no longer
finds a single triangle with a flipped normal (there were 4).

**2. Model generator audit and optimization (`tools/models/build_models.py`, `tools/models/blender/build_car.py`).**
After the build `build_models.py` counts and prints triangles per family (audit cars/objects/peds/vegetation/total).
Result after the changes: 92 models, **146,392 triangles** (was 148,280), cars 124,408 (average 1499, max 2766 —
Bug; Beetle got 7 fender stations instead of 9 and `dome_section arc=5`, threebox windows 4 stations instead of 5).
`modelsheet.py` audit: 0 degenerate, 0 flipped normals, 0 >2-edge edges outside intended joints.

**3. On-screen coordinates: hidden by default, F5, moved lower (`Source/3D/debug3d.cpp`).**
The `cell/pos/yaw/see` frame is off by default and moved from `y=56` to `y=320` (bottom-right corner), so it does not
cover the weapon and ammo icons. `F5` toggles it (the only unassigned function key: F1/F2 are stations,
F3–F12 game/port; `REG2_3D_NOKEY` blocks the toggle in scripted runs); `REG2_3D_COORDS=1` starts with it
enabled. `coords_0`/`coords_1` screenshots confirm.

**4. Shadows independent of camera rotation (`Source/3D/pass3d.cpp/.hpp`, `frame3d.cpp`).**
`BeginLampShadows` scored lamps by distance from the camera eye and penalized lamps behind the camera (`facing`), so camera
rotation changed the set of 4 slots and shadows "appeared and disappeared". Now the selection centre is the character
`focus` (`BeginLampShadows(const Vec3& centre)`), independent of camera direction; a run with `REG2_3D_YAW=0/90/180` gives
identical slots. Sun/moon shadows and caster culling were already computed from `ShadowCentre` (the character), not from the
camera.

**5. Optimizations of our parts (`Source/3D/models3d_draw.cpp`, `Source/3D/frame3d.cpp`).**
- Culling of models and sprite cards in the sun shadow passes: previously the near cascade (48 cells) and top-down
  (26) sent all trees/models from the map to the GPU; now they use a sphere `ShadowExtent()*1.42 + 8` (the radius
  includes the corners of the square box), and a lamp its own sphere.
- Light deduplication in `frame3d.cpp` from O(number of submitted × collected) to a spatial hash with a cell of 0.05
  cell (27 neighbouring buckets, because points within tolerance may lie on a bucket boundary).

**Verification:** `tools/build3d.sh` clean, 92 models / 146,392 tri / 0 failed; nightly smoke `wil` with 4 lamp
slots, no GL errors; `REG2_3D_YAW` 0/90/180 → the same slots; coords 0/1 screenshots; `tools/repo/upstream_report.py
--check` green (checked at the end); `/tmp/lv18` cleaned up.

## Turn 179 — Z-Type/A-Type roof, beacons, gang logo on the roof, night lamp shadows in top-down

**1. Z-Type / A-Type: "roof too short, whole window on the bonnet" (`tools/models/blender/build_car.py`).**
Cause: `build_threebox` for `fastback` pulled back the front edge of the roof by 14% of its length (`roof_front +=
(roof_back - roof_front) * 0.14`) — in Z-Type (70) and A-Type (42) this shortened the roof by 6–7 rows, and stretched
the entire windscreen band up onto the roof (a dark arc on the roof and glass on the bonnet in the user's screenshots).
Removed: the geometry takes `roof`/`windscreen`/`rear_window` from the measured artwork 1:1. Review of the remaining cars:
the list of cars with the shortest roof / longest window (Beamer/T-Rex/Arachnid/Minx = canopy, GT-A1, Wellard, Michelli,
Miara, Meteor 47/48, Hachura, Trance-Am, Rumbler) was checked with `modelsheet.py` sheets — apart from the fastbacks none
had glass on the bonnet; their bands are measured from the artwork and remain.

**2. Beacons on special vehicles (`tools/models/blender/build_car.py`, `Source/3D/models3d_draw.cpp`).**
New materials `car_beacon_red` / `car_beacon_blue` / `car_beacon_amber` and geometry: a bar with a base, two
lenses and a chrome divider for `police`/`medicar`/`swat`; for `fire` a chrome housing and a domed
amber lens at the front of the ladder. Renderer: the lenses do not take the paint colour from the sprite (`CarSlot`),
they have their own colour and `uGlow` emission from `uGlowColour` (new uniform; the phone is still orange): red and
blue light up alternately (a `sin` phase with an offset from the car position), amber with a slower pulse; the "off"
phase darkens (`colour *= 0.14 + 0.86·glow`), so the flash is clearly visible day and night.

**3. Gang logo on the roof instead of a floating sprite (`Source/3D/models3d_draw.cpp/.hpp`,
`Source/3D/frame3d.cpp`).**
The gang icon (objects 287–293) is attached to the car (`Car::AttachGangIcon`) and in TPP was drawn as a billboard in
the middle of the car. `HideSprite` now looks for the owner car via `gCar_BC_Pool`/`mAttachments`, takes the top of the
model and draws the icon as a horizontal decal with `AddRoofSprite` just above the roof (the car's angle, size clamped
to the car's plan, the sprite's alpha from the game, no shadow). No billboard — the logo lies on the roof.

**4. Night lamp shadows in top-down + clipping at the map edge (`Source/3D/frame3d.cpp`,
`Source/3D/scene_shader.cpp`, `shader_common.cpp`, `gl_renderer.cpp`, `pass3d.cpp`, `tdsprites.cpp`).**
- Gathering frame lights (`GatherFrameLights`) was extracted from `PresentTpp` into a function and is also called from
  `TopDownLighting`; previously top-down had `sDynamicLights` empty (0 lamps in `BeginLampShadows`).
- `TopDownLighting` draws the lamp atlas (4 slots) over the sun map: world, trees (once for all slots),
  sprite cards and car models. In the lamp pass `tdsprites.cpp` projects with `ProjectLamp` (`uShadowPass > 1.5`).
  `gl_renderer.cpp` binds `LampShadowTexture()` on unit 4, and `LightSum` multiplies the lamp by
  `SceneLampShadow(world, lightPos, beam)` from `SCENE_CORE`.
- `SceneLampShadow` (in the core) matches the top-down light to the nearest slot by position (street lamp 0.7
  cell, beam 2 cells — 3D lights are smoothed) and shadows only that lamp.
- Cause of clipping: the `tan` of the lamp map cone was 3.0 (for a lamp 1.5 above the road the radius was ~4.5 cells), while the light
  pool is 5.8 — the outer ring had no map. Now `tan = 6,0` (beam 2.4), the whole pool has a shadow.
- Timer: top-down with lamps ~0.79 s / 50 frames (0.64 s without lamps), TPP unchanged (lamps were already
  drawn earlier; a wider cone does not change the batch count). In daytime `BeginLampShadows` returns 0 — zero cost.

**5. Verification.** `build_models.py --only car_`: 83 cars, 92 models, 146,532 tri, 0 failed; `modelsheet` —
Z-Type/A-Type roof in place, beacon bars visible (red/blue, amber); `build3d.sh` clean;
nightly TPP `wil` (23:00) Z-Type with TESTSKIN: long roof, short window, no shader error; police frames every 2
frames: the red/blue lens lights up alternately and turns off in the off phase; top-down `wil` with lamps:
`4 slots active`, street lamp shadow in the pool (difference with/without `NOLAMPSHADOW` average 9.9/255), no straight cut at
the map edge; `tools/repo/upstream_report.py --check` green; `/tmp/lv`, `/tmp/rev*` cleaned up.

## Turn 180 — sprite paint analysis pixel by pixel, 8 lamp shadow slots

**1. Car paint instead of washed-out reflections (`tools/cars/spritemap.py`, `Source/3D/models3d_draw.cpp`).**
`ReadCarLook` took the dominant colour of the body rectangle (`kDominant`), and sprites are dominated by bright reflections —
Taxi came out white, Z-Type light beige. The new analyser splits pixels with k-means k=5 (initialized with luminance
quantiles), picks the median of the paint cluster (narrowed by chromaticity), determines the paint mask
(`chroma_dist < 0,13`, ratio 0.42–2.05, skipping the 1-pixel outline frame) and normalizes the texture:
`paintBase * detail`, where the detail is a 5×5 high-pass over opaque pixels (clamp 0.58–1.42); the outline stays raw.
`SpriteTexture(mPlanKey, carPaint=true)` normalizes `mSource` before building rim/end, `CarPaintSample` returns the paint
base for `ReadCarLook`, and `EnsureSpriteEntry` can process an entry created earlier as a billboard
(`mNeedsUpload`). `tools/cars/spritemap.py` does the same analysis offline (class/material maps, normalized
albedo, debug PNG per sprite). `REG2_3D_CARPAINT=0` disables normalization (A/B), `REG2_3D_CARPAINTDBG=1` logs
`[carpaint]`.

**2. More shadow-casting lamps (`Source/3D/pass3d.cpp/.hpp`, `scene_shader.cpp`, `shader_common.cpp`).**
The lamp shadow atlas was enlarged from 4 slots 2×2×1024 to **8 slots 4×2×512** (2048×1024, half the memory with 2×
the number of lights). `BeginLampShadows` picks the top 8 lights from `sDynamicLights`, `BeginLampShadowPass` computes the tile
`slot%4, slot/4`, GLSL maps `uLampShadowTexel` via `tileCount=vec2(4,2)`; `Shade` multiplies each lamp by
`its own` slot (`uLampIndexA[s]`), `SceneLampShadow` in top-down matches the light by position. Night
`wil` verification (23:00): `[lampshadow] 8 slots active` with 8 different street lamps, no shader errors; 50 TPP
headless frames: 5.72 s with 8 shadows vs 2.07 s without lamps.

## Turn 181 — HOTEL readable in 3D, partial block walls, trusses no longer hide walls

**1. Cause of the mirrored "HOTEL".** The sign is a partial block `PARTIAL_BLOCK_BOTTOM` (0xE0) at level 5
in cells (153..155,162): it has a north wall at `y=5/8`, and the game in top-down view draws only the side
visible from its own camera (it culls the other one, with `mTop` textures in reversed tile order). The bake skipped
all walls of partial blocks and words with the `flat` bit, so in 3D from the north the back side of the south
wall was visible — hence the mirrored "LETOH". The previous local attempt (full-cell walls for all
`flat` blocks) added 5,144 triangles and junk textures in the corners; rolled back.

**2. Global fix: geometry and UV of partial blocks (`Source/3D/world3d_bake.cpp`,
`Source/3D/world3d.cpp`/`world3d_capture.hpp`).** Added `PartialShapeBounds` (9 shapes 0xD4–0xF4 per
`MapRenderer::DrawPartialBlock*`: 3/8, 5/8, corner, 1/4×1/4 pillar) and `PartialUvBasisFor` reproducing
`SetUVCorners` + `Set_UV` (clipping the tile to the wall part). For each wall of a partial block the bake builds
the missing side on its proper plane and with the correct UV crop, but only when `CoveredBoxFacing`
(new function: bit 1 = hit along the normal, bit 2 = opposite) finds no geometry already; if on that
same plane there is a copy with the opposite normal, the wall is offset by 0.002 cells along its own
normal (no z-fighting, correct side from every side). The `flat` flag is still not a wall for
ordinary blocks and for camera collision.

**3. Holes under balconies / trusses (`world3d_bake.cpp`, `tileIsObject`).** The "object vs solid" thresholds were
`opaque < 50%`; a truss/railing (`lid` 822: 3188/4096 opaque, 22% cut-out) was therefore counted
as a full block and `solidAt` hid the facade wall behind it (a hole around 157,159 lvl 3). The threshold was changed
to `opaque < 80%` — a cell with such a lid is decoration, not mass. The mesh after the changes: **298,988 triangles**
(+1,105 vs 297,883 = 0.37% of the world, including +840 from partial walls and +265 from walls exposed behind
trusses); no avalanche of new walls.

**4. Global verification.** Compared A/B (old bake: `NOPARTIAL`+`OLDOBJ` vs new) at 8 map points in
`wil` × 2 camera directions (16 screenshots, day 12:00): differences >12/255 only on the HOTEL sign (0.40% of pixels),
the balcony view (2.64% — the hole filled) and minor animations (<0.4% in the others); no new textures in
the corners. `156,148` screenshot in TPP: "HOTEL" readable from the north; `155,160` screenshot yaw 90°: wall behind the truss closed.
`tools/repo/upstream_report.py --check` green; `/tmp/lv2` cleaned up at the end.

## Turn 182 — night shadows hug objects, 12 slots, 1024² and no model self-shadow

**1. Causes of "detached" shadows.** `models3d_draw.cpp` offset the caster in both lamp passes
(`ProjectLamp(w + nrm*0.02)` / `ProjectLight(...)`, also sprites by `(0,0,0.02)`), and `ShadowLampSlot` had a fixed
bias `texelWorld*1.6 + 0.06` in world cells (~0.13 cell at 512²). This peeled the shadow away from the pedestrian/car by
a dozen or so centimetres. Now the caster is projected without offset, and the bias is **dependent on the receiver
plane** (formula as in `ShadowTaps` of the sun: `kx = -nR*2*tan*z/(nF*range)`, `ky = ...`, geometric normal from
`cross(dFdx(world), dFdy(world))`, base 0.024 cell + slope fallback). In `Shade` and the top-down `LightSum`
the normal is passed to `ShadowLampSlot`/`SceneLampShadow`.

**2. Model self-shadow.** After reducing the bias the car cast a striped shadow on itself (visible in test
`TESTMODEL=0`, `TESTDIST=1.7`; gone with `NOLAMPMODELCAST`). In the lamp depth pass models are now drawn
with `glCullFace(GL_FRONT)` (the map holds the far side of the solid — the same silhouette on the ground, no acne), and the whole pass
gets `glPolygonOffset(2, 2)`. This applies to TPP and top-down (`PortModels3DDraw::Draw` and `DrawCarShadows`).

**3. Resolution and number of lights.** Lamp atlas: **12 slots 4×3 of 1024²** (4096×3072) instead of 8 slots 4×2 of
512²; `kLampShadowSlots=12`, `tileCount=vec2(4,3)` in GLSL (`ShadowLampSlot`, `LampShadowDepth`), selection and
uniform upload loops in `pass3d.cpp`. At night on `wil` (23:00, `[lampshadow]`) 12 different street lamps are active (including
new slots 8–11) — now each of them casts its own shadow.

**4. Verification.** TPP night 23:00, `157 150` with `REG2_3D_TESTMODEL=0` (`TESTDIST=1.7`) and A/B with `NOLAMPSHADOW=1`:
car without stripes, underbody shadow hugs the wheels and extends away from the street lamp; pedestrian
(waypoint `157 150`) has a shadow starting at the feet; street lamp/pole gives a consistent shadow on the road. Top-down
(`REG2_3D_TOPDOWN3D=1`) same scene: post and pedestrian shadow renders in both modes. 50 TPP
headless frames: 11.1 s with 12 maps 1024² (previously 8.0 s with 8 maps 512²), no shader errors.
`tools/repo/upstream_report.py --check` green; `/tmp/lv3` cleaned up.

## Turn 183 — per-pixel car windows, glass/paint class in the renderer, side windows below the roof line

**1. Per-pixel classification in the analyser.** `tools/cars/spritescan.py` now shares `paint_base`/`paint_layers` functions
with `spritemap.py` (k-means k=5 by luminance quantiles, chromaticity + brightness) and additionally requires
that a paint pixel has at least **60% saturation** of the paint sample — dark, neutral glass (e.g. car 0's windows
and Schmidt's glass roof) stops being confused with paint. `parts.glass_mask`/`roof_mask` are built from this
per-pixel classification, not as rectangular bands `rows[:, None] & band_body` across the full car width;
`spritemap.py` draws the real window shape in `classes` (`map_000`: two separate front windows and two rear ones,
`map_037`: trapezoidal windows). Review of all 83 cars: `spritescan.py` 83/83, `spritemap.py` 83/83 without errors.

**2. Class map in the renderer (`Source/3D/models3d_draw.cpp`).** `AnalyzeCarSpritePaint` writes the same
per-pixel classification into `mClassSource` (R = glass, G = paint, A = opacity), and `UploadSpriteTextures` sends it
as `mClassId` at the sprite's original resolution with `GL_NEAREST` filtering; `SpriteTex` also gets
`mClassId`, and the model program gets unit 5 (`uClassTex`, `FindSpriteClass`). The shader on top of the plan
(`planPaint`, `|n.y| ≥ 0,55`) sets `glassFace`: `G` disables glass where the sprite has paint (roof, pillars,
middle of the bonnet), `R` enables glass on window pixels even outside the rectangular band of the geometry. Texture normalization
(still `AnalyzeCarSpritePaint`) uses the same saturation threshold, so windows are not repainted as paint.

**3. Geometry: side windows no longer reach the roof (`tools/models/blender/build_car.py`).** In `build_threebox`
`roof_rail = cabin_top − 0,26·(cabin_top − belt)`; side glass is only on nearly vertical walls
(`|n.x| > 0,5`, `|n.y| < 0,20`) between `cabin_bottom` and `window_top` (for normal cars `window_top = roof_rail`,
for `canopy` still `cabin_top`) and in the zone between the A/C pillars (with a cut-out for the B pillar); door windows
(`car_glass_door_N`) are also clipped to this zone, and not the whole `door_at` from the sill to the cabin top. The rounded
roof shoulder (`n.y ≥ 0,20`) stays paint, so black bands on the roof are no longer visible from above. The exception is
`canopy` (Schmidt/hypercars, convertibles) — there the whole cabin above the belt is glass. `build_beetle` got the same:
separate zones for the front/rear window (top part of the dome) and side windows (sides under `beetle_roof_rail`), instead of
`abs(n.x) > 0,42` over the full height.

**4. Verification.** `build_models.py --only car_`: 83 cars, 124,548 triangles in cars (unchanged — the fix is
material, not geometric), 146,532 total, audit clean; `modelsheet.py` for 000/037/070/036/008: in the top view
the roof is paint, only thin strips of side windows on the edge, and 036 (Schmidt) still has a fully glass roof;
Beetle 008 has visible front/rear and side windows. In the game (`wil`, day 13:00, TPP, `TESTCAR=37/0/36/70` with
`TESTSKIN`): no shader errors, painted roof, dark windows, 036 with a dark glass roof; test
`REG2_3D_CARPAINTDBG` with no change to the paint base; `tools/repo/upstream_report.py --check` green.

## Turn 184 — night without moon shadows, fixed street lamp shadows, smoothed camera on ramps

**1. Night: only lamp shadows (`Source/3D/pass3d.{hpp,cpp}`, `Source/3D/frame3d.cpp`).** Added
`PortPass3D::SetSunShadowsEnabled` / `SunShadowsEnabled`; `UpdateLighting` disables directional shadows when
`sSunDayWeightEased <= 0,05` (night), `BeginShadow`/`BeginShadowNear` then return `false`, and `UploadLight` passes
`uShadowTexel = 0` and `uShadowNearTexel = 0`, so the shader does not sample the moon map (the moon still shapes
the light, but casts no shadow). In TPP both sun passes are skipped, and in top-down the sun map cache is
invalidated (`sTopDownShadowValid = false`) so that on return of day the map is drawn anew. What remains is the
lamp atlas: street lamps, headlights and other dynamic lights (12 slots 4×3×1024²).
A/B verification (TPP 157,150): day `normal` vs `NOSHADOWS` = **32.54%** of pixels differ (sun shadows work),
night `NOLAMPSHADOW` vs `NOSHADOWS` = **0.00%** (moon shadows disabled).

**2. Street lamp shadows (`pass3d.cpp`, `scene_shader.cpp`, `world3d.cpp`).**
- `BeginLampShadows` computes the map cone from the lamp height above the floor: `SetLampGroundQuery(&LampGroundZ)` from
  `gMap_0x370->FindGroundZForCoord`, `h = lamp.z − floor.z` (min 0.25), `pool = sqrt(range² − h²)`,
  `tan = clamp((pool + 0,45)/h, 6, 24)` (beams 2.4). A lamp 0.5 cell above the road with tan 6 had a map covering ~3
  cells of the 5-cell pool and the shadow was cut off halfway through the pool; now the map covers the whole pool. `mFar = range·1,2`.
- `ShadowLampSlot` fades the shadow near the tile edge (`smoothstep(0,004..0,05, edge)` instead of a hard `return 1`),
  so there is no hard line cut at the end of the pool.
- In `world3d.cpp` cut-out batches (`sBatchAlpha`: posts, fences, grilles, posters) are skipped in `lampPass` —
  as flat cards in the map they cast huge wedge-shaped post shadows from lamps, whose shape depended on the view
  (in TPP a huge stripe across the whole road, in top-down a triangle across half the screen). In the sun pass they still cast
  a shadow. Verification: TPP and top-down night 23:00 — the wedge shadow of the post is gone, character/car shadows from lamps remain,
  no shader errors.

**3. Day: dynamic sun shadows.** Checked: `SunForState` computes the direction from the hour, `UpdateLighting`
eases and calls `SetSun`, and `SetShadowLightBasis` takes `EffectiveSun()` every frame (TPP) / on direction
change (top-down: `sunMoved`). `REG2_3D_SUNDBG=1` shows the azimuth rotation through the day; top-down screenshots 09:00,
12:00, 16:00 have different directions and shadow shapes. No changes — the implementation is correct.

**4. Camera on driveways/slopes (`frame3d.cpp`, `BuildCamera`).** The eye height is smoothed
(`sEyeZSmooth`: 0.42 going up, 0.16 going down; snap only on a jump > 2.5), so a kerb/driveway does not
jump the camera in a single frame; the distance after collision returns at 0.16/frame (shortening is immediate), and
ramp pitch has gentler constants (0.28 ingress, 0.12 egress instead of 0.5/0.2). The floor `feet + 0,06` still
protects against falling under textures. `tools/build3d.sh --target reg2` clean; `upstream_report.py --check`
green; `/tmp/lv5` cleaned up.

## Turn 185 — GPU crash (amdgpu ring timeout), shadows from actual engine lights, per-pixel parts analyser and car regeneration

**1. Game crash — cause and fix.** `coredumpctl list` showed two dumps from 23:33 and 23:41 (SIGABRT in
`libgallium`, main stack in `PortWorld3D::Draw`/`PresentTpp`), and `journalctl -k`:
`amdgpu ... ring gfx_0.0.0 timeout` and `The CS has cancelled because the context is lost` — the GPU hung the context
during lamp shadows, and Mesa terminated the process. In the `ShadowLampSlot` shader (called conditionally inside the light
and slot loops) `dFdx(world)`/`dFdy(world)` were computed in non-uniform control flow (undefined in GLSL, on AMD
it hung the shader), and `Shade` did a loop over 12 slots with `break`/dynamic indexing for each light.
Fix:
- `scene_shader.cpp`: a global `gFacetNormal`, set **once per fragment, in uniform control flow, at the start of
  `main()`** in `world3d.cpp`, `models3d_draw.cpp` (models and sprites) and `gl_renderer.cpp`; `ShadowLampSlot`
  reads only `gFacetNormal` (fallback to the passed normal), with no derivatives in conditionals/loops.
- `pass3d.{hpp,cpp}` + `shader_common.cpp`: new `uDynShadowSlot[64]`, filled on the CPU in `UploadLight`
  (light index → slot or −1); `Shade` no longer scans 12 slots, just does a direct read.
- `frame3d.cpp`: car lights (beams) get weight ×6 in the `GatherFrameLights` ranking, so that out of 1982 map
  lights they reach the 64 frame lights together with the street lamps.

Verification on real hardware (RX 9070 XT, Wayland, 2560×1440): 1500 TPP frames, 3000 night frames + flamethrower
(`REG2_3D_FIRETEST`), 2000 `ENTERTEST` frames, tests in `wil` without GPU timeout and without `Segmentation fault`
during gameplay; `upstream_report.py --check` green.

**2. Shadows from actual engine light sources.** Source audit: `LightGrid::CollectLightsInArea` (map
lights from `Map_0x370::UpdateLights`: street lamps, script lights, colours, `mShape` flicker) and dynamic
`PortLights::Submit` (car headlights and brake lights from `CarLights`, `ExplosionLight` explosions/fires, muzzle
flash, flamethrower and electric arc from particles, rockets, burning pedestrians, molotov from weapons). Changes in
`pass3d.cpp`:
- the shadow map entry threshold is no longer a flat `range ≥ 1,5`: **beams ≥ 0.75** (headlights 1.2), point
  lights ≥ 1.1 (brake lights 0.45 still without a shadow — their pool is smaller than a texel);
- candidate scoring takes into account **brightness** (`0,3R+0,59G+0,11B`, already with the time-of-day factor) and beam priority (×3.2),
  not just range; thanks to this an off/flickering lamp does not win a slot against a bright one, and a car headlight gets a shadow;
- `mFar = range·1,25` (min 0.6) instead of the old `range > 1,5 ? range·1,2 : 6,0` — a 1.2-cell headlight had
  a map over 6 cells and wasted 4/5 of the tile; now the headlight shadow is sharp, and a 5-cell street lamp gets ~6.25.
Moon shadow is still disabled at night (turn 184), the sun in daytime is still dynamic from `SunForState`. Verification:
`REG2_3D_LAMPDBG=1` in `159 139` and `157 150` (night, 64 frame lights; sources consistent with the map table), A/B
`NOLAMPSHADOW=1` = 96,576 pixels darker by >8/255 (lamp shadows work), no shader errors in TPP and
top-down (`REG2_3D_TOPDOWN3D=1`).

**3. Per-pixel car parts analyser (`tools/cars/carparts.py`).** The new module adds a full parts map to `SpriteParts`:
`hood`, `roof`, `trunk`, `glass`, `side_glass`, `door_left/right`, `lamp_front/rear`,
`bumper_front/rear`, `grille`, `mirror`, `detail`, `trim`, `tyre`, `rim`. The masks are contiguous pixel regions
(not rectangles), with contour profiles `[z, x_left, x_right]` for lamps, grilles, mirrors and details (vents,
ornaments/chrome on the bonnet, roof and boot). `tools/cars/cars.py --dump-spec` saves the result as `spec["parts"]`;
`tools/cars/spritemap.py` adds a `parts` panel to the audit; `tools/cars/carparts.py --atlases ... --cars ... --out ...`
writes `parts_NNN.png` and `parts.json`. `spritescan._find_wheels` was fixed: a dark strip on the car's side is no longer
counted as a tyre (on B-Type a 57 px blob ate the roof — now a size/aspect limit + a window around the axle from the
`front_wheel`/`rear_wheel` table), after deduplication 71 cars have 4 wheels, 9 have 2, 3 have 3, none have 0 (there were 12 zeros).

**4. Generator (`tools/models/blender/build_car.py`) and textures.** `add_contour_part` builds thin solids with a contour
from `profile` (lamps, grille, vents, ornaments — not rectangles); `add_lamps` takes lamps from the per-pixel mask (with
fallback to the old `lamp_px` per end), `add_simple_bumpers`/`build_threebox`/`build_beetle` take width,
height and chrome/trim from the bumper mask, `add_front_grille` and the Beetle/Tractor/Tank grilles from the grille profile,
`add_measured_details` adds measured vents and ornaments to the bonnet/roof/boot (the roof is skipped for cars with
their own extras: taxi/police/swat/fire/hotdog/icecream). Regeneration of all 83 cars:
`build_models.py --only car_` → **145,860 triangles** (avg 1757, max 3082), 92 models total 167,844.
Car textures: `CarTextureTier` thresholds shifted to 1.7/3.4 (start) and 2.4/4.8 (hysteresis 2↔4↔8), limit 2048 px,
`GL_TEXTURE_LOD_BIAS = −0,5` for upscaled — in test `REG2_3D_TESTCAR=50` a 56×64 sprite got scale **8**
(instead of 4) and is sharper; `assets/models/cars` copied by `reg2_assets` to runtime.

## Turn 186 — lamp shadow stabilization (AMD crash), return of sprite shadows and car generator rework

**1. Game crash — source and fix.** The latest dump (PID 334684) is again `SIGABRT` in `libgallium` after
`amdgpu ... ring gfx_0.0.0 timeout`; the core stopped in `PortWorld3D::Draw` with `sLampShadowPass=1`, `sLampPassSlot=6`,
and active slots 0–6 belonged to **headlight beams** (`tan 2.4`), which entered the lamp shadow atlas in turn 185.
Tests on real RX 9070 XT (Wayland, 2560×1440, night, `REG2_3D_WARP=157.5,151.5`, camera rotation, traffic)
did not reproduce the timeout in a short run, so as the risk source we removed the very construct that appeared
between the stable state and the dumps: beams no longer get their own shadow tiles. `BeginLampShadows`
(`pass3d.cpp`) skips `mBeam > 0.5` (headlights still shine and are in `Shade` via `GatherFrameLights` with ×6 boost),
and the 12-tile atlas handles only point lights (street lamps, explosions, fires, muzzle, etc.).
Verification: 6000 night TPP frames with traffic and camera rotation, `REG2_3D_LAMPSHADOWDBG=1`:
**12 active slots, 0 beams**, no `ring gfx timeout`, no segfault during gameplay.

**2. Sprite shadows restored.** In `world3d.cpp` the skipping of cut-out batches (`sBatchAlpha`) in the lamp shadow pass was removed:
tiles with decorations (street lamps, fences, signs) are drawn with alpha test enabled (`uAlphaTest`), so
the shadow has the silhouette of the sprite, not the tile rectangle. A night TPP screenshot confirms a thin, correct street lamp shadow on
the road (without the wedges of the earlier workaround).

**3. Car generator (`tools/models/blender/build_car.py`) — larger, rounder bodywork.** Patterns from low-poly tutorials
(tenitsky.com "Designing a concept car in Blender", WhatMakeArt "Low Poly Car Modeling", Seven gray Cubes
"Modeling 3D LOW POLY car in Blender"): wheels and proportions first, symmetry, loops/insets around wheel arches, separate
panels and bumpers, fender arches, underbody tucked above the wheels. Changes introduced:
- `rounded_section` is now a true **barrel profile** (rocket fillet at the sill, greatest width at
  half height, tumblehome towards the roof), with correct normals computed from neighbours and a constant number of
  points on every ring (previously different stations could have a different number of points — the loft blew up);
- a shared `car_wheel_radius()` (0.66 of the wheel size from the sprite, clamp 0.90–1.0) used by wheel arches, liners
  and wheels; **sill clearance = 0.68 of the wheel radius** instead of a fixed `0.048` (small cars no longer sink wheels into the body);
- wheels: 12 sides, rounded tyre profile (side → shoulder → tread → shoulder → side), rim with a dish, 5 spokes
  and a hub cap; `arch_liner` is a cheap, dark wheel arch liner instead of a second "tyre" inside;
- wheel arches: `add_arch_lips` now draws a **real fender flare** (dark edge + painted arch protruding from the
  flank, 8 segments) instead of a thin strip;
- underbody: `add_floor_pan` — a narrow, raised floor tub tucked into the sill, never a black plate at wheel level
  (old `box` in the trailer and tanker also removed);
- bumpers: `curved_bumper` — a round cross-section lofted along x with ends wrapped around the corner (instead of
  rectangular boxes) in threebox, beetle, onebox, cabbox, tractor, tank;
- lamps: `lamp_dome` fallback (half-dome with 8 sides) instead of boxes; contour parts from the per-pixel analyser stay;
- threebox cabin: 5 stations per window and 5 for the roof arch (smoother curves), taller bodywork ×1.08, wider range
  of flank levels (4 levels → smoother wheel arch cut-out);
- trucks/tankers/APCs: greater height ×1.05, `rounded_rail` (rounded fenders and wheel arches instead of
  boxes), rounded tank tracks (two lofts per side), raised and narrowed underbody.
- The per-pixel analyser (`carparts.py`, `spritescan.py`) and `add_contour_part` have no functional changes; specs still carry
  `parts` and contour profiles.

Regeneration of all 83 cars (`build_models.py --only car_ --jobs 8`): **233,296 triangles, avg 2810.8, max 4194**
(`car_008`), 92 models total **255,280** (up from 145,860 / 167,844 — the cost of rounded wheels, arches and cabins).
`modelsheet.py` audit: plan IoU min **0.910**, median **0.960** (no car below 0.90), the most common open
edges are still deliberately separate elements (spokes, lamp domes); `reg2` and `reg2_assets` rebuilt.

## Turn 187 — vertical scale correction for passenger cars (height ~ NPC)

After turn 186 passenger cars were getting too tall: e.g. Romero was 0.41 units, Taxi 0.50, while a ped in the street is
~0.36 (model 0.422 × look scale 0.85). `tools/models/blender/build_car.py` now has `passenger_car_height(width,
profile_height)`: passenger car height is the previous profile × width, but **clamped** around NPC height
(base 0.33, wider bodies up to 0.38, profile factor 0.85–1.02 preserves lower sports silhouettes).
It does not raise small cars (min with the previous height), does not touch width or length — plan and IoU do
not change. `passenger_car_height` is used by `build_threebox` (car, sports, compact, limo, wreck, hypercar),
`build_beetle` and `buggy`; van, bus, apc, train, truck, pickup, tow, tractor, trailer and tank stay tall
(outside the rule, as the user requested). The taxi roof sign was reduced from a 6 cm box to a 3.2 cm strip
(it alone used to raise the taxi to 0.375). Regeneration of all 83 cars: **232,026 triangles** (avg 2795.5, max 4154),
plan IoU unchanged. New heights: passenger cars median ~0.31–0.32 (sports ~0.27), van ~0.64, bus ~0.62,
truck ~0.59, tractor ~0.75. Assets copied by `reg2_assets`.

## Turn 189 — American truck (lower bonnet, window in the cab, doors from the solid), straight sides of vans/trucks and integral doors

Based on the `Box Truck` preview (car_007):
- **Cab-over → American truck.** `build_cabbox` splits the front part into a real bonnet (low, about 56%
  of the cab height, sloping down towards the front), **a slanted windscreen in the middle of the cab** (40% bonnet + 15% window +
  45% roof along the cab) and a tall cab roof. The window is the upper surface of the loft ramp (material `car_glass`),
  not a vertical box at the bumper. This applies to all `truck`, `tow`, `pickup` (Box Truck, Fire Truck,
  Garbage Truck, Pickup, Tow Truck, Wrecker) — all now have the bonnet lower than the cab.
- **Doors on the cab, not on the trailer.** The cab is extended to the end of the door opening measured from the sprite
  animation (`door_art` / `door_px`): `cab_frac_back = max(setup, (max(z1)+margines - cab_start)/length)`.
  For Box Truck this gave ~37% of the length (previously 26%), so the doors from the sprite animation lie entirely on the cab;
  the cargo starts behind the cab. Likewise for Fire/Garbage/Pickup/Tow.
- **Tractor (`build_tractor`)** got a slanted window (a ramp from the bonnet to the roof in the first 14% of the cab), a cab
  covering the measured doors (`cab_front/cab_back` extended by `door_art`) and doors cut from the loft; the
  vertical window box was removed.
- **Integral doors, not plates.** `add_doors()` no longer adds side `flank_panel` plates: side doors are
  cut from the loft's own walls (materials `car_paint_door_<n>` / `car_glass_door_<n>`) in `build_onebox`,
  `build_cabbox`, `build_tractor`, `build_tank` (and earlier in `build_threebox`/`build_beetle`). Door edges
  are inserted as loft stations (`with_stations`), so the opening and the panel are part of the solid's mesh; the doors
  open together with the frame and window (checked with `modelsheet --doors`: opening in the cab, leaf with window).
  `add_rear_doors()` remains for the rear doors of vans/trucks.
- **Straight sides of vans/trucks.** `rounded_section` has a `barrel` parameter: passenger cars have a barrel profile, but
  `van`, `bus`, `apc`, `train`, `truck`, `tow`, `pickup`, `tractor`, trailer containers and the tank hull get
  `barrel=False` — a vertical flat flank with a short sill rounding and a rounded roof edge; an end to the
  "wavy" sides. `rounded_half_at` and `flank` in these builders also compute the cross-section with `barrel=False`.
- **Tank:** doors cut from the hull loft (material `car_paint_door_<n>` in the band above the tracks), added
  plates removed.

Regeneration of 83 cars: **230,946 triangles** (avg 2782.5, max 4154), 92 models **252,930**. Commercial audit:
plan IoU 0.910–0.991 (Box Truck 0.963, Truck Cab 0.945), integral doors with window visible in `--doors`.
Assets copied by `reg2_assets`.

## Turn 190 — sirens, door windows, hemispheric ambient and soft moon shadows, turrets

- **Crash (ring gfx timeout) — hardening of lamp shadows.** Cores from the end of the previous session (PID 373636, 382848) are
  again `amdgpu ring gfx_0.0.0 timeout` in the lamp shadow pass in TPP (16–40 s of night gameplay); not reproducible
  in hidden/headless. `ShadowLampSlot` and `LampShadowDepth` in `Source/3D/scene_shader.cpp` now sample
  `textureLod(..., 0.0)` — sampling with implicit LOD inside loops and data-dependent branches (PCF 3×3 in
  the slot loop) is undefined in GLSL and can hang the AMD driver. In addition, `sigma` in
  `SceneLightContribution` has `max(..., 0.05)` (division by zero in the headlight cone).
- **Sirens only when activated.** `Car::AreEmergencyLightsOn()` goes via `AddCar(..., bool siren)` to
  `Instance::mSiren`; in `Source/3D/models3d_draw.cpp` beacons (`car_beacon_*`) without an active siren are a dark
  lens (`glow = 0`, colour ×0.42) instead of flashing always. Only cars with the siren on flash and light up
  (`bEmergencyLights` from `ActivateEmergencyLights`/`ToggleEmergencyLights`).
- **Larger door windows (and side glass in general).**
  - `loft()` now computes the band (`band`) from the wall's own height (the midpoint between `extra_levels` levels), not
    from the neighbourhood of samples in the cross-section — every sample of the curve between levels (every barrel flank, every slanted
    cabin) previously "turned off" the band, so vans/buses/trucks/tractors had no side glass at all. After the fix
    the `belt..win_top` band works in `build_onebox`/`build_cabbox`/`build_tractor`.
  - `build_threebox`: the greenhouse is lofted with `extra_levels=(belt, roof_rail)`, and side glass is the whole band
    `band == 0` between the A/C pillars (with `abs(n.x) > 0.5` protecting the roof edge) — the door window is the whole
    wall of the greenhouse instead of a ~1 cm strip (Wellard 12 → 24 triangles per side, Bug 44/side on the doors).
  - Regeneration of 83 cars: **237,586 triangles** (avg 2862.5), then with turrets (turn 190b) — see below.
- **Hemispheric ambient with "illumination".** `SceneAmbient` (shared core `scene_shader.cpp`) now has three
  zones: sky (`uAmbientLight` unchanged on the roof — `up = 1` returns exactly the level ambient, so brightness
  3D = top-down), horizon on walls and reflection from the street below (warm in the day, cool at night per
  `uNight`). New uniforms `uNight` and `uShadowSoft` in the core, `LightUniforms`, `LookUpLight`, `UploadLight`
  (`port/renderer/pass3d.*`), set by `SetNight()` from `frame3d.cpp` (`1 - sSunDayWeightEased`).
- **Soft global moon shadows.** `frame3d.cpp` no longer disables the directional map at night
  (`SetSunShadowsEnabled(true)` + `SetNight(...)`); `ShadowTaps` widens the PCF kernel by
  `uShadowSoft = 1 + 3*night`, and `uShadeLo` (0.82 at night) keeps the shadow shallow — the moon casts a diffuse shadow
  instead of a hard box, while the street lamp shadows (perspective) still do the sharp work.
- **Turrets rotated by camera/crosshair.** The game keeps the turret angle on an attached sprite (`mOffsetRot`
  of objects `tank_cannon_148`, `water_cannon_114`, `248`; `Car::HandleRoofTurretRotation` + `PortTwinStick::AimTurret`).
  - `tools/models/blender/build_car.py`: new materials `car_paint_turret` (base = pivot), `car_trim_turret`,
    `car_chrome_turret`; tank: dome + barrel, fire truck: water cannon on the ladder, Armed Land Roamer
    (`style == "jeep"`): MG on the roof ring.
  - `Source/3D/models3d_draw.cpp`: `GpuMesh::mTurret` + pivot from mesh `car_paint_turret` (shared for the whole
    assembly), `Instance::mTurretAngle`, uniforms `uTurretAngle`/`uTurretPivot` in the vertex shader — rotation around a vertical
    axis in model space (before the paint plan projection, like doors), so the turret rotates with
    the sprite texture.
  - `Source/3D/frame3d.cpp`: angle from `a->mOffsetRot` for `IsTank()/IsFireTruck()/IsGunJeep()`, and the sprite
    of the attached turret itself is hidden so a second cannon does not hang above the roof as a billboard.
    Test hook: `REG2_3D_TESTTURRET=<rad>` rotates the test car's turret (verified with a screenshot: angle 0 vs 1.1).
- Regeneration of 83 cars after turrets: **237,802 triangles** (avg 2865.1, max 4154 `car_008`), 92 models **259,786**. Assets copied `reg2_assets`, `reg2`
  built, headless TPP day/night tests (2500 frames) without GL errors.

## Turn 190b — status of plan tasks

Done in this session: `diagnose-latest-game-crash` (hardening of `textureLod`/`sigma`; keep watching),
`fix-vehicle-sirens-idle`, `enlarge-door-side-windows`, `improve-global-ambient-illumination`,
`add-soft-global-night-shadows`, `implement-turret-camera-aiming`. Remaining: `improve-vehicle-model-details`,
`optimize-vehicle-geometry`, `optimize-3d-renderer`, `finish-integral-rear-doors`.

## Turn 191 — rear doors cut from the tailgate (not plates) and straight sides of vans/trucks/trailers

- **Integral rear doors.** `tools/models/blender/build_car.py` no longer adds `add_rear_doors()` panels (removed):
  `cap_rear=False` in `loft()` leaves the rear end open, and `rear_door_cap()` builds it from the last
  station's section as two halves (left/right side of the centre line) — the rows between the lower and upper door edges are
  the leaves (`car_paint_door_<n>L` / `...R`, a separate material per leaf, so the renderer computes each from its own
  bounds and rotates about its outer edge), while the strips above and below stay `PAINT` (sill and lintel). The doors are
  now cut from the solid's own wall, not plates hung behind it — opening exposes the interior.
  Interior: `door_interior()` / a dark `box` just behind the rear wall (onebox and cabbox cargo) so that through the open doors it does not
  show straight through (the hull is closed and backfaces are culled). Five cars with rear doors: Pacifier
  (car_003), G4 Bank Van (car_004), Box Truck (car_007, doors in the cargo wall: `rear_door_ys`), Medicar (car_034),
  SWAT Van (car_052). Verification: `modelsheet --doors` (leaves swung outwards, dark centre) and preview in
  `tools/models/modelviewer.py`.
- **Straight sides of "boxy" vehicles.** The width profile from the top of a sprite of vans/trucks/trailers varies by
  1–3% along the length (e.g. Van: 0.312, 0.328, 0.297, 0.328 over several stations), which gave a wavy wall.
  `straight_side()` in `build_car.py` (for `BOXY_KINDS`: van, bus, apc, truck, tow, pickup, train, tank, trailer,
  tractor) flattens the middle 72% of the profile to a single width (max); the ends (front/rear, ~14% on each side) stay
  measured — the side is a plane, while the nose and tail still taper. Plan IoU holds (Box Truck 0.962,
  Bus 0.990, Container 0.965, Tanker 0.985, Van 0.952).
- Regeneration of 83 cars: **235,375 triangles** (avg 2835.8, max 4154 `car_008`), 92 models **257,359**. Assets
  copied `reg2_assets`; `tools/models/modelviewer.py` restarted (fresh stats directory), browser preview:
  straight sides of the van/truck/bus/tanker/container/tank.

## Turn 192 — door verification with the atlas, door windows, narrower windows, symmetrical decorations

User note: view models in `tools/models/modelviewer.py` (not through in-game tests).
- **"Doors" panel in the viewer (key D)**: `tools/models/modelviewer.py` now reads per-mesh materials `...door_<n>...`
  (with `hinge`/`swing` extras), computes the hinge like the renderer and rotates the doors in the vertex shader — doors can be viewed
  open without the game.
- **Door vs atlas verification (`REG2_3D_DUMPATLAS` → `atlas_car_open.*`, `tools/cars/doors.py`)**: 83 cars, 172 doors —
  every door in the model matches the game table and opening frames (side: right/left/rear, z range, hinge).
  G4 Bank Van (004): game table `door_px = [20,22],[-20,22],[64,-40]` (the third wrapped 64→0 = rear wall),
  frames `open_004_d2_*` change rows 6..18 at the top edge of the sprite (rear) and push the leaf out over the
  silhouette — i.e. doors in the rear wall, just like in the model (frames d0/d1: sides, rows 63..75 = cab).
- **Leaf hinge in the rear wall** (bug): the rule "mMax[0] < 0 → mMin[0]" gave a hinge on the centre line for
  the left leaf (its bounds reach x = 0), so both leaves rotated like one flap about the centre. Now
  the hinge is the end farther from the axis (`fabs(min) > fabs(max) ? min : max`) — in the renderer (`models3d_draw.cpp`),
  viewer and `modelsheet.py`. The two leaves open separately, each on its own outer edge.
- **Door windows (all builders)**: the glass band within the door is always `car_glass_door_<n>` (the window moves
  with the door), and the body window only outside the door. Previously `is_window(z)` (VAN/BUS/TIR) and `side_window_ok(z)`
  (threebox) decided independently of the measured doors — the window landed next to the door on the body, and doors were sometimes
  without glass. Fixed in `build_onebox`, `build_cabbox`, `build_tractor`, `build_threebox`, `build_beetle`.
- **Smaller and narrower front windows**: threebox — glass only in the middle of the width (`abs(n.x) < 0.52`; the rounded
  shoulders are the A pillars and the roof strip) and up to 80% of the ramp length (the top 20% is painted — the window no longer reaches the roof),
  likewise the rear window; beetle — `abs(n.x) < 0.52` and 80% of the ramp; onebox/cabbox/tractor — `abs(n.x)` threshold 0.55/0.50→0.45.
- **Symmetrical decorations**: `add_contour_part_sym` (ornaments, vent valve, lamps from the analyser): centred once,
  unilateral + mirror reflection, skewed across the centre → symmetrized profile; the exhaust became dual
  (`add_exhaust` draws both sides).
- Regeneration of 83 cars: **249,151 triangles** (avg 3001.8, max 4340 `car_063`), 92 models **271,135**; plan IoU
  0.926–0.990. `reg2` rebuilt, `reg2_assets` copied, viewer restarted.

## Turn 193 — shadow pass without the light shader (GPU crash), map lights in top-down, V animation

- **Game crash (`amdgpu ring gfx_0.0.0 timeout` → abort in Mesa).** Cores from `coredumpctl` (08:53, 09:08, 09:30)
  have the main thread in `PortWorld3D::Draw` ← `PortFrame3D::PresentTpp` ← `Hud::DrawGui`, with state `sShadowPass=1`,
  `sDynamicCount=64` — i.e. the GPU hung in the sun/moon shadow pass, where the world drew the *full* shader
  (64 dynamic lights, water, reflection, PCF) with an early `return` in the fragment stage. `world3d.cpp` now has
  a separate **depth-only program** (`kDepthVS`/`kDepthFS`, `sDepthProgram`, `uDepthShadowPass`, `uDepthAlphaTest`):
  the VS only projects (`ProjectLight`/`ProjectLamp`), the FS only does alpha testing of cut-outs (fence, scaffolding) and
  writes colour. `Draw()` selects it at the start when `ShadowPass()`/`LampShadowPass()`, with its own batch loop
  (spherical culling around `ShadowCentre`/`LampShadowCentre`); fallback to the old shader. Smoke test day/night 400
  frames, shadows unchanged (hours 12 and 20). 1500 frames in TPP with V toggling — no crash in the log; the user
  is to confirm in the game.
- **Map lights in top-down (they were "completely off").** Source: the 3D model shader in the 3D pass binds its
  texture on **unit 5**, which is `kLightCellUnit` — the top-down light grid unit (`uLightCell`). After
  the first 3D pass `texelFetch` in `LightSum` read someone else's texture → zero lights, image only ambient
  (24/255). `GLRenderer::Flush` in the `!mStateValid` block (when the top-down scene rebuilds its state after another pass)
  binds `mLightCellTex`/`mLightIndexTex` back on units 5/6. Verification: night 20:00 screenshot from the user's
  registry (`gl_pixel_lighting=1`) — coloured circles of map lights (red/green/blue) on the street,
  with lamp shadows; previously uniform darkness 72.7/255. Temporary diagnostics removed (screenshots
  `uShapeView=6/7/8`, prints in `gl_renderer.cpp` and `REG2_3D_TDLIGHTDBG` in `gbh_api.cpp`).
- **V transition animation (top-down ↔ TPP)**: `frame3d.cpp` — `BuildCameraBasis()` extracted from `BuildCamera`,
  `SwoopCamera()` (the camera starts from a "top-down" position: 13 cells above the character, looking down, north up —
  the same orientation as 2D) and in 0.55 s dives down to the TPP camera (yaw 0 → sYaw, pitch −90° → TPP camera,
  `e` = smoothstep, slight FOV widening in the middle). `sSwoop` 0..1, `sSwoopDir` ±1; return: the 3D camera flies
  back up and only at the end switches the view to top-down (`SetView3DEnabled(false)`).
  `REG2_3D_NOSWOOP=1` disables the animation, `REG2_3D_VKEYAT=<frame>[,...]` presses V in frames (keyboardless
  tests). Test: frames 59 (2D night), 100/150/200 (dive), 240 (TPP) screenshots and `CAMDBG` log
  (eye from 15,37 → 3,1).
- **When toggling, the camera looks the way the player sprite faces** (`sSnapYaw`): `PollToggle` sets a
  flag, `PresentTpp` takes `sYaw = ToF(pSprite->mRotation.rValue) * kAng16ToRadians` (the same angle with which the model is drawn
  and with which the camera follows the car), `sOrbit = 0`, log `view: camera yaw ...`. Previously `sYaw` stayed
  from the first entry into TPP, so the camera looked in a different direction than the character.
- **By the way: walls on ramp/stair blocks block the camera.** The ramp height test (`GradientHeight`) ended
  with `continue` before the wall tests, so a pulled-back camera passed through the stair wall and looked at the tiles
  from inside (test with `VKEYAT`: after `sSnapYaw` the camera at 0.63 hit the stairs). Now the gradient block checks
  height *and* its walls (`mLeft/mRight/mTop/mBottom`); in the test the camera shortens to 0.42 and the character's back
  is visible. Without the snap (default TPP start) the distance is still 0.63.

## Turn 194 — cause of GPU hangs (unit 5), Schmidt's roof

- **Hang in the car when toggling the view — cause found.** `LightSum` in the top-down tile shader reads the light grid
  `uLightCell`/`uLightIndex` (`texelFetch` + loop `for (k = range.x; k < range.x +
  range.y; k++)`). Units 5/6 belong to this grid, and the 3D model shader bound the sprite class texture
  (`uClassTex`) on **unit 5** — in TPP the tiles are drawn *under* the 3D image, and `GLRenderer::Flush` bound the grid
  only when `PortFrame3D::TopDownLit()` (which is `false` in TPP, because `TopDownLighting` returns early),
  so `uLightCell` read the car's sprite class → `range.y` from random bytes → a loop of billions of iterations →
  `amdgpu ring gfx_0.0.0 timeout` (core 80495: `sSwoop=0.28`, `sSwoopDir=-1`, main thread in `dri_flush`).
  Fixes: (1) `models3d_draw.cpp` — `uClassTex` on unit **10** (`glActiveTexture(GL_TEXTURE0 + 10)`);
  (2) `gl_renderer.cpp` — `Flush` binds `mLightCellTex`/`mLightIndexTex` on every rebuild of the scene state, also in
  TPP (outside the `TopDownLit` block); (3) a guard in `LightSum`: `if (range.y > uint(MAX_LIGHTS) || range.x + range.y >
  uint(LIGHT_INDEX_HEIGHT) * uint(LIGHT_INDEX_WIDTH)) return vec3(0.0);` — new define
  `LIGHT_INDEX_HEIGHT` (`LightIndexRows()`), so a foreign texel cannot loop the GPU.
- **Schmidt (car_036) — roof like "quarter sphere → half cylinder → half cone".** `tools/models/blender/build_car.py`,
  `teardrop` block (hypercar): the windscreen is a quarter sphere (`sin(t·π/2)` vertically and the same "plan" width
  `0.40 + 0.60·k`), the middle is a half cylinder (constant height and width), and from `roof_back` to `tail_z` a half cone
  (linear height drop `cabin_top → deck_end` and plan narrowing to 38%). New `arch_section()`
  (half-ellipse from the belt line to the crown + a flat floor) instead of `rounded_section`, built with `loft_dome(...,
  section_of=...)`; the cone above the boot is `PAINT` (glass ends at `rear_window_base`). Regen car_036:
  3644 tri, plan IoU 0.926 (unchanged). Checked in `tools/models/modelsheet.py` and in the viewer (http://127.0.0.1:8765/).
  `reg2_assets` copied.
## Turn 195 — Schmidt according to the sprite (dome/cupola → cylinder → cone), door handles only on doors, smoother V

- **Schmidt (car_036) — proportions from the sprite article.** Measured from the sprite's luminance (`tools/cars/spritescan.py` +
  brightness map): the greenhouse body opens at row 25 (windscreen), reaches full width from ~34, holds it to
  ~58 and descends to a point at ~92; at its widest it is 24 px out of 40 px of body, i.e. **0.60** of the half-width
  of the body (an ordinary car's cabin takes 0.86). In `build_car.py` the `teardrop` block now builds:
  a quarter sphere (height `sin(t·π/2)`, plan 0.82→1.0 — the sprite has a wide glass band right away, so the front is
  rounded only at the corners), a half cylinder (constant height and width, `arch_section` cross-section), a half cone
  from row 58 to 92 (linear drop in height and narrowing of the plan to 0.18; `PAINT` behind the rear window).
  Previously the front grew over 4 rows (a wall), and the cone ran all the way to the tip of the tail (row 109) like a tent.
  3532 tri, plan IoU 0.927.
- **Door handles only where there are doors.** `door_spans()`: for lifting doors (`lift` from `doors.py` +
  `DOOR_SWINGS == "up"` — Schmidt only) the art from the opening frames shows the *panel above the bonnet*, not the door frame
  (rows 6..23 = bonnet!), so the range comes from the game table (`door_px`, entry points + spacing) instead of
  from those rows. Schmidt's doors are now -0.223..0.004 and 0.012..0.238 (centre of the car, symmetrically), and the handles
  sit on their rear edges instead of on the rear fender.
- **Smoother V transition + lower top-down camera** (finished in turn 196): `SwoopCamera` in `frame3d.cpp`:
  blend in polar coordinates (yaw, pitch, distance) instead of linearly between two eyes, double smoothstep over
  time (0.60 s), smaller FOV pulse (0.10); the top-down pose fixed in turn 196 to a vertical camera at 4.8 cells
  (see below). `reg2_assets` copied.

## Turn 196 — V transition: rotation to north right away, top-down pose matched to the 2D image

- **Top-down pose = exactly what the game draws.** Measured by image matching: 2D screenshot (the same
  stop) vs 3D screenshot vertically from above (`REG2_3D_TOPDOWN3D` + `REG2_3D_TOPDOWNDIST`) for distances 4, 6, 8, 10 and
  scales 0.35–2.6 — all four point to the same distance **4.8 cells** with vertical viewing (correlation
  0.85–0.90; offset 0.0 = camera above the character). `kTopDownPitch = -π/2`, `kTopDownDistance = 4.8`.
  Rationale for vertical: the game projection divides by `(8 − z) + camZ` — that is parallax of the height of the camera looking
  straight down, not pitch; 7.5 and 13 cells were too high (13 "flew away", 7.5 was still 1.5× too far, hence
  the jump when returning to the 2D image). Verified: the 2D frame and the first 3D frame after `V` have the same framing
  (SAVES sign in the same place and size).
- **Rotation to north right at the start of the transition.** Yaw blends in the first 45 % of the time (a separate curve from
  pitch/distance, computed from the right side for both directions: `sSwoopDir`), then only the fly-in/fly-out remains —
  the camera has north at the top long before the cut to the 2D image. Verified frame by frame: entry 41/45/52/60 (2D frame →
  rotation → dive), return 66/78/92/120 (rotation in the first frames, then just the ascent).

## Turn 197 — V rotation without a jerk, Schmidt's conical tail, model self-shadow at night

- **V transition: yaw returns together with the rest of the motion.** `SwoopCamera` now blends the rotation with angle `e` (double
  smoothstep) over the **entire** 0.60 s, along the shorter side (yaw wrapped to −π..π) — the earlier early rotation in
  the first 45 % produced a 180° jerk when the character was facing the other way. The camera rotates and rises
  (or dives) in one continuous motion, and at the end lands exactly on north (the 2D image orientation).
  Verified frame by frame for entry (40→150→300→450→560) and exit (62→85→105→125→160).
- **Model self-shadow at night — fixed.** The sun/moon shadow passes (far and near) drew models without
  changing culling: their **near** surface ended up in the depth map, so the bodywork and characters cast shadows on
  themselves (thin stripes by day, at night — with `uShadowSoft = 4` and wide PCF — blotches). Now, as in the lamp passes,
  `glCullFace(GL_FRONT)` before `PortModels3DDraw::Draw` (and in the sun shadow pass in top-down before
  `DrawCarShadows`): the map holds the far side of each model. Verified: building/car shadows in top-down and TPP
  still in place (night screenshot, mirror/sun passes unchanged).
- **Schmidt (car_036): conical tail all the way to the end.** `tail_sink(z)` in `build_car.py`: from the end of the cylinder (row 58)
  to the end of the car the whole body narrows in plan (quartic, so the rear wheels stay at almost full width
  while the tail itself tapers) and drops (power transition to tail height); the greenhouse builds a half cone all the way to
  `tail_z` (previously it ended at row 92, leaving a flat "deck" to row 109). Side details
  (wheel arch strips, rocker, markers, handles) take the flank from `tub_half`/`tub_h`; the diffuser flap, ribs, exhausts and
  fins scale with `tail_w`; wheels via `add_wheels(half_fn=tub_half)`. Audit nits fixed: a
  4 mm sliver at the tip of the cone (the cone underside follows `tub_h`), 4 inverted triangles (fins + wheel arch higher than the rear —
  `tub_flank` with height clamp). Result: 3516 tri, `inv 0`, plan IoU 0.935 (was 0.927).
  `reg2_assets` copied.

## Turn 198 — Stinger (cockpit bubble), arched windscreens, door handles only on doors

- **Stinger (car_046) is not Schmidt — its own `bubble` shape** (`tools/cars/vehicle_types.py: BODY_SHAPES[46]`,
  `build_car.py` `bubble` block in the greenhouse build). The cockpit is a bubble: a dome above the windscreen (row 45→55),
  a half cylinder over the seats (55→~80) and a half cone descending to a ridge on the boot (~80→88). Plan from sprite
  brightness: the cockpit is 30 px out of 60 px of body (0.50 of the half-width), holds that from row 63 to 82 and narrows
  to ~12 px by row 88. **The body and boot stay full width** (no `tail_sink` like in Schmidt:
  there the cone eats the whole tail, here only the cockpit). Greenhouse built with `loft_dome` + `arch_section`,
  `extra_levels=(belt, roof_rail)` (thanks to this `cabin_material` sees the side glass band as in an ordinary body),
  the windscreen "shoulder" threshold `screen_shoulder = 0.86` (the bubble is all glass from the belt upward, the sprite draws the windscreen
  as wide as the roof — in the saloon it stays 0.52). Result: 3524 tri, `inv 0`, plan IoU 0.961.
- **Arched windscreens (`windscreen_bow`).** `tools/cars/spritescan.py: SpriteParts.windscreen_bow()` measures how far
  the front of the glass band recedes at the outermost columns relative to the centre (and at what half-width it was measured),
  `tools/cars/cars.py` writes it into `glass.windscreen_bow` (`{px, half_px}` in sprite pixels). Measured for 57 cars,
  20 have a distinct arch: Meteor 47 — 5.5 px, Meteor 48 — 5.0, Hachura 49 — 4.75, Michelli 53 — 3.75, Trance-Am 62 —
  3.5, Miara 37 — 2.62, Stinger 46 — 2.38, Z-Type 70 — 2.25, B-Type 50 — 1.75, Benson 35 — 1.62, Beamer 5 — 1.53.
  `loft()` and `loft_dome()` got `warp_z(x, z)`: `build_car.py` computes `windscreen_warp` from it — the arch is
  **quartic** (`(x/half)^4`), because that is how the sprite looks (flat centre, outer columns rise only at
  0.7–0.9 of the half-width), clipped to the measured half-width of the glass (further extension of the parabola
  ate the whole windscreen, because the greenhouse is wider than the glass) and max 0.5 of the glass band length; it fades to 0 at the roof
  edge. Condition: only measured windscreens (`windscreen_measured`), otherwise the arch would come from the band in the table.
  Effect: the front of the glass is an arch in plan (Meteor 47: rectangle → arch), and plan IoU unchanged (mean 0.9378).
- **Door handles only on doors — a 2-door car has 2 handles.** `cars.py` adds `seats` (`passengers` + driver),
  and `add_door_handles` with `seats <= 3` puts **one latch per side** (the first span), because the game table splits
  one door of a two-seater car into two entries. The only such case is Schmidt (`doors 4`, `seats 2`) — it had
  4 handles (z = −0.092 and +0.142 on each side), now it has 2 (z = −0.056). Stinger and the rest unchanged.
- **Audit:** 83 cars, 0 inverted triangles except one pre-existing in `car_063` (Truck Cab, already on the list earlier);
  mean plan IoU 0.9378; `reg2_assets` copied. Checked in the viewer (Stinger: bubble over the cockpit) and with model sheets
  (Meteor 47/48, Hachura 49, Schmidt).

## Turn 199 — no jerk at V (camera basis), lamp shadows vertical, wider Stinger cockpit

- **Jerk when changing perspective — cause in the camera basis (`BuildCameraBasis`).** The "camera looks
  straight down" branch (when the cross product vanishes) set `right = (cos yaw, −sin yaw, 0)`, while the general branch
  `worldUp × fwd` in the **limit at vertical** gives `(−cos yaw, sin yaw, 0)` — the opposite sign, i.e. the image rotated by
  180° at the moment the camera leaves vertical. With `V` from top-down: the first 3D frame (pitch ≈ −π/2) took the
  general branch and the whole image became upside down (2D frame screenshot vs first 3D: difference 19.2; after the fix 11.2 —
  only lighting differences remained). Fix: the vertical branch = limit `(−cos yaw, sin yaw, 0)` and `up = (sin yaw,
  cos yaw, 0)`; "north at the top" in this convention is **yaw = π** (`kTopDownYaw`) — that is what `SwoopCamera` sets at
  the start and `topDown3D` (both audits; previously the tilted audit `−1.42` drew the map rotated by 180°). Swoop
  now blends `yaw` from `kTopDownYaw` to `sYaw` along the shorter side (`delta = wrap(yaw − kTopDownYaw)`, `y = kTopDownYaw
  + delta·e`). Verified frame by frame (`REG2_3D_SWOOPDBG=1`, new camera preview every frame): 2D→3D cut 11.2 (lighting
  only), 3D→2D cut about 2.8, rotation per frame 0–3°/frame without jumps, both directions.
- **Street lamp shadows computed vertically.** The game casts street lamp light as a **flat pool under the lamp** (`LightSum` has
  no direction — the light is a point with a range, tiles in the circle are lit, outside it are not), while the lamp shadow map was
  projected **perspectively from the lamp head** (`fwd = (0,0,−1)` from a height of 3.5). As a result a wall 3 cells
  away, a cable over the street or a car next to the post cast a shadow half a street long (diff on/off: a shadow band across the entire
  width of the street) and the light stopped looking like a pool under the lamp. Now for point lamps (not car
  lights) the shadow camera stands **120 cells above the light** and looks straight down: `tan = extent / 120` (the tile covers
  only the pool `extent = pool + 0.9`, so the resolution jumped from ~24 to ~85 texels/cell), `near/far = 120 − 48 /
  120 + 4`, and the cull (`LampShadowReach`) takes `extent + 1.5` instead of `far + 1` (otherwise the pass would draw 100 cells
  of models). Light unchanged (same positions from the game grid, `SceneLampShadow` still matches the slot by
  `uLampPosA`); `uLampShadowPosA` was added = shadow camera position. Effect: car/cable shadow right under the object, pool
  even under the lamp (diff on/off), no shadow band across the street; car lights (beam) unchanged.
- **Stinger: wider cockpit.** `panels.roof` from `tools/cars/carparts.py` for car_046 is **0.664 of the body width**
  (`width_max 0.667`), glass 0.588 — the earlier `kFull = 0.50` took the bright highlight in the middle of the roof (30 px out of 60 px) for
  the whole cockpit width. Now `kFull = 0.66`, the dome opens 0.70→1.0, the cylinder to `lerp(roof_front, roof_back,
  0.94)`, the cone narrows to `1 − 0.73·t` (0.18 of the body width — the ridge from the article). Body and boot still
  full width. 3524 tri, `inv 0`, plan IoU 0.961.

## Turn 200 — wall "across the pavement" (diagnosis), test socket `REG2_3D_API`

- **Wall at (83..85, 243): not map data, it is the bake's `gapFace`.** The bridge blocks (82,240..245) on level 2 have
  only `mLid` (the deck) and **no wall words** — the game does not draw their sides. `gapFace` (a patch for a "hole in the facade":
  a lidded block with an empty side word, borrowing a tile from a neighbour in the same plane) borrowed
  `0dcd` from (82,243) and placed the deck side along the whole length — it looked like a wall across the passage under the bridge.
  Measured: `REG2_3D_WALLDBG` (`after-before 0` for blocks (82,241..244)), `REG2_3D_TILEDUMP` (`reason 6` at
  (82,241..244)), `REG2_3D_GROUNDDBG` (ground under the ramp 3.25/3.75 — the ramp on level 3 starts at z=3.0),
  `REG2_3D_WALLCHECK` (`gap` at (82,241..244) + `uncovered` `0dcd` at (82,243)).
- **Rule narrowed and reverted.** An attempt at "side only when there is a wall on both sides of the plane" (919 → 29 patches)
  opened holes in the sides of the blocks (user: "the sides already have holes"), and other variants (e.g. "do not
  build walls under a ramp" — 4085 walls) tore facades in 3000 places. Ultimately `gapFace` returns to its state before the turn
  (919 patches): in top-down this wall **is there** (confirmed by the user), so in 3D it must be too.
- **`REG2_3D_API=<port>`** — a TCP command socket in the game (127.0.0.1) + client `tools/audit/gameapi.py`. One line =
  command, one line = response: `tp`, `view`, `cam`, `yaw/pitch/dist`, `camfree`, `topdown`, `hour`, `key`,
  `pick <u> <v>`, `shot <plik>`, `state`, `quit`. Description: `docs-3d/TEST-API.md`. Thanks to this a test is one launch
  of the game and any number of places: teleport, camera, screenshot and a **numeric readout of "what is under the pixel"** (`pick`).
- **`REG2_3D_GROUNDDBG=x0,y0,x1,y1`** — highest block, `FindGroundZForCoord` and the slope table entry per cell.

## Turn 201 — Big Bug (model 38) as a Beetle, not a van

- **Big Bug was built as a `buggy` (one-box)** — `tools/cars/vehicle_types.py` sent model 38 to
  `build_onebox` (van/bus/APC: flat sides, glass band, `top_scale 0.90`), so it looked like a van, although its
  sprite (33) is a Beetle with wide fenders: 0.60 × 0.89 cells, roof 42–90 out of 114 rows like in the Bug (41–84
  out of 104). Now `beetle` (`tools/cars/vehicle_types.py`: 38 → `("Big Bug", "beetle", "buggy")`), profile from the
  `beetle` table, spec and model rebuilt.
- **Big Bug's fenders are in the sprite's plan, not in separate wheel arches.** The sprite is a "peanut": over both axles
  0.297 of the half-width, in the cabin 0.219 (Bug: 0.234 vs 0.219, only 7 %). `build_beetle` put the wheel arch
  (`fender`) on the sprite's silhouette while lofting the body from the plan — with a flare of 36 % the wheel arch sat in the body
  (crushed wedges in the front view and floating plates in the top view). Now: when the axle flare relative to the cabin
  exceeds 15 % (`fenders_in_plan` in `build_beetle`), the body follows the sprite's plan and separate wheel arches are
  skipped; the headlights are then computed from the silhouette on their own lamp row, not from the axle width.
  Bug (7 % flare) unchanged — wheel arches as they were.
- **Result:** car_038 3026 tri, 0.60 × 0.35 × 0.92, plan IoU 0.944 (was 0.945 as "buggy"), no open
  edges apart from doors/windows (292, Bug 300). Checked in the viewer (Big Bug vs Bug from the same camera) and
  with the `tools/models/modelsheet.py` sheet (views from 12 sides + version with the painted sprite). Assets copied
  (`reg2_assets`), tables in `docs-3d/CARS-3D.md` regenerated (`tools/cars/car_anatomy.py`).

## Turn 202 — wall rule (top-down as the single source of truth), lights in the shader, sun and moon

- **Walls only where the game has collision.** New rule (user: "top-down is the only source of truth, we add textures
  only where the game has collision"): the 3D bake builds a wall in a place that the game drew in 2D (captured
  triangles) or that has collision — and collision (`Map_0x370::IsTileBlockedForSprite`) lives on **both sides of the boundary**
  (the cell's own word and the neighbour's opposite word). `gapFace` in `world3d_bake.cpp` now computes collision from the
  neighbour's *opposite* word (not "from the neighbour along the wall") and takes the tile from it — 1164 cases instead of
  919 "borrows", and the bridge (82,241..242) and other blocks with only `mLid` no longer get a wall across the road.
  Game wall boundary registry (`WallBoundaryCovered` in `world3d.cpp`, a bit per boundary per level, filled in
  `CaptureTriangle` for non-bake triangles): `FinalizeWallGaps()` after the level loop removes patches whose boundary the
  neighbour drew itself (1018 triangles) — without that there were two coplanar walls (z-fighting).
  WALLCHECK after the change: 687 uncovered walls (was 705), zero new holes.
- **Big Bug (38) as a Beetle** — see turn 201 above; additionally here: bonnet decorations (`ornament`/`vent` from
  `parts.details`) now sit on the dome surface, not on the `belt` line: `add_contour_part(..., surface=)` + a new
  global `dome_surface` (top_at from `build_beetle`), so every profile row touches the bonnet (¼ of the height sunk in).
  Applies to both beetles (Bug and Big Bug).
- **Shaders — more lights and shadows at once.** `kMaxDynLights` / `kMaxDynamicLights` / `kFrameLights`: 64 → **96**
  (the 3D shader gets the 96 strongest lights from a 160-cell radius). Lamp shadow atlas: **16 slots in 4×4**
  (`kLampShadowSlots = 16`, `kLampShadowTilesY = 4`, `tileCount = vec2(4,4)` in `scene_shader.cpp`) — up to 16 lamps/heads
  cast a shadow at once. The sun (directional) and the near cascade remain.
- **Sun and moon really depend on elevation and time of day.** `Sun.mStrength` (0..1) computed in `SunForState`:
  day `0.60 + 0.40·elevNorm` (elevNorm: 0 at sunrise/sunset, 1 at noon), night: moon `0.45..0.60` by
  its elevation (rises until midnight), mixed by the day weight; `SceneSunTerm` scales the shape contrast by
  `uSunStrength` — low position = weaker directional glare and shallower shadow (same `uShadeLo`), while the flat
  lit field stays 1.0 (2D/3D brightness consistency). Minimum sun-to-shadow elevation `REG2_3D_SUNZ`: 0.78 →
  0.62 (longer shadow in the morning and afternoon, at noon 0.8·height). `REG2_3D_SUNDBG=1` prints `strength`.

## Turn 203 — glass only on doors, smooth beetle body, tractor cabs

- **Bug and Big Bug — glass now only on the doors.** `build_beetle` painted glass along the whole cabin band
  (`abs(n.x) > 0.42` in the range `z_wf..z_rb`), so the car's sides had glass along the entire length. That condition
  is removed — the side in the door band is `PAINT`, and glass is provided solely by `door_at` (door panel from `door_art`).
- **Big Bug "too wavy" — one dome.** `build_beetle` computed the body width per station row
  (`half_width_at`), and Big Bug's plan has a 36 % flare over the axles — body and wheel arches fought over the silhouette. Now:
  `cabin_half` = widest cabin row, `body_cap = cabin_half · 1.08`, `half_at(z) = min(half_width_at(z), body_cap)`
  — the cockpit is one smooth egg, and the wheel arches (always built) sit inside it. Lamps again from the envelope of their own
  row (`half_width_at(z_front_wheel)`).
- **"Protruding rear glass" on the Bug.** New `dome_half_at_height(z, y)` in `build_beetle` (global `dome_surface` +
  this function): the dome width at height `y` (egg: shoulder 0.42, crown `top_scale·hw`, `pow(…, 1/0.9)`).
  `add_contour_part(..., half_at_y=)` clips `x0/x1` of each row to the dome at its own height, and
  `add_measured_details` supplies `panel_surface`/`panel_half` for `beetle` (except `panel = "roof"`) — the rear window and
  decorations now lie on the dome instead of floating in the air.
- **Tractors (63/64) — cab from the measured glass.** `build_tractor`: `hood_end_z = z_nose + length · ws_rows[0]/art_rows`,
  `cab_front = hood_end_z`, `cab_back = z_nose + length · rw_rows[1]/art_rows` — the cab ends where the sprite
  has the rear window, not at a fixed fraction. Result: car_063 4302 tri 0.647 × 0.733 × 1.013 plan IoU 0.909,
  car_064 4282 tri 0.695 × 0.767 × 1.021 IoU 0.914 (cab ~57 % of the length, then the frame).
- **Model results.** car_008 (Bug) 4322 tri 0.478 × 0.336 × 0.839 IoU 0.959, car_038 (Big Bug) 4090 tri
  0.604 × 0.353 × 0.917 IoU 0.918. Assets copied (`reg2_assets`), `tools/models/modelsheet.py` sheets + `--plan`
  (model silhouette on the sprite) reviewed.

## Turn 204 — 128 lights, specular from lamps, ped face

- **More lights in the shader.** `kMaxDynLights` (GLSL) / `kMaxDynamicLights` (pass3d.cpp) / `kFrameLights`
  (frame3d.cpp): 96 → **128**; collection radius `kLightReach` 160 → **220** cells. The lamp shadow atlas stays
  4×4 = 16 slots of 1024². Checked in the game (headless harness, day/night cycle): no shader compile error,
  12 and 22 o'clock screenshots differ in brightness, no blown highlights (`clip` 0.04 %).
- **Glint from lamps.** In `Shade` (`shader_common.cpp`) the light loop additionally computes `lampSpec`: `hv =
  normalize(toLamp·invLen + viewDir)`, `lamp · pow(max(dot(n, hv), 0), shininess)`; after the loop
  `colour += specular · lampSpec · (shininess + 8) / 25 · 0.5`. A material without `specular` (tiles, concrete) gets no
  glint; wet asphalt and chrome catch the reflection of a street lamp/headlight.
- **Gray ped face.** `SamplePedColours` (`frame3d.cpp`): when the sprite palette has no skin colour at all
  (`IsSkinColour` returned nothing), a constant flesh tone **0.65 / 0.44 / 0.31** is set instead of the gray
  fallback 0.72. Verified in the log: `skin 0.65 0.44 0.31` for sprites without skin.

## Turn 205 — crash in the pause menu on the CONTROLS page (item array overflow)

- **Symptom:** the game crashed when entering ESC → CONTROLS (SIGSEGV in `port_wcscmp` from
  `PortSettings::TranslatePlural` ← `PortMenu::Draw` ← `PortPauseMenu::Draw`). The core dump (14:19, 14:22) showed
  `item.mTitle` = `0x432a0000431e0000` (two floats: 158.0, 170.0).
- **Cause:** `kMaxItems = 21` in `menu.cpp`, while the CONTROLS page builds **22** items: 14 shown binds
  (`kNumShownControls`) + 6 settings (`kControls`, `kAimCamera`, `kFollowCamera`, `kStrafeAnimation`, `kCrosshair`,
  `kVibration`) + `DEFAULT KEYS` + `BACK`. The 22nd write went into `Layout::mY[]`, and the layout loop overwrote
  `Layout::mCount` with float bits → `Draw` iterated over a million items and read garbage as a title pointer.
  The limit was set before 4 settings 3D (`kFollowCamera` etc.) arrived.
- **Fix:** `kMaxItems = 24` + `static_assert(kNumShownControls + 8 <= kMaxItems)` (checks the CONTROLS page at
  compile time) + `Add(pItems, n, item)` limited to `kMaxItems` — all 32 item additions go
  through it, so no page can silently go past the array.
- **Checked in the game (harness + API):** ESC → CONTROLS draws 22 lines (screenshot), GAME/GRAPHICS/DISPLAY/SOUND/CONTROLS
  open and return on ESC, the menu closes, the game lives.

## Turn 206 — hole behind the awning (a decoration block is not solid mass), night shadows and sprite shadows

- **Hole in the wall behind the awning (124,120) lvl 2.** In TPP a black (sky) rectangle was visible in the wall under the awning; in
  top-down that wall is there. `REG2_3D_POSVIEW` on that pixel showed only the awning tile (333, cut-out), and `pick` —
  nothing behind it; `REG2_3D_SKIPTILE=333` (a new debug: skip tile batches) revealed that there is no
  wall behind the awning. Map: block (124,120) lvl 2 has `lid 514c` (tile 332) and `T/B 114d` (tile 333 = awning, 66 % transparent),
  and the neighbouring block (125,120) has `L 0e92` — the building wall stands at x=125. The bake skipped it because `solidAt(124,120)`
  treated the neighbour with `mLid` as solid mass ("a wall between two solids is inside the level"). But a block whose own
  walls are pictures of an object (awning, balustrade) is not solid mass — `solidAt` now also checks `faceIsObject`
  on the neighbour's `mLeft/mRight/mTop/mBottom`. WALLCHECK: 687 → 653 walls with a tile its mesh does not cover;
  "collision walls" 1018 → 1046. The hole disappeared (screenshot from the same place).
- **Night shadows.** `uShadowSoft` grew fourfold (1 + 3·night): 5 samples every 5 texels in a 280-cell map
  blurred the shadow over metres and no night shadow remained. Now 1 + 0.6·night; `moonStrength` 0.45–0.60 →
  **0.75–0.95**; `mShadeLo` at night 0.82 → **0.58** (0.50 + 0.08·night). The moon shadow is ~30 % darker
  surface instead of 9 %.
- **Shadows in 3D brighter than in top-down.** PCF kernel from 1.25 → **1.0** texel per step (tighter, the same
  rotation per pixel), so the shadow edge no longer "drinks away" half of its interior.
- **Sprites did not cast shadows.** Depth passes (sun/moon, lamps) draw models with `GL_CULL_FACE` + `GL_CULL_FACE`
  = GL_FRONT (so the back of the solid is in the map). A sprite card is a single quad with one winding — front-face culling
  threw away **all** cards (fence, sign, phone booth, pick-up). `PortModels3DDraw::Draw` disables
  culling for the sprite atlas during the depth pass and enables it again before models.
- **`REG2_3D_SKIPTILE=<tile>[,<tile>…]`** — skips batches of selected tiles in the view pass (diagnostics: "what
  is behind this surface").

## Turn 207 — connector floor copied from the ceiling, 3D shadows matched to top-down

- **Hole in the connector floor (tiles without a lid inside the deck).** An AIR-type block that lies in the middle of the deck
  (has its own wall words and at least 2 neighbours on the same level with a lid), and the map gives it no lid, is in 3D
  a hole in the floor — the original top camera does not see it, so it does not draw it. The bake now copies a tile from the ceiling above
  it (the first block higher up with a lid, not a leaf) and puts it as the floor **one level lower** (`deckNoLid` in
  `world3d_bake.cpp`, the same path as `lidFromCeiling`): +428 floor tiles in the whole map (3176 → 4032 lid triangles,
  `lidsCeiling` 1201 → 1629).
- **3D shadows brighter than top-down.** Top-down adds its own soft shadow mask to the shadow (the
  `oShadow` pass in `gl_renderer.cpp`), which 3D does not have — measured on the same shot (2D vs `topdown on` 3D, 15:00):
  dark/bright road 0.461 in 2D vs 0.517 in 3D. In `SceneSunTerm` (scene_shader.cpp) the shadow in the 3D view
  (`uShadowNearTexel > 0` — zero in top-down) now takes the same final step: `shape *= 1 - 0.10 * (1 - shadow)`.
  After the change: 2D 0.461, 3D **0.475**. Road brightness in sun is still ~5 % higher in 3D (the map shades tiles
  with `set_shading_lev`, which the 3D mesh does not carry).

## Turn 208 — viaduct underside over the road (view upward from under the span)

- **Hole under the viaduct (cells 106–110 × 143–144, level 4).** From the street (HUD: `cell 109,141 lvl 2`,
  `pos 110.0 141.9 2.3`, `yaw 332 NW`, `pitch 39`, `see 108,144 lvl 5 tile 671`) the brick deck of the span is visible,
  and under its edge — the sky: the mesh has no **underside** there. Map: block lvl 4 with `lid 0x29f` (tile 671 = brick)
  and its own walls `T/B 0e81` (tile 641, arcade band); below it (lvl 3) is empty air, and the road lies
  on lvl 1. The "undersides" pass in `world3d_bake.cpp` counted neighbours with a floor **at level `level-1`** and required
  ≥ 2 of them — under the viaduct there are none (0), so it built no underside; only the cover itself was visible from behind at `z=5`
  (pick `pick 0.5 0.5` → `lvl 5, normal +z`, and after the change `lvl 4, normal -z`).
- **Fix**: a block with a cover that has no ceiling under itself, has its own wall words (is a solid) and has ground
  in its column below (road, pavement — a span over the street), gets an underside at `z = level` with the tile of its own
  cover (`spanOverGround` in `world3d_bake.cpp`, the same path as the previous `floorNeighbours >= 2`).
  This is "a copy of the ceiling as floor, one tile lower": the underside lies one level lower than the cover with which the game
  had nothing to show from below.
- **Numbers (`wil`)**: `undersides` 1986 → **4196**, world 300 267 → **302 477** triangles (+0.7 %),
  "world baked" 819 tiles unchanged; `geometry check` unchanged (595 blocks with a cover without geometry, 0 new
  holes). 2D and top-down 3D unchanged (undersides are not visible from above) — verified with screenshots from the same place
  (`view 2d` vs `topdown on 6`) and from the `topdown on 9` audit.
- Also checked an upward preview on another new underside (38,12 lvl 4, SUNNYSIDE area): it looks like soffit
  of an overhanging storey (a concrete slab with a cornice), nothing hangs in the air.

## Turn 209 — Medicar (34): bonnet instead of the cabin slope, windscreen as glass

- **What was wrong.** Medicar was built as a cabin van (`rake` 0.17 from the `van` profile): the whole front (0–17 %
  of the length) was a sloped "windscreen" covered with the sprite's paint (the bonnet painted on the slope), so in 3D the front was a huge
  beige plate, and the chrome bonnet details (ornaments from the parts map) lay invisible in that slope. The game table
  (`front_window` 17 at `h` 95) and the sprite (`CARS-3D`: nose 0–32 %, windscreen 32–36 %, roof 36–92 %) say that
  Medicar has a **bonnet**: 0–31 % bonnet, 31–35 % windscreen, from 35 % roof.
- **Profile.** `tools/cars/vehicle_profiles.py`: `("van", "medicar")` → `{"bonnet": 0.31, "bonnet_top": 0.55,
  "rake": 0.35}` (new keys `bonnet`/`bonnet_top`, documented in README-3D).
- **Builder** (`tools/models/blender/build_car.py`, `build_onebox`): `body_top` builds a flat bonnet cover at the belt
  line (front 5 % lower in height, rounded), the windscreen slope only between `bonnet` and `rake`; `body_material`
  puts `GLASS` only on that slope (previously on the whole front); `is_window` counts the cabin glass band from
  the end of the bonnet (no window on the bonnet); the light-bar strip at the start of the roof (`beacon_share`, because with `roof_z0`
  from before the bonnet it hung over the bonnet).
- **Result**: model 2435 tri (was 2439), plan IoU 0.991 unchanged; in 3D: bonnet with chrome details on
  the cover, windscreen as `car_glass` (previously paint), cabin windows (doors) + rear band unchanged,
  light bar at the front of the roof. Other vans (68, 52, 27) rebuilt as a control: identical triangle counts
  (2250 / 2157 / 2046), `van` profile unchanged. Checked in the game (`REG2_3D_TESTCAR=34 REG2_3D_TESTSKIN=29`,
  front / 3-4 / side / rear screenshots) and in `modelsheet.py` (view with the sprite texture).

## Turn 210 — atlas + door animation frames from the game, glass in van rear doors

- **Atlas and door animations.** Game dump (`REG2_3D_DUMPATLAS=/tmp/lv280/atlas`): 10 pages + `atlas_car_open`
  (714 frames). `tools/atlas/build_atlases.py` produced identical manifests for all existing types (`car`, `car_body`,
  `car_door`, `ped*`, `code_obj*`, `map_obj`, `user`, `font`, `object`, `damage`) and a **new** `open` page (door
  opening frames, `open.json` 96 entries + `open.png`), which was missing from `addons/atlases` — added.
  `tools/cars/doors.py --dump` measured 83 cars again: `doors.json` unchanged (0 differences).
- **Glass in rear doors.** Vans with rear doors (4 G4 Bank Van, 34 Medicar, 52 SWAT Van) had an
  `is_window` band 0.82–0.93 on the side, i.e. a window on the panel at the rear corner, while the door leaves themselves had no glass.
  Now `is_window` returns `not REAR_DOORS` for that band, and `rear_door_cap` (`build_car.py`) puts on each
  leaf a glass pane in the `belt..win_top` band (margin 20 % of the band, `x` 0.16–0.82 of the half-width) with the material
  `car_glass_door_<n>L/R` — the renderer matches by name (`glass` + `door_<n>`) and gives it glass state and leaf hinge, so
  the glass opens together with the doors. Vans without rear doors (67, 68, 23/24/25/26/27/85) have the side band as
  before. Verified: 004/034/052 rebuilt (1272 / 1392 / 1245 walls), `modelsheet --doors` — rear view with
  two panes, open doors carry glass, the side has no window at the rear corner.

## Turn 211 — car atlas for upscaling + Medicar details from the sheets

- **Car atlas sheet** (`tools/cars/atlas_sheet.py`, `dumped/car-atlas/`): `cars_native.png` (83 cars at 1:1 scale, without
  labels — for upscaling), `cars_labelled.png` (2× with number and name), `car_doors_native.png` (714 door opening
  frames, one row per car), `manifest.json` (rectangles). Source: `addons/atlases` (`car_body`, `open`), so these are
  native game pixels.
- **Medicar from the sheets** (`vehicle_types`/`build_car.py`): roof rack (2 rails + 3 crossbars), white stripe on
  the tyres (`wheel`, only `style == "medicar"`), chrome bumper "horns" (`add_simple_bumpers`). The model size
  stayed 0.548 × 0.533 × 1.523 (horns inside the nose plane — protruding ones gave 1.648 and squeezed the sprite plan),
  2435 → 2723 tri, plan IoU unchanged (0.991).

## Turn 212 — vegetation: more detail in trees and bushes

- `tools/models/blender/build_tree.py`: `tree_0` (deciduous) — 5 branches instead of 3, a crown of 11 clumps of different sizes + 8 small
  tufts at the edge (the outline stops being a sphere), denser meshes (`rings`/`sides`); `tree_1` (coniferous) — 6 tiers
  with a ring of hanging tufts under each (jagged, stepped outline); `tree_2` (palm) — a second, shorter
  leaf ring in the gaps of the first, more segments per leaf; bushes with no structural changes.
- Triangles: `tree_0` 1599, `tree_1` 2160, `tree_2` 516, `bush_0` 353, `bush_1` 370; sizes: `tree_0`
  1.22 × 2.23 × 1.04, `tree_1` 1.08 × 2.38 × 1.08, `tree_2` 1.70 × 2.22 × 1.77 (cell = 1). Assets copied
  (`reg2_assets`), `modelsheet` preview — fuller crowns, silhouettes read as trees.
- **Remaining for vegetation:** transparent leaves (alpha cards) — today the renderer draws plant models from the material
  colour (`SheetOf` returns -1 for `mKind` 4/5); a leaf sheet and an alpha threshold need to be supplied in the model shader.

## Turn 213 — vegetation: alpha leaf cards (transparent leaves)

- `tools/atlas/veg_atlas.py` → `assets/atlases/veg.rgba` + `veg.png` (128×128, 2×2 leaf clumps, alpha).
- `tools/models/blender/build_tree.py`: `leaf_card` (a quad with UV in the atlas tile, drawn from both sides), `foliage`
  (cards distributed at the golden angle over the clump), a UV layer in each model; the remaining faces with UV `(-1,-1)`.
  `tree_0` 1241 faces, `tree_1` 1604, `tree_2` 275, `bush_0` 275, `bush_1` 284.
- `Source/3D/models3d_draw.cpp`: third sheet `veg.rgba` (loaded: log `sheet …/veg.rgba: 128x128`),
  `SheetOf()` → 2 for `mKind` 4/5, `uHasTexture = 2` for plants → `discard` when `texel.a < 0.4`, also in the depth
  pass. Built `reg2`, assets copied; in `tree_0.glb` the cards carry UV ≥ 0 (536 + 408 leaf vertices),
  the trunk and crown mass `-1`.

## Turn 216 — stairs on selected tiles, ped scale, turret aiming in TPP, 3D effects, van rear

- **Stairs (tiles 65, 95, 197, 213, 451, 745, 746, 747, 748).** `world3d.cpp`: `IsStairTile()` + `kStairTiles` — step bands
  (`uStairs`, 4 steps per cell along the ramp axis, `fract(coord*4)` + `smoothstep` with `fwidth`) are drawn **only** on
  the ramp's top surface (`MarkStairsRange` from the bake, axis 1=x/2=y) and only for tiles from the list; the same tile on a flat surface
  gets no effect. Batch split by key `(texture, alpha, stairs)`. `REG2_3D_NOSTAIRS` for A/B. Checked in 3D:
  the ramp near spawn (159,140 lvl 2, tile 65) has visible steps. Stair atlas: `dumped/tile-atlas/tiles.png` + generator
  `tools/atlas/tile_atlas.py`.
- **Ped scale.** Instead of the anticipated "cos 45°", the body length from the frame table is taken (lying frames paint the whole
  character on the ground, ~28 px = 0.44 cells): `PedBodyLength()` in `frame3d.cpp`, `mScale = length / 0.422` → ~1.04
  (height ~0.44 cells instead of 0.354). Camera: `kCameraDistance` 0.63 → 0.78, `kFocusHeight` 0.37 → 0.46; guard
  0.35–0.55. Checked in TPP against a van/pavement.
- **Turret aiming in TPP.** `PortTwinStick::AimTurret` (twin_stick.cpp) has a TPP branch: it aims in the camera direction
  (`CameraYaw`) just like the on-foot character — previously `Aim()` returned early in TPP because `sAimHeld` is set only by the infantryman, so
  tanks/gun turrets in 3D did not rotate the turret; the shot goes from the turret's `mOffsetRot` (Weapon.cpp), so now it flies at the target.
- **3D particle effects.** `models3d_draw.cpp`: procedural textures (slot 0 smoke, 1 fire, 2 spark, 3 water,
  4 flash), `AddEffect()` and a pass over bodies/flames (smoke alpha-blend + fire/sparks additively, no depth write),
  sprite shader: `uSpriteSoft`/`uSpriteTint`. `fire_smoke.cpp` emits smoke/flames/sparks in TPP from the existing
  emitters (car fires, `kBlast` explosions, Molotovs), `frame3d.cpp` replaces the game's particle sprites: water from the cannon
  (frames 111–123, 132) and explosions/flames (20–36, 37–40, 56–72, 96, 147–163) with effect quads. `REG2_3D_NOFX`,
  `REG2_3D_TESTFX` (5 sample quads in front of the camera).
- **Van rear and car textures.** `build_car.py` (`build_onebox`): rear narrowed by 10 % in the last tenth of the length,
  roof drops 5.5 % at the very end; at the back a door seam, two handles, belt strip and glass (except vans with `REAR_DOORS`).
  `UpscaleLanczos`: unsharp 0.40 → 0.60. All 83 cars regenerated (`build_models.py --only car_`, 251 633 tri),
  assets copied; van 068: 2310 tri, IoU 0.955. Remaining: quality of car sides still limited by the top-down sprite
  (rim band + averaged panel).

## Turn 217 — water: correct cell detection, car geometry cleanup, smooth body sides

- **Water in the bake (`world3d_bake.cpp`).** The cell counter compared the full word `pBlock->mLid` (with flat/rotation flags)
  with the resolved tile number, so only tiles without any flag counted as water: `waterAt` (and `SetWaterSurfaceZ`
  for 3D reflections) was wrong. Now `lidTile = mLid & block_face::tile_idx_mask`, `GetTile(lidTile)` and comparison with the list
  of water tiles: in `wil` **4942** cells (was 4860), in `bil` **2890** with a level distribution (`Poziomy` in the
  `REG2_3D_WATERDBG` log). `REG2_3D_WATERDUMP=<plik>` saves `x y poziom szczyt_kolumny` of each water cell
  (diagnostics: where water is visible from above and where hidden by buildings). The 2D path (`RTexture::mWater` in
  `Resolve` → `uWaterTile` → `SceneWater` in `kSceneFS`) uses the same `gTextureCache_15D8->GetTexture` pointers
  as `MapRenderer` in `Source/MapRenderer.cpp` (`GetTile(word & tile_idx_mask)`), so the flag gets through; in the `wil`/`bil` tests
  no water tile appeared on the 2D screen (water lies at level 0 under buildings/roads — cells with nothing
  above them are only the sea at the map edges), so the wave effect in top-down remains to be viewed manually on a
  visible channel; classic 2D mode remains unchanged (the effect is only in modern lighting).
- **Car geometry (`build_car.py`, `add_face`).** A face with a repeated vertex (a rounded section gets two
  points at the same place) triangulated into a zero-area triangle — each car had 8–20 such triangles.
  `add_face` now rejects duplicate vertices (by coordinates) and zero-area faces (Newell). All 83
  cars regenerated: **251 011 tri** (was 251 633), `degenerate 0`, `inverted_winding 0` in the whole set.
- **Body ends (`rear_taper` in `build_onebox`).** Van, wreck, bus and coaches (train) now narrow at both ends
  (nose 11 % in the first 8 % of the length, rear 10 % in the last 10 %) — the plan is no longer a rectangle protruding past
  the rounded corners of the sprite.
- **Body sides (`PlanRimUv` panel average in `models3d_draw.cpp`).** Panel averaging above the rim band took ±3 texels
  along the body, so long window/stripe bands of the bus and coach remained as vertical streaks over the full height of the side. Now
  the kernel has weight 5 at the centre, ±1..3 with weight 2 and wide ±5/10/15/20 with weight 1 (sum 25) — the side above the rim band is the body
  colour, not a column of the image. (Earlier: `REG2_3D_WATERDBG`, `MAG_NEAREST`, unsharp 0.60.)

## Turn 218 — water shader in top-down actually works, black windows, uniform paint from sprite averaging

- **Water in top-down — two causes.** (1) `world3d_bake.cpp`: the water texture list took only `GetTile(t)` for
  tiles with `mSpec == water` at bake time; water tiles are animated (`TileAnimManager` → `SetTileRemap`), and the game
  reloads the tile texture cache (new `STexture` objects), so the pointer comparison in `RTexture::mWater`
  hit only part of the water tiles. Now `CollectWaterTextures()` collects all water tiles **and all
  animation frames whose base is water** (from `gTileAnimPool`), and `RefreshWaterTextures()` refreshes the list every frame
  (`TopDownLighting` and the 3D loop); the cell counter uses raw `IsWaterTile(lidTile)` (`wil`: 4942, `bil`: 2890).
  (2) `gl_renderer.cpp` `kSceneFS`: `SceneWater` wrote the result into `art`, i.e. into the vertex lighting term
  `art * light + ambient` — in 2D `light` is only lamps (0 by day), and `ambient` is added additively, so the water
  result was flattened to white and the raw tile texture remained on screen. Now `SceneWater` works on the
  sampled texture (`t.rgb = SceneWater(t.rgb, ...)`), and the normal `waterN` goes on to the sun and specular.
  Measured on a visible channel (103,10): mean water colour (78,119,88) → (79,110,103), 1.07 million pixels changed,
  darker, bluish waves are visible as in 3D.
- **Black windows.** Two causes: the `car_glass` material took its colour from `CarSlot` slot 1 = the darkest pixel
  of the sprite, which on a green/brown car is dark paint (green/brown windows) — now windows have a constant
  dark glass tint (0.045/0.058/0.075). In addition, the class map (R=glass, G=paint) was dimming glass on dark cars,
  where window pixels are similar to the paint cluster — for faces with the glass material `cls.g` removes glass only for a
  bright pixel (`texLum > 0.18`), and glass blending in upper faces 0.30 → 0.55.
- **Uniform paint.** `AnalyzeCarSpritePaint`: normalisation of the sprite interior from high-pass (noise + outlines) to
  low-pass (5×5 blur: wide shading stays, pixels disappear, detail 0.78–1.30). In the shader a new `uPaint`
  (average paint cluster colour from `CarSpritePaintSample`/`mCarColours[0]`) and 55 % blending into flat panels where
  the class map says "paint" — stripes, windows, decals and lamps remain from the sprite pixels, so the car is still recognisable
  (checked on van 68 and bus/garbage truck 21: smooth paint + black windows).

## Turn 219 — 3D post-pass (DoF, god rays, lens flare), specular map, phone booth, controls, Android

- **3D post-pass (`pass3d.cpp`, `kPostFS`).** One full-screen scene sample from `sFbo` (`sColourTex` + `sDepthTex`)
  drawn **straight into the game's target** (`PostProcess` does `FlushPending`/`BindSceneTarget` and renders the
  triangle itself with `uFlipY=-1`; `Compose` with `sPostActive` copies nothing any more, only restores the clip rect). The earlier
  version with a separate `sPostTex` texture and copying in `Compose` displayed a black screen (a post-pass that returned
  the correct sample in readback but did nothing through the second texture in the composite) — the extra copy was unnecessary,
  and at the same time an entire FBO↔texture dependency disappears. Effects (all can be disabled with `REG2_3D_NOPOST=1`,
  scaling `REG2_3D_DOF`, `REG2_3D_GODRAYS`, `REG2_3D_FLARE`, default 0.45/0.55/0.50):
  - **DoF**: circle of confusion from linear depth (near 0.05, far 220) around the focus distance (player/crosshair),
    a 10-sample golden-angle disk weighted by depth difference (the edge does not blur the background into the foreground);
  - **god rays**: a 12-sample radial march from the sun with a brightness mask (> 0.86) and depth (~1.0), visible only
    when the sun is in frame and not occluded (depth sample at `uSunUv`);
  - **lens flare**: a halo around the sun + 5 ghosts reflected through the screen centre (two blue, three warm).
  The sun is computed from `EffectiveSun()` in the camera basis — the same `uRight/uUp/uFwd` as the sun disk in `kSkyFS`.
  The first attempt was too strong (the whole sky went white with the sun in frame) — thresholds and multipliers toned down.
- **Specular mapping.** `SceneSpecularMap(art, base)` in `scene_shader.cpp` (shared core) used in `world3d.cpp`
  (0.035), the top-down `kSceneFS` (0.03) and for models (`uSpecStrength`, `models3d_draw.cpp`): bright and saturated texture pixels get stronger specular, dark ones (asphalt, wet soil) almost none —
  the glare under the sun stops being a uniform patch across the whole surface; the effect is part of modern
  lighting (classic 2D unchanged).
- **Phone booth.** `build_phone.py`: darker palette (frame 0.10/0.26/0.48, steel 0.40/0.42/0.45, dark
  0.030/0.036/0.044, labels 0.55), a plinth (dark band at the bottom of all walls) and horizontal cladding grooves on the sides
  and back (2× two bands). `ReadPhoneLook`: gang colour from the sprite darkened (×0.56 + 10 % luminance) — the wall is no
  longer a glowing slab. `models3d_draw.cpp`: new uniform `uGrime` (1 for `mKind==2`) and procedural grime in
  the shader: fine cell grain, vertical streaks, darkening near the ground and under the canopy. `REG2_3D_TESTMODEL=83`
  (`obj_0.glb` index) shows the booth in front of the camera (`mKind==2` handled in the test, like cars and peds).
  The phone in `wil` is at (158.5; 138.5); `REG2_3D_PHONEDBG` now also logs the position.
- **Controls / camera.** The right stick thumb rotates the camera in TPP (`PollMouse` reads the RIGHTX/RIGHTY axes via
  `port_ActivePad()`, dead zone 0.16; in a vehicle it turns `sOrbit`, outside a vehicle `sYaw`/`sPitch`).
  Tank camera: `sInTank` → focus raised by 0.85, distance ×3.0 and a slight downward tilt (`kTankPitch -0.20`),
  so the turret does not cover the crosshair. **Turret**: shader rotation negated (`local.x = pivot.x + rel.x*tc -
  rel.y*ts`, `local.z = pivot.y + rel.x*ts + rel.y*tc`) — the model turned opposite to the projectiles' flight,
  because glTF→level flips `z` (`base = (x, -z, y)`).
- **Android — 3D asset groundwork.** `models3d.cpp`: reading via `SDL_IOFromFile`/`SDL_ReadIO` (`ReadFileBytes`;
  on Android it sees files from the APK), `ReadGlbIndex` reads `index.txt` (list of `.glb` paths, one per line) when
  the directory cannot be listed, and `SearchAndLoad` on `__ANDROID__` tries `LoadAtStartup("assets")` (APK:
  `assets/assets/models`). `tex_rgba.cpp` (`PortMipTexture::Load`) also via SDL IO. `cmake3d.cmake` generates
  `models/index.txt` when copying assets (`CONFIGURE_DEPENDS`); `port/android/app/build.gradle.kts` copies
  `assets/models` and `assets/atlases` to `generated/reg2/assets/assets/...` and writes `index.txt` there (`copy3dAssets`,
  `writeModelIndex` in `preBuild`). Desktop test of the index path: `REG2_3D_MODELINDEX=1` → 92 models from `index.txt`,
  atlases via SDL IO. Not built here on NDK (no toolchain) — to be checked on a device.
- **Reference models** (`/mnt/Storage/Downloads/models/`): Mustang 13.04.2021 — body 573 v / 540 f (mostly
  quads, 5 materials, flat shading on the body, MIRROR/SUBSURF/BOOLEAN modifiers, separate elements: wheel arches,
  bumpers, grille, headlights, exhaust); low-poly character 1635 v / 1631 f (3254 tri, 1631/1631 faces smooth, 63-bone
  rig, eyes as separate spheres, no UV/materials). Our generators already follow this path: `build_car.py` gives flat
  shading on hard parts (lamps, strips, bumpers, wheels) and smooth only on the shell, parts are separate
  materials (`car_glass`, `car_chrome`, `car_lamp`…), `build_ped.py` smooths all faces with a separate head/
  eyes. Conclusions: we do not change the algorithm — the references confirm the current split (hard-surface flat + smooth
  shell + separate materials for details).

## Turn 220 — camera-independent 2D bake (holes in walls, dull stair tiles), mirrored signs, volumetric clouds, motion blur

- **Hole in a wall and swapped stair tiles — one cause.** `MapRenderer` draws walls only from the side
  where the 2D camera is (`if (gTileVerts[0].x > gTileVerts[1].x) return;` etc.): from one view it gets the left and
  top walls, from the opposite one the right and bottom walls. The bake did **one** `RenderBlockAt` pass with the 2D camera wherever
  the player happened to be when the level loaded — half the walls never reached the capture, and the repair added them with the neighbour's tile
  (wrong tile on a wall/ramp) or skipped them (because `solidAt` treated every lidded block as "mass",
  including a ceiling over the pavement) — hence the black hole in the wall and swapped ramp/stair tiles. Now `Bake()`
  draws each block **twice**: with the camera set to `(x-64, y-64)` and `(x+65, y+65)` (temporarily moving
  `gViewCamera->mCurPos.mX/mY`, restored), so every wall, ramp slope and side is in the capture regardless of the
  player's position. Cost: 2× `RenderBlockAt` per block (startup bake ~ a few hundred ms → ~2×).
- **Duplicates from the two passes — `PortWorld3D::DedupeCapturedFrom(from, minX, maxX, minY, maxY)`**
  (`world3d.cpp`, `world3d_capture.hpp`): lids and double-sided panels reach the capture twice. Functional:
  - coplanar, overlapping triangles (2D SAT after projecting onto the plane) with the same texture are merged;
    when they have different uv (the same panel from two sides), the copy that reads from outside the block remains
    (`CaptureReadability`: v grows downward with height, u grows to the viewer's right — in this world `right = up x fwd`,
    i.e. `(oy, -ox)` from the block footprint centre, and for shallow shapes the footprint comes from `PartialShapeBounds`);
  - after merging, all vertical triangles go through `NormalizeVerticalCapture`: v is rotated to vertical (v=0 at the top),
    u to read from outside (mirrored within the triangle's own uv range, so partial/slanted shapes
    keep their tile sub-rect). This flips, among others, signs that the 2D drawing supplies upside-down/mirrored for
    its oblique projection.
  - effect: **the BAR sign reads correctly** (it was "ЯAB"), world triangle count 302477 → **301930**,
    "faces rebuilt from the block data" 70193 → **21548** (the capture covers almost everything; less guessing).
- **Underside (soffits of overhangs / cornices).** Three fixes in `world3d_bake.cpp`: (1) a block with walls (and no lid) under
  an overhang is a wall storey, not air — `belowHasWalls` disables underside generation (previously it hung in the middle of the
  building, and at a slanted corner the square "stuck out of the solid" as a brown wing with roof tile 435);
  (2) diagonal shapes (0xB4..0xD0) get no underside at all (they are not a cell square);
  (3) the underside of a partial shape (9 shapes) is its rectangle (`PartialShapeBounds`), with uv as the lid tile's
  sub-rect (like the lid), not the whole cell. Undersides: 4196 → **2116**. The screenshot with high-rises (61,178) no longer has brown
  "wings", windows on slanted walls and the roof are visible.
- **Volumetric clouds (sky + shadows on the ground, shared core).** `scene_shader.cpp` (core `SCENE_CORE`):
  `SceneCloudNoise`/`SceneCloudDensity`/`SceneCloudShadow` + uniforms `uCloudTime`, `uCloudCover` (upload in
  `PortPass3D::UploadLight`, so 3D and top-down 2D automatically). `SceneSunTerm` multiplies the sun shadow by
  `SceneCloudShadow(world, uSunDir, uCloudTime)`: the point goes along the sun to the cloud plane (120 cells) and
  the density there is the shadow (Beer–Lambert approximation, up to −70%). `kSkyFS` (pass3d.cpp): a march through the layer
  120..154 cells in 6 steps, density from 4 octaves (the same noise, wind `(t*0.55, t*0.18)`, time warp), lighting
  of each sample from an extra sample toward the sun (brighter edge toward the sun, dark interiors), transmittance
  instead of pasting a sprite. `uClouds` = `sCurrent.mCloudCover` (weather: clear 0.22, fog 0.60, overcast 0.85,
  rain 1.00) changes coverage; clouds drift and change shape over time. `uEye` in the sky shader for parallax.
- **Motion blur (3D post).** `kPostFS` + `PostProcess`: world reconstruction from depth (`Lin`, camera basis: `uEye`,
  `uRight`, `uUp`, `uFwd`, `uTan`), reprojection to the previous camera (`uPrev*`), screen-space motion vector, 8 samples with
  jitter (interleaved gradient noise). Smear length limited to 0.012 of the frame (~30 px at 2560), because the full vector
  at a 0.8-cell wall turned the image into gray mush; `REG2_3D_NOMOTIONBLUR=1`, `REG2_3D_MOTIONBLUR=<x>` (default 0.65).
  Verified: a static frame is identical with it disabled, in motion edges blur, contrast drops.
- **DoF fixed.** The previous formula blurred everything farther than 2× the focus distance (a car at 2.6 cells was milky).
  Now: focus keeps the whole player surroundings, blur only for `z - focus` from 6 to 45 cells (0.60) and near
  the lens itself (< 0.55×focus); default `uDof` 0.45 → 0.75 (still gentle anyway).
- **Remaining (known):** the "SAVE DISK" sign on the building (159,138 lvl 3, tile 742, partial shape 0xDC, word
  `bottom=0x1ee6`) is still mirrored in the 3D top-down view, although in 2D it reads correctly — the capture holds it with
  uv `u→+x`, v up, so the cause lies in one of the two coplanar drawings of this block (`draw_top` with tile
  751 and `draw_partial_bottom` with tile 742 on the same plane) — to be finished. Car geometry: loft, fenders,
  bumpers, lamps, mirrors are in `build_car.py`; the "flat" solid impression is given mainly by the sprite projection onto
  the rounded shell (bands/streaks) — a topic for a separate turn.

## Turn 221 — map geometry audit vs 2D (slanted walls, roofs), kerb removed, 8k shadows + cache, 3D colours = top-down, car windows and paint mask, ped falling

**1. 3D geometry vs what top-down draws (audit + two causes of the "broken" solid).**
- **The bake camera must not stand on the block diagonal.** `DrawDiagonal*Face` (MapRenderer.cpp) draws a diagonal wall
  only when the block's angle relative to the 2D camera falls into its half-plane (`DrawDiagonalDownLeftFace`:
  `45° < atan2(y,x) < 225°`, `DrawDiagonalUpRightFace`: the same half-plane, `UpLeft`/`DownRight`: the other one).
  The two capture passes stood at `(x-64, y-64)` and `(x+65, y+65)`, i.e. **exactly on the boundary** (45° and 225°,
  strict conditions) — the `DIAGONAL_WALL_DOWN_LEFT` (0xBC) and `UP_RIGHT` (0xB8) walls **never made it into capture**.
  The effect is visible in the screenshot from 56,184: the top storey of the corner had no diagonal wall, and from the
  street you could see the **underside of the roof** (a brown "panel" covering the upper floor) — `draw_lid` always
  draws the roof, so from the street you were looking at its underside. Now the camera stands at `(x-64, y-32)` and
  `(x+65, y+32)`: pass 1 catches `UpLeft`/`DownRight` and the right/bottom walls, pass 2 `DownLeft`/`UpRight` and the
  left/top ones. The diagonal walls are in capture, building 58,184 has a full storey with windows (checked from 4
  sides and from above).
- **Lid is not visible from below.** `world3d.cpp` `kFS`: a perfectly horizontal (`|vNrm.z| > 0.999`), opaque
  (`uAlphaTest < 0.5`) triangle is discarded when the eye is on the wrong side of the plane (normal sign from
  winding: map lids up, bake undersides down). Ramps (`n.z ≈ 0.7`) and cut-outs (hanging lamp, awning, cables) stay
  two-sided. This is a safeguard for every roof seen from street level.
- **Roadway recess removed.** `world3d_bake.cpp`: kerb drop defaults to 0 (`REG2_3D_KERB=1` restores the old 0.03 for
  comparisons) — the 3D geometry is exactly where the map has it (zero kerb strips, zero gaps at the feet of walls and
  ramps); `SpriteZ()` in frame3d also stops going down (drop 0).
- Still to finish: the "SAVE DISK" sign (159,138 lvl 3) mirrored in top-down 3D (two coplanar panels from `draw_top`
  and `draw_partial_bottom`).

**2. Shadows: resolution, distance-based blur, cache.** `pass3d.cpp`: sun map **4096 → 8192** (desktop; Android
  4096), the near cascade has its own **4096** (Android 2048) and a box of **48 → 32 cells** (1.56 cm/texel,
  crossfade to the far map 25.6..30.7). `scene_shader.cpp` `ShadowTaps`: in the 3D view (`uShadowNearTexel > 0`) the
  PCF kernel widens with distance from the eye (`1 + 1.4·clamp((d-6)/50)`), so distant shadows are soft and don't
  "ring"; top-down has a fixed kernel as before. **Far-map cache** (like in top-down): a box aligned to a 4-cell grid,
  redraw when the box jumps, the sun moves > 0.2% or the extent changes (both cascades share `uLightCentre`, so near
  gets the same box). Measurement (hidden, offscreen 1024×768, 60.5,150.5): **35.7 → 44.7 fps** (67 without shadows,
  55.7 without near) — the cache + smaller near map returned more than 8192 took away.

**3. 3D colours = top-down, clouds.** `SceneFog` starts 6 cells from the eye and mixes only 55% of the background
colour toward the sky (the haze keeps the surface colour); weather densities: clear 0.0055 → **0.0024**, overcast
0.012 → 0.006, fog 0.035 → 0.020, rain 0.022 → 0.010. That was the main difference making "3D brighter": top-down has
no fog at all. Clouds (`kSkyFS`): march **10 steps with jitter** (no more banding), cumulus profile (dense base
0..0.18, the tall part 0.42..1.0 thins out into wisps), lighting from two samples toward the sun (edge + interior), a
silver rim on the sun side, fade-out at the horizon (smoothstep 0.015..0.10) instead of a hard band.

**4. Vehicles: glass, paint mask, generator.** `models3d_draw.cpp`: the `glass` material face is **always glass**
(dark tint 0.045/0.058/0.075 + fresnel) — the sprite no longer goes onto glass, so the "grille on the windscreen" (the
car plan landed on a row of the radiator grille and turned paint on there) is gone; the `paint` face takes glass from
the class map only for dark sprite pixels (`cls.r > 0.5 && texLum < 0.32`). Paint from the mask: 0.55 → **0.85**
(decals and glass aren't covered, the paint is one clean colour with broad shading). `glass` dropped out of `uPlanPaint`
(glass doesn't sample the plan). `tools/models/blender/build_car.py`: valves/ornaments sit on the **real surface** of the
panel (`deck_surface` from `tub_height()`, previously on the belt line = 10% above the bonnet → the boxes floated),
detail heights reduced (valve 0.014 → 0.008, ornament 0.024 → 0.014), skin cross-section `arc` 4 → 6 (smoother
curves). **All 84 cars** rebuilt (avg. 3370 tris). New tool **`tools/models/render_model.py`** (Blender headless:
`python3 tools/models/render_model.py assets/models/cars/car_062.glb --out /tmp/x`) — preview of the solid from 4 sides
without the game.

**5. NPCs: lying and falling.** `models3d_draw.cpp` VS: lift of the lying body 0.13 → **0.052** (real thickness of the
models: the deepest of the three rigs has z −0.0535; 0.13 was the torso width, which is why the character hung ~0.08
cells above the ground). `uProne` is now an **angle** (0 standing .. π/2 lying): `frame3d.cpp` measures the time since
the ped switched to the "down" state (64-sprite table, 0.34 s, cleared on returning upright) → the body tips over about
its own feet instead of snapping from standing to lying (applies to knock-down, gunshot, roll-over).

**Remaining:** SAVE DISK (mirror), more ped bones (the rig has 22 of the shader's 24 slots), car solids (the generator
still builds from the sprite silhouette — "more curves" is a separate pass), LOD/optimisation of the near cascade
(5.6 ms).

## Turn 222 — stairs shader removed, wall UVs from 2D (mirrors), player frame atlas, walk with weapon

**1. Stairs shader gone.** Cut from `Source/3D/world3d.cpp`: `RawTriangle::mStairs`, the `uStairs` uniform and its
block in `kFS`, batching by `stairs` (`sByTexture` without the `bool`, no `sBatchStairs`), `MarkStairsRange`,
`IsStairTile`, the `stairs` column in `REG2_3D_TRIDUMP`, the `REG2_3D_NOSTAIRS` switch. `world3d_capture.hpp` and
`world3d_bake.cpp` without `MarkStairsRange`. Stairs are ordinary geometry with the original tile texture — no
replacement and no "stepping" by shader (the user didn't want texture replacement, only a step effect, and then no
shader at all).

**2. Mirrored wall textures in 3D — cause and global fix.** `NormalizeVerticalCapture` (called in
`DedupeCapturedFrom`) overwrote the UVs of vertical walls: v upright, u increasing "readably" to the right of the eye.
In doing so it ignored the **3 bits of the rotation/mirror variant** in the upper bits of the wall word (`word >> 13` →
`k*SideFlags[...]`, then `DrawTileImpl` in `MapRenderer.cpp`: `pRot`, `flip = (flags&8?1:0) ^ (flags&0x10?3:0)`). In
2D the word at 225,63 lvl 3 is `0x2cc7` → `kBottomSideFlags[1] = 0xA` → u mirror; 3D "straightened" it. The function
is removed entirely (together with the dedupe loop in `DedupeCapturedFrom`) — wall UVs now come straight from 2D.
`REG2_3D_TRIDUMP` (226,64 after the fix): tile 199 has `u ≈ 63.5` at x=225 and `u ≈ 0.5` at x=226 (mirror), while the
neighbouring 226,64 (nibble 0) has `u ≈ 0.5 → 63.5` (no mirror), i.e. just like `draw_bottom` in top-down.

**3. Player character frame atlas (not `user`!, and in the player's remap).** `user` (3107 entries) are HUD sprites
(icons, arrows, faces) — not the player. Pedestrians/characters carry `ped_3` type sprites, in three blocks of 158:
`civilian_0` (base 0), **`character_1` (base 158) — the player**, `cop_2` (base 316). **The block's frames don't have
direction meshes**: they are animations — `Char::UpdateAnimState` computes `newId = baseId + offset +
mAnimationFrame`, and the engine rotates the direction (`Sprite::mRotation`); `index % 8` is just the frame number in
a group of eights. **The player is remap 25 (`ped_remap_player`)** — the same one verified in-game: `ped_211_..._r25` =
the player's `Standing_2` frame (158 + 53), and `ReadPedLook` logs its colours (shirt 0.20 0.20 0.20, skin 0.65 0.44
0.31). Remap 0 is the same character in long sleeves — that's why the first version of the sheet (remap 0) didn't
match the player's bare arms seen in the game. New tool **`tools/atlas/player_atlas.py`** (`--dump <REG2_3D_DUMPATLAS>` =
pixels straight from the game, `--atlases` = atlas pages, `--remap`, default 25) produces
`assets/player-atlas/player_native.png` (158 frames in native size), `player_labelled.png` (×4, index + offset in
block), `player_anims.png` (row = animation, frames from the left) and `manifest.json`. Animations from the code: walk
0..7 (with weapon 37..44), run 8..15 (with weapon 45..52), jump 16..24, carjacking 19..31 and exiting the car 33..36
(0..18 shared with walk), standing 53..56 (blocking: 139), smoking 57..64, knock-down front 65..72 / rear 73..80,
falling 81..97 (17 frames), push standing 115..122 / moving 123..130, electrocution 151..155, lying 72 / 80 / 156 /
157, corpse 155; `mCharState == 0` variants are 135..140 and 143..148.

**4. Walking with a weapon.** `JointAnim` (models3d_draw.cpp) has a branch `weapon > 0 && !throwable`: the right hand
holds the weapon in front, the left comes up to the stock (two-handed: smg/shotgun/rocket/flamethrower), `attack`
raises to aim, `recoil` kicks back, the walk doesn't swing the weapon-holding arms (swing ×0.2), `throwable`
(molotov/grenade) has its own swing animation; the player gets `mSelectedWeapon` from `Ped::GetWeaponFromPed()`
(`REG2_3D_GIVEWEAPON` + `REG2_3D_WPNTEST` logs `weapon 1 ... anim 1`). In the headless harness ped sprites aren't
drawn, so visual verification requires the game.

**Remaining:** SAVE DISK (mirror), more ped bones (the rig has 22 of the shader's 24 slots), car solids from full
curves, LOD/optimisation of the near cascade (5.6 ms).

## Turn 223 — plan for tomorrow: NPC / hero (model from the render, clothing layers, colour synchronisation with 2D)

Written at the user's request at the end of the day (2026-12-18). Render reference: `docs-3d/reference/hero-3d-target.png`
("GRAND THEFT AUTO 2 — PROTAGONIST / CLAUDE SPEED", 4 views + head detail, "faithful reconstruction from original
sprites & official render"). This is the player model that is to be in the game.

**1. Hero (player) model — what should be on the solid (from the render).**
- head: short dark hair, strong jaw and brow, light stubble; skin `#C69E7B`.
- shirt: **short sleeve**, khaki/beige `#D6C7A9` (visible on the arms and under the vest).
- **tactical vest** `#1B1C1F` over the shirt: pouches on the chest and belly, straps on the shoulders, X-crossed
  straps on the back, buckles.
- **cargo** pants `#2B2D33`, loose, thigh pockets, tucked into the boots.
- combat boots (dark, laced, high), **fingerless gloves** (black), **belt** with pouches and a **holster** on the
  thigh, buckle; in the 3/4 view — an **SMG** in the hands (weapon from the `tools/models/blender/build_ped.py` /
  `models3d_draw` model).
- To decide: whether the player should be faithful to the sprite (remap 25: black T-shirt, bare arms, no vest) or
  "upgraded" as in the render (vest, gloves, belt) — the render is the richer version, 2D sprites (16×18 px) don't
  have that many details.

**2. Many clothing layers (new in the ped models).**
- Split the outfit into layers that can be combined and coloured independently: underwear/shirt, shirt, vest / jacket
  / coat, pants (plain / cargo), belt + pouches + holster, boots (low / combat), gloves, headwear, stubble/hair.
- Sleeve variants (short / long) and "bare arms" as a separate state — this is what doesn't match 2D today (see 3).
- Materials in GLB: today 6 palette slots (`ped_shirt`, `ped_pants`, `ped_skin`, `ped_hair`, `ped_shoes`,
  `ped_sleeve`) — new layers need their own material names + colour rules (`PedSlot` in `models3d_draw.cpp`), because
  the 2D sprite has only 6 colours.

**3. Synchronisation of ped clothing and colours with 3D models — known bugs to fix.**
- `ReadPedLook` (`frame3d.cpp` ~2720) samples colours from **frame 0 of the whole `ped` type** (`GetSpriteTexture(type,
  0, paltype, remap)` = the civilian block `civilian_0`), not from the block the rendered ped belongs to
  (`character_1` = 158, `cop_2` = 316). Different body shape → wrong sampling bands (e.g. "sleeve" from a civilian's
  torso). Fix: `base = (mTypeSpriteIdx / 158) * 158` and a sample from `base + 0` (or from the average of several
  block frames).
- **The player (remap 25) has bare arms** in the sprite (remap 25 = `ped_remap_player`, `ped_211_..._r25` in the game;
  details in turn 222 above). `SamplePedColours` in the `sleeve` band rejects skin pixels (`skipSkin`) — for the
  player the band is nothing but skin → the "rag" family is shadow/outline → `sleeve` = shirt colour (0.20 0.20 0.20),
  so the player's 3D model has **long sleeves** instead of bare arms. Rule: if skin dominates in the sleeve band →
  `sleeve` = skin (and in the model: the "bare arms" layer).
- Target state: **outfit templates per look (remap)** — a table for 53 remaps (what outfit it is, where the
  vest/belt/boots are), with 2D sampling only as a colour fallback; thanks to this 2D and 3D always agree (the same
  colours as the sprite, the same layers).
- Tests: `REG2_3D_PEDDBG` + log `[render3d] ped look: ...` (6 colours), `REG2_3D_PEDSYNC` (position/rotation), TPP
  screenshots (close-up on the player) + top-down, a solid preview in Blender (`tools/models/render_model.py`).

**Useful:** the native dump of the atlases from the game is in `/tmp/gta2-atlas` (220 MB, `atlas_ped.*` has all the
remaps in native pixels; it is regenerated with `REG2_3D_DUMPATLAS=<dir>`); `tools/atlas/player_atlas.py` exports the
player's 158 frames in remap 25 (scale/positions = `assets/player-atlas/`).

## Turn 223 — hero from the render, ped clothing layers, synchronisation of outfit and colours with 2D

**1. Hero model (peds/ped_158.glb) per `docs-3d/reference/hero-3d-target.png`.** `tools/models/blender/build_ped.py`:
- **tactical vest** (`ped_vest`): a shell on the shirt from the belt to the shoulder line (both ends go into the
  shirt), **straps** (`ped_vest_strap`, flattened tubes over the shoulder front→back), **pouches** (`ped_vest_pouch`:
  3 on the belly + 2 on the chest), **back webbing** (3 horizontal bands — "webbing").
- **fingerless gloves** (`ped_gloves`): a band on the wrist and hand, fingers bare.
- **duty belt** (`ped_belt`, previously the HAIR material — brown from the hair!): pouches (`ped_pouch`) front and
  sides, **holster** (`ped_holster`) on the outside of the right thigh + a strap to the belt.
- **cargo pockets** (`ped_pants_pocket`): on the outside of each thigh, shifted forward so they don't collide with the
  holster.
- **combat boots** (`ped_shoes_boot`): shaft up to the calf (pants "tucked in") + a heavier top; next to them **low
  boots** (`ped_shoes_low`) — chosen by the outfit.
- **sleeves**: `ped_sleeve_long` (whole arm + cuff) and `ped_sleeve_short` (shoulder frame + half the upper arm + cuff
  above the elbow) plus a **bare arm** (`ped_skin_arm`, always underneath: shoulder sphere + upper arm/forearm/hand) —
  before, the arm existed only as a sleeve, so the "bare" look had nothing to show it with.
- models 000/158/316 rebuilt (7964 tris, was 6348). Preview: `tools/models/render_model.py` (fixed: skips the `Icosphere`
  that the glTF importer creates as a bone shape — previously it counted toward the bounds and the ped model was
  framed as if it were 2 metres tall).

**2. Clothing layers in the renderer.** `models3d_draw.hpp`: `Instance::mOutfit` (bitmask `PedOutfitBits`:
short/bare sleeves, vest, gloves, duty belt, boots, cargo, authored colours) + **8 colour slots** (shirt, pants, skin,
hair, shoes, sleeve, **vest**, **gear**). `models3d_draw.cpp`: `PedSlot` (8 slots; `ped_sleeve_short`→sleeve,
`ped_skin_arm`→skin, `ped_shoes_boot`→shoes, `ped_belt/pouch/holster/gloves`→gear), `PedWears(instance, name)` — the
renderer draws only the layers the outfit wears (no outfit = the previous look: long sleeve + low boots), colour
mute/lift skipped for `kPedAuthoredColours`, `ped_vest`/gear path in the `switch`.

**3. Synchronisation with 2D.** `Source/3D/ped_looks.hpp` (new file): `PortPedLooks::Of(blockBase, remap)` — the outfit
for (body block, look): police (0..3, body 316) = duty belt + boots, army (4) = boots, civilian
"short sleeve"/"tshirt" 20/21 = short sleeve, **player (158, 25)** = full kit + **palette from the render**
(`kPlayerColours`: shirt #D6C7A9, pants #2B2D33, skin #C69E7B, vest #1B1C1F, the rest dark). `frame3d.cpp`:
- `PedSpriteBlockBase(idx)` — body block from the sprite index (0/158/316, like `Char::UpdateAnimState`); `ReadPedLook`
  computes the key with the block (`type<<20 ^ block<<10 ^ palette<<6 ^ remap+1`) and samples **frame 0 of its own
  block**, not sprite 0 of the type (until now every cop took colours from the civilian block, and each block has its
  own remap palette).
- `SamplePedColours` gives 8 slots (vest = shirt×0.45, gear = shoes) and detects **bare arms** (`BandSkinShare` ≥ 0.5
  in the sleeve band → sleeve colour = skin + the `kPedBareArms` bit); the player (look 25) gets the render palette
  instead of a sample (a 16×18 px sprite has no vest/gloves/belt, and the player's T-shirt is black in the sprite).
- log `[render3d] ped look: block … remap … <name>, scale, n/6 colours, outfit 0x…, tex, shirt… vest… gear…`.
- `REG2_3D_TESTPED` takes the outfit/palette from the look table, the block from the model (`ped_000`/`ped_158`/`ped_316`).

**Verified in-game:** the player (TPP, game in the background): vest + straps + khaki short-sleeve + gloves +
belt/holster + cargo + boots (log `block 158 remap 25 player, outfit 0x8000007d`); outfit 0 (Blender render): long
sleeves + low boots + collar + placket. Limitation: the hidden harness doesn't draw NPCs, so the other looks (police
etc.) are still to be checked in the game.

**Remaining:** shorts (look 15/20/26 — there is no `ped_pants_short` layer + bare calves yet), vests/jackets of
various looks (fireman, medic…), a second pass of colours sampling 2D (the bands sometimes read pants as the shirt).

## Turn 224 — the Beamer blueprint, split windscreen, large vehicle glass

**1. Scan: canopy computed from chroma, not brightness.** `tools/cars/spritescan.py` (`_measured_windows`) took a run of
dark rows with the condition `S <= 0.60 * ref`; on a bright reflection (the roof bubble of the Beamer, Minx, Morton,
Maurice, Arachnid, T-Rex) the run broke and the canopy came out too short — **Beamer (5) had 63..85 (50..67% of the
length), while the sprite draws 61..105 (48..83%)**. Now the run follows chroma (`distance > 0.20` from the paint), not
luminance. After the fix (the same 6 cars): Beamer 61..105, Minx 37..84, Morton 53..101, Maurice 42..97, Arachnid
48..93, T-Rex 45..90 — all matching what you see in the art (the bubble sofa reaches almost to the back of the roof).
`parts.panels` is computed from the same scan, so the Beamer's roof/glass panel improved too.

**2. `windscreen_split` — split windscreen (41 of 83 cars).** `tools/cars/spritescan.py`: a new
`_windscreen_split(rows, x0, x1)` — looks in the glass band for a brighter centre column (pillar; ≥ 0.12) or a break
in the glass mask; the result in `parts.cabin["windscreen_split"]`, in the spec `glass.windscreen_split`. `tools/cars/cars.py`
moves it into the spec (`glass`), `tools/models/blender/build_car.py`:
- `add_windscreen_split(points, radius, material=PAINT)` — a thin pillar along the windscreen curve (before "shared
  body details"), outlined with discrete points, so it doesn't "float" over the roof curvature;
- `build_threebox`: pillar from the base of the windscreen to 80% of its length (`ws_glass_end`) — skipped for
  teardrop/bubble (there the glass is a single bubble); `build_onebox`: pillar along `body_top(z)` from `bonnet` to
  `cab_rake * 0.86`.
List: Romero, Wellard, Aniston BD4, G4 Bank Van, Box Car, Box Truck, Bug, Bulwark, Bus, Cop Car, Panto, Fire Truck,
Shark, GT-A1, Garbage Truck, Dementia (Limousine), Stretch/Sports Limousine, Medicar, Benson, Miara, Big Bug, Pickup,
A-Type, Arachnid, Stinger, B-Type, SWAT Van, Michelli Roadster, T-Rex, Train Cab, Trance-Am, Truck Cab SX, Container,
Transporter, U-Jerk Truck, Jagular XK, Furore GT, Hot Dog Dummy 4, Karma Bus.

**3. Large vehicle glass (`build_onebox`) — smaller, in a frame, not on the roof.** Previously the windscreen was a
single sheet from sill to roof and edge to edge (bus, van, APC, buggy, train):
- `body_material`: glass only inside the width (`abs(n.x) < 0.30` — painted A-pillars and rounded corners) and only up
  to `cab_rake * 0.86` (the paint bands under the roof don't stay glass);
- **rear window** by the same rule (`abs(n.x) < 0.30`, `1 - 0.86 * tail_rake <= t <= 1 - 0.02`) — previously
  `abs(n.x) < 0.45` with `t >= 1 - tail_rake - 0.02` painted the corner glass and wrapped the window onto the side
  (bus);
- side band (`band == glass_band`) only on the wall facing sideways (`abs(n.x) > 0.55`) and with **stations at the
  window band boundaries** (`is_window`: 0.05/0.22/0.82/0.93 for "cab", 0.06/0.94 for "full", 0.25/0.75 for "slit") —
  the window edge is a station line instead of the ragged diagonal created by intersecting the band with the cabin
  rake.
Cost: +43 tris per car (284,739 tris on 83 cars, average 3431).

**Verified:** `tools/models/render_model.py` preview: Beamer (sofa at 48..83%), Romero and other threebox cars with the
pillar strips, G4 Bank Van and Bus (glass in frame + pillar, the rear window doesn't wrap onto the side), the van after
the band change. In-game (harness, `REG2_3D_TESTCAR=5 REG2_3D_TESTSKIN=5`): Beamer with its own sprite texture on the
roof, dark sofa in the place the sprite draws it. Full run `build_models.py --only build_car` (specs + 83 GLBs).

**Conclusions from the Beamer blueprint (proportions 42/30/28%, height 1.40 m, chrome, round lamps):** the sprite is
superior — the scan gives 48% bonnet / 37% cabin / 16% rear, and the model mirrors the sprite (otherwise in TPP the
sprite texture wouldn't sit on the roof). So from the blueprint we took primarily the **bubble sofa** (canopy
48..83%), not the proportions; the height stays under the ped limit (`passenger_car_height`: 0.28 with a ped of 0.36 =
the real-life 1.40/1.80 ratio). To consider separately: rims/headlights from `carparts` for "sports".

**Remaining:** the ragged edge of the side band in onebox (van/bus) — it comes from intersecting the `belt..win_top`
band with the sloping cabin roof (`band_levels` clamps levels to the station's `y_top`); to be closed in the next turn.

## Turn 225 — rounded glass, door frames, expanded sprite analyser, NPC textures and animations

**1. Sprite analyser: more measurements (`tools/cars/spritescan.py`, `tools/cars/carparts.py`).**
- `SpriteParts._split_post` (replaces `_windscreen_split`, the bool stays) — besides "there is a pillar" it computes
  **where** and **how wide**: `x` (pillar centre offset in half-widths) and `w` (share of the body width). Two paths:
  a hole in the glass mask (columns without glass in the middle quarter) or a brighter column (threshold 55% between
  glass and pillar). Spec: `glass.windscreen_post = {present, x, w}`; `build_car.py` takes the pillar radius and offset
  from it (`add_windscreen_split`).
- `SpriteParts._glass_band(rows, x0, x1)` — **glass plan**: `half` (widest point of the glass as a share of half the
  body width) and `corner_front` / `corner_rear` (what part of the band length is the corner rounding, i.e. the
  stretch from the end of the band to where the glass reaches 90% of its width). Spec: `glass.windscreen_band` and
  `glass.rear_band`. Median `half` = 0.70, `corner_front` 0.08.
- `tools/cars/carparts.py`: lamps get `shape` (`round` / `bar` / `rect` from bbox fill and proportions) and `fill`; 14 of
  208 lamps are `round` — for them `build_car.add_lamps` places a dome (`lamp_dome`) instead of an outline of a pixel
  dot.

**2. Rounded glass (`tools/models/blender/build_car.py`).** `loft()` and `loft_dome()` now pass the wall's **x** to
`material_of` as well (`material_of(z, y, n, band, x)` — 9 lambdas + inline in the tractor), so glass can be cut out
by position rather than by normal. New `glass_round_allow(half, radius, edge, span)` (quarter circle: at the end of
the band the glass is narrower by `radius`, full width starts `radius` inward) and `glass_band_params`.
`build_threebox`: `screens_glass(x, z, z0, z1, half_frac, corner_f, corner_r)` — glass width = measured `half` × half
the body width, corners rounded by `min(corner·span, 0.22·span, 0.45·half)`; the test by x replaces
`|n.x| < screen_shoulder` (the edge follows the ring line instead of stepping by normals); `build_onebox` analogously
for the windscreen and rear window. Effect: in plan the windows are trapezoids with rounded corners, like in the
sprite (Romero, Bus, Bank Van — `render_model.py` previews).

**3. Doors and the glass on them.** `build_threebox`: loft levels `(belt, belt+sill, roof_rail-rail, roof_rail)` → the
glass band is the middle band; door glass passes `panel_window_ok(z, y, z0, z1, y0, y1, margin, radius)` — a `margin`
frame at both door ends and rounded corners in (z, y). `build_onebox`: the same two frame levels (`band_lo`,
`band_hi`), doors with a frame, the side band only on the wall facing sideways and within the levels; the cabin window
band has a loft station at the end of the rake (`window_edges` from `cab_rake`, the rear quarter 0.82..0.88 instead of
0.93). The glass is now in a frame, split into doors and pillars (instead of a hole from sill to roof).

**4. NPCs — skeleton.** `tools/models/peds.py`: a new **Spine2** bone between Spine and Chest (23 bones); `build_ped.py`
splits the torso into three lofts (Spine / Spine2 / Chest). `models3d_draw.cpp`: bone limit 24 → **32** (`uBones[32]`),
`JointAnim` has a `Spine2` branch (half the twist and lean of the chest — previously the whole back bent at the waist
like a plank).

**5. NPCs — textures (fabric).** A new `uCloth` uniform in the model shader: weave in model space (`sin`×`sin`), grain,
folds (`sin` with modulation) and darkening toward the ground: `albedo *= mix(1, 0.90 * tone * soil, uCloth)` — all
fabric is ~10% darker than the sprite palette, so the white shirt doesn't glow in the sun. `uCloth = 1` for fabric
slots (shirt, pants, sleeve, vest, gear), 0.55 for boots, 0 for skin/hair/eyes. Effect: the player and the test ped in
the game have a visible weave and folds (TPP screenshots).

**6. NPCs — falling and lying poses (`ProneAnim`).** `Instance::mProneDir` (0 = face down, 1 = on the back) and
`mPronePose` (0 = symmetric sprawl, 1 = twisted pose). `models3d_draw.cpp`: `ProneAnim` — arms raised above the head
with elbows out, legs spread, head turned away (as the `+72`, `+80`, `+156`, `+157` sprites draw), folded in as the
fall progresses; shader: `lift = 0.052 * abs(sn)` and the `uProne` angle with the direction sign (previously always
forwards and only face down). `frame3d.cpp`: direction and pose from the ped's **own sprite** (`mTypeSpriteIdx -
block`: 72 = on the back, 80 = face down, 156 = face down twisted, 157 = on the back twisted), and while the game is
still in the fall frames — from `mAnimationState` (`Knocked_Down_Hit_Front_15` → backward, `Hit_Behind_16` → forward);
fall progress from the game's frames (knock-down 8 frames, fall 17), instead of the port's 0.34 s timer.
**Test:** `REG2_3D_TESTPRONE=<fall>[,<0|1 back>[,<0|1 twist>]]` in the harness — screenshots: face down / on the back /
twisted pose match the sprites.

**7. NPCs — animations.** `JointAnim`: longer arm swing in the run (`armSwing × (1+0.40·run)`), the pistol **lowered**
while walking (`carry = 0.16+0.10·amp`, raised only on `attack`; previously the weapon was held at chest height all the
time), forearm less bent with the weapon down, recoil raises the chest more with a two-handed weapon. Test in-game:
`REG2_3D_TESTWALK=1.2 REG2_3D_TESTWEAPON=2 REG2_3D_TESTATTACK=1` (the "aimed" pose).

**Remaining:** the side window band in buses/vans can still have a ragged top edge at the cabin rake (the loft has too
few stations along the rake); the `Spine2` rows in `JumpAnim` are missing (identity); NPC clothes without additional
layers.

## Turn 226 — cigarette smoke in 3D and the smoking pose

**1. Smoke instead of "grey dashes into space".** `ParticleManager::SpawnCigaretteSmokePuff` (states 9 and 10
`Particle_4C`) works through two micro-sprites of `code_obj2`: `mDef112BaseSpriteIdx + 3` (a wisp at the hand) and
`+ 17` (a 2×3 px puff that grows by `kFpPoint04` per tick, ~2.5 cells over its life). In top-down this growth goes
along z, which the 2D image doesn't show (the sprite stays at the smoker's position), so in 3D the same variable
produced a **column of hard little squares flying into the sky**. `frame3d.cpp`: these two frames are drawn as soft
puffs (`AddEffect` slot 0 = procedural smoke, alpha blend), with the **height pinned to the hand**: for each sprite the
starting height is remembered (`CigPuff` 64 slots, validity 150 ms — `SpriteZ` only ever grows upward, so `min` is
enough), and from that height the lift goes 0.30 → 0.62 cells and alpha fades 0.40 → 0.09. Effect: the puff leaves the
hand, rises to head height and fades out.

**2. Smoking pose (animation).** `Char_B4_state::Smoking_35` is frames 53+4..7 (8 frames: hand up, drag in frame 5 —
that's where the game spawns smoke, hand down). `frame3d.cpp` computes `smoke` 0..1 from `mAnimationFrame` and passes
it to `AddPed(..., outfit, smoke)`; `models3d_draw.cpp`: `Instance::mSmoke`, an argument in `BuildBones`/`JointAnim` —
the right hand goes to the mouth (UpperArm roll +0.44, ForeArm X 2.05, wrist 0.30) and the head tilts slightly
(−0.12) for the drag; the left hand and everything else follow the existing cycle. No weapon and no punch — with a
weapon in hand the character doesn't smoke.

**Test:** `REG2_3D_TESTSMOKE=1` — the player lights a cigarette in a loop (the state is forced while drawing, instead
of waiting for the `gRng.get_int(600) < 4` roll). TPP screenshots: hand raised to the mouth + soft smoke above the head,
no column in the sky.

## Turn 227 — van and bus glass, Bug windows, bumper details, gait from game frames, skin

**1. Large vehicle glass (`build_onebox`).** Side windows are now **bands with their own boundaries** (`panes_t`):
`full` = a row of windows with pillars (bus 5, the rest 4) — previously one long window, because the pillars from
`is_window` fell between loft stations; `slit` = one APC window; `cab` = the cabin door window + the rear quarter
(0.82..0.88), and the cabin window starts **after the rake** (`max(0.05, bonnet+0.02, cab_rake)`), because the glass
on the rake followed the rising roof edge and came out ragged (that was the van's "torn" window). The window band has
**three rows** vertically (loft levels `band_lo, band_m1, band_m2, band_hi`) — only then can the corners be rounded
(`panel_window_ok`); the frame is larger: top 26%, bottom 16% of the band (smaller window vertically), and each window
has a frame in z and a margin from the pillars → smaller horizontally. Loft stations inserted at each window's
boundaries (`t0, t0+m, t1−m, t1`) → straight edges. Windscreen and rear window: glass from 6% to 80% of the rake
(paint bands also at the scuttle), width **0.90 × measured `half`**; the split-window pillar runs along the new band
(`ws_t0..ws_t1`).

**2. Bug / Big Bug (`build_beetle`).** The door window is **only in the cabin** (`z_wf ≤ z ≤ z_rb`) — previously it ran
forward past the windscreen along the fender and read as an extra window between the door and the screen. The windows
(front and rear) are cut from the **measured plan** (`glass_band` + `glass_round_allow`) instead of a normal test —
rounded corners, 8% narrower.

**3. Front bumper details (`add_front_bumper_details`, turn 227).** Rubber strip (a dark band across the middle of the
beam), **guards** (two chrome "overriders" on the beam — only passenger cars with a chrome bumper; vans, trucks, tank,
APC don't get them), **indicators** at the ends of the beam. Everything within the beam's outline (doesn't grow the
bounding box, because that's what the sprite is projected onto). Fix along the way: the round lamp dome (`round_lamp`,
turn 225) stuck out 0.02 past the nose of the car and pushed out the bounds — now it sits right at the nose.

**4. Gait from game frames (`frame3d.cpp`).** The leg phase came from distance travelled (`PedGait`, 7.5 rad/cell) — at
slow walking it didn't match the sprite animation (6 frames every 3 ticks in `Char::UpdateAnimState`, 8 in the special
state) and the model "ran on rails". Now for `Walking_0`/`Running_1` phase = `mAnimationFrame / frames · 2π` (+0.9
when running), while amplitude (`swing`) still comes from speed (min 0.30 when walking) — the legs keep the sprite's
rhythm. **Verified:** `REG2_3D_GAITDBG` while walking: `phase 0.90 swing 0.52`.

**5. Skin (`models3d_draw.cpp`).** The same `uCloth` uniform below 0.6 is the skin branch: fine pore grain, folds
(`sin` with modulation) and a slight warm shift; the `skin` slot gets `uCloth = 0.40`.

**6. "Paint only" preview (`REG2_3D_NOPLANTEX=1`).** A model without the projected sprite (only paint from the palette)
reads like a single-colour toy: no stripes, logo, shading or details from the art (on the Bank Van you only see a red
solid with dark glass). Sprite projection stays; the geometry (window frames, bumper, lamps) is underneath in both
modes.

**Regeneration:** all 83 cars (`build_models.py --only build_car`): 309,993 tris, average 3735, max 5166 (car_018) — up
from 284,739 / 3431 / 4874 after adding the window-frame rows and bumper details.

## Turn 228 — glass once more: A-pillar on the Bug, train windows, missing windows from a false measurement

**1. Bug / Big Bug — the door window doesn't reach the windscreen.** The door window was already only in the cabin,
but it started at `z_wf` — exactly where the windscreen ends; on the Beetle bubble the two touched at the dome corner
and read as one window wrapped around the A-pillar ("extra windows between the door and the windscreen"). Now the door
window has its own pillars: `z0 = max(span.z0, z_wf + pillar)`, `z1 = min(span.z1, z_rb − pillar/2)` with
`pillar = max(0.014, 0.055·length)` — there is a paint band between the windscreen and the door window.

**2. The same in three-box cars (coupés, limousines).** The long doors reached the front of the cabin, and the door
window (the `side_glass_band` band) wasn't limited to the side-window zone: `z0 = max(span.z0, roof_front +
flank_pillar)`, `z1 = min(span.z1, (rear_window_base|roof_back) − flank_pillar)` (the zone where `side_window_ok` keeps
ordinary side glass).

**3. Trucks (`build_cabbox`).** The door window ran through the whole door span, including in front of the windscreen's
rear edge — now `z0 ≥ screen_end + 0.05·cab_region`, `z1 ≤ cab_end − 0.02·cab_region`, plus a 14% margin at both ends.

**4. Windowless wagons.** `build_onebox` overwrote `window = "none"` for `boxcar`/`flatbed` with the kind profile
(`train: window "full"`) — Box Car, Train, Train Cab and Train FB had a glass band along the whole body. Now `none` is
set **after** merging the profile.

**5. Windows lost to the "measured" plan.** `_glass_band` computed "width" also for **synthetic** bands (from the game
table, `*_measured = False`) — for the Taxi Xpress it came out as `half = 0.097`, i.e. a windscreen 10% as wide as
half the body: the model had no windscreen at all (likewise 14 other cars: Stretch Limousine, Tanker, Truck Cab, Land
Roamer, Hot Dog Dummy 3, SWAT Van, Tank, Train, Transporter, Wrecki). Now `_glass_band` returns 0 for synthetic bands
and for bands with less than 30% glass — the builder falls back to the normal rule (`|n.x|`), and the Taxi Xpress has
its windscreen again.

**Check of all 83 models** (a script in Blender: "top" vs "side" glass along the car's axis): after the changes 21 cars
have a side window reaching into the windscreen band — 6 are convertibles/sofas (`canopy=True`: Beamer, Minx, Morton,
Maurice, Arachnid, T-Rex) plus 2 trains and the Medicar with a false band cluster in the script; the rest are within
0.01–0.03 and are the corner walls of the windscreen itself (rounded plan, `|n.x| > 0.72`), not separate windows.

**Regeneration:** all 83 cars: 307,321 tris, average 3703, max 5166 (car_018).

## Turn 229 — performance measurement (FPS) and optimisations: water reflection, 2D drawing under the 3D view

Request: "run the game for a test, move the character around, check performance — I want more FPS and smoothness,
check what lowers performance the most" plus further model improvements.

**1. Measurement: `REG2_3D_PROF=1` and `GTA2GL_STATS`.** Two new (and one existing) counters, because "what eats the
frame" had to be measured, not guessed:

- `Source/3D/frame3d.cpp` — `REG2_3D_PROF=1` prints every 120 frames `[prof] period X present Y | passes ...`: the time
  of the whole frame, the whole `PresentTpp`, and each of its passes separately (far shadow, near shadow, lamps,
  reflection, world, models, post, compose). The clock is `SDL_GetTicksNS()` around the pass calls (the cost of the
  draw calls themselves, and on an immediate driver also of rasterisation).
- `port/src/frame_loop.cpp` — `[prof-loop] frame X ms = swap/wait + game draw + logic`: how much of the frame is buffer
  swap with waiting, how much is game drawing (2D + 3D + HUD), how much is the logic step.
- `GTA2GL_STATS=<n>` (already existed) — "gpu wait": the time the CPU waits for the GPU (`glClientWaitSync` in
  `ThrottleFrames`).
- `ApiCommand`: a new `env <name> [<value>]` command — a 3D switch set/cleared while the game is running, so an A/B
  comparison ("with reflection" / "without reflection") can be done in one process, without restarts. `state` also
  reports `fps=` (a counter from `PortFrameLoop::Fps()`).

**2. Frame breakdown in the TPP view (2560×1440, MSAA 4×, vsync off, RX 9070 XT, start of the wil map):**

| item | before | after |
|---|---|---|
| FPS (without measurement flags) | 461–490 | **698** |
| FPS (with `REG2_3D_PROF`) | 461 | 589 |

Frame 2.28 ms → 1.43 ms. Breakdown before: `Game::Draw` 1.00 ms (of which `PresentTpp` 0.90) + `Vid_FlipBuffers`
1.30 ms (gpu wait 1.03) — i.e. **more than half the frame is the second scene pass (water reflection) and the buffer
swap**, not "drawing the map". Measured A/B costs (`env`): disabling water reflection +28% FPS, near shadow (48-cell
cascade) +12%, models +5%, keeping the 2D image under the 3D view +10%, post/shadows/lamps ≈ noise.

**3. Water reflection — three changes (the biggest gain).**
- `PortWorld3D::WaterInView()` (`world3d.cpp`, data: `world3d_capture.hpp` `SetWaterBits`, filled in the bake
  `world3d_bake.cpp`): the reflection is drawn only when there is **water** in view. This couldn't go through the
  screen batch — a batch is one VBO per texture, so its box covers the whole map and the frustum would never cull it;
  instead the bake builds a grid of 4×4-cell blocks with water (64×64 bits), and the frame tests those blocks' boxes as
  conservatively as batch forging (culls only when all 8 vertices are behind one plane).
- `REG2_3D_REFLECTREACH` (default 60 cells): the reflection draws only batches closer than 60 cells (without cut-outs)
  — that mirror is wavy and blurred anyway, and the far half of the city doesn't matter in it. Reflection pass 0.36 →
  0.17 ms.
- Mirror target at **half resolution** (`pass3d.cpp`: `ReflectionWidth/Height`): the water samples it through waves
  and a three-texel blur, so the resolution never shows; FPS 502 → 589.

**4. Drawing 2D under the 3D view.** The game first draws the whole top-down frame (tiles + sprites + 2D effects), and
`PresentTpp` (`Hud::DrawGui`) paints over it completely (compose with blending disabled). `PortFrame3D::SkipsWorld2D()`
(`frame3d.cpp`) → `MapRenderer::Draw` skips drawing tiles in TPP (`REG2_3D_DRAW2D=1` restores it, `Capturing()`
disables skipping during the bake). Sprites still walk the grid, because models are made from them. Gain ~10% FPS.

**5. Models — single-box vehicles (vans, buses, garbage trucks, trains).** `tools/models/blender/build_car.py`:
- **Windscreen not full width.** The glass band measurement (`_glass_band`) for a van/bus is zero (from above the
  windscreen is barely visible, the band from the game table is synthetic) — the "to the end of the wall" rule gave one
  glass sheet from flank to flank with square corners. Now, when there's no measurement, the windscreen gets a pillar
  on each side (`ws_half_frac = 0.82`) and rounded corners (`corner_front 0.28`, `corner_rear 0.22`), and the glass
  itself doesn't run along the whole rake (0.10–0.74 of the rake instead of 0.06–0.80).
- **Side windows vs doors.** Window panels were computed from the car's length (5 windows on a bus) and went into the
  doors; the doors have their own glass, so their span took half a panel and uneven scraps remained (bus: 5 patches of
  different sizes). Now `gaps_between_doors` cuts the door openings of that side out of each flank, and `split_windows`
  divides the rest into windows no wider than 0.176 of the length with a pillar between them; `window_span/is_window`
  are side-dependent. Van: its "cabin window" is now simply the door span (previously a 1% offset gave a vertical glass
  sliver by the door), and the rear-quarter window is 10% wide (6% vanished in the frame and rounding).
- **Frames and corner radius scale with the panel** (`pane_frame`): a fixed margin ate most of the bus's short window,
  and a radius of 55% of the band height cut off the top and bottom rows of walls — the window came out in three
  uneven pieces. Loft stations get lines at the frame edge **and** at the start of the corner radius, so the window
  outline is a mesh line rather than a random wall boundary.
- **Jump (`JumpAnim`).** `Spine2` gets half of `Spine`'s bend (`-0.06·rise`) — as in walking, instead of a double bend
  at the waist (entry `t225-jump-spine2`).

**Regeneration:** all 92 models: 341,355 tris (cars 310,205, avg. 3737, max 5306 `car_011`); in-game
`[models3d] 92 models, 341355 triangles, 0 failed`.

**Measurements after the changes** (same point, 84.5/243.4 and 159.5/139.5, TPP): 693–942 FPS in motion, 2D top-down
1368 FPS. Note: with vsync enabled (default `port_vsync=1`) the game sits at the monitor's refresh rate — the gain is
headroom and smoothness in heavier scenes (night, lamps, lots of cars).

## Turn 230 — speed-dependent gait, smooth transition into a run, more NPC bones (27)

Request: "fix the walking animations so they depend on speed and transition smoothly into a run, add more bones to npc".

**1. How much these characters actually move (measurement, `REG2_3D_GAITDBG=1`).** The log got a speed (`speed`,
cells/s) and a run share. Distribution from the street: **0.47** (slow walk, 1425 samples), **0.94** (walk, 278) and
**1.89** (run, 57) — exactly 1, 2 and 4 sixty-fourths of a cell per logic tick (30 Hz), because that's how the game
computes position. The earlier "run" threshold (0.45–0.95 from `amp` computed from speed 0.25–1.6) therefore hit the
middle of a walk: a character at 0.94 already had half of the run pose, and at 1.89 it was "full run" only because
`amp` saturated.

**2. Gait from speed, not from sprite frames (`frame3d.cpp`, `PedGait`).** Previously the phase came from the sprite's
animation frames (6 frames every 3 ticks when walking, 8 every 2 when running) — the step was synchronised with the
sprite, but the **cadence was constant** regardless of how fast the character actually walks, so at slower movement
the feet slid along the ground. Now:
- speed from distance travelled, smoothed (`Clamp01(dt·10)` — at 1000 fps and 1/64-cell quantisation the raw speed
  jumps 0 ↔ 1),
- `swing` (step length): 0 at 0.10 cells/s → 1 at 0.94,
- `run`: smoothstep 0.94 → 1.80 (full run at 1.89),
- **phase from distance travelled**: `phase += distance / step · 2π`, step = 0.30 + (0.56−0.30)·`swing` +
  (1.00−0.56)·`run` cells per cycle. 0.56 is a walk of 0.94 cells/s at 1.67 cycles/s (6 frames every 3 ticks), 1.00 is
  a run of 1.89 at 1.89 cycles/s (8 frames every 2 ticks) — the feet cover the ground they're drawn over.
- A character standing in the `Walking_0` state (wall, turning in place) stays standing: `swing` = 0.

**3. Smooth transition into a run (`models3d_draw.cpp`).** `JointAnim` got `run` as a **separate** parameter (previously
derived from `amp` with a hard 0.45 threshold and a line) and both are clamped; `Instance::mWalkRun` + last argument
`AddPed(..., walkRun)`. The pose is interpolated: swing 0.56 + 0.16·`run`, knees +0.30·`run`, arms 0.40·(1+0.4·`run`),
elbow raised in the run (+0.55·`run`), and torso lean spread over `Pelvis`/`Spine`/`Spine2`/`Spine3`/`Chest` (sums
unchanged: 0.09·`amp` + 0.45·`run` = ~19° in the run).

**4. More bones: 23 → 27 (`tools/models/peds.py`, `tools/models/blender/build_ped.py`).** Rest pose of all old bones unchanged (the
shifted offsets sum to the same coordinates, so the geometry stands where it stood):
- **`Spine3`** between `Spine2` and `Chest`: the torso is split into four lofts (the upper part of the old `Spine2`
  goes on `Spine3`); `Spine3` takes 1/3 of the torso twist/lean — in `JointAnim`, `JumpAnim` and `ProneAnim`,
- **`Hip.L` / `Hip.R`** between `Pelvis` and `Thigh`: the thigh's top ring goes on `Hip`; when walking, the leg swing
  is split 0.70 `Hip` / 0.30 `Thigh` (+ leg spread in `run`), in the jump and lying too,
- **`Neck2`** above `Neck`: the neck's top ring; 2/3 of the neck's bend on `Neck`, 1/3 on `Neck2`.
The shader takes `uBones[32]`, so 27 fits with room to spare; the GLB has 27 joints (`skins[0].joints`), peds: 8112
tris (+92 for the rings).

**5. Verification.** Game: `[models3d] 92 models, 341631 triangles, 0 failed`; gait log: 0.47 → `swing 0.44 run 0.00`,
0.94 → `1.00 / 0.00`, 1.89 → `1.00 / 1.00`. Test poses (`REG2_3D_TESTWALK=<phase>,<run>`) for 0 / 0.5 / 1: walk,
intermediate pose (shorter swing, half-bent elbows) and run (lean, high knee, bent elbows). The player in TPP walks in
step (cadence 1.68 cycles/s, no sliding).

## Turn 231 — cabin fused with the body, glass as separate panels, metallic paint

At the start: the car model looked like two solids placed one on top of the other (the cabin 14% narrower than the body,
with a ledge all around), glass was cut out of the cabin mesh with a vertex test (with sparse loft rings this gave a
triangle fan on the A-pillars), and the windows of adjacent doors overlapped (double glass on one door).

**1. `greenhouse_section` + `loft(..., section_of=)` (`tools/models/blender/build_car.py`).** The cabin no longer has its own
vertical flank: its cross-section starts at the **body roof edge** (`tub_half(z) · tub_top_scale`, height
`tub_h(z) − TUB_CROWN·(tub_h(z) − base)` minus 1.2 cm clearance under the surface) and narrows toward the roof along a
`cos^0.85` curve. The cabin wall is therefore an extension of the body's shoulder line — no ledge, no "two blocks".
`cabin_width` is computed from this edge, so the mirrors, belt strip, window sill and antenna sit on the new, wider
base. Sloping bodies (van/bus) got the same in `build_onebox` (`add_side_glass_panel`).

**2. Glass as separate panels (`add_side_glass_panel`, `add_screen_glass_panel`, `add_glass_panel`).** Everything that
is glass is now a standalone panel lying on the body surface: a mesh sampled along its own outline (columns dense in
the corner arc, rows = the **wall's own vertices** in the band, raised 2.2 mm along the normal). `wall_polyline` takes
the cross-section from an interpolation of two neighbouring loft rings (not from a section recomputed from averaged
stations — that few-millimetre difference was the bright streak where the body poked through the glass). Versions:
`build_threebox` (front/rear screens + door glass with `car_glass_door_<n>` materials + quarter windows between
pillars) and `build_onebox` (window panels from `panes_side`, screens from `ws_t0..ws_t1`). `build_glass_panels`
returns PAINT with `cabin_material`/`body_material`, and the loft no longer needs 5 band rows or outline stations →
the cars got lighter (376k → 322k tris).

**3. Corners.** `pane_frame`: frame `max(0.010, 0.016·length)` and radius ~0.12–0.16 of the band height (a radius near
half the band turned the window into a lens, and too large relative to the frame — a "stick" rounded only at the end).

**4. Double glass per door.** The door spans from the game table overlap by a few centimetres (cop car: 0.0703 vs
0.1172), so each door carried glass through its whole band — two windows per door. `door_window_bounds` trims each
door's window at the pillar it shares with its neighbour (`(b.z0 + min(a.z1, b.z1)) / 2 ± 0.022·length`).

**5. Metallic paint (`models3d_draw.cpp`).** `uMetal` (0..1) on the car's painted panels: environment reflection (sky
above the horizon / road fabric below it) tinted with the paint colour, Fresnel, sun glint; `spec 0.34`, `shininess 64`
for paint; A/B `REG2_3D_NOMETAL`.
**6. Details.** `add_wipers`, `add_door_seams` (threebox, 6 steps, 0.8 mm above the surface — removed in vans/buses,
there they looked like cracks), `add_mud_flaps`, `add_aerial`, `add_flank_details` (emblems from the parts map).

**7. Character textures (`models3d_draw.cpp`).** The `uCloth` value now splits into ranges: ≥0.6 fabric (weave, cells,
folds, **panel** slightly different from its neighbour, **seams** at the hem and collar), 0.30–0.6 skin (pores, folds, veins, warm
tint), <0.30 **hair** (strands + tufts, lighter at the top). The hair slot (3) gets `cloth = 0.22`.

**8. Camera (`frame3d.cpp`, `twin_stick.cpp`, `models3d_draw.cpp`).**
- `sViewYaw/sViewPitch` smoothed to `sYaw/sPitch` (τ = 75 ms, `1−exp(−dt/τ)`), `CameraYaw()` returns the smoothed
  value, so the crosshair and the key frame match the image; API (`sApiCamera`), audit and a jump > 0.6 rad snap.
- On foot the body turns toward the **direction of movement** (`facing = moving ? move : tppFacing`), so the mouse orbits the camera
  around the character while walking (the character does not turn with the camera); when standing — still facing the camera.
- The character **fades out smoothly near the camera** (`kNearFadeStart 0.22 … kNearFadeEnd 0.86` in the colour pass, the shadow
  remains), instead of filling the screen with an opaque block.

**9. Cleanup.** Removed: `dumped/`, `fastlane/`, `docs/images` (23 MB), `tools/__pycache__`,
`assets/specs/cars/{peds,sections_prior.json}`. `3rdParty/` (856 MB, including 423 MB MSVC6 from the reccmp toolchain)
stays — it is build infrastructure, not runtime; up to the owner's decision.

**Verification.** Models 92, 353,213 tri (cars 83 × 321,787, avg 3877, max 5628); previews: cop 012 (split screen,
2 panels for 2 doors, no streaks), taxi 056, van 068, bus 011, sedan 000, Stinger 046, fastback 070. In game: TPP on
the street, FPS 530–750, character visible and fading out at dist 0.7, metallic paint, character textures with detail.

## Turn 231b — van/bus windows: panel boundary at the roof edge

Report: in the van the rear window is jagged ("X"). Cause: the screen glass panels (`add_screen_glass_panel`) computed the
width from the plan (`body_half_at` = `half_width_at(z)`), while the van/bus body narrows at the nose and tail
(`rear_taper`), so the panel went past the roof edge; `wall_y_at` then read outside the polyline and the rows dropped to
the bottom of the section — the window folded onto itself. Fix: `allow` clipped to its own roof edge
(`wall_polyline(...)[-2][0]`, in `add_screen_glass_panel`) and `wall_y_at` clips x to the same boundary.
All 92 models rebuilt (352,049 tri), van 068 rear: clean rectangular window; in game `0 failed`.

## Branch `edge`: upstream main (its renderer) + our TPP only

Worktree `../reG2 3D edge` (branch `edge`) = merge of upstream `a8b995b35` with our 3D commit (`46bcb17df`). Following the
assumption "we do only 3D", **the top-down renderer stays from master**: in `gl_renderer.cpp`/`gl_renderer.hpp`/
`renderer.hpp`/`gbh_api.cpp` the upstream side was taken, and nothing of our top-down hooks was left
(`carLift`, `SCENE_CORE` in the 2D shader, `mWater`, `uWaterTile/uTime/uShapeView`, the `lit` lowering in gbh_api —
all removed). `gl_renderer.hpp` only got 4 bridges that our 3D pass requires:
`Funcs()`, `BindSceneTarget()`, `InvalidateState()`, `FlushPending()`.
`port/CMakeLists.txt`: source list = upstream + our `src/testapi.cpp`.

It builds (`build-edge-linux`, `sh tools/build3d.sh --build-dir ... --cmake-dir ...`) and **TPP works**.

**What was broken:** `PortPass3D::SetRenderer(this)` stood in `GLRenderer::BeginScene()` — and that is a function from the
upstream file, which we took entirely from upstream under "3D only". Without that call the 3D pass never got the
renderer pointer (`PortPass3D::Renderer()` == null), so `Ensure()` was not called, `world 0, pass 0`
(`[render3d] view: ... world 0, pass 0`), the world was not baked, and `PresentTpp` returned early `return`:
`[prof-loop] frame 0.13 ms`, ~7500 fps, empty screen. The second lost hook: `PortPass3D::DumpFullFrame(...)` in
`GLRenderer::EndScene()` — without it the API `shot` (and `REG2_3D_FULLSHOT`) hung, because the frame was never captured.

**Fix (2 lines in `gl_renderer.cpp`, `f3b63320f`):** `PortPass3D::SetRenderer(this)` in `BeginScene()` and
`PortPass3D::DumpFullFrame(this, mFbo, mTargetW, mTargetH)` after `Flush()` in `EndScene()`. Both are exclusively TPP hooks —
the top-down renderer stays from master.

**Test (build-edge-linux):** world baked (`280756 triangles, 819 tiles`), TPP 244-793 fps, player visible from
behind with a shadow, walking with the key works, `view 2d` switches to master's top-down (sprites, 760 fps) and returns to
TPP. The API `shot` writes a PNG.

## Turn 232 — windscreen: columns along the roof crown; `edge` is the default branch

Report: "the van windows were not fixed" (screenshot: van from the front, windscreen with a black "X"/sight).
The cause was not the one from turn 231b (`allow` clipping): `add_screen_glass_panel` took the panel's **columns** from one
section in the middle of the window (`breaks` from `wall_polyline(mid)`). At the nose of the van/bus (one box) this section has a roof
vertex only at the edge (`x ≈ 0.278`) and nothing closer to the middle, while `mid_allow ≈ 0.22` — so `breaks` came out **empty** and
the panel had two columns: `±allow` and a straight chord between them. That chord lies *under* the body's roof crown
(the middle of the roof is ~8 mm higher than the edge), and there is no vertex in the middle of the panel — body paint came out
through the window as two wedges ("X"). All vans/buses of this family looked the same (068, 052, 053, 062, ...).

**Fix (`tools/models/blender/build_car.py`, `add_screen_glass_panel`):**
- **columns** collected from *all* rows of the panel and kept as **fractions** of the window half-width
  (`shares = {0.34, 0.67, 1.0} ∪ {x/allow}`), so every row has the same number of columns and the middle column (`x = 0`)
  runs along the roof crown; the halves (0.34, 0.67) are there because the body's roof facet is a twisted quad
  (the edge drops faster than the crown) and a single bilinear plane ends up under its diagonal;
- **rows** at the loft's stations inside the window (`zs` = fixed fractions + `st[0]` from `stations`), not only at 9 fixed
  fractions: the rake bends at every station and a row passing through it is a chord under the body surface.

**Verification.** Ray test (cast along the view axis, `paint` before `glass`): van 068 — 0 cells (was ~1000);
before/after on all 83 cars: 45 better, 5 minimally worse (≈6 cells, rounding), 7 unchanged; what
remained is the **pillar splitting the window** (`add_windscreen_split`, paint intentionally before glass) and the cowl. Previews:
068 (van), 052 (SWAT van), 011 (bus), 012 (cop), 008 (bug), 070 (fastback), 001 (Wellard) — clean, rounded,
with wipers. In game: 053 (split screen) and 068 from the front — no "X". Models 92 / 383,011 tri (cars 351,585, avg 4236).

**Branch `edge` is now the default.** There is no longer a single worktree in the repo: `reG2-3D` stands on `main` = former `edge`
(upstream main with its renderer + our TPP only), and the former v0.10.0 line (with our 2D renderer and top-down
shader) is archived as branch **`v010-3d`**. `build-3d-linux/reg2` is rebuilt from the new `main`
(the same sources as `build-edge-linux`, differing only in the date in the log). The `../reG2 3D edge` directory was removed
(`git worktree remove`), assets and tools moved to `main` in commit `533a1b78d`.

## Turn 233 — dropped frames: the car texture reloaded every frame; folder cleanup; no git

**Report:** "gta in 3d drops frames terribly". Measured — and it was not the shaders that were to blame.

**Measuring.** A new switch `REG2_3D_FRAMELOG=<file>` (in `frame3d.cpp`) appeared: one line per frame with the frame time,
the time of all of `PresentTpp`, the time of each pass (`far shadow`, `near shadow`, `lamp shadows`, `reflection`, `world`,
`models`, `post`, `compose`) as well as the instance count, the number of sprite texture reloads and the time of the "plan" step in
`models3d_draw.cpp`. The average from `[prof]` (120 frames) loses exactly what the player feels — individual frames.

**Cause.** With water in view and two cars on screen: `models` 19–22 ms and `reflection` 5–6 ms per
frame, on average 8 texture reloads per frame (75–95 fps instead of ~650). `CarTextureTier` in `models3d_draw.cpp`
picks the car texture scale (2/4/8x) from the texel demand in screen pixels — and `exact` was computed from the
`viewportH` of the **current target**. The water reflection pass (`BeginReflection`) draws the same models into a smaller target
(`sReflectionW/H`) with a mirrored camera, so in that pass `viewportH` and distances differ. Both passes are "colour"
(`colorPass`), so both made the scale decision: the main one set 8, the reflection switched it to 4, next frame the other
way round — hysteresis had no chance to work, because `exact` jumped between two extremes. Every scale change means
`UploadSpriteTextures`: deleting the textures, Lanczos resample on the CPU (62x64 → 8x = ~2 ms per car) and upload with
mipmaps — 8 times per frame.

**Fix.** The car texture scale decision is made only in the main colour pass
(`planTiers = colorPass && sPlanTexture && !PortPass3D::ReflectionClipOn()`); the reflection uses the one that is already there.
Change: f50 1.39 ms, p99 2.13 ms, >5 ms: 12 frames out of 47,856 (there were ~14% of frames over 8 ms), the same scene: **661 fps**
instead of 75–95. `[cartex]` now shows changes 0→2→4→8 in one direction, not 4↔8 every frame.

What remains (it is not "dropped frames"): the `far shadow` overrun when moving to the next 4-cell box
(1.2–2.2 ms, ~45 times per 20 s of walking), the first upload of a new car (once per car) and ~12 frames > 5 ms out of 48 thousand
(away from 3D: 2D game / logic). `near shadow` 0.2 ms, `reflection` 0.16 ms, `world` 0.2 ms, `models` 0.18 ms —
on the RX 9070 XT the GPU is not the bottleneck.

**The port does not write to `GTA2 DATA/`.** `reG2-3d.log` opened in the current directory — and the port changes into the data folder
(`fopen("reG2-3d.log")` landed in `GTA2 DATA`). Now the log goes next to the binary (`SDL_GetBasePath()`), with a fallback to
`$TMPDIR`. The build also stopped copying assets to `GTA2 DATA/addons` (`port/cmake3d.cmake`: only
`<runtime>/assets` remains). Verified: after starting from `GTA2 DATA` only `gta2_registry.ini` and saves
written by the engine itself appear there.

**Cleanup of the main folder.** Two things remain: `reG2-3D/` (code) and `GTA2 DATA/` (data). Removed: `_archive/`
(1 GB), `reG2/` (old upstream copy), `build-3d-linux*`, `build-edge-linux*` (old edge branch build), both
map editors, the `Original` symlink, `.github`. `tools/build3d.sh` now sets up the runtime in `reG2-3D/build` and the CMake tree
in `reG2-3D/build-cmake` (verified from scratch: 9 s on 32 cores, `reg2` + assets in `build/`). `.git` removed —
we work on a plain folder (commit history was lost together with `.git`); `tools/repo/sync_upstream.py` /
`docs-3d/UPSTREAM-DIFF.md` describe the state as of before git was removed.

## Turn 234 — the top-down view has shaders again (sun, shadow, street lamps, water); sync without git

**Report:** "in this version the top-down view has no shaders, including shadows, hook it back up to the renderer".

**What it was.** After merging the `edge` line (upstream `a8b995b35` + our TPP only) the 2D renderer is **upstream** and its
shaders (scene programs `kSceneFaithful`/`kSceneEnhanced`/…, `AddLight`, `LightSum`, AO, soft shadows) are alive, but
our shared core (`PortScene::WithCore`, `SCENE_CORE`) was not hooked into them, and `PortFrame3D::TopDownLighting()`
(the function stayed in `frame3d.cpp`) was not called anywhere. Effect: top-down drew flat, without sun, without a shadow
map and without water — exactly what was deliberately left out in the `edge` version ("the top-down renderer stays from master").

**What was restored (our hooks in upstream files, on the new structure):**
* `gl_renderer.cpp`, `kSceneFS`: the `SCENE_CORE` marker (the core inserts `PortScene::WithCore` in
  `CompileSceneProgram`), surface normal from `vFace`/`cross(dFdx,dFdy)` (also set in `gFacetNormal`, from which
  the core takes the plane for the shadow bias), `SceneSunTerm` — `oColor.rgb *= uSunColour * shape` (only `uModern > 0.5`,
  i.e. in classic mode top-down stays flat as in the original), `SceneLampShadow` in `AddLight` (each
  street lamp's shadow from its own map), `SceneWater` + `SceneSpecular` for water tiles;
* `gl_renderer.cpp`: `PortPass3D::LookUpLight`/`UploadLight` for every scene program (the same uniform block as
  the 3D pass), the core's textures on this scene's units: 1 = sun map, 4 = lamp atlas, 8 = water ripple map
  (7 and 9 — near cascade and reflection — belong to 3D and are not hooked here); `uTime` (wave clock), `uWaterTile` per draw
  from the new state flag `RS_WATER` (`renderer.hpp`), `BeginScene` calls `PortFrame3D::TopDownLighting()` and after it
  restores the state (no depth test/culling, `BindTarget`);
* `gbh_api.cpp`: `RS_WATER` for textures from the water list (`PortWorld3D::IsWaterTexture`, the list refreshed every frame), and
  the **`lit` path also at full ambient** when `mPerPixelLighting` is on — by day the game's ambient is 255
  and `lit` switched off, so sun and shadow were not counted at all from sunrise to sunset (this was the bug from turn 155).

**Verification.** Log: `[render3d] water: 12 tile textures, 4942 cells`, no shader compilation errors. Top-down
screenshots: 20:32 and 19:4x — a clear building shadow at the junction and lamp pools; 12:46 — bright, natural;
`REG2_3D_WATERDBG=1` confirms `RS_WATER` on water quads (7,750 tiles within a few seconds at the docks), teal
water with Fresnel. 2D ~870 fps, TPP ~610 fps (hidden, 2560x1440).

**Sync without git (`tools/repo/sync_upstream.py` rewritten).** The tree no longer has `.git`, so the script works on files:
it clones both upstreams into a temporary directory and compares — identical files (1,079), changed only by
upstream (2), new in upstream (0) and **conflicts** (32 = files from the `OURS` list in `docs-3d/UPSTREAM-DIFF.md`, never
overwritten; `--apply` writes `*.upstream` next to them for manual merging). `gta2_re` is only reported (308 paths
differ, 7 only there). State today: our tree == reG2 `main` `a8b995b35` except our 32 files; `gta2_re` `master`
`690da97ac` is older and is not merged.

**Turn 234b — car shadow on its own bodywork (top-down).** Report with a screenshot: on car sprites there are
dark patches cast by the cars themselves. Cause known from turn 159: the car model in the shadow map stands above the car sprite,
so the shadow query taken at the sprite's feet hit the bodywork. After merging `edge` (upstream renderer)
the query lift disappeared: `RVertex::carLift`, the `aCarLift` attribute and the `vCarLift` uniform in the shader.
Restored on the new structure: `RVertex::carLift` (`renderer.hpp`), attribute 11 in `kSceneVS` → `vCarLift` in
`kSceneFS`, in `SceneSunTerm(wn, vWorld + vec3(0,0,vCarLift), …)` (only the sun/moon shadow is lifted — light,
lamps, ambient and AO are counted normally), and in `gbh_api.cpp` `RenderVerts` takes
`PortTdSprites::TakeCarSpriteShadowLift()` (the game's soft shadow quad — `softShadow` — does not take the value, so it
lands on the car sprite). Verified in game (top-down, 15:04): cars have clean bodywork and each shadow lies on the
road next to them; TPP unchanged.

**Turn 235 — car models: elements on the bodywork, own bumper material, paint on the sides, car preview under the crosshair.**

* **Schmidt "moustache" and other floating plates (`tools/models/blender/build_car.py`, `add_flank_details`).** Decoration plates
  took `rec.w`/`rec.h` (fraction of the sprite's width/length) from the parts map and made a `box` of length
  `w * length * 1.6` out of them: a vent record with `w = 0.417` (42% of width) gave a 55 cm plate on the 83-centimetre
  Schmidt, sticking 8 cm past the nose and hanging in the air at the ends (the bodywork narrows toward the front).
  Now: stretched records (aspect > 3) are skipped — those are lines/seams that the plan texture paints — and a badge
  gets `add_flank_badge`, i.e. a thin plate *following the flank* (x computed by `flank(z, y)` at 3 points along the
  length and 2 heights), so it adheres along the whole length and never sticks out. This improved 4 models
  (033, 036, 052, 083), including the police van 052 (plate 99 cm past the nose) and 083 (74 cm behind the tail).
* **Geometry audit: `tools/audit/audit_car_models.py`.** Reads every `assets/models/cars/*.glb` without Blender (numpy),
  computes the `car_paint` outline and lists parts protruding beyond it with margins (side 3 cm, front/rear 6 cm, top
  23 cm — antennas, bottom 12 cm — chassis frames). After the fix: 9/83 models with "overhang", all of it structural
  (wagon frames 006/059–061, tanker shafts 055/065/066, tractor fenders 063/064) — the list is the baseline.
  Rebuild of all models: 83 × `build_car.py` (xargs -P 12, ~6 s), then `build3d.sh --target reg2_assets`.
* **Own bumper material and texture.** The sprite never drew the front of the bumper (top view), so its
  plan stretched onto the beam was a smear of a few texels. New material `car_bumper` (`MATERIALS` in the builder;
  `BUMPER`) for the bumper beam and rubber strip (chrome beams stay `car_chrome` — `bumper_finish(rec)`), with
  its own uv per island (`u` along the beam, `v` from bottom to top, 0..1 per beam). The texture is ours:
  `tools/atlas/detail_textures.py` writes `assets/atlases/details.rgba` (128×64: ribs along the beam, channel at
  mid-height, grain, darker underside). Renderer (`models3d_draw.cpp`): `sDetailTex` loaded alongside the sheets
  (`[render3d] detail … details.rgba: 128x64`), uniforms `uBumper`/`uDetail` (unit 5), in the FS a separate branch
  sampling `uDetail` by `vUv` (no plan and no rim strips), `CarSlot` → dark slot, `spec 0.26 / shininess 36`.
  When the texture is missing, `uBumper` = 0 and the beam falls back to the plan.
* **Paint on the sides without rim strips.** For cars where `FindSpriteRim` gave no strips (`uRimOn` = 0), the whole side read
  the sprite's plan — i.e. the stretched roof (in the police car screenshot the side was a blurred blot). In the FS: when
  `rimUv.z < 0.5` and the normal is not "up" (`|n.y| < 0.55`), and `uPaint` is known, the side/front reads the
  `uPaint` paint with an 18% admixture of the sprite instead of the plan.
* **TPP HUD: car sprite under the crosshair, above the radar.** `frame3d.cpp`: every car registered in TPP goes
  onto the `AimCar` list (sprite, palette, position, angle, model box in level axes — from `mMin/mMax` after the
  glTF→level rotation), and `ResolveAimedCar(camera)` after setting the camera casts a ray at the centre of the screen (where the game
  draws the crosshair) and picks the nearest hit within a radius of 28 tiles. `PortFrame3D::TppAimedCarSprite` →
  new `Source/3D/tpphud.cpp` (`PortTppHud::DrawAimedCar`, called from `Hud::DrawGui` after the minimap): the sprite is drawn by
  `PortMinimap::DrawHudSprite` (split out of `DrawSprite`) above the radar, height 56 px HUD, width no greater
  than the radar; no radar/too little room — nothing. `REG2_3D_AIMDBG=1` logs hits and the car list (`[aimdbg] …`).
  Verified in game: above the radar appears the sprite of exactly the car the crosshair points at (white van,
  green truck, red van, police, pick-up).

**Backlog (reported, to be done after this turn):** in TPP day/night lights "jump" while moving —
the game loads them too late (to check: the range/margin of street lamps in the light pass and `UpdateLighting` in `frame3d.cpp`).

**Turn 236 — lights in models, light budget in TPP, paint without classification, second pass over geometry.**

* **Lamps in models glow like in sprites.** The game keeps the lamp state in `Car::mDamagedAreas` (sprite delta bits:
  `FrontRightHeadlight_6` / `FrontLeftHeadlight_23` = headlights on, `BackRightBrakeLight_5` /
  `BackLeftBrakeLight_22` = brake; damage zeroes the bit). `frame3d.cpp` reads them when registering the car and passes them
  to `AddCar(..., lampFront, lampRear)` → `Instance::mLampFront/mLampRear`. In `models3d_draw.cpp` the material
  `car_lamp` gets `uGlow` = front × 0.85 (warm white 1.0/0.93/0.76), `car_lamp_rear` = rear × 0.95 (red
  1.0/0.16/0.09) — the same `uGlow` that the beacons and the handset already glow with, so no shader change.
  While at it, the inverted semantics of `uLampBroken` was fixed: it used to be "bit set = lamp broken", while the bit means
  "the lamp is lit", i.e. every car with lights on had dimmed lenses. Now a broken lamp is the
  corner damage bit (`BottomRightDamage_2`/`BottomLeftDamage_3` front, `TopLeftDamage_0`/`TopRightDamage_1`
  rear) — then the lens stays dark. Verified at night (22:00): the taxi next to the player has a white glowing front lens,
  the HUD shows its sprite.
* **Lights no longer "jump" (budget and selection stickiness).** `GatherFrameLights` picked the best 128 lights
  out of hundreds within a radius of 220 tiles; on a dense night street the boundary fell ~20 tiles from the player, so street lamps
  dropped in and out of the list at every step (their light pools lit up and went out). Raised to 256
  (`kMaxDynLights` in `shader_common.cpp`, `kMaxDynamicLights` in `pass3d.cpp`, `kFrameLights` in `frame3d.cpp`) and
  stronger stickiness: a light held in the previous frame gets ×1.60 (was ×1.25), matching radius 3 tiles
  (was 2). A new switch `REG2_3D_LIGHTCOUNT=<n>` lets you measure the cost (night A/B: 128 → 152 fps, 256 → 150 fps,
  i.e. practically free; the slower night frames are the lighting itself, not the number of lights).
* **Paint on panels when sprite classification fails.** The paint analysis (`AnalyzeCarSpritePaint`) produces a
  class map (R glass, G paint); for a sprite that could not be separated (alpha 0 in the map), the panel read the
  raw, upscaled sprite. In `kSceneFS` (model) a fallback was added: without a class map a pixel counts as paint
  when its luminance is within 0.60–1.70 of the `uPaint` luminance; paint is mixed more strongly (0.90 instead of 0.85).
* **Second pass over geometry (`tools/audit/audit_car_models.py`).** New modes: `--seams` (boundary and
  overlapping edges, after welding vertices) and `--slivers` (needle triangles: area / longest edge² < 0.02).
  Results on 83 models (350,793 tri): degenerate 0, flipped windings 1,091 (about 13/model — harmless,
  the shader flips the normal toward the eye), boundary edges 49,351 (this is structural: panels end at the window,
  door and fender openings, which are closed by windows and doors), needles: most in windows (up to 478 in car_086) and bodywork
  (up to ~150). `car_bumper` is closed (0 open edges). Nothing was changed in geometry this turn —
  it is a baseline for further work; candidates: needles in windows (`add_glass_panel`/`add_screen_glass_panel`) and small
  attachments on the bodywork.

**Turn 237 — clouds at night, pause panel, sill instead of a bar across the doors, asset cleanup.**

* **Clouds in the sky at night (`pass3d.cpp`, `kSkyFS`).** The cloud layer had a constant `sunLit = vec3(0.88) + uSunColour * 0.72`:
  with the sun off (or with the moon as `uSunColour`) the clouds stayed white over the night city. Added
  `day = clamp(dot(uSunColour, luma) * 1.6, 0, 1)` — `sunLit = vec3(0.88) * day + uSunColour * 0.72`, so the cloud
  darkens with sunset and at night is only a darker silhouette against the sky.
* **Pause panel (`port/src/menu.cpp`, `PortMenu::Draw`).** The black board went from `kGamePanelTop` (80 in the
  640×480 layout) past the bottom of the list (`hintsY + 30`), i.e. always a large block. In game the panel now hugs the page:
  `ListTop() - kLineStep + 6` at the top and `layout.mBottom + 8` at the bottom (mBottom is already the max of the last row
  and two help lines). Frontend panels unchanged.
* **Doors: "bar across the whole length" (`tools/models/blender/build_car.py`, `build_threebox`).** The rocker strip
  (`add_rocker_strip`) in three-box cars was at height `base + (belt - base) * 0.20` (a fifth of the side
  height — it ran like a crossbar across the doors) and had 8% height. Lowered to the sill: `* 0.045` and thickness `* 0.035`,
  as in single-box cars. 83 models rebuilt.
* **Assets — what was unnecessary.** `assets/atlases/car.rgba` (3.2 MB) and `ped.rgba` (1.4 MB) are sprite sheets
  loaded by the old fallback (`hasSheet`), which never works for cars (`mHasCarColours`) or pedestrians
  (`mHasColours`): both read their own sprite texture from the game. Verified without them (the game runs, draws pedestrians and cars
  correctly, the log has only `veg.rgba` and `details.rgba`). Removed: `car.rgba`, `ped.rgba`, `veg.png`
  (preview), `assets/player-atlas/` (472 KB, nothing reads it). `veg.rgba` (tree leaves) and `details.rgba`
  (bumpers) stay. `assets/specs/` stays as data for rebuilding models (it is not copied to runtime).
  After cleanup: `assets` = 16.4 MB (was ~21 MB), runtime `build/assets` = only `models/` + `atlases/`.

**To do from the turn 237 list (not reached this turn):** camera rotation around a standing character (San Andreas),
registration of posts/glows from the object pool in TPP beyond the sprite range (night "jumping in" of street lamps), rounded
edges of front/rear windows in all cars, a traffic light model (red/green above the lane)
instead of sprites, further shader optimization. Note about the main menu font: `gamma` in `gta2_registry.ini`
is at the default 10 (`gl_` settings unchanged: true_colour = 1, texture_filter = 2) — the font colour needs to be
looked at on a screenshot and then find the source.

**Turn 238 — TPP camera: smooth rotation on fast mouse movement.**

`BuildCamera` (frame3d.cpp) had a snap threshold of 0.6 rad: a faster mouse movement (≈200 px, `kMouseYaw` = 0.0032/px) jumped
the view at once instead of rotating it — when turning the camera around a standing character (on foot `sYaw` is fully from the
mouse, the body does not turn until you attack: `twin_stick.cpp` Aim) this was a jerky frame. Now:
* snap only for a gap greater than 2.6 rad (teleport/respawn/script — as before 0.6 rad, but a fast rotation
  no longer jumps),
* smoothing constant depending on the difference: up to 0.30 rad `tau` = 0.075 s (as it was), above that 0.032 s — the view catches up
  with fast movement almost immediately, while slow rotation is still smooth.

**Turn 238b — rounded window corners (`tools/models/blender/build_car.py`, `add_glass_panel`).** Every pane of glass (front,
rear and side — all go through `add_glass_panel`) had four sharp corners. Now the vertex of each corner
moves toward both edges of the pane by `kGlassCorner = 0.34` of a mesh cell (the point stays inside the corner cell,
so it still lies on the surface the window is laid on) — the outline is a chamfer instead of a square, read at game scale
like a rounded corner from the art. 83 models rebuilt; geometry audit unchanged (the same 9 structural
overhangs, 0 degenerate).

**Turn 239 — posts and glows from the object pool in TPP (night "jumping in" of lights).** `HideSprite` in TPP records
in `sSpritesSeen` every sprite the game drew in that frame. After setting the camera `PresentTpp` walks
`gObject_2C_Pool` and for objects the game did not draw (outside its own range) that already have
`mpVisualShape` (no `EnsureVisualShape` — the shapes come from the game pool and belong to it), within 46 tiles of
the character, adds their sprite billboard (`PortModels3DDraw::AddSprite`). Thanks to this the street lamp post and its glow are
in the 3D view before the game's sprite mesh reaches them. `sSpritesSeen` is cleared in `ResolveAimedCar` and in early
returns of `PresentTpp` (`ResetAimedCar`). Verified at night (22:00): log without errors, dark clouds, scene without artefacts.

**Turn 239b — side margins of the pause panel (`port/src/menu.cpp`, GetLayout).** In game the panel had fixed sides:
`mPanelLeft` 40 (or mX−20) and `mPanelRight = Max(600, …)` — practically the full width of 640 regardless of the page.
Now in game (`port_GameRunning()`) the panel wraps the content with the same 20-point margin on each side
(`mX − 20` … `contentRight + 20`, clamped to 8…632), consistent with the vertical fit from turn 237. Frontend unchanged.

**Turn 239c — pause panel centred.** After fitting to the content (turn 239b) the panel stood at the left edge of the
layout: in `GetLayout` in game the whole layout (panel, `mX`, `mColumnX` columns) is shifted by `320 − panel centre`,
so the page is in the middle of the 640 screen. Frontend font: checked by the user, it is OK.

**Turn 239d — navigation buttons under the pause menu, centred.** `DrawHintRow` placed the hint row on the right
(`kRight - width`, clamp 70..120) — in pause the row (ENTER SELECT / ESC RESUME) was off to the side, not under the menu. In game
(`port_GameRunning()`) it now starts at `320 − width/2`, i.e. it is centred under the panel. Frontend unchanged.

**Turn 239e — plan saved.** Backlog and state in [`docs-3d/PLAN-3D.md`](PLAN-3D.md): (1) traffic light model
(ids: `light_165`, `traffic_light_hull_170`, `traffic_light_lighting_255`), (2) shader/post-pass tuning,
(3) minor (needles in windows, night light verification).

**Turn 240 — traffic light models (`tools/models/blender/build_traffic_light.py` → `obj_170.glb`, `obj_255.glb`).**
The plan from turn 239 pointed at `light_165` as the traffic light — checking `Source/enums.hpp` and `ObjectDefinitions.cpp`
showed it is a **light object** (behavior `light_11`, `mpAny.pLight`; used by street lamps and police beacons), while
the traffic light is the pair from `Source/TrafficLights.cpp`: `traffic_light_hull_170` (1 sprite `code_obj1` 548 = 22 × 20 px,
the sprite's base 2 cells above the ground: `zpos + kFpTwo`) and `traffic_light_lighting_255` (3 sprites 549/550/551 =
18 × 4 px, offset 0/1/2 = red/green/amber, 6/64 = 0.09375 cell in front of the housing, toward the road).
`REG2_3D_OBJDBG` at the `wil` junction confirmed: `object 170 type 4 sprite 548 palette 2 remap 0: 0.34 x 0.31
at 144.0 148.0 z 4.0 rot 720`, `object 255 ... sprite 549/550/551 ... 0.28 x 0.06`; `REG2_3D_DUMPATLAS` however did not
save palette 2 for 548+ (the base loop ended at 512 — in `frame3d.cpp` the loop now computes
`spriteCount = mTextureCount / mRemapsPerSprite`, so `code_obj1_548_p2_r0` … are in the atlas). In palette 2 the housing
is dark navy (`31,60,71`), and the lamp strips are saturated (`245,11,10` / `118,206,8` / `254,107,21`), not pastel
like in remap 3171.

- **Model** (`tools/models/blender/build_traffic_light.py`): `obj_170.glb` — post from the ground (`y = −2`, because the object stands at
  `zpos + 2`), base, bracket and housing 0.344 × 0.312 (sprite dimensions) with three dark lenses
  (centres `y = 0.0625`, pitch 0.09375 in `x`: red −x, amber 0, green +x — from the driver's left;
  materials `traffic_body`, `traffic_panel`, `traffic_dark`, `traffic_steel`, `traffic_steel_dark`,
  `traffic_lens_red|amber|green`), 336 tri. `obj_255.glb` — one lens `traffic_lamp` (centre `y = 0.0625`,
  front −z), 120 tri; added as `AddObject` with the colour from the instance, so the shader can light it up.
- **Hook** (`frame3d.cpp`, `HideSprite`): `traffic_light_hull_170` → `FindObject(170)` (`Add`), `255` →
  `FindObject(255)` (`AddObject`). `ReadTrafficLampLook` reads the most saturated pixel from the sprite texture
  (the pure lamp colour; kDominant gave the bright centre of the gradient — pink), and the offset `mTypeSpriteIdx − mBaseSpriteIdx`
  indicates the lens (0 red `−0.09375`, 1 green `+0.09375`, 2 amber `0`); the local `x` offset is rotated by
  the same angle as the model (`(cos a, −sin a)`). Emission: `uGlow = 0.45 + 0.55·(1 − sSunDayWeight)` — the lamp also glows
  by day like the sprite, at full power at night.
- **Model shader** (`models3d_draw.cpp`): `ObjSlot("traffic_lamp") = 2` (a new slot next to 0 = frame and 3 = phone
  handset); in the draw loop slot 2 gets `glow = instance.mGlow` and `glowColour = mColours[2]`. Phone unchanged
  (`booth_frame` → 0, `booth_handset` → 3, handset `glowColour` unchanged).
- **Test** (`wil`, junction `168,112`: lights `167,114 rot 270` and `171,118 rot 0`, player in the middle): TPP day
  13:00 and night 22:00 — the red/green/amber lens glows according to the phase in its place, the others dark,
  in the evening full emission; the rear view shows the mounting plate and the post under the housing. Log: `[models3d] 94 models,
  382675 triangles, 0 failed`. Models passed `tools/models/modelsheet.py` (0 degenerate, 0 flipped, 0 open
  edges).

**Turn 241 — skybox and clouds at night (`Source/3D/pass3d.cpp`, `kSkyFS`).** The cause of "white clouds at night":
`day` in the cloud block was computed as `clamp(luminance(uSunColour) · 1.6)`, and `uSunColour` is the sun/moon **tint**
(`nightTint ≈ (0.90, 0.95, 1.04)`, luminance ≈ 1) — so `day` stood at 1.0 all night and `sunLit` (~1.5) shone
white over the dark city (night measurement 22:00, top 60% of the frame: `mean` 35–43, `std` ~29). In addition, the sun disc
(`pow(cos, 900)·6` + `pow(cos, 30)·0.35` + `pow(cos, 4)·0.06`) burned ~4.4% of the sky to white by day.
Changes in `kSkyFS`:
- new uniform `uDay = 1 − Night()` (from `SetNight` in `UpdateLighting`), `sSkyDay`;
- clouds lit by the clock: day `mix(uHorizon, 1, 0.35)·1.12 + uSunColour·0.06` (grey in `rain`/`overcast`,
  white in `clear`), night `nightLit = mix(uHorizon·1.10, (0.16, 0.20, 0.30), 0.55)`; silver edge
  `(0.05 + 0.40·day)`;
- sky: gradient `pow(up, 0.70)`, low horizon glow toward the sun/moon (`pow(toward, 5)·(1−up)²`),
  a clean disc (`smoothstep(0.99990, 0.99997, cos)`), a tight halo (`pow(cos, 110)`) and a delicate wide glow
  (`pow(cos, 12)`), brightness by `uDay` (warm sun, cool moon);
- stars after dusk (`Hash3`/`Stars`, hash on the sky direction ×190, ~3% density, twinkling over time, visible
  only when `uDay < 0.75` and above the horizon, added before the cloud march — transmittance dims them).
Test (TPP, `wil` 171.5,114.5, hours 12/17/17.5/18.5/19/20/22/2/5.5/6.5, weather `clear`/`overcast`/`fog`/`rain`):
night `mean` 35→23, `std` 29→11, stars and moon visible, clouds barely visible (lunar edge); day without
change (`mean` 126→125), sun disc instead of a burned-out blot (white pixels 4.4% → 1.5%), in rain clouds
darker (dependent on `uHorizon`); fps night ~150–162, day ~520 (unchanged).

**Turn 242 — night lighting optimization (shaders + lamp shadow).** A/B on `REG2_3D_PROF=1` in TPP (`wil`
171.5,114.5, 2560×1440): day 500 fps / period 2.0 ms, night **150 fps / 6.4–6.9 ms** (`passes` 3.5 ms: `lamp shadows`
2.2 ms, `near shadow` 0.5 ms; `present` 3.5 ms). Switching off one by one: `NOLAMPSHADOW` 154 fps, `NOSHADOWS` 166 fps —
with shadows off the night still stayed at ~6.5 ms, so the cost was the **loop of 256 lights per pixel** in `Shade()`
(`shader_common.cpp`), not an individual light. Note on the earlier 128 vs 256 A/B: there are always a full 256 candidates
from a radius of 220 cells, so `LIGHTCOUNT=128` cut nothing; 64 → 222 fps, 32 → 250, 16 → 276.

- **Light loop (`kLightingGlsl`, `shader_common.cpp`)**: first `vec4 posRange = uDynPosRange[i]` and rejection
  `dot(toLamp, toLamp) > r·r` — `uDynColourCeil`/`uDynDir`/`uDynShadowSlot` fetched only for a light within the
  pixel's range, `SceneLightContribution` (with `sqrt` and the ceiling test) called only then. Measurement: 237 fps (1.6×).
- **Groups of 16 lights**: `SetDynamicLights` (`pass3d.cpp`) after choosing 256 lights sorts them by Morton code
  (x/y quantised every 4 cells) and computes a sphere for each group (centre = mean, radius = max(|centre−light|+range));
  `uDynGroup[16]` (vec4) in `LightUniforms` (`mDynGroup`, `LookUpLight`, `UploadLight`). The shader iterates groups and
  rejects a group with a single `dot`; the order of lights is free (shadow slots map indices anyway). Measurement: 237 → 252–267 fps.
- **`UploadLight` without light arrays in depth passes** (sun shadow, lamp shadows): 256 × 3 `glUniform4f` +
  256 × `glUniform1i` shadow slots × 16 lamp slots per frame was needed by nobody (the model program has
  `LIGHTING_GLSL`, and the depth pass returns earlier). `lamp shadows` 2.2 → 1.8 ms CPU.
- **Skipping lamp slots outside the view** (`SphereInCameraView` in `frame3d.cpp`, `LampShadowSlotSphere` in `pass3d.cpp`):
  a sphere (light, `mReach + 2`) in front of the camera plane or outside the frustum enlarged by the radius → the tile is not
  drawn; it comes back in the frame when the light enters the view. `lamp shadows` 1.8 → 1.5 ms.
- **Lamp shadow tile cache** (`LampShadowTileCache` in `frame3d.cpp` + `PortModels3DDraw::ShadowCasterHash`):
  key = light position and an FNV-1a of the instances in range (model, position, angle, scale, gait, pose, weapon, doors,
  turret, sprite). A hit slot is not drawn; the cache is invalidated on world bake and in the top-down lamp shadow block
  (`TopDownLighting`). At a busy junction it hits rarely (walking pedestrians in range), in quiet
  places it skips most slots. Switches: `REG2_3D_NOLAMPVIEWCULL`, `REG2_3D_NOLAMPSHADOWCACHE`,
  `REG2_3D_LAMPVIEWDBG` (`[lampview] slots drawn N skipped M`).
- **Result**: night **150 → ~280 fps** (period 3.2–3.6 ms), day unchanged (~500 fps); the image is identical (comparison of
  night screenshots: the same mean brightness, the same eyes/lights/lamp shadows), models `94 models ... 0 failed`,
  top-down 2D day/night works. The post-pass (`NOPOST` A/B 236 vs 237 fps) costs ~0 — values unchanged.

**Turn 243 — top-down crash (GPU hang): the light grid on unit 5 is someone else's again.** User
report (19:03, `coredumpctl` + `journalctl -k`: `amdgpu ring gfx_0.0.0 timeout`, `Process reg2 thread reg2:cs0`,
Mesa abort in `libgallium`; earlier cores 17:46, 18:52, 18:59 also in `TopDownLighting`). API reproduction:
2D on `wil` 171.5,114.5 (start in 2D, any hour) — fps 840 → 80 → hang after ~8 s; spawn 159.5,139.5
survives 20 s; `REG2_3D_LIGHTING=classic` and `gl_pixel_lighting=0` do not fall into it at all (AO/bloom no effect);
TPP → V(2D) also crashed.

- **Cause.** `RenderVerts` (`gbh_api.cpp`) gives a primitive a list of up to 8 lights (`RVertex::lights`, `index+1` bytes);
  with the **9th light** (or an index ≥ 255) it switches to the `uLightCell`/`uLightIndex` grid
  (`LightSum` in `gl_renderer.cpp`), which sits on texture units **5** and **6** (`kLightCellUnit`/`kLightIndexUnit`).
  The 3D model shader (`models3d_draw.cpp`) bound on **unit 5** its detail texture (`sDetailTex`, 128×64
  RGBA8 — bumper rubber) — after the model pass (lamp shadows in `TopDownLighting`, every TPP) `uLightCell` read that
  texture: `range.y` from the last row = a random number → the `LightSum` loop for billions of iterations → `amdgpu ring
  gfx_0.0.0 timeout`. The same fault as in turn 194 (then `uClassTex` on 5), came back when the upstream top-down renderer was rewritten:
  together with the class, the `LightSum` guard and the grid binding in `Flush` were lost too.
  Proof: `REG2_3D_TDLIGHTDBG` showed `grid=2 maxNear=9 lights=39` in the hang frame and
  `bound5=16 (128x64 fmt=8058)` with `mLightCellTex=1` on unit 5.
- **Fixes.** (1) `models3d_draw.cpp`: `uDetail` → **unit 11** (`glUniform1i(uDetail, 11)`,
  `glActiveTexture(GL_TEXTURE0 + 11)`), a comment at `uClassTex` (10) and `uDetail`. (2) `gl_renderer.cpp`:
  `Flush` in the scene state rebuild also binds `mLightCellTex`/`mLightIndexTex` on 5/6 (list `units[7]`), so no foreign
  texture from the 3D passes remains. (3) The guard in `LightSum` is restored (new define `LIGHT_INDEX_HEIGHT =
  LightIndexRows()`): `range.y > MAX_LIGHTS` or `range.x`/`range.x+range.y` outside the index texture → `vec3(0)`
  (no `u32` overflow: test `range.y > total - range.x`).
- **Verification.** 2D `wil` 171.5,114.5: day 12:00, night 22:00 and TPP → 2D after 20 s without a crash (719–764 fps day,
  417–438 night); spawn 20 s OK; the grid works (2 primitives with 9 lights count 13 cell lights, fps drops
  by ~5% compared to the earlier "silent" zero lights — now they are properly lit). 2D night screenshots from
  the junction and TPP (car with bumper detail on unit 11) with no visual changes, `94 models ... 0 failed`.

**Turn 244 — git repository back in `reG2-3D`, synchronization with the fork.** Since turn 233 `reG2-3D` was
a plain folder; now it has `.git` and tracks `https://github.com/Kaczi249/reG2-3D`:

- `git init -b main`, `origin` = fork, `git fetch origin` + `git reset origin/main` (working tree untouched) —
  `main` = `083a15b10` ("reG2-3D: 3D/TPP view, models and lighting on top of reG2 main (81d6e04)") on top of
  upstream `81d6e0420`; repo files the folder did not have were restored (`.github/workflows/*`, `.gitmodules`).
- `core.fileMode=false` — the disk is mounted so that every file has +x (otherwise 659 "changed" files from the mode alone);
  `user.name`/`user.email` in the repo config (`Kaczi249` + GitHub noreply).
- `build-cmake/` (the CMake tree from `tools/build3d.sh`) added to `.gitignore` and pushed — previously `git status`
  showed it as untracked; commit `df113358e`.
- Remotes as in `docs-3d/UPSTREAM-DIFF.md`: `upstream` = https://github.com/reG2-project/reG2 (fetch `main`
  = `81d6e0420`, `main` is 0 behind / 2 ahead of upstream), `gta2re` = https://github.com/CriminalRETeam/gta2_re.
  Submodules (`3rdParty/*`, `Source/3rdParty/*`) stay uninitialised: the files are on disk and the build uses them,
  and the directories have no `.git` (`git status` does not see them).
- State: `git status` clean (`## main...origin/main`), after committing this note `git push` to the fork.

**Turn 245 — lamp shadow dots in top-down (wrong card projection), pedestrian shadows from 3D models, TPP camera orbits around a standing character.**

- **Small dark specks on the road in top-down at night (report with a screenshot).** In the lamp shadow atlas the
  sprite cards were projected with the sun's **orthographic projection** instead of the lamp's perspective: the card shader
  (`Source/3D/tdsprites.cpp`) chose `ProjectLamp` with the condition `uLampPass > 1.5`, while `UploadLight` sets
  `uLampPass` to 1.0 in the lamp pass (0.0 outside it), so the condition was never true. The cards landed at
  random places in the atlas tile (coordinates from the sun box) and the tile shader read them as scattered
  specks in the lamp's light pool. Fix: `uLampPass > 0.5`. Proof: `REG2_3D_NOLAMPSHADOW=1` from start (the lamp atlas
  was never created) — no specks; after removing the switch they come back; after the fix they disappear.
- **"Jumping" pedestrian shadows in top-down.** The vertical card of a pedestrian sprite (top view stood on end)
  changed silhouette with every animation frame and rotated with the body direction (panel face toward the light → wide
  shadow, edge-on → a sliver). Pedestrians in the sun/moon shadow map and in the lamp atlas are now **3D models**, like
  cars since turn 159: a new `PortModels3DDraw::PedShadow` (`BeginPedShadowCapture` / `CapturePedShadow` /
  `CommitPedShadows` / `ClearPedShadows` / `PedShadowCount` / `DrawPedShadows`), and `HideSprite` in top-down for
  a `Char` with a model (`FindPedByOrdinal`) stores the model, position, angle, colours and gait (`PedGait`; `AddPedLying` for
  those lying down). `TopDownLighting` draws them in both shadow passes (with `GL_CULL_FACE` + `GL_FRONT`), adds their hash
  to caster-change detection, and `TDSHADOWDBG` appends `peds N`. Cards remain for objects and pedestrians without a model,
  and every card "looks at the sun" (`Card::mFacesSun`, `CardDirection`); the card hash hashes fields instead of raw
  bytes (padding). Verification: 171.5,114.5 at 21:18 — pedestrian shadows long, continuous and smooth; 13:00 and TPP without
  change.
- **TPP camera orbits around a standing character (GTA SA).** In `PedControls` (`port/src/twin_stick.cpp`) in 3D view,
  standing without attacking, the body got `facing = tppFacing`, so it turned with the camera and the mouse never orbited
  the character. Now when standing (no movement and no attack) the body keeps its own `mRotation` — the mouse orbits around it; only
  an attack (`aiming`) turns it toward the crosshair (camera direction). While walking, unchanged. Verified by API (`yaw` 0 / 1.57 /
  3.14 / 4.71 with the character standing in TPP: face / profile / back / profile) and `REG2_3D_WALKTEST` (while walking the body goes
  with the camera). Windows build: recipe in README-3D.md (MSYS2 clang64).

**Turn 246 — weapon model in the character's hand (player and NPC), pedestrian animation in place instead of freezing.**

- **Weapon in hands (report: "characters have an outstretched arm and hold nothing").** Pedestrians with a weapon got
  the arm pose, but there was nothing in the hand. Now there is a 3D model attached to the `Hand.R` bone:
  - `tools/models/blender/build_weapon.py` (Blender headless) builds four solids in the pedestrian rig's rest pose (hand at
    `(-0,062, 0,164, 0)` in glTF axes, barrel along `-Y`, character front `-Z`): `assets/models/weapons/wpn_0.glb`
    pistol, `wpn_1.glb` long weapon (SMG/shotgun/rocket/flamethrower), `wpn_2.glb` bottle (molotov), `wpn_3.glb`
    grenade. Materials: `wpn_metal`, `wpn_dark`, `wpn_grip`, `wpn_wood`, `wpn_bottle`, `wpn_rag`, `wpn_grenade`.
  - `models3d.cpp`: `wpn_` → `mKind = 6`, new `FindWeapon(variant)`; `models3d_draw.hpp`: `Instance::mWeaponModel`
    and a new argument `AddPed(..., int weaponModel = -1)`.
  - `models3d_draw.cpp`: the model shader has `uAttach` + `uAttachMatrix` — in the `uAttach` branch vertices go through the
    `uAttachMatrix * aPos` matrix (normal `mat3`) instead of skinning. `BuildBones` additionally outputs the `Hand.R` bone
    matrix (the same `pose × inverseBind`, so a weapon built in the rest pose lands in the fist and follows the arm).
    After the pedestrian mesh loop (`mKind == 1`, `mWeaponModel >= 0`, not lying down) the weapon model is drawn with the same
    program: colours from materials, no textures (`uHasTexture = 0`, `uPlanTex = 0`), `wpn_metal` with `uSpecStrength`
    0.55 / `uShininess` 72. The same path handles the shadow and lamp passes, so the weapon casts a shadow.
  - `frame3d.cpp` (`HideSprite`): weapon variant from `Ped::mSelectedWeapon->GetWeaponType()` (pistol/shocker/
    silence_smg/dual_pistol → 0; smg/shotgun/rocket/flamethrower/electro_batton → 1; molotow → 2; grenade → 3).
- **Animation in place (report: "character animations in tpp sometimes freeze").** The cause was found at a
  wall: `PedGait` computed the phase from the distance travelled, while the game keeps the body in `Char_Anim_state::Walking_0`/`Running_1`
  also when it cannot walk (wall, turning in place) — the game's own sprite keeps flicking frames, while the model stood
  mid-step with `swing 0` forever (log `REG2_3D_PEDSYNC`: `gait phase 53.39 swing 0.00` for the whole time
  a direction was held into a wall). Fix: `PedGait` gets `Char::mAnimationState` and in the walk/run state without
  distance travelled (`amp < 0.35`) ticks a step in place at the game's frame cadence — walk 8 × 0.1 s (0.8 s), run
  8 × 1/15 s — with `amp` 0.45 (walk) / 0.80 (run); the phase is still summed, so the transition from "in place" to movement
  does not jump. The same path feeds the pedestrian shadows in top-down (`PedShadow`).
- **Verification.** `sh tools/build3d.sh`: `98 models, 383219 triangles, 0 failed` (94 + 4 weapons). TPP `wil` 12:00 and
  22:00: pistol in hand in the "at the hip" pose (side view) and in the outstretched hand when aiming (rear and top
  view), SMG held two-handed horizontally, bottle in hand; `REG2_3D_GIVEWEAPON=0/1/4`. Wall (direction held 4.5 s, position
  unchanged 163.78,139.79): 4 screenshots every 0.18 s — arms and legs moving, after releasing the key `swing 0.00` and
  a standing pose. Top-down 2D unchanged and without errors; analysis of 12 pedestrians from the `REG2_3D_PEDSYNC` log (2502 frames):
  no character stands with the phase in place at `swing > 0.15` apart from the fading of `swing` after stopping.

**Turn 247 — traffic lights without the post and with larger lenses; GPU pegged at 100%: leftover hidden instance and half-refresh pacing.**

- **Traffic light pole (reported from a screenshot: the signal stands on a pole in the middle of the street).**
  `TrafficLight::Init` puts the signal objects two cells up (`zpos + 2`) because the game's sprite is a housing
  hanging on the overhead gantry, but `obj_170.glb` also carried a post reaching two cells down to the street
  (plus a plinth) — so every gantry signal grew a pole into the road. `tools/models/blender/build_traffic_light.py` now
  builds the housing alone: cabinet, top cap, inset panel, visor, lens band, bottom lip, back mounting plate —
  276 triangles (was 336). The lenses are bigger: radius 0.030 → 0.042 (nearly touching at the sprite's 0.09375
  pitch), the lens band grew to `y = 0.012…0.112` to hold them, and the lit lamp (`obj_255.glb`) went from
  0.74 R / 0.86 R to 0.86 R / 1.02 R, its front disc now slightly larger than the bezel. Verified in `wil` at the
  signal 171,118 (z 4.0): night 21:11 — the box with three large lenses (red lit) on the gantry beam and nothing
  below it; day 13:00 the same mesh, `98 models, 383159 triangles, 0 failed`.
- **GPU at 100% (`card1` busy 100% for 95 minutes).** Two causes, both fixed/found:
  1. A leftover hidden test instance (`reg2` started by the earlier automated test at 20:02, `REG2_3D_HIDDEN=1`,
     API 4599) was still running: 99% of one CPU core and 99–100% GPU busy. Killed; the card dropped to 18%
     (desktop) at once. Every measurement in that hour was taken next to it and was wrong for that reason.
  2. `frame_loop.cpp` paced a frame at `sLastPresent + refreshNs / 2` — half a refresh, the headroom meant for a
     swap that waits for the vblank. With `port_max_fps = 0` (unlimited, the setting the game is played with) and
     `port_vsync = 1`, a window that does not wait for vblank (hidden, minimised — `SDL_GL_SwapWindow` returns at
     once) got two frames per refresh: measured 288 fps hidden against 144 fps on screen. `Next` now measures the
     frame from handing out `kDraw` to the next call (`sDrawReturnNs`): a frame that comes back in less than 3/4
     of a refresh period marks the swap as not waiting (`sSwapWaits`), and `due`/`DrawDue` then use a full
     refresh period. Measured after the fix: hidden 144 fps (day and night), on screen 144 fps (2560×1440
     fullscreen, the registry the game is played with), GPU 45–55% by day and ~70% at night. A/B on that build
     (day, GPU busy average): base 45–53%, `gl_msaa = 0` 49% (no difference — not the cost), `NOLAMPSHADOW` 45%,
     `NOPOST` 47%, `NOSHADOWS` 35%; `[prof]` day: passes 1.03 ms (near shadow 0.27, reflection 0.26, world 0.31,
     models 0.18), night: passes 2.64 ms (lamp shadows 1.37).

**Turn 248 — the documentation translated to English; English is the language from now on.**

- `docs-3d/README-3D.md`, `STATUS-3D.md`, `PLAN-3D.md`, `CARS-3D.md`, `TEST-API.md`, `UPSTREAM-3D.md` and
  `UPSTREAM-DIFF.md` are now in English (the Polish originals were translated in parallel chunks of about 550 lines
  and assembled back; structure kept: footnotes/fences, tables, bullet counts and every number unchanged).
  "tura NNN" reads "turn NNN" from now on; the identifiers, file names, flags and code stay as they were.
- Code comments were already English (`port/`, `tools/`): the only Polish left was the `tura NNN` label in
  `tools/models/blender/build_traffic_light.py` (now `turn 247`) and the letter names Ł/Ź in the glyph tables, which are
  characters, not prose.

**Turn 249 — car dents from the game's own damage bits and the wreck on its springs; gun effects in 3D; ped car poses, electrocuted body and charred corpse.**

- **Car damage follows the sprite's bits (user: the model should dent in the corner that was hit, like the sprite).**
  The dent block in `models3d_draw.cpp` read `mDamagedAreas` **lamp** bits (1<<6, 1<<23, 1<<15), which the game sets
  only while the lamp is on and the corner is whole — so the wrong corners dented. It now reads the four body bits
  (`Car::DamageArea`): `BottomRightDamage_2` = front-left, `BottomLeftDamage_3` = front-right,
  `TopRightDamage_1` = rear-left, `TopLeftDamage_0` = rear-right (the artwork's front is at the bottom of the
  sprite); a set bit floors that corner's dent at `max(dent, 0.40)` so the corner reads damaged even before
  `mDamage` climbs, and with no bits and `mDamage > 0.30` all four corners take 0.55×. `WindshieldDamage_4`
  (1<<4) → new uniform `uCrack`: the glass goes milky with two crossing families of hairline fractures instead of
  crazing on any `uDamage > 0.35` hit (the first attempt drew bold zebra stripes — the lines are now ~3.5 % of a
  period wide, broken up by a gap mask). A wreck (`Car::IsMaxDamage()`) passes `uWreck` = 1: the shader squashes
  the body by `0.17` of its height onto collapsed springs. Verified with the test car: `REG2_3D_TESTDAMAGE=0.7`
  `REG2_3D_TESTLAMPS=0x04` dents the front-left (screen-right of the nose), `0x08` mirrors it, `0x10` cracks the
  windscreen, `REG2_3D_TESTWRECK=1` flattens the shell; bits `0x01`/`0x02` the rear corners; `0x0F` all four.
- **Gun effects in TPP (user: make the effect match the enhanced top-down variant).** `gun_fx.cpp` drew the smoke
  and the casings as **2D quads projected with the top-down camera** — in the 3D view they came out as oversized
  brass blobs on the road under the shooter. Now, behind `PortFrame3D::TppActive()`: `DrawPuff` adds a 3D smoke
  quad at the muzzle's height (`Puff::mHeight` 0.32 body / 0.30 car; 0.055 → 0.16 wide, thinning), `BuildCasings`
  adds the casings as 3D quads on a new effect slot 5 (brass capsule: billboard in the air, shortening as it turns
  end over end; `flat` ground decal once it lies), and the game's muzzle flash (particle sprite frames 197..200 a
  ped, 201..204 a car's guns) is mapped by `EffectSlotForParticleSprite` to slot 4 as a warm additive star at the
  gun — `s = 0.18 + 0.16·t`, alpha `1 − 0.55·t`, lateral `−0.07` toward the right hand, `z + 0.32`.
  Effect quads gained `noDepth` (`AddEffect(..., flat, noDepth)`), drawn in a second pass with the depth test off:
  from behind the shooter his own arms and gun hide a depth-tested flash completely (measured: with the depth test
  on, no flash was visible in any frame; off, a clear star at the barrel tip). `PortShotFlash::DrawLayer` (network
  client) does the same in TPP. `kEffectSlots` 5 → 6. Top-down untouched (every branch behind `TppActive()`).
  Verified in `wil`: flash at the muzzle, casings falling and lying on the road as brass capsules, smoke haze over
  the gun after a sustained burst; top-down view unchanged; `98 models, 383159 triangles, 0 failed`.
- **Ped poses for the states that had none (the checklist from the user's Blender notes).** New `CarPoseAnim` in
  `models3d_draw.cpp` (applied like `ProneAnim`), driven by `AddPed(..., int climb, float climbT, float shock)`:
  `Entering_Car_6`/`Carjacking_9` climb in (folded torso, a knee up, arms reaching for the wheel),
  `Exiting_Car_7` the same backwards, `Getting_pulled_out_of_car_8` hauled out upright with arms flung out,
  `Electrocuted_17` locked straight, arms at the ribs, shaking on a fast clock carried in the stride `phase`
  (`SDL_GetTicks()/1000`), and `Charred_Corpse_21` darkens the lying model's colours to soot (×0.16 + 0.015).
  Preview hook `REG2_3D_TESTPOSE=<1..3>[,<t>]` / `=4`, checked on `ped_000` at frames 0.2/0.7 / 0.3 / 0.6 / shock.

**Turn 250 — camera fit smooth (no first person next to walls, no snapping under an obstacle); tools grouped; GTA III camera study; upstream sync made git-based.**

- **Camera (user: it must not sink or jump, transitions under something must be smooth, it drops into first person
  next to walls — it should behave like the old GTA games).** `BuildCamera` (`Source/3D/frame3d.cpp`) no longer runs
  the discrete ladder of 39 fixed 0.04 rad pitch lifts (first fit wins) that snapped the pitch to an overhead view
  whenever a wall stood behind the character. New `BestBoomPitch`: the player's own pitch is kept when the clearance
  leaves a readable boom (`kCameraMinBoom` 0.32 cells); otherwise the nearest pitch that does is found by bisection
  (6 steps) — first raising the camera over the character (`kCameraLiftMax` 1.60 rad, clamped at −1.50), then
  flattening it under a ceiling (`kCameraDuckMax` 0.70 rad, never past level). The offset is a state eased in
  (0.06 s) and out (0.24 s), and the boom is measured again at the pitch actually drawn, so the eye never sits in
  geometry. The boom length is eased both ways (in 0.05 s, out 0.30 s) and capped at `clearance + kCameraWallRadius`,
  so a wall arriving neither jerks the view nor gets passed. `REG2_3D_CAMDBG=2` logs every frame (view yaw/pitch,
  drawn pitch, boom, eye/focus). Measured on the start position with `REG2_3D_SPIN=0.06` (a full sweep of the view
  round a character squeezed against a wall, then walking into it): before — shortest boom 0.26, 6.3 % of frames
  under 0.30, a 0.19 jump of the boom in one frame (plus the 1.12 jump of the view-change snap, not the camera's);
  after — shortest boom 0.29, 2.8 % of frames under 0.30, no discrete pitch step (the fit moves continuously; the
  largest remaining boom moves are the test's own 0.06 rad/frame spin). `docs-3d/RE3-NOTES.md` records how GTA III's
  `CCam::Process_FollowPedWithMouse` solves the same problem (line-of-sight clip, near-plane sphere test,
  `WellBufferMe` rate/acceleration-limited smoothing) and what of it is worth taking next.
- **tools/ grouped** (user request): `tools/atlas`, `tools/cars`, `tools/models` (with `blender/` inside),
  `tools/audit`, `tools/repo`; `tools/build3d.sh` stays the entry point, `tools/README.md` indexes everything.
  `tools/_toolpaths.py` plus a three-line prelude in every script keeps the shared modules importable across folders;
  `build_models.py`, `sync_upstream.py`, `upstream_report.py` derive the repository root from their new depth; all
  `tools/...` paths in the docs and in the scripts point at the new places.
- **Upstream sync tooling made git-based** (`tools/repo/sync_upstream.py`, `tools/repo/upstream_report.py`): the old
  script kept a hand-written `OURS` list that had gone stale — it reported our own edits (`port/src/gun_fx.cpp`,
  `Source/ScriptManager.cpp`, …) as "upstream only" and `--apply` would have overwritten them. Now the sync is: fetch
  `gta2_re` (the base) and copy only files that exist *only* there (never an existing one), then fetch `reG2` and
  `git merge upstream/main` (a real three-way merge; only files both sides touched become conflicts), and at the end
  verify from a snapshot taken before that every one of our added/edited files is still present and still differs
  from upstream. `upstream_report.py` now reads the ledger from git (merge base + HEAD) — its old `../reG2` tree no
  longer exists on disk. Sync applied: upstream 0e1908148 merged (9 commits: PortEffects::EndGame resets, glyph
  composer, saves), base `gta2_re` contributed the VC6 resource files reG2 lacks (`test.rc`, the icons,
  `appveyor.yml`; `CLAUDE.md` and the binary `resources.aps` skipped on purpose).

**Turn 251 — all our source files in `Source/3D/`; the upstream files our fork had reverted restored; the ledger green again.**

- **`Source/3D/`** (user request: create `Source/3D` and put every source file we wrote from scratch there; keep the
  original project's code as close to upstream as possible, add to the original files only what is needed): all 37
  of our source files moved from `port/src` and `port/renderer` into one flat folder — `frame3d`, `world3d_bake`,
  `debug3d`, `lights3d`, `lighting3d`, `maprenderer3d`, `day_night3d`, `options3d`, `tpphud`, `testapi`, `ped_looks`
  and the renderer half (`models3d`, `models3d_draw`, `pass3d`, `scene_shader`, `shader_common`, `tdsprites`,
  `tex_rgba`, `world3d`, `world3d_capture`, `frame_lights`). `port/cmake3d.cmake` lists them: the game side through
  `target_sources(gta2)`, the GL side through `target_sources(gta2gl)`, and `Source/3D` is on both include paths so
  the files keep including each other and the port's headers by bare name. The upstream files that name them
  (`Source/Hud.cpp`, `Source/MapRenderer.cpp`, `Source/sprite.cpp`, `port/src/fire_smoke.cpp`, `gun_fx.cpp`,
  `shot_flash.cpp`, `settings.cpp`, `twin_stick.cpp`, `port/renderer/gbh_api.cpp`, `gl_renderer.cpp`) include
  `3D/...` or `../../Source/3D/...` now. `port/CMakeLists.txt` is down to two lines again: the `src/testapi.cpp`
  entry our fork had added to upstream's source lists went away with the move.
- **Accidental reverts of upstream code repaired.** `git diff upstream/main..HEAD` showed ten files where our fork
  carried the *older* upstream copy (the squash onto a newer upstream kept them): `Source/ScriptThread.cpp`,
  `Source/ScriptGosubStack.cpp/.hpp`, `Source/ScriptManager.cpp`, `port/src/retry.cpp/.hpp`, `rumble.cpp`,
  `touch_controls.cpp`, `port/web/src/web_input.cpp`, `port/android/gradle/wrapper/gradle-wrapper.properties`. The
  diffs were pure removals of upstream's work (job fail depth, `FreeToDepth`, `EndCmd`, `port_InVehicle`,
  `GetCameraModePed`, the frenzy respawn); all restored from upstream. One more revert in `Source/Hud.cpp`
  (`PortArrowZoom` calling `get_car()` instead of upstream's `port_InVehicle()`) restored as well.
- **Ledger green**: 94 hunks in 15 upstream files had no `reG2-3D` marker; each now carries one
  (`upstream_report.py --check`: "every modified upstream file carries the reG2-3D marker on its hunks"). The register
  is 41 modified upstream files + 45 fork files; `UPSTREAM-3D.md` and `README-3D.md` were rewritten around
  `Source/3D/`, and every moved path in `docs-3d/` now points at `Source/3D/`.

**Turn 252 — car dents visible at last, Schmidt raised, paint smoothed, ped gun hold natural, why top-down shadows are sharper.**

- **3D car damage did not show in the game.** The bits were already read right (`mDamagedAreas` → `uDent`), the depth
  was not: the shader squared the corner strength (`dent *= dent`) and the corner floor was `hit = max(damage, 0.40)`,
  so a corner the game had flagged moved `0.4² · 0.075 = 0.007` cells — 1.5 % of the car's width, invisible. And
  `damage` is `mDamage / 16000`, which stays small: `Car::AccumulateDamage` adds `impact · 200` points, so a solid
  crash is a few hundred of the 16000, while `Car::TryDamageArea` sets the corner flag on the very first one.
  Now `hit = 0.55 + 0.45 · damage` and the vertex shader uses it straight (`0.085` cells of push plus `0.018` of
  wrinkle, no square): measured on the model files the hit corner moves `0.043` cells on the Aniston (8.9 % of its
  0.486-cell width) and `0.036` on the Schmidt for a flagged corner with no damage at all, `0.079` / `0.066` at full
  damage. The no-flag fallback (a scripted hit that never set a corner) starts at `damage 0.12` instead of 0.30.
  `REG2_3D_CARDBG=1` logs every hit car's `mDamage` and `mDamagedAreas` so a real crash can be checked against the
  dent it shows. Verified with `REG2_3D_TESTCAR=2 REG2_3D_TESTLAMPS=4 REG2_3D_TESTDAMAGE=0.2` against the clean car:
  the front-left corner is visibly folded in, the nose shortened and the flank bulged.
- **Schmidt (car 36) too low.** Its body shape (`hypercar`) hard-coded `height_frac = 0.66`, and the height is
  `height_frac × width` — with the sprite's 24 px width (0.375 cells) that gave 0.2475 cells, two thirds of a
  pedestrian. The hypercar now uses the profile's own height (0.84 → 0.312), keeping its low belt (0.60) and the
  glass canopy above it, so it still reads as a wedge. Length 0.865 and width 0.394 unchanged against the sprite plan
  (the width moved 3 mm with the new roof section). Rebuilt with
  `blender -b --factory-startup --python tools/models/blender/build_car.py -- assets/specs/cars/car_spec_036.json
  assets/models/cars/car_036.glb`; checked in TPP with `REG2_3D_TESTCAR=36 REG2_3D_TESTSKIN=31`.
- **The lacquer: smoother paint, as the engine-side filter the user asked for.** `AnalyzeCarSpritePaint`
  (`Source/3D/models3d_draw.cpp`) used a 5×5 box average of the sprite's luminance, and a box average quantises the
  gradient into kernel-sized steps — on a bonnet magnified eight times those steps are the blocks that were still
  visible. Now: the paint mask is wider (chroma distance < 0.22, luminance ratio 0.30…2.60, saturation ≥ 0.25 of the
  paint's), the artist's highlights (bright, desaturated pixels that failed the hue test and stayed raw white blobs)
  grow the mask by two rings so they join the shade field, the shade is a Gaussian-weighted average (σ 2.2, 9×9), and
  the pixel is written as `paint · detail` (0.60…1.42) plus a soft sheen where the shade runs over 1.30 — a blur of
  the shading with a sharpen of its contrast, not a blur of the art. A/B on car 36 with its own sprite
  (`REG2_3D_TESTSKIN=31`, `REG2_3D_CARPAINT=0` switches it off): the white blobs became soft pink sheen and the
  flank gradient lost its steps. The remaining blockiness is the sprite's own outline and lamp pixels, which are
  left raw on purpose.
- **Ped weapon hold.** The armed branch rotated the whole arm forward to `shoulder + elbow ≈ 2.0` rad: the weapon's
  rest pose points *down* the hanging arm, so 2.0 rad pointed the barrel up over the shoulder, with the left arm
  thrown forward too — the "zombie" the user saw. Now the shoulder carries `0.26 + 0.20·aim` (pistol) or
  `0.34 + 0.24·aim` (long gun) and the elbow `0.62 + 0.66·aim` / `0.72 + 0.52·aim`, so the total lands at 1.74 / 1.82
  rad — barrel level, forward — while the carry pose (no aim) keeps the muzzle down and forward at the hip. The
  two-handed support arm rolls `−0.42` across the chest and reaches `0.56 + 0.26·aim` with the elbow at
  `0.80 + 0.15·aim`, which puts that hand on the gun instead of beside it. New switch `REG2_3D_TESTWEAPONMODEL=<0..3>`
  puts a weapon model in the test body's hand; verified on the test ped (one hand, two hands, carry) and in game
  (`REG2_3D_GIVEWEAPON=1` + the attack key: the player fires the smg with the arms in front).
- **Why top-down shadows are sharper than TPP** (user question; measured from the code, written up in
  `docs-3d/RE3-NOTES.md`): the two views read the same sun map at very different densities — top-down
  (`TopDownLighting`, `kTopDownShadowExtent` 26 → 52 cells over 8192 texels) is 0.63 cm a texel, the 3D near cascade
  (`kNearShadowExtent` 32 → 64 cells over 4096) 1.56 cm, the far cascade 560 cells over 8192 = 6.8 cm; and the 3D
  view's `ShadowTaps` widens its 5×5 kernel with the distance from the eye (`1 + 1.4·clamp((d − 6)/50)`) to stop
  striping, which the top-down view keeps fixed at 1 texel. The top-down pass can afford the density because it
  re-renders only a 52-cell box around the player and only when the box, the sun or a caster changes.
- **hez-gta-re3, second pass** (`docs-3d/RE3-NOTES.md`): the per-vehicle camera table (`CARCAM_SET`), the camera's own
  ground and roof queries (never sink into a hill, duck under a bridge), `RotCamIfInFrontCar`'s buffered swing behind
  the car, `FixCamIfObscured`'s two-position boom test, and GTA III's blob-shadow model (`src/renderer/Shadows.*`) as
  the reason a top-down view can have a free, razor-sharp shadow. Candidates listed in `PLAN-3D.md`; nothing adopted
  this turn.
- Build + checks: `sh tools/build3d.sh` OK, `tools/repo/upstream_report.py --check` still green (no new upstream-file
  hunks this turn), TPP screenshots of every change above.

**Turn 253 — the bars standing out of the cars found and removed (glass was casting shadow), dents rebuilt as a corner crush, shadows unified across the two views, HUD/menus unlit, peds lie down.**

- **The "sticking-out beams" on the cars (user: remove them, look at every model).** Found by elimination: the bars
  vanish with `REG2_3D_NOSHADOWS=1` and stay with the glass geometry shrunk — they were **shadows of the car's own
  glass**: the panes are panels laid ~2 mm off the cabin, and their back faces went into the sun/lamp depth maps
  just above the paint, where the depth bias (tuned for a wall, a wheel or a body) cannot separate 2 mm. Every pane
  therefore threw a thin dark bar of shadow along its edge onto the roof, the bonnet and the boot, and the dent
  shader dragged those bars out with the corner. `Draw` now skips the glass meshes in the shadow and lamp passes
  (`models3d_draw.cpp`, `carGlass && (shadowPass || lampPass)`): a window does not cast a shadow. Verified on car 2
  with the same camera (`REG2_3D_TESTCAR=2`, yaw 2.2) with and without shadows: the bars are gone in both.
  The hunt also turned up real placements that stood off the bodywork and were fixed while there
  (`tools/models/blender/build_car.py`, all 83 cars rebuilt from their specs):
  the chrome **spear** and the **belt strip** were straight boxes at one half-width, so on a tapered nose and tail
  their ends came out of the body — both are now strips that follow the flank (`flank_strip`); the **mirror** block
  sat at `cabin_width + 4 mm` at a height where the cabin has already tucked in, and now sits on the cabin's own
  section (`rounded_half_at`); the screens' corners are clamped to the cabin's half width at their own row height.
  A new `REG2_BUILD_SKIP=wipers,seams,...` switch leaves any named detail out of a build, which is how a part a
  picture cannot name gets identified (and how a body can drop one).
- **Dents rebuilt (`uDent`)**: the normal-based push moved two meshes sharing a seam in different directions, which
  tore the crushed corner open and left pieces of bumper hanging in the air (user report). The crush is now a
  function of the vertex position only — the flagged corner is pushed in along the car's own axes with a smooth
  falloff in x, z and height, so the body, the doors, the bumper and the lamps all move together, and the **wheels
  are excluded** (`car_tyre` / `car_rim` meshes get a zero `uDent`, fetched per mesh). Bigger: `0.62 × half width`
  in x and `0.34 × half length` in z at full strength (`0.55 + 0.45 · damage` from the game's bits), plus a coherent
  buckle wave and a 14 % sag. Verified with `REG2_3D_TESTCAR=2 REG2_3D_TESTLAMPS=4 TESTDAMAGE=0.2/0.9`: the corner
  folds in, the nose shortens, the wheels stay round, nothing floats.
- **Shadows unified (`pass3d.cpp`, `scene_shader.cpp`, `frame3d.cpp`)**: the top-down view's box (extent 32, 8192
  texels) is now exactly the 3D view's near cascade box and both use the same map size — 0.78 cm a texel in each —
  and the 5×5 kernel is widened with distance only for the *far* box (`ShadowTaps` takes a `widen` argument; the
  near/top-down map is always sampled with the same fixed kernel). Before: top-down 0.63 cm (26 cells / 8192),
  3D near 1.56 cm (32 / 4096), 3D far 6.8 cm (280 / 8192), plus the distance widening on the near map.
  Cost: the near cascade is now 8192 (≈200 MB more depth on desktop; Android stays at 2048), the top-down box grew
  from 52 to 64 cells.
- **HUD and menus too dark again (user).** The game turns the ambient to full before the HUD (`SetFullAmbient`), which
  in the original made its lit path skip; with per-pixel lighting our modern sun/shadow path still ran over the HUD
  and menu quads — from world coordinates that are not a place in the world — and dimmed them: measured at night,
  TPP hearts (198, 103, 65) → (94, 78, 56), the top-down view slightly. `DrawPrim` (`gbh_api.cpp`) now recognises a
  screen quad (the game's own quad routine puts them at z 0.0001 with no world position behind them) and never
  lights it: HUD and menus read (198, 103, 65) at night in both views, identical to the classic mode.
- **Peds lying down (user: in top-down the sprite lies, ours stands).** `PedIsDown` only looked at the ped states,
  which miss the ordinary knock-downs (a body hit by a car, a punch or a blast spends them in
  `ped_state_2::knocked_recover_24`, which restores the state it had before). It now also reads the animation state
  the game picks the sprite's pose from (`Lying_On_Floor_10`, `Normal_Fall_11`, `Lethal_Fall_12`, `Lying_Pose_13/14/
  19/20`, `Knocked_Down_Hit_Front_15/Behind_16`, `Charred_Corpse_21`), and takes `Char*` instead of `Ped*`.
- Build + checks: `sh tools/build3d.sh` OK, 83 car models rebuilt and staged, `[models3d] 98 models, 384711
  triangles, 0 failed`, `upstream_report.py --check` green, 2D + TPP sanity screenshots after the model rebuild.
- **Still open from the same request**: the top-down water shader pass, the colour parity measurement between the
  views (`tools/audit/audit_colour.py`), the purple mission arrow in 3D space, and the next step of the lacquer work.

## Turn 258: crane, lying arms, car trim, road tilt, tools

- **The dock crane** (user: the crane is broken in TPP, its jib turns so the 3D one has to turn too). The crane is not
  a map tile and not one sprite: `Crane::InitCrane` builds it from sprite objects — a tower base (137, created two
  cells under the ground), a rotor (135), four one-cell jib segments (`crane_arm_252`, 260, 261, 262) with their
  hoist ropes (`crane_cables_134`), a counterweight (140), a trolley (263) and the hook (136) — and
  `Crane::UpdateCraneSprites` puts segment k at radius k + 0.5 cells along the crane angle with that angle on its
  sprite, the counterweight at −0.5, the hook at the hook radius and `groundZ − mHookDepth`. From above the game
  draws a picture of a crane; stood up as billboards in 3D the parts were a row of floating lattice panels.
  New `tools/models/blender/build_crane.py` builds one model per part (tower 5 cells to the jib plane, turntable
  with cab and A-frame stays, four truss segments, counterweight, trolley, hook, plus `obj_299.glb` — a port-only
  slot — one cell of hoist rope the port scales to the hook's depth). `frame3d.cpp` draws them from the crane pool
  (`AddCraneModels`, lifted to the jib plane and turned by the game's crane angle, the tower by the two cells the
  game offsets it), hides the crane's sprite billboards in `HideSprite`, and records each tower's quay height so the
  hook knows how much rope hangs it. Verified with the new `REG2_3D_TESTCRANE=<angle>|<x>,<y>[,<angle>]` at 0°, 120°
  and 250°: the jib turns with the crane, the tower stands on the road, the stays stay on the apex.
- **Lying bodies' arms** (user: the arms are detached from the body). `ProneAnim` raised the arms 2.3 rad about X in
  the body's own frame; the whole body is tipped over by `uProne`, so on a body on its back that pointed straight up
  out of the pavement (and on its face, into it), with the shoulder torn open at that angle. The sprawl is now the
  roll about the body's front-back axis (left +1.05, right −1.05 rad, the side's own sign as in `JointAnim`), the
  twisted pose throws the left arm up beside the head (1.50) and folds the right across the chest (0.45), and the
  elbows bend over the ground instead of up off it. `REG2_3D_TESTPEDMODEL=<ped>` added to pose a ped on the test
  stand.
- **Black bars on the car models** (user screenshot of a saloon: a long black beam under the side glass, bars on the
  bonnet, a black square on the door). Three geometry pieces, all dropped: the **belt strip** (`flank_strip` along
  the cabin at the belt — it ran on in a straight line past the rear window across the boot), the measured **vent**
  plates (an 8 mm `TRIM` plate on the bonnet or roof; the sprite's own pixels already carry the dark patch) and the
  **mirror** box at the belt half way along the door, now a small head at the front corner of the side glass. All 83
  cars rebuilt; checked on the Romero (0), the Van (68) and the Bus (11).
- **Doors**: the door data was audited against the game's own art for every car — the sprite's opening frames
  (`door_art`) and the door table (`door_px`) agree on the side, count and span for all 83, so the Van really does
  have two side doors per side (cab + cargo, table `rx ±20 ry 17` and `rx ±19 ry −11`). What was wrong was the
  *seam*: `add_door_seams` mirrored every span onto both sides, so the Bus (two doors left, one right), the Medicar
  (one per side at different points plus back doors) and the Bulwark got a gap where the flank is solid. Seams now
  follow the span's own side, and the box/beetle/cab/tractor builders draw seams too (the Van had handles and no
  door at all).
- **Front and rear screens rounded** (`glass_band_params`): the corner rounding came only from the sprite
  measurement, which most cars do not have (58 of 83 have no measured windscreen corner at all). A band without a
  measurement now defaults to the same corner share the clamp allows (0.22 of the band's length), and the unmeasured
  bands (a screen that runs out to the lid's edge) round their corners too.
- **Cars lean with a ramp**: the game puts a car's z on the ramp's own height field
  (`Map_0x370::UpdateZFromSlopeAtCoord`) but a top-down sprite has no attitude, so the 3D body drove up a ramp level
  on its bumper. New `GroundSurfaceAt`/`GroundGradientAt`/`CarSlopeTilt` (frame3d.cpp) sample the road under the
  nose, tail and both flanks — a car half on the ramp tilts by the share of its wheelbase on it — and ease the pitch
  and roll over ~0.14 s per car (`mTilt` on the instance, `uTilt` in the model shader, applied in the car's own
  frame before the facing turn). On flat road the four samples read the same height and the tilt is exactly 0
  (`REG2_3D_TILTDBG=1`).
- **Tools in English and runnable again**: `tools/models/modelviewer.py`, `tools/cars/car_anatomy.py`,
  `tools/models/blender/build_ped.py` translated; `ROOT` in `modelviewer.py`, `detail_textures.py` and
  `audit_car_models.py` was one directory short after the `tools/` regrouping (it pointed at `tools/assets`), so the
  viewer could not start at all — `python3 tools/models/modelviewer.py` now lists 94 models in 4 groups.

## Turn 259: map border, pickup beds, crane as its own art, lower trucks, top-down water

- **The wall around the map is gone.** The edge of the level looked like a brick wall in the 3D view that the
  top-down view does not have: it was the map's own invisible collision wall (block word `0x0c00` = wall + bullet
  wall, tile 0) on the border cells (x/y 0 or 255), which the bake dressed with a neighbour's facade tile
  (`neighbourFaceTexture` / `pFallbackWall`) because a face without a tile "must borrow one". A wall word with no
  tile on the border is now skipped, and the hole dressing treats out-of-range x/y as solid (so a border cell does
  not get a borrowed lid either). Verified with `pick` at the old wall: it now returns the water tile (608, normal
  up) instead of tile 418 at level 3, and a screenshot of the map edge has no border wall. `REG2_3D_HOLEDBG=1` logs
  the hole pass for cells that still look empty.
- **Pickups (41 Pickup, 69 U-Jerk Truck): the cargo bed is a real well.** The cargo box was lofted up to the bed
  rim and a thin `TRIM` slab laid on top, so the "bed" was a closed box with a dark lid. Now the cargo loft stops at
  the bed floor (28 % of the body height, `pickup_bed_floor`), its lid faces are the floor (`cargo_material`
  returns `TRIM` for up-facing faces at the floor), and the sides, the headboard and the tailgate stand on it up to
  the rim (40 mm thick: `PAINT` outside, `TRIM` inside, `PAINT` rim), with five raised `TRIM` ribs across the floor
  the way the top-down art draws them. The rim height (`cargo_top`) is unchanged, so flank values, roof extras and
  the sprite-facing proportions do not move. Rendered offline with `tools/models/render_model.py`: both models show
  a deep open bed (`/tmp/pk41_2.png`, `/tmp/pk69_2.png`).
- **The crane is the game's own art again, on the ground the game draws it at.** (`CranePartLift`: the tower base
  is the only part moved, from the two cells under the quay `Crane::InitCrane` creates it at up onto the quay; every
  other part returns 0, i.e. the sprite's own z.) The user spotted the arm flying over the rooftops: the 1.8 "jib
  plane" was ours, not the game's — `Crane::InitCrane` gives every part the same ground z and only
  `Crane::UpdateCraneSprites` moves them along the jib, and the 2D view raises the arm by its own two-cell draw
  offset, not by a real height. Laid flat at that z the crane in the 3D view is the picture the top-down view draws.
  It casts no shadow, which is the game's own answer to the earlier question: every crane object (base, rotor,
  cables, arm segments, counterweight, hook) carries `shadows` off in its object definition, so the original's
  top-down view does not shadow the crane either. `AddFlatSprite(..., castsShadow)` stays in the API for a flat card
  that is raised off the floor.
  One cell of clearance (user: at ground level a car drove through the arm): the arm and everything on it
  (`kCraneArmLift = 1.0`: rotor, cables, counterweight, jib segments, trolley, hook) ride one block above the quay,
  and the **mast** holds the raised arm: the tower model of turn 258 is back (`tools/models/blender/build_crane_mast.py`
  -> `obj_137.glb`, lattice legs, frames, bracing, footing and the turntable platform, 0.97 of a cell: one map block)
  and `AddCraneArt` draws it for `crane_base_137` instead of the flat art — the user asked for the tower they had seen,
  only shorter. Two tries came first and both went: the same art laid flat a second time at the quay read as three
  loose strips in the air, and the single upright `AddSprite` post read as a stray black billboard. The rest of the
  crane is still the game's own sprite art laid flat at the game's own height.
- **The crane is drawn from the crane pool, not through the sprite hook.** The user saw the arm render in full only
  from right next to it: `HideSprite` only sees a part while the game's own renderer is drawing that sprite, and it
  draws the sprites inside about ten cells of the player, one part at a time, so the crane appeared piece by piece
  and only up close. New `AddCraneArt()` (frame3d.cpp, called at the start of `PresentTpp` beside `AddMapTreeModels`)
  walks `gCranePool_D9C` every frame: each part's own art at its own xy, z and crane angle, lifted by `CranePartLift`,
  flat, so the whole crane is there from any distance. `HideSprite` now only hides the crane's sprites.
- **The crane casts a shadow after all** (as the user asked: like the other objects). Two things stood in the way:
  the flat card was never put in the depth pass, and the sprite vertex shader ignored `uFlat` in the shadow passes —
  a flat card was drawn there as an upright panel, and the crane's arm would have cast the shadow of a wall instead
  of its own silhouette. The depth branch now keeps a flat card in the map plane, so the arm's silhouette lands on
  the quay like every other object's shadow. Turn 258 replaced the crane's sprite objects
  with models (`build_crane.py`, `AddCraneModels`) because a top-down picture of a crane stood up as a billboard is
  a row of lattice fences. The user's answer was "do not invent the crane: the arm is a sprite, fix its display".
  So the models and the script are gone (the 11 `obj_*.glb` files removed, `AddCraneModels`, `CraneHookDepth`,
  `NoteCraneBase`, `kCraneRopeModel` deleted) and `HideSprite` draws each crane part with the part's **own sprite
  art** through `PortModels3DDraw::AddFlatSprite`: the art laid flat where `Crane::UpdateCraneSprites` put it (each
  jib segment at its own radius along the arm, all at the crane's angle) and lifted by `CranePartLift` (the base
  from two cells under the quay up onto it, the arm to `kCraneJibHeight` = 1.8, the hook at its own depth). The
  arm therefore sweeps with the crane exactly as the game's own art does, and there is no machine the game never
  had. The part's `mpVisualShape` is now forced (`EnsureVisualShape`) before it is measured — the crane's objects
  are created through the object pool and the top-down view only measures a sprite when it draws it.
- **Why the crane sprite has no shadow** (the user asked: not because it moves): the crane objects' definitions are
  `shadows = 0`, so the game never shadows them. `AddFlatSprite` gained a `castsShadow` flag for a flat card that
  should cast (drawn in the sun's depth pass, alpha tested); the crane, now lying at the game's own height, leaves
  it off.
- **Truck Cab, truck and bus heights lowered.** Measured in the models: the tractor cab was 0.73 of a cell
  (Truck Cab) and 0.77 (SX), the Bus 0.81, the Fire Truck 0.76 — the tallest vehicles a roadway carries, and the
  ones that clipped into the underside of a footbridge or an overpass deck. The kind profiles drop (`tractor`
  1.04 -> 0.96, `truck` 1.00 -> 0.94, `bus` 0.95 -> 0.90) and the builders' caps with them (tractor 0.80 -> 0.74,
  cab box 0.94 -> 0.86, one box 0.90 -> 0.82); the cab box builder now reads the profile's height like the others
  (it had its own literal table, so a spec change to a truck did nothing). All 83 car models rebuilt and staged:
  Truck Cab 0.68, Truck Cab SX 0.71, Fire Truck 0.72, Bus 0.78, Karma Bus 0.74, Box Truck 0.52, Garbage 0.59. The
  tallest models left in the set are the Hot Dog vans (0.91), whose extra height is the roof prop, not the body.
- **Top-down water: the flag never reached the tile.** `[waterdbg] 2D prims` counted 116 000 textured primitives
  per second and **zero** water ones while the water list held 11 textures, so `SceneWater` never ran in the
  top-down view — the flat look was not a shader limit. The 2D map renderer draws a cell from its tile number, and
  the `STexture` object that lookup hands out turned out not to be the object the water list captured, so
  `IsWaterTexture(pTexture)` never matched there. New `PortWorldBake::IsWaterLidTile(storedTile)` (the bake's own
  water test: the tile spec first, then the resolved number) is asked by `MapRenderer::DrawLeftSide`, which sets
  the spare flag bit `kGbhFlagWater` on the primitive; `RenderVerts` turns it into `RS_WATER`. `SceneWater` also
  lifts its Fresnel floor to 0.30 when `uReflectionOn` is 0: the top-down view has no planar mirror, and looking
  down at 45 degrees Schlick's term was a few percent, so the sky had no share on the swell at all. Diagnostics stay
  behind `REG2_3D_WATERDBG=1` (one `[waterdbg] 2D prims: N textured, M water (list holds K)` line a second).

- **Next session**: the plan for the next run is the "Open items" section at the end of this file (the user's list: crane mast draw
  range, pickups' tailgate/screens/cockpit, rounded screens on every car, Schmidt's tail, wheels and arches, sprite
  detail pass, lacquer, camera in narrow passages, NPC knockdown poses, player vest, weapon skeleton, the void at the
  map edge, the HUD vehicle sprite, a Vulkan assessment, the top-down engine's stack, docs review, a MinGW Windows
  build and a code-review list of further improvements).

## Turn 260 — crane mast range, pickup body, rounded screens, Schmidt tail, lacquer blur, map-edge sea, HUD car sprite

- **Crane mast no longer fades at the body draw range.** The mast model (`obj_137.glb`, drawn by `AddCraneArt`) faded
  out with `FadeAt(viewDist)` at the game's ~10.6-cell body range because the model pass fades every instance except
  trees. `Instance` gained `mAlwaysDrawn` (new optional `Add(..., alwaysDrawn)` parameter, default false); `AddCraneArt`
  passes true for the mast, which is placed from the crane pool rather than from the game's own sprite hook, so it
  stays drawn at any distance. Test: `REG2_3D_TESTCRANE=<x>,<y>[,<a>]` and walk 10–20 cells away.
- **Pickups (41 Pickup, 69 U-Jerk Truck) finished.** `build_car.py` `build_cabbox`:
  - **Tailgate**: the flat rear wall is now a real hinged panel — a thick `PAINT` slab standing proud of the bed's
    inner wall with a wider top lip, two `CHROME` hinges at the bottom corners, a `CHROME` handle at the top and two
    pressed `TRIM` ribs; the inner wall stays `TRIM`.
  - **Screens**: the cab windscreen is a rounded pane laid with `add_screen_glass_panel` (measured band, fallback
    0.82, `glass_band_params` corners) with the sprite's centre post (`add_windscreen_split`) when
    `windscreen_split`; the pickup's rear screen is new — two rounded panes (`add_flat_glass_pane`) split by a centre
    pillar above the bed headboard.
  - **Cockpit lowered**: pickup profile `height` 0.84 → 0.72 (both pickup specs and `tools/cars/vehicle_profiles.py`);
    the cab roof drops from 0.469 to 0.402 cells, the bed rim scales with it.
- **Rounded screens on every car.** `glass_band_params` caps a measured band at 0.90 of the half width (29, 39, 47,
  48 had bands ≥ 1.0 that ran the glass over the roof edge). The cab-box (truck/tow/pickup/wreck-truck) and tractor
  builders now lay their windscreens as `add_screen_glass_panel` panes with `glass_band_params` widths and rounded
  corners instead of painting the whole raked face glass, and add the split post from `windscreen_post` (trucks, the
  SX tractor, the Beetles, the Buggy); one-box, three-box and beetle already used the rounded panel path. All 83 car
  models rebuilt and staged.
- **Schmidt (36) tail finished and smoothed.** `tail_sink()` now tapers the plan smoothly from the sprite's own tail
  section (row 87) to the tip and rounds the last centimetres in both plan and height (no flat chop, no double
  shrink of the already-narrow last station); the teardrop cone closes onto the sunk tail. The diffuser, strakes,
  twin exhausts and rear fins are measured off the actual tail surface (`tub_half`/`tub_h` at each station) instead
  of one `tail_w` factor: the fins follow the sloping deck, the exhausts sit under it, and the rear lamps are placed
  on the sunk tail through `add_lamps(..., rear_hook)` instead of floating at belt height.
- **Lacquer paint receives a stronger blur.** `BlurPaintTexture` (models3d_draw.cpp) runs after `UpscaleLanczos` on
  the car plan texture (not rim/end or the class map): a separable Gaussian with sigma 0.55 source texels × upload
  scale (so the strength is identical at 2×/4×/8×), premultiplied so the silhouette stays clean. `REG2_3D_CARBLUR`
  overrides the sigma (0 disables). This blends the magnified single sprite texels into a smooth shade gradient.
- **HUD car preview skips the car the player is in.** `frame3d.cpp` no longer calls `NoteTppCar` for the car matching
  the player ped's `get_car()`, so aiming the TPP camera at your own ride does not draw its sprite above the radar.
- **Map edge: open sea.** `world3d.cpp` `EnsureOcean` builds a flat water ring around the 256×256 level at the level's
  own `sWaterSurfaceZ` (rebuilt when a level changes, freed in `Reset`), textured with a water tile of that level and
  drawn through the same water shader/reflection as the ponds, reaching 600 cells so the fog dissolves it into the
  horizon — the void left by the removed border wall now reads as water.
- **Still open** (see "Open items" at the end of this file): wheels/arches audit, per-car sprite detail pass, camera in
  narrow passages, NPC down states, player vest, weapon skeleton, Vulkan/stack review answers, MinGW build, docs
  review and the code-review recommendations.

## Turn 261 — Schmidt clean-up, CodeGraph index, wheel arches on every vehicle

- **Schmidt (36): the grey rectangle under the cockpit is gone.** That box was the three-box interior box (`build_threebox`
  `shape=="hypercar"` block), which stuck out above the tail as the tail sank. For the hypercar it is now clamped
  inside the tub (`tub_h - crown`, `0.74 ×` the half width, floor 12 mm above the base), so it never pokes through.
- **Schmidt canopy widened sideways and seated on the lid.** The greenhouse's full-width factor `kFull` went 0.60 → 0.82
  and its bottom now follows the crowned tub lid (`tub_h - TUB_CROWN*(tub_h-base) - 0.004`) so the dome wall is
  embedded across the crown instead of hovering on a chord.
- **Nothing floats on the Schmidt any more.**
  - New `tub_lid_y(x, z)` (crowned parabola on the hood, flat `tub_h(z)` on the sunk tail) plus `lid_patch(...)` place
    the headlights on the hood and the tail lamps on the tail deck as curved `LAMP`/`LAMP_REAR` patches
    (`add_lamps(..., front_hook, rear_hook)`), instead of ledge boxes.
  - The trunk ornament in `add_measured_details` is skipped for the hypercar (it hovered over the sunk tail); the
    nose/tail hydraulic boxes and the rear bumper slab are skipped for the hypercar too.
  - Side markers take an optional `top_of` surface and clamp into the flank (`min(y, top_of(z) - 1.4·h)`, skipped below
    `base + 8 mm`); the mirrors of the teardrop are placed against the greenhouse arch via the new
    `canopy_half_at(z, y)`; door handles sit flush on the flank.
  - Diffuser strakes and exhausts are measured off the tail surface (`diff_bottom`, `tub_h(ex_z)`); the turn-260 rear
    fins were removed (they read wrong on the sunk tail); the front bumper strip, guards and indicators follow the
    curved bumper sweep (`z_at(x, proud)`) in six segments instead of standing off the nose.
- **CodeGraph wired into the repo.** `codegraph init` indexed the tree (838 files, 24 445 nodes, 72 605 edges in
  `.codegraph/`, the folder is git-ignored); `.vscode/mcp.json` starts `codegraph serve --mcp` for Copilot Chat and
  `docs-3d/README-3D.md` has a new "CodeGraph" section with the `explore` / `query` / `callers` / `node` recipes.
- **Wheel arches on every vehicle (open-items item 5).**
  - `arch_liner` ring is clamped at `2 mm` above the ground so the drum never dips below the wheel centre line's plane;
    its radius grew to `arch_radius + max(18 mm, 5 % of the wheel width)`, which closes the black ring that showed
    between tyre and body on every model (the loft cut is per face midpoint, so the hole reaches about half a face past
    the circle).
  - `dense_z(..., reach_scale)` now stretches the extra station band by the vehicle's `wheel_scale`; `build_onebox`
    computes the wheel/arch sizes before its station list so the vans (1.30) get stations over their larger arch.
  - The cab box (`build_cabbox`) adds arch stations to the cab loft and to the cargo loft, and pickups / tow trucks keep
    their cargo arches: the bed side panel is cut by the arch circle (`bed_bottom(z)`), with extra stations along the
    arc and a TRIM lip closing the cut edge between the outer and inner face, so the rear wheel no longer overlaps the
    bed side.
- All 83 car models rebuilt; `tools/audit/audit_car_models.py` reports the same 8 pre-existing trailer/coupling
  overhangs (006, 055, 059, 060, 061, 064, 065, 066), no new ones; assets staged (`reg2_assets`).
- **Still open** (see "Open items" at the end of this file): per-car sprite detail pass (6), camera in narrow passages (8),
  NPC down states (9), player vest (10), weapon skeleton (11), Vulkan/stack answers (14, 15), docs review (16), MinGW
  build (17) and the code-review recommendations (18).

## Turn 262 — camera: smaller pitch turn, boom slide along a grazing wall

- **The pitch fit takes the smaller turn.** `BestBoomPitch` (`Source/3D/frame3d.cpp`) used to return the first
  passing branch: the lift over the character whenever it found any pitch that cleared (up to 1.60 rad), and only
  fell back to flattening under a ceiling otherwise. In a passage tight on both sides the lift's offset grew past
  the duck's and the answer stepped across from one branch to the other. Both branches are now solved by the same
  bisection and the **smaller offset wins**, so the hand-over happens where the two offsets are equal and the
  pitch moves continuously; the `fabsf(fitOffset - sFitOffset) > 1.2f` instant snap is gone (the offset is always
  eased: 0.06 s in, 0.24 s out), while `Clearance()` at the pitch actually drawn still keeps the eye out of the
  level.
- **The boom slides along a wall it grazes.** New `BestBoomYaw`: when the clearance at the player's own yaw comes
  up short of the boom length kept so far, it bisects ±`kCameraYawNudgeMax` (0.12 rad) for the nearest yaw that
  restores that length and eases the boom's yaw there (0.06 s / 0.24 s back). This is the grazing case: a boom
  nearly parallel to a wall face changes its clearance as `1/sin` of the angle, so a hair of a mouse turn used to
  cut the camera in by half a cell. `sYawFit` is added to the view yaw in `BuildCamera` and returned by
  `CameraYaw()`, so the aim and the movement frame agree with the picture; the slide is off in the 2D view and for
  the script camera (`yaw`/`pitch`/`dist`), and can be forced or disabled with `REG2_3D_FITYAW` /
  `REG2_3D_NOYAWFIT` (A/B measurement).
- **Measured** (windowless runs, `REG2_3D_CAMDBG=2`, hidden instance in `/tmp/adump` — the test folder with its own
  `skip_frontend` registry, so no window appears on the desktop):
  - a slow spin in place (0.008 rad/frame) on the docks road at cells 160,17 / 154,17 / 150,18 / 145,18 with the
    vehicle-length boom (`REG2_3D_DISTSCALE=2.5`): always clear (1.95) except 0.83 at the quay corner, frame-to-
    frame boom move ≤ 0.025;
  - a fast spin (0.05 rad/frame, 10 spots incl. the dock corners 158,21 / 161,22 / 163,21 / 147,24 / 155,23):
    max frame-to-frame boom move 0.150 with and without the slide, the slide engaged up to 0.049 rad with no
    new moves (yawfit delta ≤ 0.013 rad); the spots that pin the boom at 0.02 are closed corners where no yaw
    within the cap clears;
  - the 12 s walk-and-spin drive: the one large move (0.78 → 0.08 in a frame) is the hard clamp when the character
    drops off the quay (the focus z falls a cell a frame) — a genuine clearance loss, identical in both runs.
- **New test switch**: `REG2_3D_DISTSCALE=<f>` sets the boom length multiplier (1 on foot, 2.5 in a car, 3 in a
  tank) so a script can sweep the vehicle-length boom against walls without getting into a car.

## Turn 263 — the player's shirt under the vest (walk twist)

- **Cause.** The tactical vest (`ped_vest`), the shirt placket and its buttons were all weighted to the `Chest` bone
  while the shirt torso under them is split across `Spine`, `Spine2`, `Spine3` and `Chest` (a loft per bone). On a
  walk the waist twists by the chain (Pelvis `+0.10`, Spine `−0.05`, Spine2 `−0.04`, Spine3 `−0.04`, Chest `−0.10`
  rad × `amp·stride`, `JointAnim`), so the chest-rigid vest and placket rotated up to ~0.2 rad against the shirt
  at the waist and the shirt's front came out through the vest.
- **Geometry.** The placket also stood 5–8 mm proud of the shirt front (the vest sits only 2–5 mm off it, and at
  its hem just 0.4 mm), so it poked through the vest even standing still.
- **Fix** (`tools/models/blender/build_ped.py`):
  - `loft()` takes a per-profile bone (fifth element of a profile) and `body()` a per-ring bone (fourth element of a
    ring); the caps follow their ring.
  - `vest_rings` carry the bone the shirt wears at each height (`Spine` at the hem, `Spine2`, `Spine3`, `Chest`) with
    extra rings at the shirt's own bone seams (waist, waist + 0.014), so the vest bends where the shirt bends; the
    belly pouches moved to `Spine3`, the back webbing takes `Spine2` below the waist seam and `Chest` above it.
  - The placket's rings and buttons take the same bones by height, and the placket lies ~1.5 mm off the shirt
    (was 5–8 mm), the buttons ~2.5 mm; the vest hem ring is 2 mm deeper (0.0350 → 0.0372) so the placket passes
    inside it.
- **Measured** (Blender, shirt vertices outside the vest shell, by ray from the posed spine axis): old model —
  16 at rest (worst 4.3 mm), 27 in the walk twist (5.1 mm), 25 at twice the walk twist (15.6 mm); new model —
  0 at rest, 1 at the walk twist (0.4 mm), 6 at twice (6.7 mm). All three ped models (000/158/316) rebuilt and
  staged; the pose render shows the chest clear of the shirt strip.

## Turn 264 — vehicle shadows, soft moon shadows, NEXT-PLAN merged, push made automatic

- **The 3D sun/lamp depth maps keep the side that faces the light.** `frame3d.cpp` drew the models in the far sun
  pass and in every lamp tile with `glCullFace(GL_FRONT)`, so the map stored the *far* side of every body — a depth
  a car's height below its roof — and a vehicle's shadow came out a short stub that did not touch the car. Both
  passes now draw the models with culling **off**; the model drawer sets that state itself
  (`models3d_draw.cpp` `Draw`: `if (shadowPass || lampPass) glDisable(GL_CULL_FACE)` before `glUseProgram`) instead
  of inheriting it from the caller, which is also what the sprite cards in the depth pass need.
- **Glass casts a shadow again.** Turn 253 skipped glass meshes in the depth passes (the 2 mm-off panes laid a bar of
  shadow along every pane edge on the roof rails and the bonnet). New uniform `uShadowPush` in the model vertex
  shader (`w += nrm * uShadowPush`) with `glassPush = -0.020f`: a glass mesh is drawn in the depth passes like the
  rest but pushed 2 cm into the body, so a pane over paint never reaches the map ahead of the paint while a canopy
  that *is* the body's surface — the bubble (046), the teardrop (036), the canopy cars, the beetle domes — casts its
  own silhouette.
- **The moon's shadow is a penumbra.** `BuildSun` (`frame3d.cpp`): `moonStrength` 0.75 + 0.20·`moonRise` →
  `0.28 + 0.14·moonRise`, the shadow floor `sun.mShadeLo` 0.50 + 0.16·night (0.66 at full night);
  `UploadLight` (`pass3d.cpp`): `mShadowSoft` (the 5×5 kernel's tap spacing in texels) 1.0 + 2.4·night = 3.4.
  Verified with hidden runs at hour 1.5 and 2.5 (`gameapi.py hour`, `shot`): the shadow is a faint, wide smudge
  instead of the sun's crisp shape; the street-lamp shadows are untouched (their own pass and bias).
- **Vehicle shadow still hollow — open.** With `REG2_3D_SHADOWVIEW=1` (mask, `REG2_3D_NOMODELS=1` so the body does
  not hide its own footprint) the shadow of a car comes out as a **ring**: the two flanks of the saloon (car 1) cast
  two bands, the bubble (046) a frame, and the middle of the footprint stays lit. Measured with a temporary debug
  (`uShadowView` 2 printed the map depth against the receiver's at the centre tap): the map holds the *ground* there,
  i.e. only the car's lower body is in the depth map, not its roof/cabin. It is not the culling and not the glass
  push (the same ring with culling on, with culling off, and with `glassPush` 0), and not the world occluding it
  (the same ring with `PortWorld3D::Draw` skipped in the near pass). A **pedestrian casts nothing at all** in the
  same mask (hour 15.5, the body at the focus, `REG2_3D_NOMODELS=1`: the ground around it stays white), so the whole
  model depth path only carries the lowest few centimetres of a body — as if the height were lost there. The world's
  own geometry casts a complete shadow in the same map, so the difference is inside `PortModels3DDraw::Draw` under
  `uShadowPass`; the next step is to find where a model's height drops out of that pass.
  **The user's request for complete vehicle shadows is therefore only half done.**
- **`docs-3d/NEXT-PLAN.md` merged and deleted.** All 18 items now live in the "Open items (merged from NEXT-PLAN.md,
  turn 264)" section at the end of this file, with their DONE notes kept; the pointers in `STATUS-3D.md`
  (turns 259, 260, 261) and `PLAN-3D.md` were rewritten to that section.
- **The repo now pushes itself.** Four commits (t260–t263) had been sitting on the local disk for seven hours: the
  workflow scripted `git commit` and never `git push`. `tools/repo/git-hooks/post-commit` pushes `main` in the
  background after every commit (`REG2_NO_AUTOPUSH=1` disables it) and is installed with
  `git config core.hooksPath tools/repo/git-hooks`; `.github/copilot-instructions.md` states the per-turn rule
  (commit, push, then `python3 tools/repo/upstream_report.py --check`), the docs to update and how to run the game
  windowless.

## Open items (merged from NEXT-PLAN.md, turn 264)

The user's list from the end of turn 259 with what the sessions since then found. The 3D docs (`STATUS-3D.md`,
`README-3D.md`, `PLAN-3D.md`, `TEST-API.md`, `VULKAN-3D.md`) are up to date through turn 324.

1. **[DONE — turn 260]** Crane mast drawn only from close (draw range): `Instance::mAlwaysDrawn` + `Add(..., true)`
   in `Source/3D/frame3d.cpp` (`AddCraneArt`), so the map-tree exemption covers static decor models too.
2. **[DONE — turn 260]** Pickups (41 Pickup, 69 U-Jerk Truck): tailgate panel with lip/hinges/handle/ribs, split
   rounded front and rear screens (centre pillar), pickup height lowered (`build_cabbox`, `build_car.py`).
3. **[DONE — turn 260]** Rounded screens on every car: cabbox/tractor screens via `add_screen_glass_panel`, split
   posts for truck/tractor/beetle/buggy, band cap 0.90, all 83 models rebuilt.
4. **[DONE — turn 260]** Schmidt (36) tail: `tail_sink` smooth taper + rounded tip, fins/diffuser/exhausts follow
   the tail surface, tail lamps on the sunk tail. (Turn 261 also removed the grey interior box under its cockpit.)
5. **[DONE — turn 261]** Wheels and wheel arches on every vehicle: `arch_liner` clamped 2 mm above the ground and
   grown to `arch_radius + max(18 mm, 5 % width)`, `dense_z(reach_scale=wheel_scale)`, arch stations + bed-side arch
   cut (`bed_bottom`) and cargo arches in the cabbox; `audit_car_models.py` reports only the 8 pre-existing trailer
   overhangs (006, 055, 059, 060, 061, 064, 065, 066).
6. **OPEN — another sprite pass: details and ornaments per car.** Focus on the bonnets/grilles ("maski"), extract
   what the sprite draws and give each car its own features. Partly done since: the window screens taper/split/V-apex
   (turns 311–314), the end panels and truck windscreen (turn 318), the roof as paint and the wheels clear of the body
   (turn 323); the per-car ornaments/bonnet details remain. The details must sit on the body (no floating trim) —
   turn 258 removed the belt strip, the measured vent plates and the belt-height mirror box for exactly that reason.
7. **[DONE — turn 260]** Lacquer: `BlurPaintTexture` after the Lanczos upscale (sigma 0.55 source texels × scale,
   `REG2_3D_CARBLUR`) on top of `REG2_3D_CARPAINT` / `REG2_3D_CARTEXSCALE`.
8. **[DONE — turn 262]** Camera through narrow passages: `BestBoomPitch` takes the smaller of the lift/duck turns,
   the fit offset always eases, new `BestBoomYaw` slides the boom up to 0.12 rad along a grazing wall (`CameraYaw()`
   includes it); switches `REG2_3D_DISTSCALE`, `REG2_3D_NOYAWFIT`, `REG2_3D_FITYAW`.
9. **OPEN — NPC down states.** NPCs still stand after being shot, thrown out of a car or hit; the top-down sprite
   falls. `PedIsDown` reads the animation state and `ProneAnim` (turn 258: arms roll in the body's plane) exists.
   Remaining: trigger the prone pose from every knockdown source (death, car-exit throw, collisions) and fix arms
   still detaching from the body in that pose. Switches: `REG2_3D_TESTPEDMODEL=<ped>`,
   `REG2_3D_TESTPRONE=<fall>[,<dir>[,<pose>]]`.
10. **[DONE — turn 263]** Player model and the vest: vest, placket and buttons weighted per spine bone, placket
    recessed to ~1.5 mm, vest hem 2 mm deeper (shirt-outside-vest vertices 16/27 → 0/1).
11. **OPEN — weapon hold and walk animation — more bones.** The body is still stiff: add skeleton joints (spine,
    shoulder/upper-arm twist, wrists) in `BuildBones` / `JointAnim` (`Source/3D/models3d_draw.cpp`, ~3900–4800).
12. **[DONE — turn 260]** TPP map edge: `EnsureOcean` water ring at the level's water height, drawn with the water
    material.
13. **[DONE — turn 260]** Vehicle sprite above the radar: `NoteTppCar` is skipped for the car the player ped is in.
14. **[DONE — turns 278–323]** Optimisation and a Vulkan migration assessment: the full design, audit and stage
    log are in [VULKAN-3D.md](./VULKAN-3D.md); the Vulkan backend renders the whole 3D frame (V1–V5, turns 280–292),
    one renderer at a time (t306), cached assets/shadow maps/readback (t309–t317) and the opt-in shared image (t321).
    Remaining Vulkan work is tracked under item 21.
15. **OPEN — what is the top-down engine written in, which libraries can be upgraded?** Game logic is the original
    GTA2 C++ (reG2 decompilation), the port layer is `port/` (SDL3, OpenGL, Enet, SDL3_image, bzip2, zlib,
    libarchive, unshield); check `port/CMakeLists.txt` and `3rdParty/` for pinned versions and list the bumps.
16. **[DONE — turn 324]** 3D documentation review: `STATUS-3D.md`, `README-3D.md`, `PLAN-3D.md`, `TEST-API.md`,
    `UPSTREAM-3D.md` and `tools/README.md` checked against the code (paths, runtime sheets, switches, open items).
17. **[DONE — turn 275]** Windows (llvm-mingw) and Android cross builds: `reg2.exe` (stripped, with OpenAL32,
    ANGLE and the 3D assets) and both APKs built into `release/release-windows` / `release/release-android`; the
    toolchains and libraries live in `build/tools`. Details in the turn 275 section and README-3D.
18. **OPEN — code review, propose further improvements** for the 3D layer.
19. **[DONE — turns 268-270]** The billboard props the user pointed at: car crusher pistons and housings
    (`crusher_piston_142` → `obj_142.glb`, `crusher_piston_base_150` → `obj_150.glb`) and the stair roadblock
    (`roadblock_21` → `obj_21.glb`), built by `tools/models/blender/build_props.py`, mapped in the sprite hook, with
    `REG2_3D_TESTOBJ=<idx>[,<idx>…]` to spawn them for a check; `build_models.py` rebuilds the object props too.
    The rest of the 173 object sprites are still billboards — more will be modelled as the user finds them.
20. **[DONE — turn 277]** Android TPP on the phone: the fill-rate profile (`REG2_3D_RENDERSCALE` 0.5, shadow map sizes
    and snap, PCF radius, cloud shadow, sky cloud march, post and reflection off by default on Android), verified
    pixel-identical on the desktop defaults and 270 -> 1085 fps on this machine.
21. **OPEN — the 3D view to Vulkan (turn 278–283).** Stage 0 (turn 278, audit 279), **V1 (turn 280)**, the
    rest of task 0 (turn 281: every GL 3D program now lives in `Source/3D/shader/`, the Vulkan sky wrappers include
    the shared sky body), **V3 world-only** (turn 282: the sun far/near maps and the 4x4 lamp atlas rendered as
    depth-only passes of the world batches and sampled by the colour pass; `REG2_3D_NOMODELSHADOW=1` makes the GL
    maps world-only for the comparison; maps 0.04–0.15/255 mean by day/night, lamp shadows within an edge texel) and
    **V2 part 1** (turn 283: the model program's meshes in Vulkan through a capture of the GL draw loop — uniforms
    read back with `glGetUniformfv`, five texture units, a dynamic `ModelFrame` block, shared `shader/models.*.glsl`
    with Vulkan wrappers; `vkmodels`/`glmodels`; ped 0.25/255, car 0.11/255) and **V2 part 2** (turn 284: the sprite
    program's quads — cards, flames, effect quads — captured with a shared sequence number so they replay in the GL
    order, five blend/depth pipelines, `SpriteFrame` block; ped + sprites 0.19/255, effect quads 0.083/255) and the
    **V3 casters** (turn 285: the models and sprite cards captured from the GL depth passes and replayed into the
    Vulkan shadow maps, `mPass` per far/near/lamp-slot, depth-only model/sprite pipelines; full-picture
    `vkmodels`/`glmodels` 0.085–0.17/255 without `NOMODELSHADOW`) and the **reflection target** (turn 286: the water
    mirror rendered by Vulkan's `WorldShot` in `mReflectionMode` — colour clear transparent black, sky skipped, the
    GL reflection cull of the world batches, the reflection's own model/sprite draws; command `vkreflect <png>` vs
    GL `REG2_3D_REFLECTIONSHOT`; 0.071/255 mean, 0.12 % > 8) and the **mirror in the colour pass** (turn 287: the
    persistent half-size target the Vulkan colour shot samples at binding 6, rendered first inside the `vkmodels`
    shot; `row14.w` on; a water view changes 959k px between reflection on and off) and the **V4 post pass** (turn 288:
    depth of field, motion blur, god rays and lens flare over the Vulkan colour and depth images; `vkpost`/`glpost`,
    0.21–0.37/255 mean) and the **per-frame composite** (turn 289: `REG2_3D_VULKANFRAME=1` renders the Vulkan picture
    every frame and draws it into the game's target in place of the GL one; composed `shot` 0.53/255 mean) and the
    **V5 world cache** (turn 290: tiles, water map, dummy texel and the world vertex buffer kept across shots, keyed by
    the bake generation; per-frame path 259 → 646 frames in 60 s) and the **shadow map cache** (turn 291: the two sun
    maps, the lamp atlas, their render pass, framebuffers and sampler kept across shots; 658 frames in 60 s, without
    shadow maps 783 — the passes themselves, not their allocation, are the cost) and the **AO volumes** (turn 292: the
    top-down view's baked ambient occlusion reaches the Vulkan world pass as two 3D images at bindings 9/10 with row 23
    of the frame block; `vkmodels`/`glmodels` 0.09/255, `vkpost`/`glpost` 0.081 — the GL 3D world got the same AO the
    same turn) are in:
    task 0 part 1 — the shared GLSL (core, camera, light, lighting, world vertex/fragment main bodies) moved to
    `Source/3D/shader/*.glsl`, embedded as strings for GL (`tools/vulkan/text-to-header.cmake`) and included by the
    Vulkan SPIR-V; the Vulkan world pass (`Source/3D/vk3d.cpp` `WorldShot`, `vulkan3d/world.vert.glsl/.frag.glsl` +
    `world_frame.glsl`) with the frame block `GetWorldFrameValues` (24 rows since turn 292, shared with `UploadLight`), the two
    std140 light tables, mips, cut-out depth bias; commands `vkworld <png>` and `glworld <png>`; `REG2_3D_VULKAN=1`
    retains the CPU copy of the batches/tiles. Verified: world geometry agrees with the GL 3D target to 0.002/255
    mean, clear sky 0.003, clouds differ ~3.5/255 (the `sin` noise hash rounds differently in the two compilers).
    **One renderer at a time** (turn 306: `PortPass3D::VulkanOnly()` — with `REG2_3D_VULKANFRAME=1` the GL 3D passes only
    feed the capture and nothing is rasterised on GL; picture identical to the both-renderers mode to 0.004/255; GL
    passes 8.6 → 3.8 ms/frame; `REG2_3D_VULKANBOTH=1` keeps both).
    **This session (t309–t321):** readback in cached host memory (24.6–32.5 ms → 2.0–2.7 ms) and no flipped copy;
    one Vulkan image per captured texture + one vertex/index buffer per (model, mesh) (build 10.4–13.9 → 1.8–2.0 ms a
    shot), plus the model-caster group bug that kept every model caster out of the Vulkan shadow maps; the shadow maps
    drawn once per frame instead of once per shot; the shared-image hand-off built end to end and left **opt-in**
    (`REG2_3D_VKSHARED=1`, 84 vs 76 fps) because the GL import samples empty on this Mesa EGL/GLES context — the
    EGLImage route with a DRM modifier is the next step there. Frame 81–85 ms / 12 fps → 16 ms / ~61 fps (idle).
    Remaining: the EGLImage route for the shared frame, the per-shot build (~2 ms: shot objects kept across frames),
    the GL capture loop (`far shadow` 1.6–1.9 ms a frame), then Vulkan by default with the GL passes retired.
    **Turn 331** closed the per-shot build (shot objects cached per configuration; Windows build 35–42 → 2.1–2.7 ms,
    colour shot 47–54 → 8–11 ms) and made the backend build and run on the Windows host (`glslc.exe` staged in
    `build/tools/glslc/bin`); the shared-image hand-off (Linux EGLImage, Windows NT handle), the GL capture loop and
    Vulkan-by-default are left. **Turn 332** culled the Vulkan lamp shadow passes by the lamp's reach (GL's own test;
    11 386 batches in 18 passes instead of ~148k; reflection shot gpu 21–33 → 4.8–6.9 ms) and **turn 333** took the
    `glGetUniformfv` round trips out of the GL capture loop (the model loop's setters record the uniforms on the CPU;
    capture 27–33 → 2.0–2.1 ms, frame 47–50 → 23–25 ms, fps 18–20 → 40–43). Details and the inventory are in
    [VULKAN-3D.md](./VULKAN-3D.md). **Turn 334** built the shared frame's Windows side (Vulkan export + GL import
    work, AMD's `GL_EXT_memory_object` has zero tiling types → opt-in path blocks itself), **turn 335** tracked the
    capture's texture bindings on the CPU (capture 2.0 → 1.0 ms, fps 47–50), **turn 336** pinned the Windows `vkpost`
    noise on the `D32_SFLOAT` sample (`REG2_3D_VKPOSTFLAT=1` A/B) and **turn 337** scoped its fix (R32_SFLOAT colour
    attachment written with `gl_FragCoord.z`); that fix is the next job before Vulkan-by-default on Windows — the
    handoff state and the exact steps are at the end of [VULKAN-3D.md](./VULKAN-3D.md).
22. **OPEN — old item 20's remaining device checks**: `adb logcat | grep render3d` for the `light budget` line and
    any `link error`, `REG2_3D_PROF=1` for the per-pass timings if the frame rate on the Mi 9 Lite is still low. Turn 276 made the light tables uniform blocks (the world/model shaders did
    not link on a GLES 3.0 phone: 1152 fragment uniform vectors against 224 allowed) and cut the Android defaults to
    96 dynamic lights + 8 lamp shadow slots. Still to check on a phone: `adb logcat | grep render3d` for the
    `light budget` line and any `link error`; `REG2_3D_PROF=1` for the per-pass timings if the frame rate is still
    low (switches to try: `REG2_3D_DYNLIGHTS=48`, `REG2_3D_LAMPSLOTS=4`, `REG2_3D_NOLAMPSHADOW=1`); and if it is still
    too slow, rendering the 3D target at a fraction of the frame size (`TargetWidth/TargetHeight` in `pass3d.cpp`,
    the post pass reads `sWidth`/`sHeight` already) is the next lever — not done yet, it trades sharpness.
23. **OPEN — drop the simple car path from the build** (turn 295): `tools/models/build_models.py` runs
    `tools/cars/cars.py --out <models>/cars`, which writes a simple GLB per car (`cars.build_car`, the global
    `PROFILE`, no shipped model comes from it) and the Blender jobs then overwrite every one of them. The specs
    (`--dump-spec`) are what the build needs; `--out` should go from the call (or the simple `build_car`/`PROFILE`
    from `cars.py`). Left in place this turn.
24. **OPEN — three-box nose grille from `parts.grille.profile`** (turn 296): 21 three-box cars (car/sports/compact/
    limo/wreck) carry a measured grille contour, but `build_threebox` still draws its hardcoded trim box; the
    one-box and cab builders already use `add_front_grille`. The measured profile is one-sided on some sprites
    (Romero −0.08..0.45 of the half width) and needs `symmetrize_profile` before it can drive the nose.

25. **OPEN — `build_car.py` follow-ups from the turn 298 review**: the module globals (`kind`, `style`, `width`,
    `length`, `base`, `belt_line`, `window_top`, `cabin_half`, `DOORS`, `WHEEL_RADIUS`) still make the builders
    order-dependent; a `CarBuilder` holding the spec/state is the gradual refactor the review asks for (not a rewrite
    of the algorithms). Also: timing statistics per generator stage (`REG2_BUILD_STATS`), and a small Python test file
    for the geometry helpers (the negative spec tests of turn 298 are a Blender-script run, not committed tests).
26. **OPEN — the plan texture on the wrong surfaces and the flat lacquer** (turn 301; the fragment is in
    `docs-3d/car-texturing-fragment.md`, the measurements in the Turn 301 section):
    a. arch lips (`add_arch_lips`) and the Beetle fender domes stand over the sprite's wheel pixels and get painted
       with the sprite's tyre/arch colours (measured 2–3× darker than the paint) — give them a material or a plan uv
       that skips the wheel rows, or force the paint lacquer there;
    b. the nose/tail caps sample `uEndTex` with `u` across the width and only a few sprite rows in `v` → vertical
       stripes; taper the caps or paint them from the flank band (`PlanUv`'s `0.26` cap fallback goes with it);
    c. the lacquer (`mix(texel, lacquer, 0.90)`) and the 25-tap above-band average erase the sprite's own shading,
       stripes and vents on the bonnet/roof — lower the lacquer inside a panel (or bring back the analyser's
       high-pass detail the pass comment still mentions);
    d. glass is a flat material tint only (the Stinger/Schmidt dome is one black balloon): put the sprite's measured
       glass band on the dome, paint the rest.

27. **OPEN — the car sheet follow-ups (turn 305; end panels and nose/tail rows done in turn 318, glass still open)**: 26a and 26c are done by the baked sheet (the fender domes and arch
    lips take the flank panel colour; the shader's 0.90 lacquer is gone); 26b is only partly done (the faces inside
    the end band read the end panel, but a van's rounded tail/nose faces just inside the band still sample the plan
    and show the sprite's rearmost rows as stripes — the old shader mapped them the same way); 26d (glass) is
    untouched. Also: the old plan path (`PlanUv`/`PlanRimUv`, the rim/end/class textures, `uPlanPaint`) is still in
    `models.frag.glsl`/`models3d_draw.cpp` behind `REG2_3D_CARSHEET=0` — drop it once the sheet look is accepted, and
    stop `UploadSpriteTextures` uploading the four old textures in sheet mode (it still does).

28. **DONE (turn 329) — global ambient (illuminating) light.** `Shade()` in `Source/3D/shader/lighting.glsl` adds a
    sky/ground hemisphere on top of the flat `uAmbientLight`: `ambient = uAmbientLight + mix(uAmbientGround, uAmbientSky,
    clamp(n.z, 0, 1)) × uAmbientHemi`, multiplied by AO with the rest of the ambient. The weight is `night` (0 in full
    day, so the by-day top-down parity is untouched; 1 at night, 0,5 at dusk), the colours follow the hour (`SunForState`
    in `frame3d.cpp`: night sky blue, dusk afterglow, ground bounce following the sun's tint; `EffectiveSun` scales them
    by the weather's `mAmbientScale`). GL uniforms `uAmbientSky/uAmbientGround/uAmbientHemi`; Vulkan `world_frame.glsl`
    rows 26/27 (`mAmbientHemiSky`, `mAmbientGroundPad`), `kWorldFrameRows` 28. `REG2_3D_AMBIENTHEMI=<0..3>` scales/zeroes
    the weight. Measured on Windows (hidden, 2560×1440, hour overrides, spawn): night (22 h) 24.70 → 31.09 (+25.9 %),
    midnight (2 h) 24.55 → 28.99 (+18.1 %), dusk (18.5 h) 48.69 → 50.04 (+2.8 %), noon identical (weight 0); walls warm
    bounce, road cool sky; top-down frames unchanged. The Vulkan SPIR-V build was not verified on Windows (no `glslc` /
    Vulkan loader there — the backend is compiled out); the shared shader and the two frame rows are the only Vulkan
    change.

29. **DONE (turn 330) — lacquer colour and wheel proportions.** Paint: the metallic sheen (`uMetal`,
    models.frag.glsl) is pigment-tinted and Fresnel-weighted for paint instead of adding ~0.25 of white at a 0.30
    base; the sheet keeps the sprite's shading closer (detail gain 0.62 → 0.85, local 0.10 → 0.22). Sunlit Beamer
    bonnet (160,126,110) → (142,102,84), saturation 0.31 → 0.41, against the sprite's paint median (111,76,59).
    Wheels: `tyre_width` from the sprite's `wheels[].rx` (capped; blobs above 1.1 R are dual wheel/arch smear and
    keep the formula — the tanker and Spritzer failed `check_wheels` otherwise), rim radius 0.47 → 0.50 R, rim
    material no longer merged into `car_chrome`, new colour slots 4 (rubber `kRubber`, art's neutral grey ~0.17)
    and 5 (rim steel from the bright colour). All 83 cars rebuilt, 0 wheel-check failures, carcheck 83/0.

### Notes carried over (turn 259 and later)

- **Top-down water still needs a real verification**: the water flag now comes from the tile number
  (`PortWorld3D::IsWaterLidTile` → `kGbhFlagWater` → `RS_WATER`, `MapRenderer.cpp` + `port/renderer/gbh_api.cpp`)
  and `SceneWater` lifts its Fresnel floor when `uReflectionOn` is 0. `REG2_3D_WATERDBG=1` printed `0 water` for the
  pond at Ukita (its tiles are 600..660, none in the water list 608..619) — find a spot where the 2D view really
  shows the sea and confirm the counter.
- **Mirrored texture**: the gantry-mounted box near cell 147,18 level 3 — TPP shows the art from the other side,
  top-down is right. Look for an object sprite drawn as a flipped quad (or a model with mirrored UVs).
- **Colour parity 2D ↔ TPP**: `tools/audit/audit_colour.py` still cannot match the two views (match < 0.45); 3D is
  about 1.2 × brighter and bluer. Fix the matcher first, then the colour.
- **Bridge/overpass clearance is exactly one cell**: the bake puts the deck's underside at the road top of the level
  below. Trucks were lowered in turn 259 (Truck Cab 0.68, Bus 0.78 of a cell). If a truck still clips, thin the deck
  slab, do not lower the truck further.
- **Ledger check reads committed state** (`git diff <merge-base> HEAD`) — run
  `python3 tools/repo/upstream_report.py --check` **after** committing.
- **Build**: `sh tools/build3d.sh` (binary `release/release-linux/reg2`, assets copied by `reg2_assets` into
  `release/release-linux/assets/`); `tools/models/blender/build_crane_mast.py` builds `obj_137.glb`; car models are
  rebuilt with `blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- assets/specs/cars/car_spec_NNN.json assets/models/cars/car_NNN.glb`
  (loop over all 83; `reg2_assets` stages them next time).
- **Hidden runs only**: the user does not want a game window on his desktop — `REG2_3D_HIDDEN=1` with
  `RECOMPLAUNCHER_DATA=/tmp/adump` (its own registry, `skip_frontend`), driven by `tools/audit/gameapi.py`.

## Turn 265 — shadows reach their casters, shots follow the crosshair, car materials

- **The "hollow vehicle shadow" of turn 264 was a measurement artefact.** The test car stood about 10.6 cells from
  the camera eye (`dist 9` + `TESTDIST 1.6`), which is where `FadeAt` has already faded the body: the depth pass
  dithers its writes by `uFade` (the colour pass blends the same fade), so the map received a quarter of the car and
  the shadow read as a ring. With the car beside the player the shadow is one solid blob under the rear of the body
  (`REG2_3D_SHADOWVIEW=1`, hour 15.5, near cascade). Nothing in the depth path was broken; the earlier note is kept
  here so nobody chases it again.
- **Shadows no longer stand off their casters.** `SceneShadow`/`ShadowTaps` (`scene_shader.cpp`) lifted the receiver
  0.07 cells along its normal and compared with `biasWorld` 0.045; both slide a shadow away from what casts it by
  (lift + bias) / tan(elevation) — 0.115 world at the 15:30 sun, about 17 cm. That is the gap the user saw between
  the crane mast and its shadow, and the same gap on every sprite card. Now 0.02 + 0.020 (~3 cm). Measured with the
  street mask, hour 15.5: the open road stays clean in both builds (mean 0.99977, 0.06 % of the sampled ground below
  0.95 — no acne back), while a car's shadow covers 9.6 % of the sampled street instead of 5.9 %.
- **A sprite's shadow is the card you see.** The depth pass stood the sprite card at the object's own rotation while
  the colour pass draws a billboard facing the camera: turned a quarter of a turn, the shadow belonged to a card at
  another angle, so it slid off the object. The sprite vertex shader's depth branch now builds the card in the
  camera's own right/up axes (`uRight`/`uUp`) — a flat card (the crane's art, a decal) still lies on the ground.
- **Pedestrians cast no shadow — still open.** Measured at hours 15.5, 17.3 and 12 with `REG2_3D_SHADOWVIEW=1`: the
  ground around the player, and around a test ped, stays fully lit (`REG2_3D_TESTPEDMODEL=0`). The depth pass does
  draw them (logged: 15-22 meshes per ped instance, fade 1.000, 27 bones), it is not the skinning (forcing
  `uSkinned` 0 in the depth pass gave identical pixels) and it is not the caster cull. Next: find where a kind-1
  model's depth write goes.
- **TPP shots leave along the crosshair.** Every weapon read its direction from the body's facing
  (`Weapon.cpp`: `mpPed->GetRotation()`, and `Ped::ComputeAimAngle` returning `mFacingAngle`), and the body turns
  towards the aim at the game's own turn rate — so a swung view missed: the shot left along the facing the body was
  still turning away from. New `PortTwinStick::FreeAimAngle` / `ShotAngle` (`port/src/twin_stick.cpp`) return the
  camera yaw as the game's Ang16 (the same convention `SetAim` uses), and the four fire sites — flamethrower,
  shotgun, pistol/generic and the smg (through `ComputeAimAngle`) — use it. The body still turns at the game's rate.
  The car's roof gun (`AimTurret`) still turns at `kTurretStep`; not measured yet.
- **Car materials get their own surface.** The model already carries the split (`tools/models/blender/build_car.py`
  `MATERIALS`: `car_paint`, `car_glass`, `car_trim`, `car_chrome`, `car_lamp`, `car_lamp_rear`, `car_underbody`,
  `car_tyre`, `car_rim`, `car_bumper`, the door and turret variants); the renderer was shading tyre, rim, chrome and
  trim with the same defaults (spec 0.10, shininess 48). Now (`models3d_draw.cpp`, per material name): rubber
  `car_tyre` 0.025 / 10 (broad, never sparkles), `car_chrome` + `car_rim` 0.62 / 190 with the metal mirror term at
  `uMetal` 1.9 (lacquer stays 1.0), lamp lenses 0.46 / 150, `car_trim` + `car_underbody` 0.07 / 26.
- **Windscreens, checked rather than changed**: the sprite scan flags a split front screen on 41 of the 83 cars
  (`windscreen_split`) and every body builder adds the post (`build_beetle`, `build_threebox`, `build_onebox`,
  `build_cabbox`, `build_tractor`); the bowed screen comes from the sprite's own `windscreen_bow` and is applied as
  `windscreen_warp` (measured for 31 specs, 15 of the 17 coupes). What is left is the cars the scan could not
  measure — a per-car pass with the sprites at hand, not a blanket change.
- **Where the 3D layer lives: decided to stay.** `Source/3D` (the fork's own 48 files) and `assets/models` keep
  their place: moving them would rewrite include paths inside five upstream `port/` files (the ledger's marked
  hunks) plus 18 doc and script references, for no functional gain. `docs-3d/README-3D.md` now has a short "where
  the 3D layer lives" note so the layout is written down.
- **Still open from the user's list**: 3D models for the sprite objects that are billboards today — the car
  crusher's pistons and centre spot (`crusher_piston_142`, `crusher_central_spot_143`, `crusher_piston_base_150`),
  `roadblock_21` by the stairs, and the crane's own parts. `PortModels3D::FindObject` already has the pattern (the
  crane mast, the phone, the traffic light): build the GLB under `tools/models/blender/build_*.py`, return it from
  the sprite hook and hide the sprite.

## Turn 266 — the car fleet gets an audit, rubber gets its own material

- **The tyre material was being merged away.** `build_car.py` ends with a "fewer materials, same look" pass that
  folded `car_tyre` + `car_underbody` into `car_trim` and `car_rim` into `car_chrome` — so the renderer's rubber
  branch added in turn 265 had nothing to match: the models carried no `car_tyre` at all (0 of 83). The merge now
  keeps the tyre (`car_tyre`), still folds the underbody into trim and the rim into chrome. All 83 models rebuilt
  and staged; every model now has `car_tyre` (480-1200 triangles).
- **New tool: `tools/audit/carcheck.py`** — the fleet-wide consistency audit the geometry audit is not. Per car it
  reads the GLB and reports the materials it carries, the windscreen's own bow (sampled on the model's front glass),
  whether a split-screen post stands proud of that glass, and how far the tyres sit outside the body's flank;
  flags missing materials, a missing post where the sprite has one, a tyre outside the flank. `--json` for the
  numbers, `--only` for single cars, `--all` for the whole table. The bow column is a screening number (the model is
  sampled half way out, the sprite at its outermost column, and the builder's screen is a quartic), not a verdict.
- **What it says about the fleet (83 cars, 2 flagged)**:
  - materials: paint, trim, glass, chrome, lamps and rubber on every car that has them (a trailer has no head lamp,
    the tank no bright trim — those are `OPTIONAL`);
  - split screens: the post is in the model for every car the sprite scan marked `windscreen_split` (41 of 83);
  - tyres: inside the flank on 81 of 83; the two tractor units (63 `Truck Cab`, 64 `SX`) stand 2.2-2.3 cm proud;
  - windscreens: the bow the sprite measured (31 cars, 15 of the 17 coupes) is in the mesh — e.g. Meteor 47/48
    0.20/0.20 cells of centre-to-corner set-back at 85 % of the glass half width, Hachura 0.09, Miara 0.09.
- **The flat screens that are left are the ones the scan never measured** (63 of 83 carry a *synthetic* windscreen
  band from the game's `car_info` table instead of the art, `glass.windscreen_measured` false). The builder cannot
  bow a screen whose position came from the table: the fix is in `tools/cars/spritescan.py` (`_measured_windows` /
  `_reconcile_cabin`), then a re-scan and a rebuild — the next step for the cars.
- **Worst plan silhouettes** (`tools/models/modelsheet.py --cars --atlases`, IoU against the top-down sprite):
  trailers 006/061 0.904, tractor 063 0.909, fire truck 017 0.911, tractor 064 0.912 — the tractor overlay shows a
  wider middle band in the sprite and the model standing out at the front corners. Median of the fleet 0.958.
- The sprite atlas was rebuilt from the game for this work (`REG2_3D_DUMPATLAS` -> `tools/atlas/build_atlases.py`,
  into a scratch folder): the car tools and `modelsheet` need it to compare a model with its art. It is not
  committed — the dump lives with the game data.

## Turn 267 — the pause menu keeps the view still, car audit tuned

- **The camera no longer turns behind the pause menu.** `PollMouse` (`Source/3D/frame3d.cpp`) now returns early
  while `PortPauseMenu::IsOpen()`: the window keeps the relative mouse mode while the menu is up, so dragging the
  mouse over it turned the view behind the panel (and the pad's right stick did the same). The motion is drained
  (`SDL_GetRelativeMouseState` into throw-away locals) rather than left to accumulate, or the first frame after
  RESUME would snap the camera round by everything the mouse moved while the menu was open.
- **`tools/audit/carcheck.py`**: the tyre check now measures the tyre against the **whole model's** silhouette at
  that axle, not the paint alone — a truck's wheels are its widest part in the sprite (the tractor units 63/64 were
  flagged at 2.2 cm "proud" when their 0.639 cells of width is exactly the sprite's). The fleet audits clean:
  83 cars, 0 flagged.
- **Pedestrian shadows: closed as working.** The turn-265 note measured no shadow around the player and a test ped
  in `REG2_3D_SHADOWVIEW=1`; the user sees peds casting in both the top-down and the 3D view in game, so the mask
  measurement is what was off, not the rendering (the same thing that made the turn-264 "hollow car shadow": a body
  whose depth write is dithered by `FadeAt` is invisible in the mask before it is invisible on screen). Left alone.
- **Windscreen measurement, mapped for the next pass** (63 of 83 cars still take the windscreen band from the game
  table, `glass.windscreen_measured` false). Why the sprite scan misses it, measured on the art (atlas rebuilt from
  `REG2_3D_DUMPATLAS` for this work): 36 cars find the roof but no band of another colour in front of it; 9 have no
  usable centre profile at all (flat-nosed vans, trains, the tank); 7 *do* find a band but `_reconcile_cabin` rejects
  it against the game table (Wellard, Pacifier, Bulwark, Pickup, Taxi Xpress, SWAT Van, Wreck 5) — the rejection is
  right for at least the Taxi Xpress (its taxi sign reads as glass), so the fix is per car, not a wider tolerance.
  A wider `gap` (0.06 → 0.12 of the body) gained only 2 cars (Schmidt, Wreck 3) and the Schmidt's band came out with
  no glass in the mask at all (`windscreen_band` 0, `bow` null), so it was reverted.

### Turn 267 addendum — the windscreen band found where the art is dark but neutral

- `spritescan._measured_windows` (`tools/cars/spritescan.py`): when the chromaticity test finds the roof but no band
  of another colour in front of it, a second reading on the row's own darkness takes over (`S < 0.60 * ref`, in the
  same gap before the roof) — a windscreen painted dark grey has no hue shift against the paint, so the first test
  never saw it. The fallback is bounded: the band must be 2-16 % of the body's length (the measured screens run
  2-16 %) and its centre within 4.5 % of the game table's front offset (the only other witness of where the cabin
  is). And in `_find_glass_rows` a measured windscreen the pixel classifier finds no glass in is put back on the
  table band — a dark band with no glass is a shadow, not a screen.
- Measured over the fleet: **7 cars gain a measured windscreen, none loses one, no other glass field moves** except
  Jefferson's split post (its band now covers the screen the sprite draws a post on): Wellard 1, Aniston BD4 2,
  Cop Car 12, Jefferson 31, Schmidt 36, Train Cab 60, Truck Cab 63. Rebuilt and staged; plan IoU unchanged
  (0.961 / 0.971 / 0.985 / 0.955 / 0.944 / 0.966 / 0.909), `carcheck.py` still 83 cars, 0 flagged.
- Rejected by the guards and left on the table band: Shark 18 and Pickup 41 (their dark runs are bonnet shadows —
  23 % and 13 % of the body, and 6 % and 5 % away from the table offset), Panto 16 and Wreck 1 73 (bands with no
  glass the classifier agrees with).

## Turn 268 — the car crusher and the stair roadblock get their own models

- **What the user still saw as billboards** near the crane: the car crusher's press and housing
  (`crusher_piston_142`, `crusher_piston_base_150`) and the roadblock by the stairs (`roadblock_21`). Their art is
  top-down only (one fixed frame each: piston 1.00 × 0.88 cells, housing 0.66 × 0.72, roadblock 0.50 × 0.28), so
  standing the card up was never going to read as a press or a barrier.
- **New builder: `tools/models/blender/build_props.py`** — one run writes all three, taken from the dumped atlases
  (`REG2_3D_DUMPATLAS` → `tools/atlas/build_atlases.py`):
  - `obj_142.glb` (252 tri, 1.00 × 0.51 × 0.91 cells): dark teal body, the two pinkish guide rails the sprite
    draws along the sides, a grey ram face at the front and the yellow hazard chevron on the far end;
  - `obj_150.glb` (132 tri, 0.66 × 0.42 × 0.81): the arched housing with the warning-bar plate (grey plate, three
    yellow bars) on its open side and a grey foot at each flank;
  - `obj_21.glb` (168 tri, 0.50 × 0.33 × 0.26): red/white striped bar 5 stripes wide on two white legs with grey
    feet, the bar sitting in the game's own 0.28-cell footprint.
- **The sprite hook gives them the models** (`Source/3D/frame3d.cpp`, the same place the phone and the traffic
  light are mapped): `FindObject(142)` / `FindObject(150)` / `FindObject(21)`; the sprite is hidden and the model
  drawn at the object's own rotation. `[objdbg]` names them (`crusher piston`, `crusher base`, `roadblock`).
- **New test hook `REG2_3D_TESTOBJ=<idx>[,<idx>…]`** (up to 8): spawns those game objects in a row in front of the
  camera, because the starting district has none of them in its pool (its `REG2_3D_POOLDBG` list carries 139/141
  crane parts only). Verified with `REG2_3D_TESTOBJ=142,150,21 REG2_3D_OBJDBG=1` in a hidden run: all three spawn,
  `[objdbg] object 142 drawn as crusher piston model 85`, `150 → crusher base model 86`, `21 → roadblock model 88`,
  and the top-down 3D shot shows the three props sitting on the map and casting their shadows.
- `tools/models/modelsheet.py --models assets/models/objects` renders the new props next to the older ones (7
  models, sizes above); the rest of the 173 object sprites stay billboards.

## Turn 269 — the roof gun sits on the crosshair the frame the crosshair moves

- The follow-up of the turn 265 shot fix: on foot the shot already leaves along the camera, but a **vehicle's roof gun**
  (tank cannon, gun jeep, fire truck's water cannon) fires along its attached sprite's own `mRotation`
  (`Weapon.cpp`, `GetSpriteForModel(248)`), which is the car's rotation plus `AttachedSprite::mOffsetRot` — and
  `PortTwinStick::AimTurret` only turned that offset by `kTurretStep` (0x14) per step, the original's top-down turn
  rate. Swinging the camera faster than the gun turned put every round where the crosshair had been.
- `port/src/twin_stick.cpp` (`AimTurret`): while `PortFrame3D::TppActive()` the turret's offset is assigned the aim
  straight (`mOffsetRot = sAim - carRotation - back`, the same `back` 720 the fire truck's backward-firing cannon
  keeps), so the sprite the shot is read from and the drawn gun are on the crosshair in the frame of the input. The
  top-down view still runs the original's `kTurretStep` turn; `mTurretRotated` is still set from the difference, so
  the turret's own sound (sound_obj.cpp:1796) keeps playing while the gun tracks the camera.
- **Not measured in game**: the starting district has no tank/gun jeep and there is no test hook that puts the player
  in one, so this is a code-level fix on the same path the turn 265 shots were verified along (the sprite rotation
  the fire sites read). A `REG2_3D_TESTDRIVECAR` style hook (CarManager::SpawnCarAt + `Ped::SpawnPedInCar`) would be
  the way to take the measurement.

## Turn 270 — one command rebuilds the street props too

- `tools/models/build_models.py` now also runs the four hand-authored prop builders into
  `assets/models/objects/` (`build_phone.py` → `obj_0.glb`, and `build_traffic_light.py`, `build_crane_mast.py`,
  `build_props.py` with the objects folder as their argument). Before, the props were rebuilt by hand and a full
  rebuild left the object models behind; `--only props` / `--only obj_142` selects them like any other job.
- **Default output path fixed in the three older prop scripts**: `build_phone.py`, `build_traffic_light.py` and
  `build_crane_mast.py` resolved their default folder one `dirname` short, so running one without an argument wrote
  to `tools/assets/models/objects` (a stray folder in the tool tree) instead of `assets/models/objects`. Checked:
  all four builders run both ways, and the seven objects they write (`obj_0`, `137`, `142`, `150`, `170`, `255`,
  `21`) come out byte-identical to the committed models.

## Turn 271 — one draw range for every model, the stair wall block modelled, darker lacquer

- **One range for all models.** `Source/3D/models3d_draw.cpp` (`Draw`): the far fade is gone. `FadeAt` cut every
  car and pedestrian off at the top-down view's own 10.6-cell edge (`edge = 10.6f`, the game's sprite range), while
  a map tree (`mKind == 4`) and the crane (`mAlwaysDrawn`) were exempt — so a street of parked cars emptied a few
  car lengths ahead of the camera and a pedestrian popped in and out, with the trees and the crane mast standing at
  the far end of the road. `REG2_3D_FADEDBG` shows the bodies the game hands the pass reach 210 cells already; the
  fade was the only limit. Now `uFade` is just the near fade (the boom's own body), the distance cull is the shadow
  cascade's reach, and the frustum/far plane bound the view for every model alike (the trees and the crane included).
  `REG2_3D_FADEDIST` and `FadeAt` are removed with it. Checked: `fps` stays 144 at the spawn in TPP and at `topdown
  on 30`, where the cars 20-30 cells away are now drawn as models with their shadows (they were faded out before).
- **The wall block by the stairs is `bollard_2`.** The user's screenshot marks a grey slab at the foot of a
  staircase; the map-object table (`REG2_3D_DEFDBG`) gives object 2 = `bollard_2`: sprite type 5, base sprite 21,
  one frame, 0.56 × 0.19 cells — and map_obj sprite 21 is that slab (36 × 12 px: a light top course, a grey face and
  a dark base course). `tools/models/blender/build_props.py` now also writes `obj_2.glb` (36 quads, 0.562 × 0.188 ×
  0.315 cells: base course, face, two-step light top and two end posts), three new materials (`prop_concrete`,
  `prop_concrete_light`, `prop_concrete_dark`, colours sampled from the sprite rows). Registered in the sprite hook
  (`bollard_2` → `FindObject(2)`), checked with `REG2_3D_TESTOBJ=2,21,142 REG2_3D_OBJDBG=1`: `[objdbg] object 2 drawn
  as bollard model 88`, and the top-down 3D shot shows the slab next to the barrier and the crusher.
- **Lacquer darker (`REG2_3D_PAINTSHADE`, 0.80).** `AnalyzeCarSpritePaint` normalises the sprite's paint pixels into
  a clean lacquer; the 3D body then takes the sun, the sky's sheen (`uMetal` 1.0 on paint) and the street's
  reflection, and came out brighter than the flat top-down sprite. Both the per-pixel plan texture's paint and the
  flat paint colour (`CarPaintSample`) are now scaled by `sPaintShade` (0.80, `REG2_3D_PAINTSHADE=<f>` to tune,
  clamped 0.2-1.5). The highlight keeps its own brightness relative to the darkened base.
- `tools/audit/carcheck.py` untouched; `build_models.py` still rebuilds all the props (obj_2 included).

## Turn 272 — the tank and the Pacifier get the detail their renders show

- **Tank (car 54, `build_tank`)** — the model was a bare hull, a small turret and a plain barrel. Now, from the
  user's render and the sprite's own top-down art (the gun up the middle, the tread blocks, the engine deck at the
  tail): six road wheels per side on the track's outer face (dark disc + bright hub, 1.2 mm proud, so the flank
  reads as wheels in a track rather than one beam), four side-skirt armour blocks per side inside the track's own
  width (the sprite's outline is the track, so the plan does not grow), front mudguards and two tow hooks, a mantlet
  block at the turret front, a bore evacuator and a muzzle brake on the barrel, the commander's cupola and loader's
  hatch on the turret roof, three smoke discharger tubes per turret cheek and a stowage basket behind, three engine
  deck grilles over the hull's own top line and the two exhaust pipes at the tail. 2286 → 3690 tri; plan IoU
  unchanged at **0.944**; `carcheck` 0 flagged.
- **Pacifier (car 3, `build_onebox` `kind == "apc"`)** — its sprite (96 × 170 px) paints the twin guns of a turret
  over the front of the roof, two round hatches behind it and two oval deck hatches at the tail, and the model was
  a plain van. Added: the turret drum on the roof front, the twin barrels with their muzzle rings reaching forward
  as the art draws them, the two round roof hatches and the two deck hatch plates, and the vision slit on the front
  plate. 3043 → 3327 tri; plan IoU unchanged at **0.954**.
- Both rebuilt (`build_car.py`), `carcheck --only 3,54`: 0 flagged, assets restaged.

## Turn 273 — the vehicle sheet read against the roster, and the front/back question

- **The user's sheet** (61 vehicles, one card each: a 3/4 render, front/side/rear views and the sprite) compared
  with the game's own roster (`GTA2 DATA/data/nyc.gci`, 83 `{Name}` blocks, extracted again for this turn):
  - it covers **61** of the 83 model ids — no trains (Box Car 6, Train 59, Train Cab 60, Train FB 61), no trailers
    (Tanker 55, Container 65, Transporter 66), no Tow Truck 58, none of the ten Wrecks (72–81), none of the four Hot
    Dog Dummies (24–26, 85) and one of the two Meteors (47/48);
  - it lists **REDNECK**, which is not in the game's roster at all (the game's pickups are Pickup 41 and U-Jerk
    Truck 69, both on the sheet) — so the sheet is a fan re-drawing, not the game's data;
  - its body styles disagree with our `tools/cars/vehicle_types.py` on twelve vehicles: Romero 0 (sheet: hearse —
    ours: coupé), Aniston BD4 2 (wagon — coupé), Beamer 5 (sedan — convertible), Bulwark 10 (armoured van —
    saloon), Shark 18 (sports — saloon), Jefferson 31 (sedan — coupé), Benson 35 (sedan — coupé), Morton 39
    (vintage sedan — coupé), Schmidt 36 (hot rod — hypercar with a glass canopy), T-Rex 57 (dump truck — coupé),
    Rumbler 71 (vintage sedan — coupé), Z-Type 70 (vintage limousine — fastback coupé).
  - **Checked against the sprites** (enlarged art, `art_box`): Wellard 1 — the sprite's roof sits at rows 83–107 of
    128 with a 3-row band at 76–80 and a long 0–75 stretch (a long-nosed body, not the sheet's 1950s saloon);
    Benson 35 — roof 56–94, a dip at 96–102; T-Rex 57 — one big glass canopy at rows 32–78 (`layout: canopy` in its
    spec); Bulwark 10 — a bright roof 16–95 (62 % of the length) with one band at 96–102. The sheet's drawings are
    the illustrator's own reading of the names, so nothing in `vehicle_types.py` was changed on its word alone.
- **Front and back: correct after all — the light bar was what was misplaced.** Reading the sprites raised the
  question of which end of the art is the car's nose: `Draw::DrawFigure` puts uv (0,0) at the top-left of the quad
  at rotation 0 and a car at rotation 0 drives along +y (`char.cpp:4936`), so the art's first row is the car's
  **rear**; the game's own table agrees (`front_window_offset` and the door `ry` are positive towards the front,
  `port/src/lights.cpp`'s `LampPixel` returns py positive for the lower rows) and so does `PlanUv`
  (`models3d_draw.cpp`: "the sprite art has the car's *rear* on its first row … hence (0.5 - p.z / uPlanSize.y)").
  `spritescan.SpriteParts.__init__` already turns the art over once (`rgb = rgb[::-1]`, with that same comment), so
  the spec's row 0 is the front and the builder's `z_of_row` is right. What did not match was one detail: the
  model's emergency light bar stood at a fixed fifth of the roof while the sprite paints it further back.


## Turn 274 — the light bar stands where the sprite paints it; the beta concepts read

- **Correction to turn 273**: the car pipeline is not mirrored. `spritescan.SpriteParts.__init__` turns the art over
  once (`rgb = rgb[::-1]`) with the comment on `Draw::DrawFigure`, so the spec's row 0 is the front and `z_of_row`
  in `build_car.py` is right; the t273 note was written before that line was seen. (Verified end to end on the cop
  car: with the sprite painted on the model, the windscreen band sits on the sprite's windscreen.)
- **The light bar was what did not match.** `add_roof_extras` stood the emergency bar at a fixed 20 % of the roof
  while the Cop Car's sprite paints its red/blue band well behind the middle. New measurement
  `spritescan.SpriteParts.roof_beacon()`: the middle row of the saturated red/blue band inside the roof's own rows,
  as a share of the roof's length from its front; the spec carries it as `"beacon": {row, share, area}` (None for a
  roof with no such colour). The builder uses it for the `police` and `swat` styles only — the ambulance's roof
  carries a red cross the same colour test would take for a bar (it read 0.400 on the Medicar, 0.043 on the Fire
  Truck and 0.5 on the Hot Dog van, all left on the default).
  - Cop Car 12: share 0.789 (its sprite's bar is at rows 73–97 of the roof's 45–102), SWAT Van 52: 0.668.
    Rebuilt both; in the modelsheet view with the sprite painted on the model the bar now sits on the sprite's own
    light bar instead of at the windscreen. `carcheck --only 12,52,16,73`: 0 flagged; plan IoU 0.985 / 0.955.
  - The whole spec set was regenerated to add the field (83 files; only `beacon` differs, apart from Panto 16 and
    Wreck 1 73 whose roof row the current scanner places one band differently than the committed spec had it — both
    rebuilt).
- **The GTA2 beta page** (gta.fandom.com, `Beta Content in GTA 2` → Vehicles → Ray Larabie's Original Concepts): the
  images are Larabie's early designs that were **never used** — the wiki says they "look much more futuristic than
  the final versions". They are still top-down pixel sprites (the Cop Car concept is 207 × 108: light bar at the
  middle of the roof, pinched bonnet, split side windows), so they are a useful cross-check for body style and
  details, but they are not the game's art and the final sprites stay the measurement source (we already follow
  them). The page also confirms the Tanker 55 as an unused towable trailer and the green law-enforcement palettes —
  nothing that changes the roster.

## Turn 275 — Windows and Android builds, build/ and release/ in the fork

- **Windows cross build works** (llvm-mingw 20261020 UCRT, as `port/packaging` pins) after **two compile fixes in
  the 3D layer**: MinGW's `minwindef.h` defines `near` and `far` as empty macros, and the fork's code used both as
  locals — `ClampDepth`'s window in `Source/3D/models3d_draw.cpp` (now `nearby`) and `RayMeetsAimCar`'s slab bounds
  plus the arrow's distance in `Source/3D/frame3d.cpp` (`tNear`/`tFar`, `distSq`). With that the whole tree builds
  with the packaging flags (`-Wshorten-64-to-32`, gate clean: the only two hits are `size_t`/`__ptrdiff_t`, which
  the gate filters). `reg2.exe` is 13 MB stripped (61 MB with debug info; the unstripped copy stays in
  `build/build-windows/reg2-x64-symbols.exe`), imports only system DLLs (kernel32, user32, gdi32, ws2_32, winhttp,
  dxgi, bcrypt…), SDL3 linked static. Started under a throwaway wine prefix it loaded the 103 models and the API
  answered — **run once only**; the user asked to stop running the exe, so it is not launched in later turns.
- **Android**: the upstream project builds with the pinned SDK/NDK (platform 36, build-tools 36.0.0, NDK
  29.0.14206865, cmake 3.31.6) and JDK 21 — the system's JDK 27 is too new for Gradle 8.14.8 ("Unsupported class
  file major version 71"). Installed into `build/tools/android-sdk` and `build/tools/jdk21`; `ANDROID_SDK_ROOT`
  from the machine environment had to be unset because it pointed at /opt/android-sdk.
- **A folder with a space ("GTA 2") broke three things**, all worked around: `port/packaging/deps.sh` and
  `port/android/deps.sh` expand a `$C` string unquoted (built from a space-free temp path and the result copied into
  `build/tools/`), and the Android Gradle file's `-ffile-prefix-map=<repo>=.` goes into `CMAKE_C_FLAGS`, a
  space-separated string — the flags are now quoted when the path has a space
  (`port/android/app/build.gradle.kts`, marked reG2-3D).
- **New layout, both folders ignored by git** (`/build/`, `/release/` in `.gitignore`, plus the
  `port/android/app/.cxx` link): `build/build-linux`, `build/build-windows`, `build/build-android` for the build
  trees, `release/release-<target>` for what runs (Linux: `reg2` + `assets/`; Windows: `reg2.exe`, `OpenAL32.dll`,
  ANGLE's two DLLs, `assets/`, README, licenses; Android: the debug APK and the unsigned release APK with the models
  inside `assets/assets/`), and `build/tools/` for the toolchains/libraries (llvm-mingw, deps-mingw64, android-sdk,
  deps-android, jdk21, gradle-home, dl). `tools/build3d.sh` now defaults to `build/build-linux` +
  `release/release-linux`; new `tools/build-release.sh linux|windows|android|all` drives all three and stages the
  outputs; new `tools/android-build-dir.gradle` redirects Gradle's build dir out of `port/android/app/build`.
  Verified: Linux release binary loads the 103 models from `release/release-linux/assets` (hidden run, API answers,
  quit); the script's three targets run green (incremental).

## Turn 276 — the light tables become uniform blocks (Android TPP: no shaders, black 3D view)

User report: on Android the TPP view "glitches" (the whole picture), "the shaders do not work" and the frame rate is
very low. Cause found by reading the shader sources against the GLES 3.0 minimums.

- **What was wrong.** The 3D world and model fragment shaders kept the frame's lights in *plain uniform arrays*:
  `uDynPosRange/uDynColourCeil/uDynDir/uDynShadowSlot[256]` = **1024 fragment uniform vectors**, plus the shared
  core's lamp-slot tables `uLamp*A[16]` = **128 more**. A GLES 3.0 fragment stage guarantees only **224** (desktop GL
  3.3: up to 4096). Mesa on this machine reports 4096, so the desktop and the Linux GLES path linked; a phone rejects
  the program, `[render3d/world] shader error/link error` goes to logcat and the 3D view draws sky + HUD only, which
  is exactly the "glitched TPP" picture. The top-down view already had its own lights in a std140 block, which is why
  the game itself kept running.
- **Fix — both tables are std140 uniform blocks** (`layout(std140) uniform DynLights` in
  `Source/3D/shader_common.cpp`, `layout(std140) uniform LampSlots` in `Source/3D/scene_shader.cpp`), filled by
  `UploadDynLights`/`UploadLampSlots` + `UploadBlock` in `Source/3D/pass3d.cpp` with one `glBufferData` per pass
  instead of ~1150 `glUniform` calls, bound per program in `PortPass3D::LookUpLight` (`glGetUniformBlockIndex` +
  `glUniformBlockBinding`, bindings 1 and 2; the top-down renderer's `Lights` block stays at 0). A block member is
  16 bytes in std140 whatever its type, so the int shadow-slot array costs a vec4 row; the layout comment in each
  shader and the offset arithmetic in the two upload functions are the contract between them.
- **The dynamic light count is a device number now.** `ProbeLightBudget` (called from `Ensure`) reads
  `GL_MAX_UNIFORM_BLOCK_SIZE` and gives `(block - 16) / 65` lights rounded down to a group of 16, capped at 256, and
  takes the lower of that, the platform default (256 desktop, **96** Android) and `REG2_3D_DYNLIGHTS`. The count is
  substituted into the shader source for the `REG2_DYN_LIGHT_COUNT` marker by `PortPass3D::LightingGlsl()` (now
  returning `std::string`), so CPU (`SetDynamicLights` keeps at most that many lights, group spheres only for them)
  and GLSL cannot disagree. `LampSlotCount()` does the same for the lamp slots (16 desktop, **8** Android,
  `REG2_3D_LAMPSLOTS`), capping `BeginLampShadows`' active slots: each active slot is a depth pass over the world and
  the models, so that is the night frame's cost on a phone. One log line at startup, for `adb logcat`:
  `[render3d] light budget: 256 dynamic lights (block 2147483647 bytes, 4096 fragment uniform vectors), 16 lamp slots`.
- **GLES header: `precision highp int`** (`VersionHeader` in `shader_common.cpp`). The fragment stage's default int
  precision is mediump (16 bits) on phones and the lighting indexes its arrays with ints.
- **No redundant uploads**: the packed tables are compared with what the buffers hold and the GL call is skipped when
  nothing changed (a frame uploads its lights once per program); `Shutdown` clears the flag and deletes the buffers.
- **Verified on Linux (the same GLES 3.2 path)**: night TPP frame at the lamp-heavy spot (100,240), 10 lamp shadow
  tiles drawn — the fence region is pixel-identical to the build before the change (max 8/255, mean 0.02, the ground
  region only differs where the intro banner text overlaps), the 2D view links and draws, and `REG2_3D_DYNLIGHTS=16`
  changes the lit ground (max 196 on the ground) — the block is really read, not zeroed. Windows (`llvm-mingw`) and
  both Android APKs rebuilt green with the change.
- **Not measurable here**: a phone. Next step on the device is `adb logcat | grep render3d` for the budget line and
  any `link error`, then `REG2_3D_PROF=1` for the per-pass timings if the frame rate is still low; the switches to try
  first are `REG2_3D_DYNLIGHTS=48`, `REG2_3D_LAMPSLOTS=4`, `REG2_3D_NOLAMPSHADOW=1`.

## Turn 277 — Android quality profile (fill-rate knobs, desktop defaults unchanged)

After turn 276 made the 3D view work on the phone at all, the user reported the frame rate on a Mi 9 Lite as
"tragic". The frame is fill-rate bound: the 3D pass rasterises the world and model fragments with 50 PCF taps, a
per-pixel light loop, the lamp shadow taps, a cloud-noise term — and then a full-frame post pass on top. The sky's
cloud march alone is up to ~120 noise evaluations (480 hashes) per sky pixel, which is the most expensive shader in
the view.

What changed (`Source/3D/pass3d.cpp`, `scene_shader.cpp`, `frame3d.cpp`): every fill cost became a device number
with a switch, desktop value unchanged:

- **3D target scale** (`RenderScale()`): the pass target (colour + depth + reflection) is `RenderScale()` of the game
  frame — 1.0 desktop, **0.5 Android**; Compose and the post pass now use the frame's own viewport (`sFrameWidth`/
  `sFrameHeight`), the HUD and the 2D view stay full size. `REG2_3D_RENDERSCALE`.
- **shadow maps** are runtime sizes instead of `const int`: `ShadowSize()` 8192/2048, `NearShadowSize()` 8192/1024,
  `LampShadowSize()` 1024/512 (`REG2_3D_SHADOWSIZE`, `REG2_3D_NEARSHADOWSIZE`, `REG2_3D_LAMPSHADOWSIZE`), and the far
  box's snap step is `ShadowSnap()` 4/8 cells (`REG2_3D_SHADOWSNAP`) — half the redraws while moving.
- **the shared core** is parameterised like the light block was in turn 276: `WithCore` substitutes
  `REG2_PCF_RADIUS` (kernel radius 2/1 -> 25/9 taps, both views, so the shadow edge stays the same in 2D and 3D) and
  `REG2_CLOUD_SHADOW` (1/0, wraps `SceneCloudShadow`). `REG2_3D_PCF`, `REG2_3D_CLOUDSHADOW`.
- **sky cloud march**: `REG2_SKY_STEPS` / `REG2_SKY_OCT` markers in `kSkyFS` (10/5 desktop, 4/3 Android) via
  `SkySource()`; `REG2_3D_SKYSTEPS`, `REG2_3D_SKYOCT`.
- **post pass** off on Android (`PostEnabled()`, `REG2_3D_POST=1` turns it on there, `NOPOST` still works) and the
  **water reflection** off on Android (`REG2_3D_WATERREFLECT`), both a second full-frame/'second scene' cost.

Measured (Linux, GLES 3.2 Mesa, night TPP at 100,240 with 10 lamp shadow tiles, vsync off in the test registry,
2560x1440): desktop defaults **270 fps**, the Android profile by hand (all the switches above) **1085 fps**. Desktop
defaults verified pixel-identical before/after the change (night and day TPP shots: 0 pixels differing by >8/255;
the 2D shot differs only in the animated ped portrait). The mobile profile was also looked at: shadows, lamps and the
HUD all correct at 0.5 scale, visibly softer as expected.

Note for the user: a phone's `am start ... --es env.REG2_3D_RENDERSCALE 0.75` sets any switch in a debug build.

## Turn 278 — the Vulkan backend for the 3D view: stage 0 (sky), plan and hooks

The user redirected after the Android fill-rate work of turn 277: *"inaczej, zrób migrację warstwy naszego shadera
i kamery tpp na vulkan, top-down zostaje jak dotychczas"* — the fork's own shader layer and the TPP camera move to
Vulkan, the top-down game view, the HUD and the window stay on the port's OpenGL renderer.

This turn lays the foundation and proves it end to end; the full plan is in [VULKAN-3D.md](./VULKAN-3D.md).

- **`Source/3D/vk3d.hpp/.cpp`** — the backend: `Init()` loads Vulkan through SDL (`SDL_Vulkan_LoadLibrary`,
  `SDL_Vulkan_GetVkGetInstanceProcAddr`; no import library, no link dependency, so Windows/Linux/Android all build
  and a machine without a driver simply keeps the GL path), creates an instance (API 1.1, no surface — Vulkan renders
  off-screen), picks the first physical device with a graphics queue, creates the logical device + queue + command
  pool; helpers `CreateImage` / `CreateReadback` / `ShaderModule`. `SkyShot` renders the 3D sky into a
  `R8G8B8A8_UNORM` image through one render pass and one pipeline (one triangle from `gl_VertexIndex`, no vertex
  buffer), copies it to a host buffer and writes a PNG with `PortPass3D::SavePng`.
- **`Source/3D/vulkan3d/sky.vert.glsl` / `sky.frag.glsl`** — the GL sky (pass3d.cpp `kSkyVS`/`kSkyFS`) in Vulkan
  form: the camera and sky values in one push-constant block (30 floats + the two cloud-march counts = 128 bytes),
  the fragment body unchanged behind `#define uTop …` aliases.
- **Build**: `port/cmake3d.cmake` finds the Khronos headers (system, NDK, or `build/tools/vulkan-headers` staged
  from the NDK) and `glslc`/`glslangValidator`, compiles the `.glsl` files to SPIR-V and embeds them in the binary
  (`tools/vulkan/spv-to-header.cmake` → `vk3d_shaders.hpp`); without either it defines nothing and the tree builds
  the GL path alone. Everything new is behind `REG2_VK3D`.
- **`vksky <file.png>`** — new API command (also in TEST-API.md and the command list in frame3d.cpp): renders the
  next 3D sky with the Vulkan backend using *the same* camera and sky values the GL sky draw is handed.

Verified here (RX 9070 XT, RADV 1.4.363 against the game's GLES 3.2 path): night TPP at (100,240), `pitch 0.55`,
`REG2_3D_NOPOST=1`, 2560x1440 — the plain sky band of the GL screenshot and of the Vulkan sky agree to a mean
absolute difference of **0.55/255** (per-channel means within 1.1); the rest of the difference is the cloud clock
advancing between the two frames and the buildings that only the GL frame draws. Windows (`llvm-mingw`) and both
Android APKs rebuilt with the backend in them (APK debug 32.29 MB, release 24.78 MB).

Stages V1..V5 (world, models, shadow maps, post + composite with the GL frame, zero-copy hand-off, Vulkan by
default) are listed in VULKAN-3D.md. Note there: Vulkan does not make a 25-tap shadow cheaper — the fill-rate
budget of turn 277 stays what decides the frame cost; Vulkan buys explicit passes, no GLES uniform limits and the
base for compute-based light culling.

## Turn 279 — audit of the Vulkan stage 0 and the work list for the next session

Asked for: write the Vulkan work into the status, audit the stage-0 code (`sky.vert.glsl` in particular) against the
GL implementation, say what is still to do, and complete the documentation so the next session can do the whole
migration in one go.

### Audit — found and fixed

- **The Y convention was a double inversion.** `sky.vert.glsl` kept the GL clip position (no Y flip), which on Vulkan
  renders the picture vertically mirrored, and `SkyShot` wrote the PNG with `flip=true`, cancelling it. It looked
  right by accident. Now the vertex shader negates the clip Y (`gl_Position = vec4(p.x, -p.y, 0, 1)`) and the readback
  is written with `flip=false`: the rule is written down in VULKAN-3D.md (*Design*) as the convention every Vulkan
  vertex shader follows — the port's camera maths stays the GL one and the picture is the GL picture row for row.
  Re-verified after the change: sky band mean absolute difference **0.55/255** (identical to before), means within
  1.1/255.
- **`Shutdown()` left the `sTried` latch set** — a second `Init()` (Android activity restart, renderer re-init) would
  never have created a device again. Cleared along with the handles.
- **`vksky` in a build without the Vulkan backend would hang the API client** (the request has no consumer when the
  targets are compiled without `REG2_VK3D`). `REG2_VK3D` is now defined on `gta2` too and the command answers
  `err vksky: this build has no Vulkan backend`.
- **glslc ran without `--target-env`** while the glslangValidator fallback asked for vulkan1.1 — same SPIR-V
  version from both now.
- Accepted for the test path and noted as V4 work: `SkyShot` creates and leaks its objects on failure; the sky's
  `gl_FragCoord` jitter now has Vulkan's top-down y (dither only); the `.frag.glsl` comments still name the GL
  macros.
- The real debt the audit names: the GL shaders are C++ strings and the Vulkan sky is a separate `.glsl` copy — task 0
  of the work list moves the shared GLSL into files both compilers read.

### Documentation

[VULKAN-3D.md](./VULKAN-3D.md) now carries: the audit table above, the design rules (clip-Y flip, push constants,
std140 blocks, the hand-off), the **full work list for V1–V5** with the inventory the port has to cover — the 9 GL
programs, the vertex formats (world 8 floats, models 16 floats with joints/weights, tdsprites pos+uv), the render
targets and their sizes, the per-frame pass order (`frame3d.cpp` ~7580–7830), what is uploaded per frame vs per
batch vs per instance (~27 uniforms + instance matrices + `uBones[32]` per model instance), the texture set, the GL
state with no Vulkan equivalent (`glPolygonOffset` for cut-out tiles), and what stays GL untouched. Open items in this
file point at it.

## Turn 280 — Vulkan V1: the world pass, and the shared GLSL in files

Asked to continue the unfinished work; the open item was the Vulkan migration (stage 0 was in, V1 not started).

- **Task 0, part 1 — one shader source, two compilers.** The shared GLSL moved out of the C++ literals into
  `Source/3D/shader/`: `core.glsl`, `camera.glsl`, `light.glsl`, `lighting.glsl`, `world_vert_main.glsl`,
  `world_frag_main.glsl`. The GL path embeds them as strings via `tools/vulkan/text-to-header.cmake`
  (`reg2_shaders_text.hpp`), keeping the existing `SCENE_CORE`/`CAMERA_GLSL`/`LIGHT_GLSL`/`LIGHTING_GLSL` composition
  (pass3d's `LightingGlsl()` prepends `SCENE_CORE` itself now); the Vulkan shaders `#include` the same files with
  `-I Source/3D`. Uniform declarations are wrapped in `#ifndef REG2_VK_UNIFORMS`; the two std140 blocks take their
  layout from `REG2_LAMP_BLOCK_LAYOUT` / `REG2_DYN_BLOCK_LAYOUT` macros (GL: `layout(std140)`, Vulkan:
  `layout(set=0, binding=8/7, std140)`). `PortShader::kCameraGlsl/kLightGlsl/kLightingGlsl` and
  `scene_shader.cpp`'s `kCoreGlsl` now point at the generated text. Models, tdsprites, sky, depth pair and
  post/present stay C++ strings for the stage that moves each.
- **V1 — the world pass.** `pass3d.cpp`: `FillFrameValues` is the single computation behind `UploadLight`, and new
  `GetWorldFrameValues` packs the same numbers into the 23 rows of the Vulkan `WorldFrame` block
  (`vulkan3d/world_frame.glsl`, members prefixed `m`, block instance `wf`, uniform names aliased by `#define`);
  `DynLightTable`/`LampSlotTable` expose the std140 bytes. `world3d.cpp` retains the CPU copy of the batches
  (`sBatchVerts`, shared with the pick path) and the tile pixels when started with `REG2_3D_VULKAN=1` and exposes
  `VulkanBatchAt`, `VulkanTileAt`, `VulkanGround`, `VulkanOcean`. `vk3d.cpp` `WorldShot`: tiles uploaded with a
  blit mip chain, colour+depth target, render pass with the sky pipeline first then the world (ground, ocean, the
  batches kept by the same 8-corner box test as GL), descriptor set 0 = frame UBO + 6 samplers + DynLights +
  LampSlots, push constants = alphaTest/water/flatShade/shadowPass, two pipelines (opaque, cut-out with static depth
  bias -2/-1 for the GL polygon offset). New API commands: `vkworld <png>` and `glworld <png>` (the GL 3D target
  after the world draw — `PortPass3D::PumpWorldShots` runs from `frame3d.cpp` between the world and the models);
  `REG2_3D_NOSHADOWMAPS=1` zeroes the shadow texel sizes for the comparison; `REG2_3D_VKNOCULL` was the culling
  isolation switch.
- **Bugs found while bringing it up**: `uNearFar` was aliased to `.zw` of a row holding eye.xyz + near while far
  lives in another row — the projection was broken and all geometry beyond a few cells vanished; fixed with
  `vec2(w.near, w.far)`. `world_frame.glsl` was not in the CMake shader dependency list, so a `#define` edit did not
  rebuild the SPIR-V. `flat` is a GLSL keyword (renamed `flatShade`). `ShadowLampSlot` has a local `f`, which
  shadowed the block instance (renamed `wf`). The sky dither hash used `gl_FragCoord` (top-down in Vulkan); the
  push block's `k[29]` now carries the target pixel height and the fragment rebuilds the GL coordinate.
- **Measured** (Linux, RX 9070 XT, 2560x1440, TPP at 100,240, `hour 12`, pitch 0.15, dist 8,
  `REG2_3D_NOSHADOWMAPS=1 REG2_3D_NOWATERREFLECT=1 REG2_3D_NOPOST=1`): `glworld` vs `vkworld` overall mean absolute
  difference **0.85/255**; world geometry **0.002/255** (fence 0.007; 20 cut-out edge pixels differ on a coplanar
  depth-bias tie), clear sky **0.003/255**, cloud pixels ~**3.5/255** (deterministic — the `sin` noise hash is
  rounded differently by the Mesa GLSL and SPIR-V compilers at its argument magnitudes). Repeat shots 0.05–0.1/255;
  `REG2_3D_VKNOCULL` (9061 draws vs 73) gives the same image; `vksky` still works; Windows and both Android APKs
  rebuilt green.

## Turn 281 — task 0 finished: every GL 3D program is a file in `Source/3D/shader/`

The remaining C++ shader literals moved to the shared folder, so one source feeds both compilers for all 3D programs:

- New files: `models.vert.glsl`, `models.frag.glsl`, `models_sprite.vert.glsl`, `models_sprite.frag.glsl`,
  `sky.vert.glsl`, `sky.frag.glsl`, `post.frag.glsl`, `present.vert.glsl`, `present.frag.glsl`,
  `tdsprites.vert.glsl`, `tdsprites.frag.glsl`, `world_depth.vert.glsl`, `world_depth.frag.glsl` — added to the
  `REG2_SHADER_TEXT_ENTRIES` list of `port/cmake3d.cmake` (embedded as strings for GL via
  `tools/vulkan/text-to-header.cmake`). The sources only keep pointers: `models3d_draw.cpp`
  (`kVS/kFS/kSpriteVS/kSpriteFS`), `tdsprites.cpp` (`kVS/kFS`), `world3d.cpp` (`kDepthVS/kDepthFS`) and `pass3d.cpp`
  (`kSkyVS/kSkyFS/kPostFS/kPresentVS/kPresentFS`). The marker composition (`SCENE_CORE`, `CAMERA_GLSL`,
  `LIGHT_GLSL`, `LIGHTING_GLSL`) and `SkySource`'s `REG2_SKY_STEPS/REG2_SKY_OCT` substitution are unchanged; the
  debug-overlay program is the only inline shader left.
- **Vulkan sky is no longer a copy.** `vulkan3d/sky.vert.glsl` and `vulkan3d/sky.frag.glsl` are thin wrappers that
  define `REG2_VERTEX_INDEX` (`gl_VertexIndex`), `REG2_CLIP_Y_FLIP`, `REG2_SKY_STEPS pc.steps`, `REG2_SKY_OCT pc.octs`,
  `REG2_SKY_FRAGCOORD` (`vec2(gl_FragCoord.x, abs(pc.k[29]) - gl_FragCoord.y)`) and the uniform aliases over
  `SkyConstants`, then include `shader/sky.vert.glsl` / `shader/sky.frag.glsl` — the same text the GL sky program
  compiles (debt item 9 closed for the sky). The shared sky fragment keeps its GL declarations under
  `#ifndef REG2_VK_UNIFORMS`.
- Verified: Linux release built and the windowless run (2560x1440 TPP at 100,240 with `REG2_3D_VULKAN=1`) compiled
  every GL program (world, models, sprites, sky, post, present, tdsprites, world depth) with no shader/link errors,
  and `shot`, `glworld`, `vkworld`, `vksky` all answered ok; the Vulkan SPIR-V rebuilt for all four stages; Windows
  (`llvm-mingw`) and both Android APKs rebuilt green.

## Turn 282 — Vulkan V3: the shadow depth passes (world casters)

Asked to continue the unfinished Vulkan migration; the next stage after V1 was V3 (the cheapest to port — the depth
passes need no fragment lighting). Full V2 (models/sprites) is much bigger, so V3 comes first with the **world as the
only caster**; models join the depth passes with V2.

- **The three depth passes in `vk3d.cpp` `WorldShot`** (all from the colour pass's own data):
  - Shadow maps created from the frame rows the GL path samples by: `farSize = 1 / row10[3]` (8192), `nearSize =
    1 / row14[0]` (8192), `lampSize = 1 / row18[3]` (1024, 4x4 atlas), zero when the texel is 0, so
    `REG2_3D_NOSHADOWMAPS` and a disabled sun/lamp leave them unbuilt. A new depth-only `mShadowRenderPass` (D32, clear
    to 1.0, store, final DEPTH_STENCIL_ATTACHMENT_OPTIMAL), per-map framebuffers, a nearest/clamp `mShadowSampler`.
  - **One frame-buffer slice per pass**: the 23-row `WorldFrame` block is uploaded into one buffer with a 512-byte
    stride and a *dynamic* uniform buffer in the shadow set (binding 0). The far slice is the frame itself; the near
    slice copies it with `row9[3] = row12[3]` (near extent 32) and `row13[0..1] = row13[2..3]` (near depth ±52); each
    active lamp slot gets a slice with rows 15..19 = the slot's shadow position, right/up/fwd, near/far/tan parsed from
    the `LampSlotTable` bytes (index >= 0 = active). The shadow descriptor set layout is the colour one with binding 0
    `UNIFORM_BUFFER_DYNAMIC`; every other binding is the same (tile at 1 for the cut-out alpha test, dummy elsewhere).
  - **Pipelines**: the world shaders reused with the push flag `shadowPass = 1` (sun, `ProjectLight`) or `2` (lamp,
    `ProjectLamp`); `BuildWorldPipeline` gained `depthOnly` (no colour attachment) and `lampBias`
    (`glPolygonOffset(2,2)` in GL → constant 2 / slope 2; the sun pass has no bias). Cut-out batches still alpha-test
    through the same tile texture (push `alphaTest`), so fences cast through their gaps.
  - **Casters**: every batch is uploaded to the vertex buffer once (a caster outside the camera's view can still shade
    inside it; the colour pass keeps its 8-corner box test), the ground/ocean specials follow the batches and are not
    drawn in a depth pass. The sun maps cull like the GL `Draw` depth branch: nearest point of the batch box to the
    light centre within extent + 8 cells (far extent `row9[3]`, near `row12[3]`); the lamp pass draws all batches.
  - **Colour pass**: bindings 2/3/4 now carry the far/near/lamp views with `mShadowSampler` (dummy when a map is off);
    after the depth passes a barrier moves each map to SHADER_READ_ONLY_OPTIMAL.
  - Log line: `[vk3d] world shadows: far 8192, near 8192, lamp 1024 (16 active slots), 18 passes`.
- **The Y convention of a depth map** — the one real trap. `world.vert.glsl`'s `REG2_CLIP_FIX` now flips the clip Y
  only for the view pass (`uShadowPass < 0.5`): a depth pass keeps GL's Y and only remaps Z to `[0, w]`. With the Y
  flipped too, the map was stored mirrored against the `ProjectLight`/`ProjectLamp` uv the fragment stage samples it
  with (the first comparison showed the far tower shaded in Vulkan and lit in GL); keeping GL's orientation makes the
  stored depth land on exactly the rows `ShadowCoordAt`/`ProjectLamp` address. The colour view is unchanged.
- **GL comparison switch `REG2_3D_NOMODELSHADOW=1`** (`frame3d.cpp`): the three `PortModels3DDraw::Draw` calls inside
  the far/near/lamp shadow blocks are skipped, so the GL maps hold world casters only — the same casters Vulkan draws
  until V2. `PortPass3D::PumpWorldShots` no longer zeroes the shadow texel rows (only the reflection/debug flags), so
  the GL world target keeps its shadows.
- **Measured** (Linux, RX 9070 XT RADV, 2560x1440, TPP `pitch 0.15` `dist 8`, `REG2_3D_VULKAN=1 REG2_3D_NOMODELSHADOW=1
  REG2_3D_NOWATERREFLECT=1 REG2_3D_NOPOST=1`, shadow maps ON): `glworld` vs `vkworld` at (100,240), hour 12 —
  mean absolute **0.147/255**, 0.33 % of pixels above 8 (the cloud-hash rounding and the cut-out edge pixels); hour
  17.5 — **0.150/255** (0.31 %); hour 22 (night) — **0.040/255** (0.06 %). Night TPP at (84.5,243.4), hour 22, all
  **16 lamp slots active** (18 depth passes): mean **0.48/255**, 1.54 % above 8 and that only on the lamp shadow
  edges (a blurred shadow map of the two backends aligns at offset 0,0 and differs by less than a texel of edge —
  GL DEPTH24 + `glPolygonOffset(2,2)` against Vulkan D32 + the static depth bias). Shadows on vs off at that view
  change 3.5 % (GL) / 2.7 % (Vulkan) of the pixels, and the Vulkan shadow ratio map matches the GL one outside the
  cloud blobs. No-shadow baseline for reference: 0.17/255.
- Linux, Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## Turn 283 — Vulkan V2 part 1: the model meshes (captured from the GL draw loop)

The next stage after V3 was V2 (the model pass), the largest GL program of the 3D layer. This turn ports the model
program's meshes — skinned bodies, cars, static props — and leaves the sprite program's billboards (game sprite
stand-ins, flames, effect quads) for V2 part 2.

- **Capture instead of a second implementation.** The GL draw loop already computes everything a model draw needs
  (material colour, plan sprite mapping, bones, doors, turret, damage, dents, colours per ped look). New
  `Source/3D/vk_models.hpp/.cpp` holds the snapshot: one `Draw` per `glDrawElements` of the model program in the
  colour pass — `{model, mesh, indexCount}`, a `Block` (17 vec4 rows + `mat4 mBones[32]` + `mat4 mAttachMatrix`)
  and five texture indices. `models3d_draw.cpp` `CaptureModelDraw` fills it right before each draw from the program's
  own uniform values (`glGetUniformfv` — new entry in `glFuncs`; the bone array read per element because the GLES
  path returns only part of a matrix array from the array's location) and from the texture ids bound on units
  0/2/3/10/11, looked up in a registry of the uploaded pixels (`RegisterTexture` in `UploadSpriteTextures` for the
  sprite plan/rim/end/class textures and in `Ensure` for the sheets and the detail texture; `tex_rgba.cpp` keeps the
  decoded pixels). Capture is armed only when a `vkmodels` request is pending (`Pass3D::BeginModelCapture`).
- **One shader source, both compilers.** `shader/models.vert.glsl` / `models.frag.glsl` now carry their GL
  declarations under `#ifndef REG2_VK_UNIFORMS`, with a Vulkan branch giving the attributes/outs their
  `layout(location = …)` and the `CAMERA_GLSL`/`LIGHT_GLSL`/`LIGHTING_GLSL` markers become `#include`s; the vertex body
  ends with the clip fix (`gl_Position.z` remap + Y flip). New `vulkan3d/model.vert.glsl`, `model.frag.glsl` and
  `model_frame.glsl` (the `ModelFrame` block with every model uniform as a `#define`, the sheet at binding 1, the rim/
  end/class strips and detail at 9..12, the shadow maps at 2..4 like the world pass, `ModelFrame` dynamic at 13);
  `port/cmake3d.cmake` compiles and embeds `ModelVert`/`ModelFrag`.
- **The Vulkan model pass** (`vk3d.cpp` `WorldShot`, `WorldParams::mWithModels`): model set layout + pipeline
  (`BuildModelPipeline`: 16-float vertex format, culling off, depth test LESS + write, the colour pass's
  SRC_ALPHA/ONE_MINUS_SRC_ALPHA blend), meshes built from the retained `PortModels3D::Get` data with the conversion
  `BuildModel` uses, one vertex/index buffer for the pass (deduplicated per `(model, mesh)`), a 512-byte-strided
  `ModelFrame` slice per draw, a descriptor set per distinct five-texture tuple, and the draws recorded after the
  world in the colour render pass in the captured order. Model samplers: linear+mips clamp for sheets/detail,
  NEAREST mag + linear mips for upscaled sprite plans, the shadow sampler (nearest, no mips) for rim/end/class.
- **Commands**: `vkmodels <png>` (Vulkan world + models) and `glmodels <png>` (the GL target right after the model
  draw), plus debug switch `REG2_3D_MODELSHOTDBG=1`.
- **Bugs found bringing it up**: the model textures were created but their uploads were not recorded in the command
  buffer, so they stayed UNDEFINED and the fragment shader discarded everything (no model appeared until
  `RecordWorldTextureUpload` was called for them); `glGetUniformfv` on the `uBones` array location returned only part
  of the array on this GLES path, which collapsed every skinned body to a point — per-element locations fixed it.
- **Measured** (Linux RX 9070 XT RADV, 2560x1440, `REG2_3D_VULKAN=1 REG2_3D_NOMODELSHADOW=1 REG2_3D_NOWATERREFLECT=1
  REG2_3D_NOPOST=1`, TPP at (44.5,102)): `glmodels` vs `vkmodels` — player's pedestrian (99 draws, skinned): mean
  absolute **0.25/255**, 0.71 % of pixels above 8 (consecutive frames of the same backend differ by 0.28–0.47 mean,
  the idle animation moves the arms between captures); `TESTCAR 1`: **0.11/255**; bubble (46): **0.36/255**; night
  hour 22 with 16 lamp slots: **0.09/255** (0.54 %). `glworld` vs `vkworld` unchanged (**0.03/255**). The one visible
  difference is a green tree *sprite card* — the sprite program's quad pass is V2 part 2. Windows (`llvm-mingw`) and
  both Android APKs rebuilt green.

## Turn 284 — Vulkan V2 part 2: the sprite program's quads

The rest of V2: the sprite program (`sSpriteProgram`, `shader/models_sprite.*.glsl`) draws one quad per instance —
the game's own sprite cards (posters, lamps, pick-ups, the sprite stand-ins for models), the flamethrower's flame
particles and the port's soft effect quads. They are captured and replayed the same way the models are.

- **Capture (`vk_models.cpp`).** New `SpriteDraw` `{texture, centre, size, angle, flat, emissive, soft, tint[4],
  blend, depthWrite, depthTest}`; every captured draw (model or sprite) gets `mSeq` from one counter, so the Vulkan
  recording merges the two lists into the GL frame's own draw order: sprite cards → models → flames → effect quads
  (models3d_draw.cpp `CaptureSpriteDraw` at the three `glDrawArrays` sites). Effect textures (`sEffectTex`, the six
  procedural 64×64 quads) are registered in `EnsureEffectTextures` with the new filter mode `kLinear` (linear
  min/mag, no mips) and upload as single-level images.
- **Shaders.** `shader/models_sprite.vert.glsl` / `.frag.glsl` are dual-compiler like the model program (GL
  declarations under `#ifndef REG2_VK_UNIFORMS`, Vulkan branch with `layout(location = …)`, markers as `#include`s,
  clip fix at the end of the vertex body). New `vulkan3d/sprite.vert.glsl`, `sprite.frag.glsl` and
  `sprite_frame.glsl` (the `SpriteFrame` block: centre + flat, size + angle + shadow pass, tint rgba, emissive +
  soft), the shared core samplers at 2..6 (sun maps real, rest dummy) and the quad texture at binding 1;
  `port/cmake3d.cmake` compiles and embeds `SpriteVert`/`SpriteFrag`.
- **The pass (`vk3d.cpp`).** `BuildSpritePipeline` over the model set layout: five pipelines for the blend/depth
  states the GL loop sets (alpha cards with depth write; alpha effect quads with and without depth test; additive
  flames/effects with and without depth test). The quad is the GL path's own 6-vertex buffer; each draw gets a
  512-byte slice of a `SpriteFrame` buffer and each distinct texture a descriptor set. One merged recording loop
  dispatches model draws (`vkCmdDrawIndexed`) and sprite quads (`vkCmdDraw` 6) by `mSeq`, rebinding pipeline and
  vertex buffer only on change.
- **Measured** (Linux RX 9070 XT RADV, 2560x1440, `REG2_3D_VULKAN=1 REG2_3D_NOMODELSHADOW=1 REG2_3D_NOWATERREFLECT=1
  REG2_3D_NOPOST=1`, TPP at (44.5,102)): `glmodels` vs `vkmodels` — ped + tree sprite card + props: **0.19/255**
  mean, 0.44 % >8; `TESTCAR 1`: **0.13/255**; bubble (46): **0.064/255** (was 0.36 with the tree card missing);
  night hour 22 with 16 lamp slots: **0.017–0.034/255**; `REG2_3D_TESTFX=1` six sample effect quads: **0.083/255**
  (0.24 %). `glworld`/`vkworld` unchanged **0.028/255**.
- Linux, Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## Turn 285 — Vulkan V3: the models and sprite cards as shadow casters

The V3 depth passes of turn 282 drew only the world batches, while the GL depth passes also draw every model and
sprite card as a caster (their own instance set — everything inside the shadow box or a lamp's pool, not only the
camera's view — with the depth-pass uniforms: `uShadowPass` 1/2, the glass `uShadowPush`, the fade dither). This
turn captures those passes and replays them into the Vulkan shadow maps; the models/sprites in the colour pass are
drawn with the maps that now contain them.

- **Capture split by pass.** `vk_models.hpp/.cpp`: `Draw` and `SpriteDraw` carry `mPass` (-1 colour, 0 far sun, 1
  near sun, 2 + slot a lamp tile); `models3d_draw.cpp` `CurrentLightPass()` reads `PortPass3D::ShadowPass` /
  `ShadowNearPass` / `LampShadowPass` / `LampShadowPassSlot`, and the model/sprite capture calls now run in every
  pass. The capture is armed at the top of the 3D frame (`frame3d.cpp` → `PortPass3D::BeginModelCapture`, before the
  shadow passes) instead of just before the colour model draw; `PortPass3D::ModelCaptureArmed()` forces the far-map
  and lamp-tile caches to redraw on that frame so the capture always sees fresh caster passes. `vk_models` exposes
  the colour lists (`DrawCount`/`GetDraw`, `SpriteDrawCount`/`GetSpriteDraw`) and the caster lists
  (`CasterDrawCount`/`GetCasterDraw`, `CasterSpriteDrawCount`/`GetCasterSpriteDraw`) separately.
- **Depth-only model/sprite pipelines and pass.** `vk3d.cpp`: `BuildModelPipeline`/`BuildSpritePipeline` gained
  `depthOnly` (no colour attachment), the model pipeline a lamp bias (`glPolygonOffset(2, 2)`); new
  `mCasterModelSunPipeline` (far and near), `mCasterModelLampPipeline`, `mCasterSpritePipeline`. The caster's
  geometry, frame blocks and textures go into their own buffers (`mCasterModel*`, `mCasterSprite*`); the depth-pass
  fragment only samples binding 1 (foliage cut-out / sprite silhouette), so a caster set is one per distinct sheet
  texture (`writeTexturePassSet`). In each shadow pass the world batches are followed by `recordCasters(pass)` —
  sprite cards first, then the models, as the GL depth pass draws them. The sprite caster's `SpriteFrame` row 1.w is
  `uShadowPass` (1 sun, 2 lamp), so the shared sprite vertex body builds the camera-facing billboard and projects
  through `ProjectLight`/`ProjectLamp`.
- **Comparison runs.** `vkmodels`/`glmodels` now compare the full picture — shadow maps with casters — so run them
  **without** `REG2_3D_NOMODELSHADOW`; `vkworld`/`glworld` remain the world-only comparison with
  `REG2_3D_NOMODELSHADOW=1`. `REG2_3D_MODELSHOTDBG=1` now logs the colour/caster split.
- **Measured** (Linux RX 9070 XT RADV, 2560x1440, `REG2_3D_VULKAN=1 REG2_3D_NOWATERREFLECT=1 REG2_3D_NOPOST=1`, TPP
  at (44.5,102)): capture at `TESTCAR 46` — 130 colour draws, 1135 caster models, 123 colour / 98 caster sprites;
  night hour 22 with 16 lamp slots — 2391 caster models, 101 caster sprites. `glmodels` vs `vkmodels`: ped hour 12
  **0.13/255** (0.34 % > 8); bubble car **0.085/255** (0.18 %); night **0.13/255** (0.27 %); hour 15.5 with
  `TESTCAR 1` **0.17/255** (0.45 %; the residue is the swaying tree card and the ped's arm animation — consecutive
  frames of one backend differ by 0.23–0.25 mean).
- Linux, Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## Turn 286 — Vulkan V4 part 0: the water reflection target

The Vulkan colour pass had no water mirror: the GL path renders a half-resolution reflection target before the world
draw (`BeginReflection` → `PortWorld3D::Draw` + `PortModels3DDraw::Draw` with the mirrored camera and the water clip
plane → `EndReflection`), and the world shader samples it. This turn makes `WorldShot` able to render that target
itself and compares it against the GL one.

- **Capture.** `vk_models.hpp/.cpp`: `mPass` gained -2 for the reflection pass (`models3d_draw.cpp`
  `CurrentLightPass()` returns it when `PortPass3D::ReflectionPass()`), with their own lists
  `ReflectDrawCount/GetReflectDraw`, `ReflectSpriteDrawCount/GetReflectSpriteDraw`; `SetReflectionFrame`/
  `HasReflectionFrame`/`GetReflectionFrame` keep the 23 world rows and the two light tables of the reflection draw
  (`pass3d.cpp` `CaptureReflectionFrame`, called in `frame3d.cpp` right after `SetReflectionClip(true, waterZ+0.02f)`).
  `BeginModelCapture` arms on `VkModelsPending() || VkReflectPending()`.
- **The pass (`vk3d.cpp`).** `WorldParams` gained `mReflectionMode`: the colour pass clears to transparent black,
  skips the sky and sky-colour clear path, and draws the reflection's model/sprite lists; the shadow passes, casters
  and pipelines are the ordinary ones (the rows already carry the mirrored camera and the reflection clip). The world
  draw list replicates the GL reflection branch of `world3d.cpp` `Draw`: the sea ring is left out, alpha-tested
  batches are dropped and batches farther than `REG2_3D_REFLECTREACH` cells (60) from the eye are culled.
- **Command.** `vkreflect <png>` (`testapi.cpp` `RequestVkReflect/VkReflectPending/TakeVkReflect/VkReflectDone`,
  handled in `pass3d.cpp` `PumpModelShots` after `glmodels`; sizes the target to `sWidth/2 × sHeight/2` like the GL
  FBO). The GL reference is `REG2_3D_REFLECTIONSHOT=<png>` (from turn 280).
- **Measured** (Linux RX 9070 XT RADV, 2560x1440, `REG2_3D_VULKAN=1 REG2_3D_WATERREFLECT=1 REG2_3D_NOPOST=1`, TPP,
  hour 12): 93 model / 137 sprite draws; GL vs Vulkan reflection: **0.071/255** mean, 0.12 % > 8, alpha mean
  102.05 both (before the reflection cull the far skyline band and the cut-out batches gave 3.45/255, 4.0 % > 8).
  Night hour 22 captures as well (97 sprite draws).
- Next: bind that colour image at binding 6 in the world/model/sprite colour sets and set `row14[3]` in the main
  pass, then V4 (post, composite, per-frame `REG2_3D_VULKAN`).
- Linux, Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## Turn 287 — Vulkan V4 part 1: the colour pass samples the water mirror

Turn 286 could render the water reflection target; the Vulkan colour pass still bound the dummy at binding 6 and
zeroed `uReflectionOn`, so its water looked flat against the GL picture. This turn connects the two.

- **Persistent mirror target (`vk3d.cpp`).** `sReflectImage/Memory/View/Sampler` (half the frame, RGBA8, linear
  clamp — the GL reflection FBO's settings) live with the device, not with a shot (`EnsureReflectTarget`,
  `DestroyReflectTarget`, freed in `Shutdown`). The reflection shot (`WorldShot` in `mReflectionMode`) renders into
  it (`WorldObjects::mColourExternal` keeps the destructor off it) and leaves it in `SHADER_READ_ONLY_OPTIMAL`; the
  readback copy happens only when a PNG path was given, so the same shot serves `vkreflect <png>` and the colour
  pass's pre-pass.
- **Sampling.** `WorldParams::mWithReflection`: the world descriptor sets bind the mirror at binding 6 (the
  model/sprite sets keep the dummy); `pass3d.cpp` `FillWorldParams` sets the flag from
  `PortVkModels::HasReflectionFrame()` and `uReflectionOn` (row 14.w) with it. `BuildReflectionParams` (one source
  for the `vkmodels` pre-pass and `vkreflect`) builds the reflection shot from the captured mirrored-camera rows;
  `PumpModelShots` renders it before the colour shot, half the frame, and falls back to `uReflectionOn` 0 if it
  fails. `BeginModelCapture` clears the captured reflection frame on frames with no shot, so a stale mirror frame
  cannot leak into a later `vkworld`.
- **Measured** (Linux RX 9070 XT RADV, 2560x1440, `REG2_3D_VULKAN=1 REG2_3D_WATERREFLECT=1 REG2_3D_NOPOST=1`): at the
  sea (`tp 250 250`) reflection on vs off changes **959k px**, 14.1/255 mean in Vulkan (GL 751k px, 7.2/255); in one
  frame `vkmodels` vs `glmodels` there is **1.44/255** mean, and almost all of it is the known cloud-hash difference
  in the sky rows (240–540: 3–5.5/255) — the water band matches. At the spawn alley the water is a small puddle and
  the diff is the tree/smoke sprite pair (0.31/255 with the mirror on or off alike). `vkreflect` vs
  `REG2_3D_REFLECTIONSHOT` unchanged at 0.071/255.
- Next: V4 — the post pass (DOF, motion blur, god rays, lens flare) on the colour and depth images, then the
  composite into the GL frame and `REG2_3D_VULKAN` as the per-frame switch.
- Linux, Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## Turn 288 — Vulkan V4 part 2: the post pass

The Vulkan colour shot ended at the raw 3D target: depth of field, motion blur, god rays and the lens flare were
missing. This turn renders the GL post program's picture with Vulkan and compares the two.

- **Shared shader.** `shader/post.frag.glsl` is dual-compiler like the other shared programs: the GL declarations sit
  under `#ifndef REG2_VK_UNIFORMS`; the Vulkan wrapper `vulkan3d/post.frag.glsl` binds the colour image at 0 and the
  depth image at 1 and includes `vulkan3d/post_frame.glsl` (14 std140 rows with macros for `uTexel`, `uNear`/`uFar`,
  `uFocus`/`uDof`/`uRays`/`uFlare`, the sun uv/colour, the time, this frame's and the previous frame's camera and the
  blur strength). `vulkan3d/post.vert.glsl` is the full-screen triangle from `gl_VertexIndex` without the GL Y flip
  (the Vulkan image is top-down); both are compiled by `port/cmake3d.cmake` (`PostVert`, `PostFrag`).
- **One source of the values (`pass3d.cpp`).** `FillPostValues` now computes everything `PostProcess` used to
  compute inline (dof/rays/flare scales, the sun's screen position and visibility, the camera basis, the motion
  blur's previous camera, the texel size); `PostProcess` sends its GL uniforms from it and `GetPostFrameValues`
  writes its 14 rows for Vulkan (`SetPostFocus` carries the frame's focus distance — frame3d now computes it before
  `PumpModelShots`). The previous camera is advanced by the GL pass once per frame, so the Vulkan shot taken before
  it averages along the same vectors.
- **The pass (`vk3d.cpp`).** `WorldParams::mWithPost` + `PostParams mPost`: the depth image is created with
  `VK_IMAGE_USAGE_SAMPLED_BIT`, the post target with a dependant render pass and framebuffer, the set (colour 0,
  depth 1, `PostFrame` 2) with a linear-clamp and a nearest sampler, and `BuildPostPipeline` draws the triangle. In
  `WorldShot`, after the colour pass the colour and depth images move to `SHADER_READ_ONLY_OPTIMAL`, the post pass
  runs into the second target, and the readback copies that image instead of the raw colour one.
- **Commands.** `vkpost <png>` (Vulkan world + models + post over the captured frame; `BeginModelCapture` now also
  arms on `VkPostPending`) and `glpost <png>` (the GL post draw repeated into a single-sample target of the port's
  own, because the game's scene target can be multisampled and not readable).
- **Measured** (Linux RX 9070 XT RADV, 2560x1440, `REG2_3D_VULKAN=1 REG2_3D_WATERREFLECT=1`, TPP): `vkpost` vs
  `glpost` **0.21–0.37/255** mean, 0.6–1.5 % > 8 at the spawn alley, centre and hour 9; `vkmodels` (pre-post) vs
  `vkpost` 0.38/255 mean — the depth of field is visibly applied.
- Next: V4's composite — hand the finished Vulkan image to the GL frame without the PNG readback, then
  `REG2_3D_VULKAN` as the per-frame switch.
- Linux, Windows (`llvm-mingw`) and both Android APKs rebuilt green. (A `SIGSEGV` in the audio callback
  `Miles3D_Render` during the test API's `exit()` is an existing exit-path race of the headless test run, unrelated
  to the 3D pass.)

## Turn 289 — Vulkan V4 part 3: the Vulkan picture in the game frame

So far the Vulkan backend only answered test commands (`vkworld`, `vkmodels`, `vkpost`, `vkreflect`). This turn makes
it render the actual 3D frame: `REG2_3D_VULKANFRAME=1` (with `REG2_3D_VULKAN=1`) runs the full Vulkan picture every
frame and draws it into the game's target in place of the GL 3D target.

- **`WorldShot` returns pixels (`vk3d.hpp/.cpp`).** New optional `std::vector<unsigned char>* pPixels`: the same
  readback that writes the PNG (top-down RGBA8) is handed to the caller; the readback copy and the mirror's layout
  transition now key on "PNG or pixels wanted".
- **The frame shot (`pass3d.cpp`).** `RenderFullFrame` is the one place the full picture is built (world, captured
  models and sprites, the water mirror, the post pass) — `vkpost` and the per-frame path both call it.
  `VulkanFramePath()` (the switch) makes `BeginModelCapture` arm every frame; at the end of `PumpModelShots` the
  frame shot runs and keeps its pixels in `sVkFramePixels` (`REG2_3D_VULKANFRAMEDBG=1` logs each frame's result).
- **Composite.** `CompositeVulkanFrame` uploads the readback into a GL texture (flipped row for row, so it has the
  GL 3D target's orientation) and draws it into the scene target with the same present program `Compose` uses —
  called from `frame3d.cpp` right after `Compose`, before the game draws the HUD. `Shutdown` drops the buffer; the
  switch off leaves the GL path untouched.
- **Cost.** `WorldShot` still builds its Vulkan objects per call (the persistent objects are V5): the hidden test run
  reached ~260 frames in 60 s with the switch on and a `shot` request answered in 0.4 s.
- **Measured** (Linux RX 9070 XT RADV, 2560x1440, `REG2_3D_VULKAN=1 REG2_3D_WATERREFLECT=1`, TPP at the spawn, hour
  12): the composed `shot` with `REG2_3D_VULKANFRAME=1` vs the GL frame **0.53/255** mean, 1.46 % > 8 — the residue is
  the HUD clock (13:07 vs 13:32) and the tree/smoke sprite pair of the alley view.
- Next: V5 — the shared-image hand-off (no readback), persistent per-frame Vulkan objects (shadow maps, descriptor
  sets, pipelines), then the GL 3D passes retire behind the Vulkan backend.
- Linux, Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## Turn 290 — Vulkan V5 part 1: the static world cache

`WorldShot` still built everything from scratch for every call: the 928 tile textures (image + memory + staging),
the 1×1 dummy, the water map and the 31 MB world vertex buffer were created, uploaded and destroyed on every shot —
twice a frame with the per-frame path on (the reflection shot and the colour shot).

- **A bake generation (`world3d.cpp`).** `sVulkanGeneration` is bumped at the end of every `Build` that retained the
  Vulkan data; `PortWorld3D::VulkanGeneration()` exposes it.
- **The cache (`vk3d.cpp`).** `ShotWorldCache` holds the tile textures, the dummy texel, the water specular map and
  the world vertex buffer across shots (`EnsureWorldTextures`, `EnsureWorldVertexBuffer`, `DestroyWorldCache`,
  freed in `Shutdown`). They are rebuilt when the generation or the vertex count changes. `WorldObjects` borrows them
  (`mWorldCacheBorrowed`, its destructor leaves them alone); only the shot that built them records `RecordWorldTextureUpload`
  and frees the staging buffers after its submit (`FreeWorldTextureStaging`).
- **Measured** (Linux RX 9070 XT RADV, 2560x1440, `REG2_3D_VULKAN=1 REG2_3D_VULKANFRAME=1 REG2_3D_WATERREFLECT=1`,
  hidden run): **646 frames in 60 s** against 259 before (≈2.5x), a `shot` request answered in 0.2 s against 0.4 s.
  The picture is unchanged: the composed Vulkan frame vs GL 0.40/255 mean, `vkpost`/`glpost` 0.245, `vkmodels`/`glmodels`
  0.31 — same as before the cache.
- Next: the per-shot shadow map images (two 8192² D32 maps and the lamp atlas, now allocated every shot), the
  pipelines and descriptor sets, then the shared-image hand-off.
- Linux, Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## Turn 291 — Vulkan V5 part 2: the shadow map cache

Every shot still allocated the two 8192² D32 sun maps, the 4×4 lamp atlas, their render pass, three framebuffers and
the shadow sampler — half a gigabyte of images per shot, twice a frame with the per-frame path on.

- **The cache (`vk3d.cpp`).** `ShotShadowCache` (`EnsureShadowMaps`, `DestroyShadowCache`, freed in `Shutdown`) holds
  the far/near sun maps, the lamp atlas, the depth-only render pass, the three framebuffers and the sampler, keyed by
  the (far, near, lamp) size triple the frame rows ask for (0 = off). Each shot renders into them again (the passes
  clear; the maps' `initialLayout` is `UNDEFINED` so the reused image needs no transition back). `WorldObjects`
  borrows them (`mShadowCacheBorrowed`); the shadow sampler is the cache's own (the old `CreateShadowSampler` helper
  is gone).
- **Measured** (Linux RX 9070 XT RADV, 2560x1440, `REG2_3D_VULKAN=1 REG2_3D_VULKANFRAME=1 REG2_3D_WATERREFLECT=1`,
  hidden run): 658 frames in 60 s (646 before). With `REG2_3D_NOSHADOWMAPS=1` the same run does 783 — so the shadow
  passes themselves (rendered twice per frame: the reflection shot and the colour shot) cost ~16 %, their allocation
  almost nothing. Night (hour 22, 16 lamp slots): `vkmodels`/`glmodels` 0.44–1.4/255 (lamp flicker between frames),
  `vkpost`/`glpost` 0.081/255, 0.14 % > 8.
- Next: persistent pipelines and descriptor sets, and rendering the shadow maps once per frame instead of once per
  shot; then the shared-image hand-off.
- Linux, Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## Turn 292 — the ENHANCED top-down look in the 3D shaders (ambient occlusion), and its Vulkan twin

The user asked what the port's **ENHANCED** preset adds to the top-down renderer, to have the same look in the 3D view
(only the 3D shaders touched), and to verify his impression that top-down walls are darker than the 3D walls.

**What ENHANCED adds (`port/src/settings.cpp`, `kPresetValues` Classic → Enhanced):** `gl_true_colour` 0→1,
`gl_bloom` 0→2, `gl_pixel_lighting` 0→1, `gl_texture_filter` 0→2 (anisotropic), `gl_msaa` 0→4 (0 on Android/Emscripten),
`gl_shadows` 0→1, and — the ones the 3D view did not have at all — `gl_headlights`, `gl_light_effects`,
`gl_ambient_occlusion` 0→1, `gl_fire_effects`, `gl_gun_effects`, `gl_blood_effects`. The lighting-relevant part of the
top-down scene shader was already shared with the 3D view (`SceneLightContribution`, `SceneSunTerm`, `SceneWater`,
`SceneSpecular` — turns 136/277), so the one thing left was the baked **ambient occlusion**, which the 3D `Shade` only
had as an unused parameter.

**Verified (top-down, ENHANCED, hour 12, spawn, `shot`):** with `gl_ambient_occlusion = 1` mean brightness **37.56**,
with it switched off **40.22** — 345,981 px darker by >8, **0 px brighter**. So yes: the top-down walls are darker
because of the AO volumes (no blur — a baked 8-tap ring per half block, `kAoBakeFS` in `gl_renderer.cpp`,
`kStrength = 0.6`, applied as `ambient × ao` and `lamps × mix(1, ao, 0.25)`; `FaceOcclusion`/`Occlusion` there).

**3D, GL path.** `Source/3D/shader/lighting.glsl` gained `SceneOcclusion(normal, world)` — the top-down lookup driven
by the 3D surface normal: the same half-block grid `(floor(world*64)+0.5)/64`, the same axis-facing weights
(`w = |n|⁴` normalised), the same volumes (sides RGBA = +x,-x,+y,-y, up = R) and strength — and `Shade` now splits
`ambient` from `lamps` (`ambient * ao + lamps * mix(1.0, ao, 0.25)`, no AO on the sun term, as in top-down).
`world_frag_main.glsl` computes `ao = SceneOcclusion(n, vWorld)` once and hands it to `Shade`;
`Pass3D::AoVolumes` reads the renderer's textures/grid/strength and `world3d.cpp` binds them on units 10/11
(`sampler3D`, 0 when AO is off → the shader early-outs). `shader_common.cpp` declares `precision highp sampler3D` in
the GLES header (GLSL ES has no default precision for a 3D sampler; without it the world shader failed to compile —
`0:600(1) error: No precision specified in this scope for type sampler3D`).
**Measured** (GL 3D world+models, hour 12, spawn): mean brightness **45.25 → 41.36** (0.914), 695,955 px darker >8 on
`glmodels` — the corners where the top-down view also darkens, and nothing else. Classic preset: AO off, unchanged.

**3D, Vulkan path.** The AO volumes now reach the Vulkan world pass as two 3D images, so both renderers darken with one
set of texels: `GLRenderer::AoGeneration`/`AoVolumeRead` (upstream file, marked hunks — the *up* volume is RGBA8 as
well so a plain RGBA readback works on GL and GLES), `Pass3D::AoVolumeGeneration`/`AoVolumePixels`, `ShotAOCache` in
`vk3d.cpp` (two 3D images + sampler linear/clamp + a 1×1×1 zero stand-in, rebuilt only when the generation moves,
uploaded by the shot that built them), bindings 9/10 of the world set layout (`uAoSides`/`uAoUp` in
`vulkan3d/world.frag.glsl`, `REG2_VK_AO`), descriptor pool sampler count 12 → 16 per set, and row **23** of
`world_frame.glsl`/`GetWorldFrameValues` (`uAoGrid` xyz, `uAo` w; 24 rows now, the reflection frame rows widened with
it). `SceneOcclusion` is the same code on both compilers (the GL uniform declarations are gone from the Vulkan path;
the `#ifdef REG2_VK_UNIFORMS` stub is deleted).
**Measured** (hour 12, spawn, `REG2_3D_VULKAN=1 REG2_3D_WATERREFLECT=1`): `vkmodels`/`glmodels` **0.09/255** mean
(0.234 % > 8), `vkpost`/`glpost` **0.081/255** (0.167 %) — the two paths now agree to the same figure as before AO
(they were 0.31 before it, and would be 3.92 with AO only on GL). Per-frame composite (`REG2_3D_VULKANFRAME=1`):
554 frames in a 30 s steady-state window against 556 with `gl_ambient_occlusion = 0` — the two 3D samples per texel
cost nothing measurable here. Top-down picture unchanged by the RGBA8 up volume: 0.028/255 mean, brightness 37.56 on
both sides.
- Next (Vulkan): persistent pipelines/descriptor sets, the shadow passes once per frame instead of once per shot, the
  shared-image hand-off, then Vulkan by default with the GL 3D passes retired.
- Linux, Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## Turn 293 — the 3D view lights with the top-down's flat ambient

The user: the 3D view must take the level's ambient **flat**, the base picture 1:1 like the top-down view, the rest
(the sun, the specular lobes) added by the shaders on top.

- **What changed.** `Shade` (Source/3D/shader/lighting.glsl) took the ambient through the hemispherical
  `SceneAmbient(n)`: a roof got `uAmbientLight` exactly, a wall 0.95 by day / 0.90 by night, an underside the street
  bounce. Now it is `vec3 ambient = uAmbientLight;` — the very number the top-down scene shader lights a tile with —
  so the base term of the 3D view is the top-down one on every face: `art × (ambient × ao + lamps × mix(1, ao, 0.25))
  × uSunColour × SceneSunTerm(n)` (top-down: the same with the surface normal = up). `SceneAmbient` is deleted from
  `shader/core.glsl` (it had no other caller; the top-down view never used it) and its mentions in
  `scene_shader.cpp/.hpp` are gone. `uNight` stays declared (the shared clock value) though this was its last reader.
- **Measured** (Linux, hidden run, ENHANCED, `REG2_3D_VULKAN=1 REG2_3D_WATERREFLECT=1`, hour 12, spawn, `glmodels`):
  mean brightness **41.37 → 42.35** (+2.4 %); the wall band of the frame 31.22 → 32.71 (**+4.8 %**, which is the 0.95
  hemisphere factor going away), the road band 53.67 → 53.72 (unchanged, 1.001 — a roof/road already took the ambient
  exactly, which is why the earlier colour audits measured 1.01 at noon). `vkmodels`/`glmodels` 0.085/255,
  `vkpost`/`glpost` 0.086 — both backends still agree; the top-down frame is untouched.
- **Audit tool.** `tools/audit/audit_colour.py` over cells 120,120 / 150,150 / 180,180 could not line the two views up
  (match −0.05 / 0.38 / 0.21, all under its 0.45 threshold) so its ratio (1.02) is not a usable number this turn; the
  parity is verified by the formula identity above and by the two bands' measured deltas. (The 2D stop of the tool
  also needs `port_view_3d = 0` in the registry, otherwise the game starts in the 3D view and the top-down walk never
  runs — the tool strips `REG2_3D_TPP` from the child.)
- Linux, Windows and Android rebuilt.

## Turn 294 — why the 3D buildings read taller than the top-down ones, and the 3D top-down pose taken from the game

The user noticed that buildings in the 3D view look taller / more stretched than in the top-down view, visible when
changing the camera, and asked where the difference comes from (and to carry on with the colour work).

**Where the difference comes from.** The game's own top-down view is not an orthographic plan — it is a **pinhole
camera straight above at `mCurPos.mZ + 8` cells** with the focal `mScreenScale.x`: `MapRenderer.cpp`'s `ProjectVert`
is `w = 1/(mCurPos.mZ + 8 - z)`, `screen = world * mScreenScale.x * w + centre`. At runtime that logs as
`z 1.00 zoom 0.887 scale 1703.91`, i.e. the eye is **9 cells above the ground** (z = camZ + 8 = 9) and the focal is
1703.9 px in the 2560-wide frame → 189 px per cell on the ground at z = 0, 243 at z = 2, and so on. Height is
therefore *foreshortened*: a wall `h` levels tall, `r` cells off the screen's centre, leans out by
`r * (1/(H - h) - 1/H)` on screen — for H = 9 and a two-level wall 5 cells off-centre that is **0.16 cells**, while
the 3D view's own top-down pose (this fork's `kTopDownDistance = 4.8`, at the 3D's 60° lens) gave **0.53 cells** —
**3.3x the lean**. That pose was the mismatch: the TPP camera (an eye ~1.5 cells above the street, 2-3 cells behind
the character) is ordinary perspective and looks tall for the same reason any street-level view does.

**The fix (`frame3d.cpp`).** `CurrentTopDownPose()` reads the game's camera instead of guessing: `mHeight =
mCurPos.mZ + 8`, `mTanHalfFov = (mScreenPxHeight / 2) / mScreenScale.x` (the on-foot fallbacks 9.0 / 0.4225 for the
frame before the camera exists). Used in three places:
- `SwoopCamera` (the V-key dive): the distance end is `mHeight - focus.mZ` and the FOV blends from the game's own
  lens (45.8° vertical, tan 0.4226) to the 3D's 60° — so the dive starts at the very picture the 2D view left and
  zooms in as it goes; `kTopDownDistance` is gone.
- `REG2_3D_TOPDOWN3D=1` without `REG2_3D_TOPDOWNDIST`: the audit camera is the game's camera outright (straight down
  at `mHeight`, `mTanHalfFov`); with `TOPDOWNDIST` it stays the old fixed-distance 60° camera.
- `REG2_3D_POSEDBG=1` / `REG2_3D_CAMDBG=1` log the pose and the 2D camera (`[posedbg] screen 2560x1440 z 1.000 scale
  1703.906 zoom 0.887 -> height 9.00 tan 0.4226`, `[camdbg] 2d cam ...`).
**Verified**: the 3D top-down ground scale is now the 2D one (189.3 vs 189.3 px per cell at z = 0); a 2D/3D pair of
the same spot (both at 150,150, hour 12, same session) correlates **0.77 at scale 1.00**, the only residue an offset
of ~2 cells (the 2D camera's own lag — `[camdbg]` shows `mCurPos` easing towards the player at ~2.4 cells/s after a
teleport); the swoop log with `REG2_3D_VKEYAT=40 REG2_3D_SWOOPDBG=1` starts at `eye ... 8.9988` and dives to the
TPP pose.
**Colour tool**: `tools/audit/audit_colour.py` no longer computes a camera distance from the 2D pixel scale (that
assumed the 3D's 60° lens) — `run_3d` drops `REG2_3D_TOPDOWNDIST` and lets the 3D take the game's own pose. The two
stops it ran (150,150 and 100,100, hour 12) still did not line up for the crop comparison (match 0.07 / 0.08): the
2D stop shows the level-start building roof while the 3D frame of the same waypoint shows the road beside it — the
player is not at the waypoint in the 3D run (the game moves him at the start), so the stop pairs still need a cell
where both views are certainly the same place. Recorded as the next colour item.
- Linux, Windows and Android rebuilt.


## Turn 295 — the car pipeline review checked against the shipped builder; a plan-fidelity gate in carcheck

A review of the car-model scripts (`tools/cars/`) listed the body's side elevation, the measured part contours, the
doors, the fastback/bubble shapes and the bowed screens as missing from the generator. Checked against the tree: it
audited **`tools/cars/cars.py`'s own simple `build_car`**, the old `--out` path. The fleet the game ships comes from
`tools/models/blender/build_car.py` driven by the specs, and every point on the list is already in it:

- **Side elevation per kind/style** — `tools/cars/vehicle_profiles.py` (`PROFILES`, `STYLE_OVERRIDES`, e.g. the
  Medicar's bonnet, the garbage truck's cargo top) goes into the spec as `profile`; the Blender builders read it
  (`build_threebox`, `build_onebox`, `build_cabbox`, `build_tractor`, `build_trailer`, `build_tank`). The named body
  shapes add their own: `vehicle_types.BODY_SHAPES` — fastback (A-Type 42, Z-Type 70), bubble (Stinger 46), hypercar
  (Schmidt 36) — with the fastback tail sink and the bubble canopy as branches in `build_threebox` (`fastback`,
  `bubble`, `tail_sink`), and the Beetle's `build_beetle` dome.
- **Measured contours in the geometry** — `carparts.analyse` → spec `parts`; `build_car.py` `add_measured_details`,
  `add_contour_part`, `add_lamps` (each lamp from its `profile`), `add_front_grille`, `add_flank_details` place the
  grille, lamps, vents and trim from those row-span profiles instead of boxes.
- **Doors from the opening art** — `doors.py` → spec `door_art` → `build_car.py` `DOORS` / `door_spans()`: each door
  is cut out of the body's own loft faces (`car_paint_door_<n>`), and the measured `hinge_rear` / `lift` become the
  material's `hinge`/`swing` extras (the Schmidt's lift doors turn about the roof line in the shader).
- **Windscreen bow, split post, bands** — `spritescan` `windscreen_bow` / `_split_post` / `_glass_band` → spec
  `glass.*` → `add_screen_glass_panel` (bow), `add_windscreen_split` (post), `glass_round_allow` (rounded corners).
- **Rim strip and paint** — done at runtime, not baked into the mesh: `models3d_draw.cpp` `PlanUv` samples the sprite
  on the top surfaces and the `kRimColumns` rim strip on the flanks; `frame3d.cpp` / `models3d_draw.cpp` take the
  body paint from the sprite's own chromaticity cluster (the C++ twin of `spritemap.py`).
- **Wheel arches** — `arch_section`, `arch_liner`, `add_arch_lips` (geometry, not only the flank cut).

What was genuinely missing from the list is the last item: **a plan-fidelity gate on the built models** (`carcheck.py`
checked materials, bow, post and tyres, never the footprint). Added to `tools/audit/carcheck.py`:

- `plan_iou(model, spec)` — the mesh's cross-section (the widest x the triangles, and the polyline crossing the
  plane, reach at each z) at the sprite's own 25 stations (`spec.station_half_widths_px`, placed at the sprite's
  length), against the station's half width: `sum(min) / sum(max)`. `measure()` reports it as `plan`, the table has
  its own column, `PLAN_IOU_MIN = 0.90` flags a car below it (exit code 1).
- **Measured** (83 cars, 0.7 s): plan IoU **0.909–0.990, mean 0.958**, 83 cars, **0 flagged**. The lowest are the
  long vehicles whose bumpers stand proud of the sprite (Fire Truck 0.909, the trains 0.917–0.920), the highest the
  trailers and the Medicar (0.985–0.990). The gate is a regression net: the lowest car sits 0.009 above the line, so
  a model that drifts more than about a percent in its plan profile flags.
- The old simple path in `tools/cars/cars.py` (`build_car`, global `PROFILE`) still runs inside
  `tools/models/build_models.py` and writes GLBs the Blender pass then overwrites; it is dead weight in the pipeline
  and its `PROFILE` is the one global height curve the review described. Left alone this turn (nothing reads the
  output); dropping `--out` from the build is the cleanup to do next.

## Turn 295 — the top-down side walls: the sun's face normal taken from the real top-down camera, and the game's face shade in the 3D

(A parallel session landed its own turn 295 the same evening — the car review / `carcheck.py` commit `4d640e33d`; the
two are unrelated, and this section is the shading one.)

After turn 294's height fix the user reported the remaining colour difference: **in the top-down view all the side
walls are darker / shaded**. Measured with a settled pair (2D `shot` vs 3D `glmodels` at the same cell, hour 12, the
2D game camera checked to be on the spot with `REG2_3D_CAMDBG=1`): the road and the pavements matched to **1.00**
but the walls of a building south of the character were **2.02× brighter in the 3D** (2D 39.8 against 3D 80.3).

**Cause 1 — the normal flip used a fake camera (`port/renderer/gl_renderer.cpp` kSceneFS).** The shared core's
`uEye` in the top-down pass is deliberately not the real camera: `TopDownLighting` sets it 14 cells south and 14 up
(`focus + (0, 14, 14)`, what the water's Fresnel and sky reflection were tuned with). The shader's "turn the face's
normal towards the eye" step used that `uEye`, so **every wall within 14 cells of the character got flipped to face
south**. At an afternoon sun (the sun in the north-west: `dir -0.604 -0.446 +0.660` at 14:30) every wall of the 2D
frame was then shaded by `SceneSunTerm` (`uShadeLo` 0.50) while the 3D view — whose camera really is above — lit them
(ndl 0.45 → shape 0.84).
Fix: the scene shader takes its own `uFaceEye` uniform (`GLRenderer::SetFaceEye`, `PortPass3D::SetTopDownFaceEye`,
called each top-down frame from `TopDownLighting` with the game camera's own position and `CurrentTopDownPose()`'s
height: `mCurPos.mZ + 8` above the ground — the same straight-above camera turn 294 reads). `uEye` itself is left to
the water and the fog. Wall measured: 39.8 → 48.6 (+22 %).

**Cause 2 — the game's per-face tile shade is in the top-down view only.** `MapRenderer::set_shading_lev` (default
15) gives every tile face a colour the 2D multiplies its art by: `mColourT1` (the −x face) 215, `mRightColour` (+x)
150, `mColourT3` (−y) 170, `mColourT2` (+y) 195, `mDcolour` (lid) 205; the 2D's PIXEL_LIT formula then does
`ambient × ao × s` in daylight (`uUnlitAmbient = 1`), `lamps × s²`, and no `s` on the ambient at night
(`uUnlitAmbient = 0`). In the scene measured the **ground tiles are drawn 255 (unshaded) and only the vertical
faces carry the shade** (the sampled base colours: 255 dominates, 150/205 for the faces). The 3D world had none of
it, so its walls were 1/0.59–1/0.84 too bright.
Fix: `PortPass3D::FaceShades` (in `world3d_bake.cpp`, next to the `MapRenderer.hpp` include) reads the five values
back (`/255`) → frame rows **24** (`x −x, y +x, z −y, w +y`) and **25** (`x` the lid) of `world_frame.glsl`
(`kWorldFrameRows` 26, `WorldParams::mFrame[26][4]`, the reflection rows with it) and the GL world's own
`uFaceShades` / `uFaceShadeRoof`; `SceneFaceShade(n)` in `lighting.glsl` picks the face by the normal (horizontal
faces 1.0 — the ground and the roofs are unshaded in the 2D), and `Shade(..., float shade)` applies it exactly as the
2D does: `ambient × ao × mix(shade, 1, uNight) + lamps × mix(1, ao, 0.25) × shade²`. Models and sprites pass 1.0.

**Measured after both fixes** (hour 12, cell 122,122, 2560×1440, 2D `shot` vs 3D `glmodels`): the wall 2D 49.1 / 3D
49.0 (**0.999**), the pavement 1.02, the road 1.00, mean abs diff over the frame 9.83 → **5.76** (what is left is the
HUD, the sprites, and one diagonal hazard-striped wall at 1.31 whose 2D colour is a diagonal shade the 3D takes
from its dominant axis). Vulkan parity kept: `vkmodels`/`glmodels` 0.008/255, `vkpost`/`glpost` 0.03 (the frame rows
moved to 26 on both sides). Debug: `REG2_3D_SHADEDBG=1` logs the game's tile base colours.
- Linux, Windows and Android rebuilt.


## Turn 296 — car builder: the windscreen bow reaches the one-box / cab / tractor screens, door seams at the overlap, a door-span gate

Second review of `tools/models/blender/build_car.py`. Checked against the tree: lamps from `parts.lamps` profiles
(`add_lamps` → `add_contour_part_sym` / `round_lamp`), the grille contour in the one-box, cab and beetle/tractor
builders (`add_front_grille`, `add_measured_details`), the `fastback` / `bubble` / `hypercar` branches in
`build_threebox`, `parts.panels` for the roof/glass bands and the measured door art were already in. Two gaps were
real:

- **`windscreen_bow` only in the three-box path.** The one-box (van, bus, train), cab (truck, pickup, tow) and
  tractor windscreens come from `add_screen_glass_panel` with no warp — the measured bow of the sprite was dropped.
  The bow is now `screen_bow_warp(z0, z1)` (the same quartic the three-box cabin used) and passed at those three
  call sites. A body whose loft was warped with the same function (the three-box cabin, `warp_z`) moves the screen
  with it, but these bodies are not warped, so `add_screen_glass_panel(..., follow=True)` re-reads the wall at the
  moved z for the vertex's height — without it the moved corners kept the height of the z they left and sank
  15–23 mm under the raked paint (checked on 63/69/76: min clearance against the old screen plane −0.001 before
  `follow`, −0.0001 after). Cars changed: **63 Truck Cab** (front edge corners set back up to 4.6 mm), **69 U-Jerk
  Truck** (6.1 mm), **76 Wreck 4** (7.4 mm); 60 Train Cab has a 0.39 px bow but its train profile has `rake` 0 (no
  raked screen), unchanged.
- **Overlapping door spans went wholly to the front door.** The delta art of the Cop Car (12) overlaps its own
  doors by 0.047 cells and the Shark (18) by 0.031; `door_at` takes the first span that covers a face, so the
  front door kept the whole overlap and the rear one lost it (Cop Car door 2/3 `0.113..0.285` against the
  measured `0.070..0.289`, 0.043 off). `door_spans()` now resolves the overlap: a measured doorway keeps its span
  against one estimated from the table, and two measured (or two estimated) split it at the midpoint — the edge
  the flank windows already split at. Cop Car doors `0/1 −0.113..0.094`, `2/3 0.094..0.285` (worst end
  0.043 → **0.023**), Shark 0.027 → **0.015**; Sports Limousine (33) and A-Type (42), an unmeasured rear door
  riding over a measured front one, 0.035 / 0.048 → **0.004**.
- **`carcheck.py` door gate.** New `door` column (`door_span_off`): the worst end of every `car_paint_door_<n>`
  against the doorway its opening frames measured (spec `door_art` z0/z1), a lifting door (`shape.doors == "up"`,
  whose art rows are the panel's landing place) skipped; flagged above `DOOR_SPAN_TOL = 0.030` (exit 1).
  **Measured** after rebuilding 7 models (012, 018, 033, 042 door spans; 063, 069, 076 bow): 83 cars, **0 flagged**,
  door max 0.023, plan IoU unchanged 0.909–0.990 (mean 0.958); `audit_car_models.py` still the 8 pre-existing
  trailer overhangs.
- **Left open**: the three-box nose grille is still the hardcoded trim box — 21 three-box cars carry
  `parts.grille.profile`, but on some sprites the measured grille is one-sided (Romero's spans −0.08..0.45 of the
  half width) and wants symmetrising before it can drive the nose.

## Turn 297 — the car tools consolidated into five files, by topic

The twelve scripts in `tools/cars/` were merged by topic into five files (the user ships them to another agent, which
takes a limited number of files). Every function, constant and output is unchanged; the commands of the merged
files take the old tool name as their first argument with the same flags, and the bare `spritescan.py` /
`carparts.py` / `sprite_study.py` call is the default command (the old command line).

- **`spritescan.py`** = `spritescan.py` + `spritesections.py` + `spriterim.py` + `doors.py`: `SpriteParts` and the
  coarse masks; `sections(parts)`; `rim(parts)` / `side_strip` / `strip_image`; `measure_door` /
  `door_side_from_table` and the door-frame `Atlas`. Commands: none (scan, `parts.json`), `sections`, `rim`,
  `doors`.
- **`carparts.py`** = `carparts.py` + `spritemap.py`: the per-pixel part labels (`analyse`) and the pixel-level
  paint/detail map (`analyze`, `map_debug_image`). Commands: none (part map), `map`. The unused duplicates
  `_chromaticity` / `_median_rgb` / `_kmeans_quantile` / `_paint_base` of `spritemap.py` were dropped (`spritescan.py`
  has the ones in use).
- **`vehicle_types.py`** = `vehicle_types.py` + `vehicle_profiles.py`: roster, `BODY_SHAPES`, `DOOR_SWINGS`, and
  `PROFILES` / `STYLE_OVERRIDES` / `profile(kind, style)`. Commands: none (roster + profile table), `types`,
  `profiles`.
- **`sprite_study.py`** = `sprite_study.py` + `car_anatomy.py` + `atlas_sheet.py`: the section study (`study`,
  default), the anatomy document (`anatomy`), the contact sheets (`sheet`); `car_anatomy.measure` → `measure_anatomy`.
- **`cars.py`** unchanged apart from its imports (`spritescan.sections`, `spritescan.rim`, `vehicle_types.profile`).
  The generated anatomy document (`CARS-3D.md`) and the comments in `build_car.py` name the new commands.
- **Verified bit-identical** against the old scripts (copies kept in `/tmp/oldtools`): `spritescan` (2 cars),
  `sections`, `rim`, `doors --spec/--out`, `carparts`, `spritemap`, `sprite_study` (`--only car,sports`, `--render`,
  `--prior-out`), `car_anatomy`, `atlas_sheet` — `diff -rq` clean on every output file; `cars.py --dump-spec`
  regenerated all 83 `car_spec_NNN.json` equal to the committed ones (`doors.json` beside them). `python3 -m
  compileall tools/cars`, `carcheck.py` and `audit_car_models.py`: unchanged.

## Turn 298 — `build_car.py` hardening: spec validation, glass-grid check, mesh check and a safe export

The second review of `tools/models/blender/build_car.py` (input robustness 5/10, "hardening the generator first") was
checked against the tree. Its P1/P2 items were real: the spec fields were read bare (`spec["size_px"]` → KeyError),
`stations_count - 1` divided by zero for a one-station spec, `add_glass_panel` indexed `grid[0]` without checking the
rows, nothing checked the finished mesh, and the export neither created the folder nor checked its result.

- **`validate_spec()`** (right after the spec is loaded, before `read_factory_settings`): required
  `size_px`/`art_px`/`cells_per_px`/`station_half_widths_px`; both entries of the pairs finite and positive; at least
  two stations (this is what kept `stations_count - 1` safe); every station `[row, half_width]` a finite pair, half
  width > 0, rows strictly increasing; `type` one of the 17 known kinds (`KNOWN_KINDS`); `table` an object whose
  `front_window`/`rear_window`/`front_wheel`/`rear_wheel`, when present, are finite. Errors are `SystemExit` with the
  spec path and field name. **Negative tests** (10 mutated copies of `car_spec_000.json`, Blender
  `--python-exit-code 1`): missing field, 1 station, 0 stations, zero width, unknown type, negative half width, string
  half width, zero `cells_per_px`, NaN `front_wheel`, equal consecutive rows — all exit **1** with the named field, no
  traceback.
- **`add_glass_panel`**: returns on an empty grid and raises `ValueError` on a ragged one (row lengths differ) rather
  than silently letting the loops index short rows.
- **`check_mesh()`** (on the finished bmesh, before `to_mesh`): aborts on an empty mesh, non-finite vertex
  coordinates or a face whose material index is not a real slot; counts zero-area faces, boundary edges and
  non-manifold edges (>2 faces; boundary edges are normal, the glass panes are open sheets). The `built …` line now
  prints them: 83 cars, **0 zero-area, 0 non-manifold, 79 671 boundary edges**, faces 854–3299.
- **Export**: `os.path.abspath(glb_out)`, creates the output folder (clean message on `OSError`), wraps the glTF
  operator in try/except and fails when the operator did not return `FINISHED` or the file is missing/empty. Tested:
  a nonexistent output folder is created and the file written; `/proc/nope/...` exits 1 with the folder in the message.
- **`add_doors()`** (a no-op wrapper; doors are cut from the loft faces in the builders) removed; its explanation is
  now a comment over the hinge/swing extras.
- **Verified**: all 83 models rebuilt with `--python-exit-code 1` — all succeed, **every `.glb` byte-identical** to the
  committed one (no geometry change); `carcheck.py` 83 cars 0 flagged; `audit_car_models.py` the same 8 trailer
  overhangs.
- **Not done from the review (open, item 25)**: the `CarBuilder` class to replace the module globals, generation
  timings, and a Python unit-test file for the geometry functions.

## Turn 299 — the last colour difference: captured per-face shade and the top-down's tile filter

The user: the two views are much closer now, but slight colour differences remain; refine as far as possible,
changing as little of the top-down view as possible.

**Measured first** (settled 2D `shot` vs 3D `glmodels` at the same cell — the 2D camera verified on the spot with
`REG2_3D_CAMDBG=1`, 2560x1440, ENHANCED except where noted): inner-frame mean abs diff 3.8–5.5/255 (15–24 % of pixels
> 8), hard walls 0.999–1.00, road 1.005, pavement 1.009 — but one grazing diagonal-striped wall was **1.43× brighter
in 3D**, and the diff heat map pointed at it alone.

**Two causes, both in the 3D world's inputs:**

1. **The face shade was guessed from the normal.** Turn 295 mapped a face's normal to the five `set_shading_lev` face
   colours (-x/+x/-y/+y/lid). That misses every face whose colour is not the axis face: diagonal walls (the 2D uses
   `mDiagUpLeft/UpRight/DownLeft/DownRightColour`), three- and four-sided diagonal corners (`mTriDiag*`), slopes
   (`mSlope*`), any `colour_sel` lid. Worse, the bake runs with the shading level at its default (15: 215/150/195/170/
   205) while the level script later sets 27 (183/66/147/102/165) — so a value captured at bake time is only
   meaningful through the *field* it came from.
   Fix: the capture carries the base colour the game's own draw call passed (`RenderVerts(baseColour)` →
   `CaptureTriangle(..., shade)`), the build maps that value to one of the **eight distinct values** `set_shading_lev`
   produces (`PortPass3D::FaceShadeGroups`: mColourT1, mRightColour, mColourT2, mColourT3, mDcolour,
   mDiagUpRightColour, mSlopeSouthColour, mSlopeEastColour — read live from `gpMapRenderer` every frame), and the
   vertex carries a *code*: >= 0 a raw shade (1 = unshaded, the ground and the roofs), < 0 -(group + 1). The shader's
   `SceneFaceShade(code)` looks the live value up from two `vec4` uniforms (GL) / frame rows 24/25 (Vulkan, still 26
   rows) — so a script's `SET_SHADING_LEV` moves the 3D faces with the top-down ones. Faces the bake rebuilt itself
   (no draw call) take their group from the normal as before. New vertex attribute `aShade` (location 3; GL
   `Vertex::mShade`, `VulkanVertex::mShade`, `world.vert/frag.glsl`, `BuildWorldPipeline` attribute list).
2. **The 3D sampled its tiles with NEAREST magnification while the 2D uses the `gl_texture_filter` option**
   (ENHANCED = 2 anisotropic: LINEAR mag, trilinear mips, anisotropy 16). On a wall seen at a grazing angle the
   nearest-sampled 3D put whole texels of the yellow stripe at full brightness (p90 141.7 vs the 2D's 53.0) — a
   measured 1.43× mean. Fix: `EnsureTileSampler` in `world3d.cpp` builds a sampler from `PortPass3D::TileTextureFilter()`
   (the renderer's `mTextureFilter`): pixelated → NEAREST, bilinear/sharp → LINEAR (no mips), trilinear/anisotropic →
   LINEAR + LINEAR_MIPMAP_LINEAR + anisotropxy 16 (REPEAT wrap: the sea ring's UVs run past one tile, a tile's own
   stay inside 0..1). The Vulkan tile sampler mirrors it (`CreateTileSampler`, device feature `samplerAnisotropy`
   enabled when supported, `sMaxAnisotropy` from the limits).

**Measured after both** (same cells, hour 12, 2560x1440, inner frame 13–78 % height / 10–90 % width):
| cell | inner mean abs diff before → after | > 8 before → after | brightness 3D/2D |
|---|---|---|---|
| 122,122 | 5.45 → **2.60** | 16.6 % → **4.5 %** | 1.021 → **1.006** |
| 150,150 | 3.80 → **2.63** | 10.6 % → **2.1 %** | 0.989 → 0.989 |
| 100,100 | 3.90 → **1.65** | 12.9 % → **1.3 %** | 1.009 → **1.004** |
and the grazing hazard wall 1.432 → **1.055**, roof 1.000, pavement 1.009, road 1.005. What remains in the diff map is
the HUD (top strips, minimap), the 2D sprites vs 3D models/pedestrians, and 1-px tile outlines (the tile art's own
edges through the two different filter paths). Vulkan parity: `vkmodels`/`glmodels` **0.011/255**, `vkpost`/`glpost`
0.025 (the Vulkan sampler mirrors the option; anisotropy enabled only when the device has it).
The top-down view is untouched (the capture hook is the bake's own `RenderVerts` capture branch).
Debug: `REG2_3D_SHADEDBG=1` now also logs the bake-time groups and the captured shade tally; `REG2_3D_TRIDUMP` gained
a `shade` column.
- Linux, Windows and Android rebuilt.

## Turn 300 — restore the upstream pause-panel geometry

The pause screen's black panel had been changed in `port/src/menu.cpp` to hug and center each page. Restored its
upstream fixed bounds in `GetLayout` and `Draw`, including the original panel top and bottom; retained the existing
menu item safety/layout work and all settings, including `SHADERS` and `3D VIEW` from `settings.cpp`.

The separate `port/src/pause_menu_gta2.cpp` remains a small presentation layer called from `Hud::DrawGui`; it adds
a red GTA2-style page header without replacing the upstream menu's navigation or actions. Verified with
`tools/build3d.sh` and a hidden game run at 2560x1440: the pause page rendered, the background spans the upstream
menu area, and the game exited through the test API.


## Turn 301 — the car texturing path extracted for review; the honest re-check of "the models are still poor"

The user asked (turn 301): the models are still poor after the last fixes, re-investigate, and copy the function
that puts the textures onto the vehicles into a file for an external review.

**1. Found a real reason why the in-game test shots looked worse than the models are — the test car's own colours.**
The `REG2_3D_TESTMODEL` car in `Source/3D/frame3d.cpp` always passed the fixed red `kTestCar`
(paint `0.62, 0.13, 0.12`) as `colours[4][3]`, while `REG2_3D_TESTSKIN=<sprite>` put a *different* car's sprite on
its roof. The paint lacquer (`models.frag.glsl`, `texel.rgb = mix(texel.rgb, lacquer, 0.90)` with `lacquer` from
`uPaint`) therefore painted a brown/tan sprite over red, and every model judged in the hidden game so far was judged
with the wrong paint. Fix: with a skin the test car now reads its four colours from that sprite the way a live car
does — `ReadCarLook(pSkin, testColours)` (paint from the pixel analyser's cluster via `CarPaintSample`, darkest,
brightest, reddest in the rear band); without a skin the fixed `kTestCar` colours stay. `reg2` rebuilt, hidden game
on API port 4601 re-shot: Romero (0) is now brown/tan like its sprite, the van (68) and Stinger (36) like theirs.
What still looks wrong in those corrected shots is listed below, and it is not the colours any more.

**2. The extraction** — `docs-3d/car-texturing-fragment.md` (2631 lines, 40 code blocks, every one with its file and
line range, verbatim from the tree):
- `Source/3D/shader/models.frag.glsl` — the plan-mapping uniforms, `PlanUv`, `PlanRimUv`, the `main()` block that
  samples sprite/rim/end, smooths the area above the band, applies the paint lacquer and the glass tint;
- `Source/3D/models3d_draw.hpp` — the `Instance` fields that carry the plan;
- `Source/3D/models3d_draw.cpp` — `SpriteTex`, `CarSlot`, the `AddCar` overloads, `FindSpriteTexture/Class/Rim`,
  `RimRow`/`BandSize`/`ClampDepth`/`SmoothDepth`/`BuildRimStrip`/`EndRow`/`BuildEndStrip`,
  `SpriteUpscale`/`Lanczos3`/`LanczosTable`/`UpscaleLanczos`/`BlurPaintTexture`/`SetSpriteTexParams`,
  `AnalyzeCarSpritePaint`, `UploadSpriteTextures`, `CartexScaleOverride`/`CarTextureExact`/`CarTextureTier`,
  `EnsureSpriteEntry`, `SpriteTexture`, `CarPaintSample`, the three `Draw` blocks (tier choice, per-instance uniforms,
  per-material `uPlanPaint`/`uGlass`) and the glass-name check;
- `Source/3D/frame3d.cpp` — `ReadCarLook`, `ReadCarPlan`, the live car's `AddCar` call.
The file ends with the short list of weak points to look at first.

**3. What the corrected screenshots and the code say is still wrong** (screenshots taken with the test car in the
hidden game at `REG2_3D_TESTDIST=2.2`, skins 0/11/36/42/46/68; sprites from `/tmp/atlases`):

a. **Arch lips and the Beetle's fender domes are painted with the sprite's wheel pixels.** `add_arch_lips`
   (`build_car.py`) puts a flare ring proud of the flank around each wheel opening, and the fender domes
   (`loft_dome`) sit over the wheel too; in plan both land on the sprite's tyre/arch rows. The top branch of
   `PlanUv` samples the sprite there (the pixel is not paint-class, so the lacquer pass skips it) and the
   `PlanRimUv` flank branch samples the rim strip's outermost column on the same rows. Measured on the sprite's own
   outer pixel at `front_wheel`/`rear_wheel`: car 0 `0.24/0.19/0.18` vs paint `0.46/0.33/0.26`, car 46
   `0.24/0.12/0.10` vs `0.46/0.32/0.26`, car 11 (bus) `0.18/0.23/0.20` vs `0.59/0.67/0.77` — a 2–3× darker ring on
   every wheel arch, which is exactly the brown/grey blobs around the wheels in the shots.
b. **Nose and tail caps are "curtains".** `PlanRimUv`'s end branch (`z = 2`) maps `u` across the car's width in
   sprite columns and `v` over only the sprite's first/last `uRimBand` rows; over a tall cap every column of the end
   row is stretched over the whole wall → the vertical stripes on the van's and Romero's nose/tail (in the shots the
   front of 68 and both ends of 0). `PlanUv`'s fallback for an end face outside the band hard-codes `0.26` of the
   length as the cap.
c. **The lacquer and the panel average erase the sprite from the top surfaces.** On a top face where the class map
   says paint, the sample is 90 % `uPaint * shade(0.86..1.10)` — the sprite's own shading, creases, stripes and vents
   on bonnet/roof are gone (`sheet_r0` bonnet is a nearly uniform tan slab), and above the rim band a 25-tap average
   along the strip turns the upper flank into one flat panel.
d. **Glass is only a tint.** `glassFace` takes `uColour` plus a small fresnel; the plan never goes on glass, so the
   side windows are flat black rectangles and the Stinger's (36) / Schmidt's glass dome is one black balloon.
e. **Geometry, not texture:** the body is still a straight-sided tub (`rounded_section` + `loft`, constant
   `top_scale`, no shoulder crease), the wheel arches are holes with a proud ring rather than formed arches, the
   fins/spoiler of the three-box cars are thin flat plates standing off the body, and the bubble/teardrop greenhouse
   is a quarter-sphere over the windscreen + barrel + cone (`build_threebox`, `bubble`/`teardrop` branches).
   Wheel/arch/lamps/bumpers are placed from the spec's numbers, not from the `parts` contours (`parts.grille.profile`
   is still unused in `build_threebox`, open item 24).

**ROI order for the next turn:** (a) then (c) then (b) then (d) then (e) — (a) and (c) are pure shader/material
changes in the extracted fragment and change every model at once; (b) needs a geometry decision (taper the cap or
paint it from the flank band); (e) is the large `build_car.py` work the earlier reviews listed.

The extraction is for the review; no rendering behaviour was changed this turn beyond the test car's colours.

## Turn 302 — make the pause menu read as a complete GTA2-style screen

The initial separate pause-menu layer only added a page header and selected-row treatment, which left the right
side of the panel unused and made the main pause page inherit the generic `OPTIONS` title. `PortMenu::Draw`
(`port/src/menu.cpp`) now supplies the explicit `PAUSE MENU` title on the in-game root page and passes the current
selection plus an action-specific description to `PortPauseMenuGta2::DrawMainDetails`
(`port/src/pause_menu_gta2.cpp`). The card uses the free right column; the original panel bounds, list layout,
navigation, and actions are unchanged.

Verified with `tools/build3d.sh` and a hidden 2560x1440 game run. Screenshots of `RESUME` and `MAP (M)` show the
pause-specific header, selected-row treatment, and matching contextual descriptions; the full-width upstream black
panel is unchanged. The test API moved the selection from `RESUME` to `MAP (M)` and accepted `quit`; the game process
then exited with code 139, as in the earlier hidden run (post-quit behavior not investigated).

## Turn 303 — replace the pause panel with fullscreen tabs

The previous pause screen still used the upstream panel and did not provide the requested GTA: San Andreas-style
full-screen navigation. `PortMenu` now presents six persistent bottom tabs (`LOAD`, `BRIEF`, `MAP`, `STATS`,
`OPTIONS`, `GAME`), with left/right switching tabs and up/down navigation within them. The separate renderer in
`port/src/pause_menu_gta2.cpp` draws the full-screen backdrop, category bar, and a control legend; the old centered
hints are suppressed to avoid overlapping the details card. Existing settings pages and their `SHADERS` / `3D VIEW`
options are unchanged. Categories without content are explicitly disabled, including `LOAD` when there are no saves.

Verification: `cmake --build build/build-linux --target gta2` passed. A hidden 2560x1440 game run verified tab
switching, that Enter on empty `LOAD` does not open a page, `OPTIONS` opens the existing settings tree, Escape returns
to the tabs, and the control legend changes for subpages. Screenshots confirmed that the full-screen layout has no
overlapping legacy hints.

## Turn 304 — direct pause pages and resolution-aware map typography

The map and statistics pages had a redundant `BACK` menu row, and the map's control hints could run into the right
edge after adopting the main-menu typeface. `PortMenu::Draw` now omits that row on direct-content tabs while Escape
still resumes. `DrawMapPage` in `port/src/pause_menu.cpp` reserves the header/tab viewport, removes the duplicated
map title from its legend column, uses the main-menu font for the legend, and scales the compact control hints with
the available column width. The fullscreen renderer displays tab/resume controls on the other direct-content pages.
Clicks outside the map viewport are forwarded to tab selection; map dragging and waypoint clicks remain in the map.

Verification: Linux `gta2` build passed. Hidden 2560x1440 screenshots show the map title, map, legend, and bottom tabs
in separate regions; right switches to statistics without another Enter, the `BACK` row is absent, and Escape resumes.
The map viewport ends at `menuTop + 422*scale`, before the tab bar at `menuTop + 430*scale`.

## Turn 305 — the car sprite baked into a texture: uv in the models, one sheet per sprite, the shader only samples

The turn-301 review asked for the sprite texturing to be independent of the fragment shader. It now is: the car
models carry the uv of the sprite atlas and the renderer builds, once per sprite, the sheet those uv address. The
shader samples `texture(uSheet, vUv)` like any other textured model — `PlanUv`/`PlanRimUv`, the rim/end/class
textures and the second paint lacquer are no longer used for a car (`REG2_3D_CARSHEET=0` keeps the old path for an A/B).

**The atlas layout (fixed, shared by the builder and the renderer):** `plan` u [0, .75] v [0, .75) (the sprite's
picture seen from above), `flank` u [.75, .875] left and [.875, 1] right v [0, .75) (u = the height fraction sill→roof,
v = along the body), `rear` u [0, .5] and `front` u [.5, 1] v [.75, 1] (u = across the width, v = the height
fraction). Every region is inset by `PLAN_UV_PAD` / `kSheetPad` = 0.008 so a bilinear tap on an edge stays inside it.

- `tools/models/blender/build_car.py`: `PLAN_UV_REGIONS`, `plan_uv()`, `bake_plan_uv()` — every face of a paint
  material gets the uv of its region from its rest-pose position and its normal, with the shader's rules read once
  per face (top faces → plan; a flank face inside the rim band → its side's flank panel; a nose/tail face inside the
  end band → that end; a flank face inside the outline but past the band → the panel colour; everything else → plan).
  `forced_panel_uv()` (a `uv_role` face layer set in `add_face`) tags the faces that stand over the sprite's tyres —
  `add_arch_lips` (now `arch_lip_faces`), `rounded_rail` (truck/bus mudguards) and the Beetle's fenders — so they take
  the flank panel colour instead of the plan's wheel pixels. The height fraction is capped at the model's own width
  (`min(top, width)`: a van's roof aerial would otherwise squeeze the body into the bottom 76 % of the flank). The
  builder writes `1 - v`: the glTF exporter flips V again, so the file carries the atlas v as the renderer samples it.
- `Source/3D/models3d_draw.cpp`: `BuildCarSheet()` (the atlas: plan = the analysed sprite at its art rect, upscaled
  and blurred as before; flanks = the rim band by height plus one panel colour per side — the mean of the band's
  innermost column along the body; ends = the end band by height plus one panel colour per end), `UploadCarSheet()`,
  `CarSheetTexture()`, `SpriteTex::mSheetId/mSheetScale/mSheetStale/mSheetPlanW/mSheetPlanH/mSheetTop`. The band
  share of the height is the old shader's `clamp(band*texel/height*3, 0.20, 1.0)`; the `above` fade is the old
  `smoothstep(0.10, 0.78, t)`. Wheel rows of the sprite (`rowUse`): a strip row whose whole band is much darker than
  the sprite's median side row is the tyre the sprite drew, not the body's side — it borrows the nearest body row.
  `Draw`: the sheet replaces the plan texture on unit 0, `uPlanTex = 0`, `uPaint = 0` (the old `noBand` mix and the
  lacquer branch cannot fire), `uHasTexture = 1`, so a paint face takes the plain `vUv` path and every other material
  keeps `(-1, -1)` → its `uColour`. `REG2_3D_CARSHEETDBG=1` dumps each sheet to `/tmp/carsheet_NNN_WxH.rgba` and logs
  the band sizes.
- Verified: all 83 models rebuilt with their uv (`carcheck.py` 83 cars, 0 flagged; `audit_car_models.py` the same 8
  pre-existing trailer overhangs); `reg2` rebuilt; hidden game at API 4601 with the test car for 0, 11, 36, 42, 46
  and 68 against `REG2_3D_CARSHEET=0` (same frame, same camera): the arch lips and the fender domes now wear the body's
  panel colour (was the sprite's tyre), the bonnet/roof show the sprite's own art (the analyser's flat paint with its
  shading; the shader's 0.90 lacquer is gone), the tail/nose panels are one panel colour above the band instead of
  the 7-tap stripe, the flank above the band is one panel colour instead of the 25-tap stripes.

What is still open from turn 301's list: the faces of a van/bus tail and nose that lie just inside the end band (the
rounded rear of the body, further than the band's few texels from the tip) are still mapped to the plan and show the
sprite's rearmost rows as stripes — the same faces the old shader mapped that way; glass is still a flat tint; and
the old plan path (shader `PlanUv`/`PlanRimUv`, rim/end/class textures) is still in the code behind the switch.

## Turn 306 — one renderer at a time: the Vulkan frame path stops rasterising the GL 3D passes

`REG2_3D_VULKANFRAME=1` (turn 289) drew the Vulkan picture into the game's target, but the GL 3D passes ran in full
underneath it — world, model and sprite cards, sky, GL post pass and Compose — and nothing but the model/sprite
capture ever read their result. Both renderers were drawing every 3D frame. Now only the Vulkan backend draws the 3D
picture.

**`PortPass3D::VulkanOnly()`** (`pass3d.cpp`/`.hpp`): true when the Vulkan frame path is on, the previous frame's
Vulkan shot produced a valid picture (`sVkFrameLastOk`, set in `PumpModelShots`) and no `glworld`/`glmodels`/`glpost`
debug shot is waiting (`PortTestApi::GlShotPending`, new in `testapi.cpp`/`.hpp`). Sampled once at the top of the 3D
frame (`frame3d.cpp`, `vkOnly`), so every pass of one frame agrees. The latch means the first frame still runs both
paths, and a Vulkan shot that fails hands the next frame back to the GL passes instead of leaving the 3D view empty.
`REG2_3D_VULKANBOTH=1` restores the old both-renderers mode for A/B.

What is skipped when `vkOnly` holds:
- `frame3d.cpp`: the five `PortWorld3D::Draw` calls — the sun's far and near shadow passes, the lamp shadow tiles,
  the water reflection pass and the colour pass — plus `PortPass3D::PostProcess` and `PortPass3D::Compose`.
  `PortModels3DDraw::Draw(gl)` still runs everywhere: that loop is where `CaptureModelDraw`/`CaptureSpriteDraw` read the
  uniforms, textures and pass index the Vulkan model/sprite replay needs.
- `models3d_draw.cpp`: the five GL rasterisations inside `Draw` (sprite cards in the shadow passes, the model and
  weapon `glDrawElements`, the colour-pass sprite cards and the light effect quads) now sit behind `!VulkanOnly()` —
  the capture beside each one still runs.
- `pass3d.cpp`: `Begin()` returns before binding/clearing the 3D target and before the sky quad, and
  `BeginShadowState` skips the `glClear` of the 8192² depth target (nothing samples that map in Vulkan-only mode).

**One thing that did change the picture** and had to be fixed: `PostProcess` was also what advanced the motion blur's
previous camera (`FillPostValues(..., pAdvancePrev = true)`). Skipping it left `sPrevCamera` wherever the camera had
been before, so the Vulkan post pass blurred along a stale vector — the first Vulkan-only A/B was mean 2.45/255 with
7.9 % of pixels off by > 8, concentrated on every edge (a visibly smeared picture against the both-mode one). New
`PortPass3D::AdvancePostCamera()` does that one piece of per-frame state (guarded by `PostEnabled()` exactly as
`PostProcess` is) and `frame3d.cpp` calls it in the `else` branch.

Verified (hidden game, 2560×1440, `REG2_3D_API=4599`, `REG2_3D_VULKAN=1 REG2_3D_VULKANFRAME=1`, `tp 84.5 243.4`,
`yaw 4.33`, `dist 4.0`, `REG2_3D_HOUR=13.5`, 12 s settle after the move):
- **picture unchanged**: Vulkan-only `shot` vs `REG2_3D_VULKANBOTH=1` `shot` — mean 0.004/255, max 1 level, 0 % > 8
  (two Vulkan-only runs are bit-identical: 0.001). `vkpost` and `glmodels` are the same in both modes (0.003).
- **2D view untouched**: `view 2d` → `view tpp` in Vulkan-only mode gives the GL top-down at 95 fps and the Vulkan 3D
  frame back on the next switch.
- **timings** (`REG2_3D_PROF=1`, same pose, same camera): GL passes per frame 8.6 → 3.8 ms (far shadow 4.80 → 2.06,
  near 1.55 → 1.00, reflection 0.78 → 0.35, world 0.74 → 0.00, models 0.74 → 0.36, post/compose → 0.00) and the frame
  period 95.8 → 81–85 ms. The far-shadow remainder is the caster capture the Vulkan shadow passes replay, not the
  rasterisation.

**What is left in Vulkan** (the user's question; `REG2_3D_VULKANFRAMEDBG=1` now times each shot — `vk3d.cpp`
`WorldShot`, "shot WxH … ms (readback … ms)"):
- **the readback is the frame**: main shot 44.7–55.9 ms at 2560×1440 of which 24.6–32.5 ms is the map+copy, the
  reflection shot 21.2–23.8 ms at 1280×720, and the row flip + `glTexSubImage2D` of 14.7 MB is on top. The GL 3D path
  runs the same scene at 144 fps (6.9 ms/frame). The Vulkan frame path is 12 fps until the shared-image hand-off
  lands (Linux `VK_KHR_external_memory_fd` + `GL_EXT_memory_object_fd`, Android `AHardwareBuffer`, Windows NT handle;
  readback stays as the fallback).
- **shadow maps rendered twice a frame**: the reflection shot (`WorldShot` with `mReflectionMode`) re-renders the far
  and near sun maps and the lamp atlas that the colour shot renders again moments later — the 21 ms reflection shot
  pays for them. Share one set of maps per frame.
- **pipelines and descriptor sets per shot**: every `WorldShot` rebuilds pipelines, descriptor sets and the shadow
  targets' framebuffers (`WorldObjects`); keeping them persistent across frames is the other half of V5.
- **then**: Vulkan by default on desktop, and the GL 3D passes retired — with the capture replaced by a real draw-list
  feed (the GL loop is still what walks the models).
- the smooth top-down ↔ 3D hand-over is **not** lost by this change (the switch still crosses the same frame boundary
  and the Vulkan frame is composited in the same slot), so no screen fade was needed; the visible cost of switching
  today is the frame time difference (95 fps 2D vs 12 fps Vulkan), not the hand-over.

## Turn 307 — remove pause-menu overlap and simplify the tabs

The 2560×1440 screenshot showed that `PortMenu::Draw`'s right-column `DrawMainDetails` card covered the radio value
on the root page. Earlier screenshots were taken on the map/options pages, so they did not expose that overlap. The
card and its renderer are removed. Fullscreen pause selection now uses red text only; the selected-row frame remains
for the original frontend. The header, screen-edge rules, tab backgrounds, and separators are removed, leaving a
plain black screen and a centered tab row. `PauseTabsLayout` measures translated labels, keeps their click targets
aligned with the compact spacing, and sizes the row to the active screen width.

Verified with `cmake --build build/build-linux --target gta2` and a hidden game run at 2560×1440: the MAP and GAME
pages render without frames, the GAME page shows the root options without the overlapping card, and the active tab
and selected row are red text. Keyboard navigation from MAP to GAME works.

## Turn 308 — wheels and arches: the opening, the wheel-well drum and the lip sized to the tyre

The user: the wheels/tyres and the fenders look out of proportion. Measured in the game (test car, cars 0/11/36/42/46/68)
and in `modelsheet.py`: the tyre itself was about right, but everything around it was not —

- `ARCH_RADIUS = 1.30`: the wheel opening cut out of the flank was 30 % wider than the wheel it holds;
- the wheel-well drum behind the opening (`arch_liner` in `add_wheels`) was `arch_radius + max(0.018, width*0.050)`
  — a dark disc up to 0.29 across on a van (46 % of the body's height, 0.20 on a sedan = 61 %): the "big dark blob"
  around every wheel;
- the arch lip (`add_arch_lips`) flared `max(0.012, width*0.042)` — a pale eyebrow twice the size of the trim it is
  meant to be;
- `car_wheel_radius()` halved the sprite's own wheel measurement: `wheels[].ry` in the spec is the tyre blob's half
  height (`ry = (by1 - by0 + 1) * 0.5` in `spritescan._find_wheels`), i.e. the radius, and the builder took it as a
  diameter, halved it again and then clamped the ratio at 0.90 — so the measurement never mattered (every car sat at
  0.90 of the formula);
- and the one-box builder's kind multiplier (`van 1.30`, `bus/apc/wreck 1.15`) made a van's tyre 17 % larger than the
  sprite draws it.

Fixed in `tools/models/blender/build_car.py`:

- `car_wheel_radius()`: `sprite_radius = max(wheels[].ry) * cell_z` (no second halving) and the formula is trimmed by
  `clamp(sprite_radius / formula, 0.85, 1.15)` — the sprite is trusted to ±15 % (its blob is a sliver hidden under the
  body on some sprites — Hot Dog, Pickup, Truck measure 0.3–0.4 of the formula — and a full-width blob must not turn a
  car into a monster truck);
- `ARCH_RADIUS` 1.30 → **1.10**;
- `add_wheels`: `liner_radius = arch_radius + max(0.007, width * 0.016)` (was `max(0.018, width * 0.050)`);
- `add_arch_lips`: `flare = max(0.007, width * 0.022)` (was `max(0.012, width * 0.042)`);
- the one-box `wheel_scale`: van 1.30 / bus 1.15 → **1.0** (buggy 1.45 → 1.20), the sprite already measured the wheel.

Measured (radius in cells, then the opening and the liner drum around it):

| car | sprite radius | wheel before → after | opening before → after | liner drum before → after |
|---|---|---|---|---|
| 0 Romero | 0.0664 | 0.0594 → **0.0664** | 0.0772 → 0.0730 | 0.1022 → **0.0810** |
| 68 Van | 0.0742 | 0.0869 → **0.0742** | 0.1129 → 0.0816 | 0.1457 → **0.0921** |
| 11 Bus | 0.1008 | 0.0873 → **0.0970** | 0.1135 → 0.1067 | 0.1448 → **0.1167** |
| 42 A-Type | 0.0714 | 0.0532 → **0.0679** | 0.0691 → 0.0747 | 0.0910 → **0.0817** |
| 36 Schmidt | 0.0602 | 0.0456 → **0.0582** | 0.0592 → 0.0640 | 0.0780 → **0.0710** |

So: normal cars' tyres follow the sprite (the halved measurement had them 10–30 % under it), the van's shrinks to its
sprite size, and the dark ring around every wheel (the drum) is now a thin margin past the opening instead of a disc
bigger than the wheel.

Verification: all 83 models rebuilt; `carcheck.py` 83 cars 0 flagged (the tyre column included); `audit_car_models.py`
the same 8 pre-existing trailer overhangs; hidden game at API 4601, test car shots for 0/11/36/42/46/68 (wheels sit in
tight arches, no dark disc, no eyebrow lip); `modelsheet.py` geometry views for 0/68/11/54/63/6.

## Turn 309 — the Vulkan readback in cached host memory: the 3D frame 82 → 56 ms

With one renderer at a time (turn 306) the frame is the two Vulkan shots: the colour shot and the water mirror's
reflection shot. `REG2_3D_VULKANFRAMEDBG=1` now prints each shot's parts — `shot WxH … ms (build A, gpu B, readback C)`
plus the running build total after each step (`build targets / world pipelines / model+sprite ppl / buffers /
model textures / sets+textures`). Measured at 2560×1440: main shot 44.7–55.9 ms of which **readback 24.6–32.5 ms**,
reflection shot 21.2–23.8 ms.

**The readback was the frame.** `CreateReadback` asked for `HOST_VISIBLE | HOST_COHERENT` memory — on this machine that
is the uncached host heap, and reading 14.7 MB of it cost 25–32 ms (≈ 500 MB/s). It now asks for
`HOST_VISIBLE | HOST_CACHED | HOST_COHERENT` first and falls back to the old pair only when the device has no cached
host type (`REG2_3D_VULKANFRAMEDBG=1` logs the chosen memory type: here type 5, flags 0xe). Readback 24.6–32.5 →
**2.0–2.9 ms**.

**One less full-frame copy.** `CompositeVulkanFrame` built a row-flipped 14.7 MB copy of the readback every frame
because the present draw mirrored the quad (`uFlipY = -1`) like `Compose` does for the GL target. The readback is the
GL picture row for row, so the texture is now uploaded straight from it and the quad is mirrored instead
(`uFlipY = +1`) — same picture, no copy, no 14.7 MB scratch buffer.

Verified (hidden game at 2560×1440, `REG2_3D_VULKAN=1 REG2_3D_VULKANFRAME=1`, `tp 84.5 243.4 yaw 4.33 dist 4.0`,
`REG2_3D_HOUR=13.5`): `shot` of the Vulkan-only frame vs `REG2_3D_VULKANBOTH=1` **0.013/255 mean, 0.01 % > 8**
(the same residue as before the change, motion-blur timing between two runs) and the picture is the right way up;
the 2D view unchanged.

| per 3D frame (2560×1440) | t306 | t309 |
|---|---|---|
| colour shot | 44.7–55.9 ms (readback 24.6–32.5) | 21.3–24.6 ms (build ~10, gpu ~10, readback 2–2.9) |
| reflection shot (1280×720) | 21.2–23.8 ms | ~20 ms (build ~10.6, gpu ~9.4) |
| frame period / fps | 81–85 ms / 12 fps | **54–57 ms / 17–18 fps** |

**What the build split says about the next item** (it is no longer the readback): per shot — targets 0.1 ms, world
pipelines 0.3 ms, model+sprite pipelines 0.6 ms, **buffers ~2.5–7 ms** (the captured model meshes re-converted and
re-uploaded into one concatenated buffer, the caster lists, the UBO slices), **captured model textures ~2–6 ms**
(every texture the GL path uploaded is created and uploaded again as a Vulkan image each shot), descriptor sets
~0.5 ms. So the next step is a persistent asset cache (one Vulkan image per captured texture keyed by its registry
entry, one vertex/index buffer per model mesh instead of the per-shot concatenation), then the shadow maps rendered
once per frame (measured: turning the Vulkan shadow maps off with `REG2_3D_NOSHADOWMAPS=1` takes the colour shot
45.5 → 39.7 ms and the reflection shot 19.5 → 15.7 ms), then the shared-image hand-off (now worth ~2 ms of readback
plus the 14.7 MB upload, so it has dropped down the list).

## Turn 310 — centre the pause root and split the tabs into two rows

The six tabs were still in one row, and the GAME page's menu items remained left-aligned at the old x=140 layout.
The single-row footer also left no consistent corner for device-specific controls. The 640×480 pause canvas now has:

- a centered `PAUSE MENU` header and root content, vertically centred in y=66..408; RADIO's label, station and arrows
  are positioned as one centered group. The layout shift is shared with mouse hit testing and only applies to the pause
  root, so frontend and settings-page layouts are unchanged;
- three tab columns over two rows at x=10..430 and y=422/447. Labels use the main-menu font at scale 1.0 (was 0.72),
  and `PauseTabAt` uses the same cells and row bounds for mouse selection;
- a bottom-right legend in the existing menu font. It changes between keyboard glyphs, controller glyphs, and touch
  prompts using `PadMode()`/`TouchHints()`. The map keeps its own waypoint instructions above this footer.

Verification: `tools/build3d.sh --target reg2` passes. Hidden keyboard screenshots at 2560×1440 were checked on MAP,
OPTIONS, and GAME: the 3×2 tabs and their selected state render correctly, root content is centered, and the final
legend row stays inside the bottom edge. The tab grid, content and legend use the existing scaled 640×480 canvas.
No physical controller was available; its prompt path uses the existing active-pad glyph mapping and input handling.

## Turn 311 — the split rear window: the analysis measures the pillar, Romero (and Benson, A-Type, Trance-Am) get the sprite's two-pane rear glass

The user pointed at the **Romero (car 0)**: the model had a flat rectangular rear window while its sprite draws two
panes split by a body-coloured V pillar (the sprite's glass mask, rows 95..108 of the reversed art: panes at columns
19..31 and 36..47, the pillar the 4-px gap at 32..35). The analysis measured a split only on the **windscreen**
(`spritescan._split_post` → `glass.windscreen_split` / `windscreen_post`); the rear window only had its width and
corner rounding (`_glass_band`), so no spec carried a rear pillar and `build_threebox` laid the rear screen as one
pane.

- `tools/cars/spritescan.py`: **`_rear_split()`** — the pillar of a split rear window read as a hole in the glass
  mask: a run of columns in the middle half of the band with no glass in (nearly) every row of the band and glass on
  the columns either side of it. A `_split_post` brighter-centre fallback is wrong for the rear (it fired on plain
  uniform glass: the Aniston's rear pane measured a post 13 % of the body wide where the art has none), so the rear
  window uses the hole only. `_find_glass` stores `rear_post` and `rear_window_split` next to the windscreen's pair
  (only when the rear band was measured — a synthetic rear window has no pillar).
- `tools/cars/cars.py` (spec dump): `glass.rear_window_split` and `glass.rear_post` beside `windscreen_split` /
  `windscreen_post`.
- `tools/models/blender/build_car.py` (`build_threebox`): a post on the rear screen — `add_windscreen_split` along the
  screen's own rake (`belt + rise * rake(1 - t)`, the fastback's `lerp(cabin_top, rear_base_top, rake(t))`), from
  where the glass starts behind the roof (`rw_glass_start`) to the boot line, radius from the measured pillar width
  (`w * width * 0.5`, clamped 0.004..0.016) as the windscreen's post already does.

Measured on the 28 cars whose rear window the art actually draws (the other 55 are table-placed): only four carry a
split rear window — **0 Romero** (pillar 0.060 of the body's width), **35 Benson** (0.095), **42 A-Type** (0.030),
**62 Trance-Am** (0.034). The rest (Aniston BD4, Beamer, Minx, Meteor, Miara, Z-Type, ...) have a plain pane.

Verification: all 83 specs regenerated (`cars.py --dump-spec`, only `glass` changed — the two new fields everywhere),
4 GLBs changed (0, 35, 42, 62), `carcheck.py` 83 cars 0 flagged, `audit_car_models.py` the same 8 trailer overhangs;
`modelsheet.py` geometry views for 0/35/42/62 (two panes and the post in the top and back views) and the hidden game
at API 4601 (`REG2_3D_TESTCAR=0`, `TESTSKIN=0`): the Romero's rear window now shows the two panes split by the
body-coloured post like the sprite.

## Turn 312 — arrow pictures in the pause legend and Escape back to the tabs

The pause footer still printed `UP/DOWN` as words while left/right, Enter and Escape had key pictures, and the pad
legend drew only the d-pad's left arm twice. The prompt atlas had a single keyboard Left cell and one d-pad left arm,
so there was nothing to draw up, down or the d-pad's other arms with. Navigation also skipped a level: Escape on the
`MAP`, `STATS` or `BRIEF` content page (the page a tab loads directly) resumed the game instead of returning to the
tab, so Enter could not be used to open a section from the tab root.

- `port/resources/prompts_atlas.py`: `atlas()` now emits the d-pad's up, down and right arms turned from
  `DPAD_LEFT`, and keyboard Up/Down turned from the keyboard `LEFT` cell (PIL `ROTATE_270` / `ROTATE_180` /
  `ROTATE_90`). The atlas row is 1008 px wide (was 928); `prompts_colour.png` was rebuilt from the committed cells
  with the same layout.
- `port/src/prompts.hpp` / `prompts.cpp`: `Glyph` gains `kPadDpadUp`, `kPadDpadDown`, `kPadDpadRight`, `kKeyUp` and
  `kKeyDown`; `CellOf()` maps the whole d-pad range (`kDpadLeftCell + glyph - kPadDpadLeft`) and the shifted
  Enter/Backspace/letter/Discord cells (`kEnterCell = 26`, `kBackspaceCell = 33`, `kLetterCells = 34`,
  `kDiscordCell = 60`).
- `port/src/menu.cpp`: `DrawPauseHints()` uses the new glyphs for every direction row (keyboard, pad and options
  hints), and marks the content-page Escape hint `ESC`/`B` `BACK` instead of `RESUME`. The hint tables are now
  `static const`, and each device state picks its own count (the root touch set has 3 rows, the keyboard/pad sets 4 —
  the old selection used the keyboard count in every mode). `Back()` drops the `PauseTabContent() -> kClosed` branch:
  a pause page returns to `kMainPage` (`kWentBack`) and `kClosed` is given only on the root (or in the frontend); the
  direct-map key `M` still closes through `sMapDirect` in `pause_menu.cpp` `LeaveMap()`.
- `port/src/pause_menu_gta2.cpp`: tab geometry is shared by drawing and hit testing through `TabCellAt()`, with
  `kPauseTabColumns`/`kPauseTabRows`/`kPauseTabHitHeight` and a `static_assert` tying the 6 names to the 3×2 grid;
  behaviour and tab positions are unchanged.

Verified with `tools/build3d.sh --target reg2` and a hidden game at 2560×1440 (API 4599), driven with key taps through
`tools/audit/gameapi.py`: opening the pause lands on the direct `MAP` page with `[left][right] TABS` / `[esc] BACK`;
Escape shows the `MAP (M)` tab root with `[up][down] ITEM` / `[left][right] TABS` / `[enter] OPEN` / `[esc] RESUME`;
Enter returns to the map; Right opens `STATISTICS`, Escape shows its tab root and Enter reopens it; Escape there
resumes the game; in `OPTIONS`, Enter opens the `GAME` settings page, Escape returns to the `OPTIONS` root, Down +
Enter opens `GRAPHICS`; in `GAME`, Down to `QUIT GAME` + Enter opens the quit page, Escape returns to the `GAME` root
with the selection kept, Up + Enter resumes. The pad path uses the same `CellOf()` mapping and was not tried on a
physical controller.

## Turn 313 — the screens taper in plan now: the analysis measures where a pane starts and ends, the Romero's rear window is the sprite's V

The user looked at the Romero again: the rear of the sprite is tapered — the rear window is a V (two panes wide at the roof,
converging to the tail), while the model still hung a wide flat rectangle on a flat rear. Last turn measured the pillar
(`rear_window_split`) but the pane itself was still one width for the whole band.

Root cause, in the measurement: `spritescan.SpriteParts._glass_band` returned a single `half` — the **widest** glass pixel
in the band — plus `corner_front`/`corner_rear`, i.e. a rounded rectangle. It had no way to say "the pane is 0.44 of the
body's half width at the roof and 0.23 at the tail", and the widest reading was itself wrong: it took the outermost
glass pixel of every row, which includes the chrome streak down a C pillar and the glints on a screen. On the Romero's
rear band that measured 0.732 where the pane measures 0.44, and on the Aniston/Hachura/Meteor saloons 0.75-1.05.

- `tools/cars/spritescan.py`: `_glass_band` rewritten.
  - **The pane is the big blob**: connected components of the glass mask in the band (`components`), components with
    an area ≥ max(4 px, 25 % of the biggest) kept. The C-pillar trim streak, a glint, a stray dark pixel are their own
    small blobs and are dropped; the two panes of a split screen are both kept (area 130 px each on the Romero).
  - Each row's glass extent is taken from the kept blob, against the **silhouette** (`body_mask`, the same plan the
    stations are measured from) — the tyre-less body is 18 % narrower over the wheels, which inflated the pane 18 %.
  - **`half_front` / `half_rear`**: a Theil-Sen line (median of pairwise slopes, `_theil_sen`) through the rows that
    carry glass, read at the band's first and last row, clamped to 0.30..1.00 of the widest. Fitted only when the
    band is ≥ 5 rows and ≥ 60 % of its rows carry glass (a mis-detected band would otherwise become a triangle).
  - `corner_front` / `corner_rear` are now measured against that taper (`w >= 0.9 * taper(t)`), so a pane that tapers
    its whole length is not rounded twice.
  - `half` keeps its old meaning (the widest, now the blob's own widest).
- `tools/cars/cars.py`: the spec's `glass.windscreen_band` / `glass.rear_band` carry `half_front` and `half_rear`
  (0.0 for a band the art did not give — the same synthetic-band rule as `half`).
- `tools/models/blender/build_car.py`: `glass_band_params` returns the taper alongside the width and corners;
  `band_half_at(half, half_front, half_rear, t)` interpolates it. Every screen path uses it: threebox (both the
  panel grid `add_screen_glass_panel` and the canopy path's `screen_glass`), onebox, cabbox, tractor, beetle. In the
  threebox the taper is read in the **sprite band's own z span** (`ws_band_z` / `rw_band_z`), because the pane the
  builder lays covers only 80-82 % of the band and the taper is measured over the whole band.

Measured (the 30 cars whose screens the art gives): the Romero's rear window 0.73 → **0.44 at the roof, 0.23 at the
tail**; the Benson 0.67 → 0.53..0.37; the Trance-Am 0.77 → 0.60..0.46; the A-Type 0.78 → 0.44; the Hachura 0.86 →
0.44; the Meteor 1.05 → 0.53..0.40; the Miara 0.86 → 0.44; the Z-Type 1.03 → 0.62..0.33.

Verification: all 83 specs regenerated (only the `glass` band fields changed), 30 GLBs rebuilt, `carcheck.py` 83 cars
0 flagged, `audit_car_models.py` the same 8 pre-existing trailer overhangs. A rasterised measure of the model's glass
against the sprite's own pane, per band row over the changed cars: **mean width error 0.186 → 0.137 of the sprite
width** (rear windows the most: Romero 0.296 → 0.072, A-Type 0.257 → 0.123, Hachura 0.280 → 0.049, Benson 0.185 →
0.067). `modelsheet.py` painted views and the hidden game (API 4603, `REG2_3D_TESTCAR=0`, `TESTANGLE=4.34`): the
Romero now shows the two panes converging to the tail between wide C-pillars, as the sprite draws them.

## Turn 314 — the V-shaped rear window runs to its apex: the analysis walks the pane tips, the cabin ends in a cone

The user looked at the Romero once more: the sprite's rear is tapered like a cone — the rear window is a V that
narrows and meets at the centre just before the tail, the boot behind it is short — while the model's rear was still
cut flat, the cabin ending at the last row the glass *band* covered with a wide flat boot behind it.

Why: the band rows come from the centre profile (`_measured_windows`, chromaticity along the middle third of the
body), and the Romero's panes are split by a body-coloured post — as the two panes narrow, the post and the trim take
over the middle third and the band stops at row 108. The panes themselves still run on: the shared pixel classifier
(`paint_layers` → `glass_like`) finds them as thin tips down to row 114. Turn 313 tapered the pane inside the band
(0.441 → 0.229) but the builder still ended the screen at row 108 with a right-angled drop to the belt and a 19-row
boot behind it, so the rear read as a flat box, not the sprite's V.

- `tools/cars/spritescan.py`:
  - `_find_glass_rows` keeps `self.glass_like` (the classifier's glass mask before the band rows clip it).
  - `_glass_band` gains **`apex`**: for a band that narrows (`half_rear < 0.85 * half_front`) it walks `glass_like`
    rows past the band while each still carries glass on both sides of the centre; the last such row + 1 is the row
    the panes close at (0 when the screen does not close inside the sprite).
- `tools/cars/cars.py`: the spec's `glass.windscreen_band` / `rear_band` carry `apex` (the fallback dicts too).
- `tools/models/blender/build_car.py` (`build_threebox`):
  - `rear_wedge` when `rear_band.apex > rear_window` band end + 1 row; `rw_taper_frac(z)` — the band's own taper
    (`half_front`..`half_rear`) inside the band, and past it the line the pane tips follow down to the apex.
  - the greenhouse's rear stations run `roof_back` → the apex z (not the band end), their plan scaled by
    `rw_taper_frac(z) / half_front` (floor 0.16) so the cabin narrows with the sprite's own taper, and their top
    falls to the belt at the apex — a cone instead of a box cut off at the last glass row.
  - the rear glass panel is laid to the apex too: `screen_panel(..., taper_fn=rw_taper_frac)` (`screen_panel` gained
    an optional `taper_fn`; the band's own corner rounding is dropped for the wedge, the taper already closes it).

Measured: the apex is set for 7 cars — 0 Romero (row 115.0, band ends 108), 35 Benson (105.0), 48 Meteor (102.0),
70 Z-Type (107.0), 62 Trance-Am (108.0), 5 Beamer (107.0), 13 Minx (86.0). The Romero's rear glass was
z 0.255..0.345, half width 0.096 → 0.038 (a sliver); it is now z 0.255..0.399, half width 0.091 → 0.007 — the V
running to its apex at the tail, the boot behind it 8 rows as the sprite draws it.

Verification: all 83 specs regenerated (only the `apex` field added); the 7 GLBs rebuilt and the other 76 byte-identical
when rebuilt; `carcheck.py` 83 cars 0 flagged; `audit_car_models.py` the same 8 pre-existing trailer overhangs;
`modelsheet.py` top views of the 7 (the wedge is the dark V converging to the tail) and the hidden game (API 4604,
`REG2_3D_TESTCAR=0`, `REG2_3D_TESTANGLE=3.14`): the Romero's rear window is the dark chevron converging to the
bumper with the rear wings on either side.

## Turn 315 — the Vulkan shot's build: one image per captured texture, one buffer per model mesh, 50 → 60 fps

After the readback was fixed (turn 309) the shot's *build* (everything before the command buffer is recorded) was the
largest term: ~10 ms a shot, twice a frame. `REG2_3D_VULKANFRAMEDBG=1` splits it into steps (`build targets / world
pipelines / model+sprite ppl / buffers / model textures / sets+textures`); the pipelines were 1 ms of it, the rest was
the captured assets being rebuilt and re-uploaded every shot.

**One Vulkan image per captured texture** (`vk3d.cpp` `EnsureModelTexture` / `sModelTextures`, `DestroyModelTextureCache`).
`PortVkModels::RegisterTexture` only runs when the GL path uploads a texture, so the registry is stable in steady
state; `TextureEntry`/`TextureView` now carry a `mVersion` (bumped on every write) and the cache re-creates an image
only when that version, the size or the filter changes. The shot borrows the handles (`WorldObjects::mModelTextures` +
`mModelTexturesBorrowed`) and records an upload only for the entries it created (`mStaging` non-null), freeing those
staging buffers after the submit. `REG2_3D_VKNOTEXCACHE=1` forces the old per-shot creation for an A/B.
Model textures step: **~2–10 ms → 0.01 ms** a shot.

**One vertex/index buffer per (model, mesh)** (`ShotMeshFor` / `sShotMeshes`, `DestroyShotMeshes`). The captured model
draws and the depth-pass casters name the same retained meshes, which never change after startup; the shot no longer
concatenates every visible mesh into one 16-float-per-vertex buffer and uploads it (once for the colour pass, once for
the casters). Each draw binds its own mesh's buffers when it changes (`vkCmdBindVertexBuffers` +
`vkCmdBindIndexBuffer`), the mesh's indices used verbatim. Buffers step: **2.5–7 ms → 1.3–1.8 ms** a shot.

**A real bug found on the way: the model casters never reached the Vulkan shadow maps.** The caster build filled
`casterModelGroupOfDraw[i]` and the recording read `casterModelRanges[i].mGroup`, which stayed -1, so every caster
model draw was skipped (0 of 1173 drawn; `REG2_3D_VKCASTDBG=1` prints the per-pass counts). Now 781 far + 392 near of
1173, the same models the GL depth passes put in those maps.

Measured (hidden game, 2560×1440, `tp 84.5 243.4 yaw 4.33 dist 4.0`, `REG2_3D_HOUR=13.5`):
- per shot: `build` 10.4–13.9 → **1.8–2.0 ms**, `gpu` 9.4–10.7 → 2.6–3.8 ms; colour shot 21.3–24.6 → **7.4–7.9 ms**
  (readback 1.9–2.3), reflection shot ~20 → **4.5–5.3 ms**;
- frame period 54–57 → **16.5–16.8 ms** (17–18 → **~60 fps**); for scale the GL 3D path runs the same view at 144 fps
  (6.9 ms), the 2D view at 95 fps;
- picture: `vkmodels`/`glmodels` **0.270/255 mean**, 381 px > 40 — all of them the cloud band (y 22–557; the two
  compilers' `sin` noise hash), the same as before the caches; composed `shot` of the Vulkan-only frame vs
  `REG2_3D_VULKANBOTH=1` 0.001/255.

What is left in Vulkan, in order: the shadow maps rendered once per frame instead of once per shot (the reflection
shot re-renders the sun maps and the lamp atlas), the per-shot pipelines/descriptor sets/shadow framebuffers kept
across frames (1 ms), the shared-image hand-off (now worth ~2 ms of readback plus the 14.7 MB upload), then Vulkan by
default on the desktop with the GL 3D passes retired.

## Turn 316 — pause focus model, centred subpages, LOAD straight to its warning and the MAP page inside the pause menu

The pause tabs had one input level: left/right switched tabs on the root, up/down moved whichever rows the tab root
showed (so up/down never picked a tab), Enter on `OPTIONS`/`GAME` acted on items that doubled as the tab root, and
Escape from a direct page returned to the tab bar while Escape inside the same page's key handling resumed the game.
Only the tab root was centred (the options, controls, saves and quit pages stayed left-aligned around x 140); `LOAD`
showed a "LOAD GAME" row before the overwrite warning; and the map page lived in `pause_menu.cpp` as an independent
right-column layout with its own text hints, which collided with the pause footer legend.

- **Two focus levels** (`menu.cpp`): `sPauseTabBar` (exposed as `PortMenu::PauseTabBar()`, replacing `PauseTabRoot`)
  starts true on `Open()` in game. `HandleInput()` on the tab bar moves over the 3×2 grid with all four arrows
  (left/right wrap within a row, up/down toggle the row keeping the column) and `Enter` checks the page has content
  (`Items`, an `kUnavailable`-only page is refused) then hands the input to it (`sPauseTabBar = false`). `Back()` in a
  pause climbs one level: a subpage → its tab's page (`TabRootPage(tab)`: `kLoadPage` for `LOAD` with saves,
  `kMapPage`/`kStatsPage`/`kTranscriptPage` for their tabs, else `kMainPage`), the tab's page → the tab bar, the tab bar
  → `kClosed`. `ShowMap()` (the `M` key) opens on the map page with the map's controls active. Clicking a row in
  `HandleMouse()` takes the page's focus before selecting, and clicking a tab keeps the current focus level.
- **All pause pages centred**: `GetLayout()` grows `mBlockRight`, `mOffsetY` and `mCentredRows`. On a pause options,
  controls or saves (with saves) page the columns form a block centred on 640 (`rel[0] = nameWidth + gap`, gaps 24/16
  shrinking to 8 if wider than 600, `startX = max(20, (640 - blockWidth) / 2)`); plain lists centre each row in
  `Draw()`; every pause page except the map/statistics/transcript content is centred vertically between y 66 and 408 in
  `GetLayout()` (the old `CenterPauseRootLayout()` is gone, heading rows, the saves city tabs' drawing and hit test
  (`DrawTabs`, `TabAt`), the load warning's question, help lines and requirement lines follow the same offset/centre).
- **LOAD direct to the warning**: `TabRootPage(kLoadTab)` shows `kLoadPage` whenever saves exist; the `LOAD GAME` root
  item is removed from `Items(kMainPage)`'s pause `LOAD` tab (only the disabled `NO SAVED GAMES` remains when there
  is none). `kLoadPage`'s question and CONTINUE/CANCEL rows are centred with the page (the warning counts as its
  first line in the vertical centre).
- **MAP page in the pause menu** (`pause_menu_gta2.cpp`/`.hpp`): the pause map page is drawn and controlled by
  `PortPauseMenuGta2::DrawMapBase` / `DrawMapText` / `MapOutsideClick` / `HandleMapKey`; `pause_menu.cpp`'s map branch
  only switches the styles and calls them (the old `DrawPauseMapContent` is removed; `DrawMapPage`/`DrawMapAlone`
  remain for the HUD-screen map of the 3DS build). Layout in the 640×480 canvas: map `x 20..620`, `y 34..360`; the
  map's zoom-in/zoom-out/centre buttons at `x 20..110`, `y 366..392`; a separate `LEGEND` button at `x 120..210`,
  `y 366..392`. The legend is closed on `Open()` (`ResetMapPage()`), toggled by the button (click outside the map goes
  through `TakeCityOutsideClick` → `MapOutsideClick`), by `L`, or by the pad's `Y` (`pad.cpp` maps Y to `DIK_L` while
  the pause menu is shown) and draws the icons and names in the menu font in a black panel on the right; the map narrows
  to `x 20..426` while it is open. The map page's hints are the pause menu's bottom-right legend (keyboard
  `WASD MOVE`, `[Q][E] ZOOM`, `[Enter] WAYPOINT`, `SPACE CENTRE`, `[L] LEGEND`, `[Esc] TABS`; pad sticks, A, X, Y, B;
  touch drag/pinch/tap/back); the old in-map text column is not drawn on the pause map. `HandleMapKey()` owns the map's
  keys (Escape/Back/M → leave, Enter waypoint, Space/C/Delete centre, Q/E/Prior/Next +/- zoom, L legend) while the map
  page has the input; arrows and WASD are left to the held-key panning, gated by `PortMinimap::SetCityMapKeys()` so the
  tab bar's arrow navigation no longer pans the map (`minimap.hpp`/`city_map.cpp`, marked; the HUD-screen map keeps
  the keys on).

Verified: `tools/build3d.sh --target reg2` passes. Hidden game at 2560×1440 (API 4599): `M` opens the pause straight
on the map page with the map hints (its controls active); Escape then resumes; a pause opened with Escape starts on the
`MAP` tab bar with `TABS/TABS/OPEN/RESUME` hints (both arrow rows drawn as key pictures); Down/Up switch the tab rows
and Left/Right the columns; Enter enters the map page (`WASD MOVE`/`[Q][E] ZOOM`/`[Enter] WAYPOINT`/`SPACE CENTRE`/
`[L] LEGEND`/`[Esc] TABS`), arrows no longer switch tabs there, `L` opens and closes the legend panel, Escape returns to
the tab bar and Escape again resumes; on `LOAD` (no saves) Enter stays on the tab bar and the disabled `NO SAVED GAMES`
is centred; in `OPTIONS` Enter focuses the list, Enter opens `GAME` (block centred, titles with rules to the block's
right edge, BACK and help in the block), Escape returns to the list then the tab bar; `CONTROLS` block centred; `GAME`
tab Down → `QUIT GAME` → Enter opens the centred quit page with ITEM/SELECT/BACK hints, Escape back to the list.
Measured horizontal centres of the GAME settings, quit, STATS and options pages: 1277–1279.5 px on the 2560 screen.
Not verified live: held-key map panning (the API's `key` command only queues press/release events, not the held state
`port_DikHeld` reads), the `LOAD` warning and saves pages (the test profile lists no saves), a physical pad, the touch
legend button and mouse clicks on the tabs/legend button; those paths share the code checked here (the warning is a
centred item page like the quit page, the legend button uses the same `MapOutsideClick` hit test as a tab click).

## Turn 317 — the Vulkan shadow maps are drawn once per frame, not once per shot

With the shot cache in (turn 315) the frame is two Vulkan shots: the reflection shot (1280×720) and the colour shot
(2560×1440). Both rendered the sun's far and near maps and the lamp atlas, because `WorldShot` renders the shadow
passes whenever they are requested — the same 8192² × 2 depth maps twice a frame. The reflection shot and the colour
shot of one captured frame name the same casters (captured once per frame), the same sun box and the same lamps, so
the second shot now samples what the first rendered.

- `vk_models.cpp`: `FrameSerial()` (bumped by `BeginFrame`) tells the Vulkan side that two shots belong to one frame.
- `vk3d.cpp`: `ShotShadowCache` carries `mRendered` / `mKey` / `mFrame`. The key is an FNV hash of the map sizes, the
  caster counts, the world generation and the light rows every pass draws with (rows 9..13 the sun projection,
  15..19 the lamps) taken from the shadow slices; the shadow render passes are recorded only when the key or the frame
  serial differs. The shadow frame UBO is still created (its descriptors must stay valid), only the passes are skipped.
  `REG2_3D_VKSHADOWEACH=1` restores the per-shot rendering for an A/B.

Verified (hidden game, 2560×1440, `tp 84.5 243.4 yaw 4.33 dist 4.0`, `REG2_3D_HOUR=13.5`):
- colour shot GPU time 5.5 → **2.3 ms** (a clean run: 5.8 ms total, build 1.7, gpu 2.3, readback 1.8; the reflection
  shot still does the shadow passes at 3.4 ms gpu); frame period 16.0 ms / 61 fps on an idle machine;
- picture: shared vs per-shot shadows (`REG2_3D_VKSHADOWEACH=1`) **0.001/255 mean, max 1 level**;
  `vkmodels`/`glmodels` 0.228/255, 260–263 px > 40, all in the cloud band.

Remaining in Vulkan, in order: the per-shot build still at ~1.7–2 ms (pipelines 0.9, buffers ~1.0, targets 0.1 — i.e.
persistent pipelines/descriptor sets/buffers keyed by the shot's configuration); the shared-image hand-off (the
readback is 2 ms plus the 14.7 MB `glTexSubImage2D` in the composite — now the largest single term together with the
GL capture loop, `far shadow` 1.75–1.9 ms a frame in `REG2_3D_PROF=1`); then Vulkan by default on the desktop with the
GL 3D passes retired.

## Turn 318 — the nose and tail read the sprite's own end rows, and the truck cab's screen stands on the glass rows at the art's width

The user's list of what still looked wrong on the models: the nose and the tail (a blurred texture), the lacquer colour
against the sprite, the wheels, and the truck's windscreen (too tall and too narrow). This turn does the two the
evidence pinned down; the wheels and the lacquer colour are left on the open items.

**Nose and tail panels (`Source/3D/models3d_draw.cpp`, `BuildCarSheet`).** `EndTexel` stretched the *shaded end band*
of the sprite (`mEndRear` / `mEndFront` rows — 2 rows on the Romero) over `span = clamp(band * texelZ / height * 3,
0.20, 1.0)` = 57 % of the face's height, and painted what was left above it with the mean colour of the band's
deepest row — the *bumper's* dark outline. The tail therefore came out a dark grey wall of vertical stripes
(median 68,62,61 on the Romero's sheet).

- The panel now takes the sprite's own end rows at their own scale: `panelRows = clamp(0.10 * art height, 4, 24)`
  rows inwards from each column's silhouette end (`colEndTop` / `colEndBottom`, read from `mSource`), mapped over
  `spanEnd = clamp(panelRows * texelZ / height, 0.06, 0.90)` of the face's height — one sprite row to its own depth,
  no stretch — and the flat paint above (`paint`, the car's own colour) instead of the bumper's mean. The rows are
  sampled from `sharp` (the Lanczos upscale taken before `BlurPaintTexture`), so the art's steps stay crisp.
  `EndTexel` and `spanRear` / `spanFront` are gone.
- Romero's tail panel median: 68,62,61 → 101,71,58 (the car's paint), with the art's second-to-last rows in the
  bottom quarter of the face.

**Truck cab windscreen (`tools/models/blender/build_car.py`, `build_tractor`).**
- Width: the band's half is a fraction of the *sprite's* half width, but it was read against the cab's own half
  (`cab_factor` 0.42..0.45 of the full width = 84..90 % of the body half) with an extra 0.90 — the truck's measured
  0.60 came out 0.44 of the body width. Now `min(band_half * 0.5 * width, cab_half * 0.94)`: 0.59 of the width on
  the Truck Cab (the sprite draws 0.60).
- Placement: the band [25,36] opens on the cowl — rows 25..30 are paint, the glass is rows 31..35. `_glass_band` now
  reports `glass_rows` (the band's first and last rows that carry glass) and the tractor's bonnet end and rake stand
  on those rows instead of the band's start.
- Height: the top of the screen sits at `ws_top` (`win_top * 1.04`, 0.86 of the cab height) with the roof's own
  rounded front behind it over the next 16 % of the cab, instead of the screen rising all the way to the roof.
  Car 63: 42 % of the cab's height → 24 %; 0.44 of the width → 0.59.
- `tools/cars/spritescan.py` / `cars.py`: `glass_rows` in both band records (fallback `[0, 0]`).

Verification: 83 specs regenerated (the two new fields), all 83 models rebuilt (only car_063 / car_064 changed),
`carcheck.py` 83 cars 0 flagged; `modelsheet.py` views of 63/64 (a wide screen in the upper cab, roof above it) and
the Romero in the hidden game (API 4606, `REG2_3D_TESTCAR=0`): the tail is the car's paint with one crisp strip of
the sprite's end rows at the bottom, the nose likewise — no stripes; the sheet dump (`REG2_3D_CARSHEETDBG=1`) shows
the end regions as paint plus the art strip.

## Turn 319 — pause tabs packed to their labels, mouse on the tab bar, rows and map, Android APKs rebuilt

The user's polish list: the tabs closer together, mouse handling, Android. The six pause tabs sat in three 140-wide
cells (x 10..430, centred at 80/220/360, rows 25 apart) whatever their labels' widths, so a five-letter label sat in a
cell twice its size; the tab bar had no hover, a click on the already-selected tab did nothing and a click on the
shown tab re-ran `SelectPauseTab` (resetting the page's selected row); and a click on a label hit the row below it —
`LineAt()`'s box `mY - 3 .. mY + lineStep - 3` ends above the letters' bottom on the 12/14-step pause pages (the font
has ~6 canvas units of leading above the glyphs), so a click at the middle of `SHADERS` toggled `AMBIENT OCCLUSION`
and one at `CYCLE LENGTH` dragged `START TIME`. Android had not been rebuilt since the pause menu became its own
module. There was also no way to drive the menus with the test API (`key` only presses game keys).

- **Tab grid packed to the labels** (`pause_menu_gta2.cpp`): `MeasureTabs()` measures all six labels with
  `PortMenu::ScreenText` in the menu's fonts (the selected font is wider), each column the widest of its two rows + 2×4
  pad, columns 12 apart, the block centred in the strip left of the hints (x 10..430, unchanged); rows 22 apart from
  y 424 (was 25 from 422). `DrawPauseTabs()` and `PauseTabAt()` share the grid; it is kept from the frame that drew
  the tabs because `Frontend::GetMaxTextWidth` reads `gGtx_0x106C` (the frontend's style, not the map page's), and
  each hit box reaches half the gap to its neighbour, so no dead strip sits between two labels. On the 2560×1440 run
  the block is 257 canvas units wide (x 91..348, label centres 128/225/316 measured from the pixels) against the old
  80/220/360 cells: `STATS`→`OPTIONS` 89 → 21 canvas units, `LOAD`→`BRIEF` 87 → 44.
- **Mouse on the pause menu** (`menu.cpp`, `menu.hpp`, `pause_menu.cpp`):
  - `ClickTab()` / `PortMenu::ClickPauseTab()`: a click on a tab opens that tab's page with the input in it, as Enter
    on the bar does; a tab with nothing to show (`LOAD` with no saves) leaves the input on the bar. A click on the tab
    already shown no longer calls `SelectPauseTab`, so the page keeps its selected row.
  - The bar's highlight follows the pointer while the bar has the input (`HandleMouse`'s `moved` branch).
    `PortMenu::HoverPauseTab()` does the same for the MAP page, which takes the mouse itself and so never reaches
    `HandleMouse` (`port_MousePos` + `port_MouseMovedFrame() == port_FrameCount()`).
  - `LineAt()` on a pause page takes the row whose letters the pointer is nearest to (`mY + kPauseTextMiddle` = 10,
    tolerance `lineStep + 2`); frontend pages keep the upstream box.
  - The map's LEGEND button and tab clicks are routed in `pause_menu.cpp` (`PortPauseMenuGta2::LegendButtonAt`
    replaces `MapOutsideClick`/`SelectPauseTabAt`) so both go through `Apply()` and play their sound; a click on a
    zoom button still lands on the map's own three-button hit test (it is outside the map rect, so it is also recorded
    as an outside click the LEGEND/tab test then ignores).
- **Test API** (`Source/3D/frame3d.cpp`, `docs-3d/TEST-API.md`): `mouse <x> <y> <move|down|up|click|right|wheel> [n]`
  — a synthetic SDL mouse event at a point of the game's frame (converted to window coordinates through the window's
  and the frame's sizes) handed to `port_OnInputEvent`, the path the window's pump uses, so it sets the mouse mode and
  the "moved this frame" stamp like a real mouse.
- **Android**: `tools/build-release.sh android` builds both ABIs (arm64-v8a, armeabi-v7a; NDK 29.0.14206865) into
  `release/release-android/reG2-android-{debug,release-unsigned}.apk` with the new sources. Touch taps in the pause
  menu are synthetic mouse events already (`touch_controls.cpp`'s `kMouseFinger` in the menu layout, the MAP's
  `MapUp` tap), so they use the same `HandleMouse`/`ClickPauseTab` paths verified here; the touch hint sets
  (`barTouch`, `mapTouch`, `optionsTouch`, …) were already in `DrawPauseHints` and the hit boxes are the finger-sized
  ones (a tab cell ≥ 47×22 canvas units).

Verified (hidden game, API 4599, 2560×1440; a windowed 1706×960 run for the scaling):
- tabs: drawn label bands measured from the screenshot — rows y 1318..1344 and 1384..1410 px (step 22 canvas), column
  centres 127/225/316 canvas (the packed block 257 wide); the same proportions in a windowed 1706×960 run.
- hover: from the pause root, pointing at `OPTIONS` moves the highlight and shows its list; on the MAP page (bar
  focused) pointing at `LOAD` switches to it (`NO SAVED GAMES`); while the map has the input, pointing at `OPTIONS`
  does not switch. Click `MAP` enters the page (hints change to the map's set); click `OPTIONS` switches and focuses
  the page (`ITEM/SELECT/TABS`); click `GRAPHICS` opens the settings page; click on `SHADERS`' value (and on its label)
  selects and toggles `SHADERS` ON→OFF→ON; click on `CYCLE LENGTH`'s track selects it and sets 33 MIN, press+move
  drags 34 → 53 MIN with the knob following; wheel `-1` on `BLOOD` toggles it back OFF; right click twice goes from
  `GAME` back to the `OPTIONS` list and then to the tab bar (hints `TABS/TABS/OPEN/RESUME`).
- map: wheel at the map centre zooms; the `LEGEND` button toggles the legend panel (icons and names in the menu
  font, map narrowed to x 20..426); the zoom+ button zooms; a click on the map sets the waypoint at the clicked pixel;
  press+move drags the map; right click returns to the tab bar.
- keyboard unchanged: Right from `MAP` wraps to `LOAD`, Enter on `LOAD` (no saves) stays on the bar, Down → `STATS`,
  Right → `OPTIONS`, Enter focuses the page, Escape returns to the bar, Escape again resumes the game.

Not verified live: a physical Android phone (the APKs compile; the touch path is the synthetic-mouse one driven here),
a physical gamepad, the touch `LOAD`/saves pages (the test profile has no saves).

## Turn 320 — the model viewer finds its models and the game's own sprites

The user asked for the viewer (`tools/models/modelviewer.py`) to load the models from the right folder and to read the
original sprites from the game data.

- **Models folder**: the viewer had `assets/models` hard-coded and a group list of four names — a model folder it did
  not know (`weapons`, or anything new the builders add) was never listed. `default_models_root()` now takes the first
  of `assets/models`, `release/release-linux/assets/models`, `release/release-windows/assets/models` that exists (the
  same folder `PortModels3D` loads), `group_folders()` lists every subfolder that holds `.glb` files with the known
  labels first, and `--models` still overrides. Startup prints the folder it used: `103 models in 5 groups` here
  (83 cars, 3 peds, 5 vegetation, 8 objects, 4 weapons — weapons were missing before).
- **Sprites from the game data**: `find_atlas()` finds the atlas packed from the game's own dump
  (`car_body.json` + `car_body*.png`, `tools/atlas/build_atlases.py`) in `assets/atlases`,
  `<repo>/../GTA2 DATA/addons/atlases`, `<repo>/GTA2 DATA/addons/atlases`, the release trees or `/tmp/atlases`;
  `--atlases <folder>` overrides. `load_sprites()` reads it with `tools/atlas/atlas.py` (sprite index -> RGBA art);
  the catalog gives every car whose spec `sprite` index is in the atlas a `spriteImage` URL
  (`/sprite/cars/car_000.png`) and the server writes that crop on demand: `art_box()` tight crop, 4× nearest upscale,
  PNG (cache per model). 416 sprites here, 83/83 cars with their art.
- **Page**: the info panel carries a sprite card (`#spritebox` / `#spriteimg`, `image-rendering: pixelated`) next to
  the stats — the original art the model replaces; hidden when the model has no sprite (peds, props) or no atlas was
  found. Startup prints `Sprites: <folder> (N sprites from the game data)` or says no atlas was found.

Verification: the server started and served `/api/models` (103 models, 5 groups, 83 with `spriteImage`) and
`/sprite/cars/car_000.png` (272×512, HTTP 200; a missing id gives 404); the page script was syntax-checked with
`node --check` and run in a Node harness with DOM/WebGL stubs — the boot reaches `title = Romero`,
`spriteimg.src = /sprite/cars/car_000.png`, `#spritebox` displayed, no error box.

## Turn 321 — shared image instead of the readback: built end to end, GL does not see the pixels yet (opt-in)

The readback (turn 309, 2–2.7 ms) plus the composite's 14.7 MB `glTexSubImage2D` was the largest single term left in a
3D frame. This turn built the whole hand-off and found where it stops on this machine.

**Vulkan side (in):** `VK_KHR_external_memory_fd` (+ `VK_EXT_external_memory_dma_buf` when the device has it — the
handle type GL/EGL imports) is enabled at device creation with `vkGetMemoryFdKHR` loaded on its own (a device without
it keeps the readback). `EnsureSharedFrame` creates one **linear** RGBA8 image (`TRANSFER_DST` only — linear tiling is
the only layout GL can sample from an imported memory object), allocates its memory dedicated + exportable and exports
the fd; `WorldShot` copies the finished picture into it with `vkCmdCopyImage` and a full barrier instead of
`vkCmdCopyImageToBuffer`. Measured with `REG2_3D_VKSHARED=1` (hidden game, 2560×1440): colour shot 3.7–3.9 ms with
**readback 0.00** against 5.9–6.3 ms with it, frame period 11.0 → 13.8 ms (**84 vs 76 fps**).

**GL side (in):** `SharedFrameTexture` in `pass3d.cpp` checks `GL_EXT_memory_object` / `GL_EXT_memory_object_fd`, imports
a duplicate of the fd with `glImportMemoryFdEXT` and puts a `glTextureStorageMem2DEXT` texture on the memory; the
composite then draws that texture instead of uploading `sVkFramePixels`. `sVkFrameShared` now comes from
`PortVk3D::SharedFrameWritten()` so a shot that fell back to the readback never draws an unwritten image, and
`REG2_3D_VKSHARED` is **off by default**.

**Where it stops:** the import reports no error and the texture exists, but it samples empty — `glGetTexImage` on it
sums to 0 while a Vulkan-side copy back from the same image shows the picture is there (334 555 over the probe
stride); the draw then raises GL errors (0x502 / 0x500). The GL context here is **OpenGL ES 3.2 on EGL/Wayland**
(Mesa 26.3.2, radeonsi, same gfx1201 as Vulkan), and `GL_EXT_memory_object_fd` on EGL goes through a dma-buf import
that wants the DRM format **and modifier**; a Vulkan image exported without `VK_EXT_image_drm_format_modifier` carries
no modifier the EGL import can match, which is the likely reason the import yields an empty texture. Both the
dma-buf and the opaque-fd handle types behave the same. The next step is the EGLImage route
(`eglCreateImageKHR(EGL_LINUX_DMA_BUF_EXT)` with the queried modifier + `glEGLImageTargetTexture2DOES`), which the
Vulkan side already has everything for; the readback stays the shipped path until then.

Default path unchanged and verified: hidden game, 2560×1440 — composed `shot` mean 67.0 (a real picture, not the black
one the broken import produced), `vkmodels`/`glmodels` 0.228/255, 266 px > 40 (cloud band), frame ~16 ms / 65 fps on a
busy machine.

## Turn 322 — session close: where the Vulkan work stands, and the next job (shaders: global ambient illumination)

This session moved the 3D view from "both renderers draw every frame" to "Vulkan draws it alone, at ~60–85 fps":

| turn | change | frame (2560×1440, idle) |
|---|---|---|
| t306 | `PortPass3D::VulkanOnly()` — one renderer at a time: the GL 3D passes only feed the capture, nothing is rasterised on GL (`REG2_3D_VULKANBOTH=1` for the A/B); `AdvancePostCamera()` keeps the motion blur's previous camera moving | 81–85 ms / 12 fps |
| t309 | readback in cached host memory (`HOST_VISIBLE\|HOST_CACHED\|HOST_COHERENT`), composite uploads it straight (`uFlipY +1`, no 14.7 MB flip copy) | 54–57 ms / 17–18 fps |
| t315 | one Vulkan image per captured texture (registry `mVersion`), one vertex/index buffer per (model, mesh); model casters finally reach the Vulkan shadow maps (group was never assigned) | 16.5 ms / ~60 fps |
| t317 | the shadow maps are drawn once per frame (the colour shot reuses the reflection shot's) | 16.0 ms / 61 fps |
| t321 | shared-image hand-off built end to end (Vulkan side works: 84 vs 76 fps with `REG2_3D_VKSHARED=1`); GL import samples empty on this Mesa EGL/GLES context — opt-in, readback stays shipped | ~16 ms / 65 fps (busy machine) |

The 2D view is untouched upstream GL, the 3D view is Vulkan when `REG2_3D_VULKANFRAME=1` with `REG2_3D_VULKAN=1`, and the
picture matches the both-renderers mode to 0.004/255 (`vkmodels`/`glmodels` 0.23–0.27/255, all of it the cloud band).

Vulkan queue, in order (details in [VULKAN-3D.md](./VULKAN-3D.md)):
1. the EGLImage route for the shared frame (`eglCreateImageKHR(EGL_LINUX_DMA_BUF_EXT)` with the queried DRM modifier +
   `glEGLImageTargetTexture2DOES`) — worth ~2.7 ms and 76 → 84 fps;
2. the per-shot build (~2 ms): shot objects (render passes, layouts, pipelines, samplers, descriptor sets, buffers) kept
   across frames keyed by the shot's configuration, only their contents re-uploaded;
3. the GL capture loop (`REG2_3D_PROF=1` `far shadow` 1.6–1.9 ms a frame) — the last piece of GL the 3D view needs;
4. then Vulkan by default on the desktop and the GL 3D passes retired.

**Next up (the user's call): shader work — global ambient (illuminating) light.** Today the 3D base is flat ambient
(`Shade()` in `Source/3D/shader/lighting.glsl`: `vec3 ambient = uAmbientLight;` since turn 293, the very number the
top-down scene shader lights a tile with, times the top-down AO `SceneOcclusion` and the captured per-face shade
groups `SceneFaceShade`), with the sun's shape, the sun's and the lamps' specular added on top. The hemispherical
`SceneAmbient` that used to be there was removed in turn 293 because it made a wall read 5 % darker by day than the
floor beside it, breaking the 1:1 top-down base. A **global ambient illumination** is the next step: ambient that does
not come from one direction — a sky/ground hemisphere (up-facing gets the sky colour, down-facing and walls the ground
bounce, tinted by the sun and the sky of the hour), scaled by AO so corners stay dark, and rising at dusk/night when
the flat ambient alone leaves surfaces black.

Where to build it: the 3D shaders are **shared** by both backends — `Source/3D/shader/*.glsl` is compiled into GL
programs (`reg2_shaders_text.cpp`) and included by the Vulkan wrappers `vulkan3d/world.vert/frag.glsl` with
`REG2_VK_UNIFORMS` mapping the uniforms onto the `WorldFrame` block (`vulkan3d/world_frame.glsl`, 26 rows) — so an
ambient term written in `lighting.glsl` lands identically in GL and Vulkan. On Vulkan it can also be done at the
shader layer only (e.g. sampling the AO volumes at bindings 9/10 per direction, or a hemisphere from the world
normal, which `world.frag.glsl` already has), and the values needed are already in the frame block: row 5
`uSunColour`/`uShadeLo`, row 6 `uAmbientLight`/`uNight`, row 7 `uSkyColour`/`uFogDensity`; a new value would be one
more row on both sides (`GetWorldFrameValues` + `world_frame.glsl`). Watch the guard rails from the colour turns:
the top-down view must stay as it is (the 2D renderer is untouched), the by-day 3D ↔ top-down parity (mean 2.6/255
inner frame since turn 299) has to be re-measured after the change, and the AO/shade-group weights stay as they are.

## Turn 323 — the roof is the sprite's own paint, and no wheel sinks into the bodywork

Two things the user pointed at with screenshots: the Beamer's and the Minx's roof was a glass pane (the whole cockpit,
on a convertible), and the wheels still sat inside the bodywork — "dopisz jakąś funkcję sprawdzającą w generatorze,
żeby koła nie wbijały się w karoserię. Dotyczy to wszystkich modeli."

**The roof is paint, not glass (`tools/models/blender/build_car.py`, `build_threebox`).** `canopy` came from
`glass.canopy` — the sprite's dark blob over the cabin, which the classifier reads as glass — and with `canopy` the
cabin's material was GLASS for every face above the belt. On a saloon or a coupe that painted the whole roof as one
pane (Maurice 40), on a convertible the whole cockpit (Beamer 5, Minx 13, Arachnid 44). The roof is now paint (it
wears the sprite's own pixels through the plan uv), and the panes come from the measured glass bands like every other
car: `canopy = shape == "hypercar"` — only the bubble-canopy bodies (the Schmidt's wedge) are glass all over up top.
Changed: 005, 013, 039, 040, 044, 057 (the six `glass.canopy` cars); the Schmidt (036) keeps its cone canopy.

**Wheels against the body: a check in the builder.** `check_wheels()` (after `add_measured_details`, before the
material reduction) tests every face against every tyre the builders made (`WHEELS`, recorded by `wheel()`): a face
corner, an edge midpoint and the face centre are sampled inside `|x - wx| <= hw`, the tyre, its hub and the wheel-well
drum (`arch_liner`, marked with `well_layer`) skipped. A hit deeper than 3 mm stops the build (`SystemExit`);
`REG2_SKIP_WHEELCHECK=1` bypasses it, `REG2_3D_WHEELDBG=1` prints the per-tyre counts/worst depth. Before the fixes it
reported 32 of 83 cars, up to 98 mm deep; after them 0 of 83.

What the check found (all fixed, `build_car.py`):

- **The arch was cut on the face midpoint only** (`loft`, `loft_dome`): a face that straddled the circle still hung
  over the tyre. Now cut when the midpoint *or* any corner is inside the arch, and the tub's underside faces (their
  normal points down, the old `|n.x| > 0.42` test skipped them) too when they are outboard (`|x| > 0.55` of the
  section's half width). The floor is three faces across the car now (`rounded_section`, `dome_section`) so the outer
  pair can be cut.
- **The section bottom is clipped to the arch curve at the stations inside an arch** (`arch_low_at`), and
  `arch_stations` inserts the circle's own z values (`axle + ar * cos(k pi/8)`): with only the body's stations the
  straight chord between two of them dipped into the tyre (the chord sagged up to 13 mm, on the cab-over trucks the
  whole nose cap sat in the wheel).
- **Detail geometry crossing the arches**: `add_floor_pan(arches=…)` is cut at the wheels; bumper bars keep clear of
  the arch (`bumper_geometry` — the span stops at the tyre's inner face and the sweep is bisected until the corner
  clears the circle; the Spritzer's and the cab-over trucks' bars ran through the tyre); door seams start above the
  arch (`arch_low_at`); rocker/spear strips and side markers are skipped inside the circle; mud flaps stand behind
  the arch (`radius * ARCH_RADIUS`) instead of at 1.02 × the tyre.
- **The dark inside of a van** (`door_interior` and the other interior boxes): `interior_half` keeps them inboard of
  every tyre whose arch they span — their end walls used to cut through the wheels.
- **The Beetle's fender** (`build_beetle`, `fender`) is a mudguard clipped to the arch: a U-tunnel down to the sill
  ran both side walls through the tyre.
- **Trains and trailers**: `build_onebox` builds train carriages with arches now (they had none: a slab through the
  wheel sets), `build_trailer` cuts the container body's arches at the 1.05× wheel radius its wheels use.
- **The well drum** (`add_wheels` / `arch_liner`) spans the whole well now that the floor is open at the arch, or
  the opening showed the inside of the body from below.

Verification: all 83 models rebuilt with the check enforced (0 failures), `carcheck.py` 83 cars 0 flagged,
`audit_car_models.py` 8/83 overhangs (the same 8 trailer/train couplers as before, no new ones), `modelsheet.py`
plan IoU 0.955 (Beamer), 0.958 (Bug), 0.965 (Minx/Container), 0.924–0.977 across the rebuilt cars; face counts up
(e.g. Beamer 2548 → 3114 — the arch stations and the three-face floor), 233 640 faces over the fleet. `modelsheet`
+ the hidden game (API 4611/4612, `REG2_3D_TESTCAR=5`): the Beamer's roof is the sprite's brown paint with dark panes,
its wheels sit in the arch openings.

Still open from the user's earlier list: the lacquer colour against the sprite (`REG2_3D_PAINTSHADE` 0.80 measure in
sunlight) and the wheel proportions (tyre/rim look against the art).

## Turn 324 — repository sync check, GitHub/portability configuration and docs review

The user asked whether the project is synchronized with GitHub and whether the folder can be moved to another machine,
to prepare the repository configuration for GitHub without performing any GitHub action this turn, and to bring the
documentation up to date with the code.

- **Sync check**: `git fetch origin` then `rev-list --left-right --count HEAD...origin/main` = `0 0`; working tree
  clean; `HEAD` = `f766242c1` (t323), no tags, only `main`. All changes from the previous session are committed and
  pushed. Submodules under `3rdParty/` are uninitialised locally (not needed by `tools/build3d.sh`; only the MSVC
  decompilation CI checks them out).
- **GitHub configuration**: `.github/workflows/web.yml` carried `// reG2-3D` ledger comments in YAML — invalid YAML
  (`PyYAML` failed at line 26); changed to `#` comments, all five workflow files now parse. `Source/Weapon.cpp` called
  `PortTwinStick::ShotAngle` in four places outside `GTA2_PORT`, so the root decompilation `ci.yml` build failed to
  compile; each call now has the `#if defined(GTA2_PORT)` guard and the original `mpPed->GetRotation()` fallback.
  The packaging scripts (`port/packaging/linux_packages.sh`, `windows_zip.sh`, `appimage.sh`, `macos_app.sh`, Flatpak
  manifest) now copy the built `assets/` tree beside the executable, so GitHub-built packages carry the 3D models and
  runtime sheets (Android already did). No workflow was triggered, no push made.
- **Portability**: `.gitattributes` added (LF for scripts/sources/docs, binary markers for `.glb`/`.rgba`/images);
  `assets/atlases/details.rgba` and `veg.rgba` were ignored by `.gitignore` and untracked — the two sheets the game
  actually loads — so the ignore rules now name them and they are tracked (the deleted `car.rgba`/`ped.rgba` exceptions
  removed). `tools/build3d.sh` and `tools/build-release.sh` validate `CMAKE_HOME_DIRECTORY` in an existing
  `CMakeCache.txt` and drop a build tree configured for another checkout before reconfiguring (moved checkouts no
  longer fail on absolute paths). `.vscode/settings.json` (repo and parent workspace) uses `${workspaceFolder}`
  relative paths with the clang/lld toolchain and `GTA2_UPDATE_CHECK=OFF`; `.vscode/mcp.json` now carries the
  CodeGraph server (matching `.mcp.json`, which the docs already claimed); `extensions.json` recommends the VS Code
  extensions; `.gitignore` no longer hides the tracked `.vscode/settings.json`.
- **Model viewer paths** (user note): `modelviewer.py` serves models from the source `assets/models` only, and looks
  for the sprite atlas first in the folder reG2 installs its files into as `data` (`$GTA2_DIR`,
  `$RECOMPLAUNCHER_DATA`, `$REG2_3D_ADDONS`, the platform per-user `reG2` folder and its `data`, the release trees and
  the workspace `GTA2 DATA`; `<root>/addons/atlases`, `<root>/atlases`, `<root>/data/addons/atlases`,
  `<root>/assets/atlases`), then `assets/atlases` and `/tmp/atlases`. `--atlases` still overrides.
- **Docs**: `README-3D.md` hooks count/areas, runtime sheets (`details.rgba`/`veg.rgba`, not `car.rgba`/`ped.rgba`),
  resources list (weapons, full objects list, `release/release-*/assets`), model-viewer section and the 24 switches
  missing from the switch table (plus `REG2_3D_NOSPRITETEX`/`REG2_3D_TESTBEAM` documented for the first time);
  `TEST-API.md` launch path and `gameapi` import; `PLAN-3D.md` status; `tools/README.md` (build-release, vulkan/,
  current car/model/audit files); `UPSTREAM-3D.md` register/patches; this Open items list.
- **Verified**: all five `.github/workflows/*.yml` parse with PyYAML; `tools/build3d.sh` incremental Linux build OK
  (`reg2` built); `tools/build-release.sh windows` incremental llvm-mingw build OK; `python3 tools/models/modelviewer.py`
  resolves `assets/models` and lists 103 models/5 groups; `python3 tools/repo/upstream_report.py --check` passes on the
  committed state (diffs refreshed in `docs-3d/upstream/`). Moving to another system is documented in the parent
  `README.md` and `README-3D.md` (copy `GTA2 DATA/`, remove `build/` and `release/`, re-run the hook config).

## Turn 325 — desktop binaries named `reG23D`, and a fresh-clone setup check

- **Binary name**: `port/CMakeLists.txt` now sets `OUTPUT_NAME reG23D` for desktop builds (previously `reg2`); the
  condition leaves Android on `libmain.so` (SDLActivity) and the web build on `reg2.js`/`reg2.wasm`. Linux
  `tools/build3d.sh` builds the real target `gta2` and prints `release/release-linux/reG23D`; `tools/build-release.sh`
  strips/copies `reG23D.exe`; `port/packaging/{linux_packages,appimage,macos_app,windows_zip,server_package}.sh`,
  the Linux launcher (`bin/reG23D`), desktop/metainfo, Flatpak command, `recomplauncher.json`, server wrapper names
  (`reG23D-server*`), workflows, netcode scripts and docs were updated to match. The macOS bundle is still copied
  as `reG2.app` for the package/launcher, with `Contents/MacOS/reG23D` inside.
- **Portability / GitHub**: the tracked files already carry VS Code settings/MCP/extensions and the GitHub workflow
  definitions; a fresh clone still needs per-clone local git state. `tools/repo/setup_checkout.sh` sets
  `core.hooksPath tools/repo/git-hooks`, adds the `upstream`/`gta2re` remotes and fetches them, and reminds about
  missing `user.name`/`user.email`; GitHub authentication remains per-machine (`gh auth login` / credential helper).
  `GTA2 DATA/` is not in git and must be copied or installed into reG2's own `data` folder; `build/` and `release/`
  are regenerated locally, and cross toolchains in `build/tools/` are Linux-built.
- **Verified**: `sh tools/build3d.sh` produced `release/release-linux/reG23D`; `sh tools/build-release.sh windows`
  produced `release/release-windows/reG23D.exe`; shell/JSON/YAML syntax checks pass; `modelviewer` path resolution
  unchanged; `python3 tools/repo/upstream_report.py --check` passes with 80 modified upstream files (90 fork-added
  upstream files), no upstream file missing.

## Turn 326 — no hardcoded `GTA2 DATA`; game data from env/per-user folder

- **Repository has no game data and assumes no `GTA2 DATA` folder next to it.** The port already resolves its
  game folder as `--data`, `$GTA2_DIR`, `$RECOMPLAUNCHER_DATA`, current/executable folder when it holds
  `data/fstyle.sty`, else the per-user folder the first-start setup fills (`port/setup/setup.cpp::GameFolder`).
  Added `tools/_gamedata.py` with the same resolution for Python tools; `audit_colour.py`, `audit_map3d.py`,
  `audit_textures.py` now default `--data` to it (with a clear error if missing), and `modelviewer.py` no longer
  searches a sibling `GTA2 DATA` (it uses `$GTA2_DIR`, `$RECOMPLAUNCHER_DATA`, `$REG2_3D_ADDONS` and the per-user
  reG2 folders only).
- **Docs**: `README-3D.md` gained the "Game data folder" platform table (Linux `~/.local/share/reG2/data`, Windows
  `%APPDATA%\reG2\data`, macOS `~/Library/Application Support/reG2/data`, Android app storage), all example paths
  use `$GTA2_DIR`, and the moving/first-start notes explain `--data`/env overrides. `tools/README.md`,
  `docs-3d/CARS-3D.md`, `docs-3d/UPSTREAM-3D.md`, tool docstrings and `.github/copilot-instructions.md` updated to
  match; the repository is opened directly as `reG2-3D` (the parent `README.md` was removed by the user and is not
  referenced).
- **Verified**: Python compile of `_gamedata.py`, the audit tools, modelviewer and tool docs modules; `--help` shows
  the env/default help; `_gamedata.game_dir()` follows `GTA2_DIR` and the per-user path; `modelviewer.atlas_roots()`
  contains no `GTA2 DATA` path; `upstream_report.py --check` unchanged (no upstream files touched this turn).

## Turn 327 — Windows host: native build, Git Bash, VS Code and toolchain fixes

- **Moved from Linux to Windows** (`D:\Games\GTA 2\reG2-3D`, path with a space). The checkout still held Linux-side
  output: `build/tools/llvm-mingw` was ELF (zero-byte `bin/*`, `.so` libraries), `build/build-windows/CMakeCache.txt`
  pointed at `/mnt/Storage/...` and `/usr/bin/ninja`, `cmake` was not installed, `sh` was not on `PATH`, Blender 5.3
  was installed but not on `PATH`, and `.vscode/settings.json` (repo and parent workspace) still configured the
  Linux clang/lld toolchain.
- **Toolchain**: CMake 4.5.1 installed with `python -m pip install cmake` (`ninja` 1.13.2 from pip was already
  there; both sit in the Python `Scripts` folder on `PATH`). llvm-mingw 20261020 UCRT Windows host
  (`llvm-mingw-20261020-ucrt-x86_64.zip`, SHA-256 `fd5462b7…ebd74cd`) downloaded to `build/tools/dl` and unpacked
  over `build/tools/llvm-mingw` (clang 23.1.4, 270 `.exe`s); the archive is now pinned in
  `port/packaging/versions.sh`. `build/tools/deps-mingw64` (target libraries: SDL3 static, OpenAL Soft, ANGLE,
  libarchive/zlib/xz/unshield) is host-independent and was reused as is.
- **Build**: `tools/build-release.sh windows` runs unchanged from Git Bash
  (`"C:\Program Files\Git\bin\sh.exe" tools/build-release.sh windows`). The stale Linux cache was dropped, CMake
  configured `port/toolchain-mingw64-clang.cmake` for the Windows host (its `/usr/x86_64-w64-mingw32` find-root is
  ignored thanks to clang's own sysroot; the space in `GTA 2` works in CMake/Ninja), `gta2` and `reg2_assets`
  built, `reG23D.exe` was stripped to 13,227,008 bytes with the 63,364,608-byte symbols kept in
  `build/build-windows/reG23D-x64-symbols.exe`, and `OpenAL32.dll`/ANGLE DLLs/`licenses/` were copied. The first
  link failed with `Permission denied` because the user's game (PID 20784) was running from `release/release-windows`.
- **Runtime**: the native exe ran hidden (`REG2_3D_HIDDEN=1 REG2_3D_NOKEY=1 REG2_3D_API=4599 SDL_AUDIODRIVER=dummy
  GTA2_NO_MESSAGEBOX=1`, OpenGL 3.3 on the RX 9070 XT) from an isolated test game folder: junctions `data`/`player`
  to `%APPDATA%\reG2` and its own `gta2_registry.ini` with the `[Debug]` block `skip_frontend`,
  `mapname = sz:bil.gmp`, `scriptname = sz:bil.scr`, `stylename = sz:bil.sty`. The game `chdir`s into the game
  folder, so `GTA2_DIR` (not the working directory) picks the registry; without `stylename` it looks for the absent
  `data\style.sty`. `tools/audit/gameapi.py state` answered
  `ok ... view=tpp pos=44.50 102.00 2.00 yaw=0.000 ... fps=101`, `quit` stopped the process. Per-user data
  `%APPDATA%\reG2\data` is complete (331 files, same count as the parent `GTA2 DATA\data`) and `tools/_gamedata.py`
  resolves it.
- **Config/docs**: `.vscode/settings.json` points at `build/build-windows`, `release/release-windows`,
  `toolchain-mingw64-clang.cmake`, `deps-mingw64` and `GTA2_WARN_SHORTEN` (the parent workspace file too);
  `.gitattributes` marks `Scripts/bin_comp/ida_dump_func_data.py` `-text` (legacy CRLF blob: under `*.py eol=lf`
  git showed all 54 lines as changed on Windows); Blender (`C:\Program Files\Blender Foundation\Blender 5.3`) added
  to the user `PATH` (Blender 5.3.1 headless works, numpy 2.3.4); `README-3D.md`, `TEST-API.md`, `tools/README.md`
  and `.github/copilot-instructions.md` describe the Windows host build and test launch. Python 3.15.2 has Pillow
  13.0.0, numpy 2.5.5, ninja 1.13.2, cmake 4.5.1; `python3` resolves to the same interpreter.
- **Missing on Windows (optional)**: `codegraph` (the `.mcp.json`/`.vscode/mcp.json` server is not installed, so the
  CodeGraph tools stay unavailable) and `glslc`/Vulkan SDK (the Vulkan 3D backend stays off:
  `Vulkan 3D backend off ... glslc REG2_GLSLC-NOTFOUND`; GL renders fine). An unexpected
  `port/android/gradle/wrapper/gradle-wrapper.properties` change to Gradle 9.7.1 at 10:18 (the file was held open by
  a VS Code process) was reverted to 8.14.8.
- **Verified**: `tools/build-release.sh windows` via Git Bash (exit 0), stripped `release/release-windows/reG23D.exe`,
  hidden API test run + `gameapi.py quit`, `python tools/repo/upstream_report.py --check` (82 modified upstream files,
  90 added, 0 missing).
- **Ledger on Windows**: the new `versions.sh` line carries the `reG2-3D` marker comment and `fetch.sh` skips
  `SOURCES` comment lines (else `fetch.sh` would try to download `# …`); `upstream_report.py --patches` now writes
  the `.diff` files with `newline="\n"` (on Windows the default text mode turned them into CRLF and marked all 82
  patches modified), and the two changed patches were regenerated in `docs-3d/upstream/`.

## Turn 328 — one checkout for Linux and Windows: host-suffixed toolchains and CMake presets

- **The same folder is used from both systems**, so nothing may be configured for one host only. The llvm-mingw
  toolchain moved into per-host directories: `build/tools/llvm-mingw-win` (Windows-host `.zip`) and
  `build/tools/llvm-mingw-linux` (Linux-host `.tar.xz`); `tools/build-release.sh` picks the one matching `uname -s`
  and, when missing, unpacks it from `build/tools/dl` via `port/packaging/fetch.sh` (zip through Python's
  `zipfile`, tar.xz through `tar --strip-components=1`). The script's `all` target on a Windows host builds only
  `windows`; `linux`/`android` targets refuse on Windows. The tree check now compares the cached
  `CMAKE_HOME_DIRECTORY` through `pwd -W`/case folding (`same_dir`) — CMake stores `D:/...` while Git Bash has
  `/d/...`, which made every run delete its own build tree — and drops a tree whose cached `CMAKE_C_COMPILER` is
  gone (the old host-less `llvm-mingw` directory). `deps-mingw64`, `build/build-<target>` and
  `release/release-<target>` were already host-neutral or separate.
- **VS Code**: `.vscode/settings.json` is OS-neutral (`cmake.sourceDirectory`, `"cmake.useCMakePresets": "always"`,
  `files.eol`); the configuration lives in `port/CMakePresets.json` — configure/build presets `windows` and `linux`,
  each enabled by `condition` on `${hostSystemName}`, with its own binaryDir (`build/build-windows` /
  `build/build-linux`), toolchain, runtime directory and cache variables identical to the scripts; the `windows`
  preset prepends `build/tools/llvm-mingw-win/bin` to `PATH`. The parent workspace settings use the same preset
  mode.
- **Verified on Windows**: `cmake --list-presets` in `port/` lists only `windows`; `cmake --preset windows` +
  `cmake --build --preset windows --target gta2 reg2_assets` produce `release/release-windows/reG23D.exe`;
  `tools/build-release.sh windows` from Git Bash unpacks a deleted `llvm-mingw-win` from `dl` automatically and
  builds, and a second run reuses the tree (no reconfigure, no "another checkout" message). `sh -n` on
  `build-release.sh`, JSON parse of the presets and the settings. The Linux path of `ensure_llvm_mingw` (tar.xz) and
  the `linux` preset follow the same variables as `tools/build3d.sh`; the Linux-host llvm-mingw is unpacked on
  first use there (an earlier attempt to pre-unpack it on Windows lost the symlinks in `bin/`, so the Linux host
  unpacks its own).

## Turn 329 — global ambient illumination (sky/ground hemisphere), the turn 322 shader plan

- **What was wrong.** The 3D view's ambient was one flat number (`uAmbientLight`, turn 293): at night the
  top-down's ambient (0.285, 0.294, 0.318) times the face shade and the AO left walls and undersides almost black
  (night walls sampled (15, 12, 11)). The turn 322 plan (Open item 28) asked for ambient with no single direction.
- **The term** ([lighting.glsl](../Source/3D/shader/lighting.glsl), `Shade`):
  `ambient = uAmbientLight + mix(uAmbientGround, uAmbientSky, clamp(n.z, 0, 1)) * uAmbientHemi` — an up-facing
  surface takes the sky colour, a wall (n.z = 0) or an underside the ground bounce; the sum is multiplied by the AO
  and the face-shade weight exactly as the flat ambient was, so corners stay dark and the top-down weights are
  untouched. Weight 0 in full day (by day the flat number alone is the 3D ↔ top-down 1:1 base the turn 293
  `SceneAmbient` broke) and `night` otherwise: 0,5 at dusk, 1 at night.
- **Values** (`frame3d.cpp SunForState`, after the sun tint): sky `nightSky (0.070, 0.090, 0.140)` → `daySky
  (0.240, 0.280, 0.350)` by day, mixed to `duskSky (0.330, 0.215, 0.135)` by the same warm weight the sky gradient
  uses; ground `(0.095, 0.075, 0.055)` → `(0.190, 0.175, 0.150)` → `duskGround (0.300, 0.205, 0.120)`; both
  multiplied by `sun.mColour` (the sun's tint: cold at night, warm at dusk); `EffectiveSun` (pass3d.cpp) scales both
  by the weather's `mAmbientScale` as it does the flat ambient; the frame-to-frame easing (frame3d.cpp) eases the
  new fields too. `Sun` gained `mAmbientSky`, `mAmbientGround`, `mAmbientHemi` (pass3d.hpp).
- **Plumbing**: GL uniforms `uAmbientSky`, `uAmbientGround`, `uAmbientHemi` declared in `core.glsl`
  (`#ifndef REG2_VK_UNIFORMS`), looked up in `LookUpLight`, uploaded in `UploadLight` (world, models, sprites — the
  top-down scene programs get the names too but never call `Shade`, so they stay unused). Vulkan:
  `vulkan3d/world_frame.glsl` rows **26** (`mAmbientHemiSky` xyz sky, w weight) and **27** (`mAmbientGroundPad` xyz
  ground) with macros `uAmbientSky/uAmbientHemi/uAmbientGround`; `kWorldFrameRows` 26 → 28 and the fixed `[26][4]`
  sizes in `vk3d.hpp` (`WorldParams::mFrame`), `vk_models.hpp/.cpp` (`SetReflectionFrame`/`GetReflectionFrame`,
  `sReflectRows`) updated. While there, the shadow-slice copies in `vk3d.cpp` made their local `float rows[23][4]`
  copies from a 26-row frame and copied `sizeof(params.mFrame)` back out (read past the array); they are now
  `PortPass3D::kWorldFrameRows` rows.
- **Switch**: `REG2_3D_AMBIENTHEMI=<0..3>` scales the weight (`0` = old flat ambient), like `REG2_3D_SHADELO`.
- **Measured** (Windows, hidden run, 2560×1440, OpenGL 3D, spawn 44.5 102, `hour` overrides, 8 horizontal bands;
  control run with `REG2_3D_AMBIENTHEMI=0` against the default):

  | hour | mean luma control → hemi | rgb control → hemi |
  |---|---|---|
  | 12 | 30.82 → 31.04 (traffic noise; walls bands 20.3/16.0/18.4 both) | 32.2,30.7,27.6 → 32.4,31.0,27.8 |
  | 18.5 | 48.69 → 50.04 (+2.8 %) | 54.1,47.9,40.4 → 54.9,49.3,41.5 |
  | 22 | 24.70 → 31.09 (+25.9 %) | 27.6,23.8,25.2 → 36.0,29.4,32.5 |
  | 2 | 24.55 → 28.99 (+18.1 %) | 27.4,23.7,25.0 → 29.0,28.9,31.2 |

  Pixel samples at 22 h: wall (15,12,11) → (19,15,13) (ground bounce, warm), road (31,30,35) → (42,40,52)
  (sky colour, blue strongest). Top-down frames identical between control and hemi (`noon_2d` 25.92 both,
  `night_2d` 31.77 vs 31.75). No shader compile errors in the log (`models: 103 models, 462947 triangles, 0 failed`).
- **Not verified here**: the Vulkan SPIR-V build and the `vkmodels`/`glmodels` parity — the Windows build has no
  `glslc` and no `vulkan-1.dll` (`Vulkan 3D backend off`), so `REG2_VK3D` is compiled out. The change lives in the
  shared `lighting.glsl` (compiled by GL) plus two block rows and three macros; build it on Linux/Android to
  confirm the SPIR-V path.
- **Docs**: `README-3D.md` (level ambient row, `REG2_3D_AMBIENTHEMI` switch, moon-shadow note), `VULKAN-3D.md`
  (28 rows, rows 26/27), Open item 28 marked done, `PLAN-3D.md`.

## Turn 330 — lacquer matches the sprite, wheels: the art's rubber and a steel rim (open item 29)

- **The paint was still lighter and flatter than the sprite.** `REG2_3D_PAINTSHADE` 0.80 darkened the sheet's mean
  but the metallic sheen in `models.frag.glsl` (`uMetal`, added on top of `Shade`) put back ~0.25 of nearly white
  light on a sunlit flat panel: `tinted = mix(1, albedo*1.5+0.08, 0.62)` and `0.30 + 0.70*mfres`. Measured on the
  test car in sunlight (Beamer, `REG2_3D_TESTCAR=5 REG2_3D_TESTSKIN=5`, `tp 84.5 243.4`, hour 13): bonnet pixel
  (160,126,110) against the sprite's paint base (113,77,60, median 111,76,59 — `REG2_3D_CARPAINTDBG=1`), saturation
  0.31 vs 0.47. In `AnalyzeCarSpritePaint` the sprite's own shading was kept at 62 % (`1 + (ratio-1)*0.62 +
  local*0.10`, clamp 0.60–1.42), so the art's gradient and streaks came out flat.
- **Paint fix** (`models.frag.glsl`): for paint (`uMetal < 1.4`) the reflection is pigment-tinted
  (`albedo*1.45 + 0.035`) and weighted by the clear-coat Fresnel (`0.07 + 0.93*mfres`); chrome and the rims
  (`uMetal` 1.9) keep the old metal response. `models3d_draw.cpp` `AnalyzeCarSpritePaint`: detail gain 0.85, local
  term 0.22, clamp 0.55–1.55. After: bonnet (142,102,84), saturation 0.41; a shaded body sample (1250,790)
  (84,68,62) → (49,34,26) — more contrast, the copper stays copper. (`const bool` from a uniform failed the GL
  shader at first — `0:1250 'non-constant initializer'` — now a plain `bool`.)
- **Wheels.** Three art mismatches: the rubber was painted with the sprite's near-black outline (the `kDarkest`
  slot, (15,13,11)) where the art's wheel blobs are a neutral grey about (46,40,43); the rim faces were merged
  into `car_chrome` in `build_car.py` (the turn 171 material reduction) and took the sprite's *brightest* pixel —
  the copper bonnet highlight (250,225,160) — so the rim read as painted cream; and the tyre was 0.30 of its
  diameter wide against the art blob's 0.44, with the rim at 0.47 R.
  - `ReadCarLook` (frame3d.cpp) fills six colour slots now: 4 = `kRubber` (most frequent neutral grey nearest
    luminance 0.17, 0.10–0.30; falls back to the darkest), 5 = rim steel (the bright colour kept 25 % plus 75 %
    of its luminance × 1.08); `CarSlot` maps `car_tyre` → 4 and `car_rim` → 5; `mCarColours` / `AddCar` widened
    4 → 6 (test car's `kTestCar` too).
  - `build_car.py`: `car_rim` no longer reduced to `car_chrome` (all 83 rebuilt; GLBs carry `car_rim`);
    `tyre_width` takes the sprite's `wheels[].rx` up to 1.35× the formula and 0.95 R — a blob wider than 1.1 R
    is a dual wheel or an arch smear and keeps the formula (the tanker's rx 9.5 px and the Spritzer's rx 7 px
    otherwise pushed the tyre 30 mm / 3 mm into the bodywork, `check_wheels` stopped them); `hub_radius` 0.47 →
    0.50 R, `rim_inner` 0.19 → 0.21, dish 0.045 → 0.040. Beamer: tyre 0.0425 → 0.0588 cells.
- **Verified on Windows**: 83/83 cars rebuilt, 0 `check_wheels` failures; `carcheck.py` 83 cars 0 flagged;
  `audit_car_models.py` the same 8/83 pre-existing trailer/train coupler overhangs; hidden test car captures of
  the Beamer (5) and the B-Type (50, skin 44) show the copper paint, grey steel rims inside dark rubber, no shader
  errors in the log. Test renders before/after in the session's temp `reg2-shots/car/`.
- **Docs**: `README-3D.md` (paint analysis + material colour slots + Turn 308 wheel bullet), open item 29 marked
  done, `PLAN-3D.md`.

## Turn 331 — Vulkan on Windows: `glslc.exe` found, and the shot objects persist (open item 21, queue 1)

- **The Windows tree had the Vulkan backend off** (`reG2-3D: Vulkan 3D backend off … glslc REG2_GLSLC-NOTFOUND`) while
  the machine has a working Vulkan loader (3 devices, RX 9070 XT, api 1.3.302). A Windows-host `glslc` 2026.5 —
  `glslc.exe`, `glslang.dll`, `glslang.exe`, `glslangValidator.exe` and the mingw runtime DLLs, unpacked from the
  msys2 packages `mingw-w64-x86_64-shaderc/glslang/spirv-tools/cc-libs` — now lives in `build/tools/glslc/bin`;
  `tools/build-release.sh` (`build_windows`) and the `windows` preset in `port/CMakePresets.json` prepend that
  directory to `PATH`, and `port/cmake3d.cmake` matches `glslc(\.exe)?$` (the stage used to be derived from the
  `.glsl` name only for a tool named exactly `glslc`). **Vulkan 3D backend enabled**, all SPIR-V shaders compiled
  (which also validates the turn 329/330 shader edits). Still no Vulkan SDK and no link dependency — the entry points
  come through SDL.
- **Measured on Windows first (fps 7)**: the colour shot took 47–54 ms of which the build was **35–42 ms** (stamps from
  `REG2_3D_VULKANFRAMEDBG=1`: targets +9.7, world pipelines +4.4, model+sprite pipelines +4.1, buffers +9.2, model
  textures +4.9, sets+textures +12.3) — per-shot object creation, not GPU work or the readback.
- **Fix — the shot cache** ([vk3d.cpp](../Source/3D/vk3d.cpp)): `WorldShot` is now the front door (configuration key,
  epoch check, entry lookup) and calls `WorldShotBody(..., WorldObjects& o, bool reuse)`. One `WorldObjects` lives per
  configuration in `sShotEntries`/`WorldShotEntry`, keyed by size, the post/reflection/mirror flags, which passes have
  draws (model, sprite, caster model, caster sprite), the shadow map sizes and the light-table sizes. With
  `reuse = true` the body skips every creation step — samplers, colour/depth/post images, render pass, framebuffer,
  set and pipeline layouts, shader modules, all pipelines (world opaque/cut-out, sky, sun/lamp shadow, model, 5 sprite,
  3 caster, post), the descriptor pool with the `tileCount + 1` world sets and shadow sets (written once; rewritten
  only when the shadow frame buffer had to grow) and the command buffer allocation. Per shot it re-uploads the frame,
  dynamic-light, lamp-slot, shadow-slice, model, sprite and caster blocks (`EnsureBuffer` grows a host buffer instead
  of recreating it, so the sets naming it stay valid), re-reads the captured model textures, allocates the
  model/sprite/caster sets out of a second pool (`mShotPool`) that is **reset every shot** (new `vkResetDescriptorPool`
  import), memcpy's the post params and resets + re-records the command buffer. `ShotEpoch()` (world generation, tile
  count, tile filter, the borrowed vertex buffer, the three shadow map views, the mirror view, AO generation) drops all
  entries when a borrowed cache was rebuilt; `DestroyShotEntries()` runs in `Shutdown`. Found on the way: a second
  `EnsureWorldTextures`/`EnsureAOTextures` call early-returns with `*pFresh = false`, which cleared
  `sWorldCache.mFreshTiles` and left the tiles un-uploaded (black world, noise post); the body now only borrows the
  handles because `WorldShot` already ensures them before the epoch check.
- **Verified on Windows** (hidden run, `GTA2_DIR` test profile with `skip_frontend`, `REG2_3D_VULKAN=1
  REG2_3D_VULKANFRAME=1 REG2_3D_VULKANFRAMEDBG=1`): build **2.1–2.7 ms** a shot (first shot of a new configuration
  ~11 ms); colour shot **8–11 ms** (gpu 2.3–5.5, readback 3.1), reflection shot 24–35 ms (gpu 21–33 — the Windows
  driver's own cost, RADV was 2–4 ms); reported fps 7 → 15–17. `vkworld`/`glworld` **1.24/255** mean (baseline build:
  1.39), `vkmodels`/`glmodels` **2.09/255** (the cloud band and the effect sprite, as on Linux), no `[vk3d] …
  failed` in the log over a teleport/yaw/`vkreflect` pass. Baseline (pre-cache) build measured in the same run for the
  comparison. **Left open, not a regression**: `vkpost` on Windows is noise against `glpost` (mean 112 vs 53) — the
  baseline build makes the same picture, so it is a Windows-only problem in the V4 post path (it also makes the
  Vulkan-only composed frame unusable for screenshots here).
- **Docs**: `VULKAN-3D.md` (turn 331 section, queue item 1 closed), `README-3D.md` (`glslc` staging on Windows, the
  shot cache), `PLAN-3D.md`, open item 21 progress.

## Turn 332 — the Vulkan lamp shadow passes cull their casters by the lamp's reach

- **What was wrong.** With the build cached (turn 331) the frame path (`REG2_3D_VULKANFRAME=1`) still ran the
  reflection shot at gpu **21–33 ms** on Windows while the colour shot was 2.5–6 ms. `REG2_3D_NOSHADOWMAPS=1` in a
  fresh run dropped it to 0.4–2.8 ms — the 18 depth passes, which the frame's *first* shot renders for the whole frame
  (the colour shot reuses them). The cause: `recordShadowDraws` drew the lamp passes with `cull = false`, i.e. all 9 061
  world batches for each of the 16 active lamp slots (≈ 145k batch draws + descriptor binds a frame), where the GL
  path's `Draw` (`world3d.cpp`, `shadowCull`) culls every depth pass — sun and lamp — by the nearest point of the
  batch box to the light's centre against the light's reach.
- **Fix.** The LampSlots table (`pass3d.cpp` `BuildLampSlotTable`) carries a ninth 16-byte row array with
  `LampSlot::mReach` (CPU only: no shader block change, it is the last array and the GL block stays 8 rows on a larger
  buffer; the comment in `core.glsl` says so). `vk3d.cpp`: the slot parse reads array 1 (the light's own position, the
  cull centre GL uses) into `ShadowLampSlot::mPos` and array 8 into `mReach`, keeps array 2 as `mShadowPos` for rows
  15..19 of the shadow slice, guards `>= 16 * 9 * 16` bytes, and the lamp passes now call
  `recordShadowDraws(o.mShadowLampPipeline, lampSlice[slot], 2.0f, lampSlots[slot].mPos, lampSlots[slot].mReach,
  true)`. `REG2_3D_VULKANFRAMEDBG=1` now prints the world batches drawn across all shadow passes.
- **Measured on Windows** (hidden API run, frame path, RX 9070 XT): shadow passes draw **11 386** world batches in 18
  passes instead of ~148k; reflection shot gpu **21–33 → 4.8–6.9 ms** (whole shot 24–35 → 7–10 ms), colour shot
  unchanged (8–9 ms, gpu 2.5–3.8, readback 3.4); reported fps 15–17 → **19–20**; `vkmodels`/`glmodels` 1.56/255;
  GL path unaffected (fps 99, frame mean 53.0, no GL errors). `REG2_3D_PROF=1` on the frame path now reads: frame
  **50 ms** = the GL capture passes **30 ms** (`far shadow` 10.5, `near shadow` 5.5, `lamp shadows` 11, `reflection`
  1.5, `models` 2 — `glGetUniformfv` round trips in the AMD WGL driver; Linux was 1.75–1.9 ms for `far shadow`) + the
  two Vulkan shots ≈ 18 ms + the composite — the capture loop (queue item 3) is the next cost.
- **Docs**: `VULKAN-3D.md` (turn 332 paragraph, queue item 3 numbers), `README-3D.md` (LampSlots row),
  `PLAN-3D.md`, open item 21.

## Turn 333 — the Vulkan model capture records uniforms on the CPU instead of reading them back (open item 21, queue 3)

- **What was wrong.** With the shadow cull in (turn 332) the frame path was 47–50 ms and `REG2_3D_PROF=1` put 30 ms in
  the GL capture passes (`far shadow` 10.5, `near shadow` 5.5, `lamp shadows` 11, `reflection` 1.5, `models` 2). New
  switch `REG2_3D_VKCAPDBG=1` (models3d_draw.cpp) timed `CaptureModelDraw` itself: **27–33 ms a frame** over 2 200–2 700
  draws (~12 µs a draw), i.e. the whole pass figure. Each captured draw called `glGetUniformfv` ~75 times (40 scalars,
  32 bones, the attach matrix) plus 6 `glGetIntegerv` for the active unit and the five texture bindings — driver round
  trips in the AMD WGL driver.
- **Fix** ([models3d_draw.cpp](../Source/3D/models3d_draw.cpp)): the model draw loop sets every uniform itself, so all
  112 model-program `glUniform1f/2f/3f/4f/Matrix4fv` calls now go through `ModelUniform1f/2f/3f/4f/Matrix4fv` wrappers
  that forward to GL and (under `REG2_VK3D`) record the values in `sUniformRecord` keyed by program location; a
  `glUniformMatrix4fv(uBones, count, …)` records each matrix at `uBoneLocs[i]` (the capture reads the array one
  element at a time, and bones past `count` keep earlier values as GL state does); a program relink clears the record.
  The 32 sprite-program calls were left direct (rewritten by the same sweep, reverted by name). `CaptureModelDraw`'s
  `read` copies the record (absent/unset location → zero, the program default the zero-filled readback gave).
- **Measured on Windows** (hidden API run, frame path, RX 9070 XT): capture **27–33 → 2.0–2.1 ms**; `[prof] passes`
  28.3 → **5.0–5.6 ms**; frame 47–50 → **23–25 ms**; reported fps **18–20 → 40–43** (43 without `REG2_3D_VULKANFRAMEDBG`);
  Vulkan shots unchanged (colour 9.7 ms: build 3.0, gpu 2.8, readback 3.6; reflection 8.2 ms: build 2.7, gpu 5.3,
  11 401 shadow batches in 18 passes); `vkmodels`/`glmodels` **1.43/255**, `vkworld`/`glworld` 1.20/255; GL path
  (wrappers forward) fine. Left in the capture: the 6 texture-binding queries a draw (~2 ms a frame).
- **Docs**: `VULKAN-3D.md` (turn 333 paragraph, queue item 3 closed), `README-3D.md` (`REG2_3D_VKCAPDBG`), `PLAN-3D.md`,
  open item 21.

## Turn 334 — the shared frame on Windows: Vulkan export and GL import work, AMD's GL has no tiling types (open item 21, queue 2)

- **Probe first.** New `REG2_3D_GLEXT=1` prints the GL renderer and the cross-API extensions once
  (`[render3d] GL 3.3.0 Core Profile Context 26.11.2.261114 (AMD Radeon RX 9070 XT)`): `GL_EXT_memory_object` **yes**,
  `GL_EXT_memory_object_win32` **yes**, `GL_EXT_memory_object_fd` no (Linux only), `GL_EXT_semaphore*` yes.
- **Built.** Vulkan ([vk3d.cpp](../Source/3D/vk3d.cpp)): `VK_USE_PLATFORM_WIN32_KHR` + `windows.h` before `vulkan.h`,
  device extension `VK_KHR_external_memory_win32` enabled when listed, `vkGetMemoryWin32HandleKHR` loaded,
  `EnsureSharedFrame` exports the linear RGBA8 TRANSFER_DST image's dedicated allocation as an opaque HANDLE
  (`VkExportMemoryWin32HandleInfoKHR`, `GENERIC_ALL`), `SharedFrame::mHandle` carries it (the backend owns it,
  `CloseHandle` on destroy). GL ([pass3d.cpp](../Source/3D/pass3d.cpp)): `SharedFrameTexture` probes
  `GL_EXT_memory_object` + `GL_EXT_memory_object_win32`, loads `glImportMemoryWin32HandleEXT`, imports a
  `DuplicateHandle` copy, marks the memory object dedicated (`glMemoryObjectParameterivEXT`,
  `GL_DEDICATED_MEMORY_OBJECT_EXT` — a *texture* parameter of that enum is GL_INVALID_ENUM), sets
  `GL_TEXTURE_TILING_EXT` = `GL_LINEAR_TILING_EXT`, `glTextureStorageMem2DEXT`. Both paths compile and run on Linux
  unchanged (the fd branch stays).
- **Result on this driver**: the Vulkan export works (`[vk3d] shared frame 2560x1440, 14745600 bytes, handle …`), GL
  accepts the handle import and the tiling/dedicated parameters, then **`glTextureStorageMem2DEXT` returns
  GL_INVALID_OPERATION (0x502)**; `GL_NUM_TILING_TYPES_EXT` reads **0** — AMD's WGL `GL_EXT_memory_object` advertises
  the extension without any tiling type, so it cannot put a GL texture on the linear Vulkan memory. The failure is
  logged with the three step codes (tiling/dedicated/storage) and the path blocks itself (`sVkSharedBlocked`), so
  frames fall back to the readback exactly as before. `REG2_3D_VKSHARED=1` stays **opt-in**; default speed unchanged
  (fps ~45, readback 3.4 ms + 14.7 MB upload).
- **What it would take next**: a layout GL does accept — the OS-level route (D3D11/DXGI shared surface between a
  D3D11 texture and GL via WGL_NV_DX_interop / AMD's WGL_AMD_gpu_association, or a D3D11 staging copy), or Vulkan
  exporting to a DXGI shared handle that GL imports as `GL_HANDLE_TYPE_D3D11_IMAGE_EXT` (needs `GL_EXT_memory_object_win32`
  plus `GL_EXT_memory_object`'s D3D11 handle types that this driver does not list). Cost to remove stays 3.4 ms
  readback + the 14.7 MB upload.
- **Docs**: `VULKAN-3D.md` (turn 334 paragraph, queue item 2 status), `README-3D.md` (`REG2_3D_GLEXT`),
  `PLAN-3D.md`, open item 21.

## Turn 335 — the capture's last driver queries: texture bindings tracked in the CPU (open item 21, queue 3 leftover)

- **What was left** after turn 333: `CaptureModelDraw` still read the active unit and the five texture bindings with
  `glGetIntegerv` after switching units (6 queries + 6 `glActiveTexture` round trips a draw, ~1 ms of the 2 ms capture).
- **Fix** ([models3d_draw.cpp](../Source/3D/models3d_draw.cpp)): this file's 2 + 11 `glActiveTexture` and 18
  `glBindTexture` calls go through `ModelActiveTexture(gl, unit)` / `ModelBindTexture(gl, texture)`, which forward to
  GL and track the active unit and the binding of each of the 16 units (`sModelTexBinding`, `REG2_VK3D` builds). The
  capture reads the units it samples (0, 2, 3, 10, 11) straight from the tracked array, so it makes no GL calls of its
  own any more. A unit the model loop never bound this draw keeps the previous binding — the same stale value GL
  state would have returned; a draw without a sheet or sprite has `uHasTexture = 0` so the bound texture is unused.
- **Measured on Windows** (hidden API run, frame path, RX 9070 XT): capture **2.0 → 1.0 ms**, `[prof] passes`
  5.0–5.6 → **3.2–3.7 ms**, reported fps 42–45 → **47–50** (default run); `vkmodels`/`glmodels` pictures equivalent
  (1–3/255, the sprite/timing residue), no failures.
- **Docs**: `VULKAN-3D.md`, `PLAN-3D.md`, open item 21.

## Turn 336 — the Windows `vkpost` noise pinned on the depth sample (blocks Vulkan-by-default on Windows)

- **What.** `vkpost` (the V4 post pass, the frame path's picture) is noise on Windows while `vkworld`/`vkmodels` are
  1.2–1.4/255 against GL. New switch `REG2_3D_VKPOSTFLAT=1` binds the colour view in place of the depth view in the
  post set. **Result**: the output becomes a coherent (blown-out, flare-like) picture with **no noise** — the colour
  sample and the post pass itself are fine, and the noise is the plain `sampler2D` read of the `D32_SFLOAT` depth
  image in AMD's Windows driver. (The depth maps sample fine inside the world pass; the post pass's depth view,
  `VK_IMAGE_USAGE_SAMPLED_BIT`, `DEPTH` aspect, NEAREST sampler and the `DEPTH_STENCIL_ATTACHMENT_OPTIMAL →
  SHADER_READ_ONLY_OPTIMAL` barrier all look right for RADV.)
- **Next step for it**: stop sampling the depth format — write linear view depth into a second `R32_SFLOAT` colour
  attachment (or a `R8G8B8A8`-encoded depth) in the world pass and sample that as colour; the post shader only reads
  `texture(uDepth, uv).r`.
- **Why it matters now**: the per-frame Vulkan picture is the post target, so making Vulkan the default on Windows
  needs this fixed first (the readback composite shows the same noise).
- **Docs**: `README-3D.md` (`REG2_3D_VKPOSTFLAT`), `VULKAN-3D.md`, `PLAN-3D.md`.

## Turn 337 — the plan for the depth-colour attachment (no code yet; the change was scoped)

- The post shader only reads `texture(uDepth, uv).r` (linearised by `Lin()` in `shader/post.frag.glsl`), so the depth
  sample does not need a depth format. Scope of the replacement:
  1. `vk3d.cpp` `WorldShotBody`: when `params.mWithPost`, the colour render pass gets a **second colour attachment**
     `VK_FORMAT_R32_SFLOAT` (created with `VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT`, clear
     value 1.0, `finalLayout` `SHADER_READ_ONLY_OPTIMAL`); the post set's binding 1 takes that view and the depth
     sampler can stay NEAREST. `WorldObjects` gains `mDepthColour/mView/mMemory`; the entry key already carries
     `mWithPost` so the two-attachment render pass belongs to the post configuration only.
  2. Fragment outputs: `vulkan3d/world.frag.glsl`, `vulkan3d/model.frag.glsl`, `vulkan3d/sprite.frag.glsl` declare
     `layout(location = 1) out vec4 oDepth;` and write `gl_FragCoord.z` — the depth-buffer value `Lin()` expects. The
     main bodies are shared with GL (`shader/world_frag_main.glsl`, `shader/models.frag.glsl`, the sprite body), so
     the write goes through a macro (e.g. `oColour =` → `REG2_OUT_COLOUR(...)` that appends the second write only
     under `REG2_VK_UNIFORMS`); GL keeps its depth texture untouched. A pipeline whose shader does not write
     location 1 leaves the clear value (1.0 = sky), which is the right answer for the sky and harmless for the
     depths it covers.
  3. `BuildWorldPipeline`/`BuildModelPipeline`/`BuildSpritePipeline` keep their single blend attachment (Vulkan allows
     a pipeline to cover fewer attachments than the subpass); `BuildPostPipeline` unchanged, only the binding.
  4. Check: `vkpost` on Windows vs `glpost` (noise gone, 0.2–0.4/255 as on Linux), frame path composite, the GL path
     unchanged; then Vulkan-by-default on Windows can follow.
- **Docs**: `VULKAN-3D.md`, `PLAN-3D.md`.

