# What GTA III's source (hez-gta-re3) has that our 3D layer can use

Notes from reading https://github.com/Hezkore/hez-gta-re3 (master branch = GTA III, a fork of re3), specifically the
camera and the 3D-side systems we share with it. GTA III is a different engine (RenderWare, a 30 Hz simulation with
frame interpolation), so nothing is copied: this is a list of ideas and their counterparts here.

## The chase camera (`src/core/Cam.cpp`, `src/core/Camera.cpp`)

The on-foot third-person camera with the mouse is `CCam::Process_FollowPedWithMouse` (Cam.cpp:1524). What it does,
and how ours compares (`Source/3D/frame3d.cpp`, `BuildCamera`):

| GTA III | ours |
| --- | --- |
| Camera state is the pair of angles: `Beta` (yaw, orbit around the target) and `Alpha` (pitch, camera above/below the target). Look-around changes only those two; the eye is always `Source = TargetCoors - Front*CamDist`. | Same model: `sViewYaw` / `sViewPitch` and a spring-arm boom along `CameraForward(yaw, pitch)` of length `sDistance * sDistanceScale`. |
| `Alpha` clamped to `[-89.5°, +45°]` (Cam.cpp:1581) — the camera never flips over the top. | `kMinPitch = -0.95`, `kMaxPitch = 0.85` for the mouse, and the collision fit is clamped at `-1.50 rad` (a hair short of straight down). |
| The boom length depends on the pitch: `CamDist = fBaseDist + cos(min(|Alpha|*fFalloff, π/2)) * fAngleDist` with `fBaseDist = 1.7`, `fAngleDist = 2.0`, `fFalloff = 3.0` — looking up or steeply down brings the camera closer (`fBaseDist` … `fBaseDist + fAngleDist`, 1.7 → 3.7 units). | The boom is a constant `sDistance` (0.78 cells on foot, ×2.5 in a vehicle). **Not adopted yet**: the framing was tuned against a reference shot and `sDistance` is also the scripted/API distance. |
| **Collision is one line of sight**: `CWorld::ProcessLineOfSight(TargetCoors, Source, colPoint, entity, …)`; on a hit `Source = colPoint.point`, so the camera stops exactly at the wall. A pedestrian in the way is handled separately (re-test from the hit point, and shorten the near clip rather than jump over him). | `Clearance()` walks the boom in 0.03-cell steps with the eye's own small ellipsoid (radius 0.06 / vertical 0.08) and returns the last clear step — the same answer, from the map blocks instead of RenderWare's collision world. |
| After clipping, a sphere of the near-plane radius is tested at `Source + Front*Near`; while it hits, the near clip is shrunk (`max(…, 0.1)`) or the camera is pulled 30 % toward the target, at most 5 times (Cam.cpp:1624). This keeps walls out of the near plane when the eye sits against one. | The near plane is fixed and very short (0.05 cells, `pass3d.cpp`) and the camera keeps a radius around the eye, so a wall never clips; nothing pulls the eye further in. |
| **No pitch search on collision**: backing into a wall brings the eye to the wall (the back of the character's head fills the frame), not to an overhead view. | We do search a pitch — the boom's fit: `BestBoomPitch` (turn 250). The player's pitch is kept when the clearance leaves a readable boom (`>= 0.32` cells); otherwise the nearest pitch that does is found by bisection — first raising the camera over the character (a wall behind him), then flattening it under a ceiling — and the offset is eased in (0.06 s) and out (0.24 s). Deliberately unlike GTA III, because the report was the camera falling into first person next to walls. |
| Angles are smoothed by `WellBufferMe` (Cam.cpp:369): a **rate- and acceleration-limited** follower — `TargetSpeed = Delta * MaxSpeed`, speed changes by `Acceleration * (TargetSpeed - speed) * dt`, value += speed·dt, speed clamped when it would overshoot. The per-mode constants: `(…, 0.2f, 0.1f, true)` for `Alpha`, `(…, 0.1f, 0.06f, true)` to swing behind the player. | Exponential decays (`1 - exp(-dt/tau)`, `tau` 0.032…0.075 s for yaw/pitch). An acceleration-limited follower is what makes GTA III's camera stop without the little settle our exponential has; **candidate** for a later camera pass. |
| The target point is averaged over the last two frames (`DoAverageOnVector`, Cam.cpp:978) before the boom is laid out; `TargetCoors.z += fTranslateCamUp (0.8)` before and `-= 0.8` after the boom so `Alpha` is measured about a point above the head. | Focus is the raw sprite position (+`kFocusHeight` 0.46); the eye height is eased separately (`sEyeZSmooth`, faster up 0.42 than down 0.16), which covers ramps and kerbs. |
| Pitch limits while walking towards the camera (`AlphaLimitUp/Down` = ±15° + 12° when `|BetaDiff| < 25°` and moving, Cam.cpp:1338) — the view does not tilt to the sky when running at the camera. | Not implemented; the mouse pitch clamp already keeps the view shallow (default −0.06). |
| Mode changes blend two camera states (`Cams[0]`, `Cams[1]`) with `m_uiTransitionStart/Duration` (`CCamera::Process`, Camera.cpp:363). | Our view change is `SwoopCamera` (yaw/pitch/distance interpolated from the top-down pose to the TPP pose on an eased clock); the principle is the same. |
| `CCam::Process_FollowPed_Rotation` (keyboard look, no mouse, Cam.cpp:1046) is the same query with `MinDist/MaxDist` 2.0…2.0+zoom and `BaseOffset = 0.75`, plus the camera swinging behind the player while shooting (`m_fTargetBeta = TargetOrientation` when `Shooting`). | Ours is mouse-first (twin stick aims with the camera yaw); no auto-centre behind the player while shooting — **candidate** for a twin-stick option. |
| `CWorld::pIgnoreEntity = CamTargetEntity` around the line-of-sight test (the player's own body must not count as a hit). | `CameraBlocked` only tests the map, never entities, so there is nothing to ignore. |
| Vehicle cameras are separate routines (`Process_FollowCar`, `Process_FollowCar_SA` with a short history of target positions and a "height increase" multiplier). | One `BuildCamera` for foot and vehicle; only `sDistanceScale` (2.5) and `kTankPitch`/`kTankFocusLift` differ. |

## Other GTA III systems worth knowing about

- **Fixed-step simulation with frame interpolation**: the game runs at 30 Hz (`CTimer::GetTimeStep`, `GetLogicalFrameFraction`) and
  renders the interpolated state; every camera constant above is per 1/30 s. Ours runs the game at its own tick rate and
  smooths the *view* in wall-clock seconds (`sWalkDt`), which plays the same role.
- **`CCullZones::CamStairsForPlayer`, `CamStairs`/garage cull zones** (Camera.cpp:690): named regions where the camera
  takes a different rule. We have no zone system; the "under a ceiling" condition of `BestBoomPitch` comes from the map
  blocks instead.
- **First-person modes with near-plane clipping** (`ClipIfPedInFrontOfPlayer`, Cam.cpp:360): only in the sniper /
  1st-person weapon modes, not in the chase camera.
- **Camera shake** (`CCamera::CamShakeNoPos`, Camera.cpp:700) is a per-frame offset with a decaying force, separate from
  the camera position — we do not shake the camera at all.
- **HUD/radar math in `CUserDisplay` and `CHud`**: our minimap and HUD are already re-implemented from GTA2's own data,
  nothing to take from there.
- **Saved camera state across save games** (`CCamera::Save`/`Load`): not relevant to GTA2's save format.

## What was actually changed here because of this reading (turn 250)

`BuildCamera` in `Source/3D/frame3d.cpp`:

1. The old discrete "readable distance" ladder (39 fixed 0.04 rad lifts, first fit wins — the jump the user saw) was
   removed. `BestBoomPitch` replaces it: bisection on the pitch offset (6 steps), lift first (`kCameraLiftMax` 1.60
   rad, clamped at −1.50) then duck (`kCameraDuckMax` 0.70 rad, never past level).
2. The fit offset is eased as a state (`kCameraLiftIn` 0.06 s to get out of the way, `kCameraLiftOut` 0.24 s to come
   back), and the distance is measured again at the pitch actually drawn, so the eye never sits in geometry.
3. The boom length is eased in both directions (`kCameraBoomIn` 0.05 s / `kCameraBoomOut` 0.30 s) with a hard cap at
   `clearance + kCameraWallRadius`, so a wall arriving does not snap the view but cannot be passed either.
4. `REG2_3D_CAMDBG=2` logs every frame's view yaw/pitch, boom length and eye/focus for a jump measurement.
