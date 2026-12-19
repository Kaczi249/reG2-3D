# Vulkan for the 3D view (started turn 278)

The user's direction (turn 278): **move the fork's own shader layer and the TPP camera to Vulkan; the top-down view
stays as it is.** This file is the plan and the record of what is done.

## What moves and what stays

| layer | owner | renderer |
|---|---|---|
| game frame, tiles, sprites, HUD, window | upstream port (`port/renderer/gl_renderer.cpp`) | OpenGL, unchanged |
| top-down game view | upstream + the shared lighting core | OpenGL, unchanged |
| 3D view (TPP camera): sky, world, models, sprites, shadow maps, post | fork (`Source/3D/`) | **Vulkan** (`Source/3D/vk3d.cpp`) |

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
* **Shaders are GLSL files** in `Source/3D/vulkan3d/*.glsl`, compiled to SPIR-V at build time (`glslc`, else
  `glslangValidator`) and embedded in the binary (`tools/vulkan/spv-to-header.cmake` → `reg2_vk3d/vk3d_shaders.hpp`).
  Nothing can go missing next to the executable or inside an APK. Build prerequisites: the Khronos headers (the
  system's, the NDK's for Android, or `build/tools/vulkan-headers`, which `port/cmake3d.cmake` stages from the NDK
  when it has to) and a shader compiler. Without either, `REG2_VK3D` is not defined and the tree builds the GL path
  alone — `frame3d.cpp`'s call site is behind that macro.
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
| V1 | the world pass: batches as `VkBuffer`s, the world shader in Vulkan flavour (`kCameraGlsl` + core + lighting tables), the camera/light uniform buffers | next |
| V2 | the model pass: the GLB meshes and instances (per-instance push constants), skinning (`uBones`), materials, sprites | |
| V3 | the depth passes: sun far/near maps and the lamp shadow atlas | |
| V4 | post pass + composite into the GL frame; `REG2_3D_VULKAN=1` chooses the backend per pass, GL stays the fallback | |
| V5 | zero-copy hand-off, then Vulkan by default on all three platforms | |

Each stage keeps the game playable: the GL path is untouched until a stage is verified, and the Vulkan path is a
switch until V4/V5.

## V0 — what turn 278 ships

* `Source/3D/vk3d.hpp/.cpp`: `Init()` (SDL's loader → instance → the first physical device with a graphics queue →
  logical device + one queue + command pool), `CreateImage`/`CreateReadback`/`ShaderModule` helpers, and `SkyShot`:
  the sky rendered into a `VK_FORMAT_R8G8B8A8_UNORM` image through a single render pass and one graphics pipeline
  (no vertex buffer — one triangle from `gl_VertexIndex`, as the GL sky), read back and written as a PNG.
* `Source/3D/vulkan3d/sky.vert.glsl`, `sky.frag.glsl`: the GL sky (pass3d.cpp `kSkyVS`/`kSkyFS`) with the camera and
  sky values in a push-constant block (`float k[30]` + `steps` + `octs`; the fragment body is unchanged, the
  `#define uTop …` aliases name the block members as the GLSL did).
* `pass3d.cpp`: the API command **`vksky <file.png>`** (also in TEST-API.md) renders the next 3D sky with the same
  camera and the same values the GL sky draw is handed — the two pictures are meant to be compared.
* Build: `port/cmake3d.cmake` finds the headers and the shader compiler, adds `vk3d.cpp`, compiles the shaders and
  generates the embed header. Windows (`llvm-mingw`) and both Android APKs build with it.

Verified on this machine (RX 9070 XT, RADV 1.4.363 vs the game's GLES 3.2 path through Mesa): night TPP at (100,240),
`pitch 0.55` (looking up into the sky), `REG2_3D_NOPOST=1`, 2560x1440 — the plain sky band of the GL screenshot and
of the Vulkan sky agree to a mean absolute difference of **0.55/255** (the means per channel within 1.1), the
remaining pixels being cloud drift between the two frames (the cloud clock advances) and the building silhouettes
that only the GL frame has: the Vulkan path renders the same sky with the same numbers.

## Open questions for the next stage

* The world pass needs the same `#define`-alias approach for its ~40 uniforms: a `WorldUniforms` std140 block
  (camera, sun, ambient, the two light blocks) + push constants for the per-batch values (alpha test, water flag,
  cut-view). The GLSL body of `kFS`/`kVS` should stay shared with the GL path as long as both exist — one source,
  two compilers, which means the shared part has to live in `.glsl` files included by both (the GL path reads them
  as strings through the same generated header the SPIR-V uses).
* Shadow comparison: the depth-only passes need no fragment work at all, so they are the cheapest to port and can
  land right after V1.
