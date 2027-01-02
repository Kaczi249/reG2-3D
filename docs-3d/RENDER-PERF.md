# Render performance and quality — audit and plan (turn 1126)

What the renderer costs today, what the industry's current guidance says applies to it, and the order in which to
attack it — for the best frame at the best picture. Measured on 2026-12-31, hidden runs, 2560×1440 (the registry's
full display mode; screenshots are 2560×1440 and the shared frame reports 1920×1080 at scale 0.75), level `bil`,
start street (44.5, 102), day hour 12 and night hour 22.

Both GPUs on this machine were measured: the discrete RX 9070 XT (Vulkan, FULL) and the integrated Radeon 610M
(`DRI_PRIME=1`, HIGH, render scale 0.75) on OpenGL and Vulkan.

## Done in turn 1130, and what this audit had wrong

Measured in a hidden window of 2560×1440 at the start street (yaw 1.57 unless said). Other programs shared the machine, so
the GPU stage times count here and the frame periods are only a guide.

| change | before | after | picture |
|---|---|---|---|
| Vulkan leaves the post pass out where the tier says `REG2_3D_POST=0` (610M, HIGH, scale 0.75) | post 6.41 ms | 0 | as OpenGL's HIGH: no FXAA and no other post effect |
| PATH TRACING: bounced light for one pixel of every four a frame, `REG2_3D_PATHQUARTER=0` for all (RX, day) | rays 5.7 ms | 1.8–2.4 ms | medians differ by 0.23/255, 0.09 % of pixels > 8 |
| PATH TRACING: the bent meshes' tree is refitted, rebuilt when the crowd changes and every 8th frame, `REG2_3D_PATHREFIT=0` to rebuild always (RX, day) | scene 2.25 ms | 0.72 ms | medians differ by 0.10/255 |
| PATH TRACING, the whole `gather` stage (RX) | 9.5 day, 11.5 night | 5.5 day, 5.8 night | |
| PATH TRACING finds its lamps by the slabs (`LightSlabs`) | – | not measured alone | same lamps in the same order |
| Relief: flat branch per pixel from 5 texels a pixel on (610M, OpenGL, HIGH) | world 15.2 ms | 14.2 ms facing far walls, no gain in two other views | same within the scene's own noise |

`REG2_3D_VKGPU=1` now also prints `[gpuprof] traced, scene, rays, smoothing`.

Corrections to the text below:

- The 5.5 ms Vulkan `post` stage on the 610M was no wait between the APIs. `pass3d.cpp` never asked `PostEnabled()` for
  the Vulkan shot, so the whole pass was drawn at HIGH.
- The relief's parallax walk and its shadow walk already stopped early in the distance. The 7 ms are paid by the near
  pixels, where the relief is seen. Of them the close-up filter and grain (`close` in `world_frag_main.glsl`) take about
  3.4 ms: about 2.4 for the grain's tilt (three noise reads), about 1.2 for `TileArtNear`. Less there means a different picture.
- `REG2_3D_RAYS` is read every frame (`GatherValues`), and `REG2_3D_RAYS=1` already wins over `GATHERLITE`. Setting it to 1
  changes nothing where it is the default.
- `REG2_3D_RENDERSCALE` is read once at the start, so flipping it in a running game says nothing about the trace's cost.
- Starting with PATH TRACING on being 10 ms slower was not seen again: 13–15 ms a frame by day before these changes.
- The tier depends on the window: the 610M gets MEDIUM (no relief) at 2560×1440 and HIGH at 1706×960. Pin `REG2_3D_TIER` and
  `REG2_3D_RENDERSCALE` for comparisons.

## Done in turn 1135: temporal anti-aliasing and upscaling

A still view by day in a hidden window, 2560×1440 on the RX 9070 XT; GPU milliseconds from `[gpuprof]`, all stages added.

| GPU, renderer | without | with TAA | with TAA at scale 0.6 |
|---|---|---|---|
| RX 9070 XT, Vulkan, ULTRA | 2.34 | 2.54 | 1.16 (0.94 without TAA) |
| RX 9070 XT, OpenGL, ULTRA | 1.38 | 1.60 | not measured |
| Radeon 610M, Vulkan, HIGH, scale 0.75 | 31.2 | 42.4 | not measured |
| Radeon 610M, OpenGL, HIGH, scale 0.75 | 26.5 | 33.1 | not measured |

- On by default where the post pass runs (ULTRA and desktops without a tier) and ANTI-ALIASING is on. On the 610M it costs 7 to 11 ms, more than it could win back
  there, so the lower tiers and the phones stay without it; `REG2_3D_TAA=1` turns it on for the tiers, not in the phones' low profile.
- Flicker of a still view (four pictures, 99.9th percentile of the largest difference): 25–26/255 with it, 21–22 without; what is left is the drifting clouds.
- Movers are named as boxes with their last place instead of a velocity picture: no second target, nothing for the vertex shaders to do, the same on both renderers.

## Done in turn 1151: triangles of people, lamps, grain, driver waits

Hidden window of 2560×1440, `bil`, weather clear, camera behind the player; medians, milliseconds. "street" is (44.5, 102), "bridge" (120.5, 140.5) with people
on the pavement. Before is `aefc0c5f5`. People and cars differ from run to run, so the model pass at the bridge is only a guide.

| GPU, renderer | scene | what | before | after |
|---|---|---|---|---|
| Radeon 610M, OpenGL, HIGH, scale 0.75 | street 12 / 22 | GPU, all passes | 22.1 / 29.5 | 18.5 / 23.5 |
| | street 12 / 22 | world | 18.0 / 22.5 | 15.3 / 19.0 |
| | street 22 | near + lamp shadows | 3.4 | 1.25 |
| Radeon 610M, Vulkan, HIGH, scale 0.75 | street 12 / 22 | frame period | 30.3 / 34.0 | 25.3 / 29.9 |
| RX 9070 XT, OpenGL, FULL | street 22 | frame period | 5.6 | 3.4 |
| | street 22 | lamp shadows, CPU | 1.8 | 0.55 |
| RX 9070 XT, Vulkan, FULL | street 12 / 22 | frame period | 3.6 / 5.2 | 3.5 / 4.7 |
| | street 22 | world, GPU | 0.95 | 0.74 |

- Triangles at the bridge at night: people took about 2.9 million a frame in the shadow maps, now about 0.75 million.
- Picture: in a scene of people slowed to a near standstill, old and new switches differ by 0.08/255 on Vulkan by night and 0.92/255 on OpenGL by day; two shots with the same
  switches differ by 0.07–0.09 and 0.83–0.98. The close-up grain has another pattern of the same strength.
- The 610M's "Vulkan shadows" of the audit were mostly not shadows: that stage also held the clouds of the sky (`vk3d_clouds.inl`), which Vulkan drew ahead of
  the world, behind the houses too. Turn 1154: they are marched after the opaque world and only where it left a hole, as on OpenGL. 610M, Vulkan, HIGH, day:
  the stage 2.97 to 1.05 ms in the street, 2.60 to 0.79 at the bridge, 2.51 to 0.72 at mid; "world and sky", which now holds them, grows by 0.25, 0.95 and
  about 1.3 ms. The frame period in the street 25.2 to 23.5 ms; at mid, with much sky, within the noise. RX 9070 XT: about 0.1 ms less.

Not done: temporal reuse of the gather, PATH TRACING at half size,
vertex packing for Vulkan and for the world, texture compression, the quality upgrades (softer shadows by distance, another tone curve).

## Done in turns 1216 to 1218: smaller vertices, no wait for the card, packed tiles

Measured on the integrated Radeon (610M class), HIGH, a street by day, unless a line says otherwise.

- Vertices on Vulkan (1216, `packed_vertex.hpp`): the map's 36 to 28 bytes, a body's 64 to 44. The card's time 7.80 to 7.26 ms a frame, with every post effect 17.22 to 16.75 ms.
  The ray tracing and its skinning read the packed ones.
- The wait (1217): what the processor writes for a frame exists twice (`ShotLane`, `vk3d.cpp`), and the frames take turns. The next one is built and submitted before the last is waited for,
  each has its own fence, pools and shared picture. OpenGL puts the picture of the frame before on the screen, so the 3D view is one frame later.
  The processor's wait is 0.5 to 0.8 ms shorter (6.00 to 5.17 ms with the post effects). **The frame rate there did not change:** that card is busy all the time. A card with time to spare was not measured.
- The old order stays for PATH TRACING, a headset, test pictures, the read-back path and a frame after uploads. `REG2_3D_VKAHEAD=0` brings it back everywhere.
- Tiles (1218, `texture_astc.cpp`): on a phone the map's art and relief are packed into ASTC 4x4 while the level loads, 8.6 KB a map instead of 34.1: 33 MB less for a district.
  A map that comes out below 36 dB PSNR stays as it was: 1311 of 1665 pass. The specular maps are never packed, their alpha carries codes. It takes 71 ms on eight desktop cores; a phone was not measured.
- A desktop keeps its tiles as they are: reading a quarter of the texels made the world pass 2 % faster (4.20 to 4.11 ms), the frame 1 %, which does not pay for the loss. `REG2_3D_TEXPACK=1` packs them on OpenGL ES for a test.

## Done in turn 1215: fewer calls into the driver, for processors like a phone's

On a phone every OpenGL call is paid for on the game's own core. A street on HIGH made 13,288 of them a frame by day and 14,764 at night; now 9,692 and 8,895.

| what | before | after |
| --- | --- | --- |
| map draws a frame, all passes (day) | 1865 | 316 |
| model draws by day / at night | 924 / 2356 | 727 / 548 (GL_EXT_multi_draw_arrays) |
| vertex array binds by day / at night | 974 / 2453 | 172 / 270 |
| CPU time a frame, all threads, no driver thread: day | 2.60 ms | 2.28 ms |
| the same at night | 4.87 ms | 4.06 ms |

Measured on a Ryzen 9 9950X3D with its integrated Radeon, `mesa_glthread=false` (a phone has no such thread). **No ARM device was measured.**

- `DrawRun` (world3d.cpp) and `DrawMesh`/`FlushMeshDraws` (models3d_draw.cpp) keep the ranges under one state and send them in one call; without the extension
  they are drawn one by one. `REG2_3D_NOMERGE=1` does that on purpose.
- The meshes of one model and detail level share one vertex array (`MeshVao`), the cabin apart.
- The map's three textures are bound there and back: two unit switches a tile, not four.
- The map's vertex is 24 bytes, not 36 (`PackedVertex`): less to read from shared memory; no gain in ms on the Radeon.
- `CoverOver` keeps its answers two seconds and looks in four places: lamps that shared a place were worked out every frame (0.25 ms at night).
- Poses: finger poses kept, the joints' walk ends with the last joint needed. The sprite cards' and particles' buffers are orphaned, not waited for.
- Android's RelWithDebInfo builds with -O3, not -O2.
- Left out: threads for the poses (about 0.1 ms to share, and waking a thread costs as much) and ADPF hints (nothing to measure them on).

## Done in turn 1213: the grass, the poses on the processor, the order and the size of the models' vertices

Radeon 610M, HIGH, render scale 0.75, 1706×960, medians in milliseconds. "lawn" is (67.5, 25.5), "street" (113.5, 127.5), "bridge" (120.5, 140.5) at hour 22.

| what | scene | before | after |
|---|---|---|---|
| grass alone, OpenGL (world pass with it less without) | lawn | 11.7 | 7.9 |
| grass alone, Vulkan (world and sky) | lawn | 11.8 | 7.9 |
| poses: near shadow pass, processor, Vulkan | street | 0.57 | 0.42 |
| poses: models pass, processor, OpenGL | street | 0.80 | 0.68 |
| vertices packed: near shadow + lamp shadows, OpenGL | bridge | 1.66 | 1.43 |
| triangles ordered: the same passes, OpenGL | bridge | 1.43 | 1.28 |
| triangles ordered: shadows, Vulkan | bridge | 2.78 | 2.23 |
| triangles ordered: models, Vulkan | bridge | 0.62 | 0.53 |

- Grass: nearly all of it is the march, the discard and the overdraw are free. The ray starts at the tips of its tuft and takes as many steps as it crosses blades,
  8 at most (14 before); from about two cells on it looks at one blade instead of four; HIGH draws two slabs (three before), ULTRA three. In the street it costs 0.3 ms.
- Poses: some 50 bodies are posed a frame. Calls of sine and cosine fell from 66 000 to 20 000 a frame: what all joints share is worked out once (`JointPoseValues`),
  the trunk once for both sides, and `-fno-math-errno` makes one call of a sine and a cosine. `MatMultiply` uses the compiler's vectors (SSE, NEON).
- Switches asked for in loops go through `PORT_ENV` (`env_switch.hpp`): `getenv` ran 847 times a frame, now 212.
- Vertices: OpenGL's model vertex is 40 bytes for a body instead of 64 (`PackVertices`, `models3d_lod.inl`). Vulkan keeps the floats: its ray tracing skins from them.
- Triangles: `mesh_order.hpp` orders every model's list for the card's vertex cache when it is loaded (a body's file from 1.15 to 0.71 vertices a triangle, 0.58 at best; 320 000 triangles take 6 to 10 ms).
  `REG2_3D_MESHORDER=0` keeps the file's order.
- Left to the processor: the skinning itself has long been the card's. What remains is posing (branches, solvers for the arms) and the recording of draws, which a card does not do better.
- No ARM device was measured. What was changed for them: fewer calls and NEON in the poses, smaller vertices and fewer vertex runs. The phones' grass is unchanged (ULTRA only).
- The processor's wait for the card on Vulkan (0.6 ms in the street) went in turn 1217.

## How it was measured

```
GAME_DIR=/tmp/reg2perf   # data/ and player/ linked, own registry with skip_frontend, map bil
REG2_3D_HIDDEN=1 REG2_3D_NOKEY=1 REG2_3D_API=4599 \
REG2_3D_PROF=2 REG2_3D_PROFFRAMES=120 [REG2_3D_VKGPU=1] reG23D > log 2>&1
```

`[gpuprof]` = OpenGL GPU time per pass; `[gpuprof] vulkan` = Vulkan stage timestamps; `[prof] period` = frame period
and CPU pass times; switches flipped with the test API's `env`; pictures compared with PIL (mean |Δ| per channel over
255, and the share of pixels whose largest channel difference is over 8).

## Measured baselines

### RX 9070 XT — Vulkan, FULL, 2560×1440, raster

| stage | day (ms) | night (ms) |
|---|---|---|
| shadows (near + far + lamps) | 0.60 | 1.35 |
| world + sky | 0.65 | 0.85 |
| models | 0.24–0.33 | 0.36 |
| **light gather** | **0.94–0.96** | **1.15** |
| post | 0.11–0.12 | 0.10 |
| copy | 0.04–0.05 | 0.04 |
| GPU total | ~2.6 | ~3.8 |
| frame period | 6.95 (144 Hz cap) | 6.38 (cap; busy machine) |

CPU side (day): 3D passes 2.2–2.8 ms (near shadow 0.55–0.65, models 0.42–0.64, compose 1.0–1.4), the game's own draw
~1.6 ms — the frame is GPU-bound at 144 Hz on this card.

Gather toggles (day, same camera):

| switch | gather (ms) | picture vs full gather |
|---|---|---|
| full (default FULL) | 0.94–0.96 | — |
| `REG2_3D_GATHERLITE=1` (10 taps, no rays) | **0.39** | mean 0.71 / 0.69 / 0.57, **1.57 %** of pixels > 8 |
| gather off | 0.03 | mean 3.98 / 3.54 / 3.09, 4.94 % > 8 |

The hardware ray-query part of the gather (4 rays + up to 6 lamp rays per half-size pixel) is ~0.55 ms of a 2.6 ms
frame; the screen-space samples it replaces cost another ~0.12 ms. `REG2_3D_RAYS` flipped at run time changed
nothing (the device is created with or without the extensions); `GATHERLITE` is what skips the rays.

### RX 9070 XT — Vulkan, PATH TRACING on (the registry has `port_3d_path_tracing = 1`)

| how it was switched on | frame period | fps | trace part |
|---|---|---|---|
| option on at start | **26.7–31.6 ms** | 30–38 | `[prof] post` 22.3–26.6 ms; `[gpuprof] vulkan gather` 10.6–11.5 ms |
| `env REG2_3D_PATHTRACE 1` in a running raster game | 16.0 ms | 62 | post 11.6, gather 10.2 |
| raster (off) | 6.95 ms | 144 | gather 0.94 |

Picture against raster: mean 12.0 / 9.9 / 7.6, 62.3 % of pixels > 8 — it is a different renderer, not a filter.
Changing `REG2_3D_RENDERSCALE` at run time did not lower the trace cost (`gather` 11.5 ms at scale 0.5): the trace
target keeps the size it was created with.

Why starting with the option on costs ~10 ms more than flipping it on later is not yet explained (the trace scene is
built at boot, with 130–152 bent skinned meshes and 334–421k bent triangles rebuilt per frame; see the log's
`[vk3d] traced scene:` lines). Worth one measurement before anything is rewritten.

### Radeon 610M — OpenGL, HIGH, render scale 0.75, 2560×1440, day

| pass | ms |
|---|---|
| **world** | **16.2–16.7** |
| models | 3.8–4.8 |
| near shadow | 2.2–2.3 |
| far shadow | 0.1 |
| sky | 0.3 |
| compose | 1.8 |
| GPU total | 25.1–25.9 |
| frame period | ~28 ms (fps ~35) |

Clean A/B on the world pass (each switch alone, five seconds each):

| switch | world (ms) | passes (ms) | picture |
|---|---|---|---|
| default (HIGH) | 16.2–16.7 | 25.1–25.9 | — |
| `REG2_3D_BUMP=0` (no relief/parallax) | **9.03** | **17.17** | mean 4.18 / 4.07 / 3.56, **11.7 %** > 8 |
| `REG2_3D_SHADOWS=0` | 14.77 | 23.28 | no shadow taps |
| `REG2_3D_DEPTHFIRST=0` | 17.99 | 26.94 | off (depth-first is worth 1.8 ms) |
| `REG2_3D_CLOUDSHADOW=0` | 16.65 | 25.65 | no change (already a map) |
| `REG2_3D_TILESPEC=0` at run time | 16.73 | 25.06 | no change (compile-time switch) |
| `REG2_3D_RENDERSCALE=0.5` | 10.38 | ~20 | lower resolution |

On an integrated GPU the world fragment shader is 2/3 of the frame, and its relief/parallax block is nearly half of
that. The picture difference of turning it off is why it stays on — but see "P0 — relief early-out" below: the
shader already fades the relief out at distance and still pays for the code on every pixel.

### Radeon 610M — Vulkan, HIGH, render scale 0.75, 2560×1440, day

| stage | ms |
|---|---|
| **shadows** | **8.34–8.52** |
| world + sky | 17.59–17.60 |
| models | 3.38–4.07 |
| gather | 0.47 |
| **post** | **5.49** |
| copy | 0.49 |
| GPU total | ~36 |
| frame period | 41.2 ms (fps 24) |

The shared frame works here too (EGL image import of the 1920×1080 image). Vulkan is 44 % slower than OpenGL at the
same tier and scale on this GPU: world, sky and models match OpenGL; **shadows (+6.1 ms) and the `post` stage
(+5.5 ms, though POST is off at HIGH)** are the whole gap. The `post` stamp likely covers the cross-API wait or a
full-frame copy into the linear shared image — it has to be split before the backend can be called equal. Until then
the auto tier keeps OpenGL on integrated GPUs (as turn 1089 measured).

## What is already optimal — keep it

- Depth prepass of the opaque world (worth 1.8 ms on the 610M), front-to-back world draws.
- Static level shadow maps plus 32×32 dynamic caster tiles; one caster gathering for near + lamps; solid depth-only
  pipelines for casters without holes; sun-step keys (far map redrawn only when the sun actually moves).
- PCF: 12-tap Vogel (6 on phones), early-out after the first half when it agrees, `textureGather` smooth taps.
- Half-size light gather, half-size sun rays, cloud map, sky/clouds at a third of the picture.
- Model coarse LOD tiers, effect budgets, model streaming on all cores, shader binary cache, prewarm.
- Draw merging of contiguous world batches (record of a 2560×1440 shot is 0.2–0.3 ms on the RX).
- Occlusion culling off (measured 0–6 % of batches for 0.01–0.05 ms — turn 1000).
- One-frame-late wait (`PresentTpp`) and frame submission without waiting.

## What the industry guidance says (and where it applies here)

| source | point that matters here |
|---|---|
| [AMD GPUOpen — RDNA Performance Guide](https://gpuopen.com/learn/rdna-performance-guide/) | keep allocations static, barriers minimal and exact; read-only resources enable compression; avoid storage usage on render targets; use non-linear layouts |
| [NVIDIA — Tips and Tricks: Ray Tracing Best Practices](https://developer.nvidia.com/blog/rtx-best-practices/) | AS build/update under 2 ms; mark geometry `OPAQUE`; move AS management to an async compute queue; denoising is part of the effect; increase rays/denoiser quality with the setting, keep shading simple |
| [NVIDIA — Best Practices: Using NVIDIA RTX Ray Tracing](https://developer.nvidia.com/blog/best-practices-using-nvidia-rtx-ray-tracing/) | cull TLAS instances and use LOD; reuse/update dynamic BLAS instead of rebuilding; update only visible objects, skip distant small ones; small payloads; terminate rays on first hit |
| [Khronos — Vulkan Ray Tracing Best Practices for Hybrid Rendering](https://www.khronos.org/blog/vulkan-ray-tracing-best-practices-for-hybrid-rendering) | hybrid raster + RT sharing scene descriptors; TLAS rebuild vs refit rules |
| [Vulkanised 2025 — NVIDIA, execution reordering for RT](https://www.vulkan.org/user/pages/09.events/vulkanised-2025/T49-Eric-Werness-NVIDIA.pdf) | rays from nearby pixels diverge; reordering/incoherence is a major RT cost (VK_EXT_ray_tracing_invocation_reorder on RDNA 3+/Xe2) |
| [Vulkanised 2025 — LunarG, writing a Vulkan renderer in 2025](https://www.vulkan.org/user/pages/09.events/vulkanised-2025/T41-Charles-Giessen-LunarG.pdf) | descriptor indexing, buffer device address and `VK_EXT_descriptor_buffer` are the modern baseline; descriptor-buffer hardware can also be a fast path |
| [Vulkan docs — Multi-Draw Indirect](https://docs.vulkan.org/tutorial/latest/Advanced_Vulkan_Compute/07_GPU_Driven_Pipelines/04_multi_draw_indirect_mdi.html), [Descriptor indexing](https://docs.vulkan.org/samples/latest/samples/extensions/descriptor_indexing/README.html) | GPU-driven culling + one indirect draw per pass; bindless materials; only useful once CPU submission is the bottleneck |
| [NVIDIA — Vulkan Dos and Don'ts](https://developer.nvidia.com/blog/vulkan-dos-donts/) | minimise pipeline binds, sort/group draws, no tiny command buffers |
| [Intel — GameTechDev TAA (MiniEngine)](https://github.com/GameTechDev/TAA) | TAA as a post process: Halton sub-pixel jitter, history reprojection, **variance clipping** (the anti-ghosting core), fp16; 0.9–3.6 ms at 1080p on Iris Xe-class integrated GPUs |
| [Arm — TAA for deferred shading on mobile](https://developer.arm.com/community/arm-community-blogs/b/mobile-graphics-and-gaming-blog/posts/temporal-anti-aliasing) | on mobile the variance-clipping gamma trades stability against ghosting; luma modulation for validity |
| [AMD GPUOpen — FSR 2](https://gpuopen.com/fidelityfx-super-resolution-2/), [FSR 3](https://gpuopen.com/fidelityfx-super-resolution-3/) | temporal upscaling, replaces TAA, supports dynamic resolution scaling; FSR 2: DX12 + Vulkan; FSR 3.1.6: Vulkan at feature parity with DX12; no ML hardware needed |
| [Microsoft — Cascaded Shadow Maps](https://learn.microsoft.com/en-us/windows/win32/dxtecharts/cascaded-shadow-maps) | PCF vs variance shadow maps; cascade filtering pitfalls (larger kernels already in place here) |
| [ReSTIR GI (Bitterli et al., SIGGRAPH 2021)](https://research.nvidia.com/publication/2021-06_ReSTIR-GI:-Path) | temporal resampling of GI paths: reuse last frame's paths instead of tracing every pixel every frame |
| [AMD GPUOpen — mesh shader best practices](https://gpuopen.com/learn/mesh_shaders/mesh_shaders-optimization_and_best_practices) | meshlets only pay off with GPU-driven culling and a supporting cache hierarchy — not a first move here |

## Findings and plan

Ordered by measured gain per unit of risk. Each item names the code it touches.

### P0 — PATH TRACING: amortise in time and space (the registry has it ON)

Current: 26–31 ms a frame at 2560×1440 (30–38 fps) against 6.95 ms (144 fps) raster. The trace target is full size,
and the denoiser is `trace_rt` plus **seven full-size dispatches** (`trace_blur`, steps 0..6: temporal gather, five
à-trous passes, composite; `vk3d_trace.inl` `Record` loops `step = -1..6`). The temporal history already reaches 40
frames (`trace_blur.comp.glsl` `Past()`). Rays therefore do not need to be redrawn at every pixel every frame.

1. **Trace at half resolution and let the existing à-trous pass upscale.** Ray count and the five smoothing passes
   drop 4×. Depth/normal already sit in `iPlace`/`iRawB`, so the upsample can stay edge-aware. Expected: the 10–26 ms
   trace part down to ~3–7 ms (100+ fps) at almost the same denoised picture. Run the blur steps at the reduced size;
   keep the final lay-on at full size.
2. **Amortise across frames (checkerboard or 1-in-N pixel updates).** `Past()` already accumulates up to 40 frames
   and clamps the history by the 5×5 neighbourhood's variance, the same mechanism ReSTIR-style temporal reuse and TAA
   use. Trace 1/2 or 1/4 of the half-size pixels a frame in a rotating pattern; the temporal pass fills the rest.
   Expected another 2–4× off the trace stage.
3. **Light lookup per bounce.** `trace_rt.comp.glsl` `Lamps()` walks every dynamic light by group spheres for every
   path vertex. The raster shaders and `GatherLampShade` already use the slab grid (`LightSlabs`/`LightWord` in
   `lighting.glsl`); use it here, and skip lamps beyond the cluster.
4. **Skinned meshes: update, do not rebuild.** Every frame `Record()` computes new bent vertices and builds fresh
   BLASes: log shows 130–152 bent meshes, 334–421k triangles at the start street. NVIDIA's guidance is an update of
   the dynamic BLAS ("bending but not breaking" is the good case) plus instance culling; and the TLAS build can run
   on an async compute queue if a second queue is added in `Init()` (currently one queue).
5. **One measurement first:** why is the option-on-at-start frame (26–32 ms) ~10 ms slower than enabling it through
   `env` in a running raster game (16 ms)? If the trace scene at boot differs from the one built later, fixing that
   is free.
6. `REG2_3D_PATHBOUNCES=1` (default 2) is already the knob to measure bounce scaling before changing the default.

### P0 — relief/parallax early-out per draw (quality-preserving; iGPU and phones)

On the 610M the world pass is 16.5 ms and removing relief/parallax takes it to 9.0 ms (−44 % of the world, −8 ms of
a 25 ms frame; 30 % faster frame). The shader already fades the relief to zero as a tile's texel grows past one pixel
(`fade = 1 − smoothstep(1.5, 5.0, texels)` in `world_frag_main.glsl`) — but it still computes the tangent frame,
the parallax walk, the relief shadow walk (6 taps) and the extra texture reads for every pixel of every batch, then
multiplies by a fade that is 0 on most of the screen.

- Split the world draws by distance (batch bounding sphere vs the relief range) and give the far set a push
  constant / uniform `uRelief=0` that branches around the whole block — uniform across the draw, so the GPU skips
  it. The near set keeps today's pixels; the far set is already flat after the fade, so the picture should be
  identical (verify with the fixed-camera diff).
- Alternative if a split is awkward: two world pipelines (relief / flat) chosen per merged draw run; both backends
  already build world pipelines with `WORLD_DEPTH_*` variants.
- Expected: most of the 7.2 ms on the 610M and the same share on phones (where HIGH also runs `REG2_3D_BUMP=1`);
  no visible change beyond the fade seam.

### P1 — light gather: temporal reuse instead of 0.55 ms of rays every frame

The gather is the largest Vulkan stage on the RX (0.95 of 2.6 ms, 36 %). `GATHERLITE` (10 taps, no rays) costs
0.39 ms and changes the fixed-camera picture by mean 0.7/255 on 1.6 % of pixels, so the rays buy little visible.
Rather than dropping them (best-quality requirement):

- Reproject last frame's half-size gather (`uSurfaceImage`/`uAirImage` + tile-blurred results) with the camera
  matrices already in the frame block, and trace rays on a subset (half or a quarter of pixels), letting the 4×4
  tile blur and temporal blend fill in. Expected ~0.4–0.5 ms saved at equal or better noise.
- Make `GATHERLITE` respect `REG2_3D_RAYS=1` at run time (today rays are decided at device creation), so the two
  paths can be A/B'd in one process with the API's `env`.
- Keep the ray set at 4 (plus ≤ 6 lamp rays) — the cost is dominated by traversal and the per-hit skylight path,
  not ray count, so halving taps is not the lever; amortising pixels over frames is.

### P1 — temporal anti-aliasing (and temporal upscaling) — done in turn 1135, off on integrated GPUs and phones

The text below is the audit's, from before it.

Today the only 3D AA is FXAA inside the post pass, and the post pass is off below ULTRA
(`REG2_3D_POST=0` for LOW/MEDIUM/HIGH): HIGH tiers and all phones run the 3D view with **no anti-aliasing at all**,
only the unsharp mask on the render-scale upscale (`present.frag.glsl`). The render-scale controller already trades
resolution for frame time (0.75 → 0.5 on the 610M takes the world from 16.5 to 10.4 ms), but bilinear + sharpen
loses detail.

- Add a TAA pass (GL + Vulkan, also GLES 3.x): sub-pixel Halton jitter in the projection, history reprojection,
  neighbourhood **variance clipping** in YCoCg or with luma modulation (ghosting control), fp16 where available.
  The camera-only motion vector is already computed in `post.frag.glsl` (depth + previous camera); moving cars and
  people need a per-object velocity (previous model matrix in `models.vert.glsl`, a second target or a velocity from
  the previous instance transform). Intel's implementation is 0.9–3.6 ms at 1080p on integrated GPUs; in this
  renderer a single full-size 5-tap resolve should be ~0.3–0.8 ms on the RX.
- With TAA, the adaptive render scale can step down (e.g. 0.67) and be reconstructed to the full frame: ~45 % fewer
  shaded pixels at better than current FXAA quality. This is the largest quality+performance lever for phones and
  integrated GPUs after the relief early-out.
- On desktop Vulkan, FSR 3.1 upscaling (Vulkan parity with DX12, temporal, DRS supported, open source) is the
  drop-in option for the same slot once velocity is available; FSR 1 (spatial EASU/RCAS) is the GLES-friendly
  fallback instead of bilinear + unsharp.

### P1 — Vulkan on integrated GPUs: close the 44 % gap or keep it off

610M, identical tier and scale: OpenGL 25 ms, Vulkan 36–41 ms. World/sky/models match; Vulkan's shadows
(8.4 vs 2.3) and `post` stage (5.5 vs 0) carry the gap.

- Instrument the Vulkan-only frame (no GL composite) to separate real pass time from cross-API wait; the stamp
  placement around `mPostPipeline` when POST is off is likely measuring the wait.
- (Done in turn 1217: a fence per frame, two frames that take turns.) Check the linear shared image's copy
  (14.7 MB × 2 at 2560×1440) against a compressed/tiled path.
- Until this is closed, the automatic choice on integrated GPUs must stay OpenGL (turn 1089's measurement already
  picked OpenGL HIGH at scale 0.75; turn 1118 caps integrated GPUs at HIGH).

### P2 — vertex and texture bandwidth (mobile heat/battery, integrated memory)

- (Done: OpenGL in turn 1213, Vulkan in 1216, 28 B and 44 B.) World vertex was 36 B (`VulkanVertex`: 3+3+2 floats + shade) and the model vertex 64 B (pos, normal, uv,
  `vec4` joints, `vec4` weights). Packing: octahedral normal (2×i16 or 4 B), UV as 2×u16 (4 B), joints and weights
  as 4×u8 each (8 B) → model ~28–32 B; world ~20–24 B (shade folded into a byte attribute). Halves vertex fetch in
  the colour pass and every shadow pass, on all GPUs.
- (The map's tiles on a phone: done in turn 1218. Open: the models' textures.) Textures are uploaded as raw RGBA8 (`assets/models` is 183 MB on disk). BC7 on desktop and ETC2/ASTC on Android
  cut VRAM and bandwidth 4–6×; the phone battery/heat issue is #63. The car sheets are resampled at run time, so
  compress the stored texture and keep the upscaled runtime sheet as it is.

### P2 — quality upgrades (when the frame has room)

- Contact-hardening shadows: tap radius from the blocker depth (PCSS-style) in `ShadowTaps`; same tap count, better
  read on long shadows.
- Tonemap: the current `PostFilmShoulder` is a hue-preserving shoulder; AgX or ACES is the modern reference,
  optional and switchable.
- Temporal reprojection for sky/clouds and for the gather's air (fog shafts, lamps in haze) — same mechanism as TAA.
- Tile anisotropic filtering: they already follow the game's filter option; check AF on the tile sampler against
  the linear mip path on the 610M.

### P2 — Vulkan submission architecture (defer until GPU work is addressed)

CPU record is 0.2–0.3 ms a shot on the RX, so bindless descriptor indexing, `VK_EXT_descriptor_buffer`, MDI/indirect
culling and mesh shaders would buy little on desktop today. They matter on weak CPUs and would be the base for
GPU-driven culling on Android — but Android runs GLES today, so nothing there benefits until/unless the phone moves
to Vulkan. Do not start here.

## Suggested order

1. P0 relief early-out — biggest quality-preserving gain on integrated GPUs and phones.
2. P0 path tracing half-res + temporal amortisation (and the boot-vs-toggle discrepancy).
3. P1 gather temporal reuse (keep the rays).
4. P1 TAA with upscaling: done in turn 1135 (FSR 3.1 not tried).
5. P1 Vulkan-iGPU handoff diagnosis; keep GL auto choice until fixed.
6. P2 vertex/texture packing, then the quality upgrades.

Every step is checked the same way: hidden run at 2560×1440, `REG2_3D_PROF=2 REG2_3D_PROFFRAMES=120`
(+`REG2_3D_VKGPU=1`), fixed-camera screenshots compared with PIL (mean and % > 8), day hour 12 and night hour 22,
OpenGL and Vulkan, RX 9070 XT and 610M (`DRI_PRIME=1`).

## 0.3.0 beside turn 1226

Release builds, integrated Radeon, HIGH, render scale 0.75, free camera, other work on the machine at times. Milliseconds between two frames, the quieter of two runs, 0.3.0 and then turn 1226:

| place | OpenGL | Vulkan |
| --- | --- | --- |
| street by day | 15.3, 15.6 | 16.4, 17.1 |
| street at night | not comparable (the card: 25.5, 24.9) | 29.1, 29.2 |
| bridge at night | 13.9, 13.4 | 14.0, 14.0 |

The card's time for shadows on Vulkan fell by 16 to 24 %, for the world and the sky it grew by 4 to 7 %. The frame rate of that card is the same.
