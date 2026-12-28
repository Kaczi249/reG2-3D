# Work log archive — before the numbered turns (2026-12-12..13)

Part of the reG2-3D work log. The recent turns and the open items are in [STATUS-3D.md](../STATUS-3D.md);
every turn is listed in [INDEX.md](INDEX.md).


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
- ✅ Authoring rules described in `REFERENCE-3D.md` (names, units, pivot, normals, export).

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
then the hooks from the table in `REFERENCE-3D.md` recreated by hand. Build: `port/CMakeLists.txt` = upstream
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
2. **`port/3D/models3d.cpp` didn't compile on Windows** — the `_WIN32` branch used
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
