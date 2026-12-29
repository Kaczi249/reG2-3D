# Port candidates from Grand-Theft-Auto-2-Recompiled — separate plan (turn 421)

Source reviewed: https://github.com/almost-drowned-rat/Grand-Theft-Auto-2-Recompiled at commit `994aeb20`
(2026-12-18, "Menu styles: CLASSIC / MODERN"). Licence of that project: **MIT** for the port (`LICENSE`), GPL-3.0
only for its Linux launcher (not needed here), no game data and no game code in the repository; UI/button drawings
and the radio-noise sample are CC0, the fonts SIL OFL. Their `docs/re/*.md` (17 files, 5712 lines) are their own
reverse engineering of the 2004 freeware `gta2.exe`; their features live in `src/*.c` (~35 modules, ~29k lines of
own code plus ~54k lines of generated asset tables).

This plan is **separate from the main task list** ([STATUS-3D.md](STATUS-3D.md), `Open items`): it lists what of that version is worth porting into
reG2-3D, in what order, and where it would land in our tree. It does not change the 3D task queue.

## 0. Status and the next session (turn 493)

> **Closed on 2026-12-29 (the owner's decision): nothing more of this plan is to be ported.** The table below is the
> final state. Checked that day: no item is half-made in the code — there is no `osk.cpp`, no `shader_packs.cpp`, no
> CAMERA PAN or TURRET AIM setting, no function mapping; what the table calls done is in the game. The "next
> session" list under the table is kept as a record only.

The plan is worked through in the order of §7; the table is the state after turn 492. Every item's detail (numbers,
files, verification) is in its own "Status" line below.

| item | state | turns | our code |
| --- | --- | --- | --- |
| P1.1 save anywhere + slots + autosave + air rescue | done | 422 | `port/src/saveany.{hpp,cpp}` |
| P1.2 gore: keep bodies, bigger pools, longer blood, footprints | done | 433 | `port/src/gore.{hpp,cpp}` |
| P1.3 sprint + jump assist | done; the `gCheat*` cheat switches are the MOD MENU's CHEATS page (t986, `port/src/modmenu.cpp`); not taken: the second stamina preset | 425 | `port/src/playextras.{hpp,cpp}` |
| P1.4 camera distance, distance at speed, look ahead (3D view) | done | 436 | `port/src/cameraextras.{hpp,cpp}` |
| P1.5 weather + volumetric fog in both views | done; not taken: per-phase RANDOM toggles | 442 | `port/src/weather.{hpp,cpp}` |
| P1.6 blasts, scorch marks, debris, fog push, neon signs (objects and tiles) | done; not taken: the `neon_mask` glow on the sign texture, the 32-lights-per-polygon note | 449, 453, 461, 465 | `port/src/blastextras.{hpp,cpp}`, `port/src/lights.cpp` |
| P2.1 weapon wheel | done | 472 | `port/src/weapon_wheel.{hpp,cpp}` |
| P2.2 MIXTAPE (own music as a station) | done | 480 | `port/src/mixtape.{hpp,cpp}` |
| P2.2 RADIO DIAL, RADIO OFF, REMEMBER RADIO STATION, the radio bindings | done | 487 | `port/src/radio_dial.{hpp,cpp}` |
| P2.3 ANALOGUE FEEL (dead zone, steering and pedal curves, presets) | done | 488 | `Curved()` in `port/compat/src/pad.cpp` |
| P2.3 PUNCH | done | 492 | `port/src/punch.{hpp,cpp}` |
| P2.3 device button symbols + pad picture (GAMEPAD LAYOUT, PAD PICTURE) | done | 527, 530, 911, 917, 997 | `port/src/pad_layout.cpp`, `port/src/prompts.cpp`, `port_PadKind` in `port/compat/src/pad.cpp` |
| P2.3 mapping by function, CAMERA PAN, TURRET AIM as an option, on-screen keyboard | not started, dropped (the twin stick already points the roof gun) | — | — |
| P2.4 minimap and map extras | not started, dropped | — | `port/src/minimap*.cpp` |
| P2.5 mods | **skipped** (decision, turn 488) | — | — |
| P2.6 RetroArch slang shaders via librashader | not started, dropped | — | new `port/src/shader_packs.cpp` |
| P3.1 CJK languages + full translation packs | not started, dropped | — | `port/src/languages.cpp`, `glyphs.cpp`, stb_truetype |
| P3.2 ped / traffic density 1×–4× | not started, dropped | — | `Source/Char_Pool.hpp` |

**The next session starts with the P2.3 remainder, in this order** (the "Open" list of the P2.3 status below):

1. **Mapping by function** — the rat port's `src/gta2_input.c`: ACTIONs per function instead of the three rebind
   columns, up to two buttons per function, combos, CLASSIC / MODERN / MODERN2 / CUSTOM with 3 custom profiles, a
   keyboard-only and a keyboard + mouse scheme. Our base: the control table in `port/compat/src/pad.cpp`
   (`kNumControls 12`, `kNumBindings 18`: keyboard, pad, alt columns) and the KEYBINDINGS page in
   `port/src/menu.cpp`.
2. **CAMERA PAN** — the right stick pans the game's camera while LOOK AROUND is held (`gta2_input.c` `gta2_pan_held`,
   the right stick feeding look-around directions; our own right-stick 3D camera in `port/3D/frame3d.cpp` is
   already suppressed while the radio dial is open).
3. **TURRET AIM** — the right stick aims the turret in the three turret vehicles. Our twin stick already points
   the roof gun (`port_TwinStickAims` in `port/src/twin_stick.cpp`), so the work is mostly its option and mapping
   (the rat port turns the turret's `Ang16` component directly: `gta2_manual.c` `turret_type`).
4. **Button symbols following the last device** (keyboard / Xbox / PlayStation / Switch) and the **controller layout
   picture** (`assets/ui/pad_{xbox,playstation,nintendo}.svg`, CC0, in the rat repo — to be rendered as PNG in
   `port/resources/`), for the KEYBINDINGS page and the prompts (`port/src/prompts.cpp`).
5. **On-screen keyboard** for text fields typed with a pad (the rat port's `src/gta2_osk.c`, new `port/src/osk.cpp`).

Then P2.4, P2.6, P3.1, P3.2 — and P2.5 only as a data-only overlay if the user asks — plus the open P1.3 / P1.5 /
P1.6 bits listed in the table.

**Per-turn checks:** the hidden run in a game folder with its own registry (`REG2_3D_HIDDEN=1 REG2_3D_NOKEY=1
REG2_3D_API=<port>`, driven with `tools/audit/gameapi.py`), `python3 tools/repo/upstream_report.py --check`,
`python3 tools/repo/rat_watch.py --check`, and the docs (`docs-3d/STATUS-3D.md`, `REFERENCE-3D.md`).

## 1. Why code cannot be copied as it stands

That project is a **static recompilation**: `gta2.exe` (32-bit, 2004 freeware) is lifted x86 → C by the author's
`winrecomp` toolkit, and their own code reads/writes the game through guest addresses (`wr_rd32(0x00673E2C)`),
wraps the lifted functions (`sub_0041FC20`) and calls back into them. Our fork is the **decompiled C++ source**
(`Source/`, gta2_re classes and enums) with our port layer in `port/`. So:

- their hooks (`gta2_manual.c`: 1959 lines of wrappers around x86 functions) translate into edits of the named
  classes (`Source/ScriptManager.cpp`, `Source/Ped.cpp`, `Source/Camera.cpp`, `Source/Char_Pool.hpp` …), usually
  much simpler than their wrapper code;
- their `docs/re/*.md` are the **specifications** worth importing almost verbatim (they contain verified addresses,
  field layouts, caps, timing constants, side-effect tables — the same facts our decompiled source has, but written
  down as behaviour);
- their feature modules (`gta2_*.c`) are readable reference implementations (MIT): algorithms, constants, tuning,
  data tables and UI flows can be ported with attribution. Per-repo rule stays: new code goes into `port/src/` (2D
  port layer) or `port/3D/` (3D layer); hooks in `Source/`/`port/` get the `reG2-3D` marker and the ledger entry;
- pure-algorithm helpers (`tools/gxt.py`, palette/scroll/decoder helpers, asset SVGs) can be taken almost directly.

Attribution when code is ported: a header comment `Port of GTA 2 Recompiled (MIT, almost-drowned-rat) <file/src>`
and a copy of their MIT licence under `docs-3d/reference/rat/LICENSE`. Rendered assets keep their own CC0/OFL notes.

## 2. What reG2 / reG2-3D already has (do not re-port)

Before choosing, both feature sets were compared against our `port/src/` and `docs-3d/REFERENCE-3D.md`
(`PortSettings::Id` in [settings.hpp](../port/src/settings.hpp), module headers):

| area | already in reG2 / reG2-3D |
| --- | --- |
| lighting / graphics | CLASSIC/ENHANCED preset, true colour, per-pixel lighting, headlights, light effects, shadows, ambient occlusion, bloom, anti-aliasing, fire effects (smoke, embers, heat haze), gun effects, screen-space post (DOF, motion blur, god rays, lens flare), phase-1 3D shaders |
| day / night | DAY-NIGHT CYCLE, cycle length, start time, HUD clock; 3D sun/moon/sky/stars/clouds and lamp lighting |
| blood | BLOOD EFFECTS: blood on cars, bloody tyre tracks, feet through pools, bullet spatter, pools (`blood_effects.cpp`, 800-tick life as the original) |
| frames / display | frame limit to 240, interpolation of extra frames, V-Sync, aspect ratio to 32:9, HUD scale, safe area, FPS counter, minimap skins (scanner / radar), 3D renderer switch |
| radio | stations cycling (F1/F2, RADIO line in the pause), 3D sound |
| saves | church saves per city, autosave, retry jobs, frenzy respawn, RESUME SAVED STATUS with city tabs |
| map | minimap, MINIMAP ONLY, city MAP with districts/gangs/legend/zoom/waypoint/explored streets, 3D radar (`port/3D/radar3d.cpp`) |
| controls | complete gamepad, analog driving, twin stick + aim camera, vibration/rumble, touch controls, rebindable keys in 3 columns |
| languages | game's GXT + own translations (pl, nl, pt_BR, pt_PT, ru, tr, uk) with `<code>.txt` overlays and composed glyphs |
| extras | infinite lives, exploding scores, 1.03 script fixes rebuilt byte-for-byte (`script_versions.cpp` — stricter than their in-memory patches), multiplayer netcode, Android/web builds |
| 3D | the whole TPP layer: models of 83 cars/3 peds/props/weapons, baked world, Vulkan/GL passes, lights/shadows, pause menu with MAP/LOAD/etc. |

## 3. Feature candidates (ranked)

Effort: **S** ≤ 1 turn, **M** 1–3 turns, **L** 3+ turns. "Source" = files in the reviewed repo; "Lands in" = our
files.

### P1 — high value, small/medium, low risk

#### P1.1 Save anywhere + slots + autosave before a job + air rescue (fall recovery)
- **Source:** `src/gta2_saveany.c` (816 lines), `docs/re/save_anywhere.md` (74).
- **What it gives:** SAVE GAME in the pause menu (free, 10 slots `player\anyslotN_S.svg`, overwrite confirm),
  autosave `player\autoslotN.svg` just before a job starts (teleport phone candidate + 20 s window), LOAD GAME /
  RESUME picks the newest of church/autosave/slots; the game's own `SaveGame` already stores the player's real
  x/y/z — the spawn handler snaps x/y to a block centre, so the port puts the player back on the exact position
  after the ped exists (this also fixes ramp saves falling under the street); "air rescue": a fall of ≥ 0.75 block
  in one tick is logged (`fall:` lines) and the player is put back on the last standstill safe spot or the nearest
  standable cell from the map (`gta2_saveany.c` 264–460).
- **Lands in:** `Source/ScriptManager.cpp` `SaveGame`/`LoadSave` (lines ~351/439), `Source/Player.cpp` spawn,
  `port/src/saves.cpp` (`PortSaves::Entry`/`List`), `autosave.cpp`, `retry.cpp` (job-start hook), `port/src/
  pause_menu_gta2.cpp` (our six-tab pause: GAME tab), `source/map_0x370.cpp` block/ground query for the rescue.
- **Gates:** single player only for the rescue and for any position change; new file names stay outside the church
  save so the network data check and the original save format are untouched.
- **Effort:** M (1–2 turns). **Risk:** low.
- **Status (turn 422, commit `d7a12f0cf`): done** in `port/src/saveany.{hpp,cpp}` — 10 manual slots, pause GAME
  tab SAVE GAME row (slot value, blocked-reason help, wheel/arrows pick, Select saves), manual slots in the load
  lists (`PortSaves::Kind::kManual`), air rescue + wall rescue in `AfterStep`. Not done from this item: the
  autosave just before a job starts, and the overwrite confirmation.

#### P1.2 Gore extras that reG2 does not have: keep bodies, bigger/longer pools, drift blood, per-car chance, footprint modes
- **Source:** `src/gta2_gameplay.c` (596; KEEP BODIES: reset the off-screen counter, keep max 40 bodies within 24
  blocks, do not count kept bodies against ped caps; MORE BLOOD: ~1 pool in 4 drawn 1.6×, life ×2 + pale stain),
  `src/gta2_bloodtracks.c` (674; fresh/dry/pale stages, `LEN_MIN/MAX` 1.2–5.0 blocks of blood on tyres, NPC and
  player cars each with a chance in 5 % steps, drift skid marks out of a pool), `src/gta2_footprints.c` (226;
  stride 0.17, 8 prints from a fresh pool, fresh 900 ticks / dry 450), `docs/re/enhancements.md` §2.
- **Our base:** `port/src/blood_effects.cpp` already draws tracks, feet through pools, spatter, drops and
  `BloodPool`s (32 pools, 800 ticks). Missing are the **switches and the tuning**: KEEP BODIES, BIG POOLS, longer
  life/drying, drift blood, per-car chances, FOOTPRINTS (OFF/PLAYER/NPC/ALL), blood colour from the pool.
- **Lands in:** `Source/Ped.cpp` (off-screen removal, `mOffscreenCounter` ~4289/4534), `ParticleManager` pool life,
  `port/src/blood_effects.cpp`, `port/src/settings.cpp` + menu pages + `_ui.txt` keys.
- **Effort:** S–M. **Risk:** low (visual only; RNG must be the port's own, never the game's — the netcode checks
  game random state).
- **Status (turn 433): done** in `port/src/gore.{hpp,cpp}` — KEEP BODIES, BIGGER POOLS (percent slider), LONGER BLOOD
  (x2 life + 40 s stain), FOOTPRINTS (OFF/PLAYER/NPC/ALL), blood tracks 1.2-5.0 blocks; GORE group in the GRAPHICS
  page. Not done from this item: per-car chances for drift skid marks out of a pool, the eye-catching colour of the
  footprint taken from the pool's freshness, and the 3D fade of the pale stain (the decal path has no tint).

#### P1.3 Sprint with stamina bar, jump assist, cheap cheat switches
- **Source:** `src/gta2_state.c` lines 81–260 (`SPRINT_FACTOR 1.4`, presets: 2.5 s run / 2.5 s delay / 8 s refill and
  3.5 / 0.5 / 3, lock until released and full again, bar position; `JUMP_ASSIST_FACTOR` ≈ +15 % on air speed),
  `docs/stick_feel.md` (analogue tuning; the feel part belongs to P2.3).
- **Lands in:** `Source/Ped.cpp`/`char.cpp` movement step (walk speed scale, airborne speed), `port/src/
  frame_loop.cpp` input/tick, HUD bar in `Source/Hud.cpp` hook or `port/3D/tpphud.cpp`, settings/menu.
- **Cheats as switches:** the game's `gCheat*` flags (`Source/Frontend.cpp`, `Source/debug.cpp`, e.g.
  `gCheatMiniCars`, `gCheatAllGangMaxRespect`) exposed as menu switches (reG2 has only INFINITE LIVES).
- **Gates:** single player only (netcode lockstep), like the rat port.
- **Effort:** S–M. **Risk:** low.
- **Status (turn 425): sprint + jump assist done** in `port/src/playextras.{hpp,cpp}` (1.4× / 2.5 s / 2.5 s delay /
  8 s refill / lockout, 1.15× jump, top-centre stamina bar, SPRINT binding LShift / L3, `kSprint` + `kJumpAssist`).
  Not done from this item: the cheat switches (`gCheat*` as menu options) and the second stamina preset.

#### P1.4 Camera extras: zoom-to-factor, distance at speed, look-ahead car camera
- **Source:** `docs/re/camera_distance.md` (243), `src/gta2_manual.c` (camera lead ~1350–1362), options
  `OPT_CAMERA_DISTANCE`, `_CAR`, `_SPEED`, `OPT_IZOOM`, `_CAR`, `OPT_ZOOM_SPEED`, `OPT_LOOKAHEAD`.
- **Key facts:** the steady-state zoom is one constant (0.8875, `[0x5E3EB4]`); scaling it by 1/F moves culling,
  spawn/removal and drawing together and the game's own smoothing glides there; at F = 2 the visible area is 4×,
  the ped/traffic caps stay → streets look emptier (pair with P1.7) and the block renderer's 1500-tile list can
  overflow (check before allowing 2×); in a car the follow code already leads by speed; the rat option
  LOOK-AHEAD makes the lead configurable and CENTRED removes it.
- **Lands in:** `Source/Camera.cpp` (zoom/height/lead fields), `port/src/settings.cpp` (`kZoom`/`kCarZoom`/
  `kCarCamera` exist), `port/3D/frame3d.cpp` `BuildCamera`/`PollMouse` if the same options should drive the 3D
  chase camera (distance at speed, look-ahead).
- **Effort:** S–M. **Risk:** low–medium (camera side effects; verify spawns and tile peaks).
- **Status (turn 436): the 3D view's part is done** in `port/src/cameraextras.{hpp,cpp}`: CAMERA DISTANCE (60..200 % of
  the 3D boom), DISTANCE AT SPEED (+25 % at top speed), LOOK AHEAD (up to 1.2 blocks ahead of the car), in the VIEW
  group of the DISPLAY page and off in network games. The classic top-down camera needed nothing new: the game's zoom
  constant is already scaled by CAMERA ZOOM / CAR ZOOM / CAR CAMERA. Not done: a separate top-down factor
  independent of the zoom steps (equivalent to them). The watch script for this source repo is `tools/repo/rat_watch.py`.

#### P1.5 Weather / fog made of the game's own cloud sprites
- **Source:** `src/gta2_weather.c` (259; density 0..3 wanders to a target, modes ALWAYS / RANDOM / BY TIME OF DAY,
  strength LIGHT/MEDIUM/THICK, runs on game ticks and pauses with the game, own RNG), `src/gta2_fog.c` (379; the
  pictures are the .sty's own cloud frames 438–445 (white-teal), 319–320 (grey puffs), 410–411 (pale dust):
  alpha = brightness, ×4 upscale + blur, wisps at several heights drifting with the wind, fading in/out, a thin
  full-screen veil, lit by the world light — dark at night).
- **Lands in:** new `port/src/weather.cpp/.hpp` (state machine + RNG, like the rat code) + a hook in the top-down
  map draw (`port/renderer/gbh_api.cpp` or the GL/Vulkan 2D path); for the 3D view: `uFogDensity` and the sky fog
  in `port/3D/shader/core.glsl` + wisps as billboards in `port/3D/frame3d.cpp`; settings page + `_ui.txt`.
- **Value:** the top-down and 3D atmosphere both; pairs with day/night.
- **Effort:** M (top-down) + M (3D). **Risk:** low (purely visual, own RNG).
- **Status (turn 442): done** in `port/src/weather.{hpp,cpp}`: the state machine (ALWAYS / RANDOM / NIGHT, LIGHT /
  MEDIUM / THICK, own RNG, the game's clock), the WEATHER page of OPTIONS (`port_weather`, `port_weather_mode`,
  `port_fog_strength`), the cloud frames 438–445 / 319–320 / 410–411 in one soft 512² atlas drawn through
  `port_DrawMinimap` slot 63 in the top-down view (wisps + veil, `MapRenderer::Draw`), and in 3D a volumetric
  `SceneFog` in the shared shader core (uniform haze + a height layer integrated in closed form + drifting noise
  banks + the sun's forward scattering) whose density the weather drives through `PortPass3D::SetFogScale`, plus
  wisp billboards around the view (`PortModels3DDraw::AddEffect`) and the pass's own `overcast`/`fog` presets.
  Not done: per-phase RANDOM toggles, fog pushed by blasts and lit by fires (P1.6), rain/snow.

#### P1.6 Explosion extras and lighting tuning
- **Source:** `src/gta2_blast.c` (689; SMOKE AFTER A BLAST, SCORCH MARKS on ground tiles (fade after a minute),
  DEBRIS OFF/FEW/MANY (pieces of the car, half in its paint colour, glowing at first with ember trails, bounce, lie
  30 s), blasts push the fog), `src/gta2_carfire.c` (315; per-stage chance for burning-car smoke; flame-on-car
  test to tell a fire from a muzzle flash), `src/gta2_fx.c` (144; embers), `src/gta2_lights.c` (251; car lamp
  lights from the lamp deltas: headlight pools, brake/tail glow, sirens, roof lamps), `docs/re/lighting.md`
  (134; per-pixel lighting design: up to 32 lights per polygon, light-type fall-offs, traffic-signal lights made
  small and strong, **neon-sign heuristic** (many bright saturated texels, many dark, few mid tones → emissive +
  a light in front), bloom, muzzle/fire light classes), `docs/re/car_lights.md` (86; where lamp deltas live in the
  .sty).
- **Our base:** `fire_smoke.cpp` (wisps/embers over burning cars, wrecks, fires, molotov, blast plume),
  `heat_haze.cpp`, `shot_flash.cpp`, `lights.cpp`, `gun_fx.cpp`, and the ENHANCED preset already covers most of
  the lighting list. Genuinely missing: cloud shapes (mushroom / plume / column / random — we have one plume),
  scorch marks, debris in car paint, fog push, per-stage smoke chance, neon-sign heuristic (compare with our
  `lights3d.cpp`/`lighting3d.cpp`), the 32-lights-per-polygon tuning note.
- **Lands in:** `port/src/fire_smoke.cpp`, `shot_flash.cpp`, `lights.cpp`, `port/3D/frame3d.cpp` (3D billboards
  and ground decals), `port/3D/shader` fog push, settings/menu.
- **Effort:** M. **Risk:** low–medium (performance at night; measure like turn 242).
- **Status (turn 449): the blast pictures are done** in `port/src/blastextras.{hpp,cpp}`: the blasts found in the
  explosion pools (their place read once an attached explosion has been carried onto its car), SCORCH MARKS (soot
  atlas, top-down through `port_DrawParticles` slot 3 and a flat effect quad in 3D, a minute then fading), DEBRIS
  OFF / FEW / MANY (car paint sampled from its own sprite palette, shards + embers, bouncing and lying 30 s; the
  casing billboard in 3D), and the blasts / fires in the fog (`PortFireSmoke::Haze`, blasts push the weather's
  wisps and light them orange, fires light and thin them). Settings are registry keys (`port_scorch_marks`,
  `port_debris`) for now — the menu rows wait for the ADVANCED page's own edit to settle.
  **Turn 453:** the 3D view got its own effect textures (`port/3D/models3d_draw.cpp` slots 6 soot and 7 shard,
  replacing the smoke-puff and casing stand-ins) and the BLAST CLOUD shapes arrived: COLUMN / MUSHROOM / PLUME /
  RANDOM billows ported from `gta2_blast.c` (`port_blast_cloud`, default MUSHROOM; `REG2_3D_BLASTPLUME=1|0`), drawn
  through `port_DrawParticles` slot 5 in top-down and the renderer's smoke billboard (`AddEffect` slot 0) in 3D.
  **Turn 461:** the menu rows arrived — an **EXPLOSIONS** page of OPTIONS (`kExplosionPage`, settings
  `kScorchMarks`/`kDebris`/`kBlastCloud`, translations `r2_396`..`r2_413`, `blastextras.cpp` reads `PortSettings`) —
  a burning car's smoke is rolled once per stage (`fire_smoke.cpp` `mSmokes`, the rat port's `gta2_carfire.c`) and
  NEON SIGNS light the street: `port/src/lights.cpp` `NeonTexture`/`NeonLights` classifies the map objects' sprite
  textures with the `lighting.md` heuristic and adds a 1.9-block coloured light, in the top-down view
  (`PortLights::Submit`) and in 3D (`GatherFrameLights`, `PortFrameLight::mPriority` ×3 so the small sign survives
  the frame's 256-light cut). The rat docs are vendored in `docs-3d/reference/rat/` (section 4 below).
  **Turn 465:** the neon heuristic reached the 64×64 **world tiles** too (`NeonTileTexture`, the rat port's
  `gbh.c` `neon_classify` thresholds; lights merged per sign and sized like its `gbh_synth_add`): the top-down view
  records them from the game's own tile quads (`port/renderer/gbh_api.cpp` `DrawTileImpl`, `NeonTileFace`, double
  buffered) and the 3D world from its bake (`port/3D/world3d.cpp` `CaptureTriangle`, `NeonTileTriangle`), 16
  tile signs in the top-down view at 84.5, 110.5 and 24 city-wide after the bake. Still not done: an emissive glow
  on the sign texture itself (`gbh.frag`'s `neon_mask`), the 32-lights-per-polygon note.

### P2 — medium / large features

#### P2.1 Weapon wheel (GTA V style)
- **Source:** `src/gta2_wheel.c` (472), `docs/re/gameplay_input_pause.md` (weapon slots `player+0x718`, current
  `+0x788`, HUD icon sprite type 6 frame 85+type).
- **Design to port:** closed pie around the screen centre, one slice per carried weapon (pictures shrink to fit);
  right stick points, NEXT/PREVIOUS steps (keyboard path), release takes it; in a car a top slice toggles the
  car's weapons; single-player slow motion ×1/4 while open; the selection reaches the game as normal NEXT/PREVIOUS
  weapon presses so the netcode stays lockstep-safe.
- **Lands in:** `Source/Player.cpp`/`Weapon.*`, HUD/enum icons (`Source/Hud.cpp`, our `port/3D/tpphud.cpp` and
  `hud_sa.cpp`), `port/compat/src/pad.cpp` input, tick divider in `port/src/frame_loop.cpp` (single player), menu
  page + `_ui.txt`.
- **Effort:** M (1–2 turns). **Risk:** medium (slow motion vs interpolation/network).
- **Status (turn 472): done** — `port/src/weapon_wheel.{hpp,cpp}`: the closed pie with a picture per weapon (one
  shared picture factor, ammo under it, the hub naming the pointed one), the right stick pointing, NEXT / PREVIOUS
  stepping, the in-car WEAPONS / VEHICLE toggle, slow motion ×4 through `PortWeaponWheel::StepUs` in
  `port/src/frame_loop.cpp`, the weapon set at once in single player and by ordinary NEXT / PREVIOUS presses in a
  network game (the HUD shows the weapon wanted meanwhile), the input word edited in `do_network_and_local_inputs`.
  Controller: our own pad layer (`compat/src/pad.cpp`) carries the control — a new binding 16 **WEAPON WHEEL**
  (keyboard T, pad LB shared with PREVIOUS WEAPON: hold 250 ms = wheel, tap = previous), shown in KEYBINDINGS;
  the rat port's scheme system was not copied (see `docs-3d/REFERENCE-3D.md`, "WEAPON WHEEL"). Settings WEAPON WHEEL /
  WHEEL SLOW MOTION in the ADVANCED page's PLAY group (`port_weapon_wheel`, `port_weapon_wheel_slow`).
  Not exercised in the hidden run: the in-car toggle and a real network switch.

#### P2.2 Radio dial / list + MIXTAPE (own music as a station)
- **Source:** `src/gta2_radio.c` (466), `src/gta2_mixtape.c` (516), `docs/re/radio.md` (350), `assets/sfx/
  radio_noise.wav` (CC0), `assets/ui/car_radio.svg` (MIT).
- **Knowledge to port (from radio.md):** the radio is geographic — up to 5 transmitter slots (`mgr+0x5468`, 0x1C
  bytes each: station number n = `data\gtaudio\n.wav`, x/y, mono/stereo ranges), slot 0 is station 1 city-wide,
  the rest come from script opcode 0x11F; per-level station order table (wil 1,5,7,6,2 · ste 1,5,8,9,3 · bil
  1,10,11,5,4); signal function (Manhattan distance, full within 7/8 range, else linear); retune static 15–29
  ticks; per-car remembered station; stations absent for police/no-radio models; the change request is one byte
  (`mgr+0x5504`).
- **IMPORTANT — design to port:** TUNE knob (continuous 87.5–108.0 MHz with station lock ±0.3 and MIXTAPE past
  108.8) or LIST, real static sample (CC0) between stations, REMEMBER RADIO STATION, RADIO OFF as a station,
  MIXTAPE: every folder under `media/` is an album (MP3 / FLAC / Ogg / WAV, `.m3u` order), source ALL/album,
  order/shuffle, virtual play head advancing with game ticks (so the song is somewhere later when you come back).
- **Lands in:** `Source/root_sound.cpp` / `sound_obj.cpp` (radio stream, station number, remembered station),
  `port/compat/src/miles*.cpp` (OpenAL audio), `port/src/pause_menu*.cpp` (RADIO line), new `port/src/
  mixtape.cpp` (scan + playlist + decoders), settings.
  **New dependencies:** single-header decoders (dr_mp3, dr_flac, stb_vorbis — public domain/MIT) under
  `port/3rdParty/`.
- **Effort:** M–L (2 turns). **Risk:** medium (audio thread, decode performance).
- **Status (turns 480 and 487, done):** `port/src/mixtape.{hpp,cpp}` with the decoders vendored in
  `port/include/3rdParty/media/` (dr_mp3 / dr_flac / dr_wav / stb_vorbis, unmodified, README with licences):
  `media/` folders as albums (`.m3u` order, lengths probed), playlist by `port_mixtape_source` / `port_mixtape_shuffle`,
  MIXTAPE as a station after the game's five (next past the last / prev before the first turns it on, a station key
  while on leaves to the first station that way, the game's own station stays running muted), per-car memory `0xFA`
  in `Car::mEmitterStatus`, a virtual play head on the game tick (runs while off / out of the car / paused, wraps),
  mixed in `miles.cpp`'s `AudioCallback` at the CD volume, the RADIO line showing the song (`pause_menu.cpp`'s
  `StationName`), `REG2_3D_MIXTAPEDBG` / `REG2_3D_MIXTAPETEST`. Turn 487 added `port/src/radio_dial.{hpp,cpp}` (hold
  NEXT STATION 250 ms in a car: KNOB or LIST, 87.5–108.0 MHz with the level's receivable slots in cycle order, RADIO
  OFF at 86.6 and MIXTAPE at 108.8, ±0.3 lock, the game's own static between stations, slow motion, the tune walked
  through the game's station change), RADIO OFF as a station (car memory `0xFB`), REMEMBER RADIO STATION, the
  bindings (NEXT STATION default pad L3 tap/hold, stations on mouse 4/5) and the SOUND page's RADIO group (RADIO
  DIAL, RADIO TUNING, REMEMBER RADIO STATION, TURN RADIO OFF, MIXTAPE SOURCE, MIXTAPE ORDER); `REG2_3D_RADIODBG` /
  `REG2_3D_RADIOTEST`. The rat port's CC0 static sample was not needed: the game's own retune static plays.

#### P2.3 Controls: custom mapping by function, analogue feel presets, button style/pad view, on-screen keyboard
- **Source:** `src/gta2_input.c` (2005; ACTIONs per function, CLASSIC / MODERN / MODERN2 / CUSTOM; up to two buttons
  per function; button combinations LB + A; 3 custom profiles; keyboard-only and keyboard + mouse schemes; PUNCH
  and CAMERA PAN), `src/gta2_feel.c` (428; walking/steering/trigger presets, dead zones, curves, smoothing, error
  diffusion for the 3-state steering byte), `docs/stick_feel.md` (80), `docs/re/gameplay_input_pause.md` (434),
  `src/gta2_padview.c` (93), `assets/ui/pad_{xbox,playstation,nintendo}.svg` (CC0), `tools/make_prompts.py`,
  `src/gta2_prompts.h` (Kenney Input Prompts, CC0; PS1 recolour), `src/gta2_osk.c` (71) + menu OSK.
- **Our base:** gamepad, analog driving, twin stick, vibration, 3 columns of rebindings (`menu.cpp`), prompt
  pictures (`port/src/prompts.cpp`).
- **Missing to port (split into 3 turns):**
  1. mapping by function with 2 buttons/function, combos, 3 profiles (keyboard + pad);
  2. analogue feel presets + dead zone/curve/smoothing, PUNCH, CAMERA PAN;
  3. button symbols switching with the last device (Xbox/PS/Switch/keyboard), controller layout picture, OSK for
     text fields with a pad.
- **Lands in:** `port/compat/src/pad.cpp`, `dinput.cpp`, `port_platform.hpp`, `port/src/menu.cpp`, `prompts.cpp`,
  `twin_stick.cpp`, `port/resources/prompts_atlas.py` (+ new prompt art), `_ui.txt`.
- **Effort:** L (3–4 turns). **Risk:** medium (input code is shared by 2D, 3D and touch).
- **Status (turn 488): slice 2 started — ANALOGUE FEEL done** on the CONTROLS page: ORIGINAL / SMOOTH / SNAPPY /
  HEAVY (+ CUSTOM) presets for the steering's dead zone and curve, and the STEER DEAD ZONE, STEER CURVE and PEDAL
  CURVE numbers (`port_steer_dead`, `port_steer_curve`, `port_pedal_curve`; `Curved()` in `compat/src/pad.cpp`).
  ORIGINAL is what the port had (25 %, straight), so nothing changes until a preset is picked. Turn 492 added
  **PUNCH**: the `PUNCH` setting on the CONTROLS page (`port_punch`, off), control 17 (key G, pad X shared with HORN
  OR TAUNT while on) and `port/src/punch.cpp` — the attack bit in the local word, the weapon left out of the ped's
  hands and `SetAttacking` as with fists; on foot, single player. **Open:** mapping by function with two buttons and
  3 profiles, CAMERA PAN (the right stick panning while LOOK AROUND is held), TURRET AIM, button symbols following
  the last device with the pad picture, the on-screen keyboard.

#### P2.4 Minimap and map extras
- **Source:** `src/gta2_radar.c` (1594), `src/gta2_radar_map.c` (309), `docs/re/minimap.md` (452).
- **Worth taking:** map picture from `.gmp`/`.sty` at 4 px/block, see-through upper lids show the lid below; free
  position (X/Y 0–100 %), size, zoom, shape (round/square/wide); a switch per symbol category (missions, places
  (churches/garages), tokens, weapons, bonuses, frenzy, police); the game's own arrows: OFF / AT PLAYER / NEAR
  TARGET / ON MINIMAP / BOTH, arrow distance 0–100 %, tutorial arrows off, level-exit arrow on its own, gang
  arrows / phones transparency; full-screen OPEN MAP style with zoom steps and legend panel; progress list (score,
  jobs per gang, missions, kill frenzies, tokens). Field tables for objects (phones 0xB0–0xB5, collectables
  200–244, token 266), churches (script 0x1B6 rect), garages (model 130), cranes, zones type 16/20 and the arrow
  manager (17 × 0x7C) are in minimap.md.
- **Lands in:** `port/src/minimap.cpp`, `minimap_data.cpp`, `minimap_look.cpp`, `city_map.cpp` (+ hooks in
  `Source/Hud.cpp`/arrows already shared), `port/3D/radar3d.cpp` for the 3D radar; settings page.
- **Effort:** M (2 turns). **Risk:** low–medium (HUD/UI layout; our pause menu MAP has its own layout).

#### P2.5 Mods system (data mods first, native API later)
- **Source:** `src/mods/gta2_mods.c` (547), `gta2_mod_api.h` (9 KB), `docs/mods.md` (125), `examples/mods/hello`
  (MIT), `examples/mods/rtx-remix` (MIT, renderer mod example).
- **Design:** every folder in `mods/` is a mod (folders starting with `_` or `.` are off); `mod.ini` (name,
  version, author, description lines, `plugin.windows` / `plugin.linux`); mods listed under OPTIONS > MODS with
  ON/OFF + their own options, data-only mods always on; a code mod is a shared library exporting
  `gta2mod_entry(version, host)`; OFF until the player switches it on (loaded from next start, RESTART NOW /
  LATER); a **renderer mod** may draw the game instead of the port's renderer (RTX Remix demo).
- **Adaptation for us:** no guest memory — a C ABI host exposing our own functions and game registries (typed
  accessors instead of `wr_rd32`); start with data mods = a virtual file overlay in our game-data open path
  (`data/`, `.gmp`, `.sty`, `.scr`, `.gxt`, sounds) + `mod.ini` + per-mod options page; then code hooks into the
  layers we own (HUD, 3D model/effect hooks, `PresentTpp` as the "renderer" entry). The rat API is tied to x86
  calls (`call_guest`) and cannot be copied; its manifest/menu/loading design can.
- **Lands in:** file layer of `port/compat/` (+ `$GTA2_DIR`/`RECOMPLAUNCHER_DATA` data reads), `port/src/menu.cpp`
  (new MODS page), new `port/src/mods.cpp`, `port/CMakeLists.txt` (dynlib loading).
- **Effort:** L (data mods M; API L). **Risk:** medium (loading untrusted code, crash isolation; changes to data
  loading must not break the original file paths).
- **Decision (turn 488): skipped for now.** A mod made for GTA 2 Recompiled is a shared library built against that
  port's recompilation host (`src/mods/gta2_mod_api.h`: `guest_base + VA` memory, `call_guest` into the emulated
  gta2.exe at its disassembly's addresses, the recompiler's `gbh_*` / `Vid_*` renderer interface for renderer mods
  such as RTX Remix). reG2-3D is the decompiled source compiled natively — no guest addresses, no 32-bit guest
  pointers, no such renderer interface — so those mods (code or renderer) cannot load here; porting the API would
  mean defining our own host ABI for new mods only. The portable part is a data-only overlay (a `mods/<folder>/`
  replacing files under `data/`), which needs no rat API: do that on its own if the user wants data mods.

#### P2.6 RetroArch slang shaders via librashader
- **Source:** `src/gta2_shaders.c` (433); shader packs in `shader/` (folders or one `.zip`, unpacked once to
  `data/shaders`), preset browser, per-preset parameter storage (FNV-1a key).
- **What it gives:** CRT, scanlines and the whole libretro slang collection as post-processing.
- **Lands in:** the final image before present — our Vulkan present pass (`port/3D/shader/present.frag.glsl`,
  `vk3d.cpp` present) and the 2D GL present (`port/renderer/gl_renderer.cpp`); new `port/src/shader_packs.cpp`
  (browser + settings) + a `librashader` build dependency (MPL-2.0; their `port/packaging` shows how they ship
  it; our `build/tools` builds third-party deps from source).
- **Effort:** L (2–3 turns). **Risk:** medium–high (build integration, two present paths, must not disturb our
  own post chain and UI bypass; measure frame time).

### P3 — larger / optional

#### P3.1 CJK languages and full game-text translation packs
- **Source:** `tools/gxt.py` (GXT format read/write/check), `tools/tr_check.py`, `tools/make_translations.sh`,
  `tools/make_font.py`, `docs/re/text.md` (461; text draw/wrap/language hooks, the game's `'j'` kanji format is
  **not** reusable), `src/gta2_text.c` (461; own glyph drawing with any Unicode), the translations pack itself
  (release artifact, their own translations: DE, FR, IT, PL, PT-BR, PT-PT, RU, JA, ZH, KO — the freeware only ships
  English and Spanish GXT).
- **Our base:** `languages.cpp` overlays `<code>.txt` translations on the game's GXT; built-in pl/nl/pt_BR/pt_PT/
  ru/tr/uk for the port's own texts and game texts we covered; `PortGlyphCompose` builds missing Latin/Cyrillic
  letters from the bitmap font (no TTF, no CJK).
- **To add:** TTF glyph rasterizer (stb_truetype, public domain) + Noto Sans CJK (OFL) glyph cache feeding the
  game's text draw + our menus, `gxt.py` for inspecting/building GXT; then import the rat translations for DE/FR/
  IT/JA/ZH/KO (credit the translators/author, MIT) and add the language choices.
- **Lands in:** `port/src/languages.cpp`, `glyphs.cpp`, `glyph_compose.*`, `glyph_paint.*`, text draw hook in
  `Source/TextTable.*` / `port/src/`, `port/resources/translations/`, font assets.
- **Effort:** L (3+ turns). **Risk:** medium (fonts, layout, word wrap for CJK).

#### P3.2 Ped / traffic density 1×–4× (GTA2 Manager settings)
- **Source:** `src/gta2_gameplay.c` (226–400), `docs/re/enhancements.md` §1 (all pool sizes, caps and call graph:
  global cap 50 dummies (halved at wanted > 3), per-zone cap `zone.ped_density/25`, 1–2 spawn attempts per tick
  per camera; traffic hard cap 16; corpse recycle timers; ped pool 200 and the missing empty check → guards; no code
  computes a ped index from a pointer).
- **Lands in:** `Source/Char_Pool.hpp` (`Pool<Ped, 200> mPool`, physics pool 400, list nodes 100 → scale with the
  factor and rebuild the free list), `Source/Char_Pool.cpp` (caps/spawn), traffic cap in `Source/Car.cpp` /
  relevant traffic code, settings/menu.
- **Effort:** M–L (2 turns). **Risk:** medium–high (crashes when the pool is full in the original; performance;
  test with 4× and wanted level).

## 4. Documentation worth importing (no code) — do this first

Copy the MIT-licensed `docs/re/*.md`, `docs/mods.md`, `docs/stick_feel.md`, `docs/milestones.md` (plus `LICENSE`)
into `docs-3d/reference/rat/`, with a header naming the source commit and noting they describe the freeware
binary (addresses are theirs; our decompiled names differ). Worth having as a spec/checklist:

| doc | use here |
| --- | --- |
| `re/gbh_api.md` (339) | exact semantics/quirks of the original renderer DLL (flags, DrawTile UV rotation, CPU lighting formula, DrawFlatRect blend-cache quirk) — a parity checklist for `port/renderer/gbh_api.cpp` and the 3D world capture |
| `re/lighting.md` (134) | per-pixel lighting design, light types, neon heuristic, bloom, sprite light classes (P1.6 and our 3D lights) |
| `re/camera_distance.md` (243) | camera model, zoom constant, side effects table (P1.4) |
| `re/enhancements.md` (381) | ped/traffic pools and caps, corpses, live aspect (P1.2, P3.2) |
| `re/minimap.md` (452) | map decoding, arrows, objects, fixed places, symbols (P2.4) |
| `re/radio.md` (350) | radio slots/signal/station table, hooks (P2.2) |
| `re/save_anywhere.md` (74) | save format blocks, load path, save-now rules, air rescue (P1.1) |
| `re/audio.md` (458) | Miles Sound System usage: streams, volumes, radio stream slot, 3D provider |
| `re/framerate.md` (307) | original loop, tick scheduler, catch-up, interpolation recipe (compare `frame_loop.cpp`) |
| `re/frontend.md` (464) | menus/pages, profiles, name entry, save/load screens |
| `re/gameplay_input_pause.md` (434) | input bindings, system keys, pause, player fields, weapon slots |
| `re/text.md` (375) | text draw/wrap/languages (P3.1) |
| `re/vid_api.md` (394) | Dmavideo (Vid_*) semantics: modes, flip, surfaces, gamma (compare `video_port.cpp`) |
| `re/widescreen.md` (311) | Hor+ patch recipe and layout (compare our aspect handling) |
| `re/scripts.md` (56) | 1.03 change list (our `script_versions.cpp` already implements this) |
| `re/multiplayer.md` (186) | original DirectPlay netcode notes (reference only; reG2 has its own) |
| `mods.md` (125), `stick_feel.md` (80), `milestones.md` (292) | mod system spec, analogue feel notes, feature history |

Done in turn 461: the 21 files are in [`docs-3d/reference/rat/`](./reference/rat/README.md), each headed with the
source repo, commit `994aeb2063` (2026-12-18) and the MIT licence, with a `README.md` index.

## 5. Assets and tools worth taking

| item | licence | use |
| --- | --- | --- |
| `assets/ui/pad_xbox.svg`, `pad_playstation.svg`, `pad_nintendo.svg` | CC0 (Grumbel / thehoodieguy02; credits in repo) | controller layout page (P2.3) |
| `assets/ui/car_radio.svg` | MIT | radio dial picture (P2.2) |
| `assets/sfx/radio_noise.wav` | CC0 (OpenGameArt) | retune static (P2.2) |
| `tools/gxt.py` | MIT | GXT read/write/check; export/import game texts for translations (P3.1) and for audits |
| `tools/tr_check.py`, `make_translations.sh`, `make_font.py` | MIT | translation pipeline (P3.1) |
| `tools/make_prompts.py`, `make_ui_pics.py`, `make_icons.sh` | MIT | prompt atlas / UI pictures / icons (P2.3) |
| `tests/input/*.txt` | MIT | timed input scripts (like our `GTA2_INPUT`); adapt to `gameapi.py` runs |
| `examples/mods/hello` | MIT | smallest plugin template for a future mod API (P2.5) |
| `docs/licenses/OFL-NotoSans*.txt` | OFL | needed only with P3.1 fonts |

Do not copy the generated blobs (`src/gta2_uisfx.h` 36 830 lines, `gta2_uipads.h`, `gta2_prompts.h`,
`gta2_uifont_data.h`) — regenerate from the tools.

## 6. Not to port

- the static recompilation stack: `winrecomp` toolkit, `config/game.toml`, `tools/lift.sh`,
  `tools/setup_build.py`, the launcher and Android repository — different architecture (they compile the
  freeware `gta2.exe` at first start; we build from the decompiled `Source/` and already ship our own
  first-start setup and Android build);
- their `src/gta2_manual.c` hook layer (x86 `sub_*` addresses and guest memory) — the same behaviour is a small
  edit of our named classes;
- their Vulkan renderer `src/render/*` — written against the original `gbh_*`/`Vid_*` call API; we have our own
  GL/Vulkan renderer and 3D layer; only the shader/effect techniques (bloom, fog veil, ground strips, puffs,
  streaks) are reference;
- features our base already has (section 2): lighting preset, day/night, interpolation, widescreen, blood tracks,
  fire smoke/heat haze/embers/gun effects, autosave/retry/frenzy respawn, minimap/city map/waypoint, gamepad/twin
  stick/rumble, 3D sound, 1.03 scripts, multiplayer, Android, languages we already cover.

## 7. Proposed order (each item ends with a hidden-game check and a STATUS/README update)

- **Phase 0 — reference import (1 turn):** section 4 docs + section 5 assets/tools + `docs-3d/reference/rat/
  LICENSE`; add a row to `docs-3d/REFERENCE-3D.md`; no code.
- **Phase 1 — quick wins (6–8 turns):** P1.1 air rescue + save anywhere (1–2) → P1.2 gore switches (1) → P1.3
  sprint/jump assist/cheat switches (1–2) → P1.4 camera extras (1) → P1.5 weather/fog top-down (1) then 3D fog
  (1).
- **Phase 2 — features (8–10 turns):** P1.6 explosions/lighting (1–2) → P2.1 weapon wheel (1–2) → P2.2 radio +
  MIXTAPE (2) → P2.3 controls (3–4) → P2.4 minimap/map (2).
- **Phase 3 — large (8–12 turns):** P2.5 mods (data 2 + API 3) → P2.6 librashader (2–3) → P3.2 density (2) →
  P3.1 CJK translations (3+).

Verification for each: hidden Linux run with `gameapi.py` (`state`, `tp`, `shot`, `env`, `quit`), A/B screenshots
for visuals, frame-time measurement where the path runs every frame; no new `REG2_3D_*` switch without a line in
`docs-3d/REFERENCE-3D.md`; any change to an upstream file marked `reG2-3D` and checked with
`python3 tools/repo/upstream_report.py --check`.

## 8. Open question for the user

Which order do you want? The natural picks are **P1.1 save anywhere + air rescue** (biggest QoL gain for the
least risk), **P1.5 weather/fog** and **P1.2/P1.6 effects** (visible in 3D), **P2.1 weapon wheel**, **P2.2
MIXTAPE**, and **P2.5 mods** (largest but most open-ended). P3.1 (CJK) needs a font rasterizer and Noto CJK — only
if Asian languages matter.

## 9. Keeping up with the source repo (`tools/repo/rat_watch.py`)

The plan above lists what was worth taking at commit `994aeb2063` (2026-12-18). That repo keeps moving, so the fork
carries a watch script that reports only what changed in the fragments we use:

```
python3 tools/repo/rat_watch.py            # commits since the state touching our fragments, hunks filtered by keyword
python3 tools/repo/rat_watch.py --check    # exit 1 when something relevant changed (run it per turn)
python3 tools/repo/rat_watch.py --update   # mark the remote head as reviewed (writes tools/repo/rat_watch.state)
python3 tools/repo/rat_watch.py --plan     # also the files of the items not ported yet (P1.5, P1.6, P2.x)
python3 tools/repo/rat_watch.py --list     # the watch table
python3 tools/repo/rat_watch.py --clone PATH   # git over a local clone instead of the GitHub API (offline)
```

`PORTS` in the script maps each rat file to the fragment, the file of ours that implements it and the keywords a
hunk must touch to be printed: `gta2_state.c` → SPRINT / JUMP ASSIST → `port/src/playextras.{hpp,cpp}`;
`gta2_saveany.c` → SAVE ANYWHERE + air rescue → `port/src/saveany.{hpp,cpp}`; `gta2_gameplay.c` → GORE →
`port/src/gore.{hpp,cpp}`; `gta2_bloodtracks.c` and `gta2_footprints.c` → `port/src/blood_effects.cpp` / `gore.cpp`;
`gta2_manual.c` → camera extras → `port/src/cameraextras.{hpp,cpp}`; `gta2_options.c/.h` and `gta2_menu.c` → the
labels/defaults of those options (`port/src/settings.*`); and the reference docs the numbers came from
(`docs/re/save_anywhere.md`, `docs/re/camera_distance.md`, `docs/re/enhancements.md`, `docs/stick_feel.md`). A commit
that only touches other parts of the rat port (multiplayer, minimap, menu styles...) is not printed; a brand-new file
in the repo is listed anyway, so a fragment that moved is noticed. When a hit is a fix or an option we lack, port it
into our module and record the commit with `--update`.
