# Vulkan for the 3D view (started turn 278)

The user's direction (turn 278): **move the fork's own shader layer and the TPP camera to Vulkan; the top-down view
stays as it is.** This file is the plan and the record of what is done.

## What moves and what stays

| layer | owner | renderer |
|---|---|---|
| game frame, tiles, sprites, HUD, window | upstream port (`port/renderer/gl_renderer.cpp`) | OpenGL, unchanged |
| top-down game view | upstream + the shared lighting core | OpenGL, unchanged |
| 3D view (TPP camera): sky, world, models, sprites, shadow maps, post | fork (`port/3D/`) | **Vulkan** (`port/3D/vk3d.cpp`) |

The 2D frame is the game's own drawing and it is what the top-down view *is*, so it stays on GL. The 3D view is this
fork's own layer: it renders into an off-screen image of its own and that image is composited into the game's frame
(under the HUD), exactly where the GL 3D pass renders today. That is the seam: one place (`pass3d.cpp`) hands the 3D
frame to the GL frame.

## Design

* **No window surface.** Vulkan renders off-screen; the GL renderer keeps the window, the 2D view and the HUD. No
  swapchain, no present queue, no `SDL_Vulkan_CreateSurface`: the platform-dependent part is only the hand-off of
  the finished 3D image (below), not the presentation.
* **No Vulkan link dependency.** The entry points come through SDL (`SDL_Vulkan_LoadLibrary`,
  `SDL_Vulkan_GetVkGetInstanceProcAddr`) into a function table (`Funcs` in `vk3d.cpp`), the same way the GL side
  loads GL. Windows, Linux and Android build without an import library, and a machine without a Vulkan driver keeps
  the GL path (`Init()` fails with a line in the log; nothing else changes).
* **Shaders are GLSL files** in `port/3D/vulkan3d/*.glsl`, compiled to SPIR-V at build time (`glslc`, else
  `glslangValidator`) and embedded in the binary (`tools/vulkan/spv-to-header.cmake` → `reg2_vk3d/vk3d_shaders.hpp`).
  Nothing can go missing next to the executable or inside an APK. Build prerequisites: the Khronos headers (the
  system's, the NDK's for Android, or `build/tools/vulkan-headers`, which `port/cmake3d.cmake` stages from the NDK
  when it has to) and a shader compiler. Without either, `REG2_VK3D` is not defined and the tree builds the GL path
  alone — `frame3d.cpp`'s call site is behind that macro.
* **The clip Y is negated in every Vulkan vertex shader** (`gl_Position.y = -y`). Vulkan's framebuffer origin is
  the top-left corner, so clip +Y is the *bottom* of the picture where GL puts it at the top. The port's camera maths
  (`kCameraGlsl`/`ProjWorld`, the world's own matrices) is the GL one and stays that way; the flip is the last line
  of each vertex shader, which leaves `vUv` with its GL meaning (y = 1 at the top) and makes the rendered picture the
  GL picture row for row, so a readback is top-down (`SavePng(..., flip=false)`). The sky had this as a double
  inversion (unflipped clip + `flip=true` in the writer) until the turn 279 audit; `sky.vert.glsl` is the reference.
* **One push-constant block per program** where it fits (the sky: 30 floats + 2 ints = 128 bytes, the guaranteed
  size). What does not fit (the camera and lighting tables) goes to descriptor-set uniform buffers, std140, filled
  from the same CPU structures the GL path uploads — the blocks of turn 276 (`DynLights`, `LampSlots`) are already
  std140 and move over as they are.
* **Hand-off to the GL frame.** Stage 0–4: the Vulkan image is copied to a host buffer and uploaded into a GL
  texture (`glTexSubImage2D`) that the composite samples. Simple, portable, and at the render scale of turn 277 a
  phone copies ~1.5 MB a frame. Stage 5: zero-copy — the image is created exportable and imported into GL
  (`VK_KHR_external_memory_fd` + `GL_EXT_memory_object_fd` on Linux, `AHardwareBuffer` + EGL image on Android, NT
  handle on Windows), with the read-back kept as the fallback when the driver lacks the extension.
* **What Vulkan does and does not buy.** It does not make a 25-tap shadow or a 120-noise cloud march cheaper: the
  fill-rate budget of turn 277 (`REG2_3D_RENDERSCALE`, shadow map sizes, PCF radius, cloud shadow, sky march, post,
  reflection) is what decides the frame cost and stays in force. What it buys: explicit render passes and load/store
  ops (no driver guesswork around the 3D target), no GLES uniform-vector limits (the whole reason the phone could
  not link the 3D shaders before turn 276), one descriptor per pass instead of hundreds of `glUniform` calls, and a
  base for the things GLES cannot do — compute-based light culling, clustered lights, occlusion culling.

## Stages

| stage | content | state |
|---|---|---|
| V0 | instance/device/queue, SPIR-V build + embed, off-screen colour target, the sky pipeline, read-back, the `vksky` test command | **done (turn 278)** |
| V1 | the world pass: batches as `VkBuffer`s, the world shader in Vulkan flavour (`kCameraGlsl` + core + lighting tables), the camera/light uniform buffers | **done (turn 280)** — `vkworld` / `glworld` |
| V2 | the model pass: the GLB meshes and instances, skinning (`uBones`), materials, sprites | **done (turns 283–284)**: the model program's meshes and the sprite program's quads (cards, flames, effects), both captured from the GL draw loop; the models as shadow casters remain (V3) |
| V3 | the depth passes: sun far/near maps and the lamp shadow atlas | **done (turns 282 + 285)** — the world (turn 282) and the models + sprite cards (turn 285) as casters |
| V4 | post pass + composite into the GL frame; `REG2_3D_VULKAN=1` chooses the backend per pass, GL stays the fallback | |
| V5 | zero-copy hand-off, then Vulkan by default on all three platforms | |

Each stage keeps the game playable: the GL path is untouched until a stage is verified, and the Vulkan path is a
switch until V4/V5.

## V0 — what turn 278 ships

* `port/3D/vk3d.hpp/.cpp`: `Init()` (SDL's loader → instance → the first physical device with a graphics queue →
  logical device + one queue + command pool), `CreateImage`/`CreateReadback`/`ShaderModule` helpers, and `SkyShot`:
  the sky rendered into a `VK_FORMAT_R8G8B8A8_UNORM` image through a single render pass and one graphics pipeline
  (no vertex buffer — one triangle from `gl_VertexIndex`, as the GL sky), read back and written as a PNG.
* `port/3D/vulkan3d/sky.vert.glsl`, `sky.frag.glsl`: the GL sky (pass3d.cpp `kSkyVS`/`kSkyFS`) with the camera and
  sky values in a push-constant block (`float k[30]` + `steps` + `octs`; the fragment body is unchanged, the
  `#define uTop …` aliases name the block members as the GLSL did).
* `pass3d.cpp`: the API command **`vksky <file.png>`** (also in REFERENCE-3D.md, Test API) renders the next 3D sky with the same
  camera and the same values the GL sky draw is handed — the two pictures are meant to be compared.
* Build: `port/cmake3d.cmake` finds the headers and the shader compiler, adds `vk3d.cpp`, compiles the shaders and
  generates the embed header. Windows (`llvm-mingw`) and both Android APKs build with it.

Verified on this machine (RX 9070 XT, RADV 1.4.363 vs the game's GLES 3.2 path through Mesa): night TPP at (100,240),
`pitch 0.55` (looking up into the sky), `REG2_3D_NOPOST=1`, 2560x1440 — the plain sky band of the GL screenshot and
of the Vulkan sky agree to a mean absolute difference of **0.55/255** (the means per channel within 1.1), the
remaining pixels being cloud drift between the two frames (the cloud clock advances) and the building silhouettes
that only the GL frame has: the Vulkan path renders the same sky with the same numbers.

## V1 — what turn 280 ships

The first half of task 0 and the whole world pass, verified against the GL 3D target with the `vkworld` / `glworld`
commands.

### Task 0, part 1 — the shared GLSL lives in `port/3D/shader/`

The shared text moved out of the C++ string literals into files both compilers read:

| file | content | used by |
|---|---|---|
| `shader/core.glsl` | the lighting core: `SceneLightContribution`, `SceneSpecular`, `SceneSpecularMap`, `SceneWater`, `SceneFog`, the shadow taps, the cloud layer, the lamp slots (`LampSlots` block) | GL top-down scene shader, GL world/models/tdsprites, Vulkan world |
| `shader/camera.glsl` | `ProjectWorld` | GL vertex shaders, Vulkan world |
| `shader/light.glsl` | `ProjectLamp`, `ProjectLight` | GL vertex shaders, Vulkan world (and its depth variant when V3 arrives) |
| `shader/lighting.glsl` | `kMaxDynLights`/`kDynGroups`, the `DynLights` block, `Shade`, `FogAndFade` | GL world/models, Vulkan world |
| `shader/world_vert_main.glsl` | the world vertex `main` | GL `render3d/world` (`kVS`), Vulkan `world.vert.glsl` |
| `shader/world_frag_main.glsl` | the world fragment `main` (with the `REG2_3D_*VIEW` debug branches) | GL `render3d/world` (`kFS`), Vulkan `world.frag.glsl` |

* The GL path embeds the files as strings through `tools/vulkan/text-to-header.cmake` →
  `${CMAKE_BINARY_DIR}/reg2_shaders/reg2_shaders_text.hpp` (`namespace PortShaderText`, one `char[]` per file); the
  shader-construction code in `scene_shader.cpp`, `shader_common.cpp` and `world3d.cpp` stays as it was — the
  `SCENE_CORE`/`CAMERA_GLSL`/`LIGHT_GLSL`/`LIGHTING_GLSL` markers and the `WithCore` substitutions are unchanged.
  `PortPass3D::LightingGlsl()` now prepends the `SCENE_CORE` marker itself (the shared `lighting.glsl` has none, so the
  Vulkan fragment stage can include the core and the lighting files side by side).
* The uniform declarations in the shared files sit inside `#ifndef REG2_VK_UNIFORMS … #endif`. The GL path leaves the
  macro undefined and gets the plain uniforms it always had. The Vulkan shaders define it, declare their own
  `WorldFrame` std140 block (`vulkan3d/world_frame.glsl`) and alias every uniform name to a block member with `#define`
  (members carry an `m` prefix and the block instance is `wf`, because `f` is also a local variable inside
  `ShadowLampSlot`).
* The two std140 blocks are shared as they are: `REG2_LAMP_BLOCK_LAYOUT` / `REG2_DYN_BLOCK_LAYOUT` default to
  `layout(std140)` for GL and are `layout(set = 0, binding = 8/7, std140)` on Vulkan; `REG2_DYN_LIGHT_COUNT` is 256
  (the Vulkan desktop count), `REG2_PCF_RADIUS` 2 and `REG2_CLOUD_SHADOW` 1 are the constants the SPIR-V module is
  compiled with (the GL path still substitutes the device values at run time).
* The world vertex body ends with `REG2_CLIP_FIX`: empty on GL, and on Vulkan
  `gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5; gl_Position.y = -gl_Position.y;` — the GL clip volume's
  depth range `[-w, w]` remapped to Vulkan's `[0, w]` plus the clip-Y convention of *Design*.
* Build: `port/cmake3d.cmake` generates the text header unconditionally (the GL path needs it even without Vulkan) and
  compiles `vulkan3d/world.vert.glsl` / `world.frag.glsl` next to the sky, with `-I port/3D` and every shared file
  as a dependency (plus `vulkan3d/world_frame.glsl`, which is not in `port/3D/shader` — its dependency had to be
  added explicitly after a rename of its block instance went unnoticed by the build).

**Task 0 completed in turn 281.** The rest of the GL 3D programs moved out of the C++ literals into the same
folder: `models.vert.glsl` / `models.frag.glsl`, `models_sprite.vert.glsl` / `models_sprite.frag.glsl`,
`sky.vert.glsl` / `sky.frag.glsl`, `post.frag.glsl`, `present.vert.glsl` / `present.frag.glsl`,
`tdsprites.vert.glsl` / `tdsprites.frag.glsl` and `world_depth.vert.glsl` / `world_depth.frag.glsl`. The GL sources
only hold the generated-text pointers now (`PortShaderText::kModelsVert` …), the marker composition is unchanged; the
only program still built from an inline string is the debug overlay (`world3d.cpp` `BuildDebugProgram`, two lines).
The Vulkan sky pipeline is the first consumer of the moved sky file: `vulkan3d/sky.vert.glsl` and
`vulkan3d/sky.frag.glsl` are now thin wrappers (`#define REG2_VERTEX_INDEX gl_VertexIndex`, `REG2_CLIP_Y_FLIP`,
`REG2_SKY_STEPS pc.steps`, `REG2_SKY_OCT pc.octs`, `REG2_SKY_FRAGCOORD` for the bottom-up dither coordinate and the
uniform aliases over `SkyConstants`) that `#include "shader/sky.vert.glsl"` / `"shader/sky.frag.glsl"` — the copy
of the sky body is gone (audit item 9 closed for the sky). The model, sprite, tdsprites, depth and post/present files
still carry their GL uniform declarations and markers; each gets its `#ifndef REG2_VK_UNIFORMS` wrapper and Vulkan
preamble with the stage that moves it (V2/V3/V4).

### The world pass (V1)

* **Values.** `PortPass3D::FillFrameValues` computes the per-frame numbers once; `UploadLight` pushes them through
  `glUniform` and `GetWorldFrameValues` (new in `pass3d.hpp`) packs the same numbers into the 23 rows of the
  `WorldFrame` block in the order `vulkan3d/world_frame.glsl` declares:
  eye/near, right/tanHalf, up/aspect, fwd/far, sunDir/sunStrength, sunColour/shadeLo, ambient/night, sky/fog,
  modern/shadowSoft/cloudTime/cloudCover, lightRight/extent, lightUp/shadowTexel, lightFwd, lightCentre/nearExtent,
  lightDepth+nearDepth, shadowNearTexel/reflectionClip/flags, lampPos/lampPass, lampRight, lampUp,
  lampFwd/lampShadowTexel, lampNearFar/lampTan, screenSize/waterTime, flatColour, cutView/posView/shadowView/lampShadowView.
  The two light tables are exposed as `DynLightTable` / `LampSlotTable` (the exact std140 bytes the GL blocks hold).
  `REG2_3D_NOSHADOWMAPS=1` forces the three shadow texel sizes to 0 (a measurement switch: V1 has no depth maps; V3
  removes the need).
* **Geometry.** `port/3D/world3d.cpp` keeps the CPU copy of the batches and the tile pixels when the run starts with
  `REG2_3D_VULKAN=1` (`sBatchVerts` — already the pick path's 26 MB copy — and the tile pixel arrays) and exposes
  `VulkanBatchCount/VulkanBatchAt`, `VulkanTileCount/VulkanTileAt`, `VulkanGround` (the fallback floor) and
  `VulkanOcean` (the sea ring). `vk3d.cpp`'s `WorldShot` uploads one vertex buffer for the visible draws and one
  texture per tile with a blit-built mip chain (mag NEAREST / min LINEAR / mip LINEAR / repeat, the GL sampler's
  settings), draws the sky first with the existing sky pipeline (push-constant block unchanged, see below) and then the
  world: ground, ocean, then every batch the same 8-corner box test as `PortWorld3D::Draw` keeps, in the same order.
  Two pipelines share the world layout: opaque, and cut-out with static `depthBiasConstantFactor = -2`,
  `depthBiasSlopeFactor = -1` (the GL `glPolygonOffset(-1, -2)`).
* **Descriptors.** Set 0: binding 0 = `WorldFrame` UBO, 1 = `uTile` (a descriptor set per tile, plus one sampling a
  dummy 1x1 texture), 2 = `uShadowMap`, 3 = `uShadowNearMap`, 4 = `uLampShadowMap`, 5 = `uWaterSpecMap`
  (`PortScene::WaterSpecularPixels`, the same generator the GL texture uses), 6 = `uReflectionTex` (all four dummies in
  V1), 7 = `DynLights`, 8 = `LampSlots`. Push constants (vertex + fragment): `alphaTest`, `water`, `flatShade`,
  `shadowPass` (always 0 in V1).
* **Commands.** `vkworld <png>` renders the Vulkan world pass from the next frame's camera, sky and lighting;
  `glworld <png>` dumps the GL 3D colour target right after the world draw (`PortPass3D::PumpWorldShots`, called from
  `frame3d.cpp` between the world and the models). `vkworld` answers `err` when the build has no Vulkan backend.
* **Sky dither and `gl_FragCoord`.** Vulkan's `gl_FragCoord` is top-down; GL's is bottom-up, and the sky's cloud march
  dither hashes `gl_FragCoord`. The push block's last float (`k[29]`, formerly the hole-debug flag) now carries the
  target's pixel height (negative when `REG2_3D_HOLEVIEW` is on), and `sky.frag.glsl` rebuilds the GL coordinate
  `vec2(gl_FragCoord.x, height - gl_FragCoord.y)` before hashing.
* **Bugs found while verifying.** (1) `uNearFar` was aliased to `(wf.mEyeNearFar.zw)` — the near plane is in row 0's
  `w`, the far plane in row 3's `w`, so `.zw` was `(eye.z, near)`: the world was drawn with a broken projection and
  everything beyond a few cells disappeared. Fixed with `vec2(wf.mEyeNearFar.w, wf.mFwdFar.w)`. (2) The CMake shader
  dependency list did not name `vulkan3d/world_frame.glsl`, so a `#define` change in it did not rebuild the SPIR-V.
  (3) `flat` as a push-constant member is a GLSL keyword — renamed `flatShade`. (4) The `WorldFrame` block instance
  renamed `f` → `wf` because `ShadowLampSlot` has a local `vec3 f`.

### Verification (turn 280, Linux, RX 9070 XT RADV, 2560x1440)

Run: `REG2_3D_VULKAN=1 REG2_3D_NOSHADOWMAPS=1 REG2_3D_NOWATERREFLECT=1 REG2_3D_NOPOST=1`, TPP at (100,240), `hour 12`,
`yaw 0`, `pitch 0.15`, `dist 8`. `glworld` dumps the GL 3D target after the world draw, `vkworld` the Vulkan world pass.

* Overall mean absolute difference **0.85/255** (1.08 % of pixels above 24/255, all of them in the sky clouds).
* World geometry: mean **0.002/255** on the walls, concrete, poster and ground regions (0.007 on the chain-link fence);
  the cut-out edges differ on **20 pixels** of the near fence (coplanar depth-bias tie broken the other way).
* Clear-sky pixels: mean **0.0026/255** — the gradient, sun and fog are the GL picture.
* Cloud pixels: mean absolute **3.5/255** (signed mean ~+1.9 on clouds, 0 on clear sky). The cloud noise field uses
  `fract(sin(dot(...)) * 43758.5453)` with arguments in the hundreds; the GL (Mesa GLSL) and SPIR-V compilers round
  `sin` differently at that magnitude, so the noise lattice is not bit-identical. Deterministic and visually identical
  (the clouds are in the same places, lit the same way); not a bug in the pass.
* Repeatability: two `vkworld` shots differ by 0.095/255; two `glworld` shots by 0.05/255 — the dither fix made the
  Vulkan sky stable frame to frame. `REG2_3D_VKNOCULL=1` (all 9061 batches drawn instead of 73) produces the same
  picture, so the culling matches the GL test.
* `vksky` still works after `MakeSkyPush` was shared with the world pass; `glworld`/`vkworld` answered in three frames.
* Windows (`llvm-mingw`) and the Android APKs rebuilt green; the Android build has `REG2_VK3D` with the world shaders
  embedded (the world pass is not run on the phone yet — `REG2_3D_VULKAN` is the switch).

## V3 — what turn 282 ships (the shadow depth passes, world casters only)

V3 came before V2 because a depth pass needs no fragment lighting: the same world shaders draw the shadow maps with
the push flag `shadowPass` (`1` = sun `ProjectLight`, `2` = lamp `ProjectLamp`), and only the world casts (the model
meshes join the passes with V2).

* **Maps from the frame rows.** `WorldShot` decides each map from the texel size the GL path samples by: `row10[3]`
  → far size (8192), `row14[0]` → near size (8192), `row18[3]` → lamp tile (1024, 4x4 atlas). A zero leaves that map
  unbuilt (`REG2_3D_NOSHADOWMAPS`). New objects in `WorldObjects`: D32 images/views for the three maps, a depth-only
  render pass (clear 1.0, store, final DEPTH_STENCIL_ATTACHMENT_OPTIMAL), the framebuffers, `mShadowSampler`
  (nearest/clamp) and `mShadowSetLayout`/`mShadowLayout` — the colour set layout with binding 0 as a *dynamic*
  uniform buffer.
* **One frame slice per pass.** The 23-row `WorldFrame` block is copied once per pass into a buffer with a 512-byte
  stride: far = the frame itself; near = the frame with `row9[3] = row12[3]` (extent 32) and `row13[0..1] =
  row13[2..3]` (depth ±52); lamp slot = the frame with rows 15..19 = shadow position, right/up/fwd, near/far/tan
  from the `LampSlotTable` bytes. The depth pass binds the set with a dynamic offset selecting the slice.
* **Pipelines.** `BuildWorldPipeline(renderPass, layout, vert, frag, cutOut, depthOnly, lampBias)`: `depthOnly` drops
  the colour attachment; `lampBias` turns the GL lamp pass's `glPolygonOffset(2, 2)` into the static Vulkan bias
  (the sun passes have none). The cut-out alpha test still runs through the tile texture, so fences cast through
  their openings.
* **Casters and draws.** All batches are uploaded to the vertex buffer once (the colour pass keeps its 8-corner view
  test and the fallback floor/ocean draws). The sun maps cull like the GL depth branch — nearest point of the batch's
  box to the light centre within extent + 8 cells; the lamp pass draws every batch. After the depth passes a barrier
  moves the maps to SHADER_READ_ONLY_OPTIMAL and the colour pass binds them at 2..4 with the nearest sampler.
* **Clip Y in a depth map.** `REG2_CLIP_FIX` (in `vulkan3d/world.vert.glsl`) negates the clip Y only for the view
  pass (`uShadowPass < 0.5`); a depth pass keeps GL's Y and only remaps Z to `[0, w]`. `ShadowCoordAt` /
  `ProjectLamp` address the map rows the way GL's framebuffer does, so a Y-flipped depth map was stored mirrored
  against the uv that samples it (first run: the far tower shaded in Vulkan, lit in GL). With GL's Y the stored
  depth lands on the sampled rows; the colour picture is unchanged. `models.vert.glsl` and `models_sprite.vert.glsl`
  follow the same rule, as their casters go into the same maps.
* **Comparison.** `REG2_3D_NOMODELSHADOW=1` makes the GL far/near/lamp depth passes skip the three
  `PortModels3DDraw::Draw` calls, so both backends' maps hold world casters only; `PumpWorldShots` no longer zeroes
  the shadow texel rows. A log line: `[vk3d] world shadows: far …, near …, lamp … (… active slots), … passes`.

### Verification (turn 282, Linux RX 9070 XT RADV, 2560x1440)

Run: `REG2_3D_VULKAN=1 REG2_3D_NOMODELSHADOW=1 REG2_3D_NOWATERREFLECT=1 REG2_3D_NOPOST=1` (shadow maps ON), TPP
`pitch 0.15` `dist 8`:

* Sun maps only (day), (100,240): hour 12 — mean absolute **0.147/255**, 0.33 % of pixels above 8/255; hour 17.5 —
  **0.150/255** (0.31 %). The remaining pixels are the cloud-hash rounding (as in V1) and cut-out edge pixels.
* Night (hour 22): (100,240) — **0.040/255**; (84.5,243.4) with all **16 lamp slots active** (18 depth passes) —
  **0.48/255**, 1.54 % above 8/255, all on lamp shadow edges: a blurred map of the backends' shadow-on-minus-off
  difference aligns at offset (0,0) and differs by less than a texel of edge (GL DEPTH24 + `glPolygonOffset(2,2)`
  against D32 + the static bias). Shadow-on vs shadow-off changes 3.5 % (GL) / 2.7 % (Vulkan) of the pixels there.
* Shadow-less reference (`REG2_3D_NOSHADOWMAPS=1`): 0.17/255 — the same as V1's world pass.
* Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## V2 part 1 — what turn 283 ships (the model meshes)

The model pass is the largest GL program of the 3D layer (~50 uniforms per draw, computed by the material analysis
in `models3d_draw.cpp`). The Vulkan pass does **not** recompute any of it: it **captures** what the GL draw loop
already has at each `glDrawElements` and re-renders the same meshes with the same shared GLSL.

* **Capture (`port/3D/vk_models.cpp/.hpp`).** With a `vkmodels` request pending, the next frame's model draw loop
  snapshots every draw (in the colour pass only): `{model, mesh, indexCount}`, the model program's own uniform values
  — read back with `glGetUniformfv` (new entry in `glFuncs`, the bone array read per element: the GLES path returns
  only part of a matrix array from the array's own location) — and the texture ids bound on the model's five units
  (0 sheet/plan sprite, 2 rim, 3 end, 10 class map, 11 detail), looked up in a texture registry filled with the exact
  pixels the GL path uploaded (`RegisterTexture` in `UploadSpriteTextures`, `Ensure` for the sheets and the detail
  texture; `tex_rgba.cpp` keeps the decoded pixels now).
* **Shaders.** `shader/models.vert.glsl` / `models.frag.glsl` keep one body for both compilers: the GL declarations
  sit under `#ifndef REG2_VK_UNIFORMS`, the Vulkan branch gives the inputs/outputs their `layout(location = …)` and
  the markers become `#include`s (`camera.glsl`, `light.glsl`, `core.glsl`, `lighting.glsl`), and the vertex body ends
  with the clip fix. New `vulkan3d/model.vert.glsl` / `model.frag.glsl` include `world_frame.glsl` (the camera, sun
  and shadow uniforms as before), a new `vulkan3d/model_frame.glsl` (`ModelFrame` block: 19 vec4 rows + `mat4
  mBones[32]` + `mat4 mAttachMatrix`, every model uniform aliased by `#define`), the model samplers at bindings
  1 (sheet/plan), 9..12 (rim/end/class/detail) and the world's shadow maps at 2..4, water spec at 5 and the light
  tables at 7/8.
* **The pass (`vk3d.cpp` `WorldShot`, `params.mWithModels`).** A model set layout (binding 13 a dynamic uniform
  buffer) and pipeline (`BuildModelPipeline`: 16-float vertex format, culling off, depth test LESS + write, blend
  SRC_ALPHA/ONE_MINUS_SRC_ALPHA like the GL colour pass); the meshes come from the retained `PortModels3D::Get`
  data (the same conversion `BuildModel` does), one vertex/index buffer for the whole pass (deduplicated per
  `(model, mesh)`), one 512-byte-strided slice of the `ModelFrame` buffer per draw, one descriptor set per distinct
  five-texture tuple (pool shared with the world/shadow sets). The model draws are recorded after the world draws in
  the colour render pass, in the captured order.
* **Commands.** `vkmodels <png>` (world + models) and `glmodels <png>` (the GL target after the model draw), both in
  REFERENCE-3D.md (Test API); `REG2_3D_MODELSHOTDBG=1` logs the capture size.
* **Not yet in V2:** the sprite program's billboards (the game's own sprites, the plan sprite stand-ins, flames and
  effect quads — the `sSpriteProgram` draws at the end of `PortModels3DDraw::Draw`), the reflection/plan textures in
  the water mirror, and the models as shadow casters (V3 follow-up).

### Verification (turn 283, Linux RX 9070 XT RADV, 2560x1440)

Run: `REG2_3D_VULKAN=1 REG2_3D_NOMODELSHADOW=1 REG2_3D_NOWATERREFLECT=1 REG2_3D_NOPOST=1`, TPP at (44.5,102):

* `glmodels` vs `vkmodels`: the player's pedestrian (99 draws, skinned) — mean absolute **0.25/255**, 0.71 % of
  pixels above 8/255; consecutive frames of the same backend differ by 0.28–0.47 mean (the idle animation moves the
  arms between two captures), so the residue is the animation plus the still-GL sprite cards. A car (`TESTCAR 1`):
  **0.11/255** (0.23 %); the bubble car (46): **0.36/255** (the missing part is the sprite card, see below); night
  (hour 22, 16 lamp slots): **0.09/255** (0.54 %).
* `glworld` vs `vkworld` unchanged: **0.03/255** (models off in that shot).
* The one visible difference is a green tree *sprite card* in the alley: the model program is ported, the sprite
  program's quad pass is V2 part 2.
* Bugs found bringing it up: model textures were uploaded to the command buffer only after the first run (their
  images stayed UNDEFINED, the shader discarded everything — no model appeared); the bone array readback returned
  partial data (per-element `glGetUniformfv` fixed the skinned bodies).
* Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## V2 part 2 — what turn 284 ships (the sprite program's quads)

The second half of V2: the sprite program (`shader/models_sprite.*.glsl`, `sSpriteProgram` in `models3d_draw.cpp`)
draws one quad per instance — the game's own sprite cards (posters, lamps, pick-ups, the sprite stand-ins for
models), the flamethrower's flame particles and the port's soft effect quads. Like the models they are captured at
their `glDrawArrays`, in the order the GL frame draws them.

* **Capture (`vk_models.cpp`).** New `SpriteDraw`: `{texture, centre, size, angle, flat, emissive, soft, tint[4],
  blend, depthWrite, depthTest}`. Every captured draw — model and sprite — gets a `mSeq` from one counter, so the
  Vulkan recording merges the two lists into the GL draw order: sprite cards → models → flames → effect quads.
  Effect textures (`sEffectTex`, the six procedural 64×64 quads) are registered in `EnsureEffectTextures` with a new
  filter mode `kLinear` (linear min/mag, no mips) and upload as single-level images.
* **Shaders.** `shader/models_sprite.vert.glsl` / `.frag.glsl` are dual-compiler like the model program: GL
  declarations under `#ifndef REG2_VK_UNIFORMS`, the Vulkan branch gives `aCorner`/`aUv` and the outs their
  `layout(location = …)`, the markers become `#include`s and the vertex body ends with the clip fix. New
  `vulkan3d/sprite.vert.glsl` / `sprite.frag.glsl` include `world_frame.glsl` and a new `vulkan3d/sprite_frame.glsl`
  (`SpriteFrame` block: 4 rows — centre + flat, size + angle + shadow pass, tint rgba, emissive + soft). The
  fragment declares the shared core's samplers at 2..6 (the sun maps are real, the rest dummy) and the quad's
  texture is binding 1; `port/cmake3d.cmake` compiles and embeds `SpriteVert`/`SpriteFrag`.
* **The pass (`vk3d.cpp`).** `BuildSpritePipeline` with the model set layout: one pipeline per blend/depth state the
  GL loop sets (alpha cards with depth write, alpha effects with and without the depth test, additive flames and
  additive effect quads with and without the depth test — five in all). The quad is the GL path's own 6-vertex
  buffer; every draw gets a 512-byte slice of a `SpriteFrame` buffer and every distinct texture a descriptor set.
  A single merged pass loop records models (`vkCmdDrawIndexed`) and sprites (`vkCmdDraw` 6) by `mSeq`, rebinding the
  pipeline and vertex buffer only when they change.

### Verification (turn 284, Linux RX 9070 XT RADV, 2560x1440)

Run: `REG2_3D_VULKAN=1 REG2_3D_NOMODELSHADOW=1 REG2_3D_NOWATERREFLECT=1 REG2_3D_NOPOST=1`, TPP at (44.5,102):

* `glmodels` vs `vkmodels`: player's pedestrian + the tree sprite card + the village props — **0.19/255** mean,
  0.44 % of pixels above 8; `TESTCAR 1` **0.13/255**; bubble (46) **0.064/255**; night (hour 22, 16 lamp slots)
  **0.017–0.034/255**. The sprites' capture fixed the green tree card the part-1 shots were missing (bubble went
  from 0.36 to 0.064).
* `REG2_3D_TESTFX=1` (the six sample effect quads: smoke, fire, spark, water, flash, casing): **0.083/255**, 0.24 %
  above 8 — the soft additive/alpha quads, their tints and textures match.
* `glworld` vs `vkworld` unchanged: **0.028/255**.
* Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## V3 follow-up — what turn 285 ships (the models and sprites as casters)

The V3 depth passes of turn 282 drew only the world batches. The GL depth passes also draw the models and the sprite
cards (the GL depth pass's own instance set — every caster within the shadow box/lamp pool, not only what the camera
sees — with the depth-pass uniform values). This turn captures those draws and replays them into the Vulkan shadow
maps.

* **Capture (`vk_models.cpp`, `models3d_draw.cpp`).** `Draw` and `SpriteDraw` carry `mPass`: -1 the colour pass, 0
  the far sun map, 1 the near sun map, 2 + slot a lamp tile (`CurrentLightPass` reads `PortPass3D::ShadowPass` /
  `ShadowNearPass` / `LampShadowPass` / `LampShadowPassSlot`). The capture is armed at the top of the 3D frame
  (`frame3d.cpp` → `PortPass3D::BeginModelCapture`, before the shadow passes) so it holds the depth passes' casters
  and then the colour pass; a capture frame forces the far-map and lamp-tile caches to redraw
  (`PortPass3D::ModelCaptureArmed`). The model depth-pass block already carries the GL values the depth pass sets
  (`uShadowPass` 1/2, `uShadowPush` for glass, `uFade` for the fade dither). `vk_models` keeps the colour lists
  (`DrawCount`/`GetDraw`, `SpriteDrawCount`/`GetSpriteDraw`) apart from the caster lists
  (`CasterDrawCount`/`GetCasterDraw`, `CasterSpriteDrawCount`/`GetCasterSpriteDraw`).
* **The pass (`vk3d.cpp`).** `BuildModelPipeline`/`BuildSpritePipeline` gained `depthOnly` (no colour attachment) and
  the model pipeline a `lampBias` option (the lamp pass's `glPolygonOffset(2, 2)`); new pipelines:
  `mCasterModelSunPipeline` (far and near maps), `mCasterModelLampPipeline`, `mCasterSpritePipeline`. Caster
  geometry/blocks/textures go into their own buffers (`mCasterModel*`, `mCasterSprite*`); the depth-pass fragment
  only samples binding 1 (the foliage cut-out / sprite silhouette), so a caster descriptor set is one per distinct
  sheet texture. In each shadow pass the world batches are followed by `recordCasters(pass)`: the sprite cards first,
  then the models, as the GL depth pass draws them; `recordCasters` selects the captured draws whose `mPass` is that
  pass and binds their sets with that pass's frame slice (binding 0 is a dynamic uniform buffer in the model set layout
  too).
* **Comparison runs.** `vkmodels`/`glmodels` now compare with the shadow maps *with* casters — run **without**
  `REG2_3D_NOMODELSHADOW` (that switch still leaves both sides world-only). `vkworld`/`glworld` stay the world-only
  comparison and still need `REG2_3D_NOMODELSHADOW=1`.

### Verification (turn 285, Linux RX 9070 XT RADV, 2560x1440)

Run: `REG2_3D_VULKAN=1 REG2_3D_NOWATERREFLECT=1 REG2_3D_NOPOST=1` (no `NOMODELSHADOW`), TPP at (44.5,102), with
`REG2_3D_MODELSHOTDBG=1` showing the capture: e.g. 130 colour draws, 1135 caster models, 123 colour / 98 caster
sprites at (44.5,102) with `TESTCAR 46`.

* `glmodels` vs `vkmodels`: ped at hour 12 **0.13/255** (0.34 % > 8); bubble car (46) **0.085/255** (0.18 %);
  night hour 22 with 16 lamp slots (2391 caster models, 101 caster sprites) **0.13/255** (0.27 %); hour 15.5 with
  `TESTCAR 1` **0.17/255** (0.45 %, the residue the swaying tree card and the ped's arm animation). Consecutive
  frames of one backend differ by 0.23–0.25 mean from that animation alone.
* `REG2_3D_NOMODELSHADOW=1` still gives the earlier world-only agreement on both commands.
* Windows (`llvm-mingw`) and both Android APKs rebuilt green.

## Open questions for the next stage

* The world pass needs the same `#define`-alias approach for its ~40 uniforms: a `WorldUniforms` std140 block
  (camera, sun, ambient, the two light blocks) + push constants for the per-batch values (alpha test, water flag,
  cut-view). The GLSL body of `kFS`/`kVS` should stay shared with the GL path as long as both exist — one source,
  two compilers, which means the shared part has to live in `.glsl` files included by both (the GL path reads them
  as strings through the same generated header the SPIR-V uses).
* Shadow comparison: the depth-only passes need no fragment work at all, so they are the cheapest to port and can
  land right after V1.

## Audit of stage 0 (turn 279)

`sky.vert.glsl` and the rest of the V0 code were read against the GL implementation and against the GLES path the
game actually runs on the dev box. Findings, with what was fixed this turn:

| # | finding | verdict |
|---|---|---|
| 1 | `sky.vert.glsl` did not negate the clip Y: the Vulkan picture came out vertically mirrored and only matched the GL one because `SkyShot` wrote the PNG with `flip=true`, cancelling the mirror | **fixed**: the Y flip is in the vertex shader now, `SkyShot` writes with `flip=false`; the rule is written down in *Design* above. Re-verified: sky band mean difference 0.55/255, identical to before the change |
| 2 | `Shutdown()` left the `sTried` latch set, so a second `Init()` (an activity restart on Android, a renderer re-init) would never create a device again | **fixed**: `Shutdown()` clears `sTried`, `sQueue`, `sReady` |
| 3 | the `vksky` command is in `frame3d.cpp` (`gta2`) but the backend is compiled into `gta2gl`: in a build without Vulkan the command set a request no code would ever consume and the API client hung | **fixed**: `REG2_VK3D` is defined on both targets and the command answers `err vksky: this build has no Vulkan backend` when the backend is absent |
| 4 | `glslc` was called without `--target-env` while the `glslangValidator` fallback used `vulkan1.1`: the two fallbacks produced different SPIR-V versions | **fixed**: `glslc --target-env=vulkan1.1` |
| 5 | `SkyShot` creates its image, render pass, pipeline and readback buffer per call and returns early on failure without destroying what it made | **accepted for a test path** (it runs once per request, the process is about to own these anyway); the production path (V4) must own persistent objects and a real teardown — see the work list |
| 6 | the sky's `gl_FragCoord` jitter hash now has Vulkan's y (top-down) instead of GL's | **accepted**: it is per-pixel dithering only; the cloud shapes come from `ray`, not from the fragment position |
| 7 | the sky's cloud march counts are read from the same `SkySteps()`/`SkyOctaves()` as the GL shader (`REG2_3D_SKYSTEPS`/`SKYOCT`), but baked into the push constant block per call | **correct**, and the pump is already there: any device-sized shader value has to travel as a uniform/push constant in Vulkan (GLSL is no longer compiled per device) |
| 8 | `sky.frag.glsl` was produced by stripping the GL string literals: the comment block above the cloud march still names `REG2_SKY_STEPS`/`REG2_SKY_OCT` | cosmetic; the code uses `pc.steps`/`pc.octs` |
| 9 | the GL sky's shader source is a C++ string (`kSkyVS`/`kSkyFS`) and the Vulkan sky is a copy of it in `.glsl`: two files that can drift | **the main debt of V1**: the shared part (core, camera, lighting) must move to `.glsl` files that both compilers read (see the work list, task 0) |

Verified after the fixes: Linux release binary rebuilt, `vksky` and `shot` in the same frame at night with
`pitch 0.55`, `REG2_3D_NOPOST=1`, 2560x1440 → sky band mean absolute difference **0.55/255**, per-channel means
within 1.1/255. Windows (`llvm-mingw`) and both Android APKs were rebuilt with the backend in turn 278 and the
Windows/Android builds of this turn's edits are unchanged in shape (the edits are shared sources).

## The work list for the next session (V1–V5 in detail)

Everything below is what the next session needs to push the whole migration at once. Read the numbers as the
inventory the port has to cover, gathered from the GL code.

### Task 0 — one source for the shaders (do this first)

Today the GL programs are C++ string literals and the Vulkan sky is a `.glsl` copy. As soon as the world moves, the
same GLSL must compile two ways (GLES 300 es / GL 330 for GL, SPIR-V for Vulkan). Move the shared text into
`port/3D/shader/*.glsl` and embed it as strings for the GL path exactly the way the SPIR-V is embedded today
(`tools/vulkan/spv-to-header.cmake` has the pattern; add a text variant). The pieces, in dependency order:

* `scene_shader.cpp` `kCoreGlsl` (the shared core: ambient, lamp, specular, water, fog, sun shadow, cloud, lamp
  slots) — the largest and the one both views use;
* `shader_common.cpp` `kCameraGlsl`, `kLightGlsl`, `kLightingGlsl` (with the `REG2_DYN_LIGHT_COUNT` marker of turn
  276 and the `REG2_PCF_RADIUS` / `REG2_CLOUD_SHADOW` markers of turn 277 — they become Vulkan `const`/macro values
  from the uniform block instead);
* the per-program bodies: `world3d.cpp` `kVS`/`kFS`/`kDepthVS`/`kDepthFS`, `models3d_draw.cpp` `kVS`/`kFS`
  (`kSpriteVS`/`kSpriteFS`), `tdsprites.cpp` `kFS`, `pass3d.cpp` `kSkyVS`/`kSkyFS`/`kPostFS`/`kPresentFS`.

The Vulkan flavour then needs only a preamble per program (bindings, push-constant block, `#define` aliases like
`sky.frag.glsl` does) — not a copy of the body.

### Inventory — what the GL 3D layer consists of

**Programs (9).** `render3d/world` (+ its `world depth` pair), `render3d/models` (attributes `aPos,aNrm,aUv,aJoints,
aWeights`), `render3d/models` sprites (`kSpriteVS/kSpriteFS`), `render3d/tdsprites` (`aPos,aUv`), `render3d/debug`
(overlay lines, `aPos`), `render3d/sky` (**done**), `render3d/post`, `render3d/present`.

**Vertex formats.** world: 8 floats = pos3, nrm3, uv2 (`world3d.cpp` `Vertex`, `sBatches[i].mVbo`, one VBO per
batch). models: 16 floats = the same + joints4 + weights4 (`models3d_draw.cpp` `Vertex`, `range.mVbo`/`range.mIbo`,
uint32 indices). tdsprites: pos3, uv2.

**Render targets.** main colour `RGBA8` + depth24 at `sWidth×sHeight` (= frame × `RenderScale()`); sun far shadow
depth `ShadowSize()`; near cascade depth `NearShadowSize()`; lamp atlas `4×4` tiles of `LampShadowSize()` depth
(`LampSlotCount()` slots used per frame); water reflection colour+depth at half the main size (`ReflectionWidth()`/
`ReflectionHeight()`).

**Passes per frame** (`frame3d.cpp`, ~7580–7830): (1) far sun shadow [world+models], cached until the box moves
`ShadowSnap()` cells; (2) near cascade [world+models] every frame; (3) lamp shadow tiles [world+models] per active
slot, with a caster hash cache; (4) water reflection [world+models] from the mirrored camera; (5) the 3D frame —
`Begin()` (bind target, sky), world, models, sprites, ground/ocean/void; (6) post; (7) compose into the GL frame.

**Uniforms per program.** per frame: camera (`kCameraGlsl`), sun/ambient/weather (`kLightingGlsl` + core), the two
std140 blocks of turn 276 (`DynLights`, `LampSlots`) — these are already in the layout a Vulkan UBO wants. Per
batch (world): texture, `uAlphaTest`, `uWater`, polygon offset for cut-outs, and the camera/lighting state. Per
instance (models): ~27 values (`uColour`, `uGlow`+`uGlowColour`, `uPlanPaint`, `uDamage`, `uDent`, `uGlass`,
`uGrime`, `uCloth`, `uLampBroken`, `uSpecStrength`, `uShininess`, `uBumper`, `uMetal`, `uDoorAngle`/`uDoorHinge`/
`uDoorLift`, `uTurretAngle`/`uTurretPivot`, …) plus the vertex-stage instance values (`uOffset`, `uScale`,
`uAngle`, `uProne`, `uAttach`, `uAttachMatrix` mat4, `uTilt`, `uShadowPass`, `uShadowPush`, `uPlanSize`) and
`uBones[32]` mat4 (2 KB). One indexed draw per mesh range per instance today.

**Textures.** world: `sTextures[sBatchTexture[i]]` — one 2D texture per batch group (the tile artwork, cut-out
alpha on the same draw); models: the model's sheet plus the rim/end/class/detail maps (`uSheet`, `uRimTex`,
`uEndTex`, `uClassTex`, `uDetail`); shared: shadow map, near shadow, lamp atlas, water specular map, reflection
colour.

**GL state that has no direct Vulkan equivalent.** `glPolygonOffset(-1,-2)` for cut-out tiles (Vulkan: depth bias in
the pipeline/rasterization state, or a depth offset in the shader); `GL_LESS` depth with two-sided lighting fixed by
the shader (no culling); `glDrawArrays` with per-batch VBOs (Vulkan: `vkCmdBindVertexBuffers` per batch, or one big
vertex buffer with offsets).

### V1 — the world pass (do with task 0)

1. `vk3d`: persistent objects (device-owned buffers, the main target, samplers, descriptor pool) instead of
   `SkyShot`'s per-call objects; one `Render3D` entry point that takes the camera + sun + the light blocks.
2. Vertex/index upload the way `world3d.cpp` does it: a `VkBuffer` per batch (device-local, uploaded once — the
   batches are the baked level, they change only on a rebuild), `vkCmdBindVertexBuffers` + `vkCmdDraw` per batch,
   culling by the batch sphere before the draw (same test as today).
3. Descriptors: set 0 = frame (camera/sun/ambient UBO + `DynLights` + `LampSlots` + the tile texture), push
   constants = per-batch (`uAlphaTest`, `uWater`, depth-bias flag). Bind a texture only when it changes (as GL does).
4. Depth attachment + render pass with colour and depth (clear to the sky colour, load-op as in `Begin()`).
5. Acceptance: `vksky`-style command (`vkworld <png>`) wth the same camera, compare against the GL world-only shot
   (the `REG2_3D_NOMODELS=1` frame) — the same band/tolerance check the sky used.

### V2 — the models (and sprites)

**Done (turns 283–284)** — the model program's meshes and the sprite program's quads through a capture of the GL
draw loop (see the V2 sections above): skinned bodies, materials, plan sprite mapping, five textures per draw, one
dynamic `ModelFrame` buffer; sprite cards, flames and effect quads with their blend/depth states.
**Still to do:** the reflection image sampled in the Vulkan colour pass (the target itself renders — turn 286),
instancing/storage buffers if the per-draw UBO ever shows up in a profile.

### V3 — the depth passes

**Done** — the world (turn 282: depth-only render pass, per-pass frame slices through a dynamic uniform buffer, the
world shaders with `shadowPass` 1/2) and the models + sprite cards as casters (turn 285: the depth passes' draws
captured from the GL shadow passes and replayed into the Vulkan maps). The GL depth program
(`shader/world_depth.*.glsl`) is the only 3D GL program with no Vulkan wrapper left, and the world pass keeps using
its own vertex format directly.

### The water reflection target (turn 286)

`vkreflect <png>` renders the water mirror with `WorldShot` in `mReflectionMode`: the colour pass clears to
transparent black and skips the sky, the world draw list applies the GL reflection cull (`world3d.cpp` `Draw`'s
reflection branch: no sea ring, no alpha-tested batches, batches within `REG2_3D_REFLECTREACH` cells — 60 — of the
eye), and the models/sprites of the reflection pass are drawn from their own captured lists (`mPass == -2`). The
frame rows come from `PortPass3D::CaptureReflectionFrame` (the same 23 rows the GL reflection draw is given, mirrored
camera and clip plane included), so the shadow passes and pipelines are unchanged. Compared with
`REG2_3D_REFLECTIONSHOT`: 0.071/255 mean, 0.12 % > 8.

**Sampled by the colour pass (turn 287).** The target is persistent (`EnsureReflectTarget`, half the frame, linear
clamp, kept in `SHADER_READ_ONLY_OPTIMAL`); `WorldParams::mWithReflection` binds it at binding 6 of the world sets and
turns `uReflectionOn` (row 14.w) on. The `vkmodels` shot renders the reflection shot first (`BuildReflectionParams`
→ `WorldShot` in reflection mode, no PNG) and then the colour shot samples it. A water view changes 959k px between
reflection on and off; in one frame `vkmodels` vs `glmodels` at the sea is 1.44/255 mean, dominated by the sky's
cloud hash.

**Post pass (turn 288).** The post program (`shader/post.frag.glsl`, now dual-compiler) runs in Vulkan with
`vulkan3d/post.vert.glsl` / `post.frag.glsl` and the `PostFrame` block (`post_frame.glsl`, 14 rows from
`pass3d.cpp GetPostFrameValues` — the values `PostProcess` sends GL, with the sun's height and the up vectors turned
over, because a Vulkan image starts at its top row). `WorldParams::mWithPost` adds the pass to
`WorldShot` after the colour pass (colour + depth images to `SHADER_READ_ONLY`, a second colour target, read back
instead of the raw colour). Commands `vkpost <png>` / `glpost <png>`: 0.21–0.37/255 mean.

**Per-frame composite (turn 289).** `REG2_3D_VULKANFRAME=1` (with `REG2_3D_VULKAN=1`) renders the full Vulkan
picture every frame (`RenderFullFrame`: world + models + mirror + post) through `WorldShot`'s new pixel output and
`CompositeVulkanFrame` draws it into the game's target with the present program `Compose` uses, right after
`Compose`. The GL passes still run underneath: they feed the capture the Vulkan shot replays. Composed `shot` vs GL:
0.53/255 mean. `WorldShot` still rebuilds its objects per call, so the frame rate is the test path's.

**V5 part 1 — the static world cache (turn 290).** The tiles, the dummy texel, the water specular map and the world
vertex buffer live in `ShotWorldCache` across shots, keyed by `PortWorld3D::VulkanGeneration()` (bumped by every bake)
and the vertex count; shots borrow them and only the shot that built them uploads and frees the staging. The
per-frame path went from 259 to 646 frames in 60 s with an identical picture.

**V5 part 2 — the shadow map cache (turn 291).** `ShotShadowCache` keeps the two sun maps, the lamp atlas, the
depth-only render pass, the three framebuffers and the sampler across shots (keyed by the size triple); each shot
renders into them again. 658 frames in 60 s against 646, and 783 with `REG2_3D_NOSHADOWMAPS=1` — the passes, not the
allocation, are the cost.

**AO volumes (turn 292).** The top-down renderer's baked ambient occlusion (the ENHANCED preset) is uploaded as two
3D images so the Vulkan world pass darkens with the same texels the top-down scene shader and the GL 3D world sample
(`SceneOcclusion` in `port/3D/shader/lighting.glsl`). The source is the renderer itself: `GLRenderer::AoGeneration`
(bumped by every `SetOcclusion` bake) and `AoVolumeRead` (layer-by-layer `glReadPixels` from the bake FBO, both volumes
RGBA8 so the readback is GL/GLES-portable) → `PortPass3D::AoVolumeGeneration`/`AoVolumePixels` → `ShotAOCache` in
`vk3d.cpp` (two `VK_IMAGE_TYPE_3D` RGBA8 images, a linear/clamp sampler and a 1×1×1 zero stand-in, rebuilt only when
the generation moves, uploaded by the shot that built them). World set bindings **9** (`uAoSides`) and **10**
(`uAoUp`; `REG2_VK_AO` in `vulkan3d/world.frag.glsl`), descriptor pool samplers 12 → 16 per set, and row **23** of
`world_frame.glsl` / `GetWorldFrameValues`: `mAoGridStrength` xyz grid, w strength (0 = no AO → the shader returns 1.0
without sampling). The frame block grew to 24 rows then (26 after turn 295, 28 after turn 329: rows 26/27 are the
global ambient hemisphere, `mAmbientHemiSky` xyz sky, w weight, `mAmbientGroundPad` xyz ground bounce; `kWorldFrameRows`,
`WorldParams::mFrame`, the reflection frame rows).
Measured: `vkmodels`/`glmodels` 0.09/255 mean (0.234 % > 8), `vkpost`/`glpost` 0.081/255 (0.167 %); per-frame path 554
frames in a 30 s window against 556 with AO off (no measurable cost); the top-down picture is unchanged (0.028/255).

**Face shades (turn 295, reworked 299).** Rows **24** (`mFaceShadeA`) and **25** (`mFaceShadeB`) of `world_frame.glsl`
carry the game's eight live face-shade groups (`PortPass3D::FaceShadeGroups`); the world vertex has a fourth attribute
`aShade` (location 3: the per-face shade code from the captured draw colour, looked up in `SceneFaceShade`), and the
tile sampler follows `gl_texture_filter` (`CreateTileSampler`, `samplerAnisotropy` enabled when the device has it,
`sMaxAnisotropy` from the limits). The frame block is 28 rows (turn 329; 31 since turn 1083, the far map's light). Measured after the 299 changes: `vkmodels`/`glmodels`
**0.011/255**, `vkpost`/`glpost` 0.025.

**Next:** persistent pipelines and descriptor sets, the shadow passes rendered once per frame instead of once per
shot; then the shared-image hand-off instead of the readback (`VK_KHR_external_memory_fd` + `GL_EXT_memory_object_fd`,
Android `AHardwareBuffer`, Windows NT handle; readback fallback) and Vulkan by default with the GL 3D passes retired.

### V4 — post, composite, switches

* Post: `kPostFS` (DOF 10 taps, motion blur 6, god rays, lens flare) into the game frame — it samples the main
  colour + depth images.
* Composite: replace the readback with a shared image when the driver has the extension (Linux
  `VK_KHR_external_memory_fd` + `GL_EXT_memory_object_fd`; Android `AHardwareBuffer` + EGL image; Windows NT handle),
  keep readback + `glTexSubImage2D` as the fallback.
* `REG2_3D_VULKAN=1`: the switch that routes the passes to Vulkan; GL stays the fallback and both paths must honour
  the same environment switches (`REG2_3D_NOPOST`, `REG2_3D_NOSHADOWS`, `REG2_3D_NOWATERREFLECT`, `REG2_3D_NOMODELS`,
  `REG2_3D_RENDERSCALE`, `REG2_3D_SHADOWSIZE`…, the `REG2_3D_*DBG` logs) until V5 retires the GL 3D path.

### Things that stay GL and must keep working untouched

the 2D game frame, the HUD, the minimap, the 2D view's own scene program (it shares the core with the 3D view —
task 0 keeps that shared), `PortPass3D::SaveLogicalFrame`, the `shot` command (the composed GL frame), the pause
menu and the settings screen.

## V5 part 1 — one renderer at a time (turn 306)

`REG2_3D_VULKANFRAME=1` used to leave both renderers working: the Vulkan shot was composited over a GL 3D frame that
had just been drawn in full (world, model and sprite cards, sky, GL post, Compose) and that nothing but the capture
loop ever read. Now the GL 3D passes only walk the frame.

* `PortPass3D::VulkanOnly()` (`pass3d.cpp`/`.hpp`): the Vulkan frame path is on, the previous frame's Vulkan shot was
  valid (`sVkFrameLastOk`), and no `glworld`/`glmodels`/`glpost` debug shot is waiting (`PortTestApi::GlShotPending`).
  Sampled once at the top of the 3D frame in `frame3d.cpp` (`vkOnly`). The latch keeps the first frame on both
  renderers and hands a frame whose Vulkan shot failed back to GL. `REG2_3D_VULKANBOTH=1` restores the old mode.
* Skipped: the five `PortWorld3D::Draw` calls in the 3D frame (far and near sun shadows, lamp tiles, the water
  reflection pass, the colour pass), `PortPass3D::PostProcess` and `PortPass3D::Compose`, the five GL
  `glDrawElements`/`glDrawArrays` rasterisations inside `PortModels3DDraw::Draw` (the capture beside each one still
  runs), the sky quad and the target clear in `PortPass3D::Begin`, and the `glClear` in `BeginShadowState` (the 8192²
  far map is never sampled in this mode).
* `PostProcess` also advanced the motion blur's previous camera; skipping it left the Vulkan post pass blurring along
  a stale vector (mean 2.45/255, edges smeared). `PortPass3D::AdvancePostCamera()` now does that one piece of state
  in the `else` branch.
* Measured (RX 9070 XT RADV, 2560×1440, pose `tp 84.5 243.4 yaw 4.33 dist 4.0`, `REG2_3D_HOUR=13.5`):
  picture vs `REG2_3D_VULKANBOTH=1` **0.004/255 mean, max 1 level** (two Vulkan-only runs bit-identical);
  GL passes 8.6 → 3.8 ms a frame (far shadow 4.80 → 2.06, near 1.55 → 1.00, reflection 0.78 → 0.35, world 0.74 → 0,
  models 0.74 → 0.36, post/compose → 0), frame period 95.8 → 81–85 ms; the 2D view still 95 fps and the 2D ↔ 3D switch
  unchanged.

### What is left

`REG2_3D_VULKANFRAMEDBG=1` times each shot (`[vk3d] shot WxH … ms (build A, gpu B, readback C)`) and each step of the
build (`[vk3d]   build targets / world pipelines / model+sprite ppl / buffers / model textures / sets+textures`).

**Turn 309 took the readback out of the frame:** `CreateReadback` asked for `HOST_VISIBLE | HOST_COHERENT` (uncached
host heap here) and reading 14.7 MB of it cost 24.6–32.5 ms; it now prefers `HOST_VISIBLE | HOST_CACHED |
HOST_COHERENT` (falls back to the old pair), **2.0–2.9 ms**, and `CompositeVulkanFrame` uploads the readback straight
with `uFlipY = +1` instead of building a flipped 14.7 MB copy. One 3D frame at 2560×1440 went 81–85 → **54–57 ms**
(12 → 17–18 fps): colour shot 21.3–24.6 ms (build ~10, gpu ~10, readback 2–2.9), reflection shot ~20 ms (build ~10.6,
gpu ~9.4). The GL 3D path runs the same scene at 144 fps (6.9 ms).

**Turn 315 took the build out of the frame.** The build's cost was the captured assets, not the pipelines: every
shot re-created and re-uploaded all captured textures and re-converted every visible model mesh into one concatenated
vertex/index buffer (twice a frame: colour pass and casters). Now `EnsureModelTexture` keeps one Vulkan image per
captured texture keyed by a version on the `vk_models` registry entry, and `ShotMeshFor` keeps one vertex/index buffer
per (model, mesh) that the colour pass and the casters both bind when the draw's mesh changes. Found on the way: the
caster model group was never assigned (`casterModelGroupOfDraw` was filled, `casterModelRanges[i].mGroup` read), so
**no model caster ever reached the Vulkan shadow maps** — now 781 far + 392 near of 1173, `REG2_3D_VKCASTDBG=1` prints
the counts. Per shot: build 10.4–13.9 → 1.8–2.0 ms, colour shot 21.3–24.6 → 7.4–7.9 ms, reflection shot ~20 →
4.5–5.3 ms; frame period 54–57 → **16.5–16.8 ms (17–18 → ~60 fps)**; `vkmodels`/`glmodels` 0.270/255, all of it the
cloud band.

**Turn 317 made the shadow maps once per frame**: `PortVkModels::FrameSerial()` (bumped by `BeginFrame`) plus a key on
`ShotShadowCache` (map sizes, caster counts, world generation and the light rows 9..13 / 15..19 of every shadow slice)
let the colour shot reuse the sun far/near maps and the lamp atlas the reflection shot rendered for the same frame
(`REG2_3D_VKSHADOWEACH=1` for the A/B, 0.001/255). Colour shot gpu 5.5 → 2.3 ms; frame ~16 ms (61 fps) on an idle
machine.

**Turn 331: the shot objects persist (item 1 below), and the backend builds and runs on Windows.** Two things landed
together because the second one needed the first measured on the new host:
- *Windows*: the host had no `glslc`, so the configure printed `Vulkan 3D backend off`. A Windows-host `glslc`
  (2026.5, with `glslang.dll`/SPIRV-Tools and the mingw runtime DLLs, extracted from the msys2 packages
  `mingw-w64-x86_64-shaderc/glslang/spirv-tools/cc-libs`) is staged in `build/tools/glslc/bin`; `tools/build.sh`
  and the `windows` CMake preset put that directory on `PATH`, and `port/cmake3d.cmake` now recognises `glslc.exe`
  (the stage was inferred from a `.glsl` name only when the tool matched `glslc$`). No Vulkan SDK is needed — the entry
  points still come through SDL and nothing links a Vulkan library.
- *The cache*: `WorldShot` was split into `WorldShot` (key + epoch + entry lookup) and `WorldShotBody(..., WorldObjects&
  o, bool reuse)`. One `WorldObjects` now lives per shot configuration in `sShotEntries` (`WorldShotEntry`), keyed by
  size, post/reflection/mirror flags, whether the models are drawn, the shadow map sizes and the light table sizes.
  `reuse` skips the creation of the samplers, colour/depth/post targets, render pass, framebuffer, set/pipeline
  layouts, shader modules and every pipeline (world, sky, shadow, model, 5 sprite, 3 caster, post) and the world and
  shadow tile descriptor sets (allocated once under `mDescriptorPool`, written once: the shadow frame buffer has room
  for all eighteen passes). Per shot only the contents are re-uploaded (`EnsureBuffer` keeps the host buffers while
  they are large enough), the model/sprite/caster sets are allocated from a second
  pool (`mShotPool`) that is reset every shot, the readback buffer and command buffer are reused (reset, re-recorded)
  and the post params are memcpy'd. `ShotEpoch()` (world generation, tile count, tile filter, vertex buffer, the three
  shadow map views, the mirror view, AO generation) drops all entries when a borrowed cache was rebuilt, so an entry
  never names a destroyed view. `DestroyShotEntries()` runs in `Shutdown`.
- *Numbers on Windows (RX 9070 XT, 2560×1440, hidden API run of the test profile)*: build **35–42 → 2.1–2.7 ms** a shot;
  colour shot **47–54 → 8–11 ms** (gpu 2.3–5.5, readback 3.1); reflection shot 55 → 24–35 ms (gpu 21–33, the Windows
  driver's own cost — the RADV figure was 2–4 ms); the reported frame rate 7 → 15–17 fps. A first shot of a new
  configuration still pays the full build (~11 ms).
- *Parity on Windows*: `vkworld`/`glworld` 1.24/255 mean, `vkmodels`/`glmodels` 2.09/255 (same cloud/sprite residue as
  on Linux). One thing found on the way and left alone: `vkpost` on Windows is noise against `glpost` (mean 112 vs 53)
  — the baseline build (before the cache) produces the same picture, so it is a Windows-only problem in the V4 post
  path, not a cache regression; the Vulkan-only frame path shows it too (the composite is that post image).

**Turn 332: the lamp shadow passes cull their casters (the frame-path bottleneck after turn 331).** With the shot cache
in, the frame path's `REG2_3D_VULKANFRAMEDBG` lines showed the reflection shot at gpu 21–33 ms on Windows (vs 2–4 on
RADV) while the colour shot was 2.5–6 ms, and `REG2_3D_NOSHADOWMAPS=1` (fresh run: the switch is read once) dropped the
reflection shot to 0.4–2.8 ms — so the cost was the 18 depth passes, which the frame's first shot renders. The 16 lamp
passes drew **every** world batch (cull off in `recordShadowDraws`: ≈ 16 × 9 061 = 145k batch draws), where the GL lamp
pass culls by `LampShadowCentre()` (= the slot's own light position) and `LampShadowReach()`. The LampSlots table grew a
ninth 16-byte row array with `LampSlot::mReach` (`BuildLampSlotTable`, no shader block change — it is the last array;
the GL block stays 8 rows and binds the larger buffer fine), the Vulkan slot parse reads array 1 (own position) and
array 8 (reach), and lamp passes now call `recordShadowDraws(..., lampSlots[slot].mPos, lampSlots[slot].mReach, true)`.
**Measured**: 11 386 world batches in 18 passes instead of ~148k; reflection shot gpu 21–33 → 4.8–6.9 ms (total 24–35 →
7–10 ms); colour shot unchanged (8–9 ms); reported fps 15–17 → 19–20; `vkmodels`/`glmodels` 1.56/255; GL path
unaffected (fps 99–120, no GL errors). `REG2_3D_VULKANFRAMEDBG=1` now also prints the batches drawn across the passes.
`REG2_3D_PROF=1` on the frame path then reads: frame 50 ms = GL capture passes 30 ms (`far shadow` 10.5, `near` 5.5,
`lamp shadows` 11, `reflection` 1.5, `models` 2 — `glGetUniformfv` round trips on the AMD WGL driver, the Linux figure
was 1.75–1.9 ms for `far shadow`) + the two Vulkan shots ≈ 18 ms + the composite; that capture loop is queue item 3.

**Turn 333: the GL capture loop no longer reads the model's uniforms back from the driver (queue item 3).**
`REG2_3D_VKCAPDBG=1` (new) around `CaptureModelDraw` measured the whole capture at **27–33 ms a frame** over
2 200–2 700 draws (~12 µs a draw) on the AMD WGL driver — and that was essentially the whole `[prof] passes` figure
(28.3 ms), i.e. the model draw loop's own work was already ~0. Each captured draw called `glGetUniformfv` ~75 times
(40 scalars, 32 bone matrices, the attach matrix) plus 6 `glGetIntegerv` for the texture bindings and the active unit:
driver round trips. The model loop sets every one of those uniforms itself, so `models3d_draw.cpp` now routes all 112
model-program `glUniform*` calls through `ModelUniform1f/2f/3f/4f/Matrix4fv` wrappers that forward to GL and (with
`REG2_VK3D`) record the values into `sUniformRecord` keyed by location (bone arrays recorded per element at
`uBoneLocs[i]`, since the capture reads them one matrix at a time); the sprite program's 32 calls stay direct, and
`CaptureModelDraw`'s `read` copies the record (unset/absent location → zero, the program default the zero-filled
`glGetUniformfv` gave). **Measured**: capture **27–33 → 2.0–2.1 ms**, `[prof] passes` 28.3 → **5.0–5.6 ms**, frame
47–50 → **23–25 ms**, reported fps **18–20 → 40–43** (43 without the per-shot debug); the Vulkan shots are unchanged
(colour 9.7 ms: build 3.0, gpu 2.8, readback 3.6; reflection 8.2 ms: build 2.7, gpu 5.3); `vkmodels`/`glmodels`
**1.43/255**, `vkworld`/`glworld` 1.20/255. What is left of the capture is the 6 texture-binding queries a draw
(~2 ms a frame).

**Turn 335: the capture's texture-binding queries are gone too.** The last 6 `glGetIntegerv` + 6 `glActiveTexture`
round trips a captured draw: `models3d_draw.cpp` routes its own binds through `ModelActiveTexture` /
`ModelBindTexture`, which track the active unit and each unit's binding, and `CaptureModelDraw` reads the units it
samples (0, 2, 3, 10, 11) from the tracked array — the capture makes no GL calls at all now. Capture 2.0 → **1.0 ms**,
`[prof] passes` 5.0–5.6 → **3.2–3.7 ms**, fps 42–45 → **47–50**. The GL capture loop is down from 30 ms to ~3.5 ms.

**Turn 334–337: the shared frame on Windows, and the post pass's depth sample (the Vulkan-by-default blocker).**
- t334: `REG2_3D_GLEXT=1` probe — AMD's WGL 3.3 reports `GL_EXT_memory_object` and `GL_EXT_memory_object_win32`.
  `VK_KHR_external_memory_win32` + `vkGetMemoryWin32HandleKHR` export of the linear image's dedicated allocation as an
  opaque HANDLE; GL imports a `DuplicateHandle` copy with `glImportMemoryWin32HandleEXT`, `glMemoryObjectParameterivEXT`
  dedicated, `GL_TEXTURE_TILING_EXT` = LINEAR. Export and import work; `glTextureStorageMem2DEXT` returns
  `GL_INVALID_OPERATION` and `GL_NUM_TILING_TYPES_EXT` is **0** on this driver → the opt-in path blocks itself, the
  readback stays (3.4 ms + 14.7 MB upload).
- t335: the capture's last driver queries gone — `ModelActiveTexture` / `ModelBindTexture` in `models3d_draw.cpp`
  track the active unit and each unit's binding, `CaptureModelDraw` reads the tracked array (no GL calls in the
  capture). Capture 2.0 → 1.0 ms, `[prof] passes` 5.0 → 3.5 ms, fps 45 → 47–50.
- t336: `REG2_3D_VKPOSTFLAT=1` (colour view bound as the post's depth) gives a coherent, noise-free picture → the
  Windows `vkpost` noise is the plain `sampler2D` read of the `D32_SFLOAT` image in AMD's driver; colour sample, post
  pass, barriers and views are right (they work on RADV).
- t337: the fix is scoped: a second colour attachment (`R32_SFLOAT`, clear 1.0, `SHADER_READ_ONLY_OPTIMAL`) in the
  world render pass written with `gl_FragCoord.z` via a `REG2_OUT_COLOUR`-style macro in the shared fragment mains
  (only under `REG2_VK_UNIFORMS`), the post set's binding 1 sampling that view; pipelines keep one blend attachment.
  Then `vkpost`/`glpost` parity on Windows and **Vulkan by default**.

**Turn 340: the post pass's depth is a colour sample, and the colour image gets its SAMPLED usage (the real noise).**
- Implemented the t337 plan: the world render pass has three attachments — 0 RGBA8 colour, 1 `R32_SFLOAT` scene depth
  (clear 1.0, store, `finalLayout` `SHADER_READ_ONLY_OPTIMAL`), 2 `D32_SFLOAT` depth; `WorldObjects` keeps
  `mSceneDepth/mSceneDepthMemory/mSceneDepthView`. `REG2_OUT_COLOUR(v)` in the shared fragment mains
  (`shader/world_frag_main.glsl`, `shader/models.frag.glsl`, `shader/models_sprite.frag.glsl`) writes `oColour` and
  (Vulkan only) `oSceneDepth = vec4(gl_FragCoord.z, 0, 0, 0)` at location 1; the GL path keeps the identity macro.
  `BuildWorldPipeline`/`BuildModelPipeline`/`BuildSpritePipeline` take `colourCount` (2 world pass, 0 shadow passes),
  attachment 1 writes R only with no blend, the non-depth-writing sprite pipelines mask it off; the sky pipeline keeps
  one attachment and leaves the 1.0 clear. The post set's binding 1 is `mSceneDepthView`; the D32 image is never
  sampled and no longer created with SAMPLED.
- **The noise was not (only) the depth format**: the world colour image was created with
  `COLOR_ATTACHMENT | TRANSFER_SRC` and **no `VK_IMAGE_USAGE_SAMPLED_BIT`**. Sampling it at the post's binding 0 is
  undefined, and on AMD's Windows driver it returned a screen-space coordinate gradient (R≈v, G≈v/2, B≈u) that the
  post pass smeared into noise. Adding `VK_IMAGE_USAGE_SAMPLED_BIT` (when `mWithPost`) to the colour image is what
  made `vkpost` coherent; the R32 scene depth sampled cleanly all along once it had the flag.
- Measured on Windows 2560×1440 (hidden API run, RX 9070 XT, frame path, TPP at 44.5, 102): `vkpost`/`glpost`
  mean **2.74/255** (1.57 in a second capture) — was **105.9/255** noise; `vkworld`/`glworld` 0.28–0.33,
  `vkmodels`/`glmodels` 0.31–1.61; the composed `shot` shows the Vulkan post picture under the HUD; GL-only path
  unchanged (122–136 fps, glpost identical). Frame-path timings this session matched the HEAD baseline measured by
  stashing the change on the same (CPU-loaded) machine: build 21–26 vs 22–29 ms, fps 10–20 vs 12 — no regression.
  `REG2_3D_VKPOSTFLAT=1` still binds the colour view in place of the scene depth for the old A/B.

**Turn 341: Vulkan by default on the desktop.**
- `PortPass3D::VulkanFramePath()` ([pass3d.cpp](../port/3D/pass3d.cpp)) and `VulkanRetainOn()` (the `sVulkanData`
  CPU-copy retention, [world3d.cpp](../port/3D/world3d.cpp)) now default **on** on a desktop: both switches
  (`REG2_3D_VULKAN`, `REG2_3D_VULKANFRAME`) parse a set value as on/off (`=0` off) and fall back to the platform
  default (on for desktop builds with `REG2_VK3D`, off for Android or a build without the Vulkan backend).
  `VulkanFramePath()` also returns `PortVk3D::Init()`'s cached answer, so a machine with no Vulkan device keeps the GL
  path without paying for the capture feed the Vulkan shot replays. `REG2_3D_VULKAN=0` turns the whole Vulkan path
  off (GL passes, no CPU retention); `REG2_3D_VULKANFRAME=0` keeps the retention (`vkworld`/`vkpost` commands) with the
  GL frame. Comments in `frame3d.cpp`, `pass3d.hpp`, `world3d.hpp` and the "no retained world geometry" log updated.
- Measured on Windows 2560×1440 (hidden API run, RX 9070 XT, no `REG2_3D_VULKAN*` in the environment): the frame path
  is the one rendering — TPP `shot` = the Vulkan post picture under the HUD, `vkpost` answers without the retention
  switch, `vkpost`/`glpost` 0.64–2.83/255, TPP 18–20 fps on the CPU-loaded box (GL 93–133 fps the same hour),
  top-down view 140 fps (upstream GL, unaffected). `REG2_3D_VULKAN=0`: GL path, 93–95 fps, `vkpost` answers
  `err vkpost` (no retained geometry). `REG2_3D_VULKANFRAME=0`: GL frame 89–133 fps, `vkpost` still works.
- Left from queue item 4: the GL 3D passes retired (they still walk the world/models/sprites for the capture feed in
  Vulkan-only mode); the frame path is currently slower than the GL path on Windows (build + readback + upload).

Next after this list (turn 322, done in turn 329): **shader work — global ambient (illuminating) light**, which lives
in the shared 3D GLSL (`port/3D/shader/lighting.glsl` `Shade()`, included by the Vulkan wrappers with
`REG2_VK_UNIFORMS`), so the two backends get the same term; the frame rows it needs (`uSunColour`, `uAmbientLight`,
`uNight`, `uSkyColour`) are already in `world_frame.glsl`, and the AO volumes are bound at 9/10 for a direction-weighted
ambient. Landed in turn 329 (frame rows 26/27, `kWorldFrameRows` 28).

Where the remaining time is, in order:

1. ~~**the per-shot build**~~ — **done in turn 331** (see above): the shot objects persist keyed by configuration, the
   build is 2.1–2.7 ms on Windows and the `REG2_3D_VULKANFRAMEDBG=1` steps stay for the next measurement;
2. **the shared-image hand-off** (`VK_KHR_external_memory_fd` + `GL_EXT_memory_object_fd` on Linux,
   `AHardwareBuffer` → EGL image on Android, NT handle on Windows) — the readback (2–2.7 ms) plus the composite's
   14.7 MB `glTexSubImage2D`. Turn 321 built it end to end (`REG2_3D_VKSHARED=1`: linear exportable image, GPU copy,
   GL import — 84 vs 76 fps) but on this Mesa EGL/GLES context the imported texture samples empty, likely because the
   exported dma-buf carries no DRM modifier the EGL import can match; the next step is `eglCreateImageKHR(EGL_LINUX_DMA_BUF_EXT)`
   + `glEGLImageTargetTexture2DOES` with the queried modifier. The readback stays the shipped path;
3. ~~**the GL capture loop**~~ — **done in turn 333**: the capture was 27–33 ms a frame on Windows, almost all of it
   `glGetUniformfv` round trips; the uniforms are now recorded on the CPU by the model loop's own setters
   (`ModelUniform*` wrappers), capture 2.0–2.1 ms, `[prof] passes` 28.3 → 5.0–5.6 ms, frame 47–50 → 23–25 ms, fps
   18–20 → 40–43. Left in the capture: the 6 texture-binding queries per draw (~2 ms); the GL shadow passes still run
   the model loop (no rasterisation) to feed the caster capture;
4. **then**: Vulkan by default on the desktop, and the GL 3D passes retired. **Vulkan-by-default done in turn 341**
   (`VulkanFramePath()` and `VulkanRetainOn()` default on for desktop builds with `REG2_VK3D`, off on Android; Init's
   cached answer keeps a Vulkan-less machine on GL; `REG2_3D_VULKAN=0` / `REG2_3D_VULKANFRAME=0` revert). What is
   left: the GL 3D passes retired (they still walk the world/models/sprites for the capture and the shadow maps are
   still fed from the GL passes; the 2D top-down view's maps can come from Vulkan since turn 342 —
   `WorldParams::mShadowOnly` — but `TopDownLighting` does not call it yet), and the frame path's speed — the Windows
   shared frame stays opt-in (AMD's zero tiling types, turn 334), so the default path still pays the readback +
   upload, and the frame path is slower than the GL path on Windows until the capture feed goes.

**Handoff state for a fresh session (after turn 337).** Frame path on Windows 2560×1440, hidden API run, RX 9070 XT:
frame ~20–22 ms — GL capture passes 3.2–3.7 ms (`[prof] passes`; capture itself 1.0 ms) + Vulkan colour shot 8–10 ms
(build 2.5–3.0, gpu 2.5–3.8, readback 3.4) + reflection shot 7–10 ms (build 2.2–2.7, gpu 4.8–6.9; 11 401 shadow
batches in 18 passes) + composite; reported fps 47–50 with the frame path, 99–120 on the GL path. Do not regress:
`vkworld`/`glworld` 1.2/255, `vkmodels`/`glmodels` ~1.5/255. Temp test profile recipe: `%TEMP%\reg2-test-win` with
junctions `data`/`player` to `%APPDATA%\reG2-3D` and its own `gta2_registry.ini` (`[HKLM\SOFTWARE\DMA Design Ltd\GTA2\Debug]`
= `skip_frontend`, `mapname sz:bil.gmp`, `scriptname sz:bil.scr`, `stylename sz:bil.sty`), launched hidden with
`REG2_3D_HIDDEN=1 REG2_3D_NOKEY=1 REG2_3D_API=4599 SDL_AUDIODRIVER=dummy GTA2_NO_MESSAGEBOX=1 GTA2_DIR=<profile>
REG2_3D_VULKAN=1 REG2_3D_VULKANFRAME=1`; the release exe is locked while the game runs — `gameapi.py quit` before
rebuilding.

**Handoff state after turn 341.** The Vulkan frame path is the default on a desktop (no `REG2_3D_VULKAN*` needed; the
launch line above keeps them only for clarity), the picture is correct (`vkpost`/`glpost` ≤3/255) and the fallback is
`REG2_3D_VULKANFRAME=0` / `REG2_3D_VULKAN=0` (or a machine whose `PortVk3D::Init` fails). Next: retire the GL 3D
passes (the capture feed + the GL-drawn shadow maps are what still runs every frame in Vulkan-only mode — the frame
path costs ~4–9 ms of GPU + 3–4 ms readback + upload a frame more than GL on Windows right now), and the shared frame
(`REG2_3D_VKSHARED=1`) is still blocked on Windows by AMD's zero tiling types (turn 334). Do not regress:
`vkworld`/`glworld` ≤0.4/255, `vkmodels`/`glmodels` ≤1.6/255, `vkpost`/`glpost` ≤3/255.

**Turn 342 — the shadow maps come back to the CPU.** `PortVk3D::WorldParams::mShadowOnly` (+ `mpFarDepth`,
`mpNearDepth`, `mpLampDepth`) records the shadow passes (far sun, near sun, lamp atlas) and then reads the three D32
images back as floats — `vkCmdCopyImageToBuffer` with the DEPTH aspect, the images transitioned SHADER_READ_ONLY →
TRANSFER_SRC → SHADER_READ_ONLY so the next colour shot can still sample them; `EnsureShadowMaps` creates them with
`VK_IMAGE_USAGE_TRANSFER_SRC_BIT`, the buffer (`WorldObjects::mShadowReadback`) grows once per cached shot and the
shot-cache key carries `sh0/sh1`. The shot returns right after the copies: no colour pass, no models, no mirror, no
post. The row order is the image's own, and since GL's depth texture row 0 is NDC y = -1 as well, no flip is needed:
`REG2_3D_VKSHADOWDUMP=<dir>` (one shot per run, pass3d) writes `vkfar.pgm`/`vknear.pgm`/`vklamp.pgm` and `vkfar`
measures 0.17/255 mean against `REG2_3D_SHADOWSHOT` (0.17 % of texels > 2/255, flipped 17.4/255) on Windows at
2560×1440. This is the prerequisite for the 2D top-down view (`TopDownLighting`) taking its sun and lamp maps from
Vulkan instead of GL depth passes — the GL world/model draw cannot be deleted before that. `vknear` differs by
5.08/255 only because the GL near dump is one-shot from the first frame and that cascade is redrawn every frame with
its animated casters. The GL strip of `models3d_draw.cpp`, `tex_rgba.cpp`, `world3d.cpp` is staged (session patch
`gl3d-strip-wip.patch`), not committed: `frame3d.cpp` still calls the GL draw signatures.

**Handoff state after turn 342.** The shadow maps can be rendered and read back by Vulkan
(`WorldParams::mShadowOnly`, verified against the GL far map at 0.17/255), and the GL-free world/models/texture
changes are staged as the session patch `gl3d-strip-wip.patch` (they cannot go in alone: `frame3d.cpp` still calls
`PortWorld3D::Draw(gl)` / `PortModels3DDraw::Ensure(gl)` etc. for the top-down shadow passes). Next turn: call the
shadow-only shot from `TopDownLighting` (capture the top-down casters, upload the floats into `sShadowTex` /
`sNearShadowTex` / `sLampShadowTex`), then re-apply the patch and delete the GL 3D passes and the `gl*` test
commands. Do not regress: `vkpost`/`glpost` ≤3/255, `vkworld`/`glworld` ≤0.4/255, `vkmodels`/`glmodels` ≤1.6/255.

**Turn 343 — the 2D top-down view's shadow maps from Vulkan.** `PortPass3D::TopDownShadowsVulkan()` (default: the
Vulkan path is on) replaces the top-down view's GL depth passes: `TopDownLighting` arms the caster capture
(`BeginVulkanShadowCapture()`), draws the same casters (trees, car models, ped models), and `VulkanShadowMaps(mask)`
renders the shadows with `WorldParams::mShadowOnly` + `mShadowMask` (1 the sun's far map, 4 the lamp atlas — the sun
map is cached while the box stays put, the lamp atlas is redrawn every frame) and uploads the depth floats into the
GL depth textures the 2D shader still samples (`sShadowTex`, `sLampShadowTex`, `glTexSubImage2D` with
`GL_DEPTH_COMPONENT`/`GL_FLOAT`). The original GL depth passes stay in the code behind `REG2_3D_TDGL=1`. Two fixes
came with it: the Vulkan shadow cull now matches the GL one (the batch *centre* against `reach + radius`; the old
nearest-point test dropped whole blocks at the edge of the 32-cell box), and `ShadowSize()` follows the shadow box
(top-down 1024 texels for 32 cells, the 3D view 8192 for 280 — same texel density), because 8192² is 268 MB of depth
floats read back per shot. Measured on Windows at 2560×1440: the uploaded map is bit-identical to the GL path's
(`REG2_3D_TDSHADOWDUMP` vs `REG2_3D_SHADOWSHOT`: mean 0.00, max 0), `vkpost`/`glpost` 0.51/255. Cost: one shadow-only
shot per frame while the casters move, ~35–60 ms here (build 26–35 ms — the same build step the TPP colour shot
reports; GPU+readback ~10 ms, upload 0.24 ms) → 2D view 15 fps vs 59 fps on the GL pass.

**Turn 514 — that upload never landed on GLES.** The depth-float upload (`glTexSubImage2D` with
`GL_DEPTH_COMPONENT`/`GL_FLOAT`) is invalid in GLES (`GL_INVALID_OPERATION`, 0x502), which is the context the game
runs in on Linux and Android, so the classic 2D view had **no sun shadow** on the Vulkan renderer while this path
rendered the map every frame. `VulkanShadowMaps` now converts both maps (the sun's and the lamp atlas) to normalised
`GL_UNSIGNED_INT`. `REG2_3D_TDSHADOWDBG=1` logs the upload's error and identifier (`[render3d] tdex: map 873
1024x1024 err 0x0`), and the 2D frame with the Vulkan maps now matches the GL-map one (pixel diff mean 0.23). Not converted: the td sprite
cards (`PortTdSprites::DrawShadow`) — the Vulkan sprite pipeline draws camera-facing billboards, a card is an upright
quad with its own corners.

**Handoff state after turn 343.** The 2D top-down view's sun map and lamp atlas come from the Vulkan backend
(`TopDownShadowsVulkan()` on by default, `REG2_3D_TDGL=1` for the GL depth passes; the map the 2D shader samples is
bit-identical to GL's). Left: the td sprite cards in the Vulkan map, the shadow shot's build step (~26–35 ms a shot on
this machine — it also costs the TPP colour shot 28 ms), and then the GL 3D strip (session patch
`gl3d-strip-wip.patch`: models3d_draw/tex_rgba/world3d GL-free; `frame3d` still calls the GL draw signatures for the
`REG2_3D_TDGL` path). Do not regress: `vkpost`/`glpost` ≤1/255, `vkworld`/`glworld` ≤0.5/255, top-down map vs
`REG2_3D_SHADOWSHOT` 0.00/255.

**Turn 344 — the log lines were the "build".** `PerShotLog()` in `vk3d.cpp` gates the per-shot lines (`world shadows:
…`, `world: N draws …`) behind `REG2_3D_VKLOG=1` / `REG2_3D_VULKANFRAMEDBG=1`; the build steps are accumulated and
printed as an average with a summary line every 120 shadow-only shots. The build is **0.5–0.6 ms**, the shadow-only
shot 2.8–3.2 ms total (gpu 1.7–1.9, 4 MB read back, upload 0.22 ms); the top-down view goes 15 → **123 fps** (GL depth
passes 143 fps), the TPP view 7–20 → **48 fps** in the same harness, `vkpost`/`glpost` 0.06/255.

**Turn 345 — the top-down sprite cards.** The cards were the last caster missing from the Vulkan top-down shadow
maps: `port_ExpandAlphaTexture` (gbh_api.cpp) hands out the alpha variant's RGBA, `PortVkModels::CardDraw` carries
four world corners + UVs per card, `tdsprites.cpp CaptureVulkanCards` fills them from the committed card set when the
capture is armed, and `vk3d.cpp` draws them in the shadow passes with the world's own depth pipeline on a vertex
buffer in the world vertex format (`alphaTest = 1`, `shadowPass = 1/2`, the pass's frame slice as the dynamic
offset), with one shadow-layout descriptor set per card texture. `RegisterTexture` no longer bumps its version when
the pixels are identical (a card registers its texture every frame). The Vulkan map is bit-identical to the GL one
again (mean 0.00, 1024²), the shot 3.5–3.8 ms, the 2D view 124 fps; at night with 16 lamp slots 8.1 ms / 33 fps.

**Turn 353 — RENDERER: OPENGL and VULKAN as two modes in the GRAPHICS menu.** The 3D layer's API is now a menu
option instead of environment defaults: `kRenderer3D` = **RENDERER** in the GRAPHICS page (`settings.cpp`, registry
`port_3d_renderer`, `0` OPENGL / `1` VULKAN), default `PortOptions3D::DefaultRenderer()` — VULKAN on a desktop when
`PortVk3D::Init()` succeeds, OPENGL on a phone or without a Vulkan device. `port/3D/options3d.cpp` holds the
decision: `Renderer()` (registry value cached by `port_RegistryGeneration()`), `VulkanRenderer()` and `VulkanRetain()`
computed again only when the registry changed, with `REG2_3D_VULKAN` / `REG2_3D_VULKANFRAME` still read once as
measurement overrides. `VulkanFramePath()` (`pass3d.cpp`) returns `VulkanRenderer()`; `VulkanOnly()` and
`TopDownShadowsVulkan()` no longer latch (both read it per call); `VulkanRetainOn()` (`world3d.cpp`) returns
`VulkanRetain()` — on a desktop the 26 MB CPU copies are kept even while OPENGL is selected, so switching RENDERER to
VULKAN applies live without reloading the level (`REG2_3D_VULKAN=0` still frees them; a phone in OPENGL keeps OPENGL's
memory). `PumpModelShots` clears `sVkFrameLastOk` while the Vulkan path is off so the next Vulkan frame starts with the
GL picture under it; the API `state` reply carries `renderer=vulkan|opengl`. Measured on Windows (hidden API run,
2560×1440, RX 9070 XT, loaded machine): fresh profile → VULKAN (33–35 fps), pause menu GRAPHICS → OPENGL → 96–106 fps
GL 3D picture, back → VULKAN 32–36 fps; 2D view in VULKAN keeps `top-down shadow maps` shots coming (7.3–8.3 ms at
night, mask 4), in OPENGL 144 fps with no Vulkan shadow shots; restart with `port_3d_renderer = 0`: OPENGL from the
first frame (77 fps) with `vkpost` still answering, then a live switch to VULKAN on that OPENGL-baked level renders the
Vulkan picture (39–43 fps, `vkpost`/`glpost` 1.32/255 at dusk); `REG2_3D_VULKAN=0` keeps the turn 341 behaviour
(`vkpost` → `err`, `no retained world geometry`).

**Turn 355 — the top-down view is the Vulkan renderer too.** In VULKAN mode the 2D view is the Vulkan 3D frame with the
game's own top-down camera (`frame3d.cpp`: `sVkTopDown` in `PollToggle`, eye = `gViewCamera->mCurPos` with
`CurrentTopDownPose()`'s height and focal, `BuildCameraBasis(kTopDownYaw, kTopDownPitch)`), the world pass (`world.*`)
and the original sprites as billboards (`SpritesInsteadOfModels`); `SkipsWorld2D` skips the game's tiles, the
`TopDownLighting` GL shadow-map path returns early (the colour shot renders and samples its own shadow maps) and
`RenderFullFrame` runs the post pass for ANTI-ALIASING alone (`PortPass3D::SetTopDownFrame`/`TopDownFrame`). Measured: 80–98 fps in 2D
Vulkan vs 107–144 GL 2D, TPP and live OPENGL↔VULKAN switching unchanged.

**Turn 356** — leaving the Vulkan top-down restores the 3D camera (the audit branch no longer writes sYaw/sPitch/sDistance; the 2D→TPP→2D state stays 0 / -0.060 / 0.78); soft penumbra in the shared core's \ShadowTaps\ (tap ramp over a texel width); day sky/ground hemisphere ambient (0.16 + 0.84·night).

**Turn 364 — shader files beside the binary, one source for the shader constants, Vulkan-only soft penumbra and one-bounce GI, camera lock cleared.** port/cmake3d.cmake copies every compiled module to `/shaders/<stage>.spv` and passes `REG2_SHADER_PCF_RADIUS`/`REG2_SHADER_CLOUD_SHADOW`/`REG2_SHADER_DYN_LIGHTS` as `-D` (the same variables write `reg2_shader_defaults.hpp` for `scene_shader.cpp` and `pass3d.hpp` `kMaxDynLights`); `vk3d.cpp` `LoadShaderFile`/`ShaderModule` prefers `<SDL_GetBasePath()>/shaders/<name>.spv` (`REG2_3D_VKSHADERS` overrides, magic `0x07230203` checked) and falls back to the embedded copy. `core.glsl` `ShadowTaps` grades a tap over one texel and `lighting.glsl` `Shade` adds the lamp bounce (0.10 unshadowed + 0.30 of the blocked part) and the sun bounce (0.18 of `1 - shadow`, walls weighted, `uModern` gated) — both under `#ifdef REG2_VK_UNIFORMS`, so the GL programs keep the turn 363 look. `frame3d.cpp` `PollToggle` clears `sTopDownAudit` when the top-down view ends (the camera kept the lock: no yaw snap, no wall clearance). Measured (2560x1440, RX 9070 XT): Vulkan TPP 58 fps vs 129 fps OPENGL at the same spot; with `REG2_3D_NOSHADOWMAPS=1` the same Vulkan frame runs 89 fps, so the shadow maps are ~35 % of it; the empty-folder run rendered from the embedded modules with no "shaders loaded from" line.

**Turn 470 — the shadow maps and the batch list cached across frames.** The frame path drew every shadow map every
frame (turn 317's key had a frame-serial term, and the 8192² far map alone drew ~9 000 world batches a frame) and
rebuilt the world batch list on every shot (`VulkanBatchAt` did a texture `std::map` lookup per batch, ~1.3 ms a
shot in the `buffers` build step). Now `ShotShadowCache` holds a key + fresh flag per map: the far map keys on the
sizes, the world generation and rows 9..13 of its slice (the snapped box, sun basis, extent, depth) and ignores
moving casters — the GL far map's rule; the near cascade and each lamp tile also key on `CasterPassHash` of the
captured casters for their pass (model `ModelFrame` rows 0..10, sprite quads, top-down cards; a shadow-only shot
keys its far map on casters too). Only rendered maps are barriered back to the sampled layout. `frame3d.cpp`
`PresentTpp` skips the GL far shadow pass when `VulkanOnly()` and the far box/sun/extent/world generation did not
change. `ShotWorldBatches` / `EnsureWorldBatches` build the batch metadata once per `VulkanGeneration()`.
Switches: `REG2_3D_VKSHADOWNOCACHE=1` (old per-frame redraw), `REG2_3D_VKSHADOWEACH=1` (per shot). Measured
(Linux, RX 9070 XT, 2560×1440, TPP, `REG2_3D_VULKAN=1`): fps 64 / 51 / 41 → 78 / 67 / 59 (yard noon, street noon,
street night); bracket against `REG2_3D_VKSHADOWNOCACHE=1` on a loaded machine 73–79 / 72 / 54–56 vs 32–50 / 30–47
/ 27–39; `REG2_3D_PROF` GL capture far shadow 2.1 → 0.00 ms, passes 4.1–6.7 → 2.3–3.1 ms; batch build step
1.27–1.42 → 0.29–0.37 ms per shot; 2D Vulkan view cache vs no-cache 1.09/255 mean, 144 vs 101 fps. Reviewed the
rat Android port (`Grand-Theft-Auto-2-Recompiled-Android`): its Vulkan is a 2D renderer on winrecomp's swapchain
backend (`wr_vk.c`), no 3D/shadow code to take; only its cross-frame resource caching informed this.

**Turn 476 — the far shadow map holds while the game clock runs; one bind per opaque run; one readback copy.**
(Turn 1083: `farSunDrifted` and `mFarBasis` are gone. `PortPass3D::StepFarLight` moves the far light, rows 28..30 hold it, the key hashes them.)
Turn 470's far key hashed the bits of rows 9..13 of the far slice, and the sun's basis in them moves with the
clock, so the far map (8192², ~9 061 world batches) was redrawn in 658 of 1 229 frames standing still. The far key
(`vk3d.cpp` `hashRows` / `farSunDrifted`) now hashes only the row tails and rows 12..13 (extent, texel size, snapped
box centre, near extent, depths) and tests the basis drift against `ShotShadowCache::mFarBasis` — the row-11 forward
the map was last drawn with — with the GL far cache's tolerance (0.002 summed over the three components,
`frame3d.cpp` `farSunMoved`). Measured: fixed hour 9 → far drawn 2 times in 1 081 frames; live clock → 158 in 1 395
(11 %, was 100 %). The depth passes (`recordShadowDraws`) bind the dummy tile descriptor set and push once for every
opaque batch (they never sample the tile: `world_frag_main.glsl`'s shadow branch samples only under `uAlphaTest`)
and only cut-out batches bind their own tile; the colour pass skips a descriptor bind and a push constant when the
tile and the flags (alpha / water / flat) are the ones already bound. The readback copies the mapped staging buffer
once, straight into the caller's vector (`pass3d.cpp` no longer clears `sVkFramePixels`, so its size and allocation
persist): 2.2–3.8 → 1.1–1.4 ms a frame. `REG2_3D_VULKANFRAMEDBG=1` now prints the shot's record and wait apart
(`gpu 11.93 [record 0.21, wait 11.72]`) — the record of a full 2560×1440 shot is 0.2–0.3 ms, so the per-draw CPU
side is no longer where the frame goes; the GPU's own work (and the readback + composite) is. Bracketed against
`REG2_3D_VKSHADOWNOCACHE=1` under the parallel session's load: frame period 33–35 ms vs 40–50 ms.

**Turn 479 — the mirror shot is submitted, not waited on; GPU stage timestamps.** `REG2_3D_VKGPU=1` creates a
timestamp query pool with the device and writes stamps at the stage boundaries of each shot (shadow passes,
sky+world, models+sprites, post pass, readback copy); `vk3d.cpp` prints them after the shot's wait
(`gpu stages: shadow 0.88, sky+world 1.18, models 0.36, post 0.03, copy 0.20 ms` at 2560×1440, street 90,96 hour 9 —
the reflection shot's shadow stamp is the near cascade, the colour shot's is 0). The frame's GPU work is ~2–3 ms, so
the 13–26 ms "wait" of a shot is round-trip latency, paid twice a frame. `WorldParams::mDeferWait` lets a shot
submit and return without waiting (`sDeferredCmd`); the frame path sets it on the reflection shot in
`RenderFullFrame`, the colour shot is recorded while the GPU draws the mirror and its own `vkQueueWaitIdle` covers
both submissions (the mirror shot's ending barrier, new layout `SHADER_READ_ONLY_OPTIMAL` for the colour pass's
binding 6, is the release for the queue's later commands). `ReleaseUploadStaging` was split out of the shot body
so the later wait frees both shots' staging; `FlushDeferredWait` completes the pending wait when its command buffer
is recorded again, when shot entries are destroyed and in `Shutdown`. `REG2_3D_VKNODEFER=1` waits per shot as
before. Measured in-process (env flip): 28.4–29.1 ms vs 33.0–33.5 ms frame period; water-view picture difference
4.64/255 against a 4.7–5.1 noise floor. `REG2_3D_PROF` in the Vulkan-only path: `compose` = the Vulkan shots,
`post` = the composite (0.86 ms).

**Turn 531 — the capture walk's GL calls are skipped in Vulkan-only frames.** The GL draw loops still walk the
frame's instances to feed model/sprite capture, and set ~30 uniforms and ~12 vertex-attribute calls per draw on the
way (three passes a frame). `PortModels3DDraw::Draw` raises `sModelSkipGl` for the walk: the `ModelUniform*`
wrappers and the per-mesh attribute block skip the driver call, `RecordUniform` keeps recording (the capture reads
the record, so the Vulkan draw lists are unchanged); the texture binds stay because the same walk uploads a sprite's
upscaled texture on a tier change (skipping the bind wrote into the wrong texture — shack zone diff 2.08/255).
`CompositeVulkanFrame` now sets `glActiveTexture(GL_TEXTURE0)` itself rather than trusting the model pass to leave it.
Measured interleaved A/B (TPP, 2560×1440, hour 12): `REG2_3D_PROF` near shadow + reflection + models 2.22–2.25 →
1.86–1.92 ms a frame, static picture identical (0.001–0.04 diff). Also measured: a held (mapped) readback uploaded
straight into the GL texture costs 7.6 ms against 1.3 ms copy + 0.85 ms upload — no; reusing the shot build's
scratch vectors: no change in the `buffers` step. Build stamps `ubos`, `cull`, `modelblocks`, `spriteblocks` added.

**Turn 538 — the Vulkan renderer tries its own hand-off first (EGL dma-buf import of the shared frame).**
`SharedFrameTextureEgl` (`pass3d.cpp`, Linux) hands the exported dma-buf to `eglCreateImageKHR(EGL_LINUX_DMA_BUF_EXT)`
(width/height, `DRM_FORMAT_ABGR8888`, plane-0 fd/offset/pitch from `vkGetImageSubresourceLayout` — pitch 10240 for
2560 px, offset 0 — and the linear modifier when the display has `EGL_EXT_image_dma_buf_import_modifiers`) and makes
that image the texture with `glEGLImageTargetTexture2DOES`. `SharedFrameWanted()` turns the shared frame into the
default attempt for the Vulkan frame path (`REG2_3D_VKSHARED=0` off); when GL cannot import, `CompositeVulkanFrame`
marks the frame (`sVkFrameLastOk = false`) and the next frame comes back by the readback as before. On this machine
the context has every piece (`GL_OES_EGL_image`, `EGL_EXT_image_dma_buf_import`, modifiers, both entry points) and
`eglCreateImageKHR` returns **EGL_BAD_PARAMETER (0x300c)** — with and without the modifier attributes, for ABGR8888,
RGBA8888, XBGR8888, BGRA8888 and RGBX8888, and with 64-bit attrib pairs (in case the loader gave the core EGL 1.5
entry point); with `EGL_NO_CONTEXT` EGL_BAD_MATCH (0x3009). The exported fd is a real dma-buf (`/proc/self/fd/N ->
/dmabuf:`). The readback stays the OpenGL renderer's path and the Vulkan fallback: `post` 0.87–0.90 ms and picture
59.0 vs 59.1 measured with the fallback active. Next probe if the driver ever takes it: a linear image in host-visible
memory, or the DRM modifier via `VK_EXT_image_drm_format_modifier` plus libdrm (two AMD GPUs on this machine).

## The validation layer (turn 1086)

It reports nothing on bil and ste, day and night. To run it without installing anything, the Android emulator's copy will do:

```sh
VK_ADD_LAYER_PATH="$PWD/build/tools/android-sdk/emulator/lib64/vulkan/layers" \
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation VK_LAYER_DUPLICATE_MESSAGE_LIMIT=2 release/release-linux/reG23D
```

What it asks for, and is easy to break again: a caster's descriptor set names the dummy texture where its shader declares
the shadow maps and the soft-particle depth (`writeTexturePassSet`); `ShotShadowCache::mLaidOut` puts every map into the
sampled layout before the first shot; the clearing and the loading shadow pass have the same dependency; and the shared frame
is created with `VK_EXT_image_drm_format_modifier` and the linear modifier, because plain linear tiling cannot be a dma-buf by
the standard. A device without the extension gets the plain linear image.

## What "the GL capture loop" still is, and why it stays for 0.2.0

In a Vulkan frame OpenGL draws nothing of the 3D view any more: no world pass (`world 0.00`), no far shadow pass, no
model or sprite rasterisation, no uniform or vertex-attribute calls (turn 531). What is left is that
`PortModels3DDraw::Draw` (`models3d_draw.cpp`, about 2 500 lines) is still called once per pass by `frame3d.cpp`
`PresentTpp` — near sun shadow, each lamp shadow tile, the water mirror, the colour pass.

**The mirror and the colour pass** walk the frame's instances there: which are in the pass, the level of detail, the
pose and the bones, the paint and the material values. The values go into `sUniformValues` through the
`ModelUniform*` wrappers, and `CaptureModelDraw` / `CaptureSpriteDraw` copy them into the `PortVkModels` lists the
Vulkan shot replays. The only driver calls left in the walk are the texture binds (a sprite's upscaled texture is
uploaded there).

**The near sun map and the lamp tiles** share one gathering of their model casters (`models3d_casters.inl`, step 1 of
the plan below). `Draw` still does the sprite cards of such a pass and then hands over to `CaptureCasters`: the first
of these passes that holds a body writes its records straight into `PortVkModels::Draw`, only what a depth pass's
shaders read (place, lean, bones, dents, doors, turret, the leaves' sheet), and every later pass only names the same
records (`AddCasterRef`; the list of a pass is `CasterPassDraws(pass)`). The sun's records and the lamps' are two sets,
because `uShadowPass` is in the block. The backend writes one block per record, not one per record and tile. The far
sun map (once per box step) keeps the full walk: the reflection tracer reads the paint of its draws. OpenGL never
comes here. The records leave out the colours and the glow, so a flashing beacon no longer changes the shadow maps'
hash (`CasterPassHash`) and no longer has them drawn again.

**When a shadow map is drawn again.** Both renderers keep the near map and the lamp tiles while a hash of what stands
in them stays the same: `ShadowCasterHash` (OpenGL's maps, and which lamp tiles are walked) and `CasterPassHash`
(what Vulkan draws). A body can change its shape on the spot, so both take `PoseKey` (`models3d_draw.cpp`): every
input of the pose, the weapon held, doors, turret, steering, dents. **What is added to a pose or bent in a depth pass
has to be added there too.** Breathing goes in by steps, or every standing body would have the maps drawn every frame.
Checked over 1.8–2.0 million poses in each renderer by comparing each body's joints with those at the last change of
its key: at most 0.014 of a cell apart, where the hashes before let 0.4–1.0 (Vulkan) and 0.07–0.12 (OpenGL) through.
What it costs, redraws a frame with the old hashes → `PoseKey`: near map in Vulkan 1 → 1 (the clock moves the sun, which
is in the key), in OpenGL 0.79–0.95 → 0.78–0.98; lamp tiles, of 16, 4.6–5.8 → 4.7–5.5. Only a street frozen by the
pause menu, whose bodies go on breathing, has more: 0.06–1.5 → 4 tiles a frame, the most the lamp budget lets through.

`WriteCasters` repeats the choices the mesh loop of `Draw` makes in a depth pass. After a change to what stands, bends
or is left out there, run the game with `REG2_3D_CASTERCHECK=1`: it does both, compares every value the depth shaders
read and logs what differs (`[castercheck] … N wrong`). `REG2_3D_ONEWALK=0` goes back to a full walk a pass, also in a
running game through the test API's `env`. `REG2_3D_VKCAPDBG=1` prints the draws of each pass (`[vkpasses]`).

Measured in one process with `REG2_3D_ONEWALK` flipped every five seconds (Linux, RX 9070 XT, 1706×960 hidden run,
`REG2_3D_PROF=1`, other work on the machine; medians of 7–13 averages of 120 frames, ms, before → after):

| place | draws near / lamps / colour | near shadow | lamp shadows | mirror | colour | walks together |
|---|---|---|---|---|---|---|
| start street 44.5,102, day | 2 370 / 0 / 2 550 | 1.12 → 0.78 | 0 | 0.02 | 0.59 → 0.73 | **1.73 → 1.62** |
| street 90,96, day | 2 780 / 0 / 1 150 | 1.14 → 0.79 | 0 | 0.01 | 0.32 → 0.34 | **1.53 → 1.20** |
| under the bridge 126.9,174.5, day | 2 680 / 0 / 1 700 | 1.25 → 0.82 | 0 | 0.02 | 0.46 → 0.54 | **1.67 → 1.39** |
| the same, night | 2 670 / 2 180–2 890 / 1 760 | 1.23 → 0.81 | 0.42 → 0.12 | 0.02 | 0.55 → 0.58 | **2.25 → 1.54** |
| start street, night | 2 350 / 2 680–3 210 / 2 540 | 1.06 → 0.74 | 0.52 → 0.12 | 0.02 | 0.52 → 0.65 | **2.15 → 1.52** |
| street 90,96, night | not steady | 1.16 → 0.74 | 0.53 → 0.10 | 0.02 | 0.58 → 0.47 | **2.14 → 1.33** |

So the gain is about 0.1–0.35 ms by day and 0.6–0.8 ms at night, not the 1.0–1.7 ms this plan expected: the lamps'
column is nearly gone, the near one is not. What was left in it was `BuildBones`, 0.2–0.7 ms of a 0.25–0.8 ms
gathering, 8–9 µs for each of 22–79 bodies, against 0.04–0.08 ms for all the records: it compared the name of every
joint with some twenty words. A pose is worked out once a frame, in the first pass that meets the body
(`Instance::mPose`), so it was in the near column before as well.

**The joints' names are read once**, when the model is loaded (`Joint::mPart`, `JointParts`), and the pose asks for
bits. The bones are the same to the bit (nearly 15 million poses in play, 360 000 random ones). Two runs of each binary, in the
order before, after, after, before, on a quieter machine than the table above (ms, the two runs' medians):

| place | near shadow | colour | walks together |
|---|---|---|---|
| start street, day | 0.66, 0.68 → 0.41, 0.45 | 0.45, 0.45 → 0.39, 0.43 | **1.13, 1.14 → 0.81, 0.91** |
| street 90,96, day | 0.74, 0.84 → 0.49, 0.47 | 0.40, 0.45 → 0.45, 0.42 | **1.17, 1.33 → 0.96, 0.91** |
| under the bridge, day | 0.77, 0.73 → 0.51, 0.47 | 0.40, 0.41 → 0.39, 0.34 | **1.20, 1.16 → 0.91, 0.84** |
| the same, night | 0.82, 0.74 → 0.52, 0.48 | 0.54, 0.44 → 0.42, 0.36 | **1.50, 1.29 → 1.04, 0.95** |
| start street, night | 0.43, 0.51 → 0.34, 0.32 | 0.32, 0.35 → 0.38, 0.33 | **0.83, 0.96 → 0.82, 0.74** |

**The plan from here**, each step measurable by the table above:

1. Done, in the form above. Not in one record with the colour pass, as first planned: a depth pass needs a small part
   of the values, and the colour pass has its own choices (near fade, clear windows, the panes' order, the
   first-person body, the car's sheet).
2. Keep the records of instances that did not move (trees, props, parked cars) between frames. For the shadow passes
   there is nothing left to win by it (0.04–0.08 ms); it could only be for the colour pass.
3. Split `Draw` into a renderer-neutral gather (instance → draw record) and two consumers (the OpenGL submit, the
   `PortVkModels` lists). Only then can `sUniformValues` and the capture copies go, and with them `sModelSkipGl`.
4. Check after each step, day and night, a car and a pedestrian in view, and the OpenGL picture unchanged: the same
   paused frame before and after (`REG2_3D_NOPAUSESKIP=1`, `vkpost`; step 1: 0.003–0.034/255 with the switch flipped,
   0.001–0.025 without). Against OpenGL compare with `REG2_3D_RAYS=0`, as only
   Vulkan has the ray-traced bounce (turn 1177): `vkmodels`/`glmodels` 0.21–1.37/255 (limit 1.6), `vkpost`/`glpost`
   0.24–1.02/255 (limit 3). With rays 3.2–6.0 by day. The 9–69/255 noted here before was a black `glmodels` picture.

The mirror, the far sun map and the colour pass keep their own walks (turn 1177): the first two take 0.01–0.06 ms of CPU and
at most 0.01 ms a frame, so joining them wins nothing.

## The light gather (turn 1004)

Two compute dispatches between the world pass and the post pass (`vk3d_gather.inl`): `gather.comp.glsl` and
`blur.comp.glsl` wrap the bodies OpenGL compiles as fragment shaders (`shader/gather.glsl`, `shader/blur.glsl`), with
more samples. Four half-size RGBA16F images stay in `VK_IMAGE_LAYOUT_GENERAL`; the parameter rows are push constants;
the post pass samples the blurred pair at bindings 3 and 4.

Where the device has `VK_KHR_ray_query`, `gather_rt.comp.glsl` (SPIR-V 1.4) replaces the first dispatch: four rays a
half-size pixel for the occlusion and the bounced light (`gather_rays.glsl`). The scene (`vk3d_rays.inl`) is built on
the GPU from the world pass's own vertex buffer, once per bake. Cut-out tiles, water, cars and people are not in it; for
those the screen-space answer stays. A device that refuses the extensions is created again without them.
Turn 1005: up to six more rays go to the lamps without a shadow map (`GatherLampShade`); the share of light they lose
multiplies the occlusion.

The environment reflection needs no cube map here: `SceneEnv` (`core.glsl`) evaluates the formula the OpenGL cube is
filled with. The sky's top colour travels in the frame block's three spare floats (rows 11, 16, 17 `w`).

## Turn 1217: two frames that take turns

Everything the host writes for a shot exists twice (`ShotLane`): `TurnLanes` swaps them, `mLaneBuilt` says what of the scene a lane already holds. Each lane has a fence, a command pool and a shared
picture. `PumpModelShots` builds and submits the next frame first, then `CompositeVulkanFrame` waits for the one before it and shows that. `WaitForCard` still empties the card before anything both lanes
share is changed or destroyed: uploads, a new size, a switch of the renderer. `ShotGoesFirst` (`pass3d.cpp`) names the cases that keep the old order.
