# STATUS — reG2-3D work log

`REFERENCE-3D.md` says *how*; this file says *what and when*: the **open items** and the **recent turns**.
The full journal is kept — every turn since turn 2 is in one of these places:

| where | what |
| --- | --- |
| this file | the open items (below) and the newest turns (`## Turn <N> — <title>`, appended at the end) |
| [status/INDEX.md](status/INDEX.md) | one row per turn — number, title, area, file; grep it to find a turn |
| `status/tNNNN-MMMM.md` | the older turns, 100-turn buckets (`status/00-pre-turns.md` = the notes before turn 2) |

### How to append a turn (one section per turn, at the very end of this file)

```md
## Turn <N> — <title>

- **Date:** 2026-12-25
- **Area:** cars | renderer | peds | weapons | props | textures | frontend | input | audio | build | docs
- **Files:** `path/to/file`, `path/to/other`
- **Verified:** <one line with the numbers a check printed>

**Problem.** one or two sentences.
**Fix.** what changed — file / function names.
**Measured.** before -> after numbers.
```

Then run `python3 tools/repo/status_log.py --index` (the index row takes the turn, the title and the **Area** line).
When this file passes ~4 000 lines run `python3 tools/repo/status_log.py --rotate`: it moves the oldest turns into
`status/tNNNN-MMMM.md` and refreshes the index. The open items are edited by hand here — keep only open ones.

## Open items

The standing task list — only open items (the closed ones were dropped in turn 889; their entries are in the turn
log). The numbering is the original one: other entries refer to these numbers.

21. **PARTLY DONE — the 3D view to Vulkan.** Design and the stage log: [VULKAN-3D.md](VULKAN-3D.md). Vulkan draws the 3D view on
    the desktop and its picture reaches OpenGL without a read-back (turn 538). OpenGL stays: it is the fallback of the
    start guard (turns 1028, 1030) and the renderer of the phones. The shadow passes share one walk over the models since
    turn 1077. The mirror, the colour pass and the far sun map walk by themselves and stay so: measured in turn 1177, there is
    nothing left to win. Without the ray-traced bounce the two renderers' pictures are within their limits (turn 1177).
    The validation layer is quiet since turn 1086. **Left:** only the split of `Draw` into a gather and two consumers
    (VULKAN-3D.md, step 3 of the plan), which would tidy the code and change neither speed nor picture.

22. **OPEN — Android device checks, on a real phone.** FRAME LIMIT, RENDER SCALE and 30 frames a second in the pause menu are in
    (turn 1061); the phone picks a display mode that fits the limit (turn 1073). **Left:** the heat, the battery and the
    frame rate in play (fork issue #63), and one look at the log of a 60/90 Hz phone: it should say
    `frame limit 60, rates [60.0, 90.0] -> 60.0 Hz`.

40. **OPEN — upstream GitHub triage: only `#147` is left to decide.** Triaged on 2026-12-29: `reG2-project/reG2` had 66 open PRs
    and 45 open issues. In our tree: the jochenparm series `#232`–`#262` complete, `#266`, `#267`, `#268`, `#263`, `#180`, `#181`,
    fork PRs `#45`–`#59`, and by hand in turn 1080 `#274`, `#276`, `#282`, `#183`, `#251`, `#196`. **Done by hand in turn 1061:** issues
    `#178`, `#285`, `#277`, `#278`, `#279`, `#284` and the crane part of `#179` (issue `#170`). `#219` was looked at and left: less
    waiting than after `#243` could change replays. **The owner's call:** `#147` (macOS). **Dropped by the owner on
    2026-12-29:** `#188` (chain explosions count for car frenzies): it changes a rule of the original game. The netcode PRs (`#195`,
    `#123`, `#197`, `#208`) wait for upstream: they change what a client and a server exchange. `#172` is fixed here (t655).
    `upstream_report.py --check` needs the local refs `refs/remotes/upstream/pr/<N>` of the merged PRs.

52. **Partly open — the skeletal animations in a real headset** (the hands and the seat are done, turn 1134): the new bodies' hands on the wheel and on a weapon were
    looked at only with a pretended headset on OpenGL. (Pedestrians on ramps: looked at and measured in turn 1178.)

### Closed (dropped from this list in t889; details in the turn log)

1–5, 7–10, 12–14, 16–17, 19–20, 23–24, 27–30, 32–34, 39, 41, 50, 51, 53 (turn 1134).

Closed on 2026-12-29: **42** (occlusion culling) — off by default now, `REG2_3D_OCCLUSION=1` brings it back. Since turn
1000 there are 180 occluder boxes on bil, not 1 086; four street views lost 0-6 % of their batches, up to 14 draws
more or 34 fewer on Vulkan, and paid 0.01-0.05 ms a frame. Measured on bil only.

**38** (the particle effects) — one 3D system in every view; its last loose end, the two roads of the marks on the
ground, meet in `AddGroundMark` (`frame3d.cpp`; REFERENCE-3D.md, "One door for the marks on the ground"). The pool,
footprints, tyre tracks and skids were compared before and after; stains, the oil slick and a mine were not.

**47** (the seuko-mod port) — the MOD MENU got its WORLD and KEYS pages, the player's remap and body, ENTER AS PASSENGER,
eight saved vehicles, KEEP ON / KEEP OFF per native cheat and quick keys (REFERENCE-3D.md, MOD MENU). The
passenger's keys and RESET ALL CHEATS were put right in turn 1061. The new texts are in English in every language.

**49** (no body at the end of a respawn countdown) — the game removes a dead ped after 200 steps off the screen, and
after a teleport the camera lags behind, so it removed the player's own. Fixed in turn 1061.

**44** (the peds' clothing layers) — the three `ped_*.glb` come from `build_ped.py` and carry every layer (turn 1039).

**46** (the 56 concept-art files, `gta2-artwork`) — all used that has a place in the game: palettes and police gear (t957–964), the
night city (t968), the dusk (t973), the characters (turns 1039, 1061, 1074), the weapons' lamps; a second comparison in turn 1122. The car renders belonged to item
45; the "Unknown 1..9", Shooter and HareKrishna2 sheets, the logo and the magazine covers have no use in the game.

Closed by the owner on 2026-12-29, the rest not to be done: **35** (port candidates from
Grand-Theft-Auto-2-Recompiled — what was taken is in [PLAN-GTA2-RECOMPILED.md](PLAN-GTA2-RECOMPILED.md) §0),
**36** (gta2-frontend-fix — [PLAN-GTA2-FRONTEND-FIX.md](PLAN-GTA2-FRONTEND-FIX.md)), **45** (hero car models — six
references kept in `tools/models/hero`, [models-kb/13-hero-car-pipeline.md](models-kb/13-hero-car-pipeline.md) §9).

### Notes carried over (turn 259 and later)

Gone through one by one on 2026-12-29. Dropped: the top-down water (it is there: 9 569 water prims at the docks' quay,
150.5,17.5 on bil, in the classic frame), the build and the hidden-run recipes (out of date).

- **Mirrored texture** near cell 147,18: not reproduced. Nothing stands at level 3 there; the box on the gantry, 147,23
  level 4, has its art the same way round in both top-down frames. If it is seen again, note what `pick` answers.
- **Colour parity of the two top-down frames** (`tools/audit/compare_topdown.py`, six cells of bil by day): the 3D
  pipeline's frame is 0.94-0.99 of the classic one on open sunlit ground and 0.43-0.9 elsewhere; in the pair looked at
  the difference is the cast shadows, which the classic frame has not. No blue cast is left. The sea is paler in the
  classic frame. `tools/audit/audit_colour.py` no longer works (its 2D run needs `REG2_3D_TD2D=1`, and its teleport
  finds the spawn at every stop); `audit_textures.py` uses the same start and was not run.
- **Bridge/overpass clearance is exactly one cell**: the bake puts the deck's underside at the road top of the level
  below. The tallest car model is 0.80 of a cell (car 27). If a truck clips, thin the deck slab, not the truck.
- **Ledger check reads committed state** (`git diff <merge-base> HEAD`) — run
  `python3 tools/repo/upstream_report.py --check` **after** committing. Green since turn 1080.

### Recent turns (the newest; older turns: [status/INDEX.md](status/INDEX.md))

## Turn 955 — the hero's boots are ankle boots, not rubber wellingtons

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`,
  `assets/models/peds/ped_316.glb`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** builds 0/1/2: **62 940 tris** (62 996), 106 materials, 47 joints, lowest vertex 0.0002, boot top
  0.0508 above the ground (was 0.0892), collar 0.0161·girth at the top; hidden game (`test`, `tp 44.5 102`, TPP
  dist 0.55/0.85): `149 models, 789670 triangles, 0 failed`, hero boots short and laced in the shot; walk/run
  pose closeups and look 0xB4 (cop) rendered — no seam, no gap at the collar

**Problem.** The user: "zrób głównej postaci normalne buty a nie takie kalosze" — the t949/t952 boot was a tall
shaft to 0.0790 with a turned-over cuff at 0.0732–0.0892 (0.0210·girth wide), so the whole lower leg up to the
mid-calf was a smooth flared rubber tube with four lace bars above the ankle: a wellington boot.

**Fix.** `build_ped.py`, the boot block:
- `BOOT_SECTIONS` last ring 0.0380 → 0.0372 and narrower (W 0.0183 → 0.0166, F = B 0.94·W = 0.0156): the shoe
  upper tapers straight into the collar.
- `BOOT_SHAFT` cut from four rings to 0.0508 (0.0166, 0.0162, 0.0161, 0.0161, 0.0159, then 0.0130 rolled in onto
  the trouser leg so the cap hides inside it); the turned cuff loft is gone.
- Laces moved onto the collar: five cords at 0.0390–0.0490 (was four at 0.0480–0.0720).

**Measured.** Boot top 0.0892 → **0.0508** above the ground (0.0180 above the ankle joint instead of 0.0564);
collar half width 0.0210·girth → 0.0161·girth; tris 62 996 → 62 940; the trouser hem cuff (0.0343–0.0428,
0.0154·girth) now sits wholly inside the collar; hidden game 149 models / 789 670 tris / 0 failed.

## Turn 956 — the hypercar's dome floor sits 2 mm under the belt, so 036's doorway belt row is backed by trim

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_036.glb` (1 rebuilt)
- **Verified:** fleet built from HEAD (`20bcd0f7b`) vs HEAD + this change: `--insides` 0.9911 → **0.9930** trim, 18 paint cells, 43 → **30** see-through, 036 0.882 → **0.972** (doors 0/1 clean, 2/3 2 cells of 24 each); `--intersect` 0, `--overlaps` 0, `--doubles` 0, `--doors` clean, `--slivers` 18 773 (unchanged), triangles 549 728 (unchanged), vertices 472 624 → 472 602, carcheck 83 cars 0 flagged (plan 0.9574, min 0.9048), `test_build_car.py` 40 ok

**Problem.** Open item 43 P8h (the tail of it): the hypercar (036 Schmidt) still had 17 see-through doorway cells. The
canopy's inner dome (`loft_dome(_inner)`, an arch section) had its flat floor at `belt + 0.004`, and its arc band
starts at `sill = y_bottom + 0.002` = belt + 6 mm. The doorway's belt-row sample sits 1.5 mm **above** the belt:
below the dome's floor and above the deck (the hypercar's deck is a dome falling to 0.20 at the flank), so the row
looked straight through the car (2-7 cells per door).

**Fix.** `build_car.py` (`build_threebox`, the hypercar — the `teardrop` shape only):
- the canopy's inner dome floor is `belt - 0.002` for the stations inside the doorway envelope (`_door_z`), so the
  arch's `sill` lands on the belt and the first arc band (belt → belt + 2 cm) backs the row; outside the envelope
  it stays `belt + 0.004` (a floor lowered onto the deck there cut the deck's crown: 46 pairs tried, and in turn
  936 182 pairs with a bigger drop);
- the deck (`tub_material`) and the dome's skirt (`cabin_material`, canopy branch) are **TRIM across the whole
  envelope** (`_door_z` exactly, no 4 mm margin) for the hypercar: its dome floor now runs under the belt from one
  door to the other, so the pillar strip between the Schmidt's two doors is trim too, and the deck/skirt boundary
  falls on the same z as the lowered floor's ends (a painted deck in the gap crossed the floor: 14 pairs; a 4 mm
  margin put trim deck under the painted flank: 8 pairs).

Tried and refused on the way (all measured on 036, `--insect` pairs / trim):
- flat floor lowered to `deck - 2 mm` over the doorway: trim 0.972 but 32 pairs (the slope at the door edge cuts the
  deck's paint quad there); with the margin stations also lowered: 40-48 pairs (the outer dome's paint skirt);
- a floor following the deck's own surface (`tub_mesh_lid_y(x, z) - 2 mm` per vertex): 0.972, 42 pairs (the dome's
  wall down to the deck cuts the paint deck ahead of the doorway);
- darkening the deck alone (turn 948's rejection) still gives 224 pairs until the dome's skirt is trim too (t951).

**Measured.** 036: trim 0.882 → **0.972**, paint cells 0, see-through **17 → 4** (doors 0/1 clean at 0.95+; doors
2/3 keep 2 cells of 24 each — the rear of the cabin, where the deck's tail dive leaves nothing above the deck),
`--intersect` 0, overlaps 0, doubles 0, `--slivers` 425 (unchanged), triangles unchanged (materials and vertex
heights only), vertices −22. Fleet (HEAD-built): trim 0.9911 → **0.9930**, paint **18**, see-through **43 → 30**,
`--slivers` 18 773, triangles 549 728, vertices 472 602. In main (with the peer's uncommitted 069/086 work) the
fleet reads 0.993 trim / 18 paint / 30 see-through; the only `--intersect` pairs are the 4 `car_glass/car_paint` on
086 that the peer's uncommitted model already had. No other model changed: a full rebuild from HEAD+patch leaves
all 82 other cars byte-identical.

## Turn 957 — the blue police wear the concept art's amber vest over a navy uniform (the helmet gets its own colour slot)

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `port/3D/ped_looks.hpp`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.hpp`, `port/3D/models3d_draw.cpp`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `tools/build3d.sh --target gta2`; hidden run (test folder, API 4628, `REG2_3D_TESTMODEL=0 REG2_3D_TESTPEDMODEL=316 REG2_3D_TESTPED=0`) — `[testped] remap 0 blue police: outfit 0x800000b4 shirt 0.11 0.23 0.32 pants 0.14 0.22 0.30 sleeve 0.11 0.23 0.32`, a live spawned cop `[render3d] ped look: block 316 remap 0 blue police … outfit 0x800000b4 … vest 0.85 0.63 0.21 gear 0.20 0.14 0.09 helmet 0.09 0.19 0.29`; screenshots: amber vest with the pouches, navy uniform and helmet, brown belt + holster, black boots; army (4) `outfit 0xb4` helmet back to shirt × 0.45 (0.35 0.36 0.34 grey), green/red/yellow police (1..3) unchanged dark helmets, hero (158/25) and civilian (0/21) unchanged; `[models3d] 149 models, 789670 triangles, 0 failed`

**Problem.** The concept art and renders of the GTA 2 police (ConceptArt-GTA2-Sketch-Cop1/2/3, the SWAT close-up, the
Police Chase and ElectroGun renders — the 56 originals downloaded from the wiki this session to
`/mnt/Storage/Games/GTA 2/tmp/gta2-artwork/`) show the officer in a golden amber high-visibility vest (#C89C44–#D3B160,
highlight #EECA74) over a navy uniform and pot helmet, brown leather belt/holster, black boots. In the 3D mod the blue
police (block 316, look 0 — the remap `Police.cpp`/`Police_38.cpp` set for every officer) wore the sprite's flat
teal palette: shirt 0.14 0.34 0.42, pants/shoes/gear 0.06 0.30 0.39, and the vest — derived in `SamplePedColours` as
the shirt × 0.45 — 0.06 0.15 0.19, barely apart from the uniform. The helmet shared the vest's slot 6, so the amber
vest could not be given without turning the helmet amber too.

**Fix.**
- `ped_looks.hpp`: `Look` carries `const float (*mColours)[3]` (nullptr = sample the sprite) instead of `mOwnColours`;
  the player's `kPlayerColours` and the new `kPoliceColours` (navy uniform #1B3C53, slate trousers #25384D, amber vest
  #D9A136, navy helmet #16324A, black boots, brown leather gear #332217, the cop sprite's skin) are the two authored
  palettes. `Of(316, 0)` ("blue police") returns `kPoliceColours`; looks 1..3 and army stay sprite-sampled.
- `frame3d.cpp`: `ReadPedLook` and the `REG2_3D_TESTPED` stand copy `look.mColours` and set `kPedAuthoredColours`
  (no mute, no 0.94 dim). Ped colours gain a ninth slot — `PedLook::mColours[9][3]`, `SamplePedColours` derives
  `out[8] = out[6]` (the shirt in dark leather, the old helmet colour) so every sampled look keeps its helmet; the log
  prints the helmet colour; the charred-corpse copy and `kTestPed`/`pedColours` are nine slots.
- `models3d_draw.{hpp,cpp}`: `Instance`/`PedShadow::mColours[9][3]`, `AddPed`/`AddPedLying` signatures, `AddObject`
  fills nine; `PedSlot("ped_helmet")` returns the new slot 8 (was 6 = vest), and the mute switch treats slot 8 like
  slot 6 (0.75) — a sampled look's helmet is unchanged, the police palette's helmet is the uniform's navy.

**Measured.** Blue police palette: shirt (0.14, 0.34, 0.42) → **(0.11, 0.23, 0.32)**, vest (0.06, 0.15, 0.19) →
**(0.85, 0.63, 0.21)** (#D9A136, the art's amber), gear (0.06, 0.30, 0.39) → (0.20, 0.14, 0.09) brown, shoes
(0.06, 0.30, 0.39) → (0.05, 0.06, 0.08) black, helmet (0.06, 0.15, 0.19) → (0.09, 0.19, 0.29) navy; outfit word
0xb4 → 0x800000b4 (authored colours). Army helmet (shared slot 6 before, slot 8 now) = 0.79 0.81 0.75 × 0.45 =
0.35 0.36 0.34 (grey), green/red/yellow police helmets unchanged. 149 models / 789 670 tris / 0 failed.
Still open: the art's helmet goggles/visor band and the POLICE badge are geometry the model does not carry yet; SWAT
peds (cop body, `set_remap(-1)` in `Police_38.cpp:263`) get no look at all in `Of(316, -1)`.

## Turn 958 — the one-box and cab-box windscreens run the whole rake to the roof's own edge

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_{003,004,023,024,025,026,034,052,067,068,080,085}.glb`, `docs-3d/STATUS-3D.md`, `docs-3d/models-kb/{04,05,12}*.md`
- **Verified:** `carcheck.py` 83 cars / 0 flagged, plan mean 0.9574 (min 0.9048) unchanged; `--insides` 0.993 trim, 18 paint, 30 see-through, 129/165 doors; `--overlaps` 0, `--doubles` 0; fleet 549 636 tri, `--slivers` 18 785; `test_build_car.py` 40 ok (plus the pre-existing `mesh: non-manifold edges` 12 on car_spec_001, the same at HEAD); a sheet render of 067 / 052 / 034 shows the taller panes reaching the roof line

**Problem.** Every one-box and cab-box windscreen stopped at 74 % of the rake (`ws_t1 = lerp(bonnet, cab_rake, 0.74)`
in `build_onebox` — the cab-box shares the body-paint screen rule): the top quarter of the raked front stayed body
paint, a brow over the pane, while the three-box screens have run the whole rake since t902 the same way. On the TV
Van, the SWAT Van and the Wrecks the pane ended a third of the rake below the roof line and read as a small window
in a big painted front.

**Fix.** `build_onebox`: `ws_t1 = cab_rake` (the rake's own top, where `body_top` reaches `car_height` and the roof
starts); `ws_t0` (the painted strip at the cowl) stays, the screen's width / corner rules (`ws_half_frac`,
`ws_corner_f`, `ws_corner_r`, `n.y > 0.45`, `abs(n.x) < 0.30`) and the pane's own `screen_allow` span follow the
new range, so the pane and the loft's glass faces grow together; the wipers already read `ws_t0 .. ws_t1`.

**Measured.** Glass top (car_glass y max) against the body's own top: 067 / 068 TV Van 0.581 → **0.626** (roof
0.644), 052 SWAT Van 0.543 → **0.599** (0.614), 004 / 080 0.545 / 0.560 → 0.603 (0.614), 085 0.618 → **0.694**
(0.715), 003 0.632 → **0.694** (0.801), 023 0.597 → 0.664 (0.786), 024 / 025 0.597 → 0.664 (0.685), 026 0.405 →
0.452 (0.473), 034 Medicar 0.406 → 0.420 (0.461) — in every case the pane reaches the roof's edge and stays under
it. 12 models changed; the 12 cost +200 triangles (76 364 → 76 564) and +21 slivers; door trim, paint, see-through,
`--intersect` (only the peer's uncommitted 086 keeps its 4 `car_glass/car_paint`) and the plan were untouched.
Built on the peer's uncommitted `windscreen_band.glass_rows` rule (t945) the hunk only sets the fallback where the
sprite measured no pane rows (011, 069, 086 are driven by their rows; 069 / 086 models in the tree are the peer's
and were left alone). Still open: the rear screen on the one-box bodies (`rw_t0 = 1 - tail_rake * 0.80` — moving it
to the roof edge changed no model: their rear panes come from the glass-panel builder, not this rule).

## Turn 959 — the police helmet wears the artwork's amber goggles and badge, the vest its two reflective stripes, and SWAT gets its look

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`, `assets/models/peds/ped_316.glb`, `port/3D/ped_looks.hpp`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.hpp`, `port/3D/models3d_draw.cpp`, `tools/models/modelsheet.py`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** builds 0/1/2: **34 404 faces** (34 224; +180 = goggles 50 + badge 14 + 2 stripes 116), `modelsheet.py --ped-outfit 188`: **15 828 tri** (15 472), **29 mats** (26), 0 degenerate, inv 4 (unchanged), open 696 (632, the lens borders), `ped_helmet_visor` 98 tri, `ped_helmet_badge` 26, `ped_vest_stripe` 232; hidden run (test folder, API 4628, `REG2_3D_TESTMODEL=0 REG2_3D_TESTPEDMODEL=316 REG2_3D_TESTDIST=0.35`, `REG2_3D_NOPOST=1` sharp shots): `[testped] remap 0 blue police: outfit 0x800000bc …`, `[testped] remap -1 swat: outfit 0x800000bc shirt 0.08 0.14 0.21 …`, `[testped] remap 4 army: outfit 0xb4`, `[models3d] 149 models, 794174 triangles, 0 failed`; screenshots: the amber goggle band wraps the front of the helmet (±74.5°), the pale shield badge sits above it, two silver stripes cross the vest belly below the pouches, gloves on the hands; army keeps dark sampled goggles and tone-on-tone stripes

**Problem.** Turn 957 gave the blue police the concept art's palette, but the artwork's cop (ConceptArt-GTA2-Sketch-Cop1/2/3,
the SWAT3 close-up, the Police Chase and ElectroGun renders) is as much **shape and detail**: the amber goggle band across
the head, the shield badge on the helmet front, the two pale reflective bands on the hi-vis vest, gloves. The model's
helmet was a plain pot and the vest plain amber. And the game's SWAT peds (`Police_38.cpp SpawnSWAT` sets
`set_remap(-1)` on the cop body) fell through `PortPedLooks::Of(316, -1)` to an empty look — no vest, no helmet, a plain
long-sleeved shirt.

**Fix.**
- `build_ped.py`: `helmet()` lifts its dome (`HELMET_EDGE`, `HELMET_TOP`, `HELMET_ROWS`, `helmet_section`,
  `helmet_point_y`) to module level; new `helmet_lens()` lays a lens on that dome (edges on the surface, middle proud) —
  `ped_helmet_visor`: ±1.30 rad around the front, y 0.0150–0.0215 above the head joint, 1.0 mm proud + 0.9 mm crown,
  25 stations; `ped_helmet_badge`: ±0.15 rad, y 0.0250–0.0310, 0.5 + 0.8 mm, 7 stations. New `vest_front_stripe()`
  (front sweep of the vest's own ellipse, like `vest_band` mirrored): two bands, ±1.05 rad, half height 1.2 mm,
  1.0 mm proud, centres `waist − 0.0141` and `waist − 0.0103` — placed in the strip between the belt top and the
  magazine pouches (the pouches stand 8.6 mm proud and hide the vest ~5 mm under them: the first placement at
  `waist − 0.0125 / −0.0065` only showed the lower band).
- `ped_looks.hpp` / `frame3d.cpp` / `models3d_draw.{hpp,cpp}`: ped colours go from 9 to **11** slots — slot 9 `goggles`
  and slot 10 `trim` (badge + stripes), derived on a sampled look as gear (dark) and the vest tone (so the pale bands
  show only on the authored palettes); `PedSlot` checks `ped_helmet_visor` / `ped_helmet_badge` / `ped_vest_stripe`
  before the broad `ped_helmet` / `ped_vest` names; mute cases 9/10 (0.78) like the gear; the visor gets a glassy
  highlight (spec 0.40, shininess 96) and the badge a metallic one (0.45 / 72). `kPoliceColours` gains amber goggles
  (0.86 0.68 0.22) and pale silver trim (0.82 0.84 0.82).
- `ped_looks.hpp`: new `kSwatColours` (navy-black uniform, tan-amber vest #A87A33, dark goggles, from SWAT2/SWAT3) and
  `Of(316, -1)` = `{"swat", kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet | kPedGloves, kSwatColours}`; the blue
  police look gains `kPedGloves` (outfit 0xb4 → 0xbc).
- `modelsheet.py` MATERIAL_COLOURS stand-ins for the three new materials (previews pick them up via the existing
  `ped_helmet` / `ped_vest` substring filters).

**Measured.** Faces per build 34 224 → **34 404** (+180); with outfit 0xbc: 15 472 → 15 828 tri, 26 → 29 materials,
degenerate 0, inv 4 (unchanged), open 632 → 696. Blue police outfit 0xb4 → **0x800000bc** (gloves + authored colours),
SWAT remap -1: outfit 0 → **0x800000bc** with `shirt 0.08 0.14 0.21 … vest 0.66 0.48 0.20`; army remap 4 outfit
0xb4 unchanged (sampled helmet, gear-dark goggles, vest-tone stripes). Hidden game 149 models / 794 174 tris / 0 failed.
Still open: the chest star of the SWAT2 art, a `POLICE` text strip on the helmet, and gang palettes from the portraits
(Zaibatsu, Russian, Yakuza, Redneck, Scientist, Hare Krishna).

## Turn 960 — the shared lacquer of a car is lacquered on its own (the fixed part from the livery palettes)

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `port/3D/car_livery.cpp`, `port/3D/car_livery.hpp`, `port/3D/models3d_draw.cpp`,
  `tools/cars/car_livery_fixed.py`, `assets/atlases/car_livery_fixed.bin`
- **Verified:** 77 sprites (one game start per sprite index, the dump matched to the style-file art by its pixel
  hash): only sprites **4, 11, 46** changed — every other sprite's label / paint / detail map byte-identical;
  detail 47 750 → 47 640; G4 Bank Van 4 590 → 560, Cop Car 11 838 → 699, SWAT Van 46 1 009 → 1 068; sheets of cars
  4, 12, 52 re-dumped and looked at in the model viewer.

**Problem.** "część aut ma wspólny lakier ... dopracuj cały algorytm, żeby samochód był pomalowany jednolicie a
części wspólne lakieruj oddzielnie." The livery atlas shows that three cars have a part the livery never recolours:
a palette entry holds the same colour in the sprite's own `sprites_2` palette and in the one `car_remaps_3` remap
the game can paint that car with — the G4 Bank Van's grey panels (619 px), the Cop Car's white sheets (487), the SWAT
Van's pale rails (1 203). Those are paint, not the livery's lacquer; the scan clustered them together with the
livery paint (`Analyze` takes every paint-coloured pixel as a candidate), so they became part of the body's
segments and the fixed part was painted in the livery's colour instead of its own.

**Fix.**
- `tools/cars/car_livery_fixed.py` → `assets/atlases/car_livery_fixed.bin` ("LVCM"): per sprite the fixed mask
  (one byte a pixel, 255 = the pixel keeps its colour in every livery the car can get), straight from the style
  file's sprite indices and palettes (`StyleArt.pixels` + `own_palette` / `remap_palette`): three sprites, 619 /
  487 / 1 203 px. The index is matched by canvas size and the FNV-1a hash of the opaque mask, so the runtime needs
  no sprite index. (The t943 `car_livery_common.*` mask derived from the atlas PNG also lists sprites 7, 18 and 60
  with `commonPx > 0`; those are dark pockets the atlas backdrop's flood fill could not reach, not paint — the
  palette comparison gives them 0.)
- `models3d_draw.cpp`: `CarLiveryFixedTable` / `CarLiveryFixedMask` read the table once and hand the mask to
  `PortCarLivery::Options::mFixedMask` in `BuildLiveryAnalysis`. **`REG2_3D_CARLIVFIXED=0`** turns it off (A/B);
  `REG2_3D_CARLIVFIXEDDBG=1` logs the match.
- `car_livery.cpp`, `Analyze`: a fixed pixel is never a body-paint candidate (`isFixed` in the candidate loop), so
  the body's segments come from the livery pixels alone; the fixed paint pixels (class map material 0, opaque, not
  the outline) then become a **lacquer segment of their own** — appended after the livery segments, colour = the
  same HSV average the other segments take (circular mean hue, mean sat, mean val, `sat² + 0.01` weight over the
  25..85 luminance percentile). With the segment a normal member of `mCount`, the labelling, the fills, the region
  picks and the sheet's `ColourAt` all treat it like any other lacquer. A fixed pixel the class map calls glass,
  chrome, a lamp or trim is a fitting and keeps its sprite art, like a stripe.
- Segments: G4 Bank Van (120,145,169)(23,43,71) → (121,145,171)(22,42,71) + fixed (88,112,101); Cop Car
  (136,148,163)(48,73,110) → (123,145,172)(22,43,78) + fixed (125,147,137); SWAT Van (121,138,160)(28,47,82)(64,86,73)
  → (116,132,156)(24,42,82) + fixed (88,111,98). Model viewer: the SWAT Van's rails read green-grey on their own
  lacquer over the pale body, the Cop Car's front panel takes the body's colour (the fixed white was winning the
  front pick before), the G4 Bank Van's panels keep their grey.

## Turn 961 — the one-box windscreens stop at the roof's lip (`ws_t1` from the loft's own rings)

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_{003,004,011,023,024,025,026,027,034,067,068,080,085}.glb`, `docs-3d/STATUS-3D.md`, `docs-3d/models-kb/{04,05,12}*.md`
- **Verified:** `carcheck.py` 83 cars / 0 flagged, plan mean 0.9574 (min 0.9048) unchanged; `--insides` 0.993 trim, 18 paint, 30 see-through, 129/165 doors unchanged; `--overlaps` 0, `--doubles` 0; `--intersect` only the peer's uncommitted 086 (4 `car_glass/car_paint`); fleet 549 408 tri (was 549 636), `--slivers` 18 717 (was 18 785); `test_build_car.py` 40 ok + the pre-existing `mesh: non-manifold edges` 12; sheets of 067 / 034 looked at

**Problem.** t958 ran the one-box screen up to `cab_rake`, the top of the rake — but `body_top` eases to the roof
with a smoothstep, so the loft's last chord over the rake is nearly flat and the pane's top rows sat on the roof's
front lip instead of on a screen: the median normal of the top 8 glass triangles was n.y 1.00 on 003 (a flat lid),
0.90 on 085, 0.88 on 067 / 068, 0.92 on the Hot Dogs 023–025, 0.93 on the G4 Bank Van 004, 0.74 on the Medicar 034.

**Fix.** `build_onebox`: new constant `WS_ROOF_SLOPE = 1.0` (rise per metre of z; 1.0 = 45°). After `stations` are
built (with the door / window edges added) the rake's own rings are walked, the first ring past `cab_rake` (the roof)
included: the pane's top becomes the ring before the first chord whose slope `dy/dz` drops under `WS_ROOF_SLOPE`
(`ws_t1 = min(ws_t1, f(ring))`). Every consumer (the loft's glass faces in `body_material`, `add_screen_glass_panel`,
`screen_allow`, the wipers, `screen_bow_warp`) reads `ws_t1`. Margins `ws_t1 - ws_t0` stay positive on every one-box
car (0.29–1.49 art rows of 10).

**Measured.** Top glass normal (median n.y of the top 8 triangles): 003 1.00 → **0.62**, 004 0.93 → **0.20**,
023–025 0.92 → **0.22**, 067 / 068 0.88 → **0.16**, 085 0.90 → **0.19**, 034 0.74 → **0.54** (glass top y 0.420 →
0.397); 011 Bus and 027 Ice-Cream Van take t958's full rake in the committed builder (glass top 0.531 → 0.581 and
0.597 → 0.663, n.y 0.39 / 0.22 — their screens are steep, not flat); 026 and 080 unchanged (080's last rake chord is
a real 52° rake, its roof ring sits 0.3 mm past it). 13 models changed: −228 triangles (84 339 → 84 111), −68
slivers; the rest of the fleet is byte-identical. 069 / 086 also differ in a HEAD+mine build but are the peer's
uncommitted models and were left alone.

## Turn 962 — the view change's veil blurs the picture, not the HUD, and holds full strength across the whole swap

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `port/3D/shader/veil.glsl` (new), `port/3D/shader/present.frag.glsl`, `port/3D/shader/post.frag.glsl`, `port/cmake3d.cmake`, `port/3D/pass3d.cpp`, `port/3D/frame3d.cpp`, `port/3D/frame3d.hpp`, `port/renderer/gl_renderer.cpp`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** stills at 52,100 (TPP, 2560x1440) with `REG2_3D_VEIL=1 REG2_3D_BLUR=1`: picture strong edges (|d|>60) 4465 → **331** (−93 %) while the timer's own glyph edges stay 191 max / 1254 → 1288; same in `REG2_3D_NOPOST=1` (compose path), the top-down 3D frame (compose path) and Vulkan (picture edge max 125 → 44, timer max 191 both); `VKEYAT=900,1500`: blur plateau 1.0 on f913..f937 (dive) and f1539..f1562 (climb), sprite fade f916..f923, gap f924..f925, model in f926..f933, model out f1543..f1550, card in f1553..f1560; fps 144-146 unchanged; classic 2D (`REG2_3D_TD2D=1`) still gets the veil from the final present

**Problem.** The veil and defocus lived in the renderer's final present pass (`gl_renderer.cpp` `kVeilFS` prepended to
`kPresentFS` / `kComposeFS`), which runs after the game has drawn the HUD into the same frame — so the radar, the bars,
the timer and the subtitles were smeared along with the picture. And the defocus was still a triangular bell peaking
in the gap between the sprite card leaving and the 3D model arriving, so both halves of the swap happened at half
strength and the change showed through.

**Fix.**
- The veil GLSL moved to `port/3D/shader/veil.glsl` (`uVeil`, `uVeilBlur`, `uVeilAspect`, `Veil()`), embedded as
  `PortShaderText::kVeilFrag` (`port/cmake3d.cmake` `REG2_SHADER_TEXT_ENTRIES`) and prepended by `pass3d.cpp` to both
  shaders that draw the 3D picture into the game's frame: `shader/present.frag.glsl` (GL `Compose` and the Vulkan
  `CompositeVulkanFrame`) and the GL branch of `shader/post.frag.glsl` (`PostProcess`, the default desktop path; the
  Vulkan post wrapper compiles the same file with `REG2_VK_UNIFORMS`, where the `#ifndef` block leaves the veil to
  the composite that follows it). New uniforms `qVeil/qVeilBlur/qVeilAspect` (post program) and
  `pVeil/pVeilBlur/pVeilAspect` (present program), set by `SetViewVeil()` in `PostProcess`, `Compose` and
  `CompositeVulkanFrame` from `PortFrame3D::ViewTransitionVeil()` / `ViewTransitionBlurRadius()`.
- `frame3d.cpp`: the defocus radius moved next to the envelope as `ViewTransitionBlurRadius()` (`ViewTransitionBlur()
  * kVeilBlurHeight`), `kVeilBlurHeight` = **0.050** (was 0.030) in the pass's own unit (picture height), and the disc
  blur is 32 taps (was 24). `ViewTransitionBlur()` is a flat-topped envelope: 1.0 from `kSwapBlurFullStart` 0.18 to
  `kSwapBlurFullEnd` 0.50, smoothstep ramps `kSwapBlurRampIn` 0.18 / `kSwapBlurRampOut` 0.24 (was the bell
  `kSwapBlurCentre` 0.335 / `kBlurSpan` 0.25), so the card fade-out, the gap and the model fade-in all sit on the
  plateau.
- `sVeilInPicture` / `ViewTransitionInPicture()`: cleared at the top of `PresentTpp`, set once the picture is in the
  game's frame. `gl_renderer.cpp` zeroes its own veil uniforms in `Compose`, `Present` and `ReadLogical` while it is
  set (the veil is in the frame already, under the HUD); it still draws the veil for the classic 2D frame
  (`REG2_3D_TD2D`, Android), which the 3D pass never composites.

**Measured.** `REG2_3D_VEIL=1 REG2_3D_BLUR=1` against the plain frame (same run, `env` toggle, TPP at 52,100):
picture strong edges 4465 → 331, HUD timer edges 1254 → 1288 (its glyphs' max step 191 in both), money 336 → 276,
bars 1892 → 1789, radar ring 948 → 924 and 134 bright pixels in both; crops of the timer/money, the bars, the radar,
the portrait and the subtitles are pixel-sharp under the blur. Vulkan (`port_3d_renderer = 1`): picture edge max
125 → 44, timer 191 both. Dive log: blur 1.0000 on f913..f937, spr 1 → 0 on f916..f923, gap f924..f925, model 0 → 1
on f926..f933; climb: blur 1.0000 on f1539..f1562, model 1 → 0 on f1543..f1550, card 0 → 1 on f1553..f1560, the veil's
own tail still decaying over the top-down frame (`veil 0.9630` at f1577).

## Turn 963 — a requested station snaps onto the loft's own ring within 3 mm (needle rings gone: −1 052 slivers, −3 074 tris)

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_{000,001,002,004,005,006,012,013,014,019,022,023,024,025,026,027,030,033,035,036,037,039,040,042,044,045,048,050,051,052,056,059,060,070,071,080,083,084,085}.glb`, `docs-3d/STATUS-3D.md`, `docs-3d/models-kb/{04,05,12}*.md`
- **Verified:** `carcheck.py` 83 cars / 0 flagged, plan mean 0.9574 (min 0.9048) unchanged, door spans unchanged (worst 0.0234 Cop Car 12); `--insides` 0.993 trim, 18 paint, 30 see-through, 129/165 doors; `--overlaps` 0, `--doubles` 0; `--intersect` only the peer's uncommitted 086 (4 `car_glass/car_paint`); fleet 546 334 tri (was 549 408), `--slivers` 17 665 (was 18 717); `test_build_car.py` 40 ok + the pre-existing `mesh: non-manifold edges` 12 on car_spec_001

**Problem.** `with_stations` only moved an existing station onto a requested z when it stood within 0.1 mm of it.
A door edge, a pane edge or an arc ring landing 0.1–3 mm beside a station the loft already had got a second ring
next to it, and the quad band between the two rings was a needle: 18 717 slivers across the fleet (Schmidt 036 had
ring pairs 0.1–0.4 mm apart and 207 `car_paint` slivers; the Train 059 720, the Hot Dog Van 023 549, the Romero 000
498, the Fire Truck 017 471). The band also shades with noise — a strip a fraction of a millimetre wide is almost
edge-on everywhere.

**Fix.** `build_car.py`: new constant `STATION_SNAP = 0.003`; `with_stations` snaps any station within 3 mm of a
requested z (moves it onto that z, keeping its half width / floor / top) instead of adding a second station beside
it. Measured at 1.5 mm (slivers 18 292 → 17 355, tris 538 450 → 536 692) and 3 mm (18 292 → 17 240 / 538 450 →
535 376, door spans and plan identical) — the 3 mm value was taken; `STATION_ONLY` cars keep their own station
lists as before.

**Measured.** 39 models changed (the other 42 are byte-identical; 069 / 086 are the peer's uncommitted models and
were left alone): on those 39 the slivers are 9 316 → 8 264 (−1 052) and the triangles 262 202 → 259 128 (−3 074);
fleet 549 408 → 546 334 tri, `--slivers` 18 717 → 17 665. Largest drops: 059 720 → 644 (−76 tris), 085 271 → 195,
080 213 → 139, 027 401 → 335, 039 197 → 135, 001 206 → 148, 071 219 → 165, 023 549 → 501, 036 425 → 377 (−484 tris),
026 190 → 148. Nothing moved in plan, doors, `--insides`, `--overlaps`, `--doubles` or `--intersect`.

## Turn 964 — the rest of the concept art into the pedestrian looks: the hi-vis shoulder pads, the SWAT chest star, and the gang, scientist, redneck, army and prison palettes

- **Date:** 2026-12-27
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`, `assets/models/peds/ped_316.glb`, `port/3D/ped_looks.hpp`, `port/3D/models3d_draw.hpp`, `port/3D/models3d_draw.cpp`, `tools/models/pedpose.py`, `tools/models/modelsheet.py`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** builds 0/1/2: **34 534 faces** (34 404; +130 = two pads of 60 faces — 4 quad bands × 10 sides + 10-tri cap fans — and the 10-tri star), `modelsheet --ped-outfit 4284` (police + gloves, no star): 16 038 tri (15 828, +210 = `ped_vest_pad` 200 + `ped_vest_badge` 10), 31 mats (29), 0 degenerate, inv 4 (unchanged), open 706 (696); hidden runs (test folder, API 4629, `TESTDIST=0.35`, `NOPOST=1`): `[testped] remap -1 swat: outfit 0x800030bc` (star + pads), `remap 0 blue police: outfit 0x800020bc` (pads, no star), `remap 4 army: outfit 0x800000bc shirt 0.30 0.35 0.21 …` (`kArmyColours`), `remap 1 green police: outfit 0xb4` (sampled, unchanged); civilian looks 5/6/7/8/9/10/11/13 `0x80000120`, 7 `0x80000128`, 22 `0x80000020` with their own palettes; 14/16/17/21 sampled as before; `[models3d] 149 models, 794 576 triangles, 0 failed`; sheets of all looks looked at

**Problem.** Turn 959 finished the police/SWAT palette and details; the remaining 56 artwork files still carried unused
looks: the Gangs sheet (`ConceptArts-GTA2-Gangs`) and the character sheets (Redneck, Scientist, HareKrishna,
RussianMafia-Son, Military, Unknown7/9) agree with the wiki ("Zaibatsu: black or dark grey suits", "Yakuza: dark blue",
"Hare Krishna: orange", "Rednecks: blue jeans", "Russian Mafia: red", "SRS: gold") and show garments the sprite
palettes flatten to one dark colour — the redneck's green plaid shirt over an orange tee, the scientist's gold coverall,
the red bomber jacket, the saffron coat, the orange prison jumpsuit, the olive army. And the hi-vis cops/SWAT in the
Sketch-Sheet and SWAT2 carry **shoulder pads** over the upper arms plus the SWAT chest star, which the model lacked.

**Fix.**
- `build_ped.py`: `ped_vest_pad` — a short band round each upper arm in the arm loop (`loft` 5 rings, x1.16-1.19 of the
  sleeve's 14.5 mm ring, 2.5 mm proud, ends rolled onto the sleeve, weighted with `arm_weights`), drawn with `kPedPads`;
  `ped_vest_badge` — `vest_point()` (a point on the vest's own ellipse) and `vest_star()` (a ten-vertex five-point star
  conformed to the vest, centre 1.1 mm proud), 7.5 mm radius at the left chest between the chest pouches, drawn with
  `kPedVestBadge`; MATERIAL_BASE/MATERIAL_PBR and `modelsheet.py`/`pedpose.py` (`PADS = 1 << 13`, `VEST_BADGE = 1 << 12`)
  follow the two names.
- `models3d_draw.{hpp,cpp}`: `kPedVestBadge = 1u << 12` and `kPedPads = 1u << 13`; `PedPartOf` gives `ped_vest_badge`
  and `ped_vest_pad` their own bits (checked before `ped_vest`); the star is slot 10 (`trim`) with the badge's metallic
  highlight; the pad stays slot 6 (the vest's colour).
- `ped_looks.hpp`: eleven new palettes sampled from the art — `kRedneckColours` / `kRedneckBlondColours` (green plaid
  #5F8460 over the orange tee #B85A2C, denim #47656F, ginger / blond hair), `kScientistColours` (gold #C49A48 coverall,
  black undersuit, red-brown hair #82472F), `kZaibatsuColours` (black suit, off-white shirt), `kKrishnaColours` (saffron
  #C3721E coat, brown inner shirt), `kRussianColours` (red #9E3018 jacket, white shirt, brown trousers #5E4A3B),
  `kLoonyColours` (green #1C851F hoodie, jeans), `kYakuzaColours` (dark blue #2E3F73 suit, white shirt),
  `kPrisonColours` (orange #A8540D jumpsuit), `kArmyColours` (olive #4B5736 uniform and helmet, pale blue-white
  lenses). `Of()`: redneck 5/6, scientist 7, zaibatsu 8, kristna 9, russian 10, loony 11, yakuza 13, prison 22 all take
  authored palettes (the redneck and the scientist also the jacket layer so the open shirt / coverall shows the tee /
  undersuit); fireman 14 and medic 16 stay sampled; army 4 takes `kArmyColours`; blue police and SWAT add `kPedPads`,
  SWAT adds `kPedVestBadge`. The `ped_vest_badge` and `ped_vest_pad` materials only draw on the looks that set the bits.

**Measured.** Faces per build 34 404 → **34 534** (+130: pads 80, star 50 in quads/tris); outfit 4284: 15 828 → 16 038
tri, 29 → 31 materials, degenerate 0, inv 4 (unchanged), open 696 → 706. The look log: SWAT outfit 0x800010bc →
**0x800030bc** (pads + star), blue police 0x800020bc (pads, no star), army 0xb4 sampled → **0x800000bc** with olive
0.30 0.35 0.21, redneck outfit 0x20 → **0x80000120** `shirt 0.72 0.35 0.17 pants 0.28 0.40 0.44`, scientist 0x28 →
**0x80000128** (gloves + jacket), zaibatsu/russian/yakuza/loony/kristna `0x80000120` with their own colours, prison
`0x80000020` orange 0.66 0.31 0.05, green police 0xb4 unchanged. 149 models / 794 576 tris / 0 failed. Still open: the
red "L" badge of the Loonie art, the scientist's mask, the SWAT balaclava, the special agents' blue coat (they share
the cops' remap 0), and the Other/Unknown sheets (no canonical look to attach them to).

## Turn 965 — the livery audit of all 83 cars in the viewer: a chroma fold for the paint's own sheen and a rim fold round the ignored windows

- **Date:** 2026-12-27
- **Area:** textures
- **Files:** `port/3D/car_livery.cpp`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** 77 sprite dumps swept with the new build (`REG2_3D_CARLIVDUMP`): detail 47 640 → **47 394** (−246) on 9 sprites (61 79, 48 70, 21 28, 19 23, 41 22, 17 14, 47 5, 13 3, 50 2), no pixel gained a detail bit, segment colours and shares unchanged; 83 models at 2 angles in the viewer (166 shots) + 83 sheets re-dumped (`tools/audit/car_sheet_dump.py`)

**Problem.** The user asked for every model to be looked at in the preview, one by one — no artefacts on the lacquer. The
viewer pass over all 83 cars, 2 angles each, plus the sheet of every sprite: the body lacquer itself is one even colour
per segment everywhere (the flank tile flat, the roof flat, the plan flat between details). What is left on the paint is
the sharpened **detail** layer, and it has two kinds of pixel the fleet review could still classify as noise rather than
art: a component that is nothing but the panel's own paint lightened by the artist's sheen, and the frame the art draws
round a window pane the window pass (turn 864) already ignores — its pale rim stays detail right beside the model's own
glass.

**Fix.**
- `Analyze`, after the speck fold: a detail component larger than `kSpeckMax` whose pixels all carry the **chroma vector**
  of the panel's own paint (saturation × hue unit vector, so the palette's shade ramp and its drift in hue do not count)
  and are no darker than that paint (0.95 × the segment's luminance) folds into the lacquer of its fill label — the same
  fold the speck pass does, for the sheen that is too big for it. Requires a chromatic segment (saturation ≥ 0.10) and a
  paint-class majority with no lamp pixel, so a white engine block on a grey body, a checker, a decal never folds.
- `Analyze`, window pass: the non-canopy branch now takes the **rim** round the ignored pane the way turn 881 takes the
  canopy's: a 3-px walk out through detail pixels only, and only a pixel whose colour is that panel's own paint
  (`LiveryDistance < 1.15` or the gloss step of `IsHighlightOf`), so the Meteor's engine beside its screen, a lamp, the
  beacon and a glass-class pixel stay art.

**Measured.** The audit (83 models, 166 viewer shots, all 83 sheets): clean lacquer on every car; the visible marks are
the sprite's own art — the Meteor's (048) exposed engine, the Rumbler's (071) white stripes (constant across all 12 remap
variants), the Tank's camo and turret, the Taxi (056) and Taxi Xpress (051) checkers, the soft tops (Beamer, Minx,
Morton, Maurice, Arachnid, T-Rex), the Container/Transporter/TV Van planks and the Train's corrugation. The folds:
detail 47 640 → 47 394 (9 sprites, 246 px). Still open, measured but not changed this turn: the pale **window glare**
pixels some sprites draw in the pane (sprite 63 the Z-Type's (180,155,176) / (236,204,237) lavender, 35 px read as chrome,
44 as paint) — the class map reads them as paint/chrome, so `isClassGlass` fails and the window pass never sees them;
their panes are also 7 px wide of a 34 px body, under the 35 % width gate. Folding them needs a glare rule in the window
pass or a glass reading for that palette entry.

## Turn 966 — hero car models: the Gemini Taxi Xpress reference documented, the plan for all 83 cars written

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `docs-3d/models-kb/13-hero-car-pipeline.md`, `docs-3d/models-kb/README.md`, `docs-3d/STATUS-3D.md`
- **Verified:** the Gemini script run headless (`blender -b --factory-startup --python TaxiXpress.py`, Blender 5.3.1): 33 mesh objects, **44 068 triangles**, bbox 1.95 × 4.80 × 1.66 m, 10 `TX_*` materials; no car model, spec or builder changed (docs only — `git diff` of the turn touches 3 markdown files)

**Problem.** The user pointed at the Gemini Taxi Xpress script (`…/referencje/gemini/TaxiXpress.py`, 1 406 lines,
with its 7-view sheet) as the style/quality bar he expects, and wants it used to refine the hero geometry and to
get the documentation done for all the remaining cars. Until now the only description of that reference was in the
other session's working copy (`…/atlas-pojazdy/narzedzia/`) — nothing in the repo said what the script builds,
what of it transfers, or which of the 83 cars is left.

**Fix.** New KB chapter [13-hero-car-pipeline.md](models-kb/13-hero-car-pipeline.md), linked from the KB README,
and open item 45 in this file:
- the reference's section map with line ranges and triangle counts per object (body 9 888, fenders 3 376 + 2 928,
  flares 2 280 × 2, wheels 2 400 × 4, bumpers 2 016 × 2, checker band 2 264, grille 412 + 120 + 416, lamps 768,
  roof sign 252 …) and its 10 materials with the PBR values;
- the four techniques worth copying: body = 15 stations × 7 fixed profile levels + 4 cap quads on the centre plane
  + Mirror + Subsurf 2; **3-step inset windows** (15 mm paint rim → 16 mm / −20 mm recessed rubber seal → 10 mm
  glass rim, `split_at_center` for the V pillar); **fenders as closed solids** (8-point `make_fender_section`, 7
  sections, Boolean EXACT wheel cutter of 24 steps, 5-point flare ring × 26 steps, dark liner); swept chrome
  bumpers along a path;
- the diff against the in-game pipeline (metres vs cells, sprite-measured vs hand-authored, insets vs +2.2 mm
  panes, `TX_*` PBR vs `car_*` + plan UV, 44k vs 6-11k triangles) and why the hero techniques must not be copied
  into `build_car.py`;
- the plan for all 83 cars by `shape.body` family (`pontoon_40s` 15 — the family the reference fits, `finned_50s`
  4, `fastback` 2, `tapered` 1, `hypercar` 1, `bubble` 1, the other 59 by type), the first four templates to
  build (001 Wellard saloon, 035 Benson coupe — both with concept art in `referencje/`, 068 Van, 007 Box Truck),
  the per-car acceptance checklist (proportions from the spec at 4.8 m per cell, part list, 6-view sheet +
  wireframe, ≤ 60 000 tris) and the state table (051 and 070 started; 81 to do).

**Measured.** Docs only: 3 markdown files, no build, no model, no audit number moved (fleet stays t963's: 546 334
tri, `--slivers` 17 665, plan 0.9574).

## Turn 966 — one-pixel lines and the sheen step are not details: the thin-line fold and the pixel sheen fold (detail 47 394 → 38 620)

- **Date:** 2026-12-27
- **Area:** textures
- **Files:** `port/3D/car_livery.cpp`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** 77 sprite dumps (new build): detail 47 394 → **38 620** (−8 774: thin lines 7 046, sheen 1 728), no pixel gained a detail bit, segment colours, ids and shares unchanged; sheets of 11 affected cars re-dumped and compared before/after (Z-Type 63, Taxi 50, Medicar 29, Pacifier 3, Stinger 40, Meteor 42, Tank 48, SWAT Van 46, Train 53, Train FB 55, Karma Bus 26)

**Problem.** Turn 965's audit left the lacquer even but the plan tile still carried the sprite's own *line work*: the
artist draws panel seams, creases and the pale rim of every screen as a single pixel, and draws the sheen as a 2-3 px
patch a step lighter than the body. The plan is stretched 16× onto the body, so a 1 px line becomes a 16 px smear of
another colour — the dark hairlines over the Z-Type's (070) flanks and the cream patches beside them, the Stinger's
(046) arch, the Tanker's (055) deck lines: what the user called "artefakty". The turn-962 chroma fold needs the whole
component to be the paint, and these lines sit inside a component that also holds the creases, so their share never
reached 75 %; the speck fold is too small for them.

**Fix.** Two folds in `Analyze`, after the chroma fold:
- **thin line**: a detail pixel with at most two detail neighbours of eight — a line, not a shape — folds into the
  lacquer of its fill label. Lamps (material 5/6/7) and glass (1) never fold at any size; chrome (2) folds only when
  thin (a grille has an interior, a chrome strip along a flank does not); paint, trim and dark fold. 7 046 px.
- **sheen**: a paint-class detail pixel whose chroma vector is the fill segment's own and that is at least 1.30× its
  luminance is the artist's sheen of exactly that paint, whatever component it belongs to. 1 728 px, 62 sprites.
  A decal is another chroma, a lamp is another class, and a segment with saturation under 0.10 is never compared, so
  a white engine block on a grey body stays.

**Measured.** Detail by class, before → after: paint 24 496 → 18 340, trim 5 075 → 4 335, dark 9 670 → 8 132, chrome
2 454 → 2 114; glass 3 167, head lamps 1 390, tail lamps 886, beacons 256 unchanged (light never folds). Sheets: the
Z-Type loses the flank hairlines and the brightest cream rows, the Taxi keeps every checker square (detail 550 → 458,
the vertical bars beside the checker are gone), the Medicar keeps the cross. Still open from turn 965: the sprite's
pale **window glare** is chrome-class in the class map and cannot be folded by colour without taking the chrome
grilles with it (measured: 963 such pixels over 56 sprites, 221 of them the Rumbler's chrome finish).

## Turn 967 — 1940s pontoon wheels: whitewall ring and chrome hub cap (the reference's 1940s wheel, 18 cars)

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_{000,001,010,014,018,028,029,031,035,039,042,050,051,056,070,074,075,077}.glb`, `docs-3d/STATUS-3D.md`, `docs-3d/models-kb/{05,12,13}*.md`
- **Verified:** `carcheck.py` 83 cars / 0 flagged, plan mean 0.9574 (min 0.9048) unchanged; `--insides` 0.993 trim / 18 paint / 30 see-through / 129 of 165 doors unchanged; `--doors` clean, `--overlaps` 0, `--doubles` 0; `--intersect` only the peer's uncommitted 086 (4 `car_glass/car_paint`); fleet 549 934 tri (was 546 334, +200 each on 18 cars), `--slivers` 17 665 unchanged; `test_build_car.py` 40 ok; a sheet of 051 looked at (the wheel reads as a whitewall ring with a bright hub cap)

**Problem.** The user: "sama taksówka pozostała taka sama albo bardzo podobna, nic się praktycznie nie zmieniło" — after t961 / t963 the in-game Taxi Xpress (051) only changed its windscreen top rows and some needle triangles. Measured against the Gemini Taxi Xpress hero reference the 1940s wheel is the most visible missing detail: the reference draws a **whitewall ring and a chrome hub cap** on every 1940s car, and the in-game pontoon wheels were a plain black octagon with a flat grey rim disc (`wheel()`: rim fan at `radius * 0.50`, the whitewall band only for `style == "medicar"` since turn 289).

**Fix.** `build_car.py`, `wheel()`: the whitewall band (radius 0.54..0.76, CHROME, 1.8 mm proud of the sidewall) now also applies to the 1940s pontoon bodies
(`shape.body` in `pontoon_40s`, `fastback`, `tapered` — 18 cars); inside the grey rim a **chrome hub cap** disc (radius `radius * 0.30`, 2.4 mm proud of the rim fan, its rim edge a short cylinder from the rim plane). The medicar keeps its own band (its shape is not pontoon).

**Measured.** 18 models changed (the other 65 are byte-identical; 069 / 086 are the peer's uncommitted models): +200
triangles each (whitewall 2 quads × 10 sides per wheel + the 10-quad cap fan and 10-quad cap edge on 4 wheels),
fleet 546 334 → **549 934** tri, `--slivers` 17 665 unchanged, no new crossings/overlaps/doubles; 051 6 834 →
7 034 tri (chrome 188 → 388). Plan, doors, `--insides` and `--intersect` unchanged.

## Turn 968 — the night sky takes the concept art's city glow (violet, not navy) and the night clouds follow the sky's hue

- **Date:** 2026-12-27
- **Area:** renderer
- **Files:** `port/3D/frame3d.cpp`, `port/3D/shader/sky.frag.glsl`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** hidden runs (bil, `tp 192.5 54.5`, TPP, hour 22, `REG2_3D_WEATHER=clear` settled 4.5 s, sky band 60..300 × 300..1300, mean RGB): clear night `15.1/18.4/25.6` → **23.4/17.7/22.6**, median `#0E1118` → **`#131015`** (R/B 0.58 → 0.90, G/B 0.71 → 0.78); overcast night `15.5/16.5/19.2` → **18.7/14.5/16.0**; A/B with `REG2_3D_NIGHTSKY=0` at the same camera reproduces the old picture (median `#0E1118`, mean `15.1/18.4/25.6`); noon and dusk means unchanged (`104.3/112.3/102.5` and `112.7/91.2/67.6`); screenshots looked at (clear/overcast/fog night, dusk, noon); build clean (the sky SPIR-V regenerated)

**Problem.** The 56 artwork files show a night city on three screens — the Anywhere City street (also on the lower
strip of the Sketch-Sheet) and the dusk-race render. Their night is lit by a city: the sky is a warm violet
(`#291F27` — linear 0.022/0.014/0.020, red and blue equal, green two thirds) or magenta (`#55243D`), the sky
light-polluted by the sodium lamps and windows. The 3D view's night sky was the cold navy of a dark place:
`SunForState`'s `nightSky` = `0.030 0.038 0.060` (green above red, blue twice the red), and `sky.frag.glsl`'s night
cloud palette mixed the horizon with a fixed cold blue `(0.16, 0.20, 0.30)` so the clouds stayed navy whatever hue
the sky had. Measured at the night street: the clear night sky median `#0E1118` (R/B 0.58), clouds a bluer grey.

**Fix.**
- `frame3d.cpp` `SunForState`: the clock's night sky `nightSky` `0.030 0.038 0.060` → **`0.050 0.031 0.046`** — the
  art's violet at the old luminance (0.0427), so the weather palette's dayness scale, the fog's brightness and the
  moon's disc do not move; the clock colour is what `WeatherSky()` tints the dome, the fog's `uSkyColour`, the
  water's sky reflection and the moon's glow with, so the whole night sky picks the hue up. `REG2_3D_NIGHTSKY=0`
  returns the old navy for an A/B (read once at startup).
- `sky.frag.glsl`: `nightLit` = `mix(uHorizon * 1.10, nightHue * 0.199, 0.55)` with `nightHue = uHorizon / luma`
  — the dark half of a night cloud now takes the horizon's own hue at the luminance of the old fixed blue
  (0.199), so the clouds follow the city glow instead of staying navy.

**Measured.** Clear night sky median `#0E1118` → **`#131015`** (mean `15.1/18.4/25.6` → `23.4/17.7/22.6`): the
art's ratio is R/B 1.05, G/B 0.79 — now 0.90 / 0.78 (was 0.58 / 0.71). Overcast night `15.5/16.5/19.2` →
`18.7/14.5/16.0`. Noon (`104.3/112.3/102.5`) and dusk (`112.7/91.2/67.6`) unchanged in brightness.
Still open for the art's city: the wet-road mirror under sodium lamps is the weather's own wet state (already
present after rain); the art's green-lit doorway has no neon of that hue in bil's map data.

## Turn 967 — the plan reads the sprite's own pixels (no second resample) and a pin-hole in the detail is art again (Taxi Xpress checker)

- **Date:** 2026-12-27
- **Area:** textures
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/car_livery.cpp`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** 77 sprite dumps (new build): detail 38 620 → **38 678** (+58 pin-hole px on 19 sprites: 64 9, 66 9, 50 6, 18 4, 48 4, 20 3, 42 3, 49 3, 45 2, …), no pixel lost a detail bit, segment colours / ids / shares identical; all 83 sheets re-dumped (`tools/audit/car_sheet_dump.py`) and the Taxi Xpress (051) re-rendered in the viewer (car_051, az 3.45 / el 0.85 / dist 1.55) against the user's screenshot

**Problem.** The user's screenshot of the Taxi Xpress: the checker bands were soft white blobs with grey smudges
and a brown dot in every second square; the sprite's 1-px lines were organic sploshes. Two causes: the plan tile
sampled the 16x Lanczos-upscaled copy through a **second bilinear resample** at ~22 texels a source pixel, so every
detail bled over its neighbour; and the labelling had turned the grey square of each checker cell into lacquer (the
class map reads it as a lamp, paint weight 0, and `highlightPaint` accepted it), which the plan drew as a hole.

**Fix.**
- `BuildCarSheet`, plan tile: the texel reads the **source pixel** (`cleanArt`), one pixel at a time, instead of
  resampling `scaled`. The lacquer/source mix (paint weight smoothstep 0.45..0.55) is unchanged, so paint is still
  one flat lacquer and detail is still the sprite's own colour — only without the resample smear. `REG2_3D_CARPLANBIL=1`
  restores the old bilinear read for an A/B.
- `Analyze`, new last pass (after the sheen fold): a **pin-hole** — an opaque lacquer island of at most 4 px,
  completely enclosed (8-neighbourhood) by detail pixels of a non-paint class (trim / chrome / glass / lamp) — is a
  gap in that detail, not a panel: the sprite's own colour and the detail bit come back (`mDetail` 255, `mLabel` 255,
  `mPaint` 0). 58 px over 19 sprites (the Taxi 6, the Taxi Xpress 2, the Transporters 9, …). No segment, id or share
  moves (the pass runs after them).

**Measured.** Dumps: +58 detail px, nothing lost, segments identical. Viewer: the checker is a checker again (square
white / taupe cells, no brown dot), the `scaled` sharpening still feeds the end panels. Still open, and measured this
turn: the sprites' **pale gloss streak** (the Taxi Xpress' bonnet centre line, 2 px wide × 13 px, colour (164,144,143),
the same palette grey the sprite uses for its checker and the Tanker for its ladder) cannot be told from pale trim
by colour, width, component or neighbourhood density — four candidate rules were measured (1 744 / 1 938 / 1 809 /
1 707 px fleet-wide) and every one of them also ate the Tanker's ladder, the Container's corrugation and the Cop
Car's white stripes, so none was shipped.

## Turn 969 — the Gemini Taxi Xpress hero model is in the repo and in the model viewer (Hero group)

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/hero/taxi_xpress.py` (the Gemini reference, copied verbatim), `tools/models/hero/export_hero.py`, `assets/models/hero/car_051_hero.glb`, `docs-3d/models-kb/13-hero-car-pipeline.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `blender -b --factory-startup --python tools/models/hero/export_hero.py -- tools/models/hero/taxi_xpress.py assets/models/hero/car_051_hero.glb` → **43 748 tris**, bbox x ±0.28125 (0.5625 wide), y 0..0.53, z ±0.5 (1.00 long) — the 051 footprint; headlights z −0.476..−0.445 (nose at −z), tail lamps z +0.445; sign text on the roof y 0.504..0.520; viewer `GET /api/models` lists `hero` → `hero/car_051_hero` (Hero 1), page screenshot shows the smooth rounded taxi next to the NPC; no `assets/models/cars/` file, spec, builder or audit number touched

**Problem.** The user: "tu masz skrypt na gotową taksówkę, to co ty robisz?" — the finished (smooth, subsurf, inset-window) taxi from
`/mnt/Storage/Games/GTA 2/tmp/atlas-pojazdy/referencje/gemini/TaxiXpress.py` was sitting outside the repository and
never reached the model viewer, while the in-game 051 the user was looking at (`assets/models/cars/car_051.glb`,
7 034 tri, flat 4-chord sections) got only small tweaks.

**Fix.**
- `tools/models/hero/taxi_xpress.py`: the Gemini script copied into the repo verbatim (1 406 lines: body 15 stations ×
  7 points + Subsurf 2, 3-step inset windows with a recessed rubber seal, lofted fender solids with Boolean wheel
  arches and flare rings, swept bumpers, procedural materials, studio).
- `tools/models/hero/export_hero.py`: a Blender exporter for hero scripts — runs the build (`__main__`), drops the
  studio (lights, cameras, floor, the Boolean cutters `Cutter_*`, hidden helpers), converts curves/text to meshes and
  applies every modifier (Mirror, Subsurf, Boolean) so the vertex data is final, flattens each `TX_*` material to a
  plain Principled BSDF colour (glTF cannot carry the procedural node trees; colour/metallic/roughness table in the
  file), turns the car to the game axes (contract 00-contracts-and-axes: +x the car's right, +y up, −z the nose; the
  hero builds front −Y) and scales it to the game footprint (`--size W H L`, default 051: 0.5625 × 0.53 × 1.0; `--raw`
  keeps metres).
- `assets/models/hero/car_051_hero.glb`: the exported model — a new `hero` folder under `assets/models`, which the
  model viewer lists as its own **Hero** group (no livery sheet: the hero materials are `TX_*`, not `car_*`).

**Measured.** 43 748 triangles (44 068 before the cutters and the curve conversion), ten materials: `TX_Taxi_Yellow`
17 616, `TX_Chrome` 9 908, `TX_Rubber` 7 604, `TX_Dark_Steel` 2 928, `TX_Checker_Stripe` 2 840, `TX_Cabin_Glass` 1 792,
`TX_Headlight_Glow` 464, `TX_Taillight_Glow` 336, `TX_Sign_Text` 256, `TX_Sign_Glow` 4. Nothing else changed: the
in-game cars, specs, audits and `build_car.py` are untouched (the 1940s smoothing experiment — PCHIP wing sections,
sin² roof arc, deeper roof dome — was measured in a scratch worktree and dropped from this turn: crown 0.20 + sin² is
clean over the fleet, roof_arc 0.22 crossed the trim band on 056).

## Turn 970 — the car livery library rewritten from scratch: quantise the sprite into inks, draw only what is thick enough to be a shape

- **Date:** 2026-12-27
- **Area:** textures
- **Files:** `port/3D/car_livery.cpp`, `port/3D/car_livery.hpp`, `port/3D/models3d_draw.cpp`, `tools/audit/car_livery_fleet.py`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** 77 sprite dumps (`REG2_3D_CARLIVDUMP`, flat map written behind the "FLAT" tag): detail 25 872 px of 197 568 opaque (13.1 %), segments per sprite 1×61, 2×12, 3×2, 4×2; 10 sheets re-dumped and the Taxi Xpress (051), Taxi (056), Medicar (034) and Meteor (048) rendered in the model viewer at the user's camera; all 77 flat maps compared side by side with the sprite art; `car_livery.cpp` 2 915 → 1 408 lines

**Problem.** The user: "tekstura wygląda jakby ktoś nasrał, jakość jest nieakceptowalna. Stwórz ten algorytm od nowa na świeżo". The
old scan was a per-pixel classifier plus a stack of folds (chroma fold, thin-line fold, sheen fold, pin-hole fold, window
pass, canopy pass…). Every fold was a patch on the one before: the plan kept the sprite's shading (gloss streaks, soft
brown/cream ramps), its anti-aliased edges and its line work, upscaled ~16× — the Taxi Xpress came out with a grey
streak down the bonnet, blobs round the roof light and a checker of soft smeared squares.

**Fix — a new algorithm: quantise, then keep what is thick.**
- `Analyze` (rewritten): the sprite's unique colours are clustered with **k-means (K = 10)** in a shade-tolerant space
  (chroma vector `sat·(cos hue, sin hue)` + luminance; luminance weighs 0.22 on a chromatic ink and 1.05 on a neutral,
  so a paint's shade ramp is one ink while white / grey / black stay apart). Clusters of one paint hue are merged into
  **families**; the largest family is the body lacquer, a second family is a lacquer segment only when it is solid
  paint (≥ 6 % of the sprite, saturation ≥ 0.30, not glass — the Medicar's cream roof), and a family the fixed mask
  (`car_livery_fixed.bin`) marks is always its own segment. Every other family is an **ink**.
- Lacquer colour per segment: the circular mean hue / mean saturation / mean value of its pixels between the 25th and
  85th luminance percentile (the old recipe), × the car-paint shade; ink colours: the family's mean RGB.
- **Detail = an ink thick enough to be a shape**: a pixel is a core when itself and its four orthogonal neighbours are
  feature ink; the detail kept is the core grown by one pixel. A gloss streak, a seam, a glint, an anti-aliased edge
  has no such core and falls into the lacquer; a checker cell, a lamp, a stripe, a grille has one. A component with a
  lamp-class pixel (head / tail lens, the beacon bar) is kept at any size. The silhouette ring and any dropped pixel
  take the nearest segment's lacquer (fill-label BFS, as before).
- Windows stay the model's own glass (the class-map glass component that runs across the body is painted with the
  panel's lacquer; a bright band a quarter of the body long is a soft top's roof segment — the turn-864/878/880 rules,
  now on the new labels). Regions (`mSide/mTop/mFront/mRear/mRoof`) are picked as before.
- `Analysis::mFlat` (new): one flat `0xAABBGGRR` per source pixel. `BuildCarSheet` reads it **pixel by pixel** for the
  plan tile and the end panels (no resample of the art at all); the texture is filtered linearly on the model, so the
  edges are anti-aliased at display resolution instead of smeared over a source pixel. `SharpenDetail`, `ColourAt`,
  `PaintWeightAt` stay for the paths that still use the sprite's own pixels.
- `tools/audit/car_livery_fleet.py` reads the appended flat map (dump tag "FLAT").

**Measured.** Fleet (77 sprites): 25 872 detail px of 197 568 opaque (13.1 %) — was 38 678 detail px in the folds world
(t966) and 47 640 before t965; segments 1×61, 2×12, 3×2, 4×2. Taxi Xpress: the grey bonnet streak, the dark seams and
the roof-light frame are gone, the checker is crisp squares of white and grey on one flat amber body; Taxi: checker kept
complete (black, grey, white cells), bonnet flat; Medicar: red flanks, cream roof and bonnet, red cross in the plan;
Meteor: brown body with the white engine parts only. Still open: the windows a few sprites draw in a colour the class
map does not call glass (the Rumbler's lavender band, the Karma Bus' black hatch, the Z-Type's dark arcs) stay as
detail blobs, and the sprite's front bumper strip still lands on the bonnet's front through the plan UV.

## Turn 971 — the amber vest goes to the SWAT, the blue police is blue, and the character body takes the gang looks

- **Date:** 2026-12-27
- **Area:** peds
- **Files:** `port/3D/ped_looks.hpp`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** the cop sprites read with `tools/atlas/ped_atlas.py` out of `bil.sty`/`ste.sty`/`wil.sty` (all three palettes identical): SWAT (cop block 316, remap -1, the cop sprite with no remap) warm pixels `#4B330A` ×8, `#724602` ×3, `#B97F1A` ×3, `#D88401`, `#FDC804`, `#E3C022`, over the blues `#183051` ×7 / `#273B53` ×5 / `#203F62`; blue police (remap 0) cloth `#082C3D` ×7, `#0E394A` ×4, `#1A586A` high light `#4C688B` ×3 / `#769DCD` / `#A0CBF3`, warm pixels only the 4 skin ones (`#E79767`, `#FFA76F`); hidden run, test stand `REG2_3D_TESTMODEL=0 REG2_3D_TESTPEDMODEL=316 REG2_3D_TESTPED=0` → `[testped] remap 0 blue police: outfit 0x800020bc`, `REG2_3D_TESTPED=-1` → `remap -1 swat: outfit 0x800030bc`; screenshots looked at (`/mnt/Storage/Games/GTA 2/tmp/policja-2/t972-policja-blisko-zoom.png` navy uniform + steel-blue vest + pale stripes + smoked goggles, `t972-swat-blisko-zoom.png` navy-black uniform + orange vest, pads and star); character body: `REG2_3D_TESTPEDMODEL=158 REG2_3D_TESTPED=9` → `remap 9 kristna: outfit 0x80000120` (before turn 971 `0x0`), 11 → loony, 5 → redneck, 0 → `-` (the FBI's own sampled blue sprite), and in the street run `bil` (`tp 128 128`, `100 150`, …) `block 158 remap 8 zaibatsu outfit 0x80000120, tex 18x24` — a gangster on the character body in the black suit; build clean
- **Problem.** Turn 957-964 gave the blue police the concept art's golden amber vest (#D9A136) and the SWAT the darker
  tan one, but the game's own 2D art says the opposite: the cop sprite with **no remap** (the SWAT — `Police_38.cpp`
  `SpawnSWAT` sets remap -1) is the one with the golden-orange vest, and the four `ped_remap_*_police` palettes
  recolour the whole cop sprite blue/green/red/yellow with no warm colour at all — the blue police is blue. And the
  gang palettes of turn 964 reached only the civilian body (0): `Of(158, remap)` returned an empty look for every
  remap but the player's 25, while the game draws every gang member, gang dummy, gang driver, chain group, the FBI and
  every script-created ped on the **character body** (`Char_Pool.cpp`, `Ped.cpp`'s default `mGraphicType`), so those
  gangsters wore the sprite's six colours with no garment layers.
- **Fix.**
  - `ped_looks.hpp` `kPoliceColours`: the vest `0.85 0.63 0.21` → **`0.243 0.392 0.525`** (the steel blue of the
    sprite's highlights, #3E6486) and the goggles `0.86 0.68 0.22` → **`0.05 0.09 0.13`** (smoked blue — the officer's
    sprite has no amber anywhere); the navy shirt, trousers and helmet stay. The vest's stripes and the shoulder pads
    take the vest's / trim's slots, so they follow.
  - `kPoliceColours`'s and `kSwatColours`'s comments rewritten with the measured sprite palettes.
  - `kSwatColours`: the vest `0.66 0.48 0.20` → **`0.85 0.55 0.11`**, the orange #D98C1C between the SWAT sprite's
    gold #D88401 / #E3C022; the amber goggle band, the pale star and the navy-black uniform stay.
  - `Of()`: the character body keeps only the player at remap 25 (`blockBase == 158 && remap == 25`) and takes every
    other look from the same table the civilian body uses.
- **Measured.** Blue police vest `0.85/0.63/0.21` (amber) → `0.24/0.39/0.53` (steel blue), goggles amber → smoked blue;
  SWAT vest `0.66/0.48/0.20` (tan) → `0.85/0.55/0.11` (orange); character-body looks outfit `0x0` → `0x80000120`
  (jacket + boots + authored palette) for remaps 5-11, 13, 22, e.g. the Zaibatsu gangster of the street run.

## Turn 972 — the 1940s pontoon family gets hero-style curvature (PCHIP wing sections, 8/12-chord arcs, deeper roof crown) — 18 cars

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_{000,001,010,014,018,028,029,031,035,039,042,050,051,056,070,074,075,077}.glb`, `tools/models/hero/{z_type.py,export_hero.py}`, `assets/models/hero/car_070_hero.glb`, `docs-3d/models-kb/{04,05,12,13}-*.md`
- **Verified:** `carcheck.py --json` 83 cars / 0 flagged / plan mean 0.9574 min 0.9048; `audit_car_models.py --insides` 129/165 doors, 18 paint, 30 see-through, 0.993 trim (same as the t967 baseline); `--overlaps` 0; `--doubles` 0; `--intersect` marks only 086 (the peer's uncommitted model); `test_build_car.py` 40 ok + the pre-existing `mesh: non-manifold edges 12` on 001; on the 18 rebuilt cars tris 114 810 → 161 784 (+46 974), slivers 3 028 → 6 678; fleet 549 934 → 596 908 tri, slivers 17 665 → 21 315; Z-Type hero export 184 604 tri

**Problem.** The user: "karoseria i kabina jest strasznie kanciasta i okropna" — the body and cabin of our game cars read as flat boxes next to the Gemini reference
(`TaxiXpress.py`, 15 stations × 7-point profile + subsurf 3, `Z-Type.py`, 11 stations × 14-point ring + subsurf 3,
both in [models-kb/13](models-kb/13-hero-car-pipeline.md)). `build_car.py` has no subsurf, so its curvature is only
what the chord counts give: the pontoon tub ring had 4 chords per half, the cabin 6, the wing fenders 5 fixed points
with visible corners, and the roof arc `sin(pi t)` (infinite curvature at the screen edges).

**Fix.** Five changes in `build_car.py`, all gated on `pontoon_body` (15 `pontoon_40s` + 2 `fastback` + 1 `tapered`
= the 18 cars whose `shape.body` is one of those):
- `build_threebox` `pontoon_fender`: new `wing_cols()` — the five wing anchors (0.0→y_in, 0.30→min(y_top+crown·0.45,
  y_top+(y_top−y_in)·0.55), 0.62→y_top+crown, 0.86→y_top−crown·0.25, 1.0→y_bot) refined by a monotone cubic
  (PCHIP tangents, harmonic mean, zeroed across a sign change), sampled 3 chords per span → 13 points instead of 5.
- `rounded_section` arc for the pontoon tub: `TUB_ARC` 4 → **8** (per half).
- `cabin_section_at`: `CABIN_ARC` 6 → **12** for the pontoon (not for the cone-tail kinds, `CONE_ARC` 16 stays).
- `cabin_crown` **0.14 → 0.20** (deeper dome across the roof); `roof_arc` stays 0.10.
- roof arc `sin(pi t) → sin(pi t)²` for the pontoon only (C1 at the screen/roof junction).

**Measured.** On the 18: tris 114 810 → 161 784 (+41 %), slivers 3 028 → 6 678; fleet 596 908 tri / 21 315 slivers
(the fleet total also carries the peer's uncommitted 069/086). `--insides` unchanged (129/165 doors, 18 paint,
30 see-through, 0.993 trim), `--overlaps` 0, `--doubles` 0, no new crossings (056's `car_paint_door_2/3` × `car_trim`
crossings that appeared in an earlier take are gone). Rejected measurements, all reverted: `sin²` on every shape
(039 and 042 each gained a see-through door cell: 35 see-through vs 30); `roof_arc` 0.14/0.18 (039 2 cells) and 0.22
(042 4 cells, and 056 crossings when the arcs were still low). Same turn: the second Gemini reference `Z-Type.py` is
now in the repo (`tools/models/hero/z_type.py`), `export_hero.py` learned the `ZT_*` flat colours, and the hero
Z-Type is exported to the viewer at 070's footprint (`assets/models/hero/car_070_hero.glb`, 184 604 tri,
0.5312 × 0.3126 × 1.0) — the Hero group now has both references side by side for the rebuild.

## Turn 973 — darker nights (ambient 0.30 → 0.20, sky × 0.72, clouds 0.199 → 0.14) and the Race render's magenta dusk

- **Date:** 2026-12-27
- **Area:** renderer
- **Files:** `port/3D/day_night3d.cpp`, `port/3D/frame3d.cpp`, `port/3D/shader/sky.frag.glsl`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** hidden run (bil, `tp 192.5 54.5`, TPP, `REG2_3D_WEATHER=clear`, 2560x1440 GL, frame mean RGB over rows 10 %..100 % / cols 5 %..80 %, before → after): hour 22 `40.9/37.0/45.1` → **`35.9/28.3/32.6`** (sky band `27.5/21.1/26.9` → `23.3/17.9/22.6`, R/B 1.02 → 1.03, G/B 0.78 → 0.79); hour 19 `99.2/71.8/49.0` → **`92.3/57.3/63.2`** (sky `97.1/81.9/81.0` → `94.3/72.1/90.8`: R/B 1.20 → 1.04, G/B 1.01 → 0.79 — green down, blue up); hour 0 `−8 %` (baseline measured at the same camera); hour 12 unchanged within the traffic/weather noise (`99.7/106.4/100.3` ↔ `98.2/105.7/102.9`); 2D view at night darkens with the 3D one (`25.0/33.0/54.3` → `19.4/27.7/45.8` at 0.30 vs 0.20, `REG2_3D_NIGHTAMBIENT` launch A/B); a lamp-lit wall at `128 128` keeps its lamp brightness; night weather states 33.6/26.0/27.6 (overcast), 34.6/26.0/27.7 (fog), 29.0/22.5/22.5 (rain); screenshots looked at (`/mnt/Storage/Games/GTA 2/tmp/atmosfera2/fin-h18.5.png`, `fin-h19.png`, `fin-h19.5.png`, `v2-h22.png`, `v2-noc-ulica.png`, `v2-noc-fog.png`); build clean
- **Problem.** The user: "improve the atmosphere further, only I'd like the nights darker". The nights were lit by an
  ambient of 0.30 (a third of noon) under a sky that turn 968 had set to the art's city-glow violet, so a night
  street read as a uniformly moonlit grey-blue with the sky one of the brightest parts — the Anywhere City night art
  is a dark street that its lamps and windows carry. And the art's second lighting half was still unused: the
  dusk-race render (`ConceptArt-GTA2-Render-Race.png`) is a pink-violet city glow (sky `#5E304C`, R/B 1.23, G/B 0.64;
  lit street `#784D6F`, R/B 1.08, G/B 0.70) while the game's half-light was amber on every surface (`duskTint`
  1.12/0.99/0.84, `duskSky` 0.34/0.25/0.20, GI `duskSky` 1.85/1.42/0.96).
- **Fix.**
  - `day_night3d.cpp` `NightAmbient()`: default **0.30 → 0.20** (the top-down view reads the same number through
    `OwnAmbient`, so both views dim together). `OwnAmbient`'s `duskTint` 1.12/0.99/0.84 → **1.10/0.90/1.00**.
  - `frame3d.cpp` `SunForState`: `nightSky` 0.050/0.031/0.046 → **0.036/0.0225/0.033** (same hue, luma 0.0427 →
    0.0307); the clock's `duskSky` 0.34/0.25/0.20 → **0.34/0.20/0.27** (same luma 0.27 vs 0.263, so `WeatherSky()`'s
    dayness scale does not move); the shape tint `duskTint` 1.06/0.99/0.90 → **1.08/0.94/1.03**; the GI hemisphere
    `duskSky` 1.85/1.42/0.96 → **1.78/1.24/1.30** and `duskGround` 0.98/0.74/0.46 → **0.96/0.70/0.62**.
  - `sky.frag.glsl`: `nightLit` = `mix(uHorizon * 1.10, nightHue * 0.14, 0.55)` (was 0.199) — the night clouds were
    the second-brightest thing over a dark street.
  - `REG2_3D_NIGHTAMBIENT` still overrides the night level and `REG2_3D_NIGHTSKY=0` the hue, for an A/B.
- **Measured.** Night 22 frame mean `40.9/37.0/45.1` → `35.9/28.3/32.6` (−12 % R, −23 % G, −28 % B) with the sky
  `27.5/21.1/26.9` → `23.3/17.9/22.6`; dusk 19 frame `99.2/71.8/49.0` (amber) → `92.3/57.3/63.2` (magenta: blue +29 %,
  green −20 %), dusk sky R/B 1.20 → 1.04, G/B 1.01 → 0.79 against the art's 1.23 / 0.64 at the sky top; day 12 and
  the lamp-lit wall unchanged; the dusk ramp 18.5 → 20 stays monotone.

## Turn 974 — the five Gemini vehicle references analysed (tris, modifiers, parts, aspect) and exported into the Hero viewer; the plan H83 to rework all 83 cars

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/hero/g4_bank_van.py`, `tools/models/hero/truck_cab.py`, `tools/models/hero/van.py`, `tools/models/hero/export_hero.py`, `assets/models/hero/car_004_hero.glb`, `assets/models/hero/car_063_hero.glb`, `assets/models/hero/car_068_hero.glb`, `assets/models/hero/car_051_hero.glb`, `assets/models/hero/car_070_hero.glb`, `docs-3d/models-kb/13-hero-car-pipeline.md`, `docs-3d/models-kb/05-car-state-and-open-items.md`, `docs-3d/models-kb/README.md`, `docs-3d/CARS-PLAN.md`, `docs-3d/STATUS-3D.md`
- **Verified:** five references built headless in Blender 5.3.1: Z-Type 184 604 tri / 125 parts / 13 mats (2.100 × 4.955 × 1.690 m); Taxi Xpress 43 748 / 34 / 10 (2.019 × 4.798 × 1.666); G4 Bank Van 163 286 / 21 (10 solids + 11 text, text 45 004 = 28 %) / 12 (2.870 × 8.233 × 3.365); Truck Cab 109 210 / 17 / 15 (2.564 × 3.910 × 2.862); Van 37 692 / 26 / 15 (2.298 × 4.194 × 1.961); sprite-vs-reference plan aspect: 004 −31 %, 051 −25 %, 070 −20 %, 068 −6 %, 063 +3 %; hero GLBs in the Hero group: 004 0.430 × 0.505 × 1.234, 051 0.415 × 0.348 × 1.000, 063 0.646 × 0.721 × 0.984, 068 0.616 × 0.526 × 1.125, 070 0.425 × 0.344 × 1.000 cells (uniform, vs 051 0.5625 × 0.53 × 1.0 and 070 0.5312 × 0.3126 × 1.0 before, stretched by `--size`); viewer catalog Hero: 5 models; `py_compile` on all three new scripts
- **Problem.** The user put five reference vehicle models in `…/referencje/gemini/` (two already in the repo as
  `taxi_xpress.py` / `z_type.py`, three new: G4 Bank Van, Truck Cab, Van) and asked for an analysis of shape,
  quality, details and geometry — how everything is made — and then a plan to rework all 83 sprite-derived game
  cars on that basis.
- **Fix.**
  - The three new references are in `tools/models/hero/` (`van.py` copied with its line-107 stray indent fixed —
    the original does not parse: `add_oriented_box`, `signs = [`); `export_hero.py` gains `--length L` (uniform
    scale to the sprite's cell length, keeping the reference's proportions), drops every studio-collection object,
    starts from `read_factory_settings(use_empty=True)` (truck_cab leaves the factory Cube in the scene: it was
    exported and lifted the model 1 m), and `HERO_COLOURS` covers all `G$_*` / `GTA2_*` materials.
  - All five hero GLBs re-exported with `--length` (size_px[1]/64): `car_004_hero` 163 286 tri, `car_051_hero`
    43 748, `car_063_hero` 109 210, `car_068_hero` 37 692, `car_070_hero` 184 604 — Hero group now 5 models.
  - `docs-3d/models-kb/13-hero-car-pipeline.md` rewritten: the measured table of the five, the aspect finding, a
    per-model section map (hull/glass/fenders/details/materials, with tri counts per part), the shared craft
    (loft + Subsurf, inset glass, Shrinkwrap/Solidify or BVH snap, Boolean cuts, revolves/sweeps, detail-
    vocabulary matrix), the defects fixed, the diff against `build_car.py`, and **plan H83**: principles,
    per-type triangle budget (14–38k/car, fleet ≤ 1.8M), generator steps G1–G9, family batches B1–B5 (15/12/8/
    32/16), hero-tier phase, budget gate/LOD, acceptance checklist.
  - `CARS-PLAN.md` P9, `05-car-state-and-open-items.md` item 3b and the kb `README.md` point at it.
- **Measured.** Hero vs game tris for the five: 004 163 286 ↔ 5 663 (28.8×), 051 43 748 ↔ 9 796 (4.5×), 063
  109 210 ↔ 11 897 (9.2×), 068 37 692 ↔ 6 368 (5.9×), 070 184 604 ↔ 8 772 (21.0×); fleet today 596 908 tri,
  7 192 avg (spec `type` averages 2.3k trailer … 11.8k tractor). Reference aspect vs the sprite footprint
  0.506↔0.349, 0.562↔0.421, 0.635↔0.656, 0.583↔0.548, 0.531↔0.424. Rejected: copying reference metres (aspect is
  not the sprite's), 3D text decals (45k tri), per-part objects for the game (draw calls), footprint-fit export
  (distorts the reference). The peer's uncommitted `car_069/086.glb` + `build_car.py` are not touched in this
  turn.

## Turn 975 — the pending onebox/cabbox windscreen glass-rows work landed (build_car.py) and the 5 affected cars rebuilt (011, 027, 041, 069, 086); repo housekeeping

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_011.glb`, `assets/models/cars/car_027.glb`, `assets/models/cars/car_041.glb`, `assets/models/cars/car_069.glb`, `assets/models/cars/car_086.glb`, `.vscode/mcp.json`, `.blender_ai/PROJECT.md`, `tools/models/build_models.py.bak`, `tools/models/peds.py.bak`, `docs-3d/models-kb/05-car-state-and-open-items.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `carcheck.py --all` **83 cars, 0 flagged**; `audit_car_models.py`: overhangs 0/83, `--doors` clean, `--insides` 129/165 doors over 0.95 / 18 paint / 30 see-through (0.993 trim), `--intersect` 0, `--overlaps` 0, `--doubles` 0, `--slivers` 21 321 (21 315 in the t972 tree); `test_build_car.py` 40 ok + the one expected `mesh: non-manifold edges 12`; fleet 596 908 → **596 814** tris; 069 and 086 rebuild byte-identical to the working-tree GLB (069) / re-synced to the builder (086, was 32 tris of glass stale)
- **Problem.** The working tree carried another session's uncommitted `build_car.py` change (comments "Turn 945"): a
  bus's windscreen band now comes from the game's table rows (`kind == "bus"` in the van-bonnet branch of
  `build_onebox`: band 13..25 of 256 on the Bus, 30..38 of 200 on the Karma Bus) and the front pane follows the
  sprite's measured `windscreen_band.glass_rows` on every one-box and cab-box car (Bus 13..25, Karma Bus 34..38,
  Ice-Cream Van 28..33, Pickup 32..34, U-Jerk 12..14, Wreck 4 57..61 guarded to the rake). Only 069 and 086 had
  been rebuilt, and 086 was one code iteration behind. The user asked for everything uncommitted to be committed
  and pushed.
- **Fix.** Landed the builder change as is; rebuilt every car the change touches (011, 027, 041, 069, 086 — the
  only specs with `glass_rows` under `build_onebox` / `build_cabbox`; 060, 076, 058, 003, 006, 059, 061 rebuild
  byte-identical); 086 rebuilt with the current code; gate re-run. Committed the rest of the tree with it:
  `.vscode/mcp.json` (the `codegraph` MCP server block removed), `.blender_ai/PROJECT.md` (ped-model notes),
  `tools/models/build_models.py.bak`, `tools/models/peds.py.bak`.
- **Measured.** Per car: 011 5 574 → 5 512 tris (−62; paint −50, trim −8, glass −4; bus band from the table rows),
  086 5 470 → 5 438 (−32 glass only, pane top 0.5502 → 0.5418), 027 7 648 (pane top 0.6629 → 0.5918), 041 5 818
  (pane front z −0.258 → −0.2521), 069 5 488 (already rebuilt). Slivers 21 315 → 21 321 (+6 from the Bus).
  Proposed: nothing rejected; the other onebox/cabbox cars without `glass_rows` are untouched (byte-identical
  rebuilds).

## Turn 976 — shoulders are deltoids, not tube ends (fuller shoulder cap, blend carried down the arm)

- **Date:** 2026-12-27
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`,
  `assets/models/peds/ped_316.glb`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** builds 0/1/2: **63 986 tris** (63 506), 111 materials, 47 joints; deltoid's first ring 1.8 → 6.4 mm
  (0.42 of the arm's radius, was 0.12), cap depth 1.80× the ring radius at the top (z half at the top ring
  0.0017 → 0.0059), blend runs 54 mm below the shoulder joint (was 18 mm); build 2 (`ped_316`) plain-shirt look:
  the open gap at the shoulder-armpit is closed; 8 looks × 4 poses (rest/walk/run/punch) rendered — no holes;
  hidden game (`test`, `tp 44.5 102`, TPP): `151 models, 1071868 triangles, 0 failed`, hero shot 3/4 clean

**Problem.** The user: "ręce wyglądają jak na zawiasie, chcę pełniejsze wypełnienie" — the shoulder cap hung under
the shirt's shelf as a cone (its first ring was 0.12 of the arm's radius = 1.8 mm), so the outer shoulder dipped
below the shelf and the arm read as a ball joint; on the tallest build (girth 1.0, height 1.03) the sleeve and the
torso did not meet at all — an open dark gap at the shoulder in the plain-shirt look. And the deltoid's blend from
the chest to the upper arm finished inside the cap: the last ring was already 100% `UpperArm`, so the whole
shoulder turned on one ring.

**Fix.** `build_ped.py`, `deltoid()`:
- `arc` starts at 0.42 (was 0.12): the cap's top ring is 6.4 mm instead of a 1.8 mm point, so the shoulder fills the
  corner between the shelf and the arm instead of hanging as a cone.
- each ring's front-back width is scaled `1.0 + 0.8·(1 - i/(n-1))^1.5`: the cap is up to 1.8× deeper front to back
  (a deltoid wrapping the side of the chest, not a tube end).
- two more rings below the cap (24 mm and 36 mm under the joint, radius factor 0.975 / 0.950, weights
  Chest 0.20 / 0.10 → UpperArm): the shoulder bends over 54 mm and the armpit stretches instead of splitting.

**Measured.** Ped GLB 63 506 → **63 986 tris** (+480: 2 rings × 10 sides × 2 arms × 5 arm lofts + the mannequin
copy), 111 materials, 47 joints; shoulder top ring 1.8 → 6.4 mm radius, cap z half at the top 0.0017 → 0.0059;
hidden game 151 models / 1 071 868 tris / 0 failed.

## Turn 977 — five more garments: hoodie, sweater, bomber, long coat, open overshirt

- **Date:** 2026-12-27
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `tools/models/pedpose.py`, `port/3D/models3d_draw.hpp`,
  `port/3D/models3d_draw.cpp`, `port/3D/ped_looks.hpp`, `assets/models/peds/ped_000.glb`,
  `assets/models/peds/ped_158.glb`, `assets/models/peds/ped_316.glb`, `docs-3d/REFERENCE-3D.md`,
  `docs-3d/STATUS-3D.md`
- **Verified:** ped GLB builds 0/1/2: **72 890 tris** (63 986), 123 materials (111), 47 joints; hidden game with the
  ped test stand (`REG2_3D_TESTMODEL=0 REG2_3D_TESTPEDMODEL=158`, env `REG2_3D_TESTPED` cycled 9/11/10/5/16/31..35):
  `[testped] remap 9 kristna: outfit 0x80020020` (coat | boots | authored), 11 loony `0x80004020` (hoodie),
  10 russian `0x80010020` (bomber), 5 redneck `0x80040020` (overshirt), 16 medic `0x8020` (sweater), 31..35
  `street hoodie/sweater/bomber/overshirt/coat` (`0x4000`, `0x8000`, `0x10020`, `0x40000`, `0x20020`); street log
  shows the 31..51 palettes taking the rotation; `154 models, 1408674 triangles, 0 failed`; previews: each garment
  rest/walk/run/punch, the coat across 5 walk/run phases (skirt follows the legs, no poke-through), hero and cop
  looks unchanged

**Problem.** The user: "wymodeluj mi więcej bluz i kurtek" — the body carried one outer garment, the leather jacket
(plus the tactical vest), and nearly every pedestrian wore it (the gang looks were all `kPedJacket` with different
palettes) while the plain street peds had a button shirt; the concept-art looks (the Loonies' hoodie, the Russian's
bomber, the Hare Krishnas' long coat, the Rednecks' open plaid shirt) had no garment of their own.

**Fix.** `tools/models/blender/build_ped.py`:
- Five new garment layers — `ped_hoodie` / `ped_sweater` / `ped_bomber` / `ped_coat` / `ped_overshirt` with their
  `ped_sleeve_*` and two trim materials (`ped_bomber_zip`, `ped_coat_trim`) — built from the generalised
  `garment_shell(rows, material, sides, neck_rows, bone)` (the leather jacket's `jacket_shell`; gap 0 = a closed
  loop), `garment_section`/`garment_front` (the shirt above its hem, the trousers' own outline below it),
  `loose_section`/`loose_front` (a drape from chest to hips for the loose garments: the shirt's narrow waist pinched
  the shell into a peplum and let the belt buckle through), `front_patch` / `back_patch` (raised panels — pockets,
  placket, lapels, the hood on the back), `garment_sleeve` (the deltoid cap + tube + cuff band in the garment's
  colour) and `coat_bone` (the coat skirt's weights: torso chain above the hips, then the thigh on each point's side,
  0.78 at the hem).
- Hoodie: hem over the hips (pelvis − 0.014) with a ribbed band, kangaroo pocket, hood lying down the back, two
  drawstrings, ribbed crew neck. Sweater: taller ribbed hem, thick crew neck, cable chest band. Bomber: hip-length,
  ribbed waistband and cuffs, zip closed to the chest and open in a V, ribbed stand collar, chest zip pocket and two
  slanted welts. Coat: closed torso shell from the hips up, skirt to knee + 0.012 (18 sides, A-line +8 mm at the hem,
  bevelled edge), belt + brass buckle, wide collar, lapel strips, button placket and three buttons, two welt pockets.
  Overshirt: front open all the way (gap 3.6 mm at the hem → 21 mm at the neck), pointed collar and points, two flap
  chest pockets, back yoke.
- `port/3D/models3d_draw.hpp`: bits `kPedHoodie` 1<<14, `kPedSweater` 1<<15, `kPedBomber` 1<<16, `kPedCoat` 1<<17,
  `kPedOvershirt` 1<<18. `models3d_draw.cpp`: `PedPartOf` — one rule per garment covering its sleeves and trim
  (substring match), the "top" set `tee` (`kPedShortSleeves | kPedBareArms | kPedJacket | the five`) hiding the
  shirt's collar/placket/buttons, showing the crew neck, and `ped_sleeve_long` hidden under any of them; `PedSlot` —
  the new garments are slot 6 (outerwear), `ped_bomber_zip` slot 7 (gear), `ped_coat_trim` −1 (the file's brass);
  the cloth outerwear takes the cloth detail tile instead of the leather grain. `ped_looks.hpp`: rednecks → overshirt,
  kristna → coat, russian → bomber, loony → hoodie, elvis → bomber, green shorts → overshirt, medic → sweater,
  mugger → hoodie, blue dummy → sweater, light blue dummy → hoodie | boots, and the street palettes 31..51 rotate the
  five garments in the sprite's own colours. `pedpose.py` mirrors the bits and the layer rules.

**Measured.** Ped GLB 63 986 → **72 890 tris**, 111 → 123 materials, 47 joints (all three builds); the new garments
add 8.9 k tris across the five layers (all carried in every file, one drawn per look). Look log: 31..51 take the
rotation, the named looks the new bits; in-game test stand renders all nine looks (saffron coat with collar, belt and
buttons, green hoodie, red bomber with zip and welts, green overshirt over the orange tee, teal sweater,
maroon/brown/olive/purple/magenta street garments); hidden game `0 failed`; the coat's skirt follows the thighs in
all five walk/run phases with no leg showing through; the hero (leather jacket) and cop looks are unchanged.

## Turn 978 — the vehicle-model creation system packed into 10 code files for Gemini

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md` (the pack itself is outside the repo: `/mnt/Storage/Games/GTA 2/tmp/reg2_cars3d_01..10_*.py`)
- **Verified:** 10 files, 18 663 lines, max 1995 lines/file; every packed segment rebuilt byte-identical to its source (11 files: build_car.py 12 861 + spritescan.py 2667 + carparts.py 1144 + cars.py 381 + vehicle_types.py 365 + spriteanalysis.py 649 + test_build_car.py 190 + build_models.py 168 + build_car_inscene.py 124 + atlas.py 59 + _toolpaths.py 19), no source line missing or duplicated

**Problem.** The user wanted the whole 3D vehicle-model creation system (sprite measurement → spec → Blender generator → build/entry scripts) gathered for a Gemini review in at most 10 files, code only and no README, under the per-file line limit.

**Fix.** Wrote the pack to `/mnt/Storage/Games/GTA 2/tmp/` as `reg2_cars3d_01..06_build_car.py` (`tools/models/blender/build_car.py` 1–11826 in six string-safe chunks), `reg2_cars3d_07_build_car_tail_entry_tools.py` (build_car tail 11827–12861 + `vehicle_types.py`, `build_car_inscene.py`, `test_build_car.py`, `atlas.py`), `reg2_cars3d_08_sprites_spec_carparts.py` (`spriteanalysis.py`, `carparts.py`, `build_models.py`), `reg2_cars3d_09_spec_dump_spritescan.py` (`_toolpaths.py`, `cars.py`, `spritescan.py` 1–1589) and `reg2_cars3d_10_spritescan.py` (`spritescan.py` 1590–2667). Each source segment carries one banner comment with its path and line range; cuts avoid multi-line strings.

**Measured.** 10 files, 18 663 lines (limit 2000 per file, largest 1995), 1.1 MB; coverage and content verified against the originals line by line.

## Turn 979 — running with a weapon, and the flamethrower's stream leaves the gun

- **Date:** 2026-12-27
- **Area:** renderer
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/models3d_draw.hpp`, `port/3D/frame3d.cpp`,
  `tools/models/pedpose.py`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** pose solver (`tools/models/pedpose.py`, 16 phases, build 158, hero look): carried pistol in a run —
  barrel pitch −66.8…−38.2° → **−56.5…−6.9°**, hand travel 0.037 → **0.067 m**; SMG −70.2…−56.3° → **−54.2…−22.6°**,
  hand 0.022 → **0.050 m**; flamethrower −68.3…−58.4° → **−50.5…−26.1°**; two-handed carry (pedestrian) muzzle travel
  0.032 → **0.044 m**; SMG aim in a run −2.5…1.2° → −3.7…2.4° (aim line kept); hidden game (flamethrower,
  `REG2_3D_FLAMEDBG=1`): `[flame] h 0.250 hh 0.155 lead along 0.100 side -0.034 muzzle 44.489 102.145 2.246 dir
  0.394 0.864 -0.313 -> 44.498 102.244 2.168` — 12/12 puffs laid on the muzzle (no `no muzzle` line), stream
  anchored at the gun in standing and walking fire screenshots; `154 models, 1408674 triangles, 0 failed`

**Problem.** The user: "poprawisz teraz animacje z bronią, żeby bieganie z nią było bardziej naturalne? jeszcze
animacje dla miotacza ognia poprawić, bo broń się nie zgrywa z wylatującym płomieniem." Two things: (1) the rest hold
of a carried gun (turn 790) pointed the weapon at the road by the thigh and cut its stride swing in half in a run
(`restStep` × (1 − 0.5·run)), so a running player held the gun aimed at his own feet with the gun arm frozen on the
chest (pistol hand moved 3.7 cm a stride against the free arm's 11.5 cm) and the two-handed pedestrian carry's gun
gave almost nothing with the steps; (2) the game launches the flamethrower's puffs (`EmitFlameStreamSegment`) 0.12
cells ahead of the shooter on the ground and lets them fly on 0.1 a tick — so the top-down sprite does not cover him
— while the 3D body holds the flamethrower in its hands: in 3D the jet was a wall of fire on the road in front of a
body whose gun pointed somewhere else.

**Fix.**
- `models3d_draw.cpp` `kWeaponMotion[11][4]` + `PrepareJointPose` / `JointPose`: new fourth column `runLift` (radians
  at a full run: 0.36 pistol/dual, 0.44 SMG and flamethrower, 0.42 shotgun/silenced SMG, 0.30 launcher/shocker, 0.22
  baton, 0.16 molotov/grenade) → `restLift = restHold · runLift · run`, added to the wrist on top of the elbow tuck;
  `restStep` factor (1 − 0.5·run) → (1 − 0.1·run); `restBob = restHold · 0.10 · amp · (1 + 0.5·run) ·
  max(0, sin(leg + π + 1.15))` added to the elbow and half of it taken back by the wrist; the two-handed carry's
  shoulder-assembly sway 0.03·amp → 0.03·amp + 0.055·run·amp (both shoulder joints turn together, so the two hands
  stay on the gun). `pedpose.py` mirrors all four columns and terms (`WEAPON_MOTION`, `rest_lift`, `rest_bob`).
- `models3d_draw.cpp` `PedMuzzleRecord` also stores the barrel's direction (the weapons' own `-Y` axis through the
  hand joint's matrix — every model's muzzle is its furthest vertex along `-Y`), exposed as `PedMuzzleRay(pSource,
  pos, dir)` (`models3d_draw.hpp`).
- `frame3d.cpp` flame branch: `FlameStreamShooter(p)` finds the shooter (`Particle_4C::mpSprite`), `PedMuzzleRay`
  gives muzzle + barrel; the puff's offset from the shooter is projected on his facing into `along` (less the game's
  0.12-cell lead) and `side`, then laid on the muzzle along the barrel, the card centred on the muzzle's height
  (`fz = max(muzzle z − height/2, ground + 0.02)`). A car's flamethrower or a body without a gun model keeps the
  game's own place. `REG2_3D_FLAMEDBG=1` logs the first puffs and the first misses.

**Measured.** Per the Verified line: the run hold raises the muzzle 12–30° (pistol −67…−38 → −56…−7), the weapon arm
travels 1.8–2.3× its stride swing, the aimed gun keeps its line (±2°); the flame puffs go from `(ped + 0.12 fwd,
ground)` to the muzzle (`0.14 fwd, 0.25 up`) and along the barrel direction. Hidden game 0 failed; pedpose strips
(pistol/SMG/flamethrower run and aim, walking fire) all clean.

## Turn 980 — wheels v2 fleet-wide: rounded tyres, a rim lip, dish, five spokes and a hub cap on all 83 cars (H83 G5)

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (82 of 83 rebuilt; `car_054.glb` Tank is byte-identical — it has track pods, no wheels), `docs-3d/models-kb/{03-car-builder,05-car-state-and-open-items,13-hero-car-pipeline}.md`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `carcheck.py --all` 83 cars / **0 flagged**, plan mean **0.9575** (0.9574 in t975), min 0.9048, max 0.9887; `audit_car_models.py`: overhangs 0/83, `--overlaps` **0**, `--doubles` **0**, `--intersect` **0** (83/83 cars 0 pairs), `--slivers` **21 321** (unchanged), `--insides` **129/165** doors ≥ 0.95 / 18 paint / 30 see-through (0.993 trim, unchanged), `--doors` clean; `test_build_car.py` 40 ok + the pre-existing `mesh: non-manifold edges 12` on 001; `check_wheels` passed in every build; fleet **596 814 → 674 294** tri (+77 480, **+933/car**; min +832 car_000/001, max +1 828 car_063/064)

**Problem.** After the hero/atelier reference review (t974, t978) the most visible gap between our cars and the references was the wheel: `wheel()` drew a 10-sided (12 heavy) three-ring tyre (`(hw, 0.88) -> (0, 1.0) -> (-hw, 0.88)`) with a flat rim fan at 0.50 r and, since t967, a whitewall ring and a chrome disc on the 18 pontoon bodies only. The Gemini hero models and the atelier's `wheels.py` revolve a rounded tyre (shoulder into the tread crown) and a rim with a lip, a dish, spokes and a hub cap; H83 G5 asks for "wheels v2" on the whole fleet (12–16 segments, cap, ~+0.4–0.9k tri per car).

**Fix.** `build_car.py`, `wheel()` and the side constants:
- `WHEEL_SIDES` 10 → **14**, `HEAVY_WHEEL_SIDES` 12 → **16**.
- Tyre profile: outer sidewall `(hw, 0.86)`, rounded shoulder `(0.92 hw, 0.95)`, `(0.66 hw, 0.99)`, tread crown `(0.30 hw, 1.0)`/`(0, 1.0)`; the inner side keeps the old slope `(-hw, 0.88)` (a full inner crown crossed the Schmidt's arch-clipped tub corner and its trim band, 2 pairs on 036).
- The outer sidewall is a `TYRE` annulus with a **hole** (`hole_r = 0.56 r`) — cut for every wheel, `hub=True` or not: the tractors' `hub=False` inner dual tyres sit 2 mm behind the outer wheel and their full fan ran through the outer wheel's rim dish (168 pairs each on 063/064).
- `hub=True` rim: lip ring (`0.52..0.58 r` at the outer plane), dished barrel (`0.52 r`, `0.22 r` deep), dark `car_trim` backing disc (marked `well_layer`, so `check_wheels` leaves it to the wheel), **five `car_rim` spokes** (`0.17..0.524 r`, half-width 0.085 → 0.065 r; the first take `0.12..0.15 r` overlapped at the hub, 3 320 `car_rim` coplanar pairs in the first build), `car_chrome` centre cap (disc + short barrel, `0.18 r`; pontoon/fastback/tapered keep the 0.30 r cap). The whitewall band moves to `0.62..0.82 r` to clear the new lip.
- All 83 models rebuilt with `blender -b --factory-startup --python-exit-code 1 --python build_car.py` (16 at once; `git status` shows exactly the 82 touched `.glb`s).

**Measured.** Fleet 596 814 → **674 294** triangles (avg 7 192 → 8 125; inside the H83 §5.2 budget), 82 models changed (054 Tank has no wheels), plan IoU 0.9574 → 0.9575, slivers 21 321 unchanged, `--overlaps` 0, `--doubles` 0, `--intersect` 0 across all 83, `--insides` unchanged (129/165 doors, 0.993 trim), `--doors` clean, carcheck 0 flagged. Rejected and reverted: TUB_ARC 4 → 8 / CABIN_ARC 6 → 12 fleet-wide (+67 048 tri, plan unchanged, but slivers 21 321 → 27 393 and see-through 30 → 42 — not a wheel turn). Sheet check (`modelsheet.py`): car_001 (whitewall + cap + 5 spokes), car_013 / car_068 (grey 5-spoke rim in a dished barrel); the spoke/rim/sidewall planes read clean in the side views.

## Turn 982 — Rumbler (071): the roof stripes are paint (no ribs), the door glass stands on the flank, a ducktail boot

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_071.glb`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `build_car.py` car 071: 5 586 faces / 7 644 triangles (was 7 806); `carcheck.py --all --only 71`: 0 flagged, plan 0.9653 (was 0.9624); `audit_car_models.py --only car_071`: overhangs 0, `--overlaps` 0, `--doubles` 0, `--intersect` 0, `--slivers` 153 (was 165); hidden test stand (`REG2_3D_TESTMODEL=1 REG2_3D_TESTCAR=71 REG2_3D_TESTSKIN=64`): the two white stripes run from the bonnet over the roof, no raised rib on the roof, no glass patch on the roof top

**Problem.** The user's list for the Rumbler: the roof carried two raised strips (the part map's two long roof ornaments) where the sprite paints white racing stripes; the roof should get the same stripe painting as the bonnet. The door glass showed on the roof's own top (the measured roof band sits on the 0.62 clamp floor, so the cabin wall leaned under the glass and the panes lay on the roof from above). The tail fell flat from the rear screen to the bumper and the user wanted the boot raised a little and a sportier tail.

**Fix.** `build_car.py`:
- `roof_stripe_livery()` — a `roof` ornament narrower than 8 % of the body's width and longer than 15 % of its length (the Rumbler's two stripes; the only other car matching is the taxi, whose roof already reads the plan) is paint on the roof skin: `add_measured_details` skips it (`decorated_roof`) and `bake_plan_uv` keeps the roof on the plan art (`flat_roof` off), exactly as the bonnet is mapped.
- `BODY_TWEAKS` / `body_tweak()` — per-car body numbers a top-down sprite cannot show: car 71 `roof_share` 0.62 → **0.68** (roof top faces |x| ≤ 0.153 → 0.172 m) so the door glass stands on the flank (|nx| 0.92 → 0.95, ny 0.35 → 0.28), and `ducktail` **0.030** — `deck_rise()` lifts the tub top behind the rear screen (z 0.4375..0.5) by 0.030·t², zero slope at the screen, so the boot lid kicks up to the tail edge (deck top at z 0.48: 0.178 → 0.201 m).
- The ducktail is applied in `tub_height()` only; `tub_top_for_stations()` stays on `tub_base_height()` so the loft's station list (and the interior shells that read its rings) are not re-cut (that re-cut was 5 car_paint/car_trim crossings at z 0.24..0.26).
- Rebuilt with `blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- assets/specs/cars/car_spec_071.json assets/models/cars/car_071.glb`.

**Measured.** Triangles 7 806 → 7 644; roof top y max 0.327 → 0.313 (the raised ribs are gone), roof top |x| ≤ 0.153 → 0.172; tail deck at z 0.48: 0.178 → 0.201 m; plan IoU 0.9624 → 0.9653; slivers 165 → 153; overhangs 0, `--overlaps` 0, `--doubles` 0, `--intersect` 0; test stand top view: stripes continue from bonnet over the roof and no dark glass patch on the roof.

## Turn 983 — the two Gemini audit documents: the measurement and builder rules that survived the gate (S3/S4/S5/S6/S7, glass bevels, the B-pillar margin, clipped-piece fans, the in-scene wrapper)

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/cars/cars.py`, `tools/cars/spritescan.py`, `tools/cars/sprite_study.py`, `tools/models/blender/build_car.py`, `tools/models/blender/build_car_inscene.py`, `assets/specs/cars/car_spec_*.json` (83), `assets/models/cars/car_*.glb` (83), `docs-3d/REFERENCE-3D.md`, `docs-3d/models-kb/{04-car-rules-and-pitfalls,05-car-state-and-open-items,11-external-reviews}.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `carcheck.py --all` 83 cars / **0 flagged**, plan mean **0.9575 → 0.9584** (min 0.904, max 0.989); `audit_car_models.py`: overhangs 0/83, `--doors` clean, `--insides` **131/165** doors ≥ 0.95 / 14 paint / 28 see-through (**0.994** trim; t980 129/165, 18, 30, 0.993), `--overlaps` **0**, `--doubles` **0**, `--intersect` **0** (83/83, 0 pairs), `--slivers` 21 321 → **20 745**; `test_build_car.py` 40 ok + the pre-existing `mesh: non-manifold edges 12`; fleet **674 294 → 678 915** triangles (+56/car); 83/83 models rebuilt, `check_wheels` clean in every build

**Problem.** The user pasted two Gemini audit documents (an architectural/geometric audit of `build_car.py`, `spritescan.py`, `carparts.py`, `cars.py`, `spriteanalysis.py` and `vehicle_types.py` with defects D1-1.1…6, and a second one with the ten systemic measurement rules S1–S10) and asked which parts of them can be implemented without conflicting with the standing rules in `models-kb` — the accepted ones, the ones a measurement rejects (with numbers) and the ones left open.

**Fix.** Measurement (`tools/cars`) and builder (`tools/models/blender/build_car.py`); every rule was built and gated one by one, the ones that broke the gate were reverted with the numbers recorded in the code and in `models-kb/04`:

- **S5 `row_half()`** (`cars.py`): the row half width takes the single adjacent pixel with a **shadow floor 0.25** (`edge_cov(a) = max(0, (a-0.25)/0.25)`) instead of summing three alpha columns per side. Fleet plan 0.9575 → 0.9584.
- **S3 anatomy** (`spritescan.py`, `sprite_study.py`): the canopy bands are disjoint (`ws_end = canopy[0] + 0.25·span`, `rw_start = canopy[1] − 0.25·span`, roof between them); `_reconcile_cabin` is kind-aware — train/trailer/tank measured only, van/bus/apc get no synthetic rear window, truck/tow/pickup clamp the cabin band at `max(door_rows) + 0.04·art_rows`, passenger `t0` goes through the new `_waist_cabin_start()`; `sections()` keeps `max(2, 0.02·length)` tail rows; `shared_cabin_bands()` no longer requires a rear window. The Fire Truck reads roof 43..219 → **34..68**, windscreen 31..42 → 31..33, rear window 220..231 → 69..72. `sprite_study.py` divides the anatomy fractions by `art_rows` (tail ends at 1.0).
- **S6 relief** (`spritescan.py` + `build_car.py`): `relief_rows` blurs the luminance through `spriteanalysis._masked_blur` over clean paint only (no glass/tyre/lamp contribution), the detail grid is zeroed outside clean paint and its `cols` come from the full mask; the builder caps the lid lift with `CABIN_LID_RELIEF = 0.0025` (`lid_relief_sampler(..., limit=)`) and the three-box greenhouse roof reads `cabin_relief_at()`.
- **S7 art box** (`cars.py`, `spritescan.py`): `art_rect` and `measure_door_detail` use the `ALPHA_SOLID` (128) threshold instead of any alpha > 0.
- **D1-2.1 roof livery** (`spritescan.py`, `cars.py`, `build_car.py`): `parts.roof_livery()` — a roof whose bright pixels (`chroma_dist > 0.10`) exceed 12 % (24 cars) is paint on the roof skin: new spec field `glass.roof_livery`, `bake_plan_uv` keeps those roofs (and 70/19) on the plan art instead of a flat roof colour. (The simpler "non-paint > 12 %" read gave 57/83 and was rejected.)
- **D1-3.2 glass bevels**: `add_glass_panel(..., bevel_cols=(True, True))`; `add_screen_glass_panel`'s split path passes `(False, True)` / `(True, False)` so the two panes do not round where they meet at the pillar.
- **D1-3.3 B-pillar**: `door_window_bounds` gap `max(length·0.004, 0.005)` with `pillar_before/pillar_after`, new `door_window_frame()` margin `max(0.006, length·0.006)` used by `side_panel`, `cabin_material` and `pane_stations`; `panel_window_ok(..., margin_rear=)`.
- **D1-4 clipped pieces**: `_clip_poly_to_arches` drops vertices closer than 0.8 mm and the clipped pieces triangulate through the new `_fan_triangles(pts)` (best fan for 3–5 corners, centroid fan from 6) in both `loft` and `loft_dome`. Slivers 21 321 → 20 745.
- **D1-5.2 in-scene wrapper**: `build_car_inscene.py` no longer patches `build_car.py`'s source text with `str.replace` — it execs the module with `REG2_IN_SCENE: True` in its globals and the builder skips `read_factory_settings`/export under that flag.
- **S4 arch split**: `front_arch`/`rear_arch` separate (`pontoon_body` from the front arch only; `_hood_narrow` from `hood_shape` + cowl) — 8 cars change shape (0, 2, 13, 32, 33, 40, 47, 48).
- **Fixes the rules forced**: the Fire Truck's trunk blobs are skipped as boot ornaments (its rear is the hose bed, `style == "fire"`); its chrome rear step is clamped under the measured tail lamp; the fire lockers' flank read gets 1.2 mm of stand-off (the cargo's first loft quad chords across the outline's one-row step, 8 `car_paint/car_trim` pairs); the t980 wheel backing disc goes back to `TYRE` and the hub cap is `RIM` on train/trailer only.

**Measured.** carcheck 83 / 0 flagged, plan mean 0.9575 → 0.9584; `--intersect` 0 (83/83), `--overlaps` 0, `--doubles` 0, overhangs 0/83, `--doors` clean, `--insides` 129/165 → **131/165** (18 → 14 paint, 30 → 28 see-through, 0.993 → 0.994 trim), `--slivers` 21 321 → 20 745, fleet triangles 674 294 → 678 915, `test_build_car.py` 40 ok + the known non-manifold 12. **Rejected and reverted** (each broke the gate, the numbers are in the source comments and `models-kb/04`): D1-5.1 `_measured_windows` taking the paint colour from the roof emblem (windscreens moved onto roof signs on the Taxis, the hot-dog dummies and Wreck 0 and the Jefferson screen was lost — 32 windscreens / 43 rear windows changed); S2 (the `find_lamps` centre-axis and rear-8 % rejection, the DETAIL corner exclusion in `carparts.py`, the `add_measured_details` twin-pick/grille/overlap/deck-half changes — `car_chrome/car_lamp` and chrome/paint crossings on 005/017/083 and overlaps on 000/001/018/040); S7 wheel pair consensus and the median wheel radius/tyre width (paint/trim crossings on 077); S8 the `windscreen_bow` rewrite (glass/paint crossings on 046). **Left open** (in `models-kb/05`): D1-1.1 (`rounded_section` `y_bottom` raise before the arch cut), D1-1.2–1.4 (DENSE_OUTLINE envelope, PCHIP profile, `fit` — R6/`fit` already rejected in t800), D1-2.2–2.5 (pontoon fenders/skirts, V-waterfall grille, bullet headlamps, fastback tail height), D1-3.1 (V windscreen), D1-3.4 (glass offset 2.2 mm + trim ring), the rest of D1-4 (welded grid for the faceted details, loft cap quad strips, hidden interiors, the 17 → 7 glass-share cosine — shares are a measured rule, WHEEL_SIDES already 14/16 from t980), S1 (livery multi-remap), S9 (`MAX_SCREEN_SLOPE`) and S10 (the Z-Type checks).

## Turn 984 — the whole car fleet re-dumped and rebuilt with the t983 rules, and models-kb brought in line

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `docs-3d/models-kb/{README,02-cars-pipeline-and-spec,03-car-builder,04-car-rules-and-pitfalls,05-car-state-and-open-items,12-glossary-and-history}.md`, `docs-3d/models-kb/ai-car-manual/{01-spec-and-profiles,02-builder-api-and-bodystate,03-geometry-invariants,04-build-audit-playbook}.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `cars.py --dump-spec` over all 83 specs → **0 files differ** from the committed ones (byte-identical); `build_car.py` over all 83 → **83/83 built in 6 s, 0 `.glb` changed** (byte-identical, `git status` clean); `carcheck.py --all` 83 cars / **0 flagged**, plan mean **0.9584** (min 0.9040 SWAT Van 052, max 0.9890 Eddy 014 / Maurice 040); `audit_car_models.py`: overhangs 0/83, `--doors` clean, `--insides` 131/165 (14 paint, 28 see-through, 0.994 trim), `--intersect` **0**, `--overlaps` **0**, `--doubles` **0**, `--slivers` **20 745**; fleet **678 915 triangles / 563 667 vertices**; `test_build_car.py` 40 ok + the pre-existing `mesh: non-manifold edges 12`

**Problem.** Turn 983 changed the two measurement scripts (`row_half` shadow floor, the disjoint/kind-aware cabin anatomy, the masked relief, `art_rect` at `ALPHA_SOLID`) and the builder, then re-dumped the specs and rebuilt the 83 models. The user asked for the whole fleet to be rebuilt again with those rules and for `models-kb` to be brought in line — the kb still described the pre-t983 semantics (`row_half` = three alpha columns, an unmasked relief, `add_glass_panel` without `bevel_cols`, no `glass.roof_livery` field) and quoted baselines from t884–t975.

**Fix.** Nothing in the code changed: the pipeline pass proved the fleet is exactly what the t983 rules produce. `spritescan.py`/`cars.py` re-dumped into a scratch folder gave the same 83 spec files byte for byte; rebuilding all 83 models (16 Blenders at once) left every `.glb` byte-identical, so no model is stale. Documentation only:
- `02-cars-pipeline-and-spec.md`: the S5 shadow floor (`edge_cov(a) = max(0, (a − 0.25)/0.25)`), `glass.roof_livery` and the 24-car read, the disjoint kind-aware anatomy (`_waist_cabin_start`, the kind rules, the 2 % tail floor), the masked `relief_rows`, `art_rect` at `ALPHA_SOLID`, the new key functions.
- `03-car-builder.md`: `add_glass_panel(..., bevel_cols=(True, True))`, the B-pillar gap / `door_window_frame`, `_fan_triangles` with the 0.8 mm micro filter, `CABIN_LID_RELIEF = 0.0025`, the `front_arch`/`rear_arch` split (`_hood_narrow`, 8 cars), `_IN_SCENE` / `REG2_IN_SCENE`.
- `04`: the sub-pixel rule now says the shadow floor; `WHEEL_SIDES = 14` / `HEAVY_WHEEL_SIDES = 16` (were quoted as 10 / 12).
- `05`, `12`, `ai-car-manual/03` and `/04`: the baseline refreshed to t983 (plan 0.9584, slivers 20 745, `--overlaps` 0, `--insides` 131/165 / 14 / 28 / 0.994, fleet 678 915 tri / 563 667 vert), the `wheel(... sides=14)` signature, the `glass.roof_livery` spec row and the `ALPHA_SOLID` note in `01`; `12` gained the t983 history row; the kb `README` now states turn 983 and lists the two pasted audits as documents 11–12 of `11-external-reviews.md`.

**Measured.** Re-dump 83/83 identical; rebuild 83/83 identical (fleet 678 915 tri, 563 667 vert, 503 530 mesh faces); plan mean 0.9584 (0.9575 at t980, 0.9574 at t909), `--intersect`/`--overlaps`/`--doubles` 0, overhangs 0/83, `--doors` clean, `--insides` 131/165, `--slivers` 20 745, `test_build_car.py` 40 ok + the known non-manifold 12. No model, spec or script changed; the turn is documentation (10 files in `docs-3d/models-kb/` + this entry).

## Turn 985 — the cargo pockets and the holster wrap the thigh, and the carried gun keeps its line through the step

- **Date:** 2026-12-27
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`, `assets/models/peds/ped_316.glb`, `port/3D/models3d_draw.cpp`, `tools/models/pedpose.py`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** GLB `72 890 → 72 926 tris`, 123 mats, 47 joints (3 builds, 39 500 faces each); hidden game `[models3d] 154 models, 1476504 triangles, 0 failed`, API state ok, screenshot of the hero walking; barrel pitch measured across a 24-phase cycle with the `pedpose.py` mirror (pistol walk 34.6 → **10.5°**, run 49.5 → **17.5°**; SMG walk 27.0 → **5.0°**, run 42.5 → **11.6°**; rocket walk 13.5 → **5.0°**, run 24.4 → **12.0°**)

**Problem.** Two model pieces were flat boxes standing on the thigh's widest point (`box(...)` placed on `trouser_half_width(y)`): the cargo pockets of the hero's cargo trousers and the drop-leg holster. A box on a leg this round only touches it along one line, so both stood 13 mm proud of the curve and hung clear of the leg at the edges — from behind (the view the player has all the time) each read as a slab floating beside the thigh with a gap under it, and the gap opened and closed as the leg swung. On the animation side the carried gun at rest (the `rest` hold of a lowered pistol/SMG) swung its whole arm with the step (`restStep`) and the shoulder bob, and nothing took that pitch back out of the barrel: the pistol's muzzle swept 35° in a walk and 50° in a run — waving at the road as the player walked.

**Fix.** `leg_panel(material, side, phi0, phi1, ya, yb, thick, cols, rows, taper0, taper1, edge)` in build_ped.py: one curved panel on the leg loft's own ellipse (`thigh_radius` in girth, 0.94 depth; φ 0 the front of the leg, π/2 its outer side), bowed `thick` out of the leg in the middle, its rim turned 2.5 mm into the trousers (so the boundary is buried in the leg) and weighted `leg_weights(side)(y)` like the leg loft. Cargo pocket = two panels per leg (pocket φ 0.44..1.62 / `knee + 0.028 .. hip − 0.022` / 5.2 mm; flap φ 0.36..1.70 / `hip − 0.032 .. hip − 0.012` / 7.2 mm, straight lower hem); holster = one panel over the outer-back quarter of the right thigh (φ 1.72..2.52 / `hip − 0.092 .. hip − 0.026` / 8.0 mm, arcs chosen so the pocket and the holster no longer cross on the right leg), its pistol grip re-seated at the leg surface + 5 mm and two strap lofts (`hip − 0.086`, `hip − 0.030`) on `thigh_radius·girth + TROUSER_MARGIN + 1.4 mm` replacing the single old strap. Animation: `restLine = restStep + restHold · 0.05·amp·sin(legPhase + π)` (models3d_draw.cpp `JointPose`, mirrored in pedpose.py) — the wrist takes it back on the one-handed gun (and the paired left), and `restStep` inside the two-handed rest hold's wrist. All three GLBs rebuilt.

**Measured.** Ped model 72 890 → 72 926 tris (3 builds, 123 materials, 47 joints); game loads 154 models / 1 476 504 triangles / 0 failed. Barrel pitch over the cycle at the rest hold: pistol walk −69.5…−34.8° → **−57.0…−46.5°** (range 34.6 → 10.5), pistol run −56.5…−6.9° → **−39.8…−22.3°** (49.5 → 17.5), SMG walk 27.0 → **5.0°**, SMG run 42.5 → **11.6°**, rocket walk 13.5 → **5.0°**, run 24.4 → **12.0°**; carry and aim unchanged (pistol aim 7.3°, SMG aim 6.5°).

## Turn 986 — the MOD MENU (a native port of gta2-seuko-mod) and the plugin loader (the ASI loader's job, on every platform)

- **Date:** 2026-12-27
- **Area:** frontend
- **Files:** `port/src/modmenu.cpp`, `port/src/modmenu.hpp`, `port/src/plugins.cpp`, `port/src/plugins.hpp`, `port/include/reg2_plugin.h`, `port/CMakeLists.txt`, `port/compat/src/main.cpp`, `port/src/frame_loop.cpp`, `port/src/game_effects.cpp`, `Source/Hud.cpp`, `Source/winmain.cpp`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `tools/build3d.sh` links; hidden run (test profile, `skip_frontend`, bil, 144 fps, 30 logic steps/s): a test plugin loaded from `REG2_3D_PLUGIN_DIR` and from `<game>/plugins/` (`plugin: loaded …/testplugin.so`, API logged `money 0 -> 123456, health 77, stars 3`, `spawn_car(54)=1 give_powerup(2)=1 give_weapon(0,5)=1`, `pos=1 44.50 102.00 2.00`), `REG2_3D_NO_PLUGINS=1` logged `plugin: off (REG2_3D_NO_PLUGINS)`; `GTA2_INPUT`-scripted menu: F11 opened the panel, PLAYER page money `$0 → $2000` (2× Right), wanted 0 → 1, armour ON, NATIVE CHEATS `99 LIVES` ON → HUD `x99`, the player's position stayed `44.50 102.00` while the menu was open (input masked), SPAWN VEHICLE put a STYPE on the road 1.5 blocks ahead, ENGINE OFF ON; screenshots `/tmp/reg2_menu_player.png`, `/tmp/reg2_menuB.png` (t986 run)

**Problem.** The user linked Ultimate ASI Loader (ThirteenAG) and gta2-seuko-mod (izawartka) — the Windows ASI proxy DLL and the GTA2 trainer built on it — and asked for them to be implemented in the game so it works on every system. Neither can be used as-is: the loader is a Windows PE proxy, and the trainer is an x86 DLL that patches the original `gta2.exe` (11.44) at hard-coded addresses and hooks DirectInput — reG2-3D is a recompiled, native binary built for Windows, Linux, macOS and Android (no PE addresses, no Windows API). The only way to have both on every platform is the same job done inside the game: a cross-platform plugin loader and the trainer's features as native code.

**Fix.** Two new modules in `port/src/` (listed in both `port/CMakeLists.txt` source lists; no 3D-layer file touched):
- **MOD MENU** (`modmenu.cpp/.hpp`): a panel drawn with the HUD (F11 opens/closes — the original's key; `[` `]` or the arrow keys move, `\` or Enter chooses, left/right change a value, Escape/Backspace goes back; the hint line uses words, the fonts have no brackets). While it is open the local player's input word is `0` (`PortModMenu::InputWord` in the two `Source/winmain.cpp` hooks, next to the WEAPON WHEEL and PUNCH), so the game neither moves nor reads Escape. Pages: PLAYER (money ±$1000 / +$10000, health, armour power-up, wanted level 0–6 and its freeze, invulnerability, invisibility, lives, multiplier, gang respect max/zero, power-up picker and give, teleport to the MAP waypoint), VEHICLES (model 0–86 with names, spawn remap, spawn 1.5 blocks ahead — on the player's own spot a tank crushes him — fix, explode, engine off, vehicle invulnerable, current vehicle remap), WEAPONS (weapon picker, give, give all, ammo clips, infinite ammo, instant reload), NATIVE CHEATS (25 of the game's own flags: the `gCheat*` set and `bDo_blood`, `bDo_free_shopping`, `bGet_all_weapons`, `bDo_invulnerable`, `bKeep_weapons_after_death`, `bExplodingScoresOff`; a toggle calls `Player::ApplyCheats()` so it takes effect now, not at the level start), MISC (quick save through SAVE ANYWHERE's slot and `PlyDat::UnlockAllStages`). Toggles that need upkeep (invulnerability, invisibility, frozen wanted level, infinite ammo, instant reload, vehicle invulnerable, engine off) are re-applied every logic step; `PortModMenu::Reset()` in `PortEffects::EndGame()` closes the menu and clears them with the level. Called from `PortFrameLoop::AfterStep()` (keys/upkeep) and `Hud::DrawGui` (draw), both hooked with the usual 1–2 line `reG2-3D` marker.
- **Plugin loader** (`plugins.cpp/.hpp`, public `reg2_plugin.h`): the ASI loader's job done by the game — at start-up (`port/compat/src/main.cpp` before `WinMain`; a first-step fallback for the DirectX build) it opens the `.asi`/`.dll` (Windows) or `.so`/`.dylib`/`.asi` (ELF/Mach-O) libraries in `plugins/` and `scripts/` next to the binary and in the game folder (`REG2_3D_PLUGIN_DIR` adds folders, `REG2_3D_NO_PLUGINS=1` turns it off), calling `reG2_PluginInit(const Reg2PluginApi*)` (the host API: player stats, give weapon/power-up, spawn/repair car, position/teleport, a `register_tick` per logic step, `log`) then `InitializeASI()` — the ASI entry — and `reG2_PluginShutdown()` at exit. Loaded with `SDL_LoadObject` on SDL builds (so Windows too: the compat layer redirects `LoadLibraryA`), `LoadLibraryA` in the DirectX build. The original trainer and other plugins built for `gta2.exe` still cannot run (they patch the original executable's addresses); this is the loader for plugins built against `reg2_plugin.h`.

**Measured.** Plugin: 2/2 folders found (`REG2_3D_PLUGIN_DIR`, `<game>/plugins/`), init + `InitializeASI` + `register_tick` called, all 6 API calls ok at step 30/45 (money 0 → 123456, health 77, wanted 3 stars, TANK spawned, health power-up, pistol 5 clips), `REG2_3D_NO_PLUGINS=1` off. Menu: 5 hidden runs driven by `GTA2_INPUT` — PLAYER money $0 → $2000, wanted 0 → 1, armour ON, `99 LIVES` ON → HUD `x99` kept after closing the menu; player position 44.50 102.00 unchanged while open (game input masked); SPAWN VEHICLE → STYPE visible 1.5 blocks ahead (the first version spawned on the player's spot: the tank killed him, HUD lives 99 → 38, fixed by the 1.5-block offset); ENGINE OFF ON; panel 320 × (20 + 28·rowH + 16) design units at 640×480 scale (cheats page 27 rows squeezed to 14.8), values on a fixed column at x 224 (the `GetMaxTextWidth` font width is a fixed 16 px per char for fonts ≥ 101 — an upper bound only; long labels shortened to fit).

## Turn 987 — MOD MENU layout from the real glyph widths, a CHEATS master switch, and the seuko-mod / ASI Loader credits

- **Date:** 2026-12-27
- **Area:** frontend
- **Files:** `port/src/modmenu.cpp`, `README.md`, `port/NOTICE`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `tools/build3d.sh` links; hidden run (test profile, `skip_frontend`, bil, 2560×1440, default HUD scale), five `GTA2_INPUT`-scripted screenshots of every page (main, player, vehicles, weapons, native cheats) — panel 40…1133 px wide on every page, header title, all rows, selection highlight and footer hint inside the panel; NATIVE CHEATS' 27 rows squeezed (row scale 0.72 × 0.8) and all inside the 1440 px frame; `CHEATS` OFF cleared `BLOOD (GOREFEST)` from ON to OFF, `99 LIVES` did not toggle (`OFF`), registry `port_modmenu_cheats = 0`; `CHEATS` ON again → `99 LIVES` ON, registry `1`

**Problem.** The menu panel was 320 design units wide with the values at a fixed x 224, but the HUD's style fonts are variable width and `Frontend::GetMaxTextWidth` returns a fixed 16 px per glyph for them (an upper bound only): the footer hint ("F11 CLOSE ARROWS MOVE AND CHANGE ENTER CHOOSE") ran past the panel's right edge, long cheat labels overlapped the value column, and the selected row's text could spill out of its highlight. The NATIVE CHEATS page squeezed only the row height on a tall list, so its text stuck out of the highlight vertically. The user also asked for a menu option to have the cheats on or off, and asked for the main README, licence note and credits to name the mod and loader repositories if they were used.

**Fix.** `modmenu.cpp`:
- **Real text measurement** (`GlyphSize`, `MeasureRaw`, `GlyphHeight`): the same sprite lookup `DrawString` uses (`GetSpriteIdxFromFont` → `GetSpriteTrueIndex` → `sprite_index::mWidth/mHeight`, `GetSpaceCharWidth`), so widths and heights are exact.
- **Layout from the measurement**: the panel width is computed from the widest label over every page plus a value column (at the unsqueezed 0.8 row scale, minimum 200 design units) and stays the same on every page; values are right-aligned in their column and shrink to the row if a long dynamic value (e.g. `NOT DURING A JOB OR FRENZY`) needs it; a page taller than the screen squeezes the row height and the text scale together (`rowScale = (rowH - 3) / glyphH`, min 0.4) so the 27-row cheats page fits; the title and footer shrink to the panel when needed and the footer is centred.
- **Look**: navy panel with a blue header and accent line, 1.5 px border, alternating row shade, selected row with a blue fill, gold left accent bar and outline; text vertically centred in its row.
- **CHEATS master switch**: the first row of NATIVE CHEATS (`CHEATS` ON/OFF). OFF clears every native cheat flag, keeps it clear each logic step and ignores the per-cheat toggles; ON lets them work again. The choice is stored in the registry (`Option\port_modmenu_cheats`, `gRegistry.Get_Option_Int` on first use, `RegSetValueExA` on change).
- **Credits**: the root `README.md` (Other repositories and credits + Credits) and `port/NOTICE` now name [izawartka/gta2-seuko-mod](https://github.com/izawartka/gta2-seuko-mod) (MOD MENU is a native re-implementation of its feature set and keys; no code from it is included, credited, as its licence asks) and [ThirteenAG/Ultimate-ASI-Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) (MIT; the plugin loader does its job natively; no code from it is included); `docs-3d/REFERENCE-3D.md` documents the switch, the registry key and the layout.

**Measured.** Five pages screenshotted at 2560×1440: panel x 40…1133 on the main/player/vehicles/cheats pages (same width), header/rows/selection/footer all inside the border; before: footer extended ~110 px past the 1109 px panel edge and the value column overlapped `BASIC WEAPONS MAX AMMO` etc. CHEATS OFF: `BLOOD (GOREFEST)` ON → OFF, `99 LIVES` press ignored (OFF), registry 0; CHEATS ON: `99 LIVES` ON (HUD lives counter rolls toward 99), registry 1.

## Turn 988 — the audit's D1-4 detail smoothing (welded flare, rocker, strip, drum) and the D1-3.1 V-wedge split screen; D1-1.1 built and reverted

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (56 rebuilt), `docs-3d/models-kb/{04-car-rules-and-pitfalls,05-car-state-and-open-items,12-glossary-and-history,README}.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `carcheck.py --all` 83 cars / **0 flagged**, plan mean **0.9584** (min 0.9040, max 0.9890); `audit_car_models.py`: overhangs 0/83, `--doors` clean, `--insides` **131/165** (14 paint, 28 see-through, 0.994 trim), `--intersect` **0**, `--overlaps` **0**, `--doubles` **0**, `--slivers` 20 745 → **20 736**; fleet **678 915** triangles (faces 503 530 unchanged) / **563 659** vertices (563 667 → 563 659, build-time 411 350 → 408 678); `test_build_car.py` 40 ok + the known `mesh: non-manifold edges 12`; 56 of 83 `.glb` changed (29 split-screen V + every car with an arch flare / strip / drum)

**Problem.** The last turns only took the audit rules that were measurement-side; the user wants the *models* to visibly change. D1-4 says the faceted details (fender flare, sill strip, spear, fuel tank) are loose `smooth=False` quads and read as a chain of flat tiles; D1-3.1 says the split windscreen of the 1940s cars is a V wedge, while the measured quartic bow (0.5⁴ = 6 % at half width) is flat over the middle 70 % and cars without a measured bow got no warp at all.

**Fix.** `build_car.py`:
- **D1-4 welded sheets**: `arch_lip_faces` builds the flare as one welded grid per side (`add_welded_grid(..., smooth=True, sharp_perimeter=True)`, two material bands TRIM/PAINT); `add_rocker_strip` and `flank_strip` share their vertices along the length (`V()` once per (z, y)); `add_flank_drum` goes through `add_welded_grid` with its own outward function. Faces and topology unchanged, the ribbons now shade as one surface.
- **D1-3.1 / S8 V wedge**: `screen_bow_warp` returns a wedge for every `glass.windscreen_split` car (29 models): `depth · (0.82u + 0.18u³) · (1 − t)`, `u = |x|/edge_x`, `depth = max(bow, 0.022·width)` capped at half the screen's z span. Measured: car_012 front edge z −0.1803 at the centre vs −0.1703 at |x| 0.09; car_023 −0.4485 vs −0.4417.

**Measured.** plan 0.9584 (unchanged), `--intersect`/`--overlaps`/`--doubles` 0, overhangs 0/83, `--doors` clean, `--insides` 131/165 / 14 / 28 / 0.994 (unchanged), `--slivers` 20 745 → 20 736, faces 503 530 (unchanged), exported vertices 563 667 → 563 659. **D1-1.1 (`y_cut` — the audit's biggest defect) was built and reverted**: with `rounded_section`'s nominal curve kept over the arches (and `loft`/`loft_dome` passing `y_cut`, `sections_out`/`sections_by_station` for the wall readers, `flank(...)` defaulting to `outer=True`, the tyre seat and the well drum reading the diagonal, and the tangent underside strip at the arch top dropped) the flank over each axle is the nominal curve instead of a 16 % pinch (car_005 x 0.197 → 0.2326 at y 0.10) and the fleet sat at plan 0.9582 / overlaps 0 / slivers 20 797 / `--insides` 135/165 (22 paint, 32 see-through, 0.992) — but 4 models kept crossings at the arch (011 mud-flap / interior wall 12, 037 side marker 4, 060 Train Cab side glass 50, 076 tyre 16 = 82 pairs), so the gate (`--intersect` 0) failed and the change was rolled back. Recorded in `models-kb/04` §14 with the numbers.

## Turn 989 — the audit's D1-1.1: the wheel arch cuts the floor, not the section (`y_cut`), with a per-model keep list

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (75 rebuilt), `docs-3d/models-kb/{04-car-rules-and-pitfalls,05-car-state-and-open-items,12-glossary-and-history,README}.md`, `docs-3d/models-kb/ai-car-manual/{03-geometry-invariants,04-build-audit-playbook}.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `carcheck.py --all` 83 cars / **0 flagged**, plan mean **0.9583** (min 0.9040, max 0.9890); `audit_car_models.py`: overhangs 0/83, `--doors` clean, `--insides` **149/165** doors ≥ 0.95 / **4 paint** / **16 see-through** (**0.997 trim**; t988 131/165, 14, 28, 0.994), `--intersect` **0**, `--overlaps` **0**, `--doubles` **0**, `--slivers` **20 699** (was 20 745); fleet **660 955 triangles / 545 367 vertices** (was 678 915 / 563 659); `test_build_car.py` 40 ok + the known `mesh: non-manifold edges 12`; `check_wheels` passed in all 83 builds

**Problem.** The audit's biggest defect (D1-1.1): a station inside a wheel arch had its `y_bottom` raised **before** `rounded_section`, so over every axle the section's height shrank 60–80 %, the shoulder slid up under the lid edge and the flank folded in to 84 % of its width — a dent in the side of the car above each wheel (the Beamer's flank at y 0.10 read x 0.197 where the nominal curve has 0.2326). Turn 988 built it and rolled it back: 4 models kept crossings (011, 037, 060, 076). The user: apply the rule per model — cars it does not fit keep the old section.

**Fix.** `build_car.py`:
- `rounded_section(..., y_cut=None)` keeps the nominal `y_bottom` for the flank curve, the shoulder and the crown, and starts the ring at `y_cut` at `flank_x(y_cut)` (the sample heights are the same share of the nominal curve, squeezed into what the arch left, so the rings still stitch).
- `loft` / `loft_dome` pass `y_nom` + `y_cut`, report the built sections through `sections_out`, and drop the tangent underside strip at an arch-lifted station; `sections_by_station(used, sections)` lets every `*_section_of(station)` (onebox, cabbox cab + cargo, tractor, tank) return the ring's own section instead of a squeezed rebuild.
- the builders' `flank(z, y, outer=None)` defaults to `_FLANK_OUTER` (True = the bilinear reading the paint beside an arch stands on); the tyre seat and the well drum read the diagonal (`_flank_at(..., False)`).
- **`ARCH_SECTION_PINCH = (12, 17, 23, 24, 25, 27, 36, 37, 41, 60, 71, 76)`** (12 cars, `_arch_pinch`): they keep the old squeezed section and the diagonal flank default. Each one was measured under the rule — 037 the side marker (`car_lamp/car_paint` 4), 060 the Train Cab side glass (`car_glass/car_paint` 50), 076 the Wreck 4's tyre (`car_paint/car_trim` 16), and 012/017/023/024/025/027/036/041/071 an `--insides` door cell.
- two fixes forced by the rule, kept for the whole fleet: `_lip_x` / `_lip_wall` (the fender lip's point rule — a 6 mm wall stencil, the plan cap only where the wall is still inside it — shared by `arch_lip_faces` and `arch_lip_width`, so a detail under the lip follows the lip the mesh has; 011's tail crossing and 037's marker); and the one-box interior ceiling `cab_cap` = the first section row **above** `win_top` over the doorway span (the door faces are chosen by their mid height, so their top row runs on to the next section point — Hot Dog Dummy 4 085 went from 6 see-through cells to 0 of 44).

**Measured.** `--insides` 131/165 → **149/165** doors ≥ 0.95, body-paint cells 14 → **4**, see-through 28 → **16**, trim 0.994 → **0.997**; per car 21 changed, all of them improvements (001 6 none → 0, 016/067/068/086 2 paint → 0, 059/083/085 2 none → 0); `--slivers` 20 745 → 20 699; fleet 678 915 → **660 955** triangles (the tangent underside strip) / 563 659 → 545 367 vertices; plan 0.9583 (0.9584); `--intersect`/`--overlaps`/`--doubles` 0, overhangs 0/83, `--doors` clean, `check_wheels` passes, `test_build_car.py` 40 ok + the known non-manifold 12. The script change is in the repo (`build_car.py`), not in a session-only edit: the 12-car list lives at the top of the file next to `STATION_ONLY`.

## Turn 990 — the grey rectangle on the roof above the doors (the cabin skirt rule ate the roof)

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (39 rebuilt), `docs-3d/models-kb/{README,04-car-rules-and-pitfalls}.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `carcheck.py --all` 83 cars / **0 flagged**, plan mean **0.9583** (unchanged); `audit_car_models.py`: overhangs 0/83, `--doors` clean, `--insides` **149/165** / 4 paint / 16 see-through / 0.997 trim (unchanged), `--intersect` **0**, `--overlaps` **0**, `--doubles` **0**, `--slivers` **20 699** (unchanged); **1 570** triangle centroids differed between the HEAD build and the new build, every one `car_trim` → `car_paint`, in 39 models (000 124, 013 112, 040 100, 010 92, 001 84, 029 80, 028 76, 031 74 …); car_051's roof now returns `car_paint` over the doorway (`/tmp/stack.py 051 0.04 -0.10` top face) and `views_car_051.png` shows the grey rectangle gone (only the taxi sign left)
- **Problem.** The user: "usuń też te szare prostokąty z dachu nad drzwiami, niektóre samochody je mają." In `build_threebox`'s `cabin_material`, `glass_panels` branch, the cabin's **skirt** rule (turn 947 — the 1–2 cm the cabin loft runs down below the deck so the cabin does not float on the tub, trim over a doorway) tested `band < 0 and abs(n.x) > 0.2`. With `cabin_levels = (belt, roof_rail)` the levels only produce bands 0 (belt → roof rail) and −1, and −1 is **both** the skirt below the belt **and** the whole roof above the rail: the roof's shoulders and crown over every doorway fell into that rule and came out `car_trim`. Held against the interior shell's ceiling that is the grey rectangle seen from above on the crowned-cabin cars (Taxi Xpress 051, Z-Type 070, Wellard 001 …).
- **Fix.** The skirt branch is now `band < 0 and y <= belt + 1e-4 and abs(n.x) > 0.2` — a face above the belt stays paint (it is the roof, and the roof over a doorway is the door's upper frame band 0, already `DOOR_FIRST + index` when `abs(n.x) > 0.5`). Nothing else moved: the geometry, the triangulation and the vertex counts are the HEAD build's.
- **Measured.** Only materials changed: 1 570 triangles `car_trim` → `car_paint` over 39 models, 0 faces the other way; the gate is line-for-line the t989 baseline (83 / 0, plan 0.9583, `--insides` 149/165, 0.997 trim, `--slivers` 20 699, `--intersect` / `--overlaps` / `--doubles` 0, overhangs 0/83, `--doors` clean); 39 of 83 `.glb` files changed, the other 44 byte-identical.

## Turn 991 — the 1940s bonnet (maska) on the whole three-box fleet: a domed narrow bonnet between the fender crests

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (19 rebuilt), `docs-3d/models-kb/{README,04-car-rules-and-pitfalls,05-car-state-and-open-items}.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `carcheck.py --all` 83 cars / **0 flagged**, plan mean **0.9583** (unchanged); `audit_car_models.py`: overhangs 0/83, `--doors` clean, `--insides` **149/165** / 4 paint / 16 see-through / 0.997 trim (unchanged), `--intersect` **0**, `--overlaps` **0**, `--doubles` **0**, `--slivers` 20 699 → **20 613**; fleet 660 955 → **667 109** triangles / 545 367 → **552 470** vertices (+6 154 tri over 18 models: 062 +586, 044 +584, 057 +504, 082 +482 …); `test_build_car.py` 40 ok + the known `mesh: non-manifold edges 12`; the bonnet top of 082 at z −0.30 before 0.196 → 0.184 across 20 cm of half width, after 0.196 → 0.163 (the catwalk valley) → 0.172 (the fender crest) — a 3.3 cm valley; 037 the same 0.195 → 0.169 → 0.171; the pontoon family (070, 051) unchanged
- **Problem.** The user: "przerób wszystkie maski tak jak ma taxixpress i z-type ... wszystko na bazie spriteów, ale większość ma taką charakterystyczną maskę." The 1940s "maska" — a domed narrow bonnet between two fender crests with a catwalk valley either side — was built only where the shape table said `pontoon_40s`/`fastback` or `hood_shape` measured the groove (24 cars), plus the Cop Car's `wing_top_section` sculpt (t821) and the Wreck 9's bonnet core. The other three-box models (the coupes and saloons the sprites also draw with a lit centre strip and dark fender tops) had one flat crowned sheet across the whole front and read as a chopped block.
- **Fix.** `build_threebox`: the `wing_top_section` sculpt now goes on every three-box body that has a bonnet — `bonnet_wings = (not pontoon_body) and shape not in ("hypercar", "bubble") and car not in BONNET_WINGS_OFF`, `wings_on = police_wings or bonnet_wings`; `wing_k`'s guard, `wing_fade_rows` (the stations that carry the profile back into the cowl) and the `wing_crest` height follow `wings_on`. The crest is 26 mm on the police cruiser as before and `clamp((tub_h(z_front_wheel) − base)·0.16, 0.012, 0.028)` elsewhere, so a low coupe does not get the saloon's step. `wing_x_at`'s measured taper (0.40 of the half width at the nose → 0.60 at the cowl) is unchanged. **`BONNET_WINGS_OFF = (16, 45)`** — the Panto's and the Spritzer's sprite paints a chrome lip ornament running outboard across the fender ridge; laid flat on the lid's centre height the sculpted dome pierces it (`car_chrome/car_paint` 30 + 24 pairs), and resting it on `tub_mesh_lid_y` per corner (`BODY.deck_surface_x`) made it worse (34 + 60): the plate spans the valley.
- **Measured.** Gate line for line the t990 baseline except `--slivers` 20 699 → 20 613 and the tri count: plan 0.9583, `--insides` 149/165 (0.997 trim), `--intersect`/`--overlaps`/`--doubles` 0, overhangs 0/83, `--doors` clean; fleet **667 109 tri / 552 470 vert** (+6 154 tri, +7 103 vert; 18 models changed, +52 … +586 each); 19 of 83 `.glb` changed. The bonnet profile across the width (z −0.30) now dips 3.3 cm at the valley and rises 9 mm to the crest on 082 (037: 0.195 → 0.169 → 0.171), where HEAD fell smoothly 0.196 → 0.184; the pontoon cars are untouched.

## Turn 992 — negative result: a fleet-wide chord raise does not pass the gate (reverted)

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `docs-3d/models-kb/04-car-rules-and-pitfalls.md` (§14), `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `TUB_ARC` 4 → 8 + `CABIN_ARC` 6 → 12 on the non-pontoon bodies: fleet 727 271 tri, plan **0.9582**, `--insides` **145/165** (6 paint, 20 see-through, 0.996), `--slivers` **25 488**, `--intersect` **3 cars** (019 110, 082 46, 072 4 chrome/paint); `TUB_ARC` 6 + `CABIN_ARC` 8: 695 326 tri, `--insides` **137/165** (32 paint, 28 see-through, 0.991), chrome/paint 70; `TUB_ARC` 6 with `CABIN_ARC` 6: the same 137/165 → the tub's chord count moves the door-interior cells; after the revert the rebuild is byte-identical to t991 (fleet 667 109 tri, `git status` clean on the `.glb`s)
- **Problem.** The user: "Popraw bryłę wszystkich aut, ma być gładka i smukła, a nie ociosany kloc." The pontoon family runs 8 / 12 chords per half (t972) and reads rounder than the rest, which keep `TUB_ARC` 4 / `CABIN_ARC` 6 — so the obvious move is to give the whole fleet the pontoon's chord count.
- **Fix.** Nothing landed: both chord settings were built, gated and rolled back, and the numbers are recorded in `models-kb/04` §14 so the next attempt starts from them. The tub ring's point levels go through `safe_y`, so the finer ring moves the door faces' mid heights and the `--insides` grid, and the detail rings (chrome) no longer sit on the same levels (`--intersect`).
- **Measured.** Rejected: 8/12 — insides 149/165 → 145/165, slivers 20 613 → 25 488, intersect 0 → 3 cars, plan 0.9583 → 0.9582, +60 162 tri; 6/8 and 6/6 — insides 137/165, 70 chrome/paint pairs. What a smooth hull needs instead: a per-car chord list (like `ARCH_SECTION_PINCH`) measured car by car, or a curved cage that keeps the ring's `safe_y` levels where the details stand.

## Turn 993 — SEUKO MOD in the GAME options, and the options pages fit their card (AIMING and MINIMAP subpages)

- **Date:** 2026-12-27
- **Area:** frontend
- **Files:** `port/src/settings.hpp`, `port/src/settings.cpp`, `port/src/menu.cpp`, `port/src/modmenu.cpp`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `tools/build3d.sh` links; hidden run (test profile, `skip_frontend`) at 2560×1440 full screen and at 800×600 / 640×480 windowed — `GTA2_INPUT`-scripted screenshots of every options page: GAME (PLAYER, WORLD, gap, MODE…, SAVES, DIFFICULTY, SEUKO MOD: MOD MENU, CHEATS, gap, BACK), PLAYER, WORLD, GRAPHICS, CAMERA, DISPLAY (…, MINIMAP, BACK), MINIMAP, SOUND, CONTROLS (…, PAD, gap, AIMING, GAMEPAD LAYOUT, KEYBINDINGS, BACK), AIMING, GAMEPAD LAYOUT, KEYBINDINGS — rows, help text and the pause tab grid all inside the card at 640×480 (the layout is in 640×480 design units, scaled by `PortScreenUiScale`); `CHEATS` OFF wrote `port_seuko_cheats = 0`, `MOD MENU` OFF wrote `port_seuko_mod = 0`; layout simulation of `GetLayout`: CONTROLS 350 units at the 12 px minimum step (no fit, > 310) → 292 at 16 px, DISPLAY 302 at 12 px → 292 at 16 px, GAME 304 at 13 px, AIMING 200, MINIMAP 136 (all at 16 px)

**Problem.** Three asks from the user: (1) the cheats switch belongs in the game's own options, not in the cheat menu — "po co w samym menu cheatów dodawać opcje czy mają być włączone? zmień to a tę opcję z menu cheatów usuń"; (2) the GAME page's PLAYER and WORLD links read better at the top, with a gap before BACK so BACK does not belong to the SEUKO MOD group ("player i world przenieś na górę, a przed back daj odstęp"); (3) the options pages did not fit their card — "popraw i przebuduj menu opcji tak żeby wszystko zmieścić na jednej karcie, w niskich rozdzielczościach opcje najeżdżają na opis, przegrupuj wszystko i uporządkuj". The pause options strip is 310 design units (66…376); CONTROLS held 19 settings in three groups and needed 350 at the 12 px minimum step, so its last rows overlapped the help text and the tab grid on a small screen; DISPLAY (17 settings with the MINIMAP group) squeezed to 12 px as well.

**Fix.**
- **SEUKO MOD group in the GAME options** (`settings.hpp/.cpp`): new ids `kSeukoMod` and `kSeukoCheats` (names `MOD MENU`, `CHEATS`), group `kSeukoGroup` (`SEUKO MOD`) at the end of `kGameSettings`, registry keys `port_seuko_mod` / `port_seuko_cheats` (default 1), both toggles in `Change()` with their help texts, accessors `PortSettings::SeukoMod()` / `SeukoCheats()`. `modmenu.cpp` reads them instead of `Option\port_modmenu_cheats`: MOD MENU OFF closes the panel and reverts the toggles it keeps (invulnerable, invisible, frozen wanted level, infinite ammo, instant reload, vehicle invulnerable, engine off) and F11 does nothing; CHEATS OFF clears every cheat flag and keeps it clear each logic step. The `CHEATS` row is gone from NATIVE CHEATS.
- **Page layout** (`menu.cpp`): `SettingsPage(…, linksFirst)` puts the subpage rows at the top (GAME's PLAYER and WORLD) and sets the first setting after them apart; BACK gets a gap when the links are at the bottom (`linksFirst` true sets BACK apart too); a set-apart row on a pause options page adds `kGapStep - kLineStep` (8 units) in `GetLayout`, and the fit loop accepts a pause options page whose rows end inside the strip (`mBottom - mY[0] <= 310`).
- **Two new subpages so each page fits**: `kAimingPage` — the AIMING group (CROSSHAIR, RETICLE, AIM ASSIST, AIM ASSIST RANGE, AIM LEAD, BULLET MAGNET, AIM VIEW, 3D SHOTS, AIM CAMERA, `kAimingSettings`, SDL only) moved out of CONTROLS to an `AIMING` row between PAD and GAMEPAD LAYOUT; `kMinimapPage` — the MINIMAP group (MINIMAP, MINIMAP SIZE, MINIMAP ZOOM, MINIMAP STYLE, MINIMAP ONLY, `kMinimapSettings`, SDL only) moved out of DISPLAY (all three `kDisplaySettings` variants) to a `MINIMAP` row at the bottom of DISPLAY. Enum, `kTitles`, `ParentPage` and `Back()` take them into the pause options range (`sPage <= kMinimapPage`), so Escape from AIMING returns to CONTROLS and from MINIMAP to DISPLAY.

**Measured.** Layout (design units, pause strip 310): CONTROLS 19 settings → 350 at step 12 (no fit) → 10 settings + 3 links + BACK, 292 at step 16; DISPLAY 17 settings → 302 at step 12 → 12 settings + MINIMAP + BACK, 292 at step 16; GAME 2 links + 11 settings + BACK, 304 at step 13 (with CHECK FOR UPDATES); AIMING 200, MINIMAP 136, PLAYER 236, GRAPHICS 252, CAMERA 212, SOUND 214 at 16. Screenshots at 640×480: CONTROLS ends at BACK y 332, help 353…390, LOAD/BRIEF/MAP tabs at 407 — nothing overlaps; the SEUKO MOD group (MOD MENU, CHEATS) shows on GAME under DIFFICULTY with BACK set apart.

## Turn 994 — the 8-chord hull: a rounder body on 78 cars (`TUB_ARC = 8`, `TUB_ARC_KEEP = (19, 26, 72, 82, 85)`)

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (37 rebuilt), `docs-3d/models-kb/{README,04-car-rules-and-pitfalls,05-car-state-and-open-items}.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `carcheck.py --all` 83 cars / **0 flagged**, plan mean **0.9582** (t991 0.9583); `audit_car_models.py`: overhangs 0/83, `--doors` clean, `--insides` **149/165** / 4 paint / 16 see-through / **0.997** trim (unchanged), `--intersect` **0**, `--overlaps` **0**, `--doubles` **0**, `--slivers` 20 613 → **21 532**; fleet 667 109 → **710 301** triangles / 552 470 → **581 749** vertices (+43 192 tri over 37 models: 006 +2 452 max, mean +1 167); `test_build_car.py` 40 ok + the known `mesh: non-manifold edges 12`
- **Problem.** The user: "Popraw bryłę wszystkich aut, ma być gładka i smukła, a nie ociosany kloc." The 1940s pontoon family has run `rounded_section(arc=8)` since turn 970 and reads round next to the rest of the fleet, which keeps `TUB_ARC = 4` — on four chords a barrel's flank, its shoulder and its crown are one flat plate each, and the body reads as a folded box in a three-quarter view.
- **Fix.** Turn 992 tried the blanket raise (8/12 and 6/8/6/6) and rolled it back — it moved the door-interior grid and the chrome details on three models. Now the raise is per car: `TUB_ARC = 8`, `TUB_ARC_KEEP = (19, 26, 72, 82, 85)` and `tub_arc()` used by the loft's default section, `tub_section_of` (the three-box hull) and `onebox_section_of` (vans, buses, trains); the pontoon family's own `arc=8` and `CABIN_ARC = 6` are untouched. The five keep the old 4-chord ring: 019 (`car_chrome/car_paint` 110 pairs), 082 (46), 072 (4), and 026 / 085 (one see-through cell each behind the door) — measured on the 8-chord build, not guessed.
- **Measured.** Gate: plan 0.9583 → 0.9582, `--insides` unchanged at 149/165 (4 paint, 16 see-through, 0.997 trim), `--intersect` / `--overlaps` / `--doubles` 0, overhangs 0/83, `--doors` clean, slivers 20 613 → 21 532 (+919, the finer ring's sliver share); +43 192 triangles / +29 279 vertices over 37 models (the 24 pontoon cars byte-identical). Before the keep list the same rule read 145/165 insides / 25 488 slivers / 3 cars in `--intersect` (turn 992's numbers).

## Turn 995 — the holes in the flat roofs: the arch clip dropped every horizontal lid band outboard of 0.55 of the half width

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (75 rebuilt), `docs-3d/models-kb/{README,04-car-rules-and-pitfalls,05-car-state-and-open-items}.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `carcheck.py --all` 83 cars / **0 flagged**, plan mean **0.9582** (unchanged); `audit_car_models.py`: overhangs 0/83, `--doors` clean, `--insides` **149/165** / 4 paint / 16 see-through / 0.997 trim (unchanged), `--intersect` **0**, `--overlaps` **0**, `--doubles` **0**, `--slivers` 21 532 → **22 664**; fleet 710 301 → **721 175** triangles / 581 749 → **588 678** vertices (+10 874 tri); up-facing `car_paint` faces **+3 730** over 24 bodies (076 +760, 079 +716, 017 +492, 007 +356, 021 +322, 065 +256, 058 +252, 041 +178, 069 +148); car_007's cargo roof up-faces now reach |x| 0.233 of a 0.26 half width (was 0.156), 344 against 174 faces, and `views_car_007.png` shows a closed box
- **Problem.** The user: "dlaczego box truck ma dziury po bokach od góry?" The Box Truck's cargo box and cab roof were open either side of the centre — from above you looked into the body beside the lid's middle third (up-facing faces only to |x| 0.156 of the 0.26 half width).
- **Fix.** `loft()`: a face was sent into the wheel-arch clip whenever `abs(n_mid.x) > 0.42 or outboard` (`outboard` = `abs(x_mid) > hw_mid * 0.55`). For a **flat** lid (`crown = 0`, no `lid_relief`: the boxy bodies — trucks, vans, buses, trains) the lid points all sit at `y_top`, so the quad's (z, y) polygon is a zero-area line and `_clip_poly_to_arches`'s cleanup (which keeps pieces with `_poly_area > 1e-12`) threw it away with `removed = False`: every lid band outboard of 0.55 of the half width vanished. Now the clip only runs when the face's (z, y) rectangle comes within an arch radius of an axle (`_near_arch`, squared distance test): a roof at y 0.52 is 0.4 m above the axle and is emitted as the plain `loft_quad`. 24 bodies got roof faces back.
- **Measured.** Gate unchanged except slivers 21 532 → 22 664 and the tri count: plan 0.9582, `--insides` 149/165, `--intersect` / `--overlaps` / `--doubles` 0, overhangs 0/83, `--doors` clean; fleet **721 175 tri / 588 678 vert** (+10 874 / +6 929 over 75 models, +3 730 up paint faces over 24: 076 +760, 079 +716, 017 +492, 007 +356, 021 +322, 065 +256, 058 +252); car_007 cargo roof 174 → 344 up faces, |x| 0.156 → 0.233.

## Turn 996 — the per-model keep lists move into the spec JSON (`build: {tub_arc, bonnet_wings, arch_pinch}`)

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/cars/vehicle_types.py`, `tools/cars/cars.py`, `tools/models/blender/build_car.py`, `assets/specs/cars/car_spec_*.json` (83 re-dumped, +5 lines each), `docs-3d/models-kb/{README,02-cars-pipeline-and-spec,04-car-rules-and-pitfalls,05-car-state-and-open-items,12-glossary-and-history,ai-car-manual/03-geometry-invariants}.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `carcheck.py --all` 83 cars / **0 flagged**, `--insides` **149/165** (4 paint, 16 see-through, 0.997 trim) — the same numbers as t995; **all 83 `.glb` byte-identical** after the 83 specs were re-dumped and the whole fleet rebuilt (`git status` clean on `assets/models/cars`); the spec diff is only the five new lines (`"build": {tub_arc, bonnet_wings, arch_pinch}`) in each of the 83 JSONs; the builder honours it — car 019's `tub_arc` flipped 4 → 8 in its JSON alone takes it 5 865 → 6 885 faces (the variant with the 110 chrome/paint crossings), and flipping it back restores the file
- **Problem.** The user: "skoro to pliki json odpowiadają za wygląd i model to ich też nie trzeba edytować?" The specs did not carry the per-model decisions: the three keep lists of turns 989/991/994 (`ARCH_SECTION_PINCH`, `BONNET_WINGS_OFF`, `TUB_ARC_KEEP`) sat as literals at the top of `build_car.py`, so a car's own configuration was split between its JSON (the measurements) and two lists inside the builder.
- **Fix.** `tools/cars/vehicle_types.py` gains `BUILD_DEFAULTS = {tub_arc: 8, bonnet_wings: True, arch_pinch: False}`, `BUILD_OVERRIDES` (19 models: `arch_pinch` on 12, 17, 23, 24, 25, 27, 36, 37, 41, 60, 71, 76; `bonnet_wings` false on 16, 45; `tub_arc` 4 on 19, 26, 72, 82, 85) and `build_overrides(model)`; `cars.py` writes the result as the spec's `build` block; `build_car.py` reads `_BUILD = spec.get("build") or {}` (`tub_arc()`, `_arch_pinch`, `bonnet_wings`) and the three lists are gone. The JSONs are still generated — `cars.py --dump-spec` is the only way they change — so a per-model exception is now edited in one declarative table, re-dumped and reviewed in the diff with the rest of the car's data.
- **Measured.** No geometry change: models byte-identical (fleet 721 175 tri / 588 678 vert, slivers 22 664, plan 0.9582 as at t995), `carcheck` 83 / 0, `--insides` 149/165; only the 83 spec files (+415 lines) and the three scripts changed.

## Turn 997 — LB is the weapon wheel (hold), and the CONTROLS options are a category list (GENERAL, PAD, AIMING, GAMEPAD LAYOUT, KEYBINDINGS)

- **Date:** 2026-12-27
- **Area:** input
- **Files:** `port/compat/src/pad.cpp`, `port/src/menu.cpp`, `port/src/settings.hpp`, `port/src/settings.cpp`, `port/src/pad_layout.hpp`, `port/resources/translations/*_ui.txt` (7 files), `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `tools/build3d.sh --target gta2` links; hidden `skip_frontend` run, `GTA2_INPUT` virtual pad (`REG2_3D_WHEELDBG=1`): LB (`pad.leftshoulder`) opens the WEAPON WHEEL (`[wheel] open: driving 0, foot set 0, 1 pieces, sel 0`) and d-pad up does nothing; `GTA2_INPUT`-scripted screenshots of the pause options: CONTROLS hub (GENERAL, PAD, AIMING, GAMEPAD LAYOUT, KEYBINDINGS, gap, BACK), GENERAL (CONTROLS HYBRID, MOUSE AIM, STRAFE ANIMATION, PUNCH, BACK + help), PAD (VIBRATION, DUALSENSE, ANALOGUE FEEL, STEER DEAD ZONE 25 %, STEER CURVE 1.0, PEDAL CURVE 1.0, BACK + help); GAMEPAD LAYOUT ON FOOT and IN A CAR show WEAPON WHEEL pointing at LB, d-pad up unlabelled; `port/tools/ui_translations.py check` 0 problems
- **Problem.** The user: "zmodygikuj mi domyślne sterowanie na padzie na bardziej nowoczesne, może by koło wyboru broni przenieść na lewy bumper jest wolny? przy okazji zrób mi porządek w opcjach sterowania, tam jest za dużo opcji na raz na ekranie, chcę pochować to w kategorie". The d-pad up carried WEAPON WHEEL (since turn 911) with LB free, and the CONTROLS page listed 10 settings (CONTROLS, MOUSE AIM, STRAFE ANIMATION, PUNCH, VIBRATION, DUALSENSE, ANALOGUE FEEL, STEER DEAD ZONE, STEER CURVE, PEDAL CURVE) at once, next to AIMING, GAMEPAD LAYOUT and KEYBINDINGS.
- **Fix.**
  - **WEAPON WHEEL pad default → LB** (`compat/src/pad.cpp` `kDefaultPad[16]`: `kPadUp` → `4`); the d-pad up is free then. Bound to the PREVIOUS WEAPON button the hold/tap sharing (`WheelSharesPrev`) is unchanged.
  - **CONTROLS is the category list** (`src/menu.cpp`): new pages `kGeneralPage` and `kPadPage` between `kControlsPage` and the subpages (`kTitles` adds `GENERAL` = new `r2_583`, `PAD` uses `r2_552`); `ParentPage`/`Back()` return both to CONTROLS, `GoTo` sets the binding column for them. CONTROLS now holds `GENERAL`, `PAD`, `AIMING`, `GAMEPAD LAYOUT`, `KEYBINDINGS` and BACK set apart (SDL only; no GENERAL/PAD rows without SDL).
  - **Two new settings tables** (`src/settings.hpp/.cpp`, SDL only): `kGeneralSettings = {kControls, kMouseAim, kStrafeAnimation, kPunch}`, `kPadSettings = {kVibration, kDualSense, kAnalogFeel, kSteerDead, kSteerCurve, kPedalCurve}`. New translation `GENERAL` (`r2_583`) in the four base languages and the seven `_ui.txt` files.
- **Measured.** Default pad map (control 16 WEAPON WHEEL): d-pad up (226) → LB (4), LB was unbound, d-pad up now unbound. Options rows at the 16 px line step: CONTROLS hub 5 links + BACK set apart = 104 design units (was the 10-setting page, 292 units at turn 993), GENERAL 4 settings + BACK = 80, PAD 6 settings + BACK = 112 (pause strip 310); engine-built `reG23D` screenshots show every row and the help line inside the card. `ui_translations.py check`: 0 problems.


## Turn 998 — the chrome rim round every lamp lens (`lamp_bezel`, 74 cars)

- **Date:** 2026-12-27
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (74 rebuilt), `docs-3d/models-kb/{README,03-car-builder,04-car-rules-and-pitfalls,05-car-state-and-open-items,12-glossary-and-history}.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `carcheck.py --all` 83 cars / **0 flagged**, plan mean **0.9582** (unchanged); `audit_car_models.py`: overhangs 0/83, `--doors` clean, `--insides` **149/165** / 4 paint / 16 see-through / 0.997 trim (unchanged), `--intersect` **0**, `--overlaps` **0**, `--doubles` **0**, `--slivers` 22 664 → **22 700** (+36); fleet 721 175 → **752 815** triangles / 588 678 → **614 106** vertices (+31 640 / +25 428 over 74 models, +280 … +560 each); `test_build_car.py` 40 ok + the known `mesh: non-manifold edges 12`; the 9 cars with no room for a rim (004, 008, 034, 038, 052, 059, 061, 069, 078) are byte-identical to t996
- **Problem.** The reference cars the user gave (Z-Type, Taxi Xpress) put their headlamps in a bright chrome bezel; in the game models a lamp was a bare half-dome (`lamp_dome`, 8 sides) on the nose plane — at the game's scale a yellow blob pasted on the paint. That is the H83 plan's G6 (front-end vocabulary: lamp = bezel ring + lens dome).
- **Fix.** `lamp_bezel(centre, width, height, CHROME, face, sides, flare, rise)` builds the ring as a closed profile in the (radius, ahead) plane — foot on the lens's base circle on the face plane, a short wall up, an outward slope to `flare` × the radius, the crest at `rise`, then a drop back to the face plane — with the outward normal taken from each segment's tangent in that plane (no face lies in the face plane, so nothing is coplanar with the nose cap and the lens only narrows in front of its base, so the ring cannot cross it). `lamp_dome(..., bezel=)` draws it and **matches its side count to the lens's**; the fallback lenses go from 8 to 12 sides where the rim is on. `lamp_bezel_flare(w, room_in, room_out)` cuts the flare per lamp: inboard the grille slab (or the number plate), outboard the nose's edge — `< 1.10` means no rim (9 cars). Wired into the `add_lamps` front + rear fallback domes (both the `lamp_px` and the `lamp_front` branches, and the corner pair) and the pontoon body's fender-front lamps.
- **Measured.** First build crossed everywhere (`car_chrome/car_lamp` 40–112 pairs on ~70 cars): a 12-gon rim inside an 8-gon lens has its chords inside the lens's corners, and the lens's corners poked out through the rim. With the rim's `sides` = the lens's (and the lens 12 where the rim is on) the gate is clean: plan 0.9582, `--insides` 149/165, `--intersect` / `--overlaps` / `--doubles` 0, overhangs 0/83, `--doors` clean, slivers 22 664 → 22 700, fleet **752 815 tri / 614 106 vert** (+31 640 / +25 428; 74 cars, +280 … +560 each; 9 cars unchanged where the room is too tight).

## Turn 999 — the TPP shots meet the crosshair (aim point, heading, z on the line, tracer)

- **Date:** 2026-12-27
- **Area:** weapons
- **Files:** `port/3D/frame3d.cpp`, `port/3D/frame3d.hpp`, `port/src/shot3d.cpp`, `port/src/shot3d.hpp`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `tools/build3d.sh --target gta2` links; hidden `skip_frontend` run (`GTA2_DIR`, bil, 2560x1440, Vulkan, `REG2_3D_API=4601 REG2_3D_FORCEAIM=1 REG2_3D_NOAIMASSIST=1 REG2_3D_SHOTDBG=1 REG2_3D_TRACERDBG=1 REG2_3D_AIMDBG=1`, `pick 0.5 0.5` = the world point under the crosshair): at `tp 44.5 102` the on-foot camera's crosshair point is (44.37 110.02 3.02): before `aim` = yaw 0.000 and the shotdbg flight left at yaw 0.000 from x 44.50 (0.13 cells beside the point), slope 0.127/cell with the card/tracer 0.30 above the line; after `aim` = yaw **-0.016** (= atan2(-0.13, 8.02)) and the aim point **44.370 109.999 3.021**, the slope **0.131/cell** (spawn 44.50 102.25 to that point) and the tracer on the flight line (lift 0). Against the reachable wall at yaw 3.14 / pitch -0.06: pick (44.63 100.00 2.34), aim point **44.633 100.000 2.340**, aim yaw **3.075**, shot slope **0.194/cell** from the spawn (44.52 101.75 2.00); the bullet's last logged frame (44.63 100.09 2.32) is on the line to that point (expected at y = 100.09: x 44.63, z 2.32) and the screenshot frames show the tracer steering into the reticle and onto its centre
- **Problem.** The user: "Popraw celownik, pozycję kamery, bo strzały nie lecą idealnie w celownik w trybie tpp". The aim camera rides kAimSide 0.13 cells over the right shoulder, but the free-aim heading was the camera's yaw (CameraYaw) — a line parallel to the crosshair ray, 0.13 cells beside the point under the crosshair — and the z climb was taken from the player's feet along the same yaw. The climb's ray was the 0.25-cell CameraBlocked march (up to a step off the visible surface, and its 0.03 probe radius held it 0.03 off it — 0.15 cells short on a sloping floor), a climb per step steepened as the game's friction slows the bullets (mSpeed + mFriction), and the card and tracer were drawn 0.30 above the flight line: at 8 cells the tracer sat about 20 px left and 46 px above the crosshair, and a wall 3 cells away was hit beside the crosshair point.
- **Fix.**
  - **`frame3d.cpp` ResolveAimedPed / `TppAimPoint` / `TppAimYaw`** — the camera ray's hit is now refined: bisection to the first probe contact, then a 2 mm probe in 2 mm steps (capped 0.20 cells) to the surface itself; the point is stored (`sAimPointX/Y/Z`, heading `sAimPointYaw`, valid only when more than 0.5 cells ahead of the shooter along the view so a hit on the eye/behind never turns the shot back). `TppAimYaw()` returns the locked body's direction, else the direction from the shooter's current position to that point, else `CameraYaw()`; `TppAimPoint` replaces `TppAimSlope`. `REG2_3D_AIMDBG=1` logs `[aimdbg] aim point x y z from px py yaw ...`.
  - **`shot3d.cpp` Register / AfterStep / Flight** — the free-aim slope is `(aimZ - z0) / reach` from the bullet's own spawn point (weapons start the bullet 0.25 cells ahead of the ped) to `TppAimPoint`; `Shot` carries the spawn x/y, z0, slope and a lift. The z each step is `z0 + slope * horizontal distance flown` (`ShotZ`), so the shot stays on the straight line to its aim point while the bullet slows (a climb per step steepened and overshot the line). `Flight` returns z, slope (climb per cell, as the tracer direction needs) and the lift (new optional out param).
  - **The visual lift** (`EmitTracer`, `HideSprite`): a 3D shot's card and tracer now use the shot's own lift — **0** on a free-aimed shot (they lie on the flight line to the crosshair), the locked body's **chest height** (`TppAimTarget` z - its feet z) on an aim-assist shot (the flight hits the feet slab while the reticle sits on the chest), and the old **0.30** gun height on flat shots (3D SHOTS off, enemies, flamethrower); the top-down views keep 0.06.
- **Measured.** tp 44.5 102, default on-foot camera (crosshair point 44.37 110.02 3.02): aim yaw 0.000 → **-0.016**, aim point (before: the 0.25-step ray would have given 44.37 110.02 3.02; the old slope came from the player and the camera's yaw) **44.370 109.999 3.021** vs pick 0.00-0.02 cells; the tracer/card lift 0.30 → **0**. Reachable wall (tp 44.5 102, camera yaw 3.14, pitch -0.06): pick 44.63 100.00 2.34 → aim point **44.633 100.000 2.340** (exact), aim yaw **3.0751** vs camera 3.14, shot slope **0.194/cell**, bullet's last frame (44.63 100.09 2.32) on the line to it (was 0.13 cells beside the point); a 0.35 rad look down at the street: the old 0.25-step/0.03 probe aim point was (44.37 103.41 1.95) → **44.370 103.257 1.999** = the pick (44.37 103.26 2.00). Screenshots during a shot show the tracer converging into the reticle and onto its centre.

## Turn 1000 — no holes under bridges (occluders), fewer GL draws, adaptive reach, and the 3D view's touch controls

- **Date:** 2026-12-27
- **Area:** render
- **Files:** `port/3D/world3d_bake.cpp`, `port/3D/world3d.cpp`, `port/3D/world3d.hpp`, `port/3D/adaptive3d.hpp` (new), `port/3D/pass3d.cpp`, `port/3D/pass3d.hpp`, `port/3D/models3d_draw.cpp`, `port/3D/frame3d.cpp`, `port/3D/frame3d.hpp`, `port/src/touch_controls.cpp`, `port/src/touch_controls.hpp`, `port/src/hud_sa.cpp`, `port/src/menu.cpp`, `port/src/minimap.cpp`, `port/src/pause_menu.cpp`, `port/compat/src/window.cpp`, `port/CMakeLists.txt`, `README.md`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `tools/build3d.sh --target gta2` and `tools/build-release.sh android` (debug and unsigned release APK) build; `cullaudit` on the final binary **0 losing views of 5 175** (half under decks, half open); merged against single draws on the same frames: 0-0.05 % of pixels, the noise of moving traffic; touch checked in a `REG2_TOUCH_DESKTOP` build through the API `touch` verb (look, ATTACK drag, AIM latch, walk / sprint, enter, gas, steer, handbrake, CAMERA, exit) with screenshots, and by script for overlaps at 5 screen sizes x 3 SIZE x 2 HUD SCALE. **Not verified:** on a phone (none attached); the user's own in-car view under the bridge was not reproduced as a picture, the evidence is the audit; the adaptive controller was only simulated
- **Problem.** The user: terrain missing while driving under a bridge ("culling jest zbyt agresywny"), optimise the 3D code and the Android version, improve the Android controls and their layout. (1) The occlusion grid's "mass" boxes counted cells one can stand in: a roofed cell was closed by its own lid alone, and see-through (`flat`) faces counted as opaque. (2) OpenGL drew every batch by itself. (3) The adaptive scale blurred the picture even where the processor was the limit. (4) In the 3D view the touch layout was TWIN STICK's: the right stick turned the camera and fired, in a car the camera could not be turned and there was no handbrake; EXIT lay 27 units under CAMERA on a phone-sized screen.
- **Fix.** (1) A flood to a fixed point: a cell with a side that has no opaque wall next to non-mass is open, and openness spreads through wall-less sides and upwards; cut-out faces are no walls. (2) `DrawRun` joins neighbouring ranges under one state in the colour and depth loops. (3) `AdaptiveQuality`: levers that did not help are given back, the draw reach is the second one. (4) `kFoot3D` and the look drag, HANDBRAKE, nearest-button taps, following stick, moved EXIT and NEXT, HUD texts clear of the buttons.
- **Measured.** Mass cells 6 203 → **422**, occluder boxes 1 086 → **180**; losing views 9 of 5 236 → **0 of 5 330**, worst before ~3 % of the frame at eye (126.879 174.501 2.732). The price: about 270-290 more batches drawn per view (~2 390 → ~2 680). GL draw calls with the Android profile 1446 → 813, 1734 → 750, 1609 → 766, 1068 → 672 (**-37..-57 %**). Look: 200 dp = 1.56 rad; walk 2.2, sprint 3.0 cells/s; with the handbrake 0.59 cells rolled in 0.6 s against 1.03.

## Turn 1001 — assets/ holds only what the game loads; the builders' inputs move beside the scripts

- **Date:** 2026-12-27
- **Area:** build
- **Files:** `port/stage_assets.cmake` (new), `port/cmake3d.cmake`, `port/android/app/build.gradle.kts`, `tools/specs/` (was `assets/specs/`), `tools/models/hero/glb/`, `tools/models/blender/src/`, `tools/atlas/{player-atlas,relief}/`, `tools/android/`, `tools/_toolpaths.py`, `tools/testmap/make_testmap.py`, `tools/README.md` and the path strings in `tools/`, `.gitignore`, `docs-3d/`
- **Verified:** `tools/build3d.sh` and Gradle's `writeModelIndex` in a clean worktree; the runtime `assets/` has 208 files; a hidden run loads 148 models with 0 failures and every sheet and font; `--help` of the 11 scripts whose paths changed, `make_testmap.py` writes its level
- **Problem.** The user: the asset folder of a build has too many files. Since turn 674 `reg2_assets` copied everything under `assets/` (specs, a 12 MB .blend, preview sheets) and never deleted anything, so files dropped long ago (`models/cars.glb`) stayed in the release. The five `models/hero/car_NNN_hero.glb` were also loaded by the game, as car 0: the number is read after the last `_`.
- **Fix.** `stage_assets.cmake` copies the files on a list of patterns and deletes the rest of `<runtime>/assets`; Gradle takes the same set. What only scripts read moved to `tools/`. Deleted: `cars/index.json` and `ped_index.json` (no reader), `car_livery_common.*` and `car_livery_specs.md` (outputs, no reader), the second `gmpfile.py`, two `.bak`.

## Turn 1002 — the Android build runs on the system's JDK

- **Date:** 2026-12-27
- **Area:** build
- **Files:** `tools/build-release.sh`, `tools/android/android-sign.sh`, `docs-3d/REFERENCE-3D.md`
- **Verified:** `tools/build-release.sh android` on the system's JDK 27 (debug and unsigned release APK) and `tools/build-release.sh windows` from Linux, both from an empty build tree
- **Problem.** The user uses the system's JDK, but the script always took `build/tools/jdk21`.
- **Fix.** `find_jdk`: `$JAVA_HOME`, then the system's `javac` 17 or newer, then `build/tools/jdk21`. `tools/android/android-sign.sh` picks its `keytool` the same way (checked with a throwaway key); the bundled JDK is deleted from this machine.

## Turn 1003 — VEHICLE HANDLING: a second, MODERN handling beside the original one, switched in the menu

- **Date:** 2026-12-27
- **Area:** input
- **Files:** `port/src/driving.cpp` (new), `port/src/driving.hpp` (new), `Source/CarPhysics.cpp`, `port/compat/src/pad.cpp`, `port/src/settings.cpp`, `port/src/settings.hpp`, `port/CMakeLists.txt`, `port/resources/translations/*_ui.txt` (7 files), `README.md`, `docs-3d/REFERENCE-3D.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** `tools/build3d.sh --target gta2` links; hidden runs on the test map with `REG2_3D_DRIVEDBG=1`, scripted manoeuvres in both handlings (models 0, 1, 11, 12, 17, 54; the lone cab 63 in MODERN only); a 28-input random drive in `bil` with walls and grass (606 steps in MODERN), then the switch to ORIGINAL in the pause menu and the same car driven on in ORIGINAL; virtual pad at 60 % trigger and 45 % stick in both; screenshots of the GENERAL page in both values; `ui_translations.py check` 0 problems. **Not verified:** by hand on a real pad or keyboard; a cab with its trailer hitched, oil, water and a network game (they take the original's path by the conditions in `Applies` / `Modern`, not run); Windows and Android builds
- **Problem.** The user: "Zaimplementuj nowy odzielny system i handling sterowania pojazdami, ale musi zostać też orygilany, ustaw tez przęłacznik w menu do zmiany".
- **Fix.** `PortDriving::Step` drives the player's car in place of the original's four calls when the option is MODERN; the original's code is the `else`, unedited. A two-axle model with a grip limit per axle, solved in turns (6 passes a step), from the car's own `nyc.gci` numbers. Three things the measurements changed: the first grip and engine numbers were too fast and too wide for the city; backwards the steered wheels trail and the car span round (the lock is held to 60 % of the grip there); the original's dead zone in `IntegrateAndClampVelocities` swallowed a tank's first step every time, so it never pulled away (MODERN integrates without it).
- **Measured.** Cells and 1/30 s steps, ORIGINAL → MODERN. Speed after 3 s of gas: Romero 0.142 → 0.189, Wellard 0.329 → 0.303, Cop Car 0.243 → 0.366, Bus 0.121 → 0.191, Fire Truck 0.170 → 0.209, Tank 0.100 → 0.100 (runs of 56-92 steps, so not the top speeds). Full lock under gas, radius: Romero 1.21 → 1.44 (its speed 0.078 → 0.175), Wellard 1.16 → 3.28 (0.119 → 0.298), Cop Car 1.08 → 5.28 (0.104 → 0.366): the original sheds the speed by itself, MODERN has to be braked for a corner. 0.7 s of handbrake and lock, then gas: Romero 35° → 105°, Wellard 49° → 127°, Cop Car 67° → 131°.

## Turn 1004 — one light gather for OpenGL and Vulkan, both views; puddles, cheaper fog, Vulkan ray queries

- **Area:** shaders, lighting, weather, Vulkan
- **Gather:** a half-size pass before the post pass, from one source in both renderers and both views: contact
  occlusion, bounced light, sun shafts through the shadow maps, the lamps' glow in haze and rain (a closed integral, no
  march), the street fog seen from above, bloom. A 4x4 depth-aware blur and a depth-aware upsample follow. The post pass
  now always runs from above too (edges, roll-off, gather), without depth of field, motion blur and radial rays.
- **Bounce:** it multiplies the surface (`post.frag.glsl`). Added on top, it washed the dark parts out of the textures
  and left a halo, as turn 682's bounce did.
- **Vulkan only:** compute with more samples, and hardware ray queries where the device has them (VULKAN-3D.md).
- **Wet streets:** pools with a shoreline out of two noise octaves instead of the sine pattern, the water's rain rings
  on them (`SceneRainRings`), visible from above. Vulkan reflects the same sky as OpenGL (`SceneEnv`).
- **Cheaper:** the fog's bank noise runs only when there is fog (it cost 64 hashes a pixel in clear weather), and the
  cloud shadow only where the sun still reaches.
- **Measured** (RX 9070 XT, 2560x1440, day, GPU time, the renderers' other work unchanged): the world pass about
  0.1-0.4 ms faster, the gather about 0.5 ms, the rays 0.2-0.35 ms more. The card changes clocks between runs, so
  compare inside one process (`env`), not across two.
- **Not checked:** Windows and Android builds, NVIDIA/Intel, the Vulkan validation layer (not installed here).

## Turn 1005 — the shader's own light: lamps with direction, HDR, lit windows, painted shading taken back, traced lamp shadows

- **Area:** shaders, lighting, Vulkan
- **MODERN lighting only.** Classic lighting takes none of it, and no game file is changed.
- **Lamps:** a surface takes a lamp's light by the way it faces it (`SceneLampFacing`, measured against flat street, so
  the ground keeps its level). The lights are summed in squares, which is near linear light: two lamps no longer add up
  to a flat patch, and coloured pools mix.
- **HDR:** the scene target is half-float (RGBA16F) with one film shoulder at the end of the post pass; the bloom takes
  what is really brighter than white. Off on Android, in the low profile, in classic lighting and without the post pass;
  `REG2_3D_HDR=0` switches it off.
- **Windows:** `tile_panes.hpp` finds the window panes in a wall tile's pixels when the map loads, the painted-lit ones
  and the dark ones; the mask is the alpha of the tile's specular map. At night about four in ten blocks of wall have
  theirs lit. It judges by shape and colour: some patches that are not windows (a pipe's stripe, a sill) light up too.
- **Painted shading:** where a tile's broad light is under the tile's mean, part of it (`REG2_UNPAINT` 0.35) is given
  back, since occlusion, relief and the sun shade the same places. Small detail stays. The change is slight.
- **Vulkan ray queries:** up to six rays a pixel for the lamps beyond the sixteen with a shadow map
  (`GatherLampShade`), so they no longer shine through a building.
- **Not done:** ray-traced reflections in puddles and car paint. Puddles keep the planar mirror and the sky; the cars'
  paint is being changed in other work.
- **Measured** (RX 9070 XT, 2560x1440, GPU time): the world pass and HDR within the noise, all rays together 0.2 ms.
- **Checked:** OpenGL and Vulkan by day, by night and in a storm, both views; `REG2_3D_HDR=0`; classic lighting
  against the old shaders. **Not checked:** Windows and Android builds, NVIDIA/Intel, the Vulkan validation layer.

## Turn 1006 — the tiles' relief: heights from structure, occlusion parallax, shadows in the relief, sharper close up

- **Area:** shaders, world, lighting
- **MODERN lighting only**, OpenGL and Vulkan from one source; no game file is changed. The low profile (Android) keeps
  no relief, as before.
- **Heights** (`tile_height.hpp`): the relief took a texel's luminance for its height, so stones were pillows and lit
  windows bulged. Now what is dark and thin (joints, frames, gaps) is cut into faces that stay flat, specks are left
  out, bright lines are paint, and the window panes (`tile_panes.hpp`) lie back in the wall. The seams between tiles are
  matched as before. `REG2_3D_BUMPSHAPE=0` takes the old heights.
- **Parallax:** the eye's ray walks through the relief (6 to 16 reads, by the angle) and stops where it meets it, so a
  stone hides the joint behind it. Only where a texel is about a pixel or more; pavements and roofs take 0.4 of the
  walls' depth. `REG2_3D_PARALLAX` is still the depth in texels (6; 0 switches it off).
- **Shadows in the relief:** the sun and the three first strong lamps on a pixel are walked to through the same heights
  (`SceneReliefShadow`, six reads).
- **Close up:** a Catmull-Rom filter and a fine grain in place of the blur of a 64-texel tile. Panes take no grain, and
  the square-texel filter option takes neither.
- **Measured** (RX 9070 XT, 2560x1440, Vulkan GPU time, the walk against `REG2_3D_PARALLAX=0` in one process): 0.05 to
  0.1 ms in the world pass. The filter and the grain are in both sides of that.
- **Checked:** both renderers by day and by night, a low sun, a storm, both views; classic lighting against turn 1005.
  **Not checked:** Windows and Android builds, NVIDIA/Intel, the Vulkan validation layer, shimmer in motion.

## Turn 1007 — steps built by the shader, relief on the ground, lamps inside houses no longer light the street

- **Area:** shaders, world, lighting
- **MODERN lighting only**, OpenGL and Vulkan from one source; no game file is changed. The low profile (Android) keeps
  neither relief nor steps.
- **Light through walls:** some of the map's lamps stand inside solid houses, and the original has no walls for its
  light. A lamp shut in on every side (`PortWorld3D::RoofOver`) goes dark if the roof is a block or more above it (264 of
  Downtown's 1982); one half a block under a terrace or a roof is that surface's own and is lifted out onto it. The
  shadow maps' bias and soft edge are now lengths along the light's ray, which left a lit strip at the foot of a wall,
  and the scattered fill in a lamp's shadow is 0.20 (0.30). `REG2_3D_LAMPINSIDE=1` leaves the lamps where the map has them.
- **Steps** (`tile_steps.hpp`): fourteen tiles, picked by eye from all that the three maps put on a slope and known by a
  hash of their pixels. On a slope the eye's ray is met by a tread or a riser under the plane of the nosings, with their
  own normals, shade in the corner and the next riser's shadow. Seven of the fourteen are cut-outs in the maps (open
  steel stairs) and stay pictures; so does every other tile, and every step tile on flat ground.
- **Ground:** the roads take relief too, with the paint taken down to the asphalt first, so markings stay flat; tiles
  without joints (grass, gravel, asphalt) are rough by their broad light and dark. Pavements and roofs take 0.52 of the
  walls' depth (0.40). Joints are darker, and close up the grain tilts the normal. `REG2_3D_BUMPROAD=0` lays the roads flat.
- **Not done:** the steps are drawn, not built: feet, the silhouette and the shadow maps still have the smooth slope.
- **Measured** (RX 9070 XT, 2560x1440, Vulkan GPU time, against turn 1006): 0.05 to 0.2 ms in the world pass, most with
  a flight of steps filling the picture.
- **Checked:** both renderers by day, by night and in rain, both views, steps on all three maps; classic lighting
  against turn 1006. **Not checked:** Windows and Android builds, NVIDIA/Intel, the Vulkan validation layer, shimmer in
  motion.

## Turn 1008 — the work of several sessions in one commit: carsmith, propsmith, action clips, plan for VR

- **Area:** models, tools, docs
- **Cars:** all bodies come from `tools/models/carsmith` (Python and numpy, no Blender); the Blender builder and the audits
  that belonged to it are gone. The game build rebuilds the cars when their sources change (`-DREG2_BUILD_CARS=OFF`
  leaves the folder alone). See `docs-3d/models-kb/14-carsmith.md`.
- **Objects, weapons, plants:** `tools/models/propsmith`, five objects are new. See `docs-3d/models-kb/15-propsmith.md`.
- **Characters:** the poses for doors, seats, jumps and blows are clips with keys (`port/3D/ped_clips.hpp`).
- **Plan only:** VR (`docs-3d/PLAN-VR.md`), no code yet.
- **Checked:** the commit builds; 153 models load without a failure; the game starts and draws in OpenGL and Vulkan, both
  views. The models and clips were not looked over one by one here, and some of that work is still going on.

## Turn 1009 — flat windows, finer joints, whole lit panes

- **Area:** shaders, world, lighting
- **MODERN lighting only**, OpenGL and Vulkan from one source; no game file is changed.
- **Windows and doors lie flat** in the plane of their wall. The relief had read curtains, bars and the soft shadows
  painted round every window as heights: wavy frames, swollen glass. `PortTileHeight::Masonry` now tells wall from window
  by the picture's broad tone and unrest and lets only the wall have relief; the share is in B of the tile's normal map
  (Z follows from X and Y). It works by tone, not by outline: a very dark ledge or a sign goes flat as well.
- **Joints** are lines of up to four texels (eight), about 1.6 texels deep at the default parallax; a wall's face is
  exactly in the wall's plane (it stood off it by the depth of the joints, which showed at every tile's edge at a slant).
- **Glass** has no grain and takes a little of the sky where it is seen aslant.
- **Lit panes at night** are whole upright rectangles, their bars left out, and only where the wall has a window: the
  ragged lower edges and the small lights between windows are gone.
- **Checked:** the same street-level pictures on all three maps before and after, both renderers, by day and by night,
  the view from above, classic lighting against turn 1006, GPU time against turn 1006 (at most 0.2 ms more, as after
  turn 1007). **Not checked:** Windows and Android builds, NVIDIA/Intel, shimmer in motion.

## Turn 1010 — water: a wind sea, light off it apart from light under it, foam at the quays

- **Date:** 2026-12-28
- **Area:** renderer
- **Files:** `port/3D/shader/core.glsl`, `port/3D/shader/world_frag_main.glsl`, `port/3D/scene_shader.cpp`
- **Verified:** three maps, day / low sun / night / rain, the real top-down view, OpenGL and Vulkan alike; the 2560x1440
  frame's sky+world stage -0.07 … +0.18 ms against turn 1009 (Vulkan)

**Problem.** The tile's drawing showed as a grid on open water. The reflection was handed to `Shade` with the surface's
colour and lit a second time, so it was dull by day and nearly gone at night, lamps on the quay included. The waves were
round noise without crests, and nothing marked where the water met a wall.
**Fix.**
- `WaterSpecularPixels`: the page is the sum of 90 waves in a fan round the wind, drawn together towards the crests. RG
  slope, B a lace of foam, A height. `SceneWaterSurface` counts on its RMS slope (0.30) and height (0.36).
- `SceneWaterSurface` (core.glsl): four layers of the page, each turned its own way. What the pixel's footprint blurs out
  of the slope goes into the roughness, which widens the glint, softens the mirror and lowers the Fresnel term far away.
  It returns the light from under the surface; `mirror` (sky and planar mirror) is added after `Shade` as it is.
  `SceneWater` keeps the old signature for the 2D renderer (`gl_renderer.cpp`).
- The sea keeps the tile's mean colour (its smallest mip); the drawing is a 40 % detail that fades with distance.
- `SceneWaterMirror`: seven reads along the screen's height, bent by the slope as the eye sees it (it was bent by the
  world's axes, whichever way the camera looked).
- Foam at quays: the AO side volume in the block over the water says how near a wall is. No new texture or binding.

**Measured.** main frame, sky+world ms, before -> after: low 1.78 -> 1.71, high 1.04 -> 1.13, straight down 0.98 -> 1.06,
night 1.43 -> 1.61. `REG2_3D_VKGPU` prints the small mirror pass as a frame of its own: keep the two apart when averaging.
Classic lighting does not run any of it; its pictures differ by no more than two runs of one binary (the animated tile).
Not checked: Windows and Android builds, NVIDIA/Intel.

## Turn 1011 — PATH TRACING, an option of the Vulkan renderer, off by default

- **Date:** 2026-12-28
- **Area:** renderer
- **Files:** `port/3D/vk3d_trace.inl`, `port/3D/vulkan3d/trace_*.glsl`, `port/3D/vk3d.cpp`, `port/3D/shader/lighting.glsl`,
  `port/3D/shader/world_frag_main.glsl`, `port/3D/shader/models*.frag.glsl`, `port/3D/options3d.cpp`, `port/src/settings.cpp`
- **Verified:** three maps, day / low sun / night / rain, behind-the-back and top-down; switched in the pause menu and at
  run time; off: the pictures differ from turn 1009's by no more than two runs of one binary, GPU time the same

**What it is.** GRAPHICS > LIGHTING > PATH TRACING. Off (the default) the frame is the raster one: none of the option's
images, pipelines or acceleration structures exist until it is first switched on. It is greyed out without VULKAN and
MODERN LIGHTING, says so when the card has no ray queries, and turns itself off for the run if something fails.
**How.**
- The raster pass still finds the surfaces. Its `_path` programs (the same sources with `REG2_PATH`) draw only what is
  not light on a surface, and leave the surface's colour, normal and mirror share in two more attachments.
- `trace_rt.comp`: a ray at the sun's disc, one at a lamp picked by its share of the light, a path of two bounces that
  asks for the sun and a lamp at every hit, and a mirror ray for glass, varnish and wet ground.
- `trace_blur.comp`: gathers over the frames (reprojected, bounded by what the neighbours see now), five smoothing steps,
  and the light laid on the picture. Sun and lamp shadows are smoothed apart from the bounced light and stay sharp.
- Cars and people are in the scene: rigid parts by their matrix, bent ones through `trace_skin.vert` every frame.
- Not traced: water, sky, and the top-down view's sprite cards, which keep their raster light.
- A corner gets back some of the depth the square root takes out of it, and an enclosed yard a floor of skylight:
  without it the start alley was too dark to play in.

**Measured.** 2560x1440, RX 9070 XT, whole frame: off 3.4-4.2 ms, on 8.7-12.8 ms.
**Not checked:** Windows and Android builds, NVIDIA/Intel, the Vulkan validation layer (not installed here).
## Turn 1011 — MENU STYLE: the main menu, the options and the pause menu rebuilt in one layout; the old menus kept as CLASSIC

- **Area:** menus (`port/src/menu_shell.cpp/.hpp`, `port/src/menu_modern.inl`, `menu.cpp`, `pause_menu.cpp`,
  `frontend_page.cpp`, `options_menu.cpp`, `settings.cpp`, `Source/Frontend.cpp`)
- **Setting:** OPTIONS > DISPLAY > MENU STYLE: NEW (the default) or CLASSIC (`port_menu_style`; `REG2_3D_MENUSTYLE=0/1`
  overrides it). CLASSIC runs the code of before this turn, untouched: every new path is behind `PortMenu::ModernStyle()`.
- **Shell** (`menu_shell`): one frame for every menu — the pause menu's backdrop, the title on the left and the small
  logo on the right over a red rule, translucent panels, the selected row on a bar with a red accent, the key hints
  under a rule at the foot.
- **Pause menu:** one row of tabs under the header (MAP, BRIEF, STATS, LOAD, OPTIONS, GAME) in place of the 3x2 grid
  at the foot; Page Up/Down, Q/E and LB/RB step through the tabs. The map fills the page under the tabs.
- **Options (main menu and pause):** the categories in a column on the left (GAME, PLAYER, WORLD, GRAPHICS, EFFECTS,
  CAMERA, DISPLAY, MINIMAP, SOUND, CONTROLS, AIMING, GAMEPAD, GAMEPAD LAYOUT, KEYBINDINGS), the category's settings
  in a panel beside it: the values in one column on every page, the help at the panel's foot, a scroll bar when the
  rows do not fit. No BACK rows and no rows that open a subpage: Escape, the right mouse button or B go back.
  KEYBINDINGS' four columns are fitted to the panel by text size.
- **Lists and questions** (GAME's actions, quit, delete, load warnings): a panel in the middle of the page. The saves
  have their cities as tabs in the panel's head.
- **Main menu's own pages** (start, PLAY, the score tables): the art in its own shape in the middle of a wide screen
  (no longer stretched), the shell's backdrop beside it, the selected option on the shell's bar. The full-page screens
  (credits, results, loading) are as before.
- **Rejected by the user (2026-12-28):** the main menu is not redesigned (only unstretched), the pause menu's
  backdrop does not belong in it, and the selection bars do not fit the text. Notes and what is left:
  `docs-3d/PLAN-MENU.md`.
- **Checked** (Linux, OpenGL ES window at 16:9, scripted input and screenshots): every pause tab; every options
  category in the pause menu and in the main menu; saving, the saves page and loading from the main menu; the quit
  question; keyboard, mouse (tabs, categories, a slider) and pad (shoulder buttons, d-pad, A); Spanish texts; CLASSIC
  against screenshots taken before the change (main menu, options, pause tabs).
- **Not checked:** touch, the network game's pause menu and lobby page, 4:3 and ultrawide, the web and non-SDL builds,
  Windows, key capture on KEYBINDINGS, the saves page inside the pause menu with more saves than fit.

## Turn 1012 — the main menu and the results page redesigned, widescreen menus without bars, the repository and the docs cleaned for release

- **Date:** 2026-12-28
- **Area:** frontend, docs
- **Files:** `port/src/menu_front.inl` (new), `port/src/menu.cpp`, `menu.hpp`, `menu_modern.inl`, `menu_shell.cpp`,
  `menu_shell.hpp`, `frontend_page.cpp`, `frontend_page.hpp`, `options_menu.cpp`, `options_menu.hpp`,
  `port/renderer/gbh_api.cpp`, `Source/Frontend.cpp`; `docs-3d/README-3D.md` (rewritten), `docs-3d/REFERENCE-3D.md`
  (the old README-3D), `docs-3d/PLAN-MENU.md`, `tools/models/vr/` (from `assets/vr/`), `tools/atlas/veg_atlas.py`
- **Verified:** Linux, OpenGL, headless gamescope with scripted keys and mouse, screenshots at 1280x720, 2560x1080 and
  1024x768: start page, PLAY, name entry, VIEW HIGH SCORES, the options, the "player quit" results page; mouse (hover,
  click, value arrows, right button back) on the wide layout; CLASSIC start page and PLAY unchanged;
  `upstream_report.py --check` passes; `assets/` holds 212 files, all of the shipped patterns.

**Problem.** The user rejected turn 1011's main menu (not redesigned, the pause backdrop in it, selection bars off
the text) and asked for: no black bars on a wide screen, the DMA and Rockstar logos kept, the results page after a
game in the new style, a clean `assets/`, and simpler documentation.

**Fix.**
- `menu_front.inl`: MENU STYLE NEW draws the start page, PLAY (with name entry), VIEW HIGH SCORES and the results
  (dead, quit, area complete, bonus stage) itself; `Frontend::DrawMenu` hands over through `PortFrontend::DrawPage`
  (turn 1011's `Highlight` hook is gone). The options, their state and input stay the frontend's; the mouse finds the
  rows drawn last (`PortMenu::FrontPageMouse`).
- `frontend_page.cpp` `ModernBackground`: the page is the whole frame (`PortMenuShell::SetFrame(..., wide)`,
  `pgbh_SetWindow` widened); black, the screen's photo in its own pixels at the left edge (DMA logo in it), the art's
  GTA2 logo pad, the Rockstar logo taken from `1.tga` small in the upper right corner (picture slot 17). The results
  pages have no photo: the art's badge (GTA2 or R.I.P.) heads the left column and the DMA logo from
  `LevelComplete.tga` stands in the footer (slot 18; `kNumPictures` 17 -> 19).
- One rule for the text in a bar (`kModernInk`), drawn triangles for the value arrows (`PortMenuShell::Arrow`),
  `PortMenuShell::Left()/Right()` give the options pages up to 880 units on a wide frame.
- PLAY keeps VIEW HIGH SCORES as a row; the room under the rows is free for a later CUSTOM LEVELS row.
- Clean-up: `assets/vr` (hand models no code loads) moved to `tools/models/vr`; `veg_atlas.py` writes its preview PNG
  only with `--preview`; stray files out of `assets/`.
- Docs: `README-3D.md` is a short way in; its 10 000 lines are `REFERENCE-3D.md` (references repointed in code and
  docs); dead paths of the removed Blender car builder fixed in the current knowledge-base files; `PLAN-MENU.md`
  rewritten.

**Measured.** `README-3D.md` 10 168 -> about 110 lines. Not checked: the results pages for dead / area complete /
bonus stage (same code, not reached in a test), the pause menu after the shared text-centring change beyond its GAME
tab, pad, touch, other languages, Vulkan, Windows, Android at run time.

## Turn 1013 — HUD STYLE: HYBRID, new defaults, Android: top-down through the 3D pipeline and a camera stick

- **Date:** 2026-12-28
- **Area:** frontend
- **Files:** `port/src/settings.cpp`, `port/src/settings.hpp`, `port/3D/options3d.cpp`, `docs-3d/REFERENCE-3D.md`; Android files below
- **Verified:** Linux, isolated game folder with `port_hud_style` 2: screenshots show the original HUD in the top-down
  view and the new HUD in the 3D view after `V`.

**Problem.** The user wants the original HUD in the top-down view and the new one in the 3D view, and other
defaults for a fresh setup.

**Fix.** HUD STYLE: CLASSIC / NEW / HYBRID (`HudStyle()`, `HudStyleNew()` asks `PortFrame3D::TppActive()` for
HYBRID). Defaults of a fresh setup: RENDERER VULKAN on a desktop (`PortOptions3D::DefaultRenderer`; a phone and the
web stay on OpenGL), BLOOM off (the MODE table's RE-G2 column), MOD MENU and CHEATS off (`ScreenDefault`). CONTROLS
HYBRID and MODERN LIGHTING on were the defaults already. PATH TRACING is not on `main` (it is on the branch `relief3`,
off by default there).

**Measured.** An existing setup keeps its stored values: only a key that is not in the registry yet reads the new
default. Not checked: a first start with an empty registry; Vulkan as the default on a machine without Vulkan (the
code falls back to OpenGL when `PortVk3D::Init` fails); Windows.

**Android (Mi 9 Lite on adb, Adreno 616, 2340x1080).** Files: `port/3D/frame3d.cpp`, `port/3D/pass3d.cpp`,
`port/3D/shader/post.frag.glsl`, `port/src/touch_controls.cpp`,
`port/android/app/src/main/java/org/reg2/GameActivity.java`.

- *Top-down view slow, and with other effects than the 3D view.* A phone drew the top-down view as the game's own 2D
  picture (turn 694), which with MODERN LIGHTING runs the full lighting core for every pixel of the native screen:
  148 ms a frame (16.7 ms with the lighting and the effects off). It is now the 3D pipeline's top-down frame, as on a
  desktop — the same low profile and render scale as the 3D view: 23 ms at scale 0.35, 33 ms at 0.5 on a quiet
  square, about 40 ms on a street full of cars. `REG2_3D_TD2D=1` still gives the classic 2D frame.
- *Render scale.* The adaptive scale now also runs in the top-down view, skips its first three windows after the
  view comes on (level start: shader compiles), and its floor is 0.25 instead of 0.2.
- *No camera stick.* The 3D view's touch layout has a right stick left of the buttons; it is the virtual pad's right
  stick, so the camera turns as with a real pad. A drag elsewhere on the right half still turns the camera.
- *Touch controls, second pass* (`port/src/touch_controls.cpp`, `port/src/twin_stick.cpp`,
  `port/compat/src/video_port.cpp`): with MENU STYLE NEW the menus show no d-pad and no OK (they covered the rows;
  rows, tabs and arrows are tapped), only BACK in the corner — a network game's results keep the pad's controls; a
  tap skips a movie (`port_MovieShowing`), since there is no OK to skip it with; a stick's knob is drawn in the middle
  when no finger holds it; on foot in the 3D view with the touch controls the reticle shows all the time and the
  aim assist needs no AIM. A first version of the menu change sent menu taps to the stick branch (no row could be
  tapped); fixed before the release build. The user ran this build on the phone and reported it OK at a first look.
- *Post shader.* `(void)uv;` does not compile in GLSL ES ("'void': cannot construct this type"); removed.
- *Test switch.* `env.txt` in `/sdcard/Android/data/<package>/files/` (NAME=VALUE lines) sets environment variables
  in any build, so the `REG2_3D_*` switches work on a phone.

Verified on the phone by screenshots and the `REG2_3D_PROF` lines: main menu, top-down view, 3D view, the camera
stick turning the view. Not checked: driving, a long session, other phones, whether the "glitches" the user first
saw are gone (none appeared in these runs). Open: the 3D view still runs at 40–60 ms on this phone (draw calls of
the car and prop models); the menu's touch d-pad covers the lowest menu row.


## Turn 1014 — MENU STYLE NEW on every frontend screen: loading, credits, game complete, the autosave question

- **Area:** frontend (`port/src/loading.cpp`, `frontend_page.cpp`, `menu_front.inl`, `menu.cpp`, `options_menu.cpp`,
  `Source/Frontend.cpp`)
- **Bug (Android): GET READY in place of the loading screen.** The loading picture was one of `Load00..03.tga`, the
  PlayStation pictures; they are not part of the PC game, so a phone's game folder has none and the original's page
  (the text GET READY over the menu's art) showed. With MENU STYLE NEW the loading page no longer needs them.
- **Loading page** (`PortLoading::ComposeModern`): black over the whole frame, a picture in its own shape at the left
  edge with its right edge faded, a thin red progress line at the foot. The picture is a `Load0x.tga` when there is
  one (whole, not stretched any more), else the photo of the area being loaded (its row's photo on PLAY: `2_Level1..3`,
  `2_Bonus1..3`) with the logo across its edge and the column's red rule. CLASSIC is unchanged (stretched picture, or
  the original page without the pictures).
- **Credits:** the art's two photos at the frame's edges, the logo in the middle, the text scrolling between them
  under a shade (`PortFrontend::CreditsOverlay` in place of the art's mask).
- **GAME COMPLETE / NICE TRY:** the art's band of photos with the logo across the top, the line in the title font,
  MAIN MENU on the shell's bar (`FrontEnd`).
- **The autosave question** (a new game that would replace the area's autosave): the shell's header, the question in
  a panel, CONTINUE / CANCEL as rows of the column; the mouse finds the rows (`DrawFrontDialog`, `FrontDialogRowAt`).
- **Test switch:** `REG2_3D_MENUPAGE=<n>` opens a frontend page from the start page (2 dead, 3 area complete,
  4 game complete, 6 bonus area, 9 credits, 10 nice try, 11 player quit).
- **Checked** (Linux, 16:9 window, screenshots of scripted runs): the loading page with the PlayStation pictures and
  in a game folder without them, credits, both end pages, the autosave question with the keyboard, the three results
  pages opened by the switch (they draw; their numbers are a leftover session's), CLASSIC's credits.
- **Not checked:** on a phone (the build is made, the page there was not looked at), 4:3 and 21:9, the question with
  the mouse, a start without the frontend (`skip_frontend`), Vulkan, Windows.
- **Left as they are:** the first start's CHOOSE YOUR STYLE page (its own wide layout), the multiplayer results and
  lobby (not reachable: the start page has no MULTIPLAYER), the parental-control password page.


## Turn 1015 — MODERN LIGHTING off is fully classic; cars lit by the street they stand in

- **Date:** 2026-12-28
- **Area:** cars, renderer
- **Files:** `port/3D/shader/models.frag.glsl`, `lighting.glsl`, `port/3D/vulkan3d/model_frame.glsl`, `port/3D/pass3d.cpp`,
  `frame3d.cpp`, `models3d_draw.cpp/.hpp`, `vk_models.hpp`

**Problem.** With MODERN LIGHTING off the lacquer, the chrome and the glass still mirrored the sky: only their sun glint
looked at `uModern`. The lamps' shadows and glints, god rays, depth of field, the Vulkan bounce light and the highlight
roll-off ran on as well. With it on, a car took the open sky's light everywhere: under a deck it glowed against the road.
**Fix.** Classic: all of the above off, no shadow passes, and a fixed shade by the way a face looks (top full, sides darker).
BLOOM, MOTION BLUR and ANTI-ALIASING keep their own options. Modern: the skyline in eight directions and the roof overhead
are read from the map for each car (again after 0.2 cell, eased), shape the reflection and set the sky's share of the light;
lamps mirror as glints in their own colour; the lit street fills the sides turned from a lamp; sills and wheels are darker.
The ModelFrame block has 19 rows (was 17). Low profile (Android): no reflections, but the sky share and the fixed shade.
**Checked** (screenshots, day and night, four places on bil): OpenGL and Vulkan, both modes, switching while the game runs
(a temporary switch, not the menu), the low profile on desktop. Frame rate, old against new, one at a time: OpenGL 144 and
144 (capped), Vulkan at night 156 and 165.
**Not checked:** on a phone, Windows.


## Turn 1016 — every car has an interior, and clear windows show it

- **Date:** 2026-12-28
- **Area:** cars, renderer, tools
- **Files:** `tools/models/carsmith/interior.py` (new), `car.py`, `parts.py`, `core.py`, `damage.py`, `assets/models/cars/*`,
  `port/3D/models3d_draw.cpp`, `port/3D/shader/models.frag.glsl`

**Done.** 65 vehicles are furnished: seats, dashboard, wheel, levers, pedals, lining, door panels, and what a police car, taxi,
limousine, ambulance, bus or troop carrier has of its own. Within 15 cells the windows are clear (panes drawn last, farthest
first); further off the old dark glass. Details: [14-carsmith.md](models-kb/14-carsmith.md), "Cabin and clear windows".
**Checked:** carcheck 0 flagged, no doubled faces, no new overhang; screenshots in OpenGL, Vulkan and with MODERN LIGHTING off,
day, night, doors open, cracked windscreen (forced by a temporary switch). Frame rate, clear glass on and off, busy street:
OpenGL 144 and 144 (capped); Vulkan 157, 157 and 146, 171, no loss outside the noise.
**Open:** nobody sits in the cars (done in turn 1018). Android keeps the dark glass (not tried on a phone).
**Not checked:** Windows, an integrated GPU, every car by eye in the game (about 15 were; all 65 in Blender).


## Turn 1017 — the camera behind a vehicle framed as in San Andreas

- **Date:** 2026-12-28
- **Area:** renderer
- **Files:** `port/3D/frame3d.cpp`

**Problem.** The boom was 1.63 cells for every vehicle: a car stood small in the street, a bus filled the picture.
**Fix.** The boom is `(length + kCarBoomGap 0.55 + tall) * kCarBoomLens 0.91` (`ModelLength`; `tall` = the roof over 0.40; a
trailer's length counts): 1.41 cells for a one-cell car. The view looks `kCarPitch` 0.10 further down and turns about a point
just over the roof (`kCarFocusOver`), not a walker's head. CAMERA DISTANCE, DISTANCE AT SPEED, LOOK AHEAD, the bonnet view
and the tank are as they were. The bonnet view's trigger is at most 85 % of the boom, so a short CAMERA DISTANCE does not set it off.
San Andreas' medium zoom and its 70 degree lens are from public sources; its base distance is a match by eye.
**Checked** (screenshots, parked and driving): cars 5 and 29, the bus, the ice cream van, the tank; OpenGL and Vulkan.
**Not checked:** a cab with its trailer, on a phone.

## Turn 1018 — people in the cars, and the steering wheel on the left

- **Date:** 2026-12-28
- **Area:** cars, peds, renderer, tools
- **Files:** `port/3D/frame3d.cpp`, `port/3D/models3d.*`, `port/3D/models3d_draw.*`, `tools/models/pedclips.py`,
  `port/3D/ped_clips.hpp`, `tools/models/carsmith/interior.py`, `assets/models/cars`
- **Verified:** carcheck 0 flagged, 0 doubled triangles, 65 cabins with the driver at +x; OpenGL 143.9 fps (capped), Vulkan 158.2

**Problem.** Clear windows showed cars that drove themselves. The driver's station was also on the wrong side: the level is
left-handed, so model -x is the car's right, while the game's driver gets in on the left (door 0).
**Fix.** `AddRiders` puts the game's driver and passengers on the seats of `extras.cockpit`; the game's state is only read. New
clips `DriveFar`, `DriveNear`, `Ride`. The driver's station is mirrored to +x. Seats of vans, trucks and buses rise to
the windows, a bus bench takes one person, and a rear seat without headroom gets nobody. Details: 14-carsmith.md.
**Checked in the game.** Test cars with full seats, traffic, a ramp, night, MODERN LIGHTING off, carjacking and driving off, on
OpenGL and Vulkan.
**Open:** the steering wheel does not turn. Android keeps the dark glass, so it shows nobody.

## Turn 1019 — a traffic driver looks the same at the wheel and thrown out

- **Date:** 2026-12-28
- **Area:** peds, cars, renderer
- **Files:** `port/src/traffic_driver.hpp` (new), `Source/char.cpp`, `Source/Ped.cpp`, `port/3D/frame3d.cpp`
- **Verified:** OpenGL and Vulkan, screenshots and the peds' palette numbers before and after a carjacking

**Problem.** The game makes a traffic driver's body only when the door opens, in one of four outfits at random
(`PedManager::SpawnRunAwayGuy`), so the driver seen in the car (turn 1018) changed clothes and head on the way out.
**Fix.** `PortTrafficDriver` picks one of the same four outfits (palettes 18-21) and the head by the car's number, for the body
at the wheel and the one in the street. `SpawnRunAwayGuy` is untouched and still draws its random number, so the game's random
stream is the original's; `Dress` runs after it, at both callers. `REG2_3D_DRIVERLOOK=0` gives the original's random outfit back.
In a network game the number is the server's.
**Checked in the game.** Four carjackings and two drivers scared out of their cars: the same palette and head number; with the
switch off, the random outfit.
**Not checked:** the soldiers of the APC, JEEP and TANK (their code is unchanged), a network game, a phone. A driver already
in the street when a game is loaded may get another head.

## Turn 1020 — the CHOOSE YOUR STYLE page off, wider rows in the pause menu's lists, the new pages checked at 4:3 and 21:9

- **Date:** 2026-12-28
- **Area:** frontend, menus
- **Files:** `port/src/welcome.cpp`, `port/src/welcome.hpp`, `port/src/menu_modern.inl`, `port/README.md`, `docs-3d/PLAN-MENU.md`
- **Verified:** OpenGL on Linux, screenshots from scripted runs

**CHOOSE YOUR STYLE (the user: switch the page off entirely).** `PortWelcome` no longer shows on the first start. The first
start writes RE-G2's settings (`PortSettings::ApplyStyle`, the page's first offer) and `port_style_chosen` without asking; MODE
in OPTIONS still changes it. The page's code is kept: `GTA2_WELCOME=1` shows it.
**The pause menu's lists.** GAME and the quit question stood at the options' 15 unit row step; a list's rows now start at 22
(`kModernListRow`) and still close up before the panel runs out of room.
**Checked in the game.** A start from a folder without a registry: the start menu at once, `port_style_chosen` and `gl_preset`
written. GAME and QUIT GAME in the pause menu. The start page, PLAY, the loading page, the credits, GAME COMPLETE and AREA
COMPLETE in a 4:3 (1280x960) and a 21:9 (2240x960) window. The autosave question with the mouse: the pointer marks a row, a
click on CONTINUE starts the game, on CANCEL goes back to PLAY.
**Not checked:** a phone, Vulkan, Windows, the page shown with `GTA2_WELCOME=1` after this change.


## Turn 1021 — explosions, fire, the flamethrower and water redrawn

- **Date:** 2026-12-28
- **Area:** effects, particles
- **Files:** `port/src/effect_looks.cpp`, `port/src/effect_looks.hpp`, `port/3D/effect_pixels.hpp`, `port/src/particles.cpp`, `port/src/particles.hpp`, `port/src/fire_smoke.cpp`, `port/src/blastextras.cpp`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.cpp`, `port/renderer/gbh_api.cpp`, `port/CMakeLists.txt`
- **Verified:** OpenGL and Vulkan on Linux, screenshots from scripted runs beside the build before

**What it was.** Every port effect was one soft round quad: a blast was a pile of smooth balls, a fire an orange haze, the
fire truck's jet a smooth blue band, the flamethrower stretched sprite cards.
**What it is.** Each moment of an effect is a few quads with procedural flipbook textures (`PortEffectLooks`, textures in
`effect_pixels.hpp`; REFERENCE-3D, the shared particle layer). Blast: ragged fireballs, a pressure ring, dust, spark streaks.
Fire: single tongues of flame that rise and die, dark smoke. Flamethrower: a stream that opens into rolling fire. Water: a jet
whole at the nozzle, then drops and spray, rings where it lands; a splash where it hits.
**Left alone.** The game's own sprites where the port draws none of its own; the flamethrower's sprites with FIRE EFFECTS off.
**Cost.** 1280x720, OpenGL, frame rate capped near 144: fire 142 to 149 fps, a series of blasts 134 to 143, against 144 to 147
and 134 to 140 before (two runs each). Android draws fewer quads and 64 px textures.
**Checked in the game.** Blast, fire, flamethrower and hose in the 3D view and from above, OpenGL and Vulkan; blast and fire at
night; a burning car (OpenGL); a car blown up, the hose and the flamethrower in the classic 2D frame (`REG2_3D_TD2D=1`).
**Not checked:** a phone, Windows, FIRE EFFECTS off, a body or a car falling into water.


## Turn 1022 — release v0.1.0: the fork's update link, the loading picture fills the frame, a shorter near fade

- **Date:** 2026-12-28
- **Area:** release, frontend, renderer
- **Files:** `port/src/options_menu.cpp`, `port/src/loading.cpp`, `port/3D/models3d_draw.cpp`, `port/3D/effect_pixels.hpp`
- **Verified:** Linux, Windows and Android release builds; the loading page in a 2560x1080 screenshot

**Update check.** The latest release is asked of `Kaczi249/reG2-3D` and the start page's notice opens that repository's
releases page (both were upstream reG2's). A release needs a tag `v<x.y.z>` above the game's version to be announced.
**Loading page (MENU STYLE NEW).** A loading picture (`Load00..03.tga`) is scaled in its own proportions until it covers
the frame: a wide screen cuts its foot off (the GTA2 logo is in its top), a tall one its sides. The area's photo, shown
when the game folder has no loading pictures, stays at the left edge.
**Near fade.** A character fades between 0.45 and 0.12 of a cell from the eye (0.86 and 0.22 before), a vehicle within
0.16 of its bodywork (0.35).
**Windows.** `effect_pixels.hpp` named a variable `far`, a macro of the Windows headers: renamed.
**Release.** v0.1.0 is built with `GTA2_VERSION=0.1.0` in the build trees' caches and `REG2_VERSION=0.1.0` for Gradle;
the commit also carries the other sessions' turns 1014 to 1021.
**Not checked:** the near fade in the game, the loading page at 16:9 and on a phone, the Windows build running.

## Turn 1023 — first-person view (V), cabin eye checked in every car, first-person hands

Not committed yet (waits for the user's go).

- **First-person view** (PLAN-VR stage 1): `V` cycles top-down → behind the back → first person (`port_view_fpp`,
  `REG2_3D_EYE`, API `view eye`). On foot the eye rides the head joint; in a car it sits at the cabin's `cockpit.eye`
  and the player's body is hidden. Near plane 0.015 (`Camera::mNear`).
- **First-person body** (`models3d_draw.cpp`): the colour passes draw a second pose with Head, Neck*, Chest and Spine3
  folded to one point 0.10 under the eye, so the arms, the weapon and the legs are seen and the collar is not; shadow
  and mirrors keep the whole body. The eye keeps 0.05 from walls (the boom's 0.18 pulled it behind the shoulders).
- **Hands**: the pistol aim's left arm re-set (`kPistolAim`) so the palm is under the right fist; with a long gun the
  body stands 0.025 lower and 0.02 left of the eye, the gun comes in from the lower right.
- **Cabin eye** (`tools/models/carsmith/cabincheck.py`, used by `build.py`): `settle_eye` moves each car's eye until
  the level line is 5° over the windscreen's foot and 9° under the visor/mirror at −10/0/+10° of heading (wipers
  ignored), 0.032 clear of solids, leaning up to 0.04 towards the glass where height alone fails (008, 026, 028, 029,
  031, 036, 038, 083). `cabincheck.py` reports 0 of 65 flagged.
- **Jefferson (031)**: the wheel sat in the door lining; `interior.py` now steps the column inwards until the rim
  clears lining and paint. The eye was 0.041 from the roof, cut open by the old 0.05 near plane.
- **Test mode**: `REG2_3D_TESTMODEL=0 REG2_3D_TESTCAR=<n> REG2_3D_TESTCABIN=1` puts the first-person camera in the
  test car's cabin; all 65 cabins were viewed this way (level and looking down).
- Glass seen from inside mirrors a tenth of what it does from outside (`models.frag.glsl`).
- **Larger windscreens** (`carsmith/styles.py`): the bands of body left under and over the pane are narrower in every
  family (BASE .05/.03 → .025/.015, bubble .17/.10 → .08/.05, van .24/.15 → .12/.07, pickup .20/.12 → .10/.06) and the
  margins a little smaller; the forties' cowl is .645 (was .665); new `ws_reach` moves the pane's foot towards the
  nose, 3 art rows on 008, 031, 036, 038, 039, 070, 071, 082, whose sprite leaves a short pane. Viewed from outside
  (twelve cars before/after) and from the cabin (sixteen cars); `cabincheck.py` still reports 0 flagged.

- **All cars reviewed**: the 83 models from the front quarter and the 65 cabins again after the windscreen change
  (screenshots through `REG2_3D_TESTCAR`); nothing broken found.
- **First person, no idle gestures**: the cigarette and idle poses are not played on the player's body in the eye
  view (the hand at the face filled the picture). No motion blur in the eye view (the cabin and the gun were smeared).
- **Stereo preview** (PLAN-VR stage 2, first step): `REG2_3D_STEREO=<metres between the eyes>` draws the eye view
  once per eye, side by side, from two parallel cameras (`PortPass3D::SetPresentRect`, the per-eye loop in
  `PresentTpp`); scene, shadows and cull are done once. OpenGL only; 77 fps against 144 mono in the test spot.
- `REG2_3D_ORBIT=<radians>` swings the third-person boom round the player for pose screenshots.
- **OpenXR session** (PLAN-VR stage 2): `port/vr/xr_session.cpp`, built into the Linux desktop binary when the
  OpenXR and EGL headers are found (`REG2_VR` in `port/cmake3d.cmake`), turned on with `REG2_VR=1`. The loader is
  opened at run time, so nothing is linked. The head pose goes on top of the game's eye and heading
  (`PortVR::HeadCamera`, before the cull), each eye is drawn in its half of the frame with a symmetric lens covering
  the headset's and copied to the headset's picture (`SubmitEye`: sRGB decode, turned bottom row first), frames
  without the eye view go to a flat screen 2 m ahead (`EndScene`, called from `DumpFullFrame`). VR forces OPENGL and
  starts in first person. With no runtime, no headset or no EGL context the game plays on the window.
  `REG2_VR_FAKE=<yaw,pitch,roll,x,y,z>` runs it with no runtime; `REG2_VR_DUMP=<prefix>` writes the eye pictures.
- **First person, the driver's body**: in a cabin the player's body is drawn without its head instead of being left
  out: the hands on the wheel (the drive clip), the knees under it. Looking down the eye leans 0.035 towards the
  wheel. `REG2_3D_FPNODRIVER` leaves the body out as before.
- **First person, the chest**: looking down past 40 degrees only the head and neck are folded away (to a point inside
  the collar) and the chest is drawn, so the shirt and the legs are seen instead of a ragged dark shape; looking
  ahead the chest is still folded (the eye stands in it). The body is raised into the picture only with a weapon in
  hand or the fists up. In a headset these go by the head's pitch (`EyePitch`). `REG2_3D_FPFOLDSET=2` is the old fold.
- **First person, arms and gun at a wall**: the body on foot is drawn into the nearest 3 % of the depth range
  (`SetDepthSliver`, `glDepthRangef`), so it stays in front of a wall the player stands against. OpenGL only;
  `REG2_3D_FPNOSQUASH` turns it off.
- **First person, no depth of field** (`PortPass3D::SetEyeFrame`).
- **Hand weapons are not green**: `tools/models/propsmith/weapons.py` gives the weapon in the hand gunmetal, bare
  steel, rubber, walnut, sand paint, amber glass and cast iron (the street pickups and the HUD icons keep their
  green). `tools/atlas/weapon_textures.py` paints its 13 material maps from the same colours and now also writes the
  game's tiles, `assets/atlases/wpn_<material>.rgba` (512 or 256 px). The renderer binds a weapon material's tile to
  unit 11 and the model shader lays it on the gun in model space at 13 cm (`uMatKind 6`, `uCloth 2`; the detail
  texel is read in colour now, the cars' and pedestrians' grey tiles are unchanged). `REG2_3D_NOWEAPONTEX` turns the
  tiles off. Normal and roughness maps are still not loaded.
- **First person, shots leave the barrel**: the player's own bullet card and tracer are drawn off the game's line
  towards the muzzle of the first-person body, fully at the muzzle and not at all six cells out (`FpShotOffset`).
  The game's bullet is not moved. `REG2_3D_TRACERDBG` logs it.
- **First person, lens**: 72 degrees top to bottom (104 across 16:9) instead of the boom's 60; `REG2_3D_FPFOV`.
- **First person, looking up**: the body leans back about its eyes with the look (colour passes only,
  `SetLastEyeTilt`), so the arms and the gun stay in the picture; the muzzle point leans with it. Not with a
  throwable. A long gun's body stands 0.05 further ahead and 0.045 lower (`REG2_3D_FPLONG`), so the gun is a smaller
  part of the picture.
- **Stereo, half-width target**: with two eyes the 3D target is half the frame's width (`SetStereoTarget`); each eye
  was drawn at the full frame's size and squeezed into its half. Fake headset run at the test spot, 2560x1440:
  76 fps before, 151 after (mono is held at 144 by the monitor). `REG2_3D_STEREOFULL` keeps the old size.

Checked: OpenGL, desktop, hidden runs in an isolated profile; the VR code in the fake run (seven head poses, both
eyes and the flat screen upright, colours equal to the window) and its fall back to the window with no runtime.
Not checked: **a real headset** (session, pictures in the headset, pace), Vulkan, Android, live mouse, the cabin
while driving after these changes. In VR the HUD and crosshair are not in the headset, aiming follows the body and
not the head, and an eye has the resolution of half the game window. Model sizes (triangles): cars 2.83 M in 83 files (mean 34 k, largest 77 k, already through `carsmith/slim.py`),
pedestrian rigs 277-284 k each, hand weapons 3.6-7.1 k each (a third of them under 3 mm2), objects 122 k in 51 files;
no degenerate or doubled triangles apart from 3 in the rigs (figures from before the pedestrian pass below).

- **First person, the hands that were missing** (`frame3d.cpp` body block, `models3d_draw.cpp` `FpTune`):
  - *Something to throw* is held up ahead of the right shoulder (upper arm 0.95 rad forward, elbow 1.45), so the
    bottle or the grenade is in the picture's lower right; the body stands 0.03 cells lower for it. Only the
    player's own body from its eyes takes this hold (`Instance::mFirstPerson`, `JointPoseValues::fp`).
  - *Fists*: the punch is the game's frames played as a clip (`PedClips::kPunch`), not the guard pose, so the old
    "raise the body with the guard" never ran. While the clip plays the body stands 0.03 back and 0.08 up, and the
    fists and forearms cross the picture. The clip keys no fingers: the hands are closed while it plays, for every
    body (they hung half open, in the third person as well).
  - *Looking down*: the body stands back from the eye (0.03 cells, 0.08 with a gun, whose aim leans the chest
    forward), eased in from 26 to 57 degrees down. Unarmed he sees his chest, belt, hands and shoes; with a gun the
    arm and the gun over the pavement, no longer the inside of his own collar.
  - The numbers are `REG2_3D_FPT=<v0,...>` (the table is at `FpTune`), re-read every frame under `REG2_3D_FPLIVE`,
    which is how they were set: the test API's `env` between screenshots of one run.
  Looked at (OpenGL, hidden, isolated profile): unarmed, pistol, shotgun, molotov, grenade — ahead, down, up,
  walking, the punch and the throw. Not looked at: the other guns after this change, the driver's seat, Vulkan, a
  headset. Known: the throw raises the hand into the middle of the picture for its length; between 30 and 55
  degrees down nothing of the body is in the picture yet.

- **Hand weapons, same drawings, cleaner parts** (`tools/models/propsmith/weapons.py`; the user: the guns must keep
  the style of the game's icons, so a first, more realistic redesign was thrown away). Kept from the icons: every
  silhouette, panel, rib and colour. Changed: turned parts have their full number of sides (the rear end was a
  12-gon seen from the first person, now 28), the grip's chequering lies in the cheek and ends inside it instead of
  standing out as rods, the rear sight is a notch from behind (the same block from the side), and the shotgun lost a
  plate that lay inside the rear's own body (a black patch). 3.8-8.0 k triangles a gun. The pickups (`obj_200..210`,
  `obj_218`) are built from the same drawings and were rebuilt. Looked at: Blender renders of the eight guns from
  three sides, and the pistol in the first person in the game. Not looked at in the game: the other guns, the
  pickups on the street.

- **Pedestrian models, two triangle lists** (`tools/models/pedslim.py --peds`, numpy, no Blender): a vertex is pulled
  onto a neighbour only when the surface stays within 0.5-1.3 mm, the shading within 5-12 degrees, and its uv, skin
  weights and baked shade are what its faces interpolated there anyway; borders and creases stay. The three rigs went
  277-284 k -> 241-248 k triangles (87 %): the garments are curved everywhere, there was little to take for free.
  Each piece also carries a coarse list over the SAME vertices (primitive `extras.far`, surface within 7 mm, 47 % of
  the original; hair and shoes have none). `PortModels3D::Mesh::mFarIdx` follows the fine list in the mesh's index
  buffer; a body farther than `REG2_3D_PEDLOD` cells (1.6 = 6.6 m, 0 = never) is drawn from it in the picture, the
  sun's map and the lamps' tiles, in OpenGL and Vulkan (`PortVkModels::Draw::mFirstIndex`). Files 11.3 -> 10.6 MB.
  `REG2_3D_STATS` now prints the model triangles of a frame: 7.5 M -> 5.0 M at the test spot (all passes, cars
  included); the passes' time there 3.29 -> 3.11 ms, so the gain on this desktop card is small. Looked at: the far
  list forced at arm's length (`REG2_3D_PEDLOD=0.01`) in both renderers — whole bodies, no holes, a face gets
  facets only that close. Not checked: Android, a walk through a crowd watching for the switch, the picture quality
  beyond these screenshots (nothing here makes a body look better up close).
The shot offset found no muzzle for about a fifth of the logged bullets (738 of 3496); those are drawn on the game's
line as before. Not looked into.
The driver's view was looked at in 9 cars (ahead, down, steep down, steering). `car 61` of the test API (a train
carriage spawned on the street) crashes in the game's `Car::TrainUpdate`; not looked into.
Known: unarmed and with a throwable no hands are in the picture, a punch shows only a fingertip at the lower edge;
in vans the leaning eye comes close to the wheel; cars 001 and 042
have ragged lining at the left pillar; arms and gun pass through a wall the player stands against.

## Turn 1024 — Android: the second start, a lost OpenGL context, a guard on the cached shaders

Reports: "at first it's working perfectly, but when I open it the 2nd time it just crashes" (no platform given), and
trouble on a Tecno Spark 10C (Unisoc T606, Mali-G57, Android 12; no details given).

- **The second start closed at once** (`GameActivity.onDestroy`): the process ended only when the activity was
  finishing. When the system destroyed or recreated the activity in the background, the process stayed, and SDL ends a
  process it finds with a game already run. Seen on the phone with the old code: reopening the game left the home
  screen. The process now ends with the activity in every case, by a kill (no destructors under the game's thread);
  `main.cpp` writes the registry and the files out before that. When the system is making the activity again in front of
  the player, a kill alone sometimes ended on the home screen too: `RestartActivity`, in its own process, then opens the
  game. `density`, `colorMode`, `touchscreen`, `mcc` and `mnc`
  no longer recreate the activity.
- **A lost OpenGL context** (`PortFrame3D::ContextLost`): only the 2D renderer was made again, the 3D layer went on
  with the dead context's names. On a desktop with the old code: a crash inside the driver and a GPU reset. Every 3D
  module now drops its names, and the next frame makes the programs, targets, textures and the level's mesh again.
- **Cached shader programs** (`shader_common.cpp`): they are first used on the second start, so a driver that crashes
  on them would do it on every start but the first. `guard.txt` in the cache folder says "loading" until the programs
  have drawn 120 frames; a start that finds it turns the cache off for that driver. The cache's version is 2. On
  Windows it is off unless `REG2_3D_SHADERCACHE=1`: the drivers there have their own.
- `glGetTexLevelParameteriv` (OpenGL ES 3.1, used nowhere) is no longer required, so ES 3.0 devices are not refused
  for it; anisotropic filtering is asked for only where the extension exists.
- `GTA2_TEST_CONTEXT_LOST=<frame>,...` loses the context on purpose (`port/README.md`).

Checked: address sanitizer runs in isolated profiles with the phone's settings (context lost in the menu, from above,
in 3D, twice in one run: the picture comes back); the guard with a game killed while loading; all 17 shader programs
through glslangValidator as ES 3.0; a Mi 9 Lite (Adreno 616, Android 15): context loss, home and back, the activity
recreated in the background and the game opened again.
Not checked: **a Mali or PowerVR phone, Android 12, the 32-bit build on a device**. Which of the causes the reporters
met is not known. In a level the game takes about 750 MB on the phone (385 MB of it native heap), which is much for a
4 GB device; not reduced.

**Release.** v0.1.1 is this turn on top of v0.1.0 (Android's `REG2_VERSION`, `GTA2_VERSION` in the build trees' caches).
Turn 1023 (first person, VR) is not in it.

## Turn 1025 — whole steering wheels in every car, and they turn

Report: the Stinger's steering wheel is sunk or torn off, other cars may have the same; add a turning animation.

- **Cause** (`interior.py` `trim_outside`): the step that removes cabin parts sticking out of the body cut triangles out of
  the rim under low windscreens. The Stinger (46) lost 56 degrees of it, cars 1 and 70 nearly 80; 31, 47, 48, 51, 71 and 82
  lost pieces. The vans' wheels were also stretched oval, and car 26's `wheel_r` was wrong.
- **Fix**: the wheel is never cut. `wheel_place` finds a place where the whole rim fits, the dashboard is built to it, and
  the wheel stays round when a car is stretched. All 83 cars were generated again.
- **Turning**: the wheel follows the front wheels, for the player and the traffic, in both handlings and both renderers. The
  driver's hands hold the rim and move with it (inverse kinematics in `HoldWheel`). `REG2_3D_NOSTEERWHEEL=1` turns it off.
- `cabincheck.py` now measures the rim (gap, oval, room) and runs in parallel.

Checked: `cabincheck.py` and `carcheck.py` on the fleet, 0 flagged; the cabins of all 65 cars that have one looked at with the
wheel turned; the Stinger and the G4 Bank Van driven (OpenGL and Vulkan, original and MODERN handling); two damaged cars.
Not checked: **a phone, a VR headset, the cost in frame time**. Known: in car 70 the left forearm slightly cuts into the
door lining.

## Turn 1026 — a crash in the intro movie turns the intro off; one log, `reG23D.log`

A Windows 10 player's report on the second-start crash: it still crashes, and the game works once the intro's files are
deleted. The crash was not reproduced and its cause is not known.

- **Guard** (`registry.cpp` `SkipCrashedMovie`, `port_MoviePlays`; `bink.cpp`): `port_movie_plays` is 1 in
  `gta2_registry.ini` while a movie is open. A start that finds it at 1 sets `do_play_movie` to 0 and logs it, so a
  crash there closes the game once and not at every start. Killing the game in the intro does the same.
- **Windows crashes left no report**: `main` replaced the crash handler (`crash_win32.cpp`) with an older one that only
  printed to stderr (`crash_report.cpp`), so an access violation closed the game with no message and no log; only `abort()`
  was reported. Confirmed on v0.1.1 under Wine. The older handler is removed.
- **One log** (`log.cpp`): `reG2.log` (engine) and `reG2-3d.log` (3D view) are now `reG23D.log`, named after the
  executable; a server's is `reG23D-server.log`. The 3D view's writer thread moved there (`port_LogText`). A new start keeps the
  last crash report of an earlier one, with the 40 lines before it, at the top of its log.
- **Movie player**: `PresentImage` bound the frame's texture to whichever unit was active, now to unit 0; the log says at which
  frame a movie was closed. The decoder was read through and no fault was found in it.

Checked: the whole intro with sound (a dummy device), Windows build of v0.1.1 under Wine and Linux with the address
sanitizer; the decoder on 480 damaged copies of the intro (354 opened, no memory error), also with a 32-bit `long` as on
Windows; focus lost, Alt+Enter, clicks and keys during the movie; `preintro.bik` before it; the update check on; the
guard with a game killed in the intro (Linux, Wine) and with one that ended in good order; under Wine a null pointer write
and `abort()`, both reported, and the report kept by the next start; the log's place and name on Linux and Wine.
Not checked: **Windows itself**, its audio (WASAPI) and graphics drivers, the player's own movie files.

## Turn 1027 — cheaper shadows and lamps in the Vulkan view; the cars lose their wax

Two requests: take over from RBDOOM-3-BFG what makes our renderer faster (the ideas, not the code), and the vehicles, which
looked waxed and did not belong in the city.

- **Level and casters apart** (`vk3d.cpp`): the near sun map and the lamps' maps keep a copy with the level alone. A frame
  copies back only the 32x32 tiles the moving bodies touched (`NearCasterTiles`) and draws the bodies on top; before, a
  moving clock or car redrew the whole street into the map each frame. The shadows' sun moves in small steps
  (`SetShadowLightBasis`), so the level map lives longer than a frame. `REG2_3D_VKLEVELSHADOW`, `REG2_3D_SUNSTEP`.
- **Lamps by strips of the map** (`BuildDynLightSlabs`, `lighting.glsl`): 64 strips across x and 64 across y hold a bit for
  each light that reaches them; a pixel walks the bits set in both of its strips. Desktop shaders only (more than 16 lights).
- **Front to back** (`vk3d.cpp`): the world's opaque draws go nearest first, then the cut-outs. `REG2_3D_VKNOSORT=1`: off.
- **Car paint** (`models.frag.glsl`): the varnish mirrored a tenth of the street everywhere and the paint was pushed to 1.28 of
  its saturation and 1.75 of its brightness. Now a twenty-fifth, 0.90 to 0.68 (the more vivid, the less) and 1.34, a wider and
  weaker sun glint, uneven wear, dust on what faces up, road dirt at the sills and rain streaks, a different amount on each car
  (`uSeed`). Chrome is duller. MODERN LIGHTING off is unchanged; the phone's shaders take the calmer colour, not the dirt.

Measured (RX 9070 XT, 2560x1440, Vulkan, old and new builds in turn, two runs each, other programs running): the frame's GPU
time 3.1 to 2.7 ms by day and 6.9 to 5.3 ms at night; at noon 3.5 to 3.2 ms, within the spread of the runs. The new paint costs
0.07 ms with a car filling much of the picture.
Checked: frames held still, each switch on and off, day, dusk and night, street and top-down views, no difference beyond the
noise of two equal frames; the lamps' strips the same on OpenGL; no shadow left behind by a car turned in place; cars in both
renderers. Not checked: **a phone, Windows, other graphics cards, a long drive**.

## Turn 1028 — the game starts on more machines: a portable Linux package, fallbacks for Vulkan and the 3D view

An audit for the machines the game did not start on or showed a black world on.

- **Linux package**: v0.1.1's tarball came from `build-release.sh linux` and asked for GLIBC_2.43 and the system's SDL3,
  libarchive and libunshield; Ubuntu 24.04, Debian 13 and Fedora refused it. `build-release.sh linux-portable` builds the
  tarball and the AppImage in a container against Debian 11. Publish that one.
  `linux_packages.sh` copied `assets/` too late, so that tarball had no models; now it has them (the server package none).
- **Vulkan memory** (`vk3d_memory.inl`): one allocation for each image and buffer reached 5625; drivers may stop at 4096.
  Resources now share 32 MB blocks (about 30 allocations).
- **Vulkan that keeps failing**: five failed frames in a row and OpenGL draws from there on (`PortOptions3D::VulkanFailed`).
- **Choice of the device**: the graphics card OpenGL runs on first, then a discrete one; processor renderers are left out
  unless `REG2_3D_VULKAN=1`. No shared frame under Wine or between two cards: a readback (`SharedFrameWanted`).
- **3D view**: no half-float targets, so 8 bits a channel; no targets at all, or no world, so the classic top-down view
  (`Broken3D` in `frame3d.cpp`). Without the models people and cars are drawn as their flat sprites.

Checked with libraries that refuse each thing in turn, and the Windows build under Wine with both renderers. Not checked:
**native Windows, NVIDIA and Intel cards, a phone, two graphics cards, macOS**.

## Turn 1029 — the Vulkan frame waits later, the sun's rays move to the half-size pass

What was left to gain after 1027. A CPU sample showed the main thread waiting for the graphics card 54 % of the time.

- **The wait comes later** (`PresentTpp`): the wait for the previous picture stood at the top of the frame, so bones, lights and
  casters were gathered only after it. It now stands right before the new picture is submitted, and that work runs beside the
  graphics card. `REG2_3D_VKLATEWAIT=0`: the old place.
- **Sun and moon rays at half size** (`GatherSunRays` in `gather.glsl`): the post pass marched 20 taps for each pixel of the
  screen. The light gather now does 10 at half resolution and its blur smooths them. Where the gather does not run (Android,
  `REG2_3D_GATHER=0`) the post pass marches as before.
- The `gpu stages` line also names the gather's part of the post pass.

Measured (RX 9070 XT, 2560x1440, Vulkan): the later wait takes a frame from 4.22 to 3.47 ms by day, 4.45 to 3.96 at noon and 5.77
to 5.10 at night. The rays cost about 0.6 ms less whenever the sun's direction is in the picture (post pass 0.92 to 0.13, gather
+0.17). Against the build before 1027, two runs each in turn: day 222/217 to 280/277 fps, night 107/107 to 184/156 fps; noon
215/201 to 224/204, no clear gain.
Checked: a held frame is the same with the wait in either place; the rays keep their brightness (33.6 against 32.3 at 16:30, 37.0
against 36.8 at 17:30) and lose the dot pattern they left on walls; rain, walking, the 2D, top-down and eye views, fast view
changes and pausing, and OpenGL. Not checked: **Windows, other graphics cards, a phone, a long drive**.

## Turn 1030 — a graphics driver that fails on the menu's first frame no longer locks the player out

Two players, on Windows 10 and on Android 12 (a Tecno Spark, a Mali GPU), report that the game crashes or freezes when the
intro ends. The menu's first frame, right after the intro, compiles every 3D program and creates the Vulkan device
(`PortStream3D::Prewarm`). The cause is not confirmed: neither device is here.

- **Start guard** (`shader_common.cpp` `StartBegin`, `StartStep`, `StartDone`): each step is written to `start.txt` in the
  shader cache's folder before it runs, and the file goes once 5 frames were drawn or the app closes in good order. After two starts
  in a row that ended in a step, that step is left out until another version of the game or the driver: Vulkan alone, or the
  3D view and its lighting (the classic view stays). The log names the step.
- `REG2_3D_STARTCRASH=<step>` ends the process in a step (`Vulkan`, `render3d/world`...), `REG2_3D_STARTGUARD=0` turns
  the guard off.
- **Ruled out**: a damaged game file. After the intro the menu reads `1.tga`, `1_Play.tga`, `LevelComplete.tga` and `D.wav`; each one
  missing, empty, cut or random gives an error message (the pictures) or plays on (the music). Also the menu's clock, which stood
  during the intro: it catches up on 20 s in 2 ms.

Checked: Linux with the address sanitizer, a start ended in `Vulkan` and in `render3d/world` twice, then two starts that reach a
level each; the same with the Windows build under Wine. Not checked: **the two players' devices**, any Mali GPU, a crash in the first 3D frame of a level (not guarded).

**Release.** v0.1.2 is turns 1023 and 1025-1030 on top of v0.1.1. The first-person view (`V`) goes out as experimental; VR
stays behind `REG2_VR=1`. The Linux packages come from `build-release.sh linux-portable`, the tarball and an AppImage.

## Turn 1031 — small fixes from the audit; first person: the gun stays in the picture, shots keep their barrel

- **Registry**: a damaged `hex(` entry in `gta2_registry.ini` hung every start (`registry.cpp`); it is skipped and logged.
- **Installer on Linux**: an archive with a name the C locale cannot write (Polish, German) was refused (`install.cpp`,
  `ARCHIVE_WARN`).
- **A game folder that cannot be opened** is said in a message box; the game closed without a word (`setup.cpp`).
- **WAV files cut short**: the length is held to the file's own (`miles.cpp`).
- **Android**: the weather's sounds and the map's wall fills (`assets/facefills`, new in the APK) are read with `fopen`,
  which does not reach into the APK: `port_ApkAsset` copies them out once a run.
- **First person, looking down** with something in the hands: the arms and what they hold lean with the look, as they did
  looking up (`sFpHandsFull`, `BodyPitch`), and about the camera itself, not the body's eyes (`EyeTiltPoint`). Before, the
  gun slid out of the picture. With empty hands nothing changed: chest, belt and shoes.
- **First person, shots**: the barrel's place is kept for each shot as it is fired (`sFpShots`). Shots in the air swung with
  a turn, and steep ones were not known as the player's own. 90 of 90 leave the barrel.
- **First person, knocked down**: the body is not drawn for the eye (it looked at, or into, its own head).
- **First person, the throw**: the arm swings wider of the shoulder.

Checked: OpenGL and Vulkan, hidden runs: pistol, a long gun, molotov and grenade, up to straight down; a blast beside the
player; the registry and archive cases against the old build. Not checked: **the message box on the screen, the Android part on a
phone, a cut WAV, a headset**.

## Turn 1032 — people and cars on Mali phones; the start guard asks after one crash

- **Every Mali GPU refused the models' and the sprites' programs** (`render3d/models`, `render3d/sprites`). The shared GLSL keeps
  `#include "shader/core.glsl"` in a branch only the Vulkan build takes; Arm's compiler reads the quotes in the skipped branch
  too and stops (`Unknown character '"'`). Adreno, Mesa and the reference compiler do not. `text-to-header.cmake` now
  drops those lines from the text OpenGL gets.
- **Found with** Arm's offline compiler (`malioc`, in Arm Performance Studio, public download): it takes the shaders Mesa
  writes with `MESA_SHADER_CAPTURE_PATH` and `REG2_3D_LOW=1`. Run it after a change to `port/3D/shader`.
- It is **not** shown to be the freeze after the intro: v0.1.1 with those programs refused still reaches the menu and a level here.
- **Start guard** (turn 1030): one start that ended in a step is enough now, no log has to be sent. `StartCheck` runs before the
  window: Vulkan is left out without a word (OpenGL draws the same view); for any other step a box asks "Play without 3D" or "Try
  3D again". The first 60 frames of a level are a step too. Switching to the 3D view later tries it at the next start.

Checked: all 34 shaders on 8 Mali models (T720, T880, G31, G52, G57, G76, G78, G710); on Linux with the address sanitizer a
start ended in the world's program, in Vulkan and in the first level, each followed by a whole one up to a level. Not checked:
**a Mali phone**, an older Mali driver (the tool has r51 only), the box on Android and Windows.

## Turn 1033 — headlights that light the street; more of the road from the driver's seat and from behind the car

- **Headlights** (3D view, modern lighting): the two lamps of a car are one light with two beams, 8 cells long, with a dipped
  beam's upper edge (`SceneHeadlamps`, `core.glsl`). It lights the road, walls, cars and people, and the nearest four cars throw
  shadows with it. It ends at the walls ahead (`OpenAhead`), so it does not light the next street. A closed cabin gets a fifth.
- **The glow quads are gone** (`EmitLightShafts`, turns 605-864), the brake lights' too. What the air shows of a beam is the gather pass's.
- **Cabin eye**: `settle_eye` asks for 14 degrees of glass under level (it was 5: over the dash he saw no road nearer than a street's
  width) and leans up to 0.05 towards the screen. 63 car models rebuilt; only `cockpit.eye` differs. All 65 cabins now open 12-18 degrees down.
- **Behind the car**: the camera looks down by 0.17 rather than 0.10, and the pitch swings back while he drives, as the
  heading did: a glance up or down on foot no longer stays for the drive.
- `REG2_3D_HOUR` sets the scale of the cars' lights as well (`port_SetLightScale`): in its night the headlights were out by day's clock.

Checked: OpenGL and Vulkan, hidden runs by night with traffic, standing, driving, from the cabin; 18 cabins by eye, 65 by
`cabincheck.py`; frames a second with and without the lights in one run (no difference over the noise of a busy machine).
Not checked: **a phone** (the APK builds), a headset.

## Turn 1034 — denser, thinner rain that takes the lamps' light; four new rain recordings in one mixture

The rain was 280 thick blue lines and rings like doughnuts, over one poor loop.

- **Drops** (`weather.cpp`): thin grey streaks near the eye, and farther off sheets of 13 streaks to a quad (`kRainSheet`), so a storm
  shows thousands without a draw for each. They lie along their way past the eye in perspective and lean against a drive.
- **Light**: the drops and splashes take the colour of the lamps and headlights beside them (`PortPass3D::LightInAir`); away from
  them they are dim at night.
- **Splashes**: many more, spread over the street in view: a thin ring, and near the eye a little water that jumps.
- **Sound**: the old loop was mono at 22 kHz with a comb of notches in it and nothing over 11 kHz. It is gone. Four CC0 recordings
  (light rain, the street, a downpour, a gutter; stereo, 44.1 kHz) play over one another, their shares by how hard it rains; their
  lengths differ, so the mixture does not repeat. 5.7 MB in place of 1 MB (IMA ADPCM). Sources in `assets/audio/CREDITS.txt`.

Checked: drizzle to storm, day and night, Vulkan and OpenGL, third person, first person, both top-down views, walking, a drive and
the cabin; the game's own sound output written to a file: every loop starts as the rain grows, the peak stays under full scale. The
main thread's time a frame in a storm, old and new side by side: 4.38 and 4.63 ms, 4.08 and 3.96 ms. Frames a second in a storm
(Vulkan, 2560x1440, two runs each in turn), old 207/150 and new 209/222 at noon, 144/102 and 144/103 at night: no cost to be seen.
Not checked: **by ear**, a phone, a headset.

## Turn 1035 — the big open items checked one by one; the Miara's rear louvre; sanitizers over the 3D layer

- **Date:** 2026-12-28
- **Area:** cars | docs
- **Files:** `tools/models/carsmith/extras.py`, 14 of `assets/models/cars/*.glb`, `docs-3d/STATUS-3D.md`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** `carcheck.py --cars build/carsmith`: 83 cars, 0 flagged

**Cars (items 6, 25, 26, 37, 43 closed).** They described `build_car.py`, which carsmith replaced. The fleet was looked at in the
game, front and rear. One fault: paint came through the Miara's (37) rear louvre. `slats` laid a panel of any length with three rows
of vertices, and over the bend from the roof into the tail the panel cut the corner under the paint. It now takes a row per 2 cm.
14 cars changed by a few triangles.

**Peds (item 11 closed).** The skeleton has had its spine, twist and wrist bones for a while (57). Looked at with `pedpose.py`: walk,
run, both with a pistol and with a two-handed gun, aiming, a throw. Heel strike, knee, counter-swing and both hands on the gun
are right; nothing was changed.

**Code (items 18 and 31 closed).** The game ran under AddressSanitizer + UBSan and under ThreadSanitizer, with Vulkan and with OpenGL:
on foot, shooting, a drive, the cabin, a storm, explosions, jumps across the map, top-down. Nothing in `port/`. ThreadSanitizer's
reports all have one side in Mesa's own thread. clang-tidy's analyzer over `port/3D`: false alarms only. The findings are in
the original's code (`Source/`: `KeyboardLayout.cpp:213` reads one byte past a string, `Car.cpp:2240`, `Gang.cpp:237`,
`RollingDigitCounter.cpp:283`, `Frontend.cpp:1611`, `:1638`, `gtx_PC.cpp:40`, `fix16.hpp:251`), left as the original has it.
31a was a stale Windows release.

**To repeat it:** configure `port` with clang, `-DCMAKE_BUILD_TYPE=None`, `-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld` and
`-fsanitize=address,undefined -fsanitize-recover=address,undefined -fno-sanitize=vptr,alignment,function -O1 -g1`; run with
`ASAN_OPTIONS=halt_on_error=0:detect_leaks=0:alloc_dealloc_mismatch=0`. ThreadSanitizer needs `-Wl,-z,muldefs` as well.

**Known:** `test_transport` fails at line 184 in the normal build too: ENet gives an unanswered connection up after about 16 s
and the test waits about as long. Multiplayer is not developed here, so it was left.

**Trap:** `REG2_3D_TESTSKIN` takes the *sprite's* number, not the model's (18 -> 16, 50 -> 44, 71 -> 64). With the model's number
the cars past the first few wear another car's colours, and the last ones garbage. To see a car as it is, use the test command `car <id>`.

## Turn 1036 — fixes to the original's code as patches in the build; the mod menu no longer ends the game

- **Date:** 2026-12-28
- **Area:** build | cars | input
- **Files:** `port/patches/` (8 patches, `README.md`), `port/CMakeLists.txt`, `port/src/modmenu.cpp`
- **Verified:** AddressSanitizer + UBSan: 0 reports in the runs below

The user: fix the original's code, but leave its files alone. `Source/` is unchanged; `port/patches/<file>.cpp.patch` is applied to a
copy in the build folder and the copy is compiled. A patch that no longer fits stops the build. The build now needs `patch`.

**Could end the game:**
- `Car.cpp`, `TurnToWreck`: a car without a wreck in the style file (`wreck` 99: the hot dog vans 24-26 and 85, the wrecks) read the
  sprite of a model that does not exist when it burnt out. It now keeps its own looks.
- Mod menu and plugins (`SpawnCar`, our code): models the style file does not have (9, 15, 20, 43) and railway carriages outside
  a train (6, 59, 60, 61). The menu skips them, `SpawnCar` answers 0.

**Worked by luck, same result now:** the inputs of a replay and of the menu's demo (`InputRecorder_67F8B0.cpp`: devices never made, a
read past an array), `Frontend.cpp` (a call before the frontend is made), `KeyboardLayout.cpp`, `Gang.cpp`,
`RollingDigitCounter.cpp`, `gtx_0x106C.cpp`, `fix16.cpp`.

Runs: the three cities with every weapon and a tour of the map; every spawnable car, a drive, explosions, the pause;
the menu's demo. Vulkan in all, OpenGL in the drive and storm run only.

## Turn 1037 — marks on the ground: the same in every view, soft edges in 3D

- **Date:** 2026-12-29
- **Area:** effects
- **Files:** `port/3D/frame3d.cpp`, `port/3D/models3d_draw.{cpp,hpp}`, `port/3D/shader/models_sprite.frag.glsl`, `port/src/gore.cpp`, `port/3D/testapi.cpp`
- **Verified:** pictures from Vulkan, OpenGL and the classic 2D frame (`REG2_3D_TD2D=1`) of each mark below

Compared: skids, oil, pool of blood, tyre tracks through blood, footprints. Same place, size and colour everywhere. The mine
has a 3D model in the 3D view (seen in OpenGL); its pictures from above were not compared: traffic set it off or it lay outside.

**Fixed in the 3D view:**
- A drying pool (LONGER BLOOD) kept its full colour; it now grows pale as from above (`SetLastFade(seeThrough)`).
- Skids, oil and pools were cut out hard. They are blended with an edge about one pixel of the art wide (`Instance::mMark`,
  `uSpriteSoft` 0.25). From above they stay crisp, as the game's art.

`REG2_3D_TESTGORE=<frame>:pool` now makes a pool that feet and tyres pick up, like a dying ped's. The test socket: a
command sent after `quit` made the game hang at exit; fixed (tests only).

**Known:** the oil's picture reaches the edge of its sprite, so two of its sides end in a short straight line.

**Traps for tests:** games started at the same time need a `GTA2_DIR` each; in a shared one the start guard takes the other's
start for a failed one and turns the 3D view off. After a long `tp` the player is not drawn for about 5 s and leaves no footprints.

## Turn 1038 — the dotted clouds on phones (issue 60); release v0.1.3 prepared

- **Date:** 2026-12-29
- **Area:** renderer
- **Files:** `port/3D/shader/sky.frag.glsl`
- **Verified:** OpenGL with the phone's settings (`REG2_3D_LOW=1 REG2_3D_SKYSTEPS=2 REG2_3D_SKYOCT=2`): dusk, noon, storm, overcast

Issues 60 (Honor 20, Mali-G76) and 61 (Galaxy A15, Mali-G57): people and cars are missing. Turn 1032 fixed that, but
v0.1.2 was built before it. (61 also names the HUD: not confirmed.) Issue 60 also shows clouds made of dots, on any phone.

**Problem.** A phone marches the cloud deck in 2 steps, a desktop in 16. The jitter that hides the steps moved neighbouring pixels by half
the deck, so the clouds were a grid of dots.
**Fix.** `CloudSheet`: below 8 steps the deck is a sheet. Every step reads the place where the ray crosses the deck's middle, and only the
height differs. Tried first: the same two steps without jitter, which showed every cloud twice. The desktop's 16 steps are as they were.

Checked: 26 shaders the game compiles in a level, on 8 Mali models with `malioc`: no error.
**Windows did not build** since turn 1033: `far` is a macro of the Windows headers (`frame3d.cpp`, `weather.cpp`); renamed.
The packages come from a frozen copy of the sources (`build/v0.1.3-src`), as other sessions were changing the cars at the time.
Windows (Wine) and the portable Linux package reach a level. Not checked: **a phone**, Mali or not.

## Turn 1039 — the characters after the concept art

- **Date:** 2026-12-29
- **Area:** renderer, models
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/*.glb`, `port/3D/{ped_looks.hpp,models3d_draw.*,frame3d.cpp}`,
  `tools/models/{pedpose,modelsheet}.py`
- **Verified:** all looks in the game as the test body, Vulkan and OpenGL; SWAT and special agents called out by the wanted level

New layers, each with its own outfit bit (REFERENCE-3D.md, "Ped clothing"): a leather coat to the calf, a suit with tie, dark
glasses, the scientist's mask, meter and belt, the SWAT's balaclava, the Loonies' badge and eyes on springs, the Krishnas'
forehead mark and tract, the Zaibatsu's Z, the rednecks' checks. A look can now also name its haircuts and beards.

- **The FBI wears the Zaibatsu's palette** (8), not the police blue: `SpawnFBI_nonused` is what its name says. So the look
  goes by the man's occupation (`PedLookRemap`): `fbi`, or a roadblock's guard in that palette. The 2D sprite is unchanged.
- The long coat is open in front and slit behind; each half hangs from its own thigh, half of the calf below the knee. Seen
  walking, sitting, driving, jumping and lying. Seated, its hem stands a little off the knee.
- Looks from the art keep their garment where the sprite draws bare arms (the rednecks); before, that stripped the layer.
- Letters on a garment: seen from the front, +x is on the **right**.
- The files grew from 11 to 13 MB each; only worn layers are drawn. Frame time was not measured.
- Test API: `wanted <points>`.

Not checked: a phone; the roadblock agents; the Loonies, Yakuza, scientists and rednecks met in the street (only as the test body).

## Turn 1040 — a 3D view that fails says so, after one more try with the simple shaders

- **Date:** 2026-12-29
- **Area:** renderer
- **Files:** `port/3D/{frame3d.*,shader_common.*,debug3d.cpp,pass3d.cpp}`
- **Verified:** Linux, OpenGL, hidden runs with `REG2_3D_FAILSHADER=render3d/world` (the 3D view comes back with the low
  profile) and with `REG2_3D_FAILSHADER_LOW=1` too (top-down view, the notice at the failure and at a press of V)

A player of 0.1.2 wrote that V does nothing: the 3D view had failed on his card and the game had fallen back to the
top-down view without a word (turn 1028). He had no log to send.

- **One more try.** When a program or the frame's target of the 3D layer fails, the layer is built once more with the low
  profile's shaders (`PortShader::ForceLowProfile`, then `PortFrame3D::ContextLost` at the start of the next frame). The
  GL names made before the failure are dropped, not deleted.
- **The notice.** If that fails too, the HUD shows for ten seconds, once and at every press of V: "3D view does not work on
  this graphics card", what failed (`PortShader::LastFailure`: the program's tag or "the 3D frame's target"), the card's
  name and the log's. V changes no view then. After the start guard left the 3D out, V says so and asks for it at the next
  start (`StartRetry`).

Not checked: Windows and ANGLE, a card on which the 3D really fails, the notice after the start guard. The shadow maps
(8192 and 4096) are still not held to the card's largest texture; their failure costs the shadows, not the view.

## Turn 1041 — the molotov and the grenade stand upright in the hand

- **Date:** 2026-12-29
- **Area:** models, renderer
- **Files:** `tools/models/propsmith/weapons.py`, `assets/models/weapons/wpn_{4,5}.glb`, `port/3D/models3d_draw.cpp`,
  `tools/models/pedpose.py`
- **Verified:** in the game, from four sides, in the throw and in first person (one renderer)

**Problem.** Both were built along the forearm (+y of the hand's frame is the wrist): the bottle lay with its base forward and its
neck and flame inside the wrist. A gun's grip crosses the fist along z, thumb on -z.
**Fix.** `in_hand` turns the thrown weapons so their neck goes out past the thumb (`THROWN_FIST`, `THROWN_LEAN`). The fingers open to
0.75 round them (`kThrownGrip`; `THROWN_GRIP` in pedpose.py), as a bottle is thicker than a grip. The wrist cocks 0.35 rad to
keep the carried bottle upright, and tips 0.40 the other way in first person.
The pickups and the models in flight are separate files and did not change.

## Turn 1042 — RENDERER: the first start checks the machine for Vulkan

- **Date:** 2026-12-29
- **Area:** renderer, frontend
- **Files:** `port/3D/options3d.cpp`, `port/3D/options3d.hpp`, `port/src/settings.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** Linux (RX 9070 XT, RADV), an isolated game folder without `port_3d_renderer`: the first start logs
  `first start: the 3D renderer is VULKAN` and saves `1`, the second start does not check again; with the Vulkan
  drivers hidden (`VK_DRIVER_FILES` pointing nowhere) it saves `0`. Not checked: Windows, a machine whose Vulkan
  starts and then fails its frames.

**Problem.** VULKAN was the default of a fresh setup on a desktop (turn 1040's defaults). The user wants OPENGL, or
a check of the machine on the first start that switches to VULKAN where it is supported.

**Fix.** A setup that never saved a RENDERER stores `2` (not checked, `DefaultRenderer`). `Renderer()` then runs
`PortVk3D::Init()` once (a loader, Vulkan 1.1, a GPU and not the processor's device, and the start's guard did not
find Vulkan ending the last starts) and saves `1` VULKAN or `0` OPENGL. When the Vulkan chosen by that check fails
five frames in a row in the same run (`VulkanFailed`), `0` is saved. A saved value is not checked again; the
RENDERER row changes it as before. `REG2_3D_VULKAN` set leaves the check for a later start. A phone and the web
build stay on OPENGL without a check.

PATH TRACING: not on `main`; on the branch `relief3` it is off by default already (`port_3d_path_tracing`), so
nothing changed.

## Turn 1043 — the card above the radar no longer sees through walls

- **Date:** 2026-12-29
- **Area:** HUD
- **Files:** `port/3D/frame3d.cpp`
- **Verified:** 8 places in the game, the camera turned right round: 17 cards shown, 26 held back, 7 pictures of these looked at

**Problem.** `ResolveAimedSprite` tested the crosshair's ray against the models' boxes only, so a car or a pickup behind a building had its card.
**Fix.** `CrosshairReaches`: the ray has to get to the nearest model without meeting the level (`CameraBlocked`: walls, roofs, ground).
An openwork fence does not stop it (`WallStopsCamera`). `REG2_3D_AIMDBG=1` logs "behind a wall: sprite N".

## Turn 1044 — the branch relief3 merged (windows, water, PATH TRACING); release v0.1.3

- **Date:** 2026-12-29
- **Area:** renderer, release
- **Files:** the merge of `relief3` (turns 1009-1011 above); `port/3D/vk3d_trace.inl`, `port/3D/shader/models.frag.glsl`,
  `port/3D/options3d.cpp`, `port/src/settings.cpp`, `port/resources/translations/*_ui.txt`
- **Verified:** Linux (RX 9070 XT, RADV), hidden runs in an isolated game folder, a level started: the 3D view with
  VULKAN and with OPENGL, the top-down view, and the 3D view with `REG2_3D_PATHTRACE=1`. PATH TRACING is off in a
  fresh setup (`port_3d_path_tracing` 0). Not checked: PATH TRACING's picture against the branch's own; Windows.

`relief3` was 16 commits behind `main`. What the merge needed by hand:
- `vk3d_trace.inl` allocated with `VkDeviceMemory`; `main` has `GpuMemory` since (`CreateImage`, `CreateHostBuffer`).
- The car shader's coat and glass were rewritten on `main` (turns 1015-1027): PATH TRACING's hooks are in the new code,
  with the coat's present share (`cfres * 0.75`, at most 0.45).
- Both sides had used `r2_587`-`r2_589` for new texts: PATH TRACING's are `r2_591`-`r2_593` now.
- `docs-3d/README-3D.md` stays `main`'s short one.

The branch `pr59` was not merged: its one commit is the fork's PR #59 as first sent (2026-12-24), which turn 735
merged already; the fills (`assets/facefills`) changed in 300 commits since and the branch would put the old ones back.

A test run that is stopped while it starts leaves `start.txt` and `guard.txt` in the shader cache's folder, which the
player's own game reads too (the 3D view off, the cache off): test runs take `REG2_3D_STARTGUARD=0`.

## Turn 1045 — ANALOGUE WALK: the left stick sets the pace on foot

- **Date:** 2026-12-29
- **Area:** input
- **Files:** `port/src/twin_stick.cpp`, `port/src/twin_stick.hpp`, `port/src/playextras.cpp`
- **Verified:** Linux, a hidden run in the 3D view with the test pad (`GTA2_INPUT`, `GTA2_LOOP_TRACE`), blocks a step
  x 64: the Up key 4.0, the stick fully forward 4.0, at 0.6 of its travel 2.68, at 0.3 2.0. Not checked: the picture
  (the 3D body's blend, the sprite's frames), the top-down view, a real pad, a phone's touch stick.

**Problem.** The stick only said "moves" or "stands": the player ran at one pace whatever its travel.

**Fix.** `PortTwinStick::MoveAmount` is the move's length in `PedControls` (1 with a key or a button).
`PortPlayExtras::BeforeCharUpdate` scales the player's `mRunOrJumpSpeed` by it: the walk's pace up to `kWalkStick`
(0.45), the run's from `kRunStick` (0.90), straight between; not in a sprint or a jump, and only in a single player's
game. Nothing else is needed for the pictures: `Char::CheckCollisionsAndUpdateAnim` takes the walk's frames when the
velocity is no more than a walk's, and `PedGait` (frame3d.cpp) blends the 3D body's walk and run by its speed.
Open item 48 has what is left.

## Turn 1046 — a respawn without a body no longer takes the game down; test API: far `tp`, `camera auto`, `REG2_3D_WEATHER=clear`

- **Date:** 2026-12-29
- **Area:** build
- **Files:** `port/patches/Player.cpp.patch`, `port/patches/Ped.cpp.patch`, `port/3D/frame3d.cpp`, `port/3D/pass3d.cpp`
- **Verified:** Linux, hidden runs driven by `tools/audit/gameapi.py`. The respawn: under gdb the player's
  `mGameObject` set to NULL at the countdown's end; before the fix this state was the crash below, now the body is
  back at the restart zone, he walks, one life is taken. `tp 120.5 140.5` from the start of bil (76 cells away): the
  body is in the picture after 1.5 s (before: not for 8 to 16 s). `camera auto` after `dist 50`: `state` says
  `dist=0.74` again. `tp` in a car: the car is at the new place and drives on (7 cells in 3 s). `REG2_3D_WEATHER=clear` right after the start: the blue sky. Not checked: Windows, Android (the
  APK is built), a network game.

**Problem.** Four things found while taking screenshots through the test API.
1. A segmentation fault in `Ped::ResetForPlayerRespawn` (from `Player::Wasted`), once: the player had no body
   (`mGameObject` NULL) when the respawn countdown ended, and the function reads `mGameObject->mSpritePtr`. The run
   had a car spawned into a courtyard, Enter, and six `tp` in a row; replaying it twice did not bring the crash back,
   and a plain death and respawn is fine. **The cause is not found.**
2. `tp` to a far place moved the sprite only. The game's camera (`Player::mGameCamera`, which follows the ped's
   `mCam`) panned across the map, and until it arrived the new place had no traffic, no pedestrians and no body of
   the player's: a screenshot showed the street from his eyes.
3. `camera auto` left the pitch and the boom at the script's last values (a boom of 35 cells after a panorama).
4. `REG2_3D_WEATHER=clear` did nothing when "clear" was already the preset (it is at the start): `SetWeather`
   returned without dropping the simulation's state, and the simulation stops handing its state over while the
   variable is set, so the sky stayed at whatever the simulation had last (grey, when set right after the start).

**Fix.**
1. `Player::Wasted` (patch): at the countdown's end, a player with no body and no car is respawned again at the
   restart zone (`Ped::RespawnPed`, no life taken) and waits 30 steps more. `Ped::ResetForPlayerRespawn` (patch)
   leaves `mCam` alone without a body, as the last guard.
2. `tp` on foot is `Char::Teleport` alone (as the air rescue does: his next step takes the sprite out of the
   collision grid, moves it and puts it in again), sets the ped's `mCam` and snaps `mGameCamera`
   (`UpdateFollowPedCamera`, `CommitPendingTarget`, `ResetCameraSmoothing`, as `SnapCamera` does in a network game).
   In a car it moves the car as `net::engine::MoveCar` does (out of the grid, moved, `CarPhysics::SetSprite`, in
   again). The old `tp` set the sprite's place while it was in the grid: in a car the physics put it straight back
   (the car never moved), and on foot the sprite could stay in the grid's rows of the places it had been (the hazard
   `MoveCar`'s comment describes) - a possible cause of crash 1, whose run had six such `tp`; not shown.
3. `camera auto` puts back the pitch and the distance the view had when the script took the camera, behind the
   player's back.
4. `PortPass3D::SetWeather` takes over from the simulation's state also when the preset is already the target.

## Turn 1047 — a phone's quality comes from the phone: a start-up benchmark, four tiers, QUALITY row

- **Date:** 2026-12-29
- **Area:** build
- **Files:** `port/3D/device_bench.{hpp,cpp}` (new), `port/3D/device_tier.{hpp,cpp}` (new), `port/3D/pass3d.cpp`,
  `port/3D/frame3d.cpp`, `port/renderer/gl_renderer.cpp`, `port/src/settings.{hpp,cpp}`,
  `port/resources/translations/pl_ui.txt`, `port/cmake3d.cmake`, `docs-3d/UPSTREAM-3D.md`
- **Verified:** Linux only (GLES through Mesa, hidden runs): `REG2_3D_TIER=low|medium|high|ultra|auto` each start,
  log the tier and the matching light budget (16/2, 32/2, 64/4, 128/8 lights/lamp slots), start the render scale at
  0.4/0.6/0.75/1.0 and give visibly different pictures (day and night shots); a desktop start without the variable
  is unchanged (256 lights, 16 slots); the measured result is written to the registry; `ui_translations.py check`
  0 problems. **Not checked: any phone** (the attached Mi 9 Lite was locked), so the thresholds are estimates, and
  the stored-result path, the QUALITY row and the next-start correction have not run on Android.

**Problem.** Every phone got one profile, tuned on a Mi 9 Lite (Adreno 616): a 0.4-size picture, 16 lights, the
simple shaders, no sun shadows. A phone several times faster drew the same picture.

**Fix.**
1. `PortDeviceBench::Run` (GL library): about a third of a second at the first start, into a 1024x1024 target of its
   own. Fill: megapixels a second of a reference lighting shader (16 lights, three texture reads, additive so a tile
   renderer shades every pixel). Draw calls: thousands a second of small draws with their own uniforms.
   `GLRenderer::Init` calls `gStartHook` right after the GL functions load, before any 3D switch is read.
2. `PortDeviceTier` (game side): the tier is `REG2_3D_TIER` (`low|medium|high|ultra`, `auto` measures now, `off`),
   else the QUALITY row (`port_tier`), else the stored measurement (`port_tier_auto`, valid for this GPU and this
   test version, `port_tier_id`), else a measurement. The fill is taken against the screen ("screens a second"), the
   tier is the lowest of the fill, draw-call and memory classes. The tier sets each `REG2_3D_*` switch that is not
   set already (`env.txt` still wins): the table `kKnobs` in `device_tier.cpp`. LOW is the old phone profile exactly.
   Without `REG2_3D_TIER` a desktop has no tier.
3. New switches `REG2_3D_RENDERSCALE_START` (where the adaptation starts; leaves it on) and
   `REG2_3D_RENDERSCALE_MAX` (was 0.5 on a phone, fixed).
4. Play corrects the pick for the next start (`NoteWindow`, once a second from `UpdateAdaptiveRenderScale`): 30
   seconds over 1.15 x the high mark with the scale and reach at their floor lower it and set a ceiling; 120 seconds
   under 0.75 x the low mark with both at the top raise it, not past a ceiling. Full shaders that do not build cap
   the device at MEDIUM.
5. QUALITY row, first on the Android GRAPHICS page: AUTO (shows the measured tier) / LOW / MEDIUM / HIGH / ULTRA;
   applies after a restart; AUTO chosen again measures again. EN/FR/DE/IT/ES/PL texts.

**Left.** `kRefScreens` / `kRefDraws` were estimates here; measured in turn 1048.
ULTRA has no water mirror (`REG2_3D_WATERREFLECT` forces the mirror pass even with no water in view, so the tier
does not set it). The test API's `glpost` never answers when the post pass is off (LOW, MEDIUM, HIGH): use `shot`.



## Turn 1048 — the tier's reference scores measured on the Mi 9 Lite; the APK of turn 1047 had no tier code

- **Date:** 2026-12-29
- **Area:** build
- **Files:** `port/3D/device_tier.cpp`, `docs-3d/STATUS-3D.md`
- **Verified:** Mi 9 Lite (Adreno 616, 2340x1080, LineageOS), the signed APK 0.1.4 built from `b59f1fc00`: four
  first starts measure 31, 28, 27, 26 screens/s and 277, 285, 269, 281 thousand draws/s in 183-206 + 121-127 ms,
  each ends as LOW; the result is in the registry (`port_tier_auto`, `port_tier_id`, `port_tier_fill`,
  `port_tier_draws`) and the next start says `[tier] LOW (measured on an earlier start ...)`; `[render3d] light
  budget: 16 dynamic lights ..., 2 lamp slots`, no `link error`. Linux, hidden start with `REG2_3D_TIER=auto` on the
  build with the new numbers: `reference 28 screens/s, 280k draws/s`, ULTRA. **Not checked:** the APK with the new
  numbers on the phone (installed, but the phone locked itself before the start), the QUALITY row, the next-start
  correction after play, any second phone.

**Problem.** 1. `kRefScreens` / `kRefDraws` were guesses (60 screens/s, 120 thousand draws/s). 2. The APK 0.1.4 that
was on the phone (12:21) had no `[tier]` code at all: it started with the old profile and measured nothing. 3. The
new application id (`io.github.kaczi249.reg23d`) has its own empty game folder, so the game asked for the data
again.

**Fix.** 1. `kRefScreens = 28`, `kRefDraws = 280`, `kBenchVersion = 2` (stored results are measured again). Against
the guesses the fill bar is lower (MEDIUM from 70 screens/s, was 150) and the draw-call bar higher (MEDIUM from
336 thousand, was 144). 2. The APKs built again from a frozen copy (`build/v0.1.4-src`) with `REG2_VERSION=0.1.4`:
without it the version code is 100 and the phone refuses it as a downgrade of 104. 3. On this phone `data/` was
copied from the old app's folder (`io.github.reG2_project.reG2`); other phones go through the setup again.


## Turn 1049 — the owner's settings as the defaults: day, camera, bloom, weather, minimap, pools

- **Date:** 2026-12-29
- **Area:** settings
- **Files:** `port/src/settings.cpp`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** Linux release build, hidden start on a folder with no saved settings (`skip_frontend`, bil): the
  registry gets `day_length` 12, `day_start` 14, `gl_bloom` 2, `port_big_pools` 1, `port_cam_distance` 90,
  `port_minimap` 1, `port_minimap_only` 1, `port_minimap_skin` 1, `port_weather` 1, `gl_preset` 1 (RE-G2); the
  picture shows 14:10 and the round RADAR. **Not checked:** the first-start style screen, CLASSIC and MODERN, a
  profile saved by an older build, Android (no APK built this turn: another session was building one).

**Problem.** The owner asked for the settings of their own profile as the defaults in the code.

**Fix.** The profile was compared with the registry a start without settings writes. Taken over: in the MODE table's
RE-G2 column BLOOM 2 (desktop only, `kReG2Bloom`; 0 on phones and the web, as with anti-aliasing), WEATHER on,
MINIMAP on, BIG POOLS 1; in `ScreenDefault` DAY LENGTH 12 (was 15), START TIME 14 (was 18), CAMERA DISTANCE 90 (was
100), the minimap's skin RADAR and ARROWS HIDDEN on. Left as they were: SEUKO MOD and its cheats (off since turn
1013 on purpose), PAD PICTURE (PLAYSTATION is the owner's pad; AUTO stays), MOUSE AIM (only CLASSIC controls read
it), the language, the resolution, the key bindings, the frame limit (RE-G2's first start already sets it to 0).
A profile saved by an older build keeps its values; where they are the old RE-G2 ones the MODE row reads CUSTOM.


## Turn 1050 — ANALOGUE WALK: a switch in the menu, and two paces where the player is a sprite

- **Date:** 2026-12-29
- **Area:** input
- **Files:** `port/src/playextras.cpp`, `port/src/settings.cpp`, `port/src/settings.hpp`,
  `port/resources/translations/*_ui.txt`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** Linux release build, hidden runs on bil with a virtual pad (`GTA2_INPUT=300:pad.lefty=<v>:200`,
  `GTA2_LOOP_TRACE`), the player's travel a step in 1/64 of a block. 3D view: stick 0.6 → 2.68 with ANALOGUE WALK
  on, 4.0 with `port_analog_walk` 0. Top-down view (`port_view_3d` 0, RE-G2): stick 0.3 → 2.0, 0.6 → 2.0, 0.8 →
  4.0. **Not checked:** the row in the menu and its texts on the screen, the picture (the sprite's frames, the
  body's blend), a real pad, the touch stick on a phone. No APK built: another session had the car shader open in
  the checkout.

**Problem.** Open item 48 had no switch for ANALOGUE WALK, and the sprite has only walk and run frames: at a pace
between the two the run frames slide over the ground.

**Fix.** 1. `kAnalogWalk` (`port_analog_walk`, default 1), a row after SPRINT in OPTIONS → GAME → PLAYER, texts
`r2_601` / `r2_602` in the table and the seven `*_ui.txt`. 2. `BeforeCharUpdate`: outside the 3D view
(`!PortFrame3D::TppActive()`; the top-down view draws sprites also through the 3D pipeline) the stick's place in the
band is rounded to walk or run at its middle (67.5 % of the stick's travel).

## Turn 1051 — the game checked on Android emulators (Android 16 and 8, x86_64); `tools/android/emu_tiers.py`

- **Date:** 2026-12-29
- **Area:** build
- **Files:** `tools/android/emu_tiers.py` (new), `port/android/README.md`, `docs-3d/STATUS-3D.md`
- **Verified:** the emulator 37.3.10 without a window (`-no-window -gpu host`, Radeon RX 9070 XT through the GLES
  translator, OpenGL ES 3.1), a Pixel 6 profile (1080x2400), the APK 0.1.4 built for x86_64 from `4a05688e0`, level
  bil through `skip_frontend`, driven by the test API over `adb forward`. **Android 16** (6 GB): the first start
  measures 1172 screens/s, 883 thousand draws/s -> ULTRA, the next start takes the stored result; LOW / MEDIUM / HIGH
  / ULTRA forced by `env.txt` log 16/2, 32/2, 64/4, 128/8 lights/lamp slots, 60 frames a second each by day and by
  night, `153 models, 0 failed`, no shader or link error; the 3D view and the top-down view, day and night, looked
  at. **Android 8.0** (3 GB, the oldest system the APK takes): the same four tiers start and draw; LOW and MEDIUM 60
  frames a second, HIGH 53 by day / 43 by night, ULTRA 43 / 36; the automatic pick is MEDIUM there, by the memory
  class (3003 MB), with fill and draw calls both ULTRA. **Software GPU** (`-gpu swiftshader_indirect`, OpenGL ES
  3.0, Android 16): measured 15-25 screens/s, 48-66 thousand draws/s -> LOW; `19 dynamic lights at most, the
  driver's limit`; the picture by day is the host GPU's at a render scale of 0.25, 7-9 frames a second. **Not
  checked:** touch input, the QUALITY row and the menus (the runs skip the frontend), sound, an ARM system image, a
  real phone with the new reference numbers.

**Problem.** The Mi 9 Lite locked itself and was unplugged before the last check of turn 1048, and one phone says
nothing about other systems.

**Fix.** Nothing in the game. The emulator, the system images `android-36/default/x86_64` and
`android-26/default/x86_64` and the x86_64 libraries are in `build/tools` (`android-sdk/emulator`,
`android-sdk/system-images`, `deps-android/x86_64`), the two virtual devices in `build/emu/avd` (`reg2_a36`,
`reg2_a26`). `tools/android/emu_tiers.py <serial> <tag> [tier...]` starts the game once per tier and prints the
tier, the light budget, errors and the frame rate, with a screenshot by day and by night. How to: `port/android/README.md`.

**Found on the way.**
- `port/android/deps.sh` fails in a folder with a space in its path (`GTA 2`): the prefix goes unquoted into the
  compiler flags. The x86_64 libraries were built in a folder without one and copied in.
- The system's "Viewing full screen" hint takes the focus at the first start, so the game is found paused on the MAP
  tab behind it (Android 8 shows it at every start until confirmed). `adb shell settings put secure
  immersive_mode_confirmations confirmed` for test runs.
- Software GPU only: one start did not reach the level in 80 s and the next one showed the start guard's question
  ("ended while it was starting its 3D graphics"), TRY 3D AGAIN then loaded in 3 s; a later run was stopped by the
  emulator's own segmentation fault after 40 s of play. Not explained; the emulator's log has 301
  `glTexImage2D: got err pre 0x502` lines in that mode (3 to 5 with the host GPU): some GL call of ours before a
  texture upload raises `GL_INVALID_OPERATION` there.

## Turn 1052 — the cars sit in the map: as bright and as vivid as their sprites in every lighting mode, also under wires

- **Date:** 2026-12-29
- **Area:** renderer, cars
- **Files:** `port/3D/shader/models.frag.glsl`, `port/3D/frame3d.cpp` (`ColumnTop`, `ReadCarSurround`),
  `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** hidden runs, weather off, each car photographed from straight above as its sprite (classic 2D view)
  and as its model at the same spot; the number is the car's 3D/2D brightness divided by the paving's (1.0 = the car
  sits in the map as its sprite does; run-to-run noise about 0.05). Cars 1, 10, 14, 24, medians, on the final build.
  **ste, an open sunlit yard (113.5, 127.5):** MODERN LIGHTING Vulkan noon 1.03-1.07, dusk (18.7) 1.12, night (23)
  1.05; OpenGL noon 1.06; the phone profile (`REG2_3D_TIER=low`, OpenGL) 1.06 (was 1.19 before its own lift); PATH
  TRACING 0.99; classic lighting (`REG2_3D_LIGHTING=classic`) 0.95. **ste, in the church's shadow:** the car 0.86 of
  its sprite, the paving 0.89. **bil, sunlit lawn (48, 131.7):** the car 1.03 of its sprite at noon, 0.97 at night.
  **bil, in the lattice shadow of the elevated railway (48, 130):** 1.21 - the cars are a fifth too bright there.
  Saturation of the paint against the sprite's: 0.60 -> 0.57 at noon, 0.70 -> 0.69 at dusk, 0.35 -> 0.29 at night
  (before the turn 0.39 -> 0.27 at night). Under the tram wires of ste (113.5, 126.6): the car's roof 33,31,10 before
  and 164,163,38 after on paving that reads 79,106,104 in both. **Not checked:** Windows, a phone, the third level,
  all 83 cars one by one after the last step (63 of them were looked at as one sheet with the classic lighting
  before it, by eye only), a car under a real deck after the change of the sky share.

**Problem.** The cars stood out of the map (the owner, after the video of v0.1.0). Measured: 1. With the classic
lighting every car was 1.7 times as bright as the paving (a lift of 1.75) and more vivid than its sprite. 2. With PATH
TRACING 1.4 times as bright: the traced light takes nothing that the plain view's lift gives back. 3. With MODERN
LIGHTING the vivid paints were pulled a third of the way to grey and covered in brown dirt that no tile carries, and
at night the flanks mirrored a sky and a street brighter than the real ones (1.5-2 times the paving). 4. A car
under overhead wires, a fence's top or leaves "stood under a deck": `ColumnTop` took a flat lid for a roof, the car
lost seven tenths of its sky and was a third as bright as the sunlit paving under it. The tiles' own bake
(`ambient_occlusion.cpp`, `HasFace`) has always skipped flat faces. 5. The skyline round a car took more of the sky
than the baked sky visibility takes from the tiles beside it. 6. The lift of the last turns was measured at
(48, 130) on bil, which lies in the shadow of the elevated railway: in the open the cars were a fifth brighter than
that spot said.

**Fix.** 1. `ColumnTop` skips flat lids (bit 12), as the bake does. 2. `ReadCarSurround`: the sky share is
`0.25 + 0.75 * open`. 3. The lacquer lift in `models.frag.glsl`, measured in the open: saturation 1.00-0.90 (was
0.90-0.68); brightness 1.10 with MODERN LIGHTING (was 1.34), 0.92 in the phone profile, 1.05 with PATH TRACING,
1.00 / saturation 1.02 with the classic lighting (was 1.75 / 1.28). 4. Dirt: 0.45 of the old amount, capped at 0.36
(was 0.80), the patchy wear 0.12 / 0.05 (was 0.26 / 0.10). 5. `StreetMirror`: the road and the houses stand in
`uAmbientLight * uSunColour` (the hour's tint, as the tiles), the sky's constant 0.06 goes with the daylight. 6. The
street fill on the flanks 0.25 (was 0.45), the body's occlusion 0.38 (was 0.50), the clear coat's mirror at the
grazing edge at most 0.30 (was 0.45).

**Found on the way.**
- In the lattice shadow of bil's railway and at dusk the cars are still 12-21 % brighter than their sprites: a
  car takes the sun's shadow as a tile does, but none of the tiles' baked occlusion beside a wall or a pillar.
- The 2D view darkens a sprite less than the ground under it in a building's shadow (0.78 against 0.59 on ste).
- A measuring spot has to be looked at from above first: (48, 130) on bil looked like open paving in the 3D view.

## Turn 1053 — the runtime's assets in one file with checksums: `assets.pak`

- **Date:** 2026-12-29
- **Area:** build
- **Files:** `port/3D/asset_pack.cpp`, `port/3D/asset_pack.hpp`, `tools/repo/pack_assets.py`, `port/cmake3d.cmake`,
  `port/stage_assets.cmake`, `port/3D/models3d.cpp`, `port/3D/models3d.hpp`, `port/3D/models3d_draw.cpp`,
  `port/3D/tex_rgba.cpp`, `port/3D/frame3d.cpp`, `port/3D/world3d_bake.cpp`, `port/src/glyphs.cpp`,
  `port/compat/src/miles.cpp`, `tools/build3d.sh`, `tools/build-release.sh`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden runs on bil, OpenGL (the release build once on Vulkan too), a separate build tree
  (`build/build-pack`). The pack: 229 files,
  174.7 MB, checked in 67-76 ms at start-up; 153 models, the fonts, 23 sheets, the four rain loops and
  `facefills/bil.csv` (4 398 of 4 398 faces, as from the loose file) all read from `pak:`; the picture looked at.
  Three files with one flipped bit each (a car, a font, a sheet): each is named and left out, 152 models, car 1
  without a model, the warning text in the log. Half a pack: refused, the game runs with its sprites. No pack and a
  loose `assets/`: as before. The reader built for Windows and run under Wine from a folder with Polish letters
  (open, list, find, stdio), compiled for Android. **Not checked:** the whole game on Windows, the warning box itself
  (hidden runs do not show it), a hard disk's cold start.

**Problem.** The runtime carried 229 loose files in `assets/`; one lost or cut in a download or by a disk shows as
a missing model or font and looks like a bug of the game (the owner, 2026-12-29).

**Fix.** `reg2_assets` stages the files into the build tree and `tools/repo/pack_assets.py` packs them into
`<runtime>/assets.pak` at every build (the same files give the same pack; the loose `<runtime>/assets` of older
builds is removed). `PortAssetPack` (`asset_pack.cpp`) maps the pack at its first use, checks the table's CRC-32
and every file's, and serves `pak:` paths: `PortModels3D::LoadFromPack` before any folder (`frame3d.cpp` `Load`;
`REG2_3D_ADDONS` still wins), `ReadFileBytes`, `PortMipTexture::Load` and the fixed livery table through
`OpenIO`, the fonts through `Find`, the weather's WAV streams and the fill files through `OpenStdio` (the pack's
own stream, `ReadWavHead` in `miles.cpp`). A damaged file reads as missing and `Load` shows one warning box.
Without Python, with `-DREG2_ASSET_PACK=OFF` and on Android the assets are copied loose as before, and the game
reads a loose folder whenever there is no pack. `REG2_3D_PACK`, `REG2_3D_LOOSE`: REFERENCE-3D.md.

## Turn 1054 — no `shaders` folder beside the binary: the Vulkan modules come from the binary

- **Date:** 2026-12-29
- **Area:** build
- **Files:** `port/cmake3d.cmake`, `port/3D/vk3d.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** a release build from a clean copy leaves `reG23D` and `assets.pak` only (a `shaders` folder put
  there beforehand was removed); hidden runs on bil, Vulkan and OpenGL, start and draw as before, no
  `[vk3d] shaders loaded from` line, the picture looked at. **Not checked:** Windows; PATH TRACING and the
  ray-query modules (not switched on in the run).

**Problem.** The runtime still had 19 loose `shaders/*.spv` next to `assets.pak` (the owner, 2026-12-29: no such
folder). They were copies: every module is embedded in the binary and the folder was only an override.

**Fix.** The build no longer copies the modules to `<runtime>/shaders` (`REG2_VK_RUNTIME_SHADERS`, off) and
`reg2_assets` removes the folder an older build left. `LoadShaderFile` is unchanged: a `shaders` folder put beside
the binary by hand, or `REG2_3D_VKSHADERS`, still replaces a module without a rebuild. A runtime is now the binary
and `assets.pak`.

## Turn 1055 — the shaders are checked: validated in the build, tallied at start, compiled a second time by a script

- **Date:** 2026-12-29
- **Area:** build, renderer
- **Files:** `port/cmake3d.cmake`, `port/3D/shader_common.cpp`, `port/3D/shader_common.hpp`, `port/3D/vk3d.cpp`,
  `port/3D/vk3d_gather.inl`, `port/3D/vk3d_trace.inl`, `port/3D/frame3d.cpp`, `tools/audit/check_shaders.py`,
  `docs-3d/REFERENCE-3D.md`
- **Verified:** the build: 19 of 19 modules pass `spirv-val` (a module cut short is refused, exit 1).
  `check_shaders.py` on bil, hidden runs: OpenGL 9 programs built, 0 failed, 36 sources and 0 refused by
  `glslangValidator`; the phones' profile 7 built, 28 sources, 0 refused; Vulkan 21 modules and pipelines, 0 failed;
  Vulkan with PATH TRACING 27, 0 failed. With `REG2_3D_FAILSHADER=world REG2_3D_FAILSHADER_LOW=1` the tally answers
  `bad opengl 5 built 1 failed: opengl render3d/world`. **Not checked:** Windows, a phone (the tally is in the log
  there too), the 2D renderer's programs (not in the tally), levels other than bil, effects the walk does not switch
  on.

**Problem.** The owner wanted the game to compile its shaders itself, to be sure the effects are right (2026-12-29).
The Vulkan modules are compiled by `glslc` at every build and embedded, the OpenGL programs by the player's driver; a
compiler inside the game would give the same modules and one more thing to fail. What was missing is knowing: a
module nobody validated, a program a driver refused with one line in a log, a shader only Mesa accepts.

**Fix.** 1. `cmake3d.cmake` runs `spirv-val` on each module before `spv-to-header` embeds it. 2. `PortShader`
keeps a tally (`TallyNote`, `TallyLine`, `TallyLog`): `BuildWithAttributes` notes every program, `ShaderModule` and
the nine pipeline builders of `vk3d.cpp` and its `.inl` files note theirs; `frame3d.cpp` prints `[shaders] ...` when
it changed and the test API has `shaders`. 3. `REG2_3D_SHADERDUMP=<folder>` writes each program's sources with both
headers, and `tools/audit/check_shaders.py` runs the four renderer set-ups, reads the tally and compiles the sources
with the reference compiler.

## Turn 1056 — a per-user folder of its own: `reG2-3D`, no longer upstream's `reG2`

- **Date:** 2026-12-29
- **Area:** frontend, docs
- **Files:** `port/setup/setup.hpp`, `port/setup/setup.cpp`, `port/compat/src/log.cpp`, `tools/_gamedata.py`,
  `tools/editor3d/autofill.py`, `tools/editor3d/mapeditor3d.py`, `port/packaging/smoke_test.sh`, `README.md`, the docs
  that name the folder
- **Verified:** hidden runs with an isolated `XDG_DATA_HOME` (the data without the music): an old `reG2` folder is
  copied (data, settings, saves) and its 342 files keep their checksums; the second start copies nothing; without an
  old folder, with a `gta2_registry.ini` already in the new one, or with `GTA2_SETUP_PATH`, the setup asks as before.
  **Not checked:** Windows, macOS, the progress window.

**Problem.** The fork and upstream reG2 kept settings, saves and the fallback log in the same per-user folder, so one
changed the other's files.
**Fix.** `PORT_USER_FOLDER` (`reG2-3D`) for the game folder and the log. `CopyOldUserFolder` fills an empty one once from
the `reG2` folder beside it, which is only read. The tools look in `reG2-3D` first, then `reG2`.

## Turn 1057 — the touch controls for a phone's screen: four buttons in the corner, small ones under the HUD and along the top; the tap menu scrolls under a finger

- **Date:** 2026-12-29
- **Area:** android, input, frontend
- **Files:** `port/src/touch_controls.cpp`, `port/src/touch_controls.hpp`, `port/src/menu_modern.inl`,
  `tools/android/emu_touch.py`, `port/android/README.md`
- **Verified:** x86_64 APK (the last commit plus these files, from a frozen copy) on the emulators of turn 1051, no
  window. Android 16 at 1080x2400 / 420 dpi, 720x1280 / 320 dpi and 480x854 / 240 dpi (411, 360 and 320 dp high) and
  Android 8.0 at its own size and at 480x854: the screenshots of `emu_touch.py` looked at for every layout (on foot
  and in a car, 3D and top-down, TWIN STICK, the pause menu's MAP, OPTIONS, GAME and LOAD) — no button over another
  or over the HUD's corner. Its presses, both systems: GAS drives the car, CAM steps through the views and back, a
  drag on the right half turns the camera, EXIT leaves the car, the left stick walks, PAUSE opens the menu, a tap on a
  tab or a category opens it, a drag up OPTIONS > GAME scrolls it and changes no setting. `emu_tiers.py` again on
  both: the four tiers and `auto` start, 0 models failed, no shader or link error (the frame rates of that run are
  no measurement: the host's load was 27 to 33 from other work). **Not checked:** a real phone and real fingers
  (reach, slips); the classic HUD and the classic menu with the new layout; a network game's SCORES and CHAT; the
  frontend's pages under the deferred click (the runs skip the frontend); a slider dragged sideways; the web page's
  layout (`port/web/site/touch.js`), which is still the old one.

**Problem.** The owner: too much on the screen, fix the layout for small screens (2026-12-29). On a 360 dp screen the
3D view had ten controls: six buttons on two arcs 220 dp wide and 215 dp high, PAUSE and CAMERA on the right edge at
mid height, the left stick and a camera stick in the middle of the picture, over the player. Two more things showed
up in the menus: the options' rows are 15 canvas units, 13 dp on a phone; and a tap on a setting's row changes it,
so a page longer than its panel could not be scrolled by touch without changing settings on the way.

**Fix.** 1. The buttons have three places (`Button::mBottom`: the corner, `kRow`, `kStrip`). The corner holds four at
most, the same places on foot and in a car: ATTACK / GAS (84, 88 dp), JUMP / BRAKE left of it, AIM / HANDBRAKE on the
diagonal, ENTER / FIRE above. The weapons' arrows on foot and HORN and EXIT in a car are a row of two 46 dp buttons
under the HUD's corner group; PAUSE and the camera (`CAM`), SCORES and CHAT are a strip of 40 dp buttons along the
top, left of that group. Both are placed from the HUD's own layout (`UI_X(624)`, `mUiScale`), not from a share of the
height: the old 0.21 x HUD SCALE was half a button too low on a 20:9 screen. 2. The 3D view's camera stick is gone
(turn 1013 added it): a drag anywhere on the right half turns the camera, as before. 3. Screens under 420 dp high get
the controls smaller in proportion, down to 0.75. 4. A finger in the tap menu clicks as it lifts; dragged up or down
it scrolls (the wheel, a notch a row), dragged sideways it holds the button for a slider. With the touch controls
shown the wheel moves the options' page itself and the selection only to stay on it. 5. The options' rows are 22
units with the touch controls shown and a list's 30.

**Left.** The mission text at the bottom is as wide as the 640x480 layout at HUD SCALE: on a 16:9 screen at the
phone's default 140 its long lines still run under JUMP and ATTACK. The menus' canvas is 480 units high whatever the
screen: text of 11 dp and the MAP's `+` / `-` of 13 dp on a phone. `emu_touch.py` presses fixed places: another
screen's go in `PLACES`.

## Turn 1058 — the hero's head: between the official render and the film's actor

- **Date:** 2026-12-29
- **Area:** models (peds)
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `ped_158.glb`, `ped_316.glb`,
  `docs-3d/models-kb/06-peds.md`

The owner sent a still of the game's film and asked for the character, the face above all, to be something between
the official render (what face 8 was sculpted after) and the still. All of it is in `tools/models/blender/build_ped.py`.
1. The jaw (`JAWS[3]`): 0.285 / 0.450 / 0.572 / 0.612 / 0.645 / 0.680 wide from under the chin to the cheek, where the
render's slab was 0.41 / 0.60 / 0.70 / 0.712 / 0.716 / 0.708, wider than the cheekbones. 2. `FACE_TRAITS[8]`: the eyes
open (`lids` 0.66 to 0.84), the mouth narrower and level (`mouth` 0.270 to 0.245, `droop` 1.0 to 0.25), fuller lips,
the fold from the nose 2.6 to 0.6, a lighter frown and brow ridge, thinner brows less tilted, a narrower nose, less
cheekbone and chin. 3. Hair 9: a full, level hairline instead of the receding one, the top grows up and forward in
uneven tufts (360 roots, the longest over the forehead), the fringe at the temples is half as long. 4. The stubble
(beard 4, every face) no longer dips under the skin outside its outline: its edge was a ragged line across the cheek.
The three models are rebuilt and thinned (`pedslim.py --peds`): 291 426 / 297 174 / 299 601 triangles.

**Checked.** Close-ups of the head in Blender before and after (front, three quarters, side), with and without the
stubble. A hidden, silent run of the Linux release on bil with the checkout's models (`REG2_3D_ADDONS`): 153 models,
0 failed; the hero seen from four sides at 0.45 cells, standing and smoking, the cigarette meets the mouth.

**Left.** Not looked at: the other nine hair cuts and the street's faces with beard 4 up close in the game, Vulkan, a
phone. The neck is the body's and as wide as before, so from the front the jaw's outline is carried by shading only.
The skin's and the hair's colours come from the game's remaps and are untouched.

## Turn 1059 — a car takes the tiles' own sky light; a block changed by a script costs 0.4 s of one frame, not 1.9 s

- **Date:** 2026-12-29
- **Area:** renderer, cars, world
- **Files:** `port/src/ambient_occlusion.cpp`, `port/src/ambient_occlusion.hpp`, `port/3D/frame3d.cpp`
  (`ReadCarSurround`, the test API's `rebake`), `port/3D/shader/models.frag.glsl`, `port/3D/world3d.cpp`
  (`BuildTileRelief`), `port/3D/vk3d.cpp` (`ReleaseAfterShotWait`), `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** hidden runs, weather off. **Cars** (the method of turn 1052, the ground now read right beside the
  car; the car's 3D/2D brightness over the ground's, medians of cars 1, 10, 14, 24): ste open yard, Vulkan noon
  0.97, dusk 1.05, night 1.00; OpenGL 0.97; the phone profile 0.95; PATH TRACING 0.99; classic 0.92 before its lift
  went from 1.00 to 1.06 (not measured after). Before the last lift step (1.10): ste yard 0.96, ste at the church's
  foot in its shadow 1.02-1.14, bil lawn 0.99, bil in the railway's lattice shadow 1.09 (1.21 in turn 1052). A sweep
  of all cars on the ste yard at noon: 52 of 83 were photographed (the others did not get driven to the spot: the
  script's fault), none stands out of the others on the sheet. **Rebake** (`rebake` in the test API, bil, Ryzen +
  RX 9070 XT): Vulkan, two frames of 953 + 941 ms before, one of 384-404 ms after, no `world tile pixels are gone`;
  OpenGL one frame of 443 ms after (not measured before); the picture before and after a rebake compared in both.
  The level's own load bakes once instead of twice with Vulkan. **Not checked:** a real mission's explosion (only the
  `rebake` command, which changes no block: the seams of changed blocks are untested), Windows, a phone, a car under a
  real deck, the third level.

**Problem.** 1. Turn 1052 left the cars a fifth too bright in the lattice shadow of bil's railway and uneven from
place to place: a car's sky light came from a skyline of eight directions, the tiles' from the baked sky
visibility. 2. The video of v0.1.0 freezes for 2-4 s when a mission blows up a building. A script that changes
blocks has the whole world baked again, and (a) the tiles' relief maps were worked out again, 0.6 s of 0.93 s, though
no tile's picture changes; (b) with Vulkan the level was then baked a second time on the next frame: a shot is
waited for a frame late, and that wait dropped the new bake's CPU copies as "uploaded" before any shot had read them.

**Fix.** 1. `PortAmbientOcclusion::SkyOpenAt` / `UpOcclusionAt`: the bake shader's `SkyOpen` and its occlusion for
the facing up, worked out on the CPU from the same occupancy cells. `ReadCarSurround` takes the sky visibility 0.75
of a block over the ground (where the ground's lookup reads it) times the occlusion at the ground; the skyline stays
for the mirror. With AMBIENT OCCLUSION off both are 1 and 0, as for the tiles. `gModelSky` is that value whole (was
0.95 of the estimate). The lift, measured again: 1.14 with MODERN LIGHTING, 1.06 classic. 2. `BuildTileRelief`
keeps the maps of the last build and takes them when the tile set is the same (the same textures, pixels and
kinds; which tile lies beside which is left out on purpose). Not in the phone's profile, which builds no relief.
3. `ReleaseAfterShotWait` marks the world uploaded only when the GPU's cache is of this bake (both generations).
4. Test API: `rebake`.

**Found on the way.**
- A rebake is still 0.4 s in one frame: the capture walk over the whole map 0.2 s, the batches 0.12 s. The next
  step is a bake of the changed columns alone.
- The measuring script loses a car when the one before it stays on the spawn point (trailers, long vehicles).

## Turn 1060 — a lower jump, lying bodies on ramps, the camera behind the hero, the MOD MENU's WORLD and KEYS pages

- **Date:** 2026-12-29
- **Area:** peds, renderer, frontend
- **Files:** `port/3D/frame3d.cpp`, `port/3D/models3d_draw.cpp`, `port/3D/ped_clips.hpp`, `port/3D/cull3d.cpp`,
  `port/src/modmenu.cpp`, `port/src/gore.cpp`, `port/cmake3d.cmake`, `tools/models/pedclips.py`
- **Verified:** hidden runs. The plain jump lifts 0.110 of a block, about 0.19 beside a car. The hero's head is at 49 %
  and his feet at 98 % of the picture's height. A lying body was looked at on two ramps (the player's only). **Not
  checked:** a jump across a whole car, aiming with the new camera, pedestrians lying on ramps.

**Jump.** `kPlainJump` 0.44; the full lift only with a car within a stride (`CarWithinStride`).
**Ramps.** A lying body takes the slope of the ground under it, as a car does (`CarSlopeTilt`, `AddCarTilt`).
**Camera.** On foot it stands lower and closer, after a GTA III picture of the owner's: `kFootPitchRaise`, `kFootBoomScale`,
`kFootFocusDrop` in `BuildCamera`.
**MOD MENU.** WORLD and KEYS pages, the player's remap and body, saved vehicles, quick keys.
**Marks on the ground** go through one door, `AddGroundMark`. **Occlusion culling** is off by default and **VR** is not built
(`REG2_VR_BUILD`, off): it is not part of v0.2.0.

## Turn 1061 — gamepad, phone, screen and game reports: fork #62 and #63, upstream #170, #178, #277, #278, #279, #284, #285

- **Date:** 2026-12-29
- **Area:** input, renderer, frontend, game code
- **Files:** `port/compat/src/pad.cpp`, `port/compat/src/video_port.cpp`, `port/compat/src/window.cpp`,
  `port/src/twin_stick.cpp`, `port/src/frame_loop.cpp`, `port/src/settings.cpp`, `port/src/modmenu.cpp`,
  `port/3D/frame3d.cpp`, `port/3D/pass3d.cpp`, `port/patches/*.patch`
- **Verified:** hidden runs of the Linux build with a virtual pad and a simulated refresh rate. **Not checked:** a real
  pad, a real phone, an Android build, a real change of the screen's mode, two monitors.

**Gamepad.** INVERT Y for the right stick (off by default). RB fires a car's weapon while it has ammunition. PEDALS puts the
gas and the brake on A and X. CLASSIC controls walk and run with the stick in the top-down view.
**Phone.** See open item 22. LOW tier at a simulated 120 Hz: 39 % of a core at 120 frames, 21 % at 60.
**Screen.** The list of modes is the window's own display's; a new mode comes back after 12 s unless it is kept. The classic 2D frame
draws every block on screens narrower than 4:3. The AIM CAMERA's lead grows from zero at the centre (a 115 px jump is 9 px).
**AIMED SHOTS** (off by default): a shot does not take the shooter's sideways walk, a flame keeps the direction it left in.
**Game code.** The crane's area test comes true before the car sinks (5.5 s; it was 7.9 s). The player's body is no longer
removed off the screen: 75 deaths with the mod menu's teleport, none without a body; the old build lost it in 2 of 7.
**Peds.** The long-haired rednecks wear a cap and braces, the Yakuza tattoos on the neck and the hands (test stand only).
**MOD MENU.** RESET ALL CHEATS leaves BLOOD and EXPLODING SCORES at their options: with CHEATS off, BLOOD was cleared on every
step. ENTER AS PASSENGER no longer makes him the driver.

## Turn 1080 — six upstream pull requests merged by hand; the ledger check is green

- **Date:** 2026-12-29
- **Area:** input, frontend, effects, build
- **Files:** merges of upstream `#274`, `#276`, `#282`, `#183`, `#251`, `#196`; `port/src/particles.*` (`Quad::mLayer`), `PortView::LayerAt`
- **Verified:** after each merge except `#276` (packaging only) a build and a hidden run on bil and ste. `upstream_report.py --check`:
  0 unmarked hunks. The cabinet reader alone unpacked 374 of 374 GTA 2 files, the same as unshield's. **Not checked:** tyre
  tracks, blood and fire on a ramp, the Wang Cars counter rising in play, the setup built with `GTA2_BUILTIN_CABINET=ON`.

**What is new.** A binding can be cleared and the wait for a key cancelled; "Wang Cars Found" in the statistics; casings and
smoke on ramps in the classic 2D view; the setup reads the installer's cabinets without unshield; Polish menu texts.
**Different from upstream.** `#282`'s text is `r2_620` (`r2_344` is SAVE ANYWHERE); `#183`'s `kClear` is our `kDelete`; a shot reads its
layer from the map (`PortView::LayerAt`) and does not write the sprite's box, so a replay cannot depend on GUN EFFECTS.

## Turn 1073 — a phone picks a display mode that fits FRAME LIMIT

- **Date:** 2026-12-29
- **Area:** android, build
- **Files:** `RefreshPick.java`, `GameActivity.java` (`setFrameLimit`), `port/compat/src/main.cpp`, `video_port.cpp`,
  `port/src/frame_loop.cpp`, `tools/android/RefreshPickTest.java`, `tools/build-release.sh` (target `android-debug`)
- **Verified:** the table test passes. Debug APK on emulators (Android 16 and 8): starts, 0 of 153 models and 0 shaders failed, touch checks
  5 of 5. Windows: builds without warnings, runs in wine on Vulkan and OpenGL. **Not checked:** a real change from 90 to
  60 Hz (no emulator has two rates), a real phone, real Windows.

**Problem.** A 60/90 Hz phone drew 45 frames at "60": the limit is a whole number of refreshes and the game always asked for the
fastest mode.
**Fix.** The lowest multiple of the limit from 60 Hz up, within 1 %; the fastest mode when none fits or the limit is SCREEN. The loop
takes the screen's rate from Java: SDL reads it only when the surface changes its size, so after the switch it would have gone on
counting 90 Hz. A screen with 90 Hz only still draws 45.

## Turn 1074 — the special agent holds two pistols

- **Date:** 2026-12-29
- **Area:** peds, weapons
- **Files:** `port/3D/frame3d.cpp` (`HeldShape`, `FlashAtLeft`), `port/3D/models3d_draw.cpp` (`PedMuzzle`, `PairedHandMatrix`)
- **Verified:** hidden runs, OpenGL and Vulkan: standing, walking, aiming, dead, and agents sent by the game (`wanted 8000`). The
  flashes change hands over 40 shots in a row (OpenGL). **Not checked:** the phone profile, ste, a real roadblock.

**Fix.** What `REG2_3D_AGENTPISTOLS=1` drew is always on, and the switch is gone. Only the picture: the game still gives him the
silenced machine gun, one bullet a shot, and he drops it. **Left.** Smoke and casings come from the right hand only, as they do
for the player's two pistols.

## Turn 1075 — cars: too bright at night, no dirt on low tiers, the small hot dog van, the grey EDSELFBI, a lone carriage

- **Date:** 2026-12-29
- **Area:** cars, renderer, game code
- **Files:** `port/3D/shader/models.frag.glsl`, `port/3D/models3d_draw.cpp` (`KeepForVulkan`), `tools/models/carsmith/*`,
  `assets/models/cars/car_026.glb`, `car_084.glb`, `port/patches/PublicTransport.cpp.patch`, `Car.cpp.patch`
- **Verified:** every car put on the spot by a test command and compared with the same paving photographed empty: 79 models at noon on
  ste, median 0.98, 54 of them within 0.90-1.12 (car 3D/2D over ground 3D/2D). Four cars on ste, bil and wil, by day, dusk and
  night. Real trains boarded and ridden on bil and ste. **Not checked:** the night for all models, a phone, a carriage from a
  real script.

**Corrects turns 1052 and 1059.** Their sweep "52 of 83" was partly wrong: about 13 of its pictures showed another car or the player.
Their night figure was wrong too.
**Night.** Cars were a sixth too bright on ste and wil, a quarter on bil. The lift is 1.02 at full night, 1.14 by day: ste 1.17 to 1.05,
wil 1.16 to 1.08, bil 1.27 to 1.15. Most of what is left on bil is the glow in the air, which is stronger in the higher 2D camera.
**LOW and MEDIUM on Vulkan.** The capture copies uniforms by their GL locations, and the low GL program has none for those it does not
use: Vulkan read zeros, so no dirt, and cars too bright (ste at noon 1.20 to 1.10).
**Models.** HOTDOG D3 (26) was built to its collision box, two thirds of its sprite; it is as large as the sprite now, the collision is
unchanged. EDSELFBI (84) had one colour for the whole body; it is near black with a lighter roof, as its sprite.
**A lone carriage.** A script that puts a boxcar or carriage on a road crashed the game, which read the train it is not in. It leads
itself now.
**Left.** Darker than their sprites: the tank, the tanker, the flat trailer (0.61-0.79). Brighter: MONSTER 1.35, MERC 1.22. Path tracing
at night on ste 0.84.

## Turn 1076 — ANALOGUE WALK in replays and network games, with the CLASSIC controls

- **Date:** 2026-12-29
- **Area:** input, netcode
- **Files:** `port/src/playextras.*`, `twin_stick.*`, `touch_controls.cpp`, `port/net/core/protocol.*`, `port/net/session/*`,
  `port/net/engine/rollback.cpp`, `port/patches/InputRecorder_67F8B0.cpp.patch`, `Player.cpp.patch`, `port/docs/netcode.md`
- **Verified:** a slow walk recorded and played: 0 of 575 ticks differ (481 before). Older replays and the four 1999 demos: 0 differ.
  Server with two clients, also with lag and loss: 0 of 1440 each. The ten steps of `net_check.sh` pass. `test_transport`
  fails at line 184, and does so on the unchanged code. **Not checked:** a real network, a real phone, more than three clients.

**Problem.** The stick's travel was in no recording and no message. In CLASSIC the touch stick always sent full travel, so he ran.
**Fix.** The walk is bit 0x400000 of the input word; `Player::SetInputs` takes it out. A replay's header says that it has such bits. In
a network game (still protocol 52) it is on only while every client has announced it, and off for all as soon as one has not.
**Left.** Open item 48.

## Turn 1077 — one gathering of the shadow casters a frame on Vulkan; shadows follow a body that moves on the spot

- **Date:** 2026-12-29
- **Area:** renderer
- **Files:** `port/3D/models3d_casters.inl` (new), `models3d_draw.cpp` (`MakePose`, `PoseKey`), `models3d.cpp` (`JointParts`), `vk_models.*`,
  `vk3d.cpp`, `vk3d_trace.inl`; [VULKAN-3D.md](VULKAN-3D.md)
- **Verified:** `REG2_3D_CASTERCHECK=1` compares the new way with the old one: 72.9 million draws on bil, 7.9 million on ste, 0 wrong. The
  joints are bit-identical in 15 million poses. **Not checked:** a held weapon seen in a reflection, Android, Windows.

**Fix.** The near sun map and the lamp tiles share one list of casters. The joints' names are read once a model, not for every body
and frame. **Measured.** The walks together on Vulkan, first step: 1.4-1.7 to 1.2-1.6 ms by day, 2.1-2.3 to 1.3-1.5 at night; the
joints then took another 0.2-0.4 ms off (a quieter machine: 1.13 to 0.81 at the start street). The plan had hoped for 1.0-1.7.
**Bugs on the way.** The shadow maps' key left the pose out, so a body moving on the spot could keep an old shadow (up to a cell off
on Vulkan). The ray tracer bound 336 bytes of a 368-byte block: a held gun cast its shadow in a wrong place.

## Turn 1078 — a block changed by a script: only its surroundings are baked again

- **Date:** 2026-12-29
- **Area:** renderer, world
- **Files:** `port/3D/world3d.*`, `world3d_bake.*`, `frame3d.cpp` (`BakeWorld`, `PatchWorld`), `vk3d*`, `pass3d.*`,
  `port/renderer/gl_renderer.cpp`, `port/src/ambient_occlusion.*`, `lights.*`
- **Verified:** over 100 rounds of random edits: the sums of the patched level equal a full rebuild's (`bakesum`), and 24 more rounds
  in the build with the other turns. 26 scenes pixel by pixel, both renderers. The cities' own commands from private copies of
  the scripts (the power plant's demolition on bil, sequences on ste and wil), a car beside a lowered building, a change of
  renderer, level and save. **Not checked:** a phone, Windows, path tracing with a long run of changes.

**Problem.** Since turn 1059 a change still cost a whole bake, about 0.4 s in one frame, and a sinking building was not seen until it
had stopped.
**Fix.** The 32-cell areas round the changed columns are captured again (64 on Android) and take their old places in the buffers; the
ambient occlusion is baked for a box. A run of changes shows every fourth step. The whole bake is the fallback: too many
areas, water, a new road tile, another save, a full buffer. `REG2_3D_NOPATCH=1` switches the patches off.
**Measured.** Longest frame, median of 12 changes: Vulkan 382 to 22 ms, OpenGL 234 to 18 ms. In script runs on a busy machine single
frames reached 102 ms.
**For tests.** `block get|remove|lower|change|add|copy` calls the game's own functions, `bakesum` prints the sums, `rebake` also does the
ambient occlusion again.
**Left.** A fallback still costs 0.4-0.5 s. `glworld` and `glmodels` give a black picture in OpenGL mode, as they did before.

## Turn 1084 — the start menu's version is the build's own, and every build looks for a newer release

- **Date:** 2026-12-29
- **Area:** frontend, build
- **Files:** `tools/build.sh`, `port/CMakeLists.txt`, `port/src/options_menu.cpp`, `port/src/settings.cpp` (`r2_621` to `r2_623`),
  `port/resources/translations/*_ui.txt`
- **Verified:** Linux, hidden runs of the start menu, pictures looked at: the real GitHub answer (0.1.3: UP TO DATE), a test server
  with 0.1.4, no server, the option off; both menu styles; English, Polish, Russian, Brazilian Portuguese. A failure is not kept.
  The version by script and by plain CMake: on the tag, after it, from the variable, without git. `ui_translations.py check`:
  0 problems. **Not checked:** the click, 4:3, Windows and Android builds, the other languages on screen.

**Problem.** Builds of `tools/build.sh` called themselves 0.1.0-dev, whatever had been released since: the version stayed in
the CMake cache. The Linux one had no update check (`-DGTA2_UPDATE_CHECK=OFF`). The published 0.1.3 Linux package had both right.
A check without a network was kept as an answer for the whole day, and so was a release's number when another came the same day.
**Fix.** The version comes from git's last release tag, or from `$GTA2_VERSION`. The Linux build has the check. The menu says
UPDATE AVAILABLE with the number (red, a click opens the release's page), UP TO DATE or UPDATE CHECK FAILED, in eleven
languages. It asks at most once an hour, and again at the next start menu after a failure. In MENU STYLE CLASSIC the text has
its own line: beside the version the Rockstar logo covered it.
**Windows build.** It had stopped compiling: two variables of `frame3d.cpp` were called `far`, a macro of the Windows headers.

## Turn 1083 — shadows no longer flicker while the sun moves

- **Date:** 2026-12-29
- **Area:** renderer
- **Files:** `port/3D/pass3d.cpp` (`StepFarLight`), `frame3d.cpp`, `vk3d.cpp`, `vk_models.cpp`, `shader_common.cpp`, `shader/core.glsl`
  (`ShadowFarCoordAt`, `ShadowTap`), `shader/gather.glsl`, `vulkan3d/world_frame.glsl` (rows 28..30)
- **Verified:** hidden games on bil, Vulkan and OpenGL, near and high views at 9, 13 and 18 h; the views before and after side by
  side, the top-down view and PATH TRACING too; `check_shaders.py` all sound. **Not checked:** a phone (its near shadows keep the
  old taps), water reflections by eye, Windows, an OpenGL 3.3 core context (this machine runs OpenGL ES 3.2).

**Problem.** The owner: shadows flicker.
**Cause.** Two. The far shadow map is drawn twice a second but was read with the newest sun, so everything beyond some 25 cells crept
off its caster and jumped back each half second. And each shadow tap read the nearest texel: with every step of the sun the texel grid
moved and the taps flipped, along every edge, ten times a second.
**Fix.** The far map keeps the light it was drawn with and is read with that; one place decides when it moves on, for both renderers.
The taps weigh the four texels round them (`textureGather`), and a disk of up to five texels needs no noise per pixel. The OpenGL
programs are GLSL ES 3.10 where the context has it.
**Measured.** Pixels that go back and forth by more than 4 of 255 while the clock runs, 13 h: Vulkan near 1.87 to 0.14 %, far 2.91 to
0.19 %; OpenGL near 1.29 (the far fix alone) to 0.56 %, far 0.28 %. GPU: 1.48 to 1.53 ms a frame at 1706x960. The far map is drawn as
often as before (36 of 2364 frames).
**Found.** The mirror's frame was copied with a fixed 28 rows; with a longer block its last rows were zero and the far map was drawn
in 2014 of 2368 frames. The size is `kWorldFrameRows` everywhere now.
**Tried and left out.** Fading a lamp's shadow when it wins or loses its slot at night: lamps do trade slots, but no jump could be
seen in the picture, with 16 slots or with 4.

## Turn 1082 — the Stinger's windows lie where its sprite draws them

- **Date:** 2026-12-29
- **Area:** cars
- **Files:** `tools/models/carsmith/styles.py` (row 46; `cone_rows`, `head_bow`, `roof_from`, `rs_wrap`), `hull.py`, `car.py`, `assets/models/cars/car_046.glb`
- **Verified:** `compare.py`; in the game on Vulkan and OpenGL, from above (before the panes were joined) and from behind (after); `cabincheck.py` 0 flagged, `pixelcheck.py`
  unchanged; seven other cars rebuild byte for byte. **Not checked:** the windscreen from the driver's seat, doors open, damaged.

**Problem.** The owner: the Stinger's windows do not match its sprite. The rear side windows were too wide and too long, the two rear
panes too wide, and the windscreen's upper edge bowed deep into the roof.
**Fix.** The cabin's foot follows points read off the sprite. The rear side window and the rear pane are one piece of glass on
each side, bent over the edge of the roof (`rs_wrap`), as the sprite's one dark patch; the spine between left and right stays. The windscreen has blunt corners and a flatter head.

## Turn 1070 — every text of OPTIONS in eleven languages; long texts stay inside the menu's frame

- **Date:** 2026-12-29
- **Area:** frontend
- **Files:** `port/src/settings.cpp` (`kTranslations`), `port/resources/translations/*_ui.txt`,
  `port/src/menu_modern.inl` (`ModernTabsLayout`, `ModernValueX`)
- **Verified:** `ui_translations.py check`: 0 problems, and every key the code names is in all seven files. Hidden runs in
  Polish, Russian, Ukrainian, Dutch, Turkish and both Portuguese: pages of OPTIONS looked at. **Not checked:** French, German,
  Italian and Spanish on screen, the mouse on a moved value's arrows. No native speaker has read the texts.

**Problem.** 36 texts (minimap, speedometer, mod menu, pedals, render scale and their hints) had no translation and stayed
English; 11 more had only the Polish one, which the check does not report. In Russian the last tab of the pause menu ended past
the frame, and so did LANGUAGE's value in Portuguese.
**Fix.** The texts are in (`r2_640` to `r2_675`, and the missing `r2_587` to `r2_600`). A tab row too long for the frame is
drawn smaller. A value too long for its column starts further left on its own row, and is drawn smaller if that is not enough.

## Turn 1062 — the camera glides between the views behind the back and from the eyes; six upstream fixes merged

- **Date:** 2026-12-29
- **Area:** renderer, input, game code
- **Files:** `port/3D/frame3d.cpp` (`StartEyeDive`, `AdvanceEyeDive`, `EyePosition`, `BuildCamera`),
  `port/3D/models3d_draw.cpp` (`SetLastEyeFade`), `.gitignore`, `assets/atlases/wpn_*.rgba`
- **Verified:** hidden runs. Stills along the way on foot (OpenGL) and in a car (Vulkan); a scripted V logged frame by frame:
  the eye moves without a step both ways. **Not checked:** a car whose model has no cabin eye, a glide while running.

**Problem.** V from behind the back into first person was a cut, and so was the way out of it.
**Fix.** The camera runs in 0.35 s from the boom's end to the eyes, with the lens and the look; the player's body fades before
the camera is in his head, then the arms and the weapon come up. On the way to the top-down view it leaves the head the same
way while it climbs. `REG2_3D_NOSWOOP` keeps the cut, `REG2_3D_EYEDIVEAT=<0..1>` holds a point of the way.
**Also.** Upstream PRs `#266`, `#267`, `#268`, `#263`, `#180`, `#181` (open item 40). The weapons' 13 material tiles were ignored by
git, so a build from a clone drew plain weapons. A dead Elvis is silent (upstream `#170`; not checked by ear).

## Turn 1063 — the hero wears his sprite: a sleeveless jacket, bare arms, lighter skin, clean-shaven

- **Date:** 2026-12-29
- **Area:** models (peds), renderer
- **Files:** `tools/models/blender/build_ped.py`, `tools/models/pedpose.py`, `assets/models/peds/ped_*.glb`,
  `port/3D/ped_looks.hpp`, `port/3D/models3d_draw.cpp`, `port/3D/models3d_draw.hpp` (`kPedGilet`), `port/3D/frame3d.cpp`
- **Verified:** hidden, silent runs on bil, OpenGL and Vulkan: 154 models, 0 failed; the hero from four sides, with a pistol,
  from the eyes, and from above next to his own sprite. Walk, run and aim in `pedpose.py`.
  **Not checked:** a phone, the jump, the falls and the car seats up close.

**Problem.** The hero wore a leather jacket with rolled sleeves over a white T-shirt and had stubble and a dark tan. His sprite
(block 158, `tools/atlas/player-atlas/player_labelled.png`, frames +70..+72) shows a grey sleeveless jacket, arms bare from the
shoulder, a brown strap over the right shoulder and a shaven face.
**Fix.** A new garment, `ped_gilet` (outfit bit 30): `tailored_top` without sleeves ends at the armhole, `ped_gilet_skin` is the
arm with its shoulder, `ped_gilet_strap` the strap. `DressHero` no longer paints the T-shirt white and gives him the light end
of the sprite's skin run, 0.74 0.52 0.40 (the average was 0.45 0.28 0.17). `PedHeadLook`: beard 0 for the player. The leather
jacket stays in the model for the other looks. The models are 311 262 / 317 350 / 319 963 triangles after `pedslim.py`.
**Left.** The dark thing the sprite carries behind the right shoulder (a slung gun, by its shape) is not modelled.

## Turn 1064 — a rocket in the air is a 3D model in the third and first person views

- **Date:** 2026-12-29
- **Area:** renderer, props
- **Files:** `port/3D/frame3d.cpp` (`AddRocketModel`, `RocketTrailOffset`, `FpShotOffset`, `StaticPropModel`),
  `tools/models/propsmith/pickups.py` (`rocket`), `assets/models/objects/obj_128.glb`
- **Verified:** hidden runs: behind the back (OpenGL, Vulkan), first person (Vulkan), level and climbing shots; the trail's puffs lie
  on the rocket's line (z 2.30 to 2.36, the rocket 2.35). Top-down 3D view (OpenGL): no model is drawn, the sprite stays.
  **Not checked:** a rocket fired by somebody else or from a car, the classic 2D frame, a phone.

**Problem.** A viewer asked for 3D bullets and rockets. The rocket was the flat top-down card with a bullet's tracer on it. The
owner wants the rocket only, and no models in the top-down views.
**Fix.** `rocket_bullet_128` draws `obj_128.glb` (1158 triangles, 0.30 cells long) nose along the flight, pitched with a 3D SHOTS climb,
and from the launcher's mouth in first person. It has no tracer. Bullets keep the card and the tracer.
**Found on the way.** The trail's puffs were drawn 0.30 cells above an aimed rocket and off its line in first person: they now
take the offset the rocket had where they were left. `REG2_3D_TRACERDBG` logs the rocket and the puffs.

## Turn 1065 — OUTFIT: the hero in the vest or in the jacket

- **Date:** 2026-12-29
- **Area:** frontend, peds
- **Files:** `port/src/settings.cpp`, `port/src/settings.hpp`, `port/3D/ped_looks.hpp`, `port/3D/frame3d.cpp`,
  `port/resources/translations/*_ui.txt`
- **Verified:** hidden runs. JACKET from the registry on OpenGL; switched in the pause menu both ways, `port_outfit` saved
  each time; from VEST to JACKET the hero wears the jacket when the menu closes. The row fits in English, Turkish and
  Russian. **Not checked:** the other languages on screen, a phone, MENU STYLE CLASSIC, a network game.

**Request.** A choice in the menu between the jacket and the vest, both on the hero of turn 1063.
**Fix.** OUTFIT, the first row of GAME > PLAYER: VEST (default) or JACKET. The head, the lighter skin, the trousers and the
gear are the same; the jacket brings its rolled sleeves and the white T-shirt.

## Turn 1067 — fork #64 on Android: the road seen from the driver's seat, QUIT ends the game

- **Date:** 2026-12-29
- **Area:** android, 3d, frontend
- **Files:** `port/3D/models3d_draw.cpp`, `port/android/jni/start.cpp`, `port/src/touch_controls.cpp`
- **Verified:** x86_64 APK on the Android 16 emulator (no window, tier LOW), built from a frozen copy of the afternoon's
  commit `95079e813` with these three changes, not from the current one. Before: the first-person view in a car showed
  dark panes and no road, as the report's screenshot; QUIT, then BACK during the credits, logged `Exit code 0` and left
  the last frame on the screen with the process alive (`debuggerd -b`: the main thread in `fflush_all`, the log
  thread in `fgets`). After: the road, the traffic and the bridge are seen through the windscreen and the side
  windows; QUIT with the credits skipped by a tap and by BACK ends the process both times and the launcher is on top;
  the log lines still reach logcat. **Not checked:** a real phone; the credits left to run to their end; tiers HIGH
  and ULTRA from the driver's seat (the full shader's clear panes, as on a PC); a current-commit build.

**Problem.** Fork #64 (warpedmind17, a 2340x1080 phone): 1. in the in-car camera the windows are black. A phone's tiers
LOW and MEDIUM set `REG2_3D_CLEARGLASS` to 0 and their shader (`REG2_LOW`) has no clear pane, so the driver's own car
kept its dark glass around the eye. 2. Quitting from the title freezes when the credits are skipped. `start.cpp` read
the stdout pipe with `fgets`, which holds its stream's lock while it waits; `fflush(NULL)` at the end of `main` waits
for every stream's lock, so `main` never returned. A tap did not skip the credits either: they end on a key.

**Fix.** 1. The car the eye sits in (`mEyeInside`) has clear windows at any reach; where the shader is the low
profile's, its panes are left out. 2. `PumpLog` reads the pipe with `read()` into its own line buffer. 3. A tap on the
credits presses A, as on the intro.

## Turn 1066 — the neck is thinner than the jaw it carries

- **Date:** 2026-12-29
- **Area:** models (peds)
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_*.glb`, `docs-3d/models-kb/06-peds.md`
- **Verified:** head close-ups in Blender (front, three quarters, side, back) of the hero and of two street looks (face 1
  with hair 0 and stubble, face 4 with the buzz cut and a full beard): the stubble has no edge line on face 1 either.
  A hidden, silent run of the Linux release on bil, OpenGL, with the checkout's models: 154 models, 0 failed, the hero
  in the vest from four sides at 0.45 cells. **Not checked:** Vulkan, a phone, the masks round the neck (they are lofted
  on the neck's own rings) and the collars up close, the heavy build's neck.

**Problem.** Left by turn 1058: from the front the hero's jaw had no outline. `HEAD_SCALE` (0.86) draws the head in but
not the neck, so the neck's top (radius 0.0150) was as wide as the lower jaw (0.572 x 0.0305 x 0.86 = 0.0150).
**Fix.** `_neck`: 0.0146 at the joint and 0.0134 under the chin, for every pedestrian. 310 922 / 317 208 / 319 789
triangles after `pedslim.py`.

## Turn 1068 — arms outside the body with a gun, every shot from the barrel to the crosshair

- **Date:** 2026-12-29
- **Area:** peds, weapons, 3d
- **Files:** `port/3D/models3d_draw.cpp/.hpp`, `port/3D/frame3d.cpp/.hpp`, `port/src/shot3d.cpp/.hpp`, `tools/models/pedpose.py`,
  `tools/models/pedholds.py` (new)
- **Verified:** `pedholds.py`; hidden games on bil with the pistol, SMG, launcher, shotgun, silenced SMG and paired pistols, behind
  the back and from the eyes, OpenGL and Vulkan mixed, three pitches each, some while strafing: every logged shot left a barrel;
  standing, single shots pass the crosshair's point by 1 to 5 thousandths of the range. **Not checked:** a network game, a phone,
  bullets of other people up close, the electro gun and the flamethrower.

**Problem.** Behind the back the arms with a weapon folded into the trunk: the right arm's roll had the wrong sign and the solved
holds took no account of the body. Shots came out at the feet, where the game's bullet starts, and only closed on the crosshair
some cells out; strafing and the paired pistols missed it. A shotgun showed only sparks on the road, and a shot at the ground
slid on past the crosshair.
**Fix.** Every hold but the first-person ones solved again with the trunk in the sum; the shoulders follow the view's pitch. One
aim point (`TppShotAim`), the bullet's heading from its own start to it (`Register`), the picture from the muzzle to it
(`ShotFromBarrel`), pellets drawn, shots at the ground end there (`EndOnGround`).
**Measured.** Arm in the trunk (404 mm body): pistol 14 -> 2..5 mm, long guns 21..34 -> 5 mm at most, at rest 9 -> 2, thrown weapons
3..7, launcher 9 (its tube lies on the shoulder); an empty arm reads 2.

## Turn 1071 — a car driven into a shadow darkens with it and no longer goes out

- **Date:** 2026-12-29
- **Area:** renderer, cars
- **Files:** `port/3D/shader/lighting.glsl` (`gShadeEase`), `port/3D/shader/models.frag.glsl`
- **Verified:** hidden runs on bil, the player in the car, the chase camera, ten places along x 8.5 from the sun through the
  shadow of the elevated deck; car 1 on Vulkan, car 10 on OpenGL. Dusk (Vulkan) and night (OpenGL) looked at. **Not checked:**
  a phone, PATH TRACING, ste and wil, dark paints, the top-down comparison with the sprites of turns 1052 and 1059.

**Problem.** The owner: cars get very dark when they drive into a shadow. No effect of its own: the cast shadow took the sun, and
the sky visibility, read at one point for flat ground, took the sky from the whole body at once, the flanks too.
**Fix.** Cars only: a fifth (facing up) to 45 % (upright faces) of the lost sky and a quarter of the cast shadow are given back.
**Measured.** Brightness in the shadow over that in the sun, noon: car 1 roof 0.51 -> 0.67, rear 0.48 -> 0.64; car 10 roof 0.43 ->
0.58, rear 0.48 -> 0.63. In the sun +1 to +4 %. The road is as it was.

## Turn 1072 — CHARACTER MODEL: CLASSIC, the man of GTA2's cover, or NEW, the hero of GTA III

- **Date:** 2026-12-29
- **Area:** peds, menu
- **Files:** `tools/models/blender/build_ped.py`, `tools/models/pedpose.py`, `assets/models/peds/ped_000/158/316.glb`,
  `port/3D/models3d_draw.cpp/.hpp`, `port/3D/frame3d.cpp`, `port/3D/ped_looks.hpp`, `port/src/settings.cpp/.hpp`,
  `port/resources/translations/*_ui.txt` (r2_603, r2_606; r2_604 and r2_605 are gone)
- **Verified:** hidden games on bil, OpenGL and Vulkan: both models close up from three sides and at 0.6 cells; the menu row in
  English, Polish, Russian and Turkish, changed there and saved. **Not checked:** a phone, ste and wil, a network game.

**Problem.** The owner: with the vest the hero should have the face of GTA2's cover, only with light skin, and the vest should be
zipped (the sprite shows no blue shirt); with the jacket he should look like the hero of GTA III; two choices in the menu.
**Fix.** Face 8 and hair 9 redone after the cover, face 9 and hair 10 are new; `PedHeadLook` picks the pair by the garment. The
gilet is closed up to the collar. OUTFIT (VEST, JACKET) is now CHARACTER MODEL (CLASSIC, NEW), registry `port_outfit` as before.
The jacket's clothes are unchanged. `hair_cap` got `dome`: the crop's cap showed skin at the crown, or a knob when raised.
**Measured.** Hair over the skin at the crown at least 0.42 mm (was -0.15). 328 828 / 335 208 / 337 795 triangles.

## Turn 1079 — the tails of the Romero, the Stinger and the Bulwark follow their sprites, the Zaibatsu Z-Type is black

- **Date:** 2026-12-29
- **Area:** cars
- **Files:** `tools/models/carsmith/styles.py`, `car.py` (`rs_end`), `lacquer.py` (`"at"`), `lacquer.json`, `roof.json`,
  `assets/models/cars/car_000/010/046/070.glb`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** hidden games on bil with these four cars, Vulkan and OpenGL, the chase camera; `compare.py`; `pixelcheck.py`
  (30 pixels missing, 58 extra; before 29 and 62); `cabincheck.py` and `audit_car_models.py` clean; cars 36 and 62 rebuild
  byte for byte. **Not checked:** the other colours one by one, damaged cars, a phone.

**Problem.** The owner: a flat object above the Bulwark's bumper; the Z-Type dark green instead of black; the tails of the
Stinger and the Romero unlike their sprites.
**Cause.** Bulwark: the bow of its rear screen bent the whole tail away from the bumper and `belly.fill` closed the gap with a
dark plate. Z-Type: the script gives the Zaibatsu paint 2, whose greys lean to green on the lit roof, and the model's paint was
half roof. Stinger and Romero: a boot where the sprites draw a cabin that runs out to a point.
**Fix.** The Bulwark's tail is straight and reaches the bumper. The two others have a boat tail; the Romero's deck turns up at
the end. The Z-Type reads its paint at places that are black in paint 2.
**Measured.** The Z-Type's paint in variant 2: 51 64 58 -> 22 24 26. Its other colours are 8 to 15 % darker than the bonnet
in the sprite (red 155 -> 143, white 202 -> 173).
**Open.** Fourteen other cars that wear paint 2 are still grey-green in it, the Stinger among them.

## Turn 1081 — a plain car wears its bonnet's dominant colour, and black paint is black

- **Date:** 2026-12-29
- **Area:** cars
- **Files:** `tools/models/carsmith/lacquer.py`, `lacquer.json`, `port/3D/models3d_draw.cpp` (`CarLacquerTexture`),
  29 models in `assets/models/cars`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** three hidden games on bil (Vulkan, OpenGL), the chase camera, nine cars in twelve pictures; `pixelcheck.py` on
  the 29 cars the same as before; `cabincheck.py` clean. The Meteor 48 changed after that and was not seen in the game.
  **Not checked:** every colour of every car, a phone, night.

**Problem.** The owner: the Zaibatsu's Z-Type still leaned to green; take the dominant colour of the bonnet instead of a mixture.
**Cause.** The bonnet's paint was mixed with the roof's, which the sprites draw in another hue. And the black variant itself is
a greenish near black (22 31 32). The gang's yellow logo is a picture of its own and never was in the mixture.
**Fix.** One colour a car, from the bonnet alone. The renderer makes the black variant's paint a neutral black.
**Measured.** The Z-Type's boot lid at noon: 37 42 45 (turn 1079) -> 44 45 47. The one place paint of turn 1079 is gone.
**Changed looks.** No lighter roofs on these cars any more; their paint is about a quarter darker than the mixture was.

## Turn 1085 — cars pull away, grip and lean as cars do; the camera goes round the car itself

- **Date:** 2026-12-29
- **Area:** input
- **Files:** `port/src/driving.cpp`, `port/src/cameraextras.cpp`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.cpp`,
  `port/3D/models3d_draw.hpp`, `port/3D/models3d_casters.inl`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden runs with scripted keys on a flat test field and two ramps of `ste`, models 0, 11, 12, 48, 54, old and
  new build side by side; screenshots on Vulkan (and one run on OpenGL), first person, bus, tank. **Not verified:** by hand
  on a pad or with a mouse (the orbit was driven by a virtual right stick); Windows and Android runs; a cab with a trailer.

**Problem.** The user: MODERN should accelerate and grip realistically, the cars should have suspension, and the camera in a
vehicle catches odd angles, as if its axis hung too far away.
**Fix.** The engine is strongest from a standstill and limited by its power and the driven tyres; the weight moves between the
axles and takes the grip with it. `CarSuspension` moves the drawn body over its wheels. The camera's axis is in the middle of
the car's body (it was over the roof) and LOOK AHEAD leads by 0.5 cells instead of 1.2, only while looking along the road.
**Measured.** Speed (cells a step) after 1 s and 3 s of gas, before -> after: Romero 0.131, 0.216 -> 0.088, 0.171; Cop Car
0.242, 0.386 -> 0.151, 0.309; Bus 0.109, 0.191 -> 0.074, 0.149 (ORIGINAL: 0.101, 0.176; 0.175, 0.374; 0.089, 0.164).
Meteor at full speed into a full-lock bend: largest slip angle 73 -> 27 degrees.

## Turn 1086 — replays keep SPRINT, JUMP ASSIST and MODERN handling; Vulkan passes its validation layer

- **Date:** 2026-12-29
- **Area:** input, renderer
- **Files:** `port/patches/InputRecorder_67F8B0.cpp.patch`, `port/src/playextras.cpp`, `port/src/playextras.hpp`,
  `port/src/driving.cpp`, `port/src/driving.hpp`, `port/compat/src/pad.cpp`, `port/3D/vk3d.cpp`, `port/3D/frame3d.cpp`,
  `port/src/options_menu.cpp`, `port/README.md`, `port/packaging/assets.sh` and the scripts that call it,
  `port/renderer/gl_renderer.cpp`,
  `docs-3d/REFERENCE-3D.md`, `docs-3d/VULKAN-3D.md`
- **Verified:** recordings made with scripted keys and played back in a new process, hidden, bil, CLASSIC controls. On foot with
  sprints and two assisted jumps: the same place and facing at the end. In a car, MODERN three times and ORIGINAL once: all
  424 to 437 steps of the drive log the same. A file with no flag, or the walk's old one, plays with the original's handling.
  Validation layer 1.4.350 on bil and ste, day and night. **Not verified:** a recording made with a pad; Windows; another GPU
  than the RX 9070 XT.

**Problem.** Playback had SPRINT, JUMP ASSIST and MODERN handling off, so a recording made with them went out of step. The
validation layer had six kinds of messages. 15 changed places in two upstream files had no reG2-3D marker.
**Fix.** The three are bits of the replay's records, beside ANALOGUE WALK's; the header's flag is '2' for such files. In Vulkan
the casters of a shadow pass no longer name the shadow maps they are drawn into, every map has its layout from the start, the
two shadow render passes match, and the shared frame is a linear image by its DRM modifier (where the device has none: as before).
**Measured.** Validation messages in the two runs: 6 kinds -> none.

**The Linux packages had no 3D assets.** The AppImage, the tar.gz, the Flatpak and the macOS bundle still copied the loose
`assets/` folder, and builds write `assets.pak` since `c43d83aba`; the copy was skipped without a word, or failed (Flatpak). The
AppImage was 9 MB, 78 MB in v0.1.3. `port/packaging/assets.sh` copies either one and fails when there is neither. In the macOS
bundle they now go to `Contents/Resources`, the folder `SDL_GetBasePath` gives there. **Not verified:** the macOS bundle and the
Flatpak.

**MODERN LIGHTING of the classic view was gone on desktop OpenGL** (Windows; on Linux only where OpenGL ES is not taken first).
The smooth shadow taps of turn 1083 use `textureGather` where the driver knows `GL_ARB_texture_gather`; a driver defines that
name also when the program has not enabled the extension, and `gl_renderer.cpp` had not. The program failed, and the log said
`no enhanced scene program`. Found with the Windows package under Wine.

## Turn 1087 — Android has the PC's lighting: one set of shaders, one table of tiers

- **Date:** 2026-12-29
- **Area:** renderer, build
- **Files:** `port/3D/device_tier.cpp`, `port/3D/pass3d.cpp`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.cpp`,
  `port/3D/scene_shader.cpp`, `port/3D/shader_common.cpp`, `port/3D/world3d.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** Android 16 emulator (OpenGL ES 3.1 on the PC's RX 9070 XT), level bil, all four tiers: every shader program
  built, 154 models, no errors, pictures looked at. Android 8 emulator, LOW: the same, 58 to 116 fps. `REG2_3D_TIER=low` on Linux gives the phone's LOW picture. `check_shaders.py`: all
  sound in the four configurations. Linux built. **Not verified:** a real phone, Windows.

**Problem.** A phone had lighting of its own: tiers LOW and MEDIUM compiled cut-down shaders (`REG2_LOW`: no sun or lamp
shadows, ambient occlusion, sky visibility or glints), and `port/3D` had some 30 Android defaults beside the tiers' table.
**Fix.** Every tier compiles the full shaders. The Android defaults are gone from the lighting and drawing code; `kKnobs` in
`device_tier.cpp` alone says how much of it a tier takes. `REG2_LOW` stays for a driver that does not build the full programs.
New in the table: the near shadow map's rate (`REG2_3D_NEARSHADOWHZ`) and `REG2_3D_WATERREFLECT`, which now reads its value. On
OpenGL, tiers with a mesh LOD leave a car's small parts out of the shadow maps.
**Measured.** Shading of the LOW picture, old -> new, day / night: 1.3 / 1.1 -> 2.1 / 2.1 ms (4800x2160 at scale 1, RX 9070 XT);
69-73 / 39-41 -> 168-170 / 90-91 ms (software GPU, scale 0.4, twice). Near shadow pass on LOW, CPU: up to 2.1 -> 0.04-0.22 ms.
The emulator, uncapped, LOW / MEDIUM / HIGH / ULTRA: day 135 / 413 / 413 / 251 fps, night 345 / 375 / 397 / 439 fps (single
runs; the PC's GPU, so not a phone's speed).
**Open.** A phone whose GPU is the limit pays 1.6 to 2.4 times more for a pixel. The frame-time controller answers with a smaller
picture (LOW: 0.4 down to 0.25 of the frame), so it gets softer. How this comes out needs a real phone.

## Turn 1088 — MODERN handling: the original's speed, the car's mass, tighter bends

- **Date:** 2026-12-29
- **Area:** input
- **Files:** `port/src/driving_model.cpp`, `port/src/driving_model.hpp`, `port/src/driving.cpp`, `port/tests/test_driving.cpp`,
  `port/CMakeLists.txt`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden runs on ste, both handlings, eight cars from a standstill for 5.5 s and then the brakes; held turns of
  three cars, a handbrake turn, a weave. The model alone, beside a copy of the original's formulas: 66 cars. `test_driving`
  passes. **Not verified:** a pad, a phone, a drive by hand, a trailer (still the original's).

**Problem.** The owner: MODERN should simulate the car's mass and turn better, all from the original handling's numbers, and a
car should be as fast in both. MODERN's top speed was an estimate, and it crept up to it: a Cop Car had 0.364 cells a step
after 5 s, the original's 0.415.
**Fix.** The original's car is driven along a straight road in the setup, and MODERN's engine is set to it. Brakes, rolling out,
the wheels' pace, the moment of inertia and the grip come from the model's line over its mass. The car's own part is a file
without the game, with a test.
**Measured.** Top speed, 66 cars: within 0.001 of the original. Way in 8 s: within 0.4 %. In the game after 5 s, original /
MODERN: Romero 0.245 / 0.236, Cop Car 0.415 / 0.415, Bus 0.215 / 0.208, Meteor (turbo) 0.420 / 0.420. A right angle at top
speed, steps before / now: Romero 16 / 11, Cop Car 19 / 13, Bus 24 / 22; way ahead 2.1 / 1.4, 4.8 / 2.9, 2.2 / 2.0 cells.
**Known.** The original pulls hardest in its last gear and MODERN from a standstill, so on the way up they differ by up to
0.05 cells a step. Recordings made with MODERN before this turn play back differently.

## Turn 1089 — the same picture for about half the GPU time, and desktops pick their own quality

- **Date:** 2026-12-30
- **Area:** renderer
- **Files:** `port/3D/pass3d.cpp`, `port/3D/world3d.cpp`, `port/3D/frame3d.cpp`, `port/3D/scene_shader.cpp`, `port/3D/device_tier.cpp`,
  `port/3D/options3d.cpp`, `port/3D/vk3d.cpp`, `port/3D/vk3d_clouds.inl`, `port/3D/vk3d_gather.inl`, `port/3D/shader/`,
  `port/3D/vulkan3d/`, `port/src/settings.cpp`
- **Verified:** `check_shaders.py`: all sound in the four configurations. The Vulkan validation layer: 0 errors with FULL, HIGH, ULTRA
  and PATH TRACING. Pictures against the build before, both renderers: rain, storm at night, fog, overcast, dawn, water, top-down by
  day and by night: no difference but traffic, lightning and moving clouds. OpenGL 3.3 core and all four tiers looked at. Android 16
  emulator, HIGH: 60 fps at the full size, no shader failed. **Not verified:** a real phone, Windows, NVIDIA, Intel.

**Problem.** A slow GPU got the full desktop picture: an integrated Radeon 610M drew 8 to 13 frames a second at 1080p in Vulkan.
**Fix.** The techniques are those of RBDOOM-3-BFG and other engines of its kind; no code was taken (it is GPLv3).
1. The world's depth first, then its colour only where it is seen (`DepthFirst`; Vulkan `WorldDepthUse`).
2. Clouds in a picture a third the size (`DrawClouds`, `CloudPass`) and their shadow in a map (`DrawCloudMap`).
3. The light gather reads a half-size copy of the picture and of its distances (`reduce.frag.glsl`).
4. Shadow taps go from the rim inwards and stop after half where those agree.
5. Vulkan: casters without holes have no fragment stage; the tiers' shadow kernel and fog layers reach its shaders as
   specialization constants (`SetSpecConstants`); a tier's gather sends no rays (`REG2_3D_GATHERLITE`).
6. OpenGL ES: the 3D target's depth is discarded after the last pass, so a tile GPU does not store it.
7. A desktop measures itself at the first start: FULL as before on a fast GPU, else a tier, up to HIGH with OPENGL. QUALITY is in
   the GRAPHICS menu. FRAME LIMIT 30 no longer makes the frame-time controller shrink the picture.
**Measured.** Radeon 610M, 1920x1080, level bil, street by day / by night, frames a second:

| | before | after |
| --- | --- | --- |
| OpenGL, FULL | 14.1 / 11.0 | 26.4 / 17.7 |
| Vulkan, FULL | 12.6 / 8.3 | 17.4 / 10.0 |
| what a first start picks | Vulkan FULL: 12.6 / 8.3 | OpenGL HIGH, scale 0.75: 73 / 34 |

RX 9070 XT, Vulkan FULL: 511 / 238 -> 576 / 250. Two seconds to five for each value; the 610M shares its memory with other work.
**Open.** Vulkan stays slower than OpenGL on the 610M at the same tier (31 against 47 by day): its picture is handed over to the
OpenGL frame. A setup that saved VULKAN before keeps it. Smaller vertices (64 bytes for a body, 36 for the world) are not done.

## Turn 1090 — The wipers lie at the foot of the windscreen

- **Date:** 2026-12-30
- **Area:** cars
- **Files:** `tools/models/carsmith/car.py`, `assets/models/cars/*.glb` (65)
- **Verified:** the 65 cars with wipers rebuilt; against the old models only `car_trim` changed. Front renders of them. The game
  loads the new pack, 83 cars, none failed. **Not verified:** a phone.

**Problem.** The wipers stood across the middle of the glass, up to half its height.
**Fix.** `Car.wipers` reads the lower edge of the windscreen's own glass and lays each wiper along it, 0.0085 cells (half a
sprite pixel) above, over 10-74 % of its half of the screen. The other 18 models are wrecks, rail stock, trailers and the
tank, and have none.

## Turn 1091 — the mod menu from a gamepad and a touch screen (GitHub #65)

- **Date:** 2026-12-30
- **Area:** input
- **Files:** `port/src/modmenu.cpp`, `port/src/modmenu.hpp`, `port/compat/src/pad.cpp`, `port/src/touch_controls.cpp`
- **Verified:** hidden runs with the test API's `pad` and `touch` (a `REG2_TOUCH_DESKTOP` build): open, move, enter VEHICLES, change SPAWN REMAP, back, close; with CHEATS off no MOD button and the d-pad's up does nothing

**Problem.** The mod menu opened with F11 alone, so Android had no way into it.
**Fix.** The d-pad's up and a MOD touch button open it, only while MOD MENU and CHEATS are both on
(`PortModMenu::Offered`); the d-pad, A and B (touch: the menus' d-pad, OK and BACK) drive it. The footer still names the
keyboard's keys.
**On a phone.** The owner tried it on a Mi 9 Lite (0.2.0-dev): it works.

## Turn 1092 — MODERN LIGHTING is off by default on Android

- **Date:** 2026-12-30
- **Area:** settings
- **Files:** `port/src/settings.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** the APK builds. The picture without MODERN LIGHTING on Linux with `REG2_3D_TIER=low`, bil, day and night: complete,
  no shader failed. **Not verified:** the new default itself on a phone or an emulator.

**Asked for by the owner.** RE-G2, the mode of a fresh setup and the welcome page, has MODERN LIGHTING off on Android
(`kReG2Lighting`). The MODERN mode turns it on, and so does its own row in GRAPHICS. Desktops and the web keep it on.
**Known.** A phone that already has a saved mode keeps the lighting it has: MODE then shows CUSTOM instead of RE-G2 until RE-G2
is chosen again.

## Turn 1093 — a phone's old profile loses MODERN LIGHTING once, as a fresh one starts without it

- **Date:** 2026-12-30
- **Area:** settings
- **Files:** `port/src/settings.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** Android 16 emulator, tier LOW, `port_3d_shaders` in the registry after the start: no settings file at all 0; a RE-G2
  profile with it on 0; the same with it turned on again afterwards 1; a MODERN profile 1. Pictures by day and night looked
  at. **Not verified:** a real phone.

**Problem.** Turn 1092 changed the default alone. A phone that is updated kept the lighting on, and since turn 1087 it is the PC's.
**Fix.** `MigrateDefaults` turns it off once in a RE-G2 profile (`port_phone_light`), as it did with FRAME LIMIT (GitHub #63).
**Measured.** A frame with the lighting on / off, tier LOW, 1200x540 at scale 0.4, software GPU on 8 CPU cores, two runs each:
day 137-150 / 67-81 ms, night 347-363 / 114-115 ms.

## Turn 1094 — The driver's arm stays out of the door (Schmidt)

- **Date:** 2026-12-30
- **Area:** cars
- **Files:** `tools/models/carsmith/interior.py`, `tools/models/carsmith/styles.py`, `assets/models/cars/car_036.glb`, `port/3D/models3d_draw.cpp`
- **Verified:** hidden runs, driver's view towards the door with the wheel straight and turned fully both ways: Schmidt (Vulkan and
  OpenGL), Shark, Jefferson, Romero. `cabincheck` and `pixelcheck` pass for the Schmidt; cars 0, 31, 46 and 62 rebuild byte for
  byte the same. **Not verified:** the Schmidt with a passenger beside the driver.

**Problem.** In first person the Schmidt's driver had his left forearm in the door, up to 0.029 cells (12 cm).
**Cause.** The cabin is the narrowest of all, he sat close to its side, and `HoldWheel` held every driver's elbows out from the body.
**Fix.** The elbows hang beside the body, in every car. The new style key `driver` puts the Schmidt's driver at 0.039 cells from the
middle instead of 0.056 and his steering wheel at 0.030 instead of 0.052, 9 % smaller. By measurement the arm now clears the door.

## Turn 1095 — the touch controls' reticle no longer lies on the hero's head

- **Date:** 2026-12-30
- **Area:** android, input
- **Files:** `port/3D/frame3d.cpp`, `port/src/twin_stick.cpp`, `port/src/twin_stick.hpp`
- **Verified:** a Mi 9 Lite, pictures looked at: standing, running through an alley, by night, with AIM held. **Not verified:** where
  the shots land from the moved eye, a wall close on the right, a network game.

**Problem.** With the touch controls the reticle shows all the time on foot (turn 1013), but the camera steps over the shoulder only
while AIM is held. At rest his head was exactly under the reticle.
**Fix.** While the reticle is on without AIM (`PortTwinStick::RestingReticle`) the eye stands 0.10 cells to the right (`kTouchSide`),
less beside a wall. A pad, or the keyboard and mouse, keep the camera they had.

## Turn 1096 — a LOW phone with MODERN LIGHTING off draws with the simple shaders again

- **Date:** 2026-12-30
- **Area:** android, renderer
- **Files:** `port/3D/device_tier.cpp`, `port/3D/device_tier.hpp`, `port/3D/shader_common.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** a Mi 9 Lite (Adreno 616, tier LOW), level bil, the same places; pictures of both looked at, no difference seen but
  weather and traffic. **Not verified:** other phones, MEDIUM and up (they keep the full shaders), LOW with MODERN LIGHTING on.

**Problem.** The first run on a real phone since turn 1087: 15 to 17 frames a second by day and 4 to 5 by night, with MODERN LIGHTING off.
The world alone took 42 ms of the GPU, for shaders whose extra light was switched off.
**Fix.** `PortDeviceTier::SimpleShaders`: such a phone takes `REG2_LOW`. It is asked once a start.
**Measured.** The world's GPU time 42 -> 6 ms; 23 to 26 frames a second by day, 17 to 18 by night.
**Open.** What limits it now is the CPU: 7 to 25 ms for the models and 6 ms for the world.

## Turn 1097 — phones draw coarse copies of the far models, without interiors

- **Date:** 2026-12-30
- **Area:** android, renderer
- **Files:** `port/3D/models3d_lod.inl` (new), `port/3D/models3d_draw.cpp`, `port/3D/device_tier.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** Android 16 emulator, tier LOW, MODERN LIGHTING off, level bil, one street by day and by night; the copies switched off and
  on in the running game; pictures looked at, no holes. MEDIUM and HIGH with MODERN LIGHTING start on Linux
  (OpenGL), no shader failed; `check_shaders.py`: all sound. **Not verified:** a real phone.

**Problem.** Are the models what slows a phone down? With sprites in their place a frame on a software GPU took 73 / 92 ms (day / night),
with the models 119 / 186. A car 50 pixels long was drawn with 20 000 to 25 000 triangles. The interiors cost next to nothing: LOW
left them out already, but for a car near by with a door open.
**Fix.** When a model is built the game makes three coarse copies of it (`BuildLods`), used from 5, 10 and 20 cells on LOW. A car goes from
some 37 000 triangles in 43 meshes to 6 600 in 9, 2 000 in 8 and 500 in 6. Patches of a body under a dozen triangles and the lesser
parts of a far prop are left out.
**Measured.** Off -> on, the same start, traffic grows during a run: triangles a frame 1.0-1.7 -> 0.35-0.40 million by day, 1.9-2.4 ->
0.33-0.44 by night; draw calls 884-1340 -> 825-872 and 1646-1988 -> 1012-1096. A frame on the software GPU: 124-174 -> 122 ms by day,
222-231 -> 154 by night. Making the copies: 75 ms for a body's model, 7 to 11 ms for a car, on the PC's processor.
**Open.** The models of the cars are built when the first one of a kind comes into view; on a phone the copies add to that moment.

## Turn 1098 — desktops draw the coarse copies too: Vulkan, the shadow maps, a reach by the picture's size

- **Date:** 2026-12-30
- **Area:** renderer
- **Files:** `port/3D/models3d_lod.inl`, `port/3D/models3d_draw.cpp`, `port/3D/models3d_draw.hpp`, `port/3D/models3d_casters.inl`,
  `port/3D/vk3d.cpp`, `port/3D/pass3d.cpp`, `port/3D/pass3d.hpp`, `port/3D/device_tier.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden runs on Linux, level bil, OpenGL and Vulkan, pictures by day and night looked at. `check_shaders.py`: all sound in the
  four configurations. `REG2_3D_CASTERCHECK=1`: no caster wrong once the level is loaded (some 19 million draws, the copies switched off
  and on); while it loads the two walks of a frame can see a model before and after its copies arrive. **Not verified:** Windows, NVIDIA,
  Intel, a real phone, a headset.

**Asked for by the owner:** the copies of turn 1097 on a desktop, for weaker computers.
**Fix.** `REG2_3D_LOD` is `auto` where no tier says otherwise: the first copy starts where its grid is about a pixel (18 cells at 1080 lines and
full scale). A copy's mesh has a number of its own (`LodCode`), by which Vulkan finds its geometry (`SourceMesh`). A thread makes the
copies while the level loads, so a car seen for the first time no longer waits for them (that was open in turn 1097).
**Measured.** Radeon 610M, OpenGL, one street, off / on / off / on in the running game (traffic grows meanwhile), frames a second:

| | day | night |
| --- | --- | --- |
| LOW | 123 / 163 / 110 / 165 | 75 / 98 / 76 / 127 |
| HIGH, what it picks by itself | 50 / 68 / 49 / 59 | 38 / 38 / 35 / 44 |
| Vulkan, FULL | 15.4 / 16.5 / 15.4 / 15.3 | 10.4 / 11.9 / 11.0 / 12.0 |

LOW was run with `auto` in place of its 5 cells. Vulkan FULL is held back by the lighting of each pixel there, not by the models.

## Turn 1099 — a car's interior takes no memory until somebody comes near; open cars keep theirs in the coarse copies

- **Date:** 2026-12-30
- **Area:** renderer, cars
- **Files:** `port/3D/models3d_lod.inl`, `port/3D/models3d_draw.cpp`, `port/3D/device_tier.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden runs on Linux, OpenGL and Vulkan; `check_shaders.py`: all sound; an open car photographed from afar with the copies off
  and on. **Not verified:** a real phone, Windows.

**Asked for by the owner:** no interiors for cars that are far away. They were not drawn already (LOW and MEDIUM: never through shut windows;
HIGH from 10 cells, ULTRA and FULL from 15), but OpenGL gave them memory with the rest of the car.
**Fix.** A mesh gets its OpenGL buffers before its first draw (`MeshVao`): a cabin when it is first seen, and nothing at all where Vulkan draws
the picture. HIGH clears the windows from 6 cells instead of 10, so its cars also take their coarse copy sooner where that is allowed.
**Also fixed.** The coarse copies of turn 1098 left every cabin out, so an open car was hollow from afar. Only one behind glass is left out now.
Bodies went bald in their copies (the skull came through the hair) and lost bare arms: they take half the grid now, what covers a body is
lifted a part of a grid cell (`CoverLift`), and hair and skin are never dropped.
**Measured.** The cabins are 56 MB of the 178 MB of all 83 cars' buffers (0.67 of 2.14 MB a car, worked out from the files). Radeon 610M, HIGH, windows
clear from 10 / 6 / 10 / 6 cells: 63 / 71 / 69 / 69 frames a second by day, 44 / 48 / 47 / 49 by night. On ULTRA 15 against 8 cells made no
difference beyond the traffic's, so it stays at 15.

## Turn 1100 — the models stream faster: read on all cores, coarse copies ready before the first frame, no 80 ms at the first effect

- **Date:** 2026-12-30
- **Area:** renderer, performance
- **Files:** `port/3D/models3d.cpp`, `port/3D/models3d.hpp`, `port/3D/models3d_lod.inl`, `port/3D/models3d_draw.cpp`,
  `port/3D/models3d_draw.hpp`, `port/3D/vk3d.cpp`, `port/3D/frame3d.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden runs on Linux (Radeon 610M and RX 9070 XT, OpenGL and Vulkan), five jumps over the level with every frame logged;
  pictures looked at; `REG2_3D_CASTERCHECK=1`: 0 wrong of 10.4 million draws; Android 16 emulator, four cores. **Not verified:** a real phone,
  Windows, a headset.

**Asked for by the owner:** can the streaming of the models be made faster.
**Cause.** The 154 models were read one after the other, and each was copied twice on the way. The coarse copies were begun by the first frame, on
one thread, and a model took its copies only the second time it was asked for: every far car sent its fine mesh to the card once, for nothing.
Apart from the models, the first effect of a level (a shot, a splash) worked out the pictures of all effects within its frame.
**Fix.** The cores share the files out, a file of the pack is read where it lies, and a model is moved, not copied (`LoadAll`). `PrepareAhead`
starts the coarse copies (up to four threads) and the effects' pictures while the map is baked; `FinishAhead` hands the pictures to the card
before the loading screen goes. `BuildModel` takes the copies at once. Vulkan writes a mesh straight into the card's memory.
**Measured.**

| | before | after |
| --- | --- | --- |
| reading the models, PC | 154 ms | 35 to 60 ms |
| reading the models, emulator with 4 cores | 457 ms (one thread, new code) | 200 ms |
| first frame's meshes, 610M, OpenGL, LOW | 6.5 MB | 1.2 MB |
| meshes of the whole drive, same | 57 MB | 34 MB |
| the same, RX 9070 XT, Vulkan, FULL | 95 MB, 126 ms | 82 MB, 74 ms |
| frame of the first effect | 82 to 84 ms | gone |

**Open.** A jump across the map still sends some 10 MB in one frame (9 ms on Vulkan, FULL). The first frame of a level takes about 105 ms on
Vulkan and 148 ms on the 610M, hardly any of it for the meshes. Most of the loading screen is the map's bake (0.5 to 1.1 s on the PC), whose
largest part is the walls' relief (616 ms of one run).

## Turn 1101 — virtual reality is part of the game: controllers, hands, the steering wheel, car doors, magazines

- **Date:** 2026-12-30
- **Area:** vr, input, renderer, weapons, settings
- **Files:** `port/vr/*`, `port/tests/test_vr.cpp`, `tools/vr/*`, `3rdParty/openxr/`, `port/cmake3d.cmake`, `port/3D/frame3d.cpp`,
  `port/3D/models3d_draw.cpp`, `port/3D/pass3d.cpp`, `port/compat/src/pad.cpp`, `port/renderer/sdl_gl_context.cpp`, `port/src/settings.cpp`,
  `tools/models/propsmith/weapons.py`, `assets/models/weapons/wpn_20..24.glb`
- **Verified:** hidden runs with a pretended headset, the pictures looked at; the pretended runtime behind the real loader: three variants, 0
  errors each, the desktop OpenGL one with Khronos' core validation clean; 10 of 10 ctests; the changed files compile for Windows (syntax only).
  **Not verified:** a real headset or runtime, the comfort, the frame rate in one, a Windows build.

**Asked for by the owner:** finish VR and make it part of the main executable: controls, animations, getting in and out of cars, a wheel turned by
hand, better weapon handling, better hands and fingers. This replaces the decision of 2026-12-29 to leave VR out of the build.
**What there is.** See "Virtual reality" in `REFERENCE-3D.md`: the controls, the four settings, the code and how to test it.
**Found by the pretended runtime.** On Linux the game makes an OpenGL ES context, and a runtime that offers desktop OpenGL only left it on the window.
The game now asks the runtime before it makes its window.
**Also changed.** An effect quad can keep its strength at a wall (`Quad::mSharp`): the soft particles faded the aim dot out completely.
**Open.** Tuning in a headset; the lens is drawn symmetric, which wastes pixels; no HUD on the wrist, no slide to pull, no left-handed layout; the 18 vehicles
without a cockpit have no wheel to hold; a faint seam on the bare right forearm (an older fault of the model).

## Turn 1102 — the pedestrians and the hero get a man's proportions, better clothes and a smooth mannequin

- **Date:** 2026-12-30
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `tools/models/pedpose.py`, `tools/models/pedholds.py`, `tools/atlas/detail_textures.py`,
  `port/3D/models3d_draw.cpp`, `assets/models/peds/*.glb`, `assets/atlases/ped_cloth.rgba`, `ped_denim.rgba`, `ped_knit.rgba`
- **Verified:** hidden runs, the pictures looked at: 20 looks on the three bodies, 5 looks in 16 poses (walk, run, seven armed holds, smoking,
  punch, jump, lying, driving, riding) on OpenGL, 3 looks in 11 poses on Vulkan; 159 models, 0 failed; `pedclips.py --check` worst 1.3 px;
  `pedholds.py`: guns and hands where they were, launcher in the trunk 9.8 -> 3.4 mm when aiming.

**Asked for by the owner:** realistic models of the pedestrians and the player that keep their style, better clothes, and a plain silhouette for
the naked look.
**Changed.** See "The figure" in `models-kb/06-peds.md`: narrower shoulders that slope, a slimmer trunk, arms and legs closer. The clothes have
deeper folds, smaller collars, quieter seams, a denim and a knit texture. The mannequin is one smooth body without anatomy. Looks, colours
and outfits are the same as before. The arm holds were solved again, so every gun is where it was.
**Fixed on the way.** The Krishna parka's hem let the trousers through; the new shoulder map had a 3 mm step at the sleeve seams.
**Open.** Some thread lines (hems, the hoodie's yoke) still look dashed from a distance.

## Turn 1103 — the undressed look is a man in trunks, not a shop dummy

- **Date:** 2026-12-30
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `tools/models/pedpose.py`, `tools/models/modelsheet.py`, `port/3D/models3d_draw.cpp`,
  `port/3D/models3d_draw.hpp`, `port/3D/frame3d.cpp`, `port/3D/ped_looks.hpp`, `assets/models/peds/*.glb`
- **Verified:** hidden runs, the pictures looked at: two bodies from five sides, and the poses of turn 1102 on OpenGL and Vulkan.

**Asked for by the owner:** the look should be a human being, without details if need be, but not a typical mannequin.
**Changed.** Remap 26 has a skin colour, a face, hair and a beard like everybody else, a body with muscles, and short dark trunks. See "The
undressed body" in `models-kb/06-peds.md`. The four face materials of the dummy are gone.

## Turn 1104 — VR: one gun in the holster, solid hands, things to touch, a settings page, the Quest 3's controls

- **Date:** 2026-12-30
- **Area:** vr, input, weapons, settings, renderer
- **Files:** `port/vr/*`, `port/tests/test_vr.cpp`, `tools/vr/mock_runtime.cpp`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.*`,
  `port/src/settings.*`, `menu.cpp`, `menu_modern.inl`, `pad_layout.cpp`, `weapon_wheel.cpp`, `port/resources/translations/*_ui.txt`
- **Verified:** ctest 10 of 10; hidden runs with a pretended headset, the pictures looked at; the pretended OpenXR runtime with Khronos' validation
  layer on OpenGL and without the Touch Plus profile on OpenGL ES: 1,788 frames with eyes each, 0 errors; Windows syntax check of the changed files.
  **Not tried on a real headset.**

**Asked for by the owner:** more interaction with the world, right collisions, the gun from the weapon wheel in the holster instead of all of them on
the body, drawn and put away at any time, more settings, controls planned on the Quest 3's controllers.
**Added.** See "Virtual reality" in `REFERENCE-3D.md`. One gun on the back or at the hip; hands, barrels and the head stop at walls, cars, props and
people; pickups and ringing phones taken by hand; radio and handbrake by hand; the player's own steps walk the character; an OPTIONS page VIRTUAL
REALITY with 18 rows; GAMEPAD LAYOUT shows the headset's controllers.
**Measured.** A blow at a pedestrian 0.9 m away costs him 20 health and knocks him down; from 1.7 m it misses. A walk into a wall by the player's own
steps leaves 0.03 cells of slide.
**Fixed on the way.** Cars and people turned to glass close to the head (the chase camera's fade, now off in a headset). A hand coming back from
the holster struck a blow. `far` is a macro in the Windows headers.
**Open.** Tuning in a real headset (hand and holster places, reach, comfort), 90 frames a second, a full left-handed mirror.

## Turn 1105 — VR: blows only knock down, vehicle weapons follow the look, the tank is seen from its hatch

- **Date:** 2026-12-30
- **Area:** vr, weapons, vehicles, renderer
- **Files:** `port/patches/Ped.cpp.patch`, `port/vr/vr_play.*`, `port/3D/frame3d.*`, `port/3D/models3d_draw.cpp`, `port/src/twin_stick.*`
- **Verified:** ctest 10 of 10; hidden runs with a pretended headset and without one, on OpenGL and Vulkan, the pictures looked at: tank, fire truck,
  gun jeep, machine guns, mines, oil, bomb. **Not tried on a real headset.**

**Asked for by the owner:** a blow should not take health, only knock down; check and support shooting from vehicles (tank turret, fire truck water,
changing the car's weapons); look at the tank's view in first person and VR.
**Changed.** In the headset a blow leaves the pedestrian's health alone; he falls and gets up. The original's rule stays without a headset. The turret,
the water and the jeep's gun follow the look; before, they stayed where the car pointed. The first-person view works in the tank, from the
turret's hatch. The right grip fires there too. Each shot is felt in the hands. A crosshair in vehicles without a headset.
**Measured.** Health 100 before and after a blow, state lying, then walking. The stick goes round no weapon, oil 16, mines 17, machine guns 18. The bomb's
ammunition goes from 50 to 40 with one press.
**Fixed on the way.** The windscreen wrote depth and hid water, tracers and flames from the driver. Looking down in a car showed into the open neck of
the player's own body; he sits 0.045 cells further back in the headset now.
**Open.** The vehicle controls on a real headset. The fire truck's flamethrower was not tried by itself.

## Turn 1106 — the tank has a room inside, with windows on the street, to drive and aim from

- **Date:** 2026-12-30
- **Area:** models, vehicles, vr, renderer
- **Files:** `tools/models/carsmith/turret.py` (new), `build.py`, `core.py`, `cabincheck.py`, `assets/models/cars/car_054.glb`, `port/3D/frame3d.cpp`,
  `port/3D/models3d.*`, `port/3D/models3d_draw.cpp`, `port/vr/vr_play.*`
- **Verified:** ctest 11 of 11; the pretended OpenXR runtime 1,788 frames, 0 errors; hidden runs with a pretended headset and without one, on OpenGL,
  Vulkan and the phones' plain shaders, the pictures looked at; `cabincheck.py 54` flags nothing. **Not tried on a real headset.**

**Asked for by the owner:** a better tank: a modelled inside and a window on the street, and aiming in first person as well as in VR.
**Added.** A cupola with six windows (the front one 78 degrees), instruments, wheel, pedals, seat, shells, wireless, hatch. See "The tank's room" in
`REFERENCE-3D.md`. In the headset the right hand takes the gunner's handle and its trigger fires; the wheel is turned by hand, as in the cars.
**Changed.** The view is no longer from an open hatch (`NoteHatchEye` is gone), and the bare right grip no longer fires.
**Measured.** At the handle one pull costs one shell and the tank stands still; both hands on the wheel and the gas: it drives and turns. The model has 43,089
triangles (15,512 before); the room's are drawn only from inside.
**Open.** Reach and comfort in a real headset. Looking down over a shoulder in VR shows the body's open collar.

## Turn 1107 — people with faces and necks, bodies that fall by their own weight, both hands on every gun

- **Date:** 2026-12-30
- **Area:** peds, weapons, vr, renderer
- **Files:** `port/3D/ped_physics.*` (new), `port/tests/test_ped_physics.cpp` (new), `port/3D/models3d_draw.*`, `port/3D/frame3d.cpp`,
  `port/3D/shader/models.frag.glsl`, `port/vr/vr_play.cpp`, `tools/models/blender/build_ped.py`, `tools/models/pedpose.py`, `assets/models/peds/*.glb`
- **Verified:** ctest 11 of 11; `check_shaders.py` all sound; `pedclips.py --check` worst 1.3 px; hidden games on OpenGL and Vulkan and with a pretended
  headset, the pictures looked at. **Not tried on a real headset or phone.**

**Asked for by the owner:** better models than turn 1102's, better faces and necks, a rebuilt, physical skeleton, better animation, and weapons held properly
in third person, first person and VR.
**Models.** Faces, ears, lids and heads cut again; a neck with its muscles; blood under the skin. See 06-peds.md, 2d.
**Skeleton.** The 57 bones stay; springs, feet that find the ground, a hand that finds the gun and a real fall are laid over the old poses. See "The bodies'
physics" in `REFERENCE-3D.md`. A standing body now shifts its weight from leg to leg.
**Fixed.** The left hand passed the pistol's grip and lay on the right wrist, which only the first-person view showed.
**Measured.** 5.92 ms of processor time a frame without the physics, 5.95 ms with it, on a quiet street; a crowd was not measured.
**Open.** Feet on a slope were checked by the unit test only, not looked at in the game. The holds and the pistol's two-handed grip want trying in a real headset.

## Turn 1108 — RAGDOLL and BODY PHYSICS in the settings

- **Date:** 2026-12-30
- **Area:** frontend, peds
- **Files:** `port/src/settings.*`, `port/3D/frame3d.cpp`, `port/resources/translations/*_ui.txt`
- **Verified:** `ui_translations.py check` 0 problems; ctest 11 of 11; hidden games: the page in English, Polish and Russian, BODY PHYSICS turned off there and
  found in the registry, a death with RAGDOLL on and off.

**Asked for by the owner:** the switches of turn 1107 in the game's menu. They are the PEOPLE group of the EFFECTS page, on by default, in every language, and act
at once. The environment switches stay for tests.

## Turn 1109 — VR: it starts by itself, a HUD on the wrists, a menu of its own, reloads that work, straight arms

- **Date:** 2026-12-30
- **Area:** vr, frontend, hud, weapons
- **Files:** `port/vr/vr_detect.cpp`, `vr_menu.*`, `vr_wrist.inl`, `vr_arm.hpp` (new), `port/vr/vr_play.*`, `vr_logic.*`, `xr_session.*`, `port/src/hud_sa.*`,
  `minimap.*`, `pause_menu.cpp`, `pad_layout.cpp`, `settings.cpp`, `menu.cpp`, `port/compat/src/mouse.cpp`, `port/3D/frame3d.cpp`, `models3d_draw.*`,
  `tools/models/propsmith/*`, `assets/models/weapons/wpn_31/32/39.glb`, `port/resources/translations/*_ui.txt`
- **Verified:** ctest 11 of 11; the mock OpenXR runtime (desktop GL, no Touch Plus, OpenGL ES, and in the game with both eyes) 0 errors; hidden games with a pretended
  headset, the pictures looked at: a whole reload, the panels on foot, in a car and in the tank, every page of the menu, the main menu, Polish; the detection for a
  WiVRn service, a parent process and a plain start; OPTIONS on the desktop has no VR page; `ui_translations.py check` 0 problems; the changed files compile
  for Windows (syntax only). **These changes were not tried in a real headset.**

**Asked for by the owner**, who plays on a Quest 3: the magazine could not be taken out, so the gun could not be reloaded or fired; other controls; the HUD on the wrists; the arms were
bent; VR by itself when the game is started from the headset, with no switch and no VR settings on the desktop; a menu for VR.
**Magazines.** The belt was a small place that turned with the head, and only a full pull freed the magazine. Now B or the trigger of an empty gun drops it, the belt
is anywhere round the hips, and a second B loads by itself.
**Controls.** On foot A jumps, B reloads, X draws and puts away, Y gets in; the right stick's click opens the wheel. In a car A fires, B is the handbrake, the right
stick's click is the horn. The table is in `REFERENCE-3D.md`, "Virtual reality", with the panels, the menu and the detection.
**Fixed on the way.** The player's own car kept its seat view only while the game's camera had it in sight.
**Open.** The panels' place and size, the belt and the elbows want trying in the headset.

## Turn 1110 — VR: the HUD on the wrists without frames

- **Date:** 2026-12-30
- **Area:** vr, hud
- **Files:** `port/vr/vr_wrist.inl`, `port/vr/vr_play.*`, `port/vr/xr_session.cpp`, `port/src/minimap.cpp`
- **Verified:** ctest 11 of 11; the mock OpenXR runtime 0 errors; hidden games with a pretended headset, the pictures looked at: empty hands, a longer look at either wrist, a gun
  and a whole reload, wanted heads, armour, little health, power-ups, a car and the tank; the changed files compile for Windows (syntax only). **Not tried in a real headset.**

**Asked for by the owner:** the framed panels of turn 1109 would look bad; the HUD should be part of the scene and come up by itself.
**Now** the left wrist wears the radar as a watch, with health and armour as arcs; the right one shows the gun's magazine as an arc, or the speed. What is not needed is
not there: it comes out when it changes, or after half a second's look. See "The HUD on the wrists" in `REFERENCE-3D.md`.
**Open.** The size, and how the dials sit on the arm, want trying in the headset. They are layers of their own, so a hand held in front of one does not hide it.

## Turn 1111 — VR: hands that close round what they hold, eyes that go up with a jump, no stripe at a shot

- **Date:** 2026-12-30
- **Area:** vr, weapons, renderer, hud
- **Files:** `port/vr/hand_fit.hpp` (new), `port/vr/vr_play.cpp`, `vr_logic.cpp`, `port/3D/models3d_draw.*`, `port/3D/frame3d.cpp`, `port/3D/shader/models.vert.glsl`,
  `models_sprite.vert.glsl`, `port/src/weapon_wheel.*`, `port/src/gun_fx.cpp`, `port/tests/test_vr.cpp`
- **Verified:** ctest 11 of 11 (`TestGrasp` is new); `check_shaders.py` all sound; the mock OpenXR runtime (desktop GL, no Touch Plus, OpenGL ES) 0 errors; the changed files
  compile for Windows (syntax only); hidden games with a pretended headset, the pictures looked at: weapons 0 to 10 in the hand from four sides, the left hand under the long
  guns, the five magazines and three reloads, the steering wheel of two cars and of the tank, the gunner's handle, a jump and a jump over a car, the holstered gun, the weapon wheel
  after every weapon was given. **Not tried in a real headset.**

**Asked for by the owner**, who plays on a Quest 3: guns, magazines and the wheel slid out of the hands; the body went through the head in a jump; the pattern on a gun swam with
the view; a stripe came up when shooting with the head tilted; the weapon wheel had letters in it.
**Hands.** The shape of the hand and of the thing are now measured from the models, and the fingers are closed joint by joint until they touch. See "What a hand holds" in
`REFERENCE-3D.md`. In the player's own hands the guns are drawn at 70 to 92 % of their size.
**Fixed.** The eyes rise with the jump, and the pose hangs from the neck, so the chest stays under them. The gun's grain is laid on the gun and not on the world. The stripe was the
game's flat bullet card seen from its edge, and the ejected cases were 16 cm long and flew past the face. Weapons 11 to 14 and those from 23 up are car weapons or were cut from
the game: the wheel and the stick pass over them.
**Found on the way.** While the game's own camera was still on its way to the player, his body joined the frame after his hands had been placed, and they stayed at his sides. In the
tank the hand at the gunner's handle also took the brake, and the wheel was lost.
**Measured.** Fitting a gun takes about 15 to 20 ms, once for each gun when it is first drawn (37 to 50 ms before the search was cut).
**Open.** The guns' sizes and the angle of the grip against the controller want trying in the headset.

## Turn 1112 — a handbrake lever in every cabin, pulled by hand in VR

- **Date:** 2026-12-30
- **Area:** cars, vr, renderer
- **Files:** `tools/models/carsmith/interior.py`, `turret.py`, `assets/models/cars/*.glb`, `port/3D/models3d.*`, `models3d_draw.*`, `frame3d.cpp`,
  `port/vr/vr_logic.*`, `vr_play.*`, `port/tests/test_vr.cpp`
- **Verified:** ctest 11 of 11 (`TestBrake` is new); `cabincheck.py` 0 flagged, as before; all 66 vehicles with a cabin have the lever, and nothing is nearer than 3.6 cm to its
  upper half, let go or pulled; hidden games with a pretended headset, 8 vehicles (0, 5, 11, 12, 36, 41, 46, 54): taken, pulled, let go, and pulled while the
  left hand turns the wheel (not in the tank); Vulkan without a headset. **Not tried in a real headset.**

**Asked for by the owner:** levers for the handbrake in the vehicles' interiors, for VR above all.
**Before** there was a small still stick beside the gear lever, none in cars with the gear lever on the column and none in the tank, and in VR any grip low between the seats was the brake.
**Now** see "The handbrake moves" in `models-kb/14-carsmith.md` and "Cars" in `REFERENCE-3D.md`.
**Fixed on the way.** Holding the brake took the other hand off the steering wheel, so a handbrake turn could not be steered by hand.
**Open.** In low sports cars the grip lies level with the eyes, beside the hip: whether that is comfortable wants trying in the headset.

## Turn 1113 — VR: the gun lies in the palm, everything on the left wrist, the intro and the credits in the headset

- **Date:** 2026-12-30
- **Area:** vr, weapons, hud, movies
- **Files:** `port/vr/hand_fit.hpp`, `vr_play.*`, `vr_menu.*`, `vr_wrist.inl`, `xr_session.*`, `port/3D/models3d_draw.cpp`, `frame3d.cpp`, `port/src/hud_sa.*`, `pause_menu.cpp`,
  `frontend_page.cpp`, `settings.cpp`, `port/renderer/gl_renderer.*`, `port/compat/src/video_port.cpp`, `bink.cpp`, `port/tests/test_vr.cpp`, translations
- **Verified:** ctest all passed; `check_shaders.py` all sound; translations 0 problems; the mock OpenXR runtime (desktop GL, no Touch Plus, OpenGL ES, and one start with the
  intro) 0 errors; the changed files compile for Windows (syntax only); hidden games with a pretended headset, the pictures looked at: weapons 0, 1, 2, 3, 6, 8, 9 and 10 from the
  player's eyes and five sides, a pistol in both hands, the support hand, a magazine, two pistols, the left wrist with and without a wanted level, the pause, the intro, the
  credits; the intro ended by the trigger, the game by the left trigger in the credits. **Not tried in a real headset.**

**Asked for by the owner**, who played turn 1111 on a Quest 3: the gun still did not fit the hand; the HUD should tell more (wanted level, gangs' respect, cash) and show the sprite
of what is looked at beside the map; the intro and the outro should be visible and clickable.
**The hold.** The gun lay turned the wrong way in the palm: the hand was beside the grip, not behind it, and the thumb stayed on the fingers' side. It now lies the other way
across the palm, and the thumb crosses the grip's back to its far side.
**The HUD.** What came out only on a change or a long look is now always on the left wrist, with the card of the aimed sprite; the pause has a strip with the same.
**The intro.** A movie's frames went to the window only, and the headset got no frame at all while one played. The trigger did not end the credits either: over a page the beam is
the mouse, and the credits know only keys.
**Open.** The angle of the grip against the controller and the size of the wrist's lower rows want trying in the headset.

## Turn 1114 — the peds' shading: no stripes, no seam at the wrist, no lines along the arms and before the ears

- **Date:** 2026-12-30
- **Area:** peds, vr, renderer
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `ped_158.glb`, `ped_316.glb`, `port/3D/models3d_draw.cpp`
- **Verified:** ctest 11 of 11; in the built peds no point of the arms or the faces has two normals (over 5 degrees apart) or two shades, where the arm had 36 and the faces 52 to 199;
  hidden VR games at noon, dusk and night (the hero's arms, a pistol in the hand, a pedestrian with four faces); without a headset four looks in OpenGL and in Vulkan and
  four cars. **Not tried in a real headset.**

**Reported by the owner:** the models' shading is wrong, most of all in VR.
**Causes.** The baked shade counted the trunk and the thigh as standing over the arm, as they do only in the rest pose: brown stripes down the inner arms. The hero's bare arm was
not read as skin while the hand was: a hard seam at the wrist. Blender split the normals where two materials share an edge: a line along the whole forearm. The faces
after the first were cut in two between vertices and their copies: a line before the ears.
**Now** see "Baked shade" and the two rules after it in `models-kb/06-peds.md`.
**Open.** The rear lamps of cars 22 to 27 and 30 have normals against their faces on a fifth to a quarter of their area; nothing was seen of it in the pictures. At the hero's
armpit a little skin shows through the gilet when the arms are lifted, as before.

## Turn 1115 — VR: grenades and bottles are thrown with the arm

- **Date:** 2026-12-30
- **Area:** vr, weapons, input
- **Files:** `port/vr/vr_logic.*`, `port/vr/vr_play.*`, `port/vr/vr_wrist.inl`, `port/patches/Weapon.cpp.patch`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.*`, `port/src/pad_layout.cpp`, `port/src/settings.cpp`, `port/tests/test_vr.cpp`
- **Verified:** ctest 11 of 11; hidden games with pretended hands: thrown by the trigger and by the grip, lobbed, kept after a slow release, thrown at a wall, GRIP on HOLD; a throw of
  10.8 m/s went 9.5 m and hopped once. Linux, Windows and Android built. **Not tried in a real headset.**

**Reported by the owner:** throwing in VR is odd, and it is not clear how to throw at all.
**Causes.** The hand gave only the direction. How far it went was the time the trigger was held, a grenade held for 3.2 s went off in the hand, it left from over the head and not from
the hand, and nothing in the game said any of this.
**Now** the grenade is held by the trigger or the grip and flies as the arm swung when it is let go; see "Throwing" in `REFERENCE-3D.md`. A hint says how.
**Open.** The gain (`Throwing::kGain`) and the least speed want trying in the headset.

## Turn 1116 — VR: a round red for wounds, WASTED and BUSTED in the full view, calmer steering, straight wrists

- **Date:** 2026-12-30
- **Area:** vr, input, models, hud
- **Files:** `port/vr/xr_session.*`, `port/vr/vr_play.*`, `port/vr/vr_logic.*`, `port/vr/vr_arm.hpp`, `port/vr/hand_fit.hpp`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.*`, `port/src/hud_sa.cpp`, `port/src/settings.*`,
  `port/tests/test_vr.cpp`, `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `ped_158.glb`, `ped_316.glb`
- **Verified:** ctest 11 of 11, shaders, translations, the pretended OpenXR runtime with 0 errors; pictures of hidden games: eight guns, two hands, reload, two pistols, the steering wheel, WASTED on foot
  and in a car, BUSTED, GAME OVER. **Not tried in a real headset.** The tints on Vulkan were not seen in a picture.

**Reported by the owner:** the red after a hit is a square in the view; the hand with a gun is bent, its fingers lie oddly and there are black stripes under the wrists; WASTED and BUSTED should be in
full VR; steering by hand throws the car from side to side.
**Causes.** The red was drawn on the HUD's rectangle. The elbow hung where the arm's bones had their own length, which bent the wrist by more than 50 degrees. The fingers closed all at once and stopped
with their tips on the grip's front. One stripe was the strap of the hero's watch; the other a strip of skin turned inside out, because `_wrist_skin` joined two points of the rim in the wrong
order. A death left the first-person view, and with it the headset's. `Drive` gave at least 0.6 of the steering for any turn of the wheel: at 10 degrees of it the car turned by 102 in 1.3 s.
**Now** see "Virtual reality" in `REFERENCE-3D.md`. The same 10 degrees keep the car straight, 30 turn it by 18, 60 by 40 and 100 by 73 (ORIGINAL handling; MODERN 60: 67, 100: 141).
**Open.** The three models were corrected in place; Blender's build with the corrected script was not run. The steering's powers want trying in the headset.

## Turn 1117 — The muzzle flash stays at the gun of a running shooter (GitHub #66)

- **Date:** 2026-12-30
- **Area:** effects
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/models3d_draw.hpp`, `port/3D/frame3d.cpp`, `port/src/particles.cpp`,
  `port/src/particles.hpp`, `port/src/gun_fx.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden runs, side-stepping and firing: SMG on Vulkan (60 and 20 fps, and 30 fps in first person) and on OpenGL
  (30 fps), old and new build compared on OpenGL; the flamethrower on OpenGL; the paired pistols by the log only. **Not verified:**
  the reporter's machine; a headset. The issue's other half, the speed of MODERN LIGHTING, is turn 1118.

**Problem.** Firing while side-stepping, the flash hung in the air beside the shooter, the farther the lower the frame rate.
**Cause.** A flash is placed before the bodies of the frame are posed, so `PedMuzzle` answered with the gun of the frame before: 0.04
cells behind on average at 60 fps, 0.10 at 20, up to 0.31.
**Fix.** The effect quad remembers whose gun it belongs to (`SetLastEffectMuzzle`) and `DrawEffects` puts it at the muzzle as posed in
this frame. The barrel's smoke and the flamethrower's stream, which take the muzzle earlier, move it along with the body
(`pBodyNow`).

## Turn 1118 — Integrated GPUs: HIGH at most, a cheaper night, quality that comes down sooner (GitHub #66)

- **Date:** 2026-12-30
- **Area:** renderer
- **Files:** `port/3D/gpu_name.hpp` (new), `port/3D/device_tier.cpp`, `port/3D/device_tier.hpp`, `port/3D/frame3d.cpp`,
  `port/3D/pass3d.cpp`, `port/3D/models3d_lod.inl`, `port/3D/models3d_draw.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden runs on an integrated Radeon 610M at 1080p, clear sky, and a first start on an RX 9070 XT (still FULL on
  VULKAN). 27 GPU names through `PortGpuName::Integrated`. **Not verified:** Intel (the reporter has an Iris Xe), Windows, Android;
  the relief given back after 20 calm seconds was not seen in a run.

**Problem.** MODERN LIGHTING was slow on a GPU inside the processor: a stored ULTRA or FULL stayed there, and the frame-time controller
only shrank the picture.
**Fix.** AUTO gives such a GPU HIGH at most, a stored higher tier included. HIGH has fewer dynamic lights, sky and fog steps and near
shadow updates. Two slow seconds bring the relief (`UpdateRelief`) on any tier; 15 slow seconds instead of 30 make the next desktop
start a tier lower.
**Measured (610M).** Stored ULTRA, controller on, two runs each: night 29 and 32 fps before (VULKAN, scale at its floor), 38 and 52 after
(OPENGL, which AUTO picks up to HIGH); day 47 before, 57 and 84 after. The new HIGH values alone at scale 0.75, three alternating pairs at
night: OPENGL 40.6 to 43.6 fps on average, VULKAN 31.3 both. Most of the gain is the tier and the renderer that comes with it.
**Known limit.** A RENDERER already saved as VULKAN stays: on the 610M it costs about a quarter of the frames of OPENGL at HIGH.

## Turn 1119 — the headset: the picture of a thing hangs over it, and the people answer the hands

- **Date:** 2026-12-30
- **Area:** vr, peds
- **Files:** `port/vr/{vr_people,vr_play,vr_logic,xr_session}.*`, `port/vr/vr_wrist.inl`, `port/3D/{frame3d,models3d_draw}.cpp`, `port/3D/ped_physics.hpp`, `port/patches/Ped.cpp.patch`, `port/src/settings.*`,
  `port/resources/translations/*_ui.txt`, `port/tests/test_vr.cpp`, `port/cmake3d.cmake`
- **Verified:** ctest 11 of 11; hidden games with a pretended headset, pictures looked at: gun (hands up, turns from 64 to 782 of 1440 with 783 wanted, runs), wave, push, blow from the front and from behind, the picture over a parked car and on the wrist; the wave and blow runs on the address and undefined-behaviour build 0 reports. Not tried: a real headset.

**Asked for by the owner:** the sprite of the thing looked at does not feel natural; better interaction with the people; whatever else is worth adding.
**The picture.** The card on the wrist stood still while the wrist was seen, kept an old thing for 8 s and needed the exact middle of the view. Now the sprite comes up over the car or the pickup itself, and the choice
allows for eyes that are a little beside the thing. LOOKED-AT PICTURE chooses:
on the wrist, where the card is live now (the default, by the owner's wish), at the thing, or off.
**The people.** A blow strikes whom the fist meets and he falls that way; a hand pushes; a gun held at a passer-by stops him with his hands up; a wave is waved back; a look is returned. See REFERENCE-3D, *The people in the street*.
**Found on the way.** The strike took the hand's speed at the blow, when it has already stopped: it is the greatest of the last 0.15 s now. The list of bodies was empty at the time the hands are placed: the last frame's is used.
**Open.** All times and distances were set without a headset and wait for the owner's trial.

## Turn 1120 — every car straightened and given a facelift after the official renders

- **Date:** 2026-12-30
- **Area:** cars
- **Files:** `tools/models/carsmith/{styles,hull,belly,footprint,core,parts,details,car,decals,slim}.py`, `assets/models/cars`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** all 83 cars: `carcheck.py` 0 flagged, `cabincheck.py` 0 flagged, `pixelcheck.py` 1228 missing and 1248 extra of 216,463 (1080 and 1198 before); `check_shaders.py` sound; the pack 0 damaged; 12 cars looked at in the hidden Vulkan game by day, two at night (lamps unlit)

**Asked for by the owner:** straighten the crumpled roofs and bonnets, and give all cars one retro-futuristic look between the sprites and the renders, keeping the forties to sixties.
**Straightened.** The curves of bonnet, wings and boot are smoothed along the car, the roof is bent as one sheet. The larger fault was elsewhere: `belly.ease`, which presses a finished car onto its picture, folded bumpers and headlamps at the
corners. It gives way gradually now, and lamps are moved whole. Bumpers have real round corners. Markings shine like the panel under them.
**Facelift.** Larger headlamps in deep chrome barrels standing on the wings; heavier bumpers with posts and a rail, bullets or blocks; thicker grilles; a pressed spine on the bonnet; round jet tail lamps; portholes, small fins and vaned wheel
covers on the fifties; full discs on bubbles and streamliners, spats on 1, 31, 42 and 71; side exhausts on 13, 48, 49 and 62.
**Kept.** Outline, colours, lamp places and roof markings are the sprite's.
**The two Bugs.** The Big Bug (38) stood 0.448 high among saloons of 0.34 to 0.39: now 0.385, on the same balloon tyres, with a taller windscreen pane (95 % of the driver's view, 65 % before). The Bug (8) went from 0.399 to 0.369.
**Cost.** 148 more sprite pixels uncovered, at the corners of noses that the hull rounds more than the picture.

## Turn 1121 — the headset: no numbers in the pause menu, the gangs' respect in steps

- **Date:** 2026-12-30
- **Area:** vr, frontend
- **Files:** `port/vr/vr_menu.*`, `port/vr/vr_wrist.inl`, `port/src/{hud_sa.hpp,pause_menu.cpp}`, `port/3D/frame3d.cpp`
- **Verified:** hidden game with a pretended headset, pictures looked at: the pause page, the wrist at respect 0/0/0, 30/-50/100 and -100/70/-10, the right wrist's row; ctest 11 of 11. Not tried: a real headset.

**Asked for by the owner:** take the HUD's numbers out of the pause menu, as the wrist has them all; make the levels of respect easier to read.
**The pause.** The strip under the tiles is gone (`DrawStatus`), and the tiles take its room.
**The respect.** A thin ring round a small sign was hard to read. Now each sign is larger and has five steps of 20 points beside it: green and rising for liking, red and falling for hatred, the last one filled in part.

## Turn 1122 — the official renders again: helmets with goggles, halos of the headlamps, five cars, walnut grips, two builds

(Made before turn 1119, as 1117; that number was given twice.)

- **Date:** 2026-12-30
- **Area:** cars, peds, weapons, renderer
- **Files:** `port/3D/models3d_draw.*`, `port/3D/models3d.*`, `port/3D/frame3d.cpp`, `port/3D/ped_looks.hpp`, `tools/models/blender/build_ped.py`, `tools/models/pedpose.py`, `tools/models/modelsheet.py`,
  `tools/models/carsmith/{styles,car,decals,extras}.py`, `tools/models/propsmith/weapons.py`, `tools/atlas/weapon_textures.py`, `assets/models/{cars,peds,weapons}`, `assets/atlases/wpn_{wood,grip_check}.rgba`
- **Verified:** ctest 11 of 11; `carcheck.py` 5 cars, 0 flagged; `pixelcheck.py` over the five cars 51 pixels missing and 76 extra of 9709 (49 and 76 before); pictures of hidden games: police, SWAT, army, four gangs, armed and unarmed, a night street on OpenGL and Vulkan. `check_shaders.py` sound on both renderers. A redneck at the wheel was not looked at.

**Asked for by the owner:** compare the game with the official art once more and take over what is missing, as a compromise between the sprites and the renders.
**The rule.** What the sprite shows from above stays the sprite's: colours, outline, the lamps' places. The sides, the front and the small parts come from the renders.
**Cars.** Cop Car 12: a domed siren with four pods and a chrome bumper. 35: the twin grille and a badge on the nose. Taxi 51: the checker along the sides and a larger sign. 53: a wide mouth, a split bumper, oval lamps.
70: a tall grille, the Z mascot, lamps on stands.
**Police.** The helmet has ear and nape shells, a peak and a round dome; the goggles are two framed lenses on a strap. They had lost their amber: slot 9 was filled with the shoes' colour. SWAT gloves cover the fingers.
**Headlamps.** `AddLampGlows` draws an additive halo at every lit lamp that looks towards the camera, on both renderers (Vulkan has no bloom pass, so its lamps had none). It follows the BLOOM option;
`REG2_3D_LAMPGLOW=<scale>` changes its strength, 0 turns it off. The quads are `sharp`: the particles' soft edge put them out over the car's own bodywork.
**Weapons.** Walnut grips and pump; the shapes and the steel are as they were.
**Builds.** `WidenTrunk` widens the trunk's bones of two looks: a belly for the rednecks, a massive trunk for the Krishnas. Arms, hands and guns stay where the pose puts them. The Z-Men all have the square face (`Look::mFace`).
**Also.** The three ped models are now a full Blender build with the corrected `_wrist_skin` (open in turn 1116), thinned once by `pedslim.py`.
**Not taken over,** because the sprites say otherwise: olive steel, the army's camouflage, the Russians' brown trousers, shirtless Yakuza, a more violet sky.
**Open.** `obj_10`, `obj_138`, `obj_183` and `obj_215` differ from what `propsmith` builds, also before this turn. One hidden game stopped once with `amdgpu: command stream overflowed` while four ran at a time; it did not come back.

## Turn 1123 — an audit of the code: a freed grenade, the count of prepared sheets, warnings, sanitizers, tests before a push

(Made before turn 1119, as 1118; that number was given twice.)

- **Date:** 2026-12-30
- **Area:** build, vr, renderer
- **Files:** `port/vr/vr_play.*`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.cpp`, `port/3D/vk3d.cpp`, `port/CMakeLists.txt`, `port/compat/src/pad.cpp`, `port/src/{menu,pause_menu,weapon_wheel}.cpp`,
  `port/net/core/bitstream.cpp`, `port/net/engine/sound_pool.cpp`, `port/net/eval/neteval.cpp`, `port/net/tests/{test_encoder,test_transport}.cpp`, `tools/repo/git-hooks/{pre-push,post-commit}`
- **Verified:** ctest 11 of 11 on a Release and on an address + undefined-behaviour build; hidden tours on OpenGL and Vulkan 0 reports; thread sanitizer 0 races (sound off); the Windows program links. Not tried: a real headset, a live network game, sound.

**Asked for by the owner:** look for what can still be mended or made faster, without touching the original's gameplay.
**A freed grenade.** With the headset, a level left while a thrown grenade was in the air kept a pointer to it, and the next level read freed memory (`vr_play.cpp`, reproduced under the address sanitizer).
`PortVRPlay::ResetLevel` now forgets the flights and the half-done throw; `ResetLevel` of the 3D view calls it. The same scenario gives 0 reports.
**Prepared sheets.** A sheet dropped with its model stayed in the byte count and in the order list, so the store thought itself fuller than it was. `DropPreparedSheets` does both. Found by reading; the effect was not measured.
**Warnings.** `REG2_WARN_PORT` (on) shows clang's warnings for the port's own files, never for `Source/`; the ones it printed are gone (wrong log formats, dead variables). `REG2_SANITIZE=address|thread` makes a sanitizer build.
**Pushes.** `pre-push` runs the tests on the commit that is sent (about 18 s, `REG2_NO_PUSH_TESTS=1` skips it); a failed background push is now written to `.git/push-failed.log` and shown. `test_transport` takes the next free port when another run holds its own.
**Windows.** `AddLampGlows` (turn 1122) had a variable named `far`, a macro there, and did not compile.
**Measured, left alone.** The CPU's share of the 3D passes is 0.6 to 2.7 ms of a 6.95 ms frame; about 2000 `getenv` calls a frame cost 0.05 ms; memory is level after 50 s.
**Open.** The repository grows with every rebuilt model (Git LFS would rewrite the history: the owner's decision). The largest functions are worth splitting when they are next worked on.

## Turn 1124 — the headset: views from behind and from above, pause on X, the door's handle, ramps; lamp shadows that stay still

- **Date:** 2026-12-31
- **Area:** vr, renderer, menu
- **Files:** `port/vr/{vr_play,xr_session}.*`, `port/vr/vr_wrist.inl`, `port/3D/{frame3d,pass3d}.*`, `port/3D/shader/{core,gather,models.frag}.glsl`, `port/src/{settings,pad_layout}.*`, `port/resources/translations/*_ui.txt`
- **Verified:** ctest 11 of 11, shaders on OpenGL and Vulkan, translations 0 problems, the pretended runtime 0 errors; pictures of every view, of the door, the tank from above and the tables with the pretended headset (OpenGL);
  night drives compared frame by frame on both renderers on a window. Not tried: a real headset.

**Asked for by the owner:** the top-down and the third-person view in full VR without touching things, with controls that fit the Quest 3; a pause that SteamVR does not take; getting out by the inside handle; the gangs' signs
and bars like the usual HUD's, simpler; the camera that went into the roof on ramps; light and flickering shadows on both renderers.
**Now** see "Virtual reality" and "Lamp shadows that stay still" in `REFERENCE-3D.md`.
**The flicker's main cause** was a lamp under a bridge that shone through the deck. In a night drive over one the brightness that goes and comes back between frames fell from 2.05 to 1.03 (Vulkan) and from 2.23 to 1.25 (OpenGL),
the rest being the street that goes by. By day, standing, walking and turning the head, no flicker was found on either renderer.

## Turn 1125 — a smashed lamp is dark on the model too; the headlights' beams and halos in the top-down view

- **Date:** 2026-12-31
- **Area:** renderer, cars
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/frame3d.cpp`, `port/3D/shader/models.frag.glsl`
- **Verified:** hidden games on OpenGL and Vulkan at night with `REG2_3D_TESTDAMAGEAREA`: no damage, one front corner, one front and one rear corner, both front corners, each from above, at the nose and from behind;
  `check_shaders.py` sound (OpenGL, the phones' profile, Vulkan, path tracing). Not looked at: motorcycles, the phone itself.

**Asked for by the owner:** a broken lamp that throws no beam must not shine on the model either; the top-down view gets the cars' light effects of the 3D view.
**The lamps.** The model lit both lenses of a pair as soon as one was lit, and one smashed corner darkened both. `LampsOut` now tells the two apart by the game's bits (6 and 23 lit, 2 and 3 smashed in front; 5, 22, 1 and 0 at the
back): the first of each pair is the lamp at the model's +x, checked against the lit pixels of every car sprite that has them. `uLampBroken` carries them to the shader as four bits, and `AddLampGlows` skips the lamp that is out.
A single lamp in the middle is out only when both its bits are.
**From above.** `RealHeadlamps` holds in the top-down view as well, so the two lamps make one beam of up to 8 cells that stops at walls and casts shadows. No lamp looks into an eye straight above, so there the halo has a steady strength.
Classic lighting keeps the original's glows.

## Turn 1126 — render performance and quality audit: measured baselines and an ordered plan

- **Date:** 2026-12-31
- **Area:** renderer
- **Files:** `docs-3d/RENDER-PERF.md`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
- **Verified:** hidden runs at 2560x1440, bil 44.5,102, `REG2_3D_PROF=2 REG2_3D_VKGPU=1`: RX 9070 XT Vulkan FULL raster GPU 2.6 ms (gather 0.94-0.96), path tracing on 26.7-31.6 ms a frame (30-38 fps); Radeon 610M OpenGL HIGH 0.75 GPU 25.1-25.9 ms (world 16.2-16.7; `REG2_3D_BUMP=0` 17.17), Vulkan HIGH 0.75 GPU 36-41 ms (shadows 8.4, post 5.5); fixed-camera diffs: gather full/lite mean 0.71/255 and 1.57 % of pixels > 8, bump on/off 4.1/255 and 11.7 %, path tracing/raster 12.0/255 and 62.3 %

**Asked for by the owner:** look through the repo and code, search the web for the best optimisation techniques for this renderer — the best frame at the best picture.
**What the page holds.** `RENDER-PERF.md` has the measured pass-by-pass baselines for both GPUs and both renderers, the switches already optimal, the external guidance with its links (AMD RDNA guide, NVIDIA RTX and Vulkan best practices, Khronos hybrid ray tracing, Vulkan MDI/descriptor indexing, Intel TAA, Arm TAA, FSR 2/3, ReSTIR GI), and the plan in measured order.
**The findings.** Path tracing (on in the registry) is 4-5x the raster frame: full-size trace plus seven full-size blur dispatches and 130-152 re-built bent meshes a frame — half-size and time-amortised tracing first. On the 610M the world pass is 16.5 ms and its relief/parallax block is 7.2 ms of it, though the shader already fades relief to zero far away — early-out per draw keeps the picture. On the RX the light gather is 0.94 ms of 2.6 ms and `GATHERLITE` is 0.39 ms at 0.7/255 difference — temporal reuse, not dropping the rays. There is no TAA (FXAA lives in the post pass, off below ULTRA), so HIGH and phones have no AA: TAA/TAAU is the quality and fill lever. Vulkan is 44 % slower than OpenGL on the 610M (shadows 8.4 vs 2.3, post 5.5 vs 0); keep the auto choice on OpenGL until that gap is closed.
**Measured.** No renderer code changed; the numbers are in `RENDER-PERF.md`.

## Turn 1127 — VR: the hands touch the inside of the vehicle; the pause menu's tabs open on a click

- **Date:** 2026-12-31
- **Area:** input
- **Files:** `port/vr/vr_logic.*`, `port/vr/vr_play.*`, `port/3D/frame3d.cpp`, `port/src/menu.cpp`, `port/src/menu_modern.inl`, `port/src/pause_menu.cpp`, `port/tests/test_vr.cpp`
- **Verified:** `test_vr` (new `Cage` checks); hidden games with a fake headset in cars 10, 11, 19, 36 and the tank, still and driving: the fist never in the cabin, a fingertip's ball by 0.0019 cells (8 mm) at most outside the tank, 0.0026 in it before its windows were shut;
  rim, lever and door handle still taken; both menu styles driven with the mouse: pointing opens nothing, a click does. Not tried: a real headset.

**Asked for by the owner:** collision of the hands in a vehicle; the pause menu's tabs are to open on a click and not as the pointer passes over them.
**The hands.** In a vehicle they went through everything (`Stopped` gave up on `mInCar`), and the street's height grid is no use for a hollow cabin. See "Virtual reality", *Solid things in the seat*, in `REFERENCE-3D.md`.
**The tabs.** `HandleMouse`, `ModernMouse` and `HoverPauseTab` opened the tab under the pointer while the row had the input. Now pointing only puts a faint bar behind it (MENU STYLE NEW), in the headset too; keys and pad are as before.

## Turn 1128 — VR: the steering wheel turns the car gently and at once; the stick steers as it did

- **Date:** 2026-12-31
- **Area:** input
- **Files:** `port/vr/vr_logic.*`, `port/vr/vr_play.cpp`, `port/tests/test_vr.cpp`
- **Verified:** `test_vr` (`TestSteerFeel`); hidden games with a fake headset whose two hands tremble by 1.5 mm on the rim, cars 0, 11 and 36, ORIGINAL and MODERN, before and after. **Not tried in a real headset.**

**Asked for by the owner:** the stick back to its original level; the wheel is not to jerk the car so much.
**Causes.** 1. The ORIGINAL handling answers to nothing under a fifth of the steering and then to 30 degrees a second at once: the car went straight, then jumped. 2. The rim rocks with the car's springs, the hand
does not: a still hand was up to 5 degrees off, and that steered. 3. Turn 1116 had put the wheel's easing on the stick too.
**Now** see "Cars" under "Virtual reality" in `REFERENCE-3D.md`. ORIGINAL, car 0: the wheel at 45 degrees starts the turn after 4 steps of the physics (10 before); at 10 degrees the car turns by about 8 degrees a second
(nothing before); held straight by trembling hands it does not turn at all. The stick's steering is the one from before turn 1116.

## Turn 1129 — The Schmidt: even door frames and a larger windscreen, as the sprite draws them

- **Date:** 2026-12-31
- **Area:** models (vehicles)
- **Files:** `tools/models/carsmith/car.py`, `tools/models/carsmith/styles.py`, `core.py`, `interior.py`, `assets/models/cars/car_036.glb`
- **Verified:** `pixelcheck.py` as before (14 pixels missing, 6 extra of 1152); `cabincheck.py` 0 flagged, 85 % of the driver's view free
  (70 % before); renders with the doors open and with all damage; the other 82 cars rebuild byte for byte the same; hidden game (Vulkan):
  outside, driver's eye and top-down view.

**Asked for by the owner:** the door frames of the Schmidt more even, a larger windscreen, after a close look at the sprite.
**The sprite.** The windscreen is a dark band over the full width with a nearly straight head, the front side windows are
rectangles, a straight bar of paint runs across between the two. The model had a small screen with a cut-off head and frames that waved.
**Now.** The screen reaches 2.5 rows further back (`ws` to row 33.5) and follows the dome (`ws_dome`); the wall of the glass house has no
bends (`glass_lean=0`), so the frames and shut lines run smoothly; the front edge of the door is one line up the pillar and across the
roof. See `models-kb/14-carsmith.md`.
**Two small faults, mended the same day.** 1. Teeth on the shut line of the rear door: `trim` takes a point of the lattice for a point of the line when it
lies within a tenth of a cell of it, and where the line runs nearly along the lattice that shows. `true_cut` (on for the Schmidt) puts these points
back on the line and sweeps the frames and jambs along more of it. 2. The dark sliver on the crease under the rear window was a corner of the rear seat's
back, which came through the side: a row in a cabin that narrows is now as wide as the cabin is at its back (`places`, `interior.py`).

## Turn 1130 — PATH TRACING at half its cost; no post pass on Vulkan where the tier leaves it out

- **Date:** 2026-12-31
- **Area:** renderer
- **Files:** `port/3D/pass3d.cpp`, `port/3D/vk3d.cpp`, `port/3D/vk3d_trace.inl`, `port/3D/vulkan3d/trace_*.glsl`, `port/3D/shader/world_frag_main.glsl`, `docs-3d/RENDER-PERF.md`
- **Verified:** hidden runs before and after on the RX 9070 XT and the Radeon 610M; stills and a turn of the camera compared with each switch flipped in one
  process; shader tally on OpenGL, the phones' profile, Vulkan and path tracing: 0 failed. **Not run:** the Vulkan validation layers (not installed here), a phone.

**Asked for by the owner:** carry out `RENDER-PERF.md`. What was done, the numbers, what the audit had wrong and what is left are at the top of that file.
**New switches:** `REG2_3D_PATHQUARTER=0`, `REG2_3D_PATHREFIT=0` (both on by default, readable at run time).

## Turn 1131 — VR: the weapon wheel hangs in the room by the hand; the pause blurs the level

- **Date:** 2026-12-31
- **Area:** VR
- **Files:** `port/vr/xr_session.*`, `port/vr/vr_play.*`, `port/src/weapon_wheel.*`, `port/src/minimap.cpp`, `port/3D/pass3d.*`, `port/3D/vk3d.*`, `port/3D/frame3d.cpp` (a name only)
- **Verified:** ctest 11 of 11; hidden games with a fake headset (OpenGL ES), each frame's layers put together as an eye sees them: the wheel by the hand, pointed by hand
  and by stick, with a low hand, from behind; the pause, a turned head in it, and after it. The Windows build under Proton with the mock runtime (Vulkan eyes): playing and
  paused, 0 errors of the runtime. **Not tried in a real headset.** Not looked at: the wheel in a car.

**Asked for by the owner:** no darker rectangle round the HUD with the wheel open, the wheel in the room near the hand and not a full-screen interface; the whole game blurred in the pause.
**Cause of the rectangle:** the dimming that the wheel lays over the whole window was drawn on the HUD's sheet too.
**Now** see "One gun" and "The pause blurs the level" under "Virtual reality" in `REFERENCE-3D.md`.
**Two traps.** OpenGL ES refuses to copy a rectangle of a multisampled frame to another place (`GL_INVALID_OPERATION`): the wheel's sheet was empty. `far` and `near` are
macros of `windows.h`: a variable of that name (here in `vr_play.cpp` and in `frame3d.cpp`) builds on Linux and stops the Windows build.

## Turn 1132 — Into a car, out of it and out of somebody's hands in one unbroken motion, in 3D and in VR

- **Date:** 2026-12-31
- **Area:** peds | input
- **Files:** `port/3D/boarding.inl` (new), `port/3D/frame3d.cpp`, `port/3D/models3d_draw.cpp`, `port/3D/models3d_draw.hpp`,
  `port/3D/ped_clips.hpp`, `port/vr/vr_play.cpp`, `tools/models/pedclips.py`
- **Verified:** filmed at 0.15-0.17 of the speed, hidden: car 1 by both doors with and without a driver, truck 63, Miura 37, bus 11,
  tank 54, flat eye view, VR with a pretended headset on OpenGL; car 1 also at full speed. `pedclips.py --check`: worst 1.3 px.

**Problem.** The game plays these actions as a few sprites, each at a spot of its own, and the body jumped from spot to spot,
sank through the door and vanished beside the seat. The driver was gone from the wheel and lay on the road a moment later. In
the headset the picture went black as the player sat down.
**Fix.** The sprites' poses and the game's clock stay; only what lies between them is new (`boarding.inl`, `BoardUpdate`): the body
goes from spot to spot as its pose goes from key to key, onto the very seat its rider sits on and off it again. A hand is on the
door's handle (`ReachFor`) and the door moves with it (`WantDoor`). The thief's hand has the driver's chest, who comes off his seat and
falls. The keys had the turn to the car the wrong way round (`yaw`), which wrung the back. A bus is walked into, as the game's own walk
frames have it (`BoardOnFoot`); a vehicle without a door (the tank) is entered over the top (`OverTheTop`). The eyes go with the body and
turn to the car's way (`TurnIntoCar`). In VR the black blink is left only with VR COMFORT at STRONG; LIGHT darkens the edge.
**Measured.** The largest step of the eyes in one picture: 0.24 cell in the flat view, 0.13 in VR (without the test's teleport).
**Not checked.** A real headset; passengers and the taxi's fare; the police pulling the player out; a network game. The Vulkan
renderer's eye pictures with the pretended headset stand still in the dump, so VR was looked at on OpenGL only.

## Turn 1133 — Pedestrians: a new body with its own skeleton, a woman, five figures

- **Date:** 2026-12-31
- **Area:** models (peds)
- **Files:** `tools/models/blender/{bodymesh,save_body_base,build_ped}.py`, `body_base.npz`, `tools/models/{peds,pedpose,pedholds}.py`, `tools/specs/peds/ped_spec.json`,
  `assets/models/peds/ped_{000,158,316,400}.glb`, `port/3D/models3d_draw.*`, `port/3D/frame3d.cpp`, `port/3D/ped_looks.hpp`, `port/3D/ped_clips.hpp`
- **Verified:** `pedclips.py --check`: worst 1.3 px; hidden games on OpenGL and Vulkan, day and dusk: six weapons aimed and carried, six cars with the doors open,
  all figures of both sexes. **Not looked at:** VR, a phone, the gait on ramps, the Windows build.

**Asked for by the owner:** better faces and body, the skeleton rebuilt for that body, a woman, several figures.
**Now** see section 2e of `models-kb/06-peds.md`. The body is the Human Base Meshes' (CC0), the joints are its own, and the woman (`ped_400.glb`) wears the same clothes,
carried over from the man's. Sex, figure and height come from a hash of the person (`FigureOf`); gangs, agents, army, SWAT, Elvis and the player are always men.
**Left.** Seen from the driver's eyes the fingers lie beside the rim of the wheel and do not clearly close round it (`HoldWheel`, not changed).
There is a small gap between the driver's back and the seat.

## Turn 1134 — The jump, the hero's faces, hands on the wheel, a steady gun in first person

- **Date:** 2026-12-31
- **Area:** peds | models (peds)
- **Files:** `tools/models/pedclips.py`, `tools/models/blender/build_ped.py`, `assets/models/peds/ped_158.glb`, `port/3D/ped_clips.hpp`, `port/3D/models3d_draw.*`, `port/3D/frame3d.cpp`
- **Verified:** `pedclips.py --check`: worst 1.3 px; hidden games on OpenGL and Vulkan: a jump, both faces from three sides, the hands on the wheel from the driver's eyes, the walk
  with a weapon measured, a shot's recoil, a ramp; a pretended headset on OpenGL, on foot and in a car. **Not tried:** a real headset, a phone. The driver's back against
  the seat was measured on 66 cars.

**Asked for by the owner:** open items 50–53.
**The jump (50)** is solved from the hero's own sprites (16..23): off the right foot, a long stride through the air, down on the right foot.
**The faces (51)** are nearer to `reference/hero-3d-target.png`: lids and brows lower, deeper folds, a trace of stubble, lines under the eyes, a darker skin.
**In a car (52)** the fingers close round the rim: the flat view's hands take the grip that VR's had (`FitOf`). The driver's back stands within about a hundredth of a cell of the
seat where it was up to four hundredths inside it, and the driver of a far wheel no longer sits twisted.
**In first person (53)** the eye took the whole rocking of the head and the hands the whole rocking of the body. With a weapon the eye takes 38 % of it, the arms hang on the
camera and a third of the hand's own rocking is left. Pistol, walking: the hand moves through 70 mm in height (219 before), its speed changes by 24 mm/s from picture to
picture (2495 before). The recoil and the change of weapons pass through unsmoothed.

## Turn 1135 — Temporal anti-aliasing, and a smaller 3D picture brought to full size by it

- **Date:** 2026-12-31
- **Area:** renderer
- **Files:** `port/3D/shader/{taa,taa.frag,post.frag}.glsl`, `port/3D/vulkan3d/{taa.comp,join.comp,post_frame}.glsl`, `port/3D/vk3d_taa.inl`, `port/3D/vk3d.*`, `port/3D/pass3d.*`,
  `port/3D/models3d_draw.*` (`MovingBoxes`), `port/cmake3d.cmake`
- **Verified:** hidden games on OpenGL and Vulkan (RX 9070 XT, Radeon 610M): standing and running, first person, a cabin, night, PATH TRACING, scales 1, 0.75, 0.6 and 0.5; four pictures
  of a still view compared for flicker; brightness with and without it within 0.5/255. **Not run:** a phone, Windows, the Vulkan validation layers.

**Now** see "Temporal anti-aliasing" in `REFERENCE-3D.md`; numbers in `RENDER-PERF.md`.
**Two traps.** Whatever reads the depth behind the history flickers at every outline, because the depth moves with the jitter: the light gather is laid over the picture ahead of the
history (`join.comp.glsl`), and the depth of field takes the nearest depth around the pixel (`uResolved`).

## Turn 1136 — No crackle and no punch at the start, hands that hold their guns, magazines with a place to go

- **Date:** 2026-12-31
- **Area:** audio | input | peds | VR | models (weapons)
- **Files:** `port/compat/src/miles.cpp`, `port/patches/sound_obj.cpp.patch`, `port/src/{loading,punch}.cpp`, `port/src/loading.hpp`, `port/3D/models3d_draw.cpp`, `port/3D/frame3d.cpp`,
  `port/vr/vr_logic.*`, `port/vr/vr_play.cpp`, `port/tests/test_vr.cpp`, `tools/models/propsmith/weapons.py`, `assets/models/weapons/`
- **Verified:** the mixed sound recorded through the menu and into the level, before and after; a click and Ctrl during loading; all eight guns in third and first person, four bodies, OpenGL and
  Vulkan; five guns reloaded with a pretended headset, photographed from the side; 11 of 11 tests. **Not tried:** a real headset, a phone, Windows, a listener's ear.

**The crackle.** The menu's PLAY sound was still in the queue when the level's sound bank came, so the level began with samples 8 and 9 of the city at nearly full volume. The queues are now
emptied when the bank changes. The seam of long loops is smoothed over 10 ms, and the sound fades out when loading starts instead of being cut.
**The punch.** The click or key that started the game was still held when the level began. Whatever but a direction is pressed while loading now counts only once it has been let go.
**The hands** and **the magazines**: see "The same hands in the flat views" and "Where a magazine goes in" in `REFERENCE-3D.md`.
**Switches.** `GTA2_SOUND_LOG=3` logs late and slow sound buffers; `GTA2_SOUND_MUTE=1` opens the real device and plays silence.
**Left.** The launcher takes a rocket and then shows a magazine. In VR the left hand of a two-handed hold still lies under the barrel, not round the magazine.

## Turn 1137 — Shadows by the width and the distance of their light; steps and relief that reach far up a ramp

- **Date:** 2026-12-31
- **Area:** renderer
- **Files:** `port/3D/shader/core.glsl`, `port/3D/shader/lighting.glsl`, `port/3D/shader/world_frag_main.glsl`, `port/3D/pass3d.cpp`, `port/3D/frame3d.cpp`
- **Verified:** hidden games before and after, Vulkan and OpenGL: 7, 9, 12, 15, 17, 18.5, 19.3, 22 and 1 o'clock, fair and overcast; lamps at night; a car close by; the
  ramp at 225,63–70 by day and night. `check_shaders`: all sound on the four profiles. A creeping camera over the steps: as steady as before (12.61 and 12.62).
  **Not looked at:** a phone, VR, the picture of PATH TRACING.

**Asked for by the owner:** the density, brightness, position and softness of shadows by the source of light and the hour; the relief and parallax to reach further,
at least on steps.
**Now** see "Shadows by the width of their light" and "Steps and relief far off" in `REFERENCE-3D.md`.
**Cost** (GPU, the stage "world and sky", before and after): RX 9070 XT 0.50 to 0.60 ms at the ramp, 0.69 to 0.81 in a street, 1.06 to 1.35 there at night;
Radeon 610M (HIGH, scale 0.75) 13.9 to 15.0, 18.2 to 19.6 and 27.2 to 29.1 ms.

## Turn 1138 — The faces a top-down map leaves out are found by the game, on any map

- **Date:** 2026-12-31
- **Area:** renderer | tools
- **Files:** `port/3D/face_fill.{cpp,hpp}`, `port/3D/world3d_bake.cpp`, `port/tests/test_face_fill.cpp`, `port/{CMakeLists.txt,cmake3d.cmake,stage_assets.cmake}`,
  `port/android/app/build.gradle.kts`, `tools/editor3d/{mapeditor3d,autofill}.py`, `tools/testmap/make_archipelago.py`; `assets/facefills/` is gone
- **Verified:** all 17 maps started hidden: the game's faces are row for row those of the Python rule with the map's true style. Pictures of 15 maps without fills, with the old
  sheets where they differed, and with the rule. A map of `make_archipelago.py`, which the game knows nothing of: 2 552 faces. A CSV that removes, changes and adds a face.
  **Not tried:** a map from the community, a phone, Windows, the map editor's window.

**Asked for by the owner:** the undersides and walls without a CSV per map, so that maps by the community have them too.
**Now** see "`port/3D/world3d_bake.cpp` (turn 629" and `REG2_3D_EDITS` in `REFERENCE-3D.md`.
**The sheets were wrong.** Those of lorne2e, mike1e, mike1m and mike1h were made with bil's style: the tool did not read `test1.seq`, where the bonus levels' styles are. The one
of ste came from an atlas of the running game, where a script's door had taken the empty tile 1023.
**Changed in the rule.** No floor under a deck when something is painted lower in the column (499 slabs in mid-air on ten maps), none by the tiles 992 to 1023.
**Left.** A missing wall can get a tile with holes when the facade beside it has one: 300 of mike1h's 535 walls are lattice, bil has 108 such. As before this turn.
One start of wil-multi ended in the graphics driver (`amdgpu: command stream overflowed`), after the level was built; five more starts did not.

## Turn 1139 — The hero's two faces: European features

- **Date:** 2026-12-31
- **Area:** models (peds)
- **Files:** `tools/models/blender/facemesh.py`, `tools/models/blender/build_ped.py`, `assets/models/peds/ped_158.glb`
- **Verified:** renders of faces 8 and 9 from the front, 35 and 90 degrees before and after; the same three views in hidden games on OpenGL and
  Vulkan. Mesh compared with the one before: the skin, lips and brows of the street faces 0 to 7 are the same; the shared dark glasses moved by up to
  0.25 mm and the Krishna mark by 0.09 mm. **Not looked at:** VR, a phone, the hero in a mask or in glasses.

**Asked for by the owner:** the CLASSIC and the NEW hero looked Asian; they are to look European.
**Cause.** Narrow lids with a raised outer corner, wide cheekbones, a flat midface and a low root of the nose.
**Now.** Three new traits, `root`, `orbit` and `turned` (`06-peds.md`), and new values for faces 8 and 9: a higher, narrower nose, deeper eyes
with a visible lid crease, more open lids, a level eye, narrower cheekbones. CLASSIC keeps the scowl and the square jaw, NEW the calm face.
**Fixed on the way.** The eyeball came through the flat iris disc as a white patch under the pupil; the disc has a second ring now
(`eye_disc`). Only `ped_158.glb` was rebuilt; the other pedestrian models get it at their next build.
**Release.** In the packages of turn 1138.

## Turn 1140 — Tiles and models take the light as materials: glints, sky, sun on people

- **Date:** 2026-12-31
- **Area:** renderer
- **Files:** `port/3D/shader/core.glsl`, `port/3D/shader/lighting.glsl`, `port/3D/shader/models.frag.glsl`, `port/3D/shader/world_frag_main.glsl`
- **Verified:** hidden games before and after on Vulkan: two streets, a wall close by, the hero near and far and a car, at 9, 12, 17 and 22 o'clock; OpenGL, rain and
  PATH TRACING at 9, 17 and 23. `check_shaders`: all sound on the four profiles. A creeping camera where nothing drives past: 13.0 and 13.3 on low-sun
  paving, 0.54 and 0.53 under lamps (after and before). A pistol in the first person at 12, 17 and 22.
  **Not looked at:** a phone, VR, the other weapons and the pickups close by.

**Asked for by the owner:** textures and models should catch the light more naturally and realistically.
**Found.** A pedestrian looked the same at nine, at noon and at five: 62 % of their light came from a fixed side, in the shade as well. The glints were Blinn-Phong
without a Fresnel, added as screen colour. In the shade a wall's relief was nearly gone, as the sky's light knew only up and down.
**Now** see "How surfaces take the light" in `REFERENCE-3D.md`.
**Cost** (GPU, "world and sky", before and after, by day and under lamps): RX 9070 XT 0.82 to 0.81 and 1.49 to 1.57 ms (the runs under lamps
differ by 0.1 ms among themselves); Radeon 610M (HIGH, scale 0.75) 19.7 to 20.4 and 32.6 to 32.8 ms. Two runs of each on the final build.

## Turn 1141 — Car interiors: closed truck cabs, no floor under the bumpers

- **Date:** 2026-12-31
- **Area:** models
- **Files:** `tools/models/carsmith/car.py`, `interior.py`, `parts.py`, `trucks.py`, `assets/models/cars`
- **Verified:** the whole fleet rebuilt; every model seen from the driver's eye and from behind and in front, by material; `cabincheck.py` and
  `carcheck.py` flag nothing, `pixelcheck.py` 0.56 % missing and 0.62 % extra; four cars built damaged. Hidden game on Vulkan with PATH TRACING,
  full turns at three pitches: Hot Dog Van, Wellard and Pickup before and after; Fire Truck, Land Roamer and Furore GT after.
  **Not looked at:** VR, a phone.

**Asked for by the owner:** a black blob on the window of the Hot Dog Van when the camera turns in first person (the head model?), and floors that stick
out at the rear bumpers.
**Found.** Not the head: the picture is the same without the driver's body. The bun on the roof came through the cab's ceiling (23-26, 85); the two rear
windows looked at the dark front wall of the load, and black slits stood at both rear corners (4, 7, 17, 21, 23-27, 52, 85; the slits in 58 and 63 too).
In most other cars a black gap stood under the rear window, between the pane and the shelf (worst in 1, 22, 30, 31, 41, 69, 71, 82).
The floors: the body's end walls stop above the pan, so pan and carpet looked out under the bumpers in most cars.
**Now** see "The back of a truck's cab", "Under the rear window" and "The floor ends at the bumpers" in `14-carsmith.md`. Cars 41 and 69 (flat roofs and straight sides, another
session's work of the same day) are in this release with both changes.
**Release.** New `assets.pak` in `release-linux` and new car models in the APKs; the program is that of turn 1140.

## Turn 1142 — Pickup and U-Jerk Truck: flat roofs, straight bodies

- **Date:** 2026-12-31
- **Area:** models
- **Files:** `tools/models/carsmith/styles.py`, `hull.py`, `belly.py`, `car.py`, `assets/models/cars/car_041.glb`, `car_069.glb`
- **Verified:** both models from eight sides, whole and with all damage done; a hidden game on Vulkan, behind the car and from above.
  `cabincheck.py` flags nothing. 16 other cars built with and without the change: byte-identical. `pixelcheck.py`, before and after: pixels
  missing 66 and 56, extra 39 and 131 of 3745 (the straight sides cover the notches of the sprite's edge).
  From the driver's eye both cabins are as before.
  **Not looked at:** VR, a phone.

**Asked for by the owner:** flatten the roofs of the two cars and even out their bodies.
**Found.** The roofs were domes (crown 0.10 and 0.13 of the height). The sides followed the steps of the sprite's edge: the U-Jerk Truck's went
in by two pixels beside the bed. The tailgate stood above the walls of the bed, the bumpers were pressed into the notches between lamps and guards, and
two dark floor plates stood ahead of the U-Jerk Truck's bumper.
**Now.** New style field `even` (half width of a straight side): the outline is straight between its two ends (`Outline2D.straighten`), and
`footprint.fit` and `belly.ease` press onto that line. Crown 0.025, windscreen and rear window heads at 0.99 of the height, tailgate level with the
walls. `gutter=False` leaves out the moulding over a side window.

## Turn 1143 — U-Jerk Truck: the raised roof, two headlamps a side and the lamps on the roof

- **Date:** 2026-12-31
- **Area:** models
- **Files:** `tools/models/carsmith/styles.py`, `extras.py`, `car.py`, `assets/models/cars/car_069.glb`
- **Verified:** seven views of the model, whole, and two with all damage done; a hidden game on Vulkan by day and by night with the engine running: all
  six lamps light up and the beam starts ahead of the bumper. `cabincheck.py` and `carcheck.py` flag nothing. Ten other cars built with and
  without the change to `lamps_front`: byte-identical. **Not looked at:** VR, a phone, one smashed lamp in the game.

**Asked for by the owner:** the sprite draws a slight bulge on the roof and double lights.
**Found.** The sprite has a panel 34 columns wide between two dark lines on the roof, with two white spots at its front, exactly where the game's own roof
patch lies (`lamps.json`), and four lamps on the nose: large ones at column 21, small ones at column 11. The model had one lamp a side.
**Now.** Three style fields: `roof_panel` (the middle of the roof pressed up, 0.009 cells here), `roof_lamps` and `lamps_in` (a second, smaller lamp a side).
The roof lamps are of the headlamps' material: they light with the headlights, and a smashed headlight darkens the one on its side.
**Afterwards.** The wall under the rear window (turn 1141) came out through the metal as a dark spike behind the doors of the U-Jerk Truck. `interior.shelf` now
builds it row by row as wide as the shell for the cars with a bed or a canvas (22, 30, 41, 69). The body under the new roof and lamps is that of turn 1142: its
sides stay within 0.13 px of a straight line.

## Turn 1144 — First person: AIM looks through the sights of the gun; new sights and details on the gun models

- **Date:** 2026-12-31
- **Area:** weapons, input, models
- **Files:** `tools/models/propsmith/weapons.py`, `assets/models/weapons`, `assets/models/objects/obj_200..210, 218`, `port/3D/models3d_draw.cpp/.hpp`,
  `port/3D/frame3d.cpp/.hpp`, `port/src/twin_stick.cpp`
- **Verified:** hidden games on Vulkan with all eight guns at the hip and through their sights at 12; the flamethrower and the silenced SMG on OpenGL at 22; the pistol,
  the shotgun and the SMG with a look up and down and a shot at 12, 17 and 22; the pistol and both SMGs walking (AIM on the right mouse button and on the pad's LT), a change of
  weapon while aiming, and the view from behind. **Not looked at:** VR, a phone, the steering of the zoomed view by hand.

**Asked for by the owner:** better weapon models with better sights, to aim through them with the right mouse button in first person.
**Now.** See "Through the sights" in `REFERENCE-3D.md` and "Sights" in `models-kb/07-weapons-and-pickups.md`. The reticle is hidden while the gun is up. Shots go where
they went before: to the middle of the picture. The view from behind keeps its aim camera and its reticle.
**Afterwards.** The silenced SMG had a reflex sight at first; the owner wants the plain SMG's sights on it, so both are drawn by `smg_body` and share one entry in `SightsOf`.

## Turn 1145 — The fire truck's water, a shock wave and flying points in the 3D view, a straight wrist under the pump

- **Date:** 2026-12-31
- **Area:** effects, shaders, weapons, HUD
- **Files:** `port/3D/shader/lighting.glsl`, `models_sprite.frag.glsl`, `post.frag.glsl`, `port/3D/vulkan3d/post_frame.glsl`, `port/3D/pass3d.cpp/.hpp`,
  `port/3D/frame3d.cpp/.hpp`, `port/3D/models3d_draw.cpp`, `port/src/blastextras.cpp/.hpp`, `port/src/effect_looks.cpp/.hpp`, `port/patches/Game.cpp.patch`
- **Verified:** hidden games on Vulkan and OpenGL: the fire truck's jet from the driver's eyes at 23; a blast and a popup of 1500 points on foot at 13 and 23, from behind and in
  first person; the points of a real kill; the shotgun and the flamethrower at the hip, through the sights, walking and firing. **Not looked at:** VR, a phone, several blasts at once, the grip from the front.

**Asked for by the owner:** the water of the fire truck looks wrong (the panes?), a shock wave in 3D and flying points, and the unnaturally bent hand on the shotgun and the flamethrower.
**Found.** Not the panes. `Shade` turns a normal towards the eye, and a quad of smoke or spray has one that points up: below the horizon it was lit as the street is, above it as
an underside, four times darker, with a straight line between them. All smoke and dust had it. The jet's height followed the game's particle, which climbs as it flies, so its splash
rings hung over the road. The points were switched off in the 3D view, for they are placed with the top-down camera. The left wrist was bent by 51 degrees at the hip and by 109 through the sights.
**Now.** See "Shock waves, flying points and lit spray (turn 1145)" in `REFERENCE-3D.md`. The wrist: 16 degrees at the hip, 25 through the sights.
**Afterwards.** The owner still saw a bent hand and wanted the points in the street and not on the HUD: both were redone in turn 1146, and `Game.cpp.patch` is gone.

## Turn 1146 — Points that fly over the body or the car, flames up and down in a narrow jet, a natural grip, no cut weapons

- **Date:** 2026-12-31
- **Area:** effects, weapons, mod menu
- **Files:** `port/3D/frame3d.cpp/.hpp`, `port/3D/models3d_draw.cpp/.hpp`, `port/src/shot3d.cpp/.hpp`, `port/src/effect_looks.cpp`, `port/src/particles.cpp/.hpp`,
  `port/src/modmenu.cpp`, `port/patches/Particle_4C.cpp.patch`
- **Verified:** hidden games on Vulkan at 13 and OpenGL at 22 and 23: points ahead, over the walking player, over his moving car and for cars he hit; the flamethrower level, up and down in first person and from behind;
  the shotgun's and the flamethrower's grip at the hip, through the sights, up, down and walking (Vulkan); INFINITE AMMO on, off and on again with a cut weapon in hand. **Not looked at:** VR, a phone, a flame hitting somebody on another level, a network game.

**Asked for by the owner:** the hand on the shotgun and the flamethrower is still bent; the points belong to the ped or the vehicle in 3D and not to the HUD; the flamethrower should fire up and down, in a condensed narrow stream as in the
top-down view; INFINITE AMMO also gives the cut weapons, the letters K L M N O.
**Now.** See "Points in the street, aimed flames, the grip under a pump (turn 1146)" in `REFERENCE-3D.md`.
**Afterwards (turn 1147).** The arms were still wrong: the grip fix of this turn moved the shoulder instead of posing the bones. Replaced in turn 1147.

## Turn 1147 — Arms on a gun are posed by their bones, as a human's

- **Date:** 2026-12-31
- **Area:** weapons, skeleton
- **Files:** `port/vr/vr_arm.hpp`, `port/3D/models3d_draw.cpp`, `port/tests/test_vr.cpp`
- **Verified:** hidden games on Vulkan: pistol, SMG, shocker, shotgun, flamethrower and the pair of pistols in first person at the hip, up, down, walking and through the sights; the first five and the rocket launcher
  from four sides, carried and aimed; the shotgun and the flamethrower on OpenGL too. **Not looked at:** VR, a phone, women's bodies and other builds with these guns.

**Asked for by the owner:** the hands on the flamethrower and the shotgun are still broken; work with the bones alone instead of twisting the model, make new ones if they are wrong; they must be and work as a human's.
**Now.** See "Arms on a gun, by their bones (turn 1147)" in `REFERENCE-3D.md`.

## Turn 1148 — One tap skips the intro and nothing else; the pointer rests while the keys run a menu

- **Date:** 2026-12-31
- **Area:** input, menus, touch
- **Files:** `port/src/touch_controls.cpp`, `port/src/menu.cpp`, `port/compat/src/mouse.cpp`, `dinput.cpp`, `test_input.cpp`, `port_platform.hpp`
- **Verified:** hidden desktop games with `REG2_TOUCH_DESKTOP`, before and after the change: a tap on the intro where OPTIONS and QUIT come up, two quick taps, a tap in the menu afterwards; the arrow keys, a nudge of 2 px and a real
  move of the mouse. **Not looked at:** a phone, the credits, the pause menu, whether the cursor's picture itself hides (the runs have no window).

**Asked for by the owner:** on Android a tap that skips the intro sometimes opens the options or leaves the game; with the arrow keys in a menu the cursor should hide and leave the menu alone until the mouse is moved.
**Found.** The finger was two things at once: A for the intro as it landed, and the menus' pointer, whose click comes as it lifts, by then on the menu that had come up.
**Now.** See "The intro's tap and the resting pointer (turn 1148)" in `REFERENCE-3D.md`.

## Turn 1149 — VR: a trigger, an aim and a shot of its own for each of the two pistols

- **Date:** 2026-12-31
- **Area:** VR, weapons
- **Files:** `port/vr/vr_play.cpp`, `port/vr/vr_play.hpp`, `port/vr/vr_people.cpp`, `port/patches/Weapon.cpp.patch`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.cpp`, `port/src/shot3d.cpp`, `port/src/gun_fx.cpp`
- **Verified:** hidden runs with the fake headset: left trigger alone 5 left shots and 0 right, right alone 0 and 5, both 5 and 5; hands 60 degrees apart, each shot leaves on its own hand's side. Release: `check_shaders` all sound, `assets.pak` 0 damaged, APK signed by CN=reG2. Not tried in a real headset.

**Problem.** Both pistols fired together, from the right trigger, at the point of the right hand; the left hand's gun was only a picture.
**Fix.** `Weapon::dual_pistol` asks `PortVRPlay` which hand fires, and makes that hand's shot alone. Aim, light dot, kick, flash, casing, tracer and buzz belong to that hand; a gun held at somebody counts from either hand.
**Left.** The two guns share one magazine: 12 rounds of the game, 24 shots. See REFERENCE-3D.md, "The two pistols in the headset".

## Turn 1150 — The hero's jacket: no skin through the rolled sleeve, a clean collar and whole seams

- **Date:** 2026-12-31
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_158.glb`
- **Verified:** cloth over the bare arm at least 0.78 mm everywhere below the shoulder (the shipped model: the arm 0.77 mm outside the cloth, on the left at the elbow); pictures of both character models in the game, and pedpose strips of walk, run2, gun1 and gun2, show no skin through the cloth

**Problem.** On the NEW character model a speck of skin showed above the cuff of the left sleeve, the sleeve's outline had teeth at the elbow,
two black thorns stood beside the crew neck, and the shoulder seams were broken lines.
**Fix.** All in the builder, after the clothes are fitted to the body: `_eased` smooths what the cloth's grid cannot carry, `_off_the_arm` keeps
the rolled sleeve `SLEEVE_ROOM` over the body's own arm, `_roll_over` takes the turned-up roll and its stitching along. `turned_collar(tuck=)`
moves the foot of the jacket collar's stand under the front's edge. `thread` remembers the cloth vertex of every stitch (`THREADS`), and the
stitches are put back on it at the end. Only `ped_158.glb` was built again: no other look has the rolled sleeve. The seams of the other
three files get the `THREADS` fix with their next build.

## Turn 1151 — A faster frame with the same picture: people in the shadow maps, lamps, close-up grain, driver waits

- **Date:** 2026-12-31
- **Area:** renderer
- **Files:** `port/3D/models3d_lod.inl`, `port/3D/models3d_casters.inl`, `port/3D/models3d_draw.cpp`, `port/3D/frame3d.cpp`, `port/3D/world3d.cpp`, `port/3D/pass3d.cpp`, `port/3D/device_bench.cpp`, `port/3D/shader/core.glsl`, `port/3D/shader/lighting.glsl`, `port/3D/shader/world_frag_main.glsl`
- **Verified:** `ctest` 12 of 12; `check_shaders` all sound (OpenGL, the phones' profile, Vulkan, path tracing); pictures of old and new switches differ no more than two shots of the same

**Problem.** A street full of people sent 4 to 7 million triangles a frame, three quarters of them into the shadow maps. In OpenGL the game thread waited for the driver in every pass.
**Fix.** The people's coarse copies start at half the distance, with one more, finer copy for every model; the shadow maps take a coarse copy however near the
body is; the nearest model is drawn first. Lamps look up their shadow only where their light reaches, the shadow taps share their arithmetic, the grain has a noise of its own.
Depth passes send no colour values and bind no colour textures. What covers a lamp is remembered for half a second. The start-up GPU test speaks for the card also while another program uses it.
**Measured.** See "Done in turn 1151" in [RENDER-PERF.md](RENDER-PERF.md).

## Turn 1152 — The open undersides of the pipes on the towers

- **Date:** 2026-12-31
- **Area:** renderer
- **Files:** `port/3D/face_fill.cpp`, `port/tests/test_face_fill.cpp`, `tools/editor3d/mapeditor3d.py`
- **Verified:** `test_face_fill`; game and editor find the same 4377 faces on bil; over all 17 maps only additions: bil and bil-multi 12 each, ste 1; before and after pictures from (45.21, 111.67)

**Problem.** Reported by the owner at (45, 111) on bil: looking up between the towers, the elbow of the pipe had no underside and one saw into it, up to the back of its lid.
**Cause.** The fill rule gave a diagonal block no underside whenever another diagonal block stood below it, as in a tower whose corner goes on through the storeys. Here the two are solid in different halves of the cell, so the upper one hangs over open air.
**Fix.** Only a diagonal block that is solid in the same half hides the underside (`Filler::SameHalf`, `hanging` in the editor's rule).

## Turn 1153 — Cars: higher bonnets and the look of the official renders

- **Date:** 2026-12-31
- **Area:** vehicles
- **Files:** `tools/models/carsmith/styles.py`, `details.py`, `car.py`, `parts.py`, `extras.py`, `assets/models/cars/*.glb`
- **Verified:** all 83 cars built; `carcheck` and `cabincheck` 0 flagged; `pixelcheck` 1217 pixels missing (0.56 %), 1376 extra (0.64 %), before it 1210 and 1338; 3,304,750 triangles.
  Hidden game from the release: cars 5, 10, 12, 28, 38, 47, 53, 71 from outside, 19, 38, 47, 71 from the driver's seat. `check_shaders` all sound, `assets.pak` 0 damaged, APK signed by CN=reG2. Not tried on a phone or in a headset.

**Asked for by the owner:** raise the bonnets a little and give the cars a somewhat more futuristic look, closer to the official renders.
**Now.** `LOOK` in `styles.py` lifts nose, cowl, wings and belt of every family and swells the bonnet; lamps and grilles are larger. Bonnets that were
bare got what the renders press into them: an intake (Benson), slots (GT-A1, Michelli), twin bulges (Cop Car). A chrome beam runs along the sill, dark
lamp pods stand on the forties' bumpers, and sport cars without a rim of their own have turbine wheels. Wrecks are as they were; footprints and sprites are untouched.
See "Glass and hardware" in [14-carsmith.md](models-kb/14-carsmith.md).
**Mended on the way.** Mouth grilles whose frame sank into the nose (cars 10, 53, 57), paint showing through the Wellard's grille and through engine
bays, and the crumpled nose of the Meteors (47, 48).
**Left.** The driver sees a little less of the road over the higher bonnet; small notches remain beside the Meteors' lamps.

## Turn 1154 — Vulkan: no clouds are drawn behind the houses

- **Date:** 2026-12-31
- **Area:** renderer
- **Files:** `port/3D/vk3d.cpp`, `vk3d_clouds.inl`, `shader/sky.frag.glsl`, `vulkan3d/sky_clouds.comp.glsl`
- **Verified:** the same view with frozen clouds, with and without the cut: six views by day and at 20:00, no more difference than two shots of one build have.
  The validation layer is quiet, also with PATH TRACING. Times in [RENDER-PERF.md](RENDER-PERF.md) ("Done in turn 1151"). Not looked at in a headset.

**Before.** Vulkan marched the clouds of the whole view ahead of the world, also where a house stood in front of them (left over from turn 1151).
**Now.** The colour pass is in two halves. The first draws the opaque world; then the clouds are marched where its depth left a hole (`SkyCovered`, the
test OpenGL uses); the second half (`mSkyRenderPass`) goes on with the same pictures: the sky, the models, the cards. The clouds' shadow map stays
ahead of the world, which reads it. The two halves must have the same subpass dependencies, or they may not share the framebuffer and the pipelines.

## Turn 1155 — The headset: steering, cabins, hands, SMG sights, the view from above, a clean menu blur

- **Date:** 2026-12-31
- **Area:** VR, vehicles, weapons
- **Files:** `port/patches/CarPhysics.cpp.patch` (new), `port/vr/vr_play.*`, `vr_logic.*`, `hand_fit.hpp`, `xr_session.cpp`, `port/src/driving.cpp`, `interpolation.*`, `settings.*`, `twin_stick.cpp`,
  `port/3D/frame3d.*`, `models3d_draw.*`, `vk3d.cpp`, `vk3d_eye_blur.inl` (new), `vulkan3d/eye_blur.comp.glsl` (new), `tools/models/carsmith/interior.py`, `styles.py`, `propsmith/weapons.py`,
  `blender/build_ped.py`, 39 cars, the SMG models, `ped_158.glb`
- **Verified:** unit tests 12 of 12, shader check, `carcheck` 0 flagged. Headset pictures with the pretended headset, which is OpenGL only, as on Linux. The Vulkan blur (headset of the Windows build) was drawn over
  flat screenshots in a test build with the validation layer on: no errors. **Not tried in a real headset.**

**Steering.** Small turns of the wheel were rounded away: up to 10 degrees did nothing, then the car turned by jumps. Now 3 degrees already turn it, in proportion, in ORIGINAL and MODERN handling. The game no longer pulls the car to
the road's direction while the wheel is held, and the cabin turns without steps.
**Cabins.** The wheel is 36 cm ahead of the eyes in every vehicle (it was 19 to 44). In narrow cars the driver sits nearer the middle; in the Cop Car his eyes went from 15 to 21 cm from the wall. The wheels of vehicles 11, 69 and 86 are higher.
**Hands.** The left hand closes about the right fist on the pistol and the SMGs with a nearly straight wrist. The dotted crack at the wrist is closed.
**Sights.** Both SMGs have the pistol's: a notch with two green dots and a post with a red one.
**From above.** Sprites in the headset too, the camera straight over the character. The new option TOP-DOWN LOOK chooses sprites or 3D models.
**Menu.** The picture behind it is blurred smoothly in both renderers.
**Left.** Looking far to the right in some cars, the ragged end of the right upper arm shows at the sleeve; it did before as well. (Mended in turn 1161.)
Details in [REFERENCE-3D.md](REFERENCE-3D.md), "The headset: steering, seats, the view from above, the menu's blur, the grip".

## Turn 1156 — One chosen weather, and telephones lifted by hand in the headset

- **Date:** 2026-12-31
- **Area:** settings, weather, VR
- **Files:** `port/src/settings.*`, `menu.cpp`, `weather.*`, `port/resources/translations/*_ui.txt`, `port/vr/vr_play.*`, `port/3D/frame3d.cpp`, `models3d_draw.*`, `port/patches/char.cpp.patch` (new),
  `tools/models/propsmith/street.py`, `build.py`, `obj_400..402.glb`, `wpn_25.glb` (new)
- **Verified:** unit tests 12 of 12. Hidden game: the WORLD page with the setting on and off, levels started in clear sky, rain, fog and storm. The phone with the pretended headset, right hand in OpenGL and Vulkan, left hand
  in OpenGL: walking in does not answer, the ear does, the dialogue follows, the receiver goes back. Without a headset walking in answers as before. **Not tried in a real headset.**

**Asked for by the owner:** DYNAMIC WEATHER ON/OFF, with a choice of one weather when it is off; in VR, lift the receiver of a phone booth, and only at the ear does the mission or the dialogue start.
**Weather.** Off shows a second row, WEATHER, with eight kinds. The sky blends to the chosen one in 5 s and stays.
**Telephones.** The grip takes the receiver, which hangs on a cord of 1.5 m; held at the ear for 0.2 s it answers. Network games, replays and views from outside answer by walking in, as before.
Details in [REFERENCE-3D.md](REFERENCE-3D.md), "One chosen weather" and "The telephone in the headset".

## Turn 1157 — Cars stay solid in first person, and a cigarette in the headset

- **Date:** 2026-12-31
- **Area:** renderer, VR
- **Files:** `port/3D/models3d_draw.*`, `frame3d.cpp`, `port/vr/vr_play.*`, `tools/models/propsmith/weapons.py`, `build.py`, `wpn_26.glb`, `wpn_27.glb` (new)
- **Verified:** unit tests 12 of 12. The Medicar from its side in first person: see-through in the last release, solid now. The cigarette with the pretended headset: either hand in OpenGL, the right one in Vulkan at night, in a
  car and beside a pistol. **Not tried in a real headset.**

**Asked for by the owner:** an ambulance faded away as he walked up to it in first person; in VR the grip at the mouth should light a cigarette, the trigger draw on it and letting go of the grip throw it away.
**Cars.** The fade that clears the view of the camera behind the back also worked in first person. There it is off now, for cars and people.
**Cigarette.** As asked for; the smoke is breathed out when the trigger is let go. It changes nothing in the game itself.
Details in [REFERENCE-3D.md](REFERENCE-3D.md), "A car stays solid before the eyes, and the cigarette in the headset".

## Turn 1158 — First person: a steady gun, a burning car from inside; the sprite card in the view from above

- **Date:** 2026-12-31
- **Area:** first person, HUD
- **Files:** `port/3D/frame3d.*`, `models3d_draw.*`, `shader/post.frag.glsl`, `port/src/twin_stick.*`
- **Verified:** unit tests 12 of 12, shader check. The gun's motion measured per frame in a hidden game (`REG2_3D_FPDBG`), pictures of drawing, turning, strafing and shooting (Vulkan). The burning car: parked in
  flat Vulkan, driven with the pretended headset in OpenGL. The card: pointer on a parked car in both renderers, and off with sprites.

**Asked for by the owner:** smoother sway and movement of the gun in first person; something wrong with the picture while driving a burning car; the sprite preview in the top-down view with models.
**The gun.** It hung on the game's body, which turns in steps of a quarter of a degree and was a frame behind the camera: in a turn it shook by about 0.17 degrees. It now follows the view on a spring, trailing a little (0.02 degrees of shake left).
Drawing a gun takes about 0.3 s along an arc instead of 0.1 s, and another gun comes up from below; a shot does not wait for either. The headset is as it was.
**The burning car.** The heat shimmer bent the cabin as well; it now starts beyond it. Flames near the windscreen are smaller and thinner, and those a moving car drives through are left out around the driver.
**The card.** In the top-down view with 3D models, what the reticle is on shows its sprite above the radar, for the mouse, the pad and the keys' marker. People have none, as in the 3D view.
**Left.** Now and then a faint glow of a flame still shows over the glove box while driving. The pad's reticle and the keys' marker were not tried from above, nor any of this in a real headset.
Details in [REFERENCE-3D.md](REFERENCE-3D.md), "The gun follows the view, fire seen from the cabin, the card from above".

## Turn 1159 — Fog comes of the hour and the weather, with a slider of its own

- **Date:** 2026-12-31
- **Area:** weather, settings, renderer
- **Files:** `port/src/weather.*`, `settings.*`, `port/resources/translations/*_ui.txt`, `port/3D/shader/core.glsl`, `gather.glsl`
- **Verified:** unit tests 12 of 12, shader check. Hidden game: the WORLD page in Polish; the slider at 0 to 100 % at noon, dusk, night and dawn, in clear sky, light rain, rain and storm, and from above, in
  OpenGL and Vulkan; with DYNAMIC WEATHER on a night followed on the game's clock (fog from 0.15 at 22:00 to 1.15 at 3:54). Not looked at in a headset or on a phone.

**Asked for by the owner:** fog should not be a weather but an effect of the hour and the weather, and have its own slider while DYNAMIC WEATHER is off.
**Now.** Thickest at dawn, a mist in drizzle and rain, none on a fair afternoon; some mornings stay clear. With DYNAMIC WEATHER off: WEATHER (seven kinds) and FOG (0 to 100 %).
**Mended on the way.** Thick fog at night burnt out to white round the moon.
Details in [REFERENCE-3D.md](REFERENCE-3D.md), "Fog over any weather".

## Turn 1160 — The Zaibatsu of the Residential District's opening fetches his car again

- **Date:** 2026-12-31
- **Area:** original code (patch), traffic, camera
- **Files:** `port/patches/Ped.cpp.patch`, `port/3D/frame3d.*`
- **Verified:** hidden game, `ste` from the start, the people and cars logged every tick. Before: the car is fetched from above at 4:3 and 16:10, not at 16:9, and in the behind-the-back view at neither 4:3 nor 16:9.
  After: from above at 4:3 and 16:9 and behind the back at 16:9 it appears at (107.5, 127.5) about 2 s in, and he is driving it at about 3.6 s. Not tried: a network game, demos, other districts, a player who moves about.

**Asked for by the owner:** after the opening shootout a Zaibatsu car should come and hit a parked vehicle; find out why it does not.
**Why.** Nothing is missing from the script. The Zaibatsu is told to kill a Redneck by any means, and fetches a car when the target is more than four blocks off. The game puts that car just outside the view,
and the port's view is wider than the original's: the car stood some 27 blocks away and was recycled before he reached it. Behind the back the wide view also moved the passers-by whose flight decides whether he shoots
from where he stands, so he killed the target on foot.
**Now.** A gang member's own car is placed by the original 4:3 view (not in a network game), and the behind-the-back view is not stretched during a level's first three seconds.
**Left (solved in turn 1163).** The crash into the parked car was not seen in any run, before or after; the original `gta2.exe` was not run to compare. In those three seconds people and cars may appear about six blocks from the player.
Details in [REFERENCE-3D.md](REFERENCE-3D.md), under `REG2_3D_VIEWBOX`.

## Turn 1161 — First person: the gun swings as in a present-day shooter; a clean sleeve in the driver's seat

- **Date:** 2026-12-31
- **Area:** first person, headset, pedestrian models
- **Files:** `port/3D/gun_swing.hpp` (new), `frame3d.cpp`, `models3d_draw.*`, `port/tests/test_vr.cpp`, `tools/models/blender/build_ped.py`, `assets/models/peds/ped_158.glb`
- **Verified:** unit tests 12 of 12 (a new one for the swing), shader check. The gun's place measured per frame in a hidden game while standing, walking, running, strafing, turning and jumping, with a pistol,
  submachine gun, electro gun and rocket launcher; pictures of those, of putting a gun away and drawing another in mid-run, and of shooting in a run and the sights with the submachine gun and the shotgun (Vulkan). The sleeve: pretended headset in OpenGL, looking 70 to 100 degrees right in cars 12, 28, 46, 71 and 83.

**Asked for by the owner:** the ragged end of the driver's right arm at the sleeve, and a better, more modern swing of the weapon in first person.
**The gun.** It moves in a figure of eight with the steps, trails the look and the walk with weight, dips on landing, lowers its muzzle in a run and breathes while he stands. Shooting or aiming brings the muzzle up at once.
The body's own rocking no longer reaches it: in a run the gun came 8 cm nearer the eye, and a jump threw it 17 cm across the picture. Now a run moves it about 2 cm and a jump about 3 cm.
**The sleeve.** The gilet and the skin at its armhole now bend together.
**Left.** In the headset the driver's back goes into the seat in the narrowest cabins (seen in car 83; by measure also 10, 29, 32, 33, 49 and a few more): looking down at one's chest,
patches of the seat show. Nothing here was tried in a real headset.
Details in [REFERENCE-3D.md](REFERENCE-3D.md), "How the gun swings".

## Turn 1162 — Fog scatters light and shadows; no rain heard in the menu

- **Date:** 2026-12-31
- **Area:** renderer, weather, sound
- **Files:** `port/3D/shader/core.glsl`, `lighting.glsl`, `gather.glsl`, `port/src/weather.*`, `frame_loop.cpp`
- **Verified:** unit tests 12 of 12, shader check in its four modes. Hidden game: fog at 0, 50 and 100 % at 13:00 and 23:00, 3D view and from above in OpenGL, 3D view in Vulkan; the pause menu in heavy rain, whose log shows the
  sounds going off and on again. Not listened to, nor tried in a headset or on a phone; the cost in frame time was not measured.

**Asked for by the owner:** fog should scatter light and shadows, and the rain's samples should not play in the menu.
**Fog.** The thicker it is, the softer and fainter the shadows of the sun, the moon and the lamps. Lamps light things from all round and have a wider glow.
**Sound.** The rain went on behind the pause menu. It now stops there and comes back with the game; thunder is silent there too.
Details in [REFERENCE-3D.md](REFERENCE-3D.md), "Fog over any weather".

## Turn 1163 — The Residential District's opening plays as in the original: the Zaibatsu hits the parked car

- **Date:** 2026-12-31
- **Area:** original code (patch), traffic, camera
- **Files:** `port/patches/char.cpp.patch`, `port/patches/Camera.cpp.patch`, `port/patches/Game.cpp.patch`, `port/patches/Ped.cpp.patch`, `port/src/opening.hpp`, `port/3D/frame3d.*`
- **Verified:** the original `gta2.exe` (9.6f) and the port, both hidden, compared tick by tick (random stream, people, cars). With the script version that exe has, from above at 4:3 the random stream is the same for all 600 ticks
  compared; in first person with the owner's settings for the first 180. With the V10.3 script the port normally loads, the car hits the parked one in all five views tried: from above at 4:3 and 16:9, behind the back at 16:9 and 21:9, first person.
  Not tried: a player who moves about, a network game, demos, other districts' openings, a phone or a headset.

**Problem.** After turn 1160 the Zaibatsu fetched his car but drove away north without hitting anything.
**Why.** `Char::CanReachTile()` returns a variable that is never set on one of its four diagonals. In the original the register happens to hold "reachable"; clang's build answered "blocked" each time. The Redneck
therefore walked round the parked car, and the Zaibatsu had no reason to turn into the square. Besides, the mouse's aim, the zoom and the wide view moved the box the game spawns people by, and in first person a stray passer-by killed the Redneck first.
**Fix.** The diagonal sets its result. For a level's first six seconds the game's steps use the original's view box (`PortOpening`); it replaces turn 1160's three-second rule. The picture drawn is not changed.
**Left.** With the V10.3 script the script lets the Redneck go 8 ticks earlier than with the 9.6f one, so the crash comes about half a second sooner than in a 9.6f game. In the first six seconds people and cars may appear about six blocks from the player.

## Turn 1164 — The headset: a dead zone on the steering wheel, a steady aim dot, lamps lit at once, a third fewer pixels, path tracing in no mode

- **Date:** 2026-12-31
- **Area:** renderer | input
- **Files:** `port/vr/vr_logic.*`, `port/vr/vr_play.cpp`, `port/vr/xr_session.cpp`, `port/3D/pass3d.*`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.*`, `port/3D/shader/models_sprite.vert.glsl`, `port/src/particles.*`, `port/src/settings.*`, `port/resources/translations/*_ui.txt`, `port/tests/test_vr.cpp`
- **Verified:** the pretended headset and the pretended OpenXR runtime (OpenGL and OpenGL ES, 894 frames each, 0 errors); `test_vr` all passed; `check_shaders` all sound. Not tried in a real headset.

**Problem.** The steering wheel had one degree of play, and the Schmidt turned about a fifth more than a Romero at the same angle and speed, with a smaller rim as well. The aim dot sank into slanting walls, bodies and cars, and
went out when the place aimed at was too near to head for. Lights the view had left out faded in from dark when the head turned to them. Each eye was drawn with a symmetric lens, about 1.45 times the pixels it shows.
**Fix.** `SteerFeel` takes the play from the new option WHEEL DEAD ZONE (0 to 20 degrees, 6 to begin with), starts from its edge without a jump, and is about a third gentler about the middle; the Schmidt, the two Land Roamers,
the Truck Cab and small rims are gentler again. The whole turn is still there at the stop. `StillWheel` never jumps under the hands. `Quad::mNearer`: the dot's depth is that of a place half a cell nearer, no budget drops it, and it
stays at the end of the ray when there is no point to head for. `SmoothLights`: a light that comes back into view (`sUnseenLights`), or comes in while the view turns, is lit at once. `SetEyePart`: a scissor keeps the passes to what
the eye sees and 2.5 % around it (OpenGL only). `EyeScale`: when the card needs more than 86 % of the headset's frame, the eyes' pictures shrink in steps to 70 % at least, and come back after calm seconds. PATH TRACING is off in
CLASSIC, RE-G2 and MODERN, and a saved profile loses it once (`port_path_tracing_1164`); switched on again it stays.
**Measured.** Schmidt, wheel at 4 degrees: 3 degrees of turn a second before, none now; at 20 degrees the steering is 0.103 before, 0.039 to 0.052 now. The card's time at 2476x2594 an eye (RX 9070 XT, a night street, both eyes): world 3.5 to 2.9 ms,
post 2.7 to 2.1 ms, sky 0.8 to 0.5 ms; the whole frame about 10 to 20 % less.

## Turn 1165 — The Vulkan headset saves pixels too, nothing before the eyes in first person, a way out of the VR menu, options for fingers

- **Date:** 2026-12-31
- **Area:** renderer | input | ui
- **Files:** `port/3D/vk3d*`, `port/3D/pass3d.cpp`, `port/vr/xr_session.*`, `port/vr/vr_play.cpp`, `port/vr/vr_wrist.inl`, `port/vr/vr_menu.cpp`, `port/3D/tpphud.cpp`, `port/3D/frame3d.cpp`, `port/src/minimap.cpp`, `port/src/menu_modern.inl`, `port/src/menu_shell.*`, `port/src/menu.*`, `port/src/pause_menu*`, `port/src/touch_controls.*`, `port/src/settings.*`, `port/compat/src/pad.cpp`, `port/resources/translations/*_ui.txt`, `tools/vr/mock_runtime.cpp`
- **Verified:** the pretended headset and the pretended OpenXR runtime (OpenGL, OpenGL ES, Vulkan on Linux, and the Windows build under Proton: 1494 frames, no errors); the 12 tests; `check_shaders` all sound; the menu at 1920x1080, 800x600 and a phone's 2400x1080 in ten languages, by keys and by fingers. Not tried in a real headset, on a real phone or on real Windows.

**Problem.** Turn 1164's savings were for OpenGL only, and the Windows build draws the headset with Vulkan. In first person the aimed sprite was drawn a second time on the layer before the eyes. The VR menu had no visible way out of its
settings. The options stood in the middle 640 units of any screen with 15-unit rows, 13 dp on a phone, in 14 categories.
**Fix.** Vulkan draws and computes only the eye's part and paces its size by the card's clock. The layer is off in first person; messages go over the left wrist (MESSAGES). An X in every header, and the controller's menu button, close
the menu. MENU STYLE NEW's options take the screen's width: seven categories, their pages as buttons, larger rows and letters, a button either side of each value, drag scrolling. CLASSIC is as it was.
**Measured.** Vulkan, RX 9070 XT, 3070x2911 an eye: world 2.2 to 1.97 ms, gather 2.6 to 2.08, post 0.27 to 0.20, about 14 % of the frame.
**Found on the way.** `Sizes()` read the game's camera in the main menu, where there is none, and a tap on OPTIONS there ended the game; it takes the screen's density now.

## Turn 1166 — Picture tubes on the dashboard of three cars, needles that show the speed

- **Date:** 2026-12-31
- **Area:** models | renderer
- **Files:** `tools/models/carsmith/interior.py`, `port/3D/models3d.*`, `port/3D/models3d_draw.*`, `port/3D/frame3d.cpp`, `port/3D/shader/models.frag.glsl`, `assets/models/cars/*.glb`
- **Verified:** hidden game, first person at noon and at night, standing and driving, a damaged car, Vulkan, OpenGL and the low profile; the pretended headset (OpenGL); the 12 tests; `check_shaders` all sound; `carcheck` and `cabincheck` 0 flagged. Not tried in a real headset or on a phone.

**Problem.** A player's remark: GTA2 is retro-futuristic, and the cars looked merely old. The bodies follow the renders already (turns 1120 and 1153); the cabins were plain forties and fifties, with needles that never moved.
**Fix.** A trial on three cars. Romero: an amber terminal and a radio. Cop Car: a green terminal and a scanner. GT-A1: a cyan arc, a red picture of the car's state and a violet radio. The speed on them is the car's own, and so is that of the needle on the speedometer.
The build made every car model anew, so the two live needles are in all of them; only the tank's board, which is built elsewhere (`turret.py`), has none.
**Left.** Tubes for the other cars wait for the user's word: a line each in `TUBES` and a rebuild. The driver's right hand hides part of the lower tube, most of all in the GT-A1. The scanner and the radio are pictures only.

## Turn 1167 — Effects made anew as particles, lamp shadows from the open side of a wall, holsters by the grip, the pair loads at the belt

- **Date:** 2026-12-31
- **Area:** renderer | vr | settings
- **Files:** `port/3D/particles3d.*`, `port/3D/shader/particles.*`, `port/3D/vulkan3d/particles*`, `port/3D/vk3d.cpp`, `port/3D/models3d_draw.*`, `port/3D/frame3d.*`, `port/3D/pass3d.*`, `port/3D/effect_pixels.hpp`, `port/src/particles.*`, `port/src/fire_smoke.*`, `port/src/blastextras.cpp`, `port/src/settings.*`, `port/vr/vr_play.*`, `port/vr/vr_wrist.inl`, `tools/effects/make_particles.py`, `port/resources/particles.png`; `port/src/effect_looks.*` deleted
- **Verified:** hidden game in Vulkan and OpenGL: every effect by day, fire, blast and flamethrower at night and with path tracing (fire and flamethrower), the sprites with the option off and from above; the pretended headset in OpenGL: the flamethrower in two poses, holsters and pair. Not tried in a real headset or on a phone; the pretended headset gives black dumps in Vulkan, with the build before this turn too.

**Problem.** A player's remarks: with every weapon in hand a gun could not be put behind the back, the next one came instead; two pistols cannot be loaded by hand; at night strange shadows at houses, mostly Downtown, as if the
light stood inside; the flamethrower's flame came out beside the barrel; and all effects were to be made anew as particles, cheap, with the original sprites kept for the classic picture, the view from above and an option.
**Fix.** One particle engine for the eye views in place of `PortEffectLooks`; PARTICLE EFFECTS on the EFFECTS page. Jets start at the muzzle as drawn this frame. The shadow of a lamp in or behind a wall is seen from the open side; no lamp moved.
In the headset letting go of the grip puts the gun away (GRIP switches it), and both pistols load when both are lowered to the belt.
**Left.** The tune of the effects in a real headset is for the user's eye. Turn 1007 still dims lamps that stand inside houses; it was not changed.

## Turn 1168 — Shots as particles: flash, tracer, dust and sparks where a bullet ends

- **Date:** 2026-12-31
- **Area:** renderer
- **Files:** `port/3D/particles3d.*`, `port/3D/frame3d.cpp`, `port/src/gun_fx.cpp`
- **Verified:** hidden game: pistol, machine gun and shotgun from the eyes and from behind, by day and at night, at a wall, the street, cars and people, in Vulkan and OpenGL; the pretended headset (OpenGL); PARTICLE EFFECTS off and the view from above as before; the 12 tests; `check_shaders` all sound. Not tried in a real headset or on a phone.

**Problem.** After turn 1167 the shots still had the old quads: a star at the muzzle, a flat streak, and sparks on the road where the game puts them, or nothing at all where a shotgun's pellet struck a wall.
**Fix.** `Muzzle`, `Tracer`, `Impact` and `Scrape` in the particle engine; `EndShots` finds what each bullet struck. The same option, PARTICLE EFFECTS, brings the old ones back.
**Left.** No holes stay in walls. Rockets keep their blast, the electric arcs the game's pictures.

## Turn 1169 — Picture tubes in every car, each with its own set, there only for the car the player sits in

- **Date:** 2026-12-31
- **Area:** models | renderer
- **Files:** `tools/models/carsmith/tubes.py`, `tools/models/carsmith/interior.py`, `tools/models/carsmith/turret.py`, `port/3D/models3d_draw.*`, `port/3D/models3d_lod.inl`, `port/3D/models3d_casters.inl`, `port/3D/frame3d.cpp`, `port/3D/shader/models.frag.glsl`, `assets/models/cars/*.glb`
- **Verified:** hidden game, first person in every car with a cabin (Vulkan); a few of them driving, at night, in OpenGL, the low profile and the pretended headset; getting in and out; `check_shaders` all sound; `carcheck` and `cabincheck` 0 flagged. Not tried in a real headset or on a phone.

**Problem.** The user liked the trial of turn 1166 and asked for the other cars, no two alike, and for tubes that cost nothing until somebody gets in.
**Fix.** `tubes.py` holds a line per car: six cases, six places, ten colours, ten pictures. New pictures: an oscilloscope, a compass, a taximeter for the taxis, two columns, a large speed. The renderer skips a set's meshes for every car but the player's, and a mesh is uploaded when it is first drawn. The tubes warm up as he sits down.
A set is moved or made smaller until the windscreen's frame hides none of it (`in_sight`).
**Measured.** The share of the view through the windscreen changed by 5 points at the most (six cars less, one more).
**Left.** The driver's right hand hides part of some lower tubes. The radar, the radio and the oscilloscope are decoration.

## Turn 1170 — The driver's hands lie on the steering wheel with straight wrists

- **Date:** 2026-12-31
- **Area:** peds
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/frame3d.cpp`
- **Verified:** hidden game: 20 cars from the driver's eyes, the wheel turned both ways in four of them, the tank, getting in and out, from outside, Vulkan and OpenGL; the 12 tests. Not tried in a real headset or on a phone.

**Problem.** The user's report: the hands that hold the wheel are bent horribly. The elbow hung right under the hand, so the forearm came up along the rim, while the fingers always pointed ahead, across it: the wrist had a right angle in it.
**Fix.** `GripWheel` puts the hands lower, near twenty past eight and twenty to four, and in the tank, where the thighs are in the way, at the middle. `HoldWheel` turns the hand round the rim and a little across it after the forearm, lets the elbow out a little, lays both bones along the elbow's hinge and shares the hand's turn with the forearm (`vr_arm.hpp`). The hand that goes up in a turn lets the rim run on sooner.
**Measured.** The wrist's bend with the wheel straight, in 16 cars: 27 to 47 degrees. With the wheel turned as far as it goes: 58 at the most.

## Turn 1171 — Hands at nine and three, two pistols aimed together, a navigation tube and the radio station's name

- **Date:** 2026-12-31
- **Area:** peds | models | renderer
- **Files:** `port/3D/frame3d.cpp`, `port/3D/models3d_draw.*`, `port/3D/gun_swing.hpp`, `port/3D/radar3d.*`, `port/3D/shader/models.frag.glsl`, `port/src/minimap_look.cpp`, `port/src/minimap_internal.hpp`, `port/src/pause_menu.*`, `port/src/radio_dial.*`, `port/tests/test_vr.cpp`, `tools/models/carsmith/tubes.py`, 18 of `assets/models/cars/*.glb`
- **Verified:** hidden game: the wheel turned both ways in four cars and the tank; two pistols walking, running, aimed and firing, from the eyes and from outside; 17 of the 18 navigation tubes seen in the game's window, most of them whole, some only in part; the station changed with the pad; Vulkan, OpenGL, the low profile, night, the pretended headset; the 12 tests; `check_shaders` all sound; `carcheck` and `cabincheck` 0 flagged. Not tried in a real headset or on a phone.

**Problem.** The user's remarks: the hands should hold the far left and right of the wheel; the walk with two pistols looked poor and AIM brought up only one of them; some cars should have a screen with the minimap, and the radio should name the station that really plays.
**Fix.** `GripWheel` at nine and three with the elbows further out. Both pistols come in towards the middle at the aim, the reticle stays between them, and each arm swings by itself. A new tube, `map`, in 18 cars, with the radar's route to the waypoint or the mission. The radio's tube has the name and the frequency of the station.
**Measured.** The wrist's bend, the average over a straight and a fully turned wheel in five vehicles: 33 to 40 degrees, 60 at the most.
**Left.** The dark fold painted into the crook of the elbow shows when the driver looks far to the right; it was there before.

## Turn 1172 — Joints that stay within a body's range, and a checker for them

- **Date:** 2027-01-01
- **Area:** peds
- **Files:** `port/3D/joint_limits.hpp`, `port/3D/models3d_draw.*`, `port/3D/ped_physics.cpp`, `port/3D/frame3d.cpp`, `port/vr/vr_arm.hpp`, `port/tests/test_joints.cpp`, `port/tests/test_ped_physics.cpp`, `port/CMakeLists.txt`, `tools/audit/jointcheck.py`
- **Verified:** 13 of 13 tests; hidden game: 12 scenes measured before and after; four vehicles, six guns from the eyes and from outside, two pistols in OpenGL and Vulkan, the pretended headset. Not tried in a real headset or on a phone.

**Problem.** Bodies were posed without knowing how far a joint goes: wrists bent sideways at the wheel, elbows folded across their hinge while boarding, a fallen body's knees went sideways and its trunk flipped as it got up.
**Fix.** Ranges for every joint and a checker in the game (`joints`, `knock`). The driver's elbow is searched for, limits ease in instead of clamping, the collar bone helps a reach, the arm solver keeps clear of the trunk, and the rag doll has hinges and cones. A body under a net or a roof no longer freezes half way down.
**Measured.** At the wheel the wrist was out of range in 54 to 58 % of the poses (to -59 degrees, the limit is -32); now in none for drivers near the camera and 3 to 5 % for far ones. With a lowered pistol: about 98 % before, none now. A fallen body's knees and elbows went up to 107 degrees sideways; now more than 20 degrees out in a few per cent of the poses. Cost: about 10 us for each near driver.
**Left.** See the end of "How far a joint goes" in REFERENCE-3D.md.

## Turn 1173 — Getting up keeps to the sprite's frames

- **Date:** 2027-01-01
- **Area:** peds
- **Files:** `port/3D/frame3d.cpp`, `port/3D/models3d_draw.*`
- **Verified:** 13 of 13 tests; hidden game: 8 knock-downs of the player logged picture by picture against the game's state, 8 more seen as strips, hit from the front and from behind.

**Problem.** The user's rule: animations go with the sprite's frames and the game's logic is not touched. The sprite stands up in one step, but the rag doll (since turn 1108) began to get up only then and took 0.6 s, while the game already let him walk and shoot.
**Fix.** `PedGathers` reads the game's count of the lying ticks; the body gathers itself in the last 7 of them. Nothing is written to the game.
**Measured.** On his feet 0.15 s after the sprite, 0.6 s before. The fall was in step already: flat by the sprite's frame 6 of 7.

## Turn 1174 — The pistol held as in a shooter, and the Schmidt's steering in the headset

- **Date:** 2027-01-01
- **Area:** peds | input | cars
- **Files:** `port/3D/models3d_draw.cpp`, `port/vr/vr_logic.*`, `port/vr/vr_play.cpp`, `port/tests/test_vr.cpp`, `tools/models/carsmith/interior.py`, `assets/models/cars/car_001.glb`, `car_036.glb`
- **Verified:** hidden game: the pistol standing, firing, walking, running, looking up and down, aiming, in Vulkan and OpenGL; six other guns and the change to the pistol; the Schmidt's turn measured step by step at 5 angles and two speeds with the pretended headset. Not tried in a real headset.

**Problem.** The user's remarks: the pistol in first person should be held more as in a shooter; the Schmidt is harder to drive in the headset than other cars.
**Fix.** The pistol has its own place in the view, near and low on the right, with the forearms from the lower corners, also through the sights. The Schmidt's steering wheel has its own curve, and the driver sits right behind it.
**Measured.** The Schmidt's turn a step at full speed, the wheel at 9 / 40 / 80 degrees: 0.0001 (at 8) / 0.0198 / 0.0740 before, 0.0019 / 0.0212 / 0.0584 now; the Romero 0.0006 / 0.0203 / 0.0467.

## Turn 1175 — The armpit of a pedestrian who waves back

- **Date:** 2027-01-01
- **Area:** peds | vr
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/frame3d.cpp`, `tools/models/pedshoulders.py` (new), `tools/models/blender/build_ped.py`, `assets/models/peds/ped_*.glb`
- **Verified:** hidden game, a test body held in the wave, close up from up to five sides, some twenty looks on all four bodies; both hands up; walking and aiming a pistol and a shotgun beside the previous release; the hero at two steering wheels and looking down at himself in the pretended headset; pistol and shotgun in first person. Not tried in a real headset.

**Problem.** The user's remark: in the headset a pedestrian who waves back tears his armpit.
**Cause.** The rig turns the arm about a point at the very top of the shoulder, so a raised arm stood out over it, and the skin went over from the trunk to the arm within 9 cm, so it folded into itself. The woman's sports top also had scraps on the arm.
**Fix.** A raised arm turns about the middle of the shoulder; the skin between the trunk and the arm goes half of the way; the weights are spread along the cloth, and a vest goes with the shirt under it. The wave itself has the elbow under the shoulder and the forearm up.
**Left.** The player's gilet keeps its own armhole: with the arm held far out a small dark slit shows in front of it, as before.

## Turn 1176 — Replays that keep everything the player does

- **Date:** 2027-01-01
- **Area:** replay | controls
- **Files:** `port/src/step_input.cpp/.hpp` (new), `port/patches/InputRecorder_67F8B0.cpp.patch`, `port/src/playextras.cpp`, `twin_stick.cpp`, `shot3d.cpp`, `view.cpp`, `settings.cpp`, `game_hooks.cpp`, `frame_loop.cpp`, `gore.cpp`, `port/compat/src/pad.cpp`, `port/vr/vr_play.cpp`, `port/3D/frame3d.cpp/.hpp`, `tools/audit/replaycheck.py` (new)
- **Verified:** games recorded and played again in a new process, every step's player, peds, cars and camera box compared: walking in the 3D view, from above and with TWIN STICK, aiming, the stick alone, the weapon wheel, the mouse, keys, nine guns in first person (OpenGL and Vulkan), a car with pedals and stick half-way in ORIGINAL and MODERN handling, and playback with other control and zoom options. 0 of 410-770 steps differ in each. Two demos of 1999 and a recording of turn 1175's build give the same pedestrians on the same steps in that build and in the new one. Not tried: a real gamepad, Windows, Android, a headset.

**Problem.** Open item 48: a replay held the original's buttons only. A game played in the 3D view, with a stick pushed half-way or with a trigger pressed a little went out of step when it was played again, or the file was empty.
**Fix.** A second file beside the replay (`test\replay.step`) has a sample a step of what the step reads: sticks, pedals, mouse, the view's direction, the point under the crosshair, the muzzle, the wheel's weapon. While a replay's step runs, the same functions give these values instead of the devices'. An empty recording now gets one record, so it can be read.
**Limits.** Single player only. The window should have the same shape for playback, as the camera's box decides where traffic appears. A headset's hands are not recorded.

## Turn 1177 — Vulkan beside OpenGL: where the pictures differ, and what one walk would save

- **Date:** 2027-01-01
- **Area:** vulkan | tools
- **Files:** `port/3D/pass3d.cpp`
- **Verified:** paused frames of both renderers at several places by day and at night; CPU times while moving, hidden game on an RX 9070 XT. Not measured on other cards.

**Problem.** Open item 21: the renderers' pictures were further apart than their limits, and three passes still walked over the models by themselves.
**Cause.** `glworld` and `glmodels` read a half-float target as bytes and gave a black picture: that was the whole of the 9-69/255. The rest by day is the bounced light traced with hardware rays, which only Vulkan has.
**Fix.** `DumpWorldTarget` reads such a target as floats. With `REG2_3D_RAYS=0` the models are 0.21-1.37/255 apart (limit 1.6) and the finished pictures 0.24-1.02 (limit 3). With rays the finished pictures differ by 3.2-6.0 by day and 0.5 at night, as intended.
**Walks.** Milliseconds of CPU a frame: far sun map at most 0.01, mirror 0.01-0.06 (0.18 at worst), near maps 0.12-0.27, lamps up to 0.08, colour 0.22-0.30. Joining the first two with the colour pass would win nothing, so they stay.

## Turn 1178 — Pedestrians on ramps

- **Date:** 2027-01-01
- **Area:** peds
- **Files:** `port/3D/models3d_draw.cpp`
- **Verified:** four ramps of the third map, some twenty pedestrians on each: pictures from the side and the distance between every planted foot and its ground.

**Problem.** Open item 52: only the player's own walk on ramps had been looked at. Beside a ramp a pedestrian's leg reached down over its edge, up to 66 cm from a ground it could not touch.
**Fix.** A foot looks for ground at most 31 cm above or below the body (`kFootStep`), which has every slope and kerb in it. Feet more than 1 cm off their ground: at most 0.06 % of the measurements, the worst 7 cm.
**Left.** On the ramps drawn as steps (turn 1007) feet stand on the plane through the steps' edges and so up to one step's height over the back of a tread. Putting them on the treads was tried and taken out: the depth buffer holds that plane, and it cut the soles off. It would take steps of real geometry.

## Turn 1179 — The jump over a car from the player's own eyes

- **Date:** 2027-01-01
- **Area:** peds | weapons
- **Files:** `port/3D/models3d_draw.cpp`
- **Verified:** hidden game, the player jumping over a car in first person bare-handed and with nine weapons, before and after, looking ahead; bare hands and some of the guns also looking down and in Vulkan. Not tried in a headset, whose eyes do not go with the pose.

**Problem.** The user's remark: in first person a jump over a car with a gun pushed the arm into the camera. With bare hands the shoulder and the collar filled the picture; with a submachine gun the forearm lay across it, and most weapons sank out of it until after the landing.
**Cause.** `VaultAnim` lifts the pelvis by 66 cm and leans the trunk forward. The view does not follow that fast, so the eye was inside the body. The plain jump has kept the trunk still since turn 1161, the vault did not.
**Fix.** Before the player's own eyes the vault moves the legs and bare arms only. The eye still goes up with the jump, and the third-person body jumps as before.

## Turn 1180 — The application's icon: GTA 2 3D

- **Date:** 2027-01-01
- **Area:** tools | android
- **Files:** `port/resources/make_icon.py` (new), `port/android/icons.py`, `port/resources/reg2.ico`, `docs/images/icon_3d*.svg` (new), `port/CMakeLists.txt`
- **Verified:** every size of the icon is in the built exe and the launcher's picture in both APKs. Not looked at on Windows or on a phone.

**Change.** The exe and the Android app have the badge of the original game's 32x32 icon (`Icon_1.ico`), traced as lines, with 3D under it in the game's large message font (`assets/fonts/bil_f6.ttf`). The 16-pixel size is drawn by hand. To make them again: `make_icon.py`, then `port/android/icons.py`.
**Found.** A new `reg2.ico` did not reach an exe that was built before, as the resource compiler names no dependencies. `resources.rc` now depends on it.
**Left.** The Linux packages and the welcome screen keep the reG2 logo.

## Turn 1181 — By the steering wheel in the headset the handling is always MODERN

- **Date:** 2027-01-01
- **Area:** cars | input
- **Files:** `port/vr/vr_play.cpp`, `port/src/playextras.cpp`, `port/src/settings.cpp`
- **Verified:** hidden game with a pretended headset, VEHICLE HANDLING ORIGINAL: original in the car and with the gas alone, modern once the wheel turns and after it is let go, original again when the stick steers. With MODERN set it stays modern throughout. Not tried in a real headset.

**Problem.** The user's remark: driving by hand with the wheel works much better with the MODERN handling, so it should always have it. Without the wheel the player's own setting should stay.
**Fix.** `PortVRPlay::WheelDrives` is true from the first turn of the rim until the stick steers, the player gets out or the view changes. `LiveInputs` adds the MODERN bit of the step's inputs then, and the setting itself is not touched. The STEERING WHEEL help says so, in all languages.

## Turn 1182 — The sticks and the beam no longer fight in the headset's menus

- **Date:** 2027-01-01
- **Area:** input | frontend
- **Files:** `port/vr/vr_menu.cpp`, `port/vr/vr_play.cpp`
- **Verified:** hidden game with a pretended headset, a hand shaking by 0.8 degrees on the options while the right stick is pushed six times: the old build stayed on one row from the third push to the sixth while the page scrolled, the new one moves one row each time. A held stick goes on to the end of the list, a push leaning aside changes no value, the map still moves with the right stick.

**Problem.** The user's remark: in the headset's menus the stick and the pointer fight when a list is scrolled, and the options jump. The right stick turned the wheel, which moved the chosen row and the page, and the next shake of the hand chose the row that had come under the beam.
**Fix.** They take turns: a push of a stick puts the beam away, a clear move of the hand brings it back. Either stick goes through a menu, one way at a time, and held up or down it goes on by itself.

## Turn 1183 — Pictures of the headset's controllers with what each control does

- **Date:** 2027-01-01
- **Area:** frontend
- **Files:** `port/resources/pad_pics.py`, `port/resources/vr_*.png`, `port/src/pad_layout.cpp`, `port/src/menu.cpp`, `port/src/menu_modern.inl`, `port/vr/xr_session.cpp`
- **Verified:** the page looked at in a hidden game with a pretended headset: all four controllers, on foot and in a car, the three views, the sticks changed over, both menu styles, English and Polish. The detection of the controllers was not tried with a real headset.

**Change.** In place of the two columns of text there are the controllers themselves, drawn in the same line as the pads of GAMEPAD LAYOUT: Quest and Rift, Index, Windows Mixed Reality and Vive, picked by what the headset reports. The new page VR CONTROLLERS is in the options as well. The text about throwing a grenade had no translation in seven languages; it has now.

## Turn 1184 — The rocket goes in from behind, guns have weight and bulk in the headset, calmer wrists

- **Date:** 2027-01-01
- **Area:** weapons | input | peds
- **Files:** `port/vr/vr_logic.cpp`, `port/vr/vr_logic.hpp`, `port/vr/vr_play.cpp`, `port/vr/vr_arm.hpp`, `port/3D/models3d_draw.cpp`, `port/tests/test_vr.cpp`, `tools/models/propsmith/weapons.py`, `assets/models/weapons/wpn_2.glb`, `wpn_23.glb`, `wpn_32.glb`, `assets/models/objects/obj_202.glb`
- **Verified:** all 13 `ctest` tests; hidden games with a pretended headset and pictures of each step: a rocket in from behind, fired, thrown out; the tank by B, when empty and put back; a shotgun, the launcher and a pistol against a wall; two pistols and a free hand against each other; all eleven weapons in the headset and in first person with the joint checker. Not tried in a real headset.

**Problem.** The user's remarks: the rocket should go into the launcher from the rear and the flamethrower's tank should come off; guns in the headset should collide with the hands and the surroundings and have weight; wrists are sometimes contorted and fingers lie badly, in the headset and in first person.
**Fix.** The launcher is redrawn with an open rear end and loaded there. The tank drops when it is empty: the trigger was still held then, and only a new pull threw a magazine out. Each gun has a bulk and a weight (REFERENCE-3D.md, "a gun's bulk and weight"). The forearm takes the turn that the wrist cannot. New holds for the pump, the tank, the pistol and the shocker.
**Measured.** The turn left on the wrist, 20,000 natural poses: at most 133 -> 34 degrees, over 40 degrees in 45 % -> none. First person, the aimed pistol's left wrist to the little finger 57 -> 25 degrees (the limit is 32), the shocker's 36 -> 32. The wall test first failed with a shotgun (places 5.5 cm apart let a wall through); it holds at 3.4 cm. Cost 6 to 36 microseconds a frame.
**Left.** The whole turn of the forearm is still past its range in many poses in the headset (up to 153 degrees of 85): the player's own shoulder is not known. It shows at the elbow, not at the wrist. How heavy the guns feel wants a real headset.

## Turn 1185 — The hand lies along a gun's grip: a straight wrist with the pistols

- **Date:** 2027-01-01
- **Area:** weapons | peds
- **Files:** `port/3D/models3d_draw.cpp`
- **Verified:** all 13 `ctest` tests; hidden games and pictures: every weapon in the headset (pretended) from four sides and in first person at the hip, up, down and over the sights; the joint checker. Not tried in a real headset.

**Problem.** The user saw no improvement with the pistols after turn 1184: the wrist is still bent, could the grip itself be better. The joint checker had passed it, as its limits are what a wrist can do and not what it does at rest. The hand was turned outwards on the grip by 14 degrees while the forearm comes from the same side, and the fingers only reached the front of the grip.
**Fix.** The hand is turned the other way and lies along the grip, with three fingers round it. In first person the left hand over the fist was set out anew and the forearm of a hand on a grip comes up flatter.
**Measured.** The headset, a pistol held out straight: the wrist's bend to the back 18 -> 1.5 degrees. First person, the pistol over the sights: the right wrist 36 to the back and 28 to the side -> 13 and 21, the left one 13 and 25 -> 11 and 17. The long guns' right wrist to the side 32 -> 21.

## Turn 1186 — A test measures the hands on the guns and sets them out

- **Date:** 2027-01-01
- **Area:** weapons | peds | tests
- **Files:** `tools/audit/gripcheck.py`, `port/vr/grip_check.hpp`, `port/vr/hand_fit.hpp`, `port/3D/models3d_draw.cpp`, `port/3D/models3d_draw.hpp`, `port/3D/frame3d.cpp`, `port/tests/test_vr.cpp`
- **Verified:** `gripcheck.py`: 0 of 24 holds past the limits (8 weapons at the hip, over the sights and in the pretended headset); the `ctest` suite with a new test of the measure itself; pictures of every gun. Not tried in a real headset.

**Problem.** With the pistol the thumb of the second hand went into the first one. The user asked for a test that looks at the vertices and the skeleton and sets the grips out by itself, instead of pictures looked at by eye.
**Found.** 24 of 24 holds were past the limits: the pistol's left thumb 16 mm inside the right hand, its other fingers up to 16 mm, the right palm 10 to 12 mm inside every grip and the thumbs 6 to 10 mm. The hands were closed by bones with a thickness, and the left one on the pistol did not know that the right one was there.
**Fix.** The game measures the skin against the gun and the other arm, and a script checks the limits and searches for better numbers. The left hand on the pistol and the shocker is closed on the gun and the right hand together; it now lies under the fist with its thumb up along the near side. The right hand has its own place on each gun. The trigger finger is kept clear of the gun bone by bone.
**Also.** The test command `weapon` now takes the gun in hand; the game itself changes the weapon only from empty hands.
**Seen.** With eight games starting at once under the GL renderer one of them often ended inside Mesa (`amdgpu: command stream overflowed`). It did not happen with a game on its own; the script starts that game again.

## Turn 1187 — A low elbow under the machine pistols, and two pistols that part without aiming

- **Date:** 2027-01-01
- **Area:** weapons | peds | input
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/frame3d.cpp`, `port/3D/frame3d.hpp`, `port/src/shot3d.cpp`, `port/src/shot3d.hpp`, `port/src/step_input.cpp`, `port/src/step_input.hpp`, `tools/audit/gripcheck.py`
- **Verified:** `gripcheck.py` 0 of 24 past the limits with the new one for the elbow; a recording and its replay with the same 16 headings; the headings of the shots logged in first and third person, with and without AIM, and in the pretended headset; the `ctest` suite; pictures. Not tried in a real headset.

**The elbow.** The left hand round the magazine of the SMG and the silenced SMG lay level, so the forearm came in level from the side and the wrist was wrung. The hand leans now with its wrist low (47 degrees, the launcher's front grip 38). The wrist in first person: 13 to the palm, 16 to the thumb and 26 of twist before, 1, 8 and 4 now.
**The pair.** Since turn 1068 both shots went to the point under the crosshair at all times. The user wants the original's fire without aiming. The two shots leave twelve degrees either side of the line, the original's own angle; with AIM held both go to the one point. First person counts as aiming only while AIM is held.

## Turn 1188 — The left thumb closes round the magazine and the launcher's front grip

- **Date:** 2027-01-01
- **Area:** weapons | peds
- **Files:** `port/3D/models3d_draw.cpp`, `tools/audit/gripcheck.py`
- **Verified:** `gripcheck.py` 0 of 24 past the limits with the new one for the thumb; close pictures of the SMGs and the launcher from both sides; the `ctest` suite. Not tried in a real headset.

**Problem.** After turn 1187 the left thumb stood off backwards from the magazine, at the trigger guard. The check had passed it: it took the nearest point of the whole thumb, and the root of it touches, and it counted the other hand as something held.
**Fix.** `kFitWell` has a place for the end of the thumb, as the grips have: behind the magazine and round to the far side, where the fingers come to meet it. The check measures the last 12 mm of the thumb against the gun alone, and on which side of the magazine it ends.

## Turn 1189 — The arm with a gun hangs loose at rest

- **Date:** 2027-01-01
- **Area:** peds | weapons
- **Files:** `port/3D/models3d_draw.cpp`, `port/vr/vr_arm.hpp`
- **Verified:** pictures before and after of the pistol, the pair, the SMGs, the launcher, the shotgun and the flamethrower from the front, the side and behind, standing; the SMG and the launcher walking and running; `gripcheck.py` and the `ctest` suite. Not tried in a real headset.

**Problem.** The user's picture: the arm that holds the SMG looks tense while he just stands there. Its elbow stood out to the side and the hand came back in to the thigh.
**Cause.** Two things. The rest pose folded that elbow twice as far as the free arm's and turned the hand in. And the solver that lays the arm to a hand on a gun (`PortVRArm::Solve`) likes an elbow out to the side, which is right for a raised arm.
**Fix.** The rest pose is close to the free arm's (`kTwoHandRest`, and the one-handed terms at `restHold`). While the gun is down, the elbow looks back instead of out (`Arm::mOut`, `mBehind`). The launcher keeps a little more fold, as its tube goes up along the arm.

## Turn 1190 — PHOTO MODE

- **Date:** 2027-01-01
- **Area:** camera | menu | input | hud
- **Files:** `port/src/photo_mode.cpp`, `port/src/photo_mode.hpp`, `port/patches/Hud.cpp.patch`, `port/src/pause_menu.cpp`, `port/src/menu.cpp`, `port/src/touch_controls.cpp`, `port/src/prompts.hpp`, `port/src/prompts.cpp`, `port/src/game_hooks.cpp`, `port/src/settings.cpp`, `port/resources/translations/*_ui.txt`, `port/3D/frame3d.cpp`, `port/3D/pass3d.cpp`
- **Verified:** hidden games with pictures of each step: OpenGL and Vulkan; from third person, first person, the top-down view and a car's seat; the keys, a pretended gamepad and, in a `REG2_TOUCH_DESKTOP` build, fingers; by F8 and from the pause menu; English and Polish; the saved pictures have no word and no button on them, and the view before it is back afterwards. The mouse's look was not tried, as a hidden window gets no mouse motion; nor was a phone.

**Change.** The user asked for a photo mode. PHOTO MODE in the pause menu (GAME), or F8 in the game: everything stands still, the HUD is gone and the camera flies. See REFERENCE-3D.md, "PHOTO MODE".
**Found on the way.** The first pictures had the help line on them: the frame that is read back is one or two frames old under Vulkan. The picture is now the sixth frame after everything has gone from the screen. The pictures of the d-pad's down and right arms were each other's in every hint.

## Turn 1191 — Release 0.3.0, and the README for players

- **Date:** 2027-01-01
- **Area:** docs | build
- **Files:** `README.md`, `docs-3d/screenshots/{screenshot-1,screenshot-2,vr-driving,vr-pistol}.png`
- **Verified:** every key, button and option name in the README against `compat/src/pad.cpp`, `settings.cpp` and `vr_play.cpp`. The packages: see the notes of the release.

**Now.** The README has the whole table of controls (the old one named pad buttons from before turn 911), the settings that matter most, a chapter on VR with the cigarette, and new pictures.
**Found.** Two hidden OpenGL games in the headset's mode at once reset the graphics card (`amdgpu: command stream overflowed`, then a ring timeout; Mesa 26.3.3, RX 9070 XT), which took other
programs down with them. The same message ended several games of parallel test runs on the same day, each time inside `libgallium`, from different places of the game.
Run test games that use OpenGL one at a time, or on the integrated card (`DRI_PRIME=pci-0000_7b_00_0`), where a reset leaves the desktop alone.
**Also.** `tools/vr/mock_runtime.cpp` had no `xrGetCurrentInteractionProfile`, which the game calls since turn 1183, so the pretended runtime turned the game away; real runtimes all have it.
The portable Linux package then ran with it on OpenGL and OpenGL ES: 1788 frames each, 0 errors.

## Turn 1192 — The player keeps his head in a mission's disguise

- **Date:** 2027-01-01
- **Area:** peds
- **Files:** `port/3D/frame3d.cpp`
- **Verified:** hidden OpenGL games with the missions' own command (`PED_GRAPHIC`) put into a copy of the level script: the player's own look, the prisoner's (22, character body) and the policeman's (0, cop body), each with CHARACTER MODEL CLASSIC and NEW, from the front and behind. At the wheel the same function is used; that was not looked at, and the mission was not played through.

**Problem.** `ste_rh2` dresses the player as a prisoner and then as a policeman. The clothes changed, but so did the man: his skin came from the disguise's sprite (0.62 0.39 0.23 in place of 0.86 0.65 0.54), and with CHARACTER MODEL NEW he got the face and the haircut of CLASSIC, as these went by the jacket he had on.
**Fix.** `PedHeadLook` goes by the option (`PortSettings::HeroJacket`), and `KeepHeroHead` gives the player's body, on foot and in a car, the skin and the hair of his own look. Not in a network game, where the look is the player's own.

## Turn 1193 — Holes in the dashboards, the heroes' faces, the gun on the strap, a log that helps

- **Date:** 2027-01-01
- **Area:** cars | peds | diagnostics
- **Files:** `tools/models/carsmith/interior.py`, `assets/models/cars/`, `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `ped_158.glb`, `ped_316.glb`, `port/3D/frame3d.cpp`, `models3d_draw.cpp`, `diag3d.inl`, `log3d.hpp`, `pass3d.cpp`, `vk3d.cpp`, `shader_common.cpp`, `port/compat/src/log.cpp`, `registry.cpp`, `main.cpp`, `crash_win32.cpp`
- **Verified:** rays from the driver's eye in every car; cabins of cars 11 and 41 in hidden games. Peds in hidden games: the own look and the scientist (7) with CLASSIC and NEW, the prisoner (22) with CLASSIC, the policeman (0) with both; the gun also on Vulkan with a weapon in the hand. The log on OpenGL and Vulkan, with a shader made to fail. No mission was played through.

**Dashboards.** Parts of the dashboard's top that stood out of the shell were dropped as whole faces and left black holes at the foot of the windscreen. `settle_under` lowers them instead; 65 cars rebuilt.
**The report of black displays** was not reproduced. The log now tells, for the car he got into, which displays it has, whether they were drawn and how brightly.
**The scientist** (`ste_zm2`, remap 7) put a mask over the player's face. The player keeps his own face now (`kPedOwnFace`).
**Faces.** Both heroes: a smaller nose, more open eyes, calmer folds, hair that grows out of the skin.
**The strap.** His sprite carries a short submachine gun on it, not a bag: two stubs, grip and magazine. CLASSIC has it now.
**The log.** Time, level and part in columns, repeats counted, the previous start kept, the system and the settings at the top. Shader, framebuffer and Vulkan failures went only to stderr before, where no player sees them.
**Also.** `GL_TEXTURE_LOD_BIAS` is no longer set on OpenGL ES, which has none (error 0x0500 at every start).
**Open.** One `glDrawArraysInstanced` at the start of an OpenGL game answers 0x0502; nothing is missing from the picture.

## Turn 1194 — The arm with a weapon hangs at rest, for every weapon

- **Date:** 2027-01-01
- **Area:** peds | weapons
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/frame3d.cpp`
- **Verified:** hidden games: all eleven hand weapons (0 to 10) at rest from behind, the side and the front with CLASSIC; the molotov, the grenade, the pair, the launcher, the SMG and the pistol with NEW; seven of them jogging and aiming with CLASSIC; `gripcheck.py` in first person; the `ctest` suite. Not looked at in a headset.

**Problem.** Turn 1189 did not finish it: the elbow of the arm with a gun still stood out to the side, most with the pistol, the SMGs, the launcher and the pair. The molotov and the grenade were held out before him.
**Cause.** The pose was right, but `HandToGun` then brought the hand to the place the gun had, and the arm solver had to put the elbow out to get it there. The electro baton, which is not fitted to the hand, hung well.
**Fix.** At rest it goes the other way round: the arm hangs as posed and the gun goes along with the hand, in the same fitted grip (`hangs` in `HandToGun`). It blends back to the old way as the gun comes up, so aim and muzzle are unchanged. The grenade hangs in the hand; the lit bottle stays upright with the elbow at the ribs (`thrownArm`, `thrownElbow`). Both come up while he aims (`mThrowReady`).
**Not changed.** Pedestrians carry a gun half raised, as before: they have no rest hold.

## Turn 1195 — The version is 0.3.1, and comes from a file

- **Date:** 2027-01-01
- **Area:** build
- **Files:** `port/version.txt`, `tools/build.sh`, `port/CMakeLists.txt`, `port/android/app/build.gradle.kts`, `.github/workflows/web.yml`
- **Verified:** the version in the Linux binary and in the APK. The web workflow was not run.

**Problem.** After release 0.3.0 the menu of a local build said 0.2.1-dev.
**Cause.** The version came from `git describe`. The fork's tag `v0.3.0` was only on GitHub; the checkout's own `v0.3.0` is upstream reG2's, of 2026-11-16, and not in the fork's first-parent line. Fetching does not replace a tag that exists.
**Fix.** The number is in `port/version.txt` now. A release built from a tag in CI still takes the tag's.

## Turn 1196 — The rocket launcher clear of the body, the heroes' faces again

- **Date:** 2027-01-01
- **Area:** peds | weapons
- **Files:** `port/3D/models3d_draw.cpp`, `models3d_draw.hpp`, `frame3d.cpp`, `tools/audit/gunclear.py`, `tools/models/blender/build_ped.py`, `tools/models/pedpose.py`, `assets/models/peds/`
- **Verified:** `gunclear.py` on the launcher standing, aiming, jogging, starting and stopping with CLASSIC and NEW in hidden games; `gripcheck.py` in first person, 0 of 16 past the limits; pictures of both heads in the street at noon and in the evening. Not looked at: pedestrians with a launcher, a headset.

**The launcher.** Outside first person the tube went through the trunk: 73 mm deep standing, 49 mm aiming, up to 49 mm jogging. Now 0 mm in all of them. One moment of NEW's start into a jog has it 21.5 mm in the rolled sleeve.
**Fix.** At rest the arm turns the tube away from the body (`kTubeRest`); carried and aimed it lies on the shoulder beside the head, and between the two it goes round the ribs (`HandToGun`).
**The faces.** The hair was a smooth cap with a toothed edge, the brows thin black strokes set high at their ends, the eyes black, CLASSIC's stubble a red patch.
**Fix.** The hair fades into the skin (`hair_fade`), CLASSIC's cut has locks, the brows are straight, close over the eyes and thin at their edges, dark-haired people have brown irises, the stubble is weaker, the nose shorter, CLASSIC's jaw less wide. The brows and irises changed on every pedestrian, so all four models were built again.

## Turn 1197 — Cars: rectangular windscreens, headlights at the front, Big Bug and Cop Car after their pictures

- **Date:** 2027-01-01
- **Area:** cars
- **Files:** `tools/models/carsmith/` (`car.py`, `hull.py`, `styles.py`, `parts.py`, `extras.py`, `details.py`, `trucks.py`, `footprint.py`, `belly.py`, `lacquer.py`, `lacquer.json`, `compare.py`), `assets/models/cars/`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** `carcheck.py` and `cabincheck.py` 0 flagged; `pixelcheck.py` 1193 pixels missing and 1313 extra (1217 and 1376 before); rendered sheets of the fleet; Cop Car, Big Bug, Miara, Fire Truck and SWAT Van in a hidden game at noon; the `ctest` suite. The view through four windscreens (19, 45, 46, 50) got 10 to 20 points narrower, still within the check. Not looked at: the first-person view by eye, damage, a phone

**Windscreens.** They were trapezoids with drooping lower corners. Every car's pane is now cut with a level head and sill and nearly upright sides.
**Headlights.** Several cars had them far up the bonnet (Big Bug, Morton, Sports Limousine, Michelli, Miara). They stand at the row the game lights.
**Big Bug.** Its body had been stretched to the width of its tyres. It is a round Bug body now, with a waist, between big tyres standing outside the wings, a domed bonnet with the bright strip, and a short bumper.
**Cop Car.** After the official render: two raised fields on the bonnet, white down round a narrower, taller grille, white window frames, big blocks on the bumper, a heavy running board; four square siren lamps, red left and blue right, as in the sprite.
**Misread from the sprites, corrected.** Miara and Meteor: two wide dark slots, not round holes. SWAT Van: the red and blue lamps on the cab were missing. Fire Truck: two great red lamps on the cab, not four small amber ones. Truck Cab: two domes, Truck Cab SX: two long cylinders, where both had horns. Medicar: no scoop on the bonnet, all roof lamps red, two small ones over the tail door. Karma Bus: the dark slot over the windscreen, the orange of its roof strip. Minx: a slot, not a scoop.
**The Meteor's nose** had two deep clefts beside the bonnet: the bow of its windscreen reached past the nose (`hull.py`).
**The checking tool.** `compare.py` drew the model mirrored beside the sprite. `pixelcheck.py` and `belly.py` still compare mirrored pictures; only sprites that are not symmetric notice.

## Turn 1198 — CLASSIC hero's hair: dark brown, and the sprite's cut

- **Date:** 2027-01-01
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `port/3D/frame3d.cpp`, `assets/models/peds/ped_*.glb`, `docs-3d/models-kb/06-peds.md`
- **Verified:** hidden game, noon and 17 h, CLASSIC from seven sides and NEW from the front; 13/13 ctest

**Problem.** CLASSIC's hair looked black, and his cut was a close cap with square, receding temples. His sprite (block 158, remap 25)
has dark brown hair, (17, 10, 4) to (42, 25, 0), with a straight hairline and hair down to the ears.
**Fix.** Hair cut 9 is a new `hair_mass` (`_CROP_EDGE`, `_crop_flow`, `_crop_volume`): 260 broad locks combed forward, a low rounded
hairline, sideburns to the ears. `hair_fade` follows the new edge. `DressHero` gives him 0.210, 0.125, 0.060: the sprite's brown, lifted
as his skin is. A disguise takes it over through `KeepHeroHead` (by the code; not looked at in this turn). All four body files are rebuilt.
NEW's cut and colour are as they were.

## Turn 1199 — Grilles and bumpers for the cars that had none

- **Date:** 2027-01-01
- **Area:** cars
- **Files:** `tools/models/carsmith/styles.py`, `tools/models/carsmith/car.py`, 13 files in `assets/models/cars/`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** `carcheck.py` and `cabincheck.py` 0 flagged; `pixelcheck.py` on the 13 cars 244 pixels missing and 191 extra (225 and 157 before); rendered sheets of the fleet; Miara, Meteor and U-Jerk Truck in a hidden game; 13/13 ctest. The jeeps' rear bumper was seen in the renders only

**Problem.** Eight cars had no grille, four no bumper at all, the two Land Roamers none at the back.
**Fix.** Grilles: Bug (8), Dementia (29), Miara (37), Big Bug (38), Stinger (46), Meteor (47, 48), U-Jerk Truck (69, between its inner lamps).
Front and rear bumpers: GT-A1 (19), Miara, both Meteors. Land Roamer and Armed Land Roamer (30, 22): a rear bumper in two halves beside the
spare wheel (`rear_split`). The grilles of the Schmidt (36) and the Jagular XK (82) were too small to see and are larger.
Wrecks, trailers, the tank and the rail stock stay as they were.

## Turn 1200 — CLASSIC hero: the receding temples are back

- **Date:** 2027-01-01
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_*.glb`, `docs-3d/models-kb/06-peds.md`
- **Verified:** hidden game, noon and 17 h, CLASSIC from four sides; 13/13 ctest

**Problem.** Turn 1198 closed the temples of hair cut 9. The owner's word is that the CLASSIC hero has them receding.
**Fix.** `_CROP_EDGE` climbs to 0.0271 at the temples and leaves a rounded tuft (0.0200) in the middle of the forehead. The dark brown, the
fullness and the sideburns of turn 1198 stay. All four body files are rebuilt.

## Turn 1201 — Z-Type: a large radiator drawn up over the bonnet

- **Date:** 2027-01-01
- **Area:** cars
- **Files:** `tools/models/carsmith/parts.py`, `car.py`, `extras.py`, `styles.py`, `assets/models/cars/car_070.glb`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** `carcheck.py` and `cabincheck.py` on car 70, 0 flagged; model laid over the sprite with `compare.py`; renders and a hidden game; 13/13 ctest

**Problem.** The Z-Type had a small grille on the face of its nose. Its sprite has a silver arrow there (palette indices 1-18): 11 pixels wide,
its arms reaching back to row 8, its point running into the bright strip down the bonnet.
**Fix.** A new grille kind `shell` (`parts.shell_grille`): up the face, over the lip and on along the bonnet, half width .060 at the foot and .082 at
the rear edge, in a heavy chrome shell with a swept rear edge. The Z stands on its rear edge, the strip starts there, the bonnet's shut line behind it.

## Turn 1202 — Cars and people take the light as their Blender renders do

- **Date:** 2027-01-01
- **Area:** rendering | cars | peds
- **Files:** `port/3D/shader/models.frag.glsl`, `port/3D/models3d_draw.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden games beside Cycles renders of the same models: car 1 and the hero at 10 h on Vulkan, with PATH TRACING and on OpenGL (integrated card); fourteen more cars by day or at 22 h on Vulkan. Frame rate beside the old binary, four runs each: 225 to 244 against 203 to 241, no difference to measure. Not looked at on a phone or in a headset.

**Problem.** The owner: cars and people look better in Blender than in the game. Side by side the light was less to blame than the materials: pink
chrome (its colour came from the palest pixels of the sprite), violet headlamps, milky windows, paint with little shine, hair and leather as dull as
cloth, a body lit nearly the same all round.
**Fix.** In `models.frag.glsl`, with MODERN LIGHTING only: a car's metal is steel that mirrors the sky and the street (a strong colour, gold or a painted
rim, stays the sprite's); headlamps are clear glass; a window is dark straight on and a mirror at its edge; the varnish is mixed as light, so it may have
more of its Fresnel at the edges and nothing of the wax of turn 1027 straight on; half the dirt; a broad shine of the paint. People: sky and
sun are added as light, skin is a little glossier, and hair, leather and eyes have a shine of their own (`ComputeGpuLook`).
**Not changed.** The map, its lamps, the sun and the brightness of the streets. There is no switch for the old look.

## Turn 1203 — CLASSIC hero after GTA2's cover: the glare, the jaw, a shorter crop

- **Date:** 2027-01-01
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_*.glb`, `docs-3d/models-kb/06-peds.md`
- **Verified:** Blender heads beside the cover picture; hidden game at noon and 17 h, CLASSIC from four sides; 13/13 ctest

**Problem.** The owner gave the picture of GTA2's cover: CLASSIC's face was too calm and his hair too thick beside it.
**Fix.** Face 8: brows drawn down to the nose and up at the outer end, furrows between them, narrower eyes, the corners of the mouth down, deeper folds,
a broader nose, jaw and chin (`FACE_TRAITS`, `JAWS[3]`). Hair 9: a close crop, 620 short locks, thin where it begins; the receding temples stay, the
tuft between them is higher. NEW's face and hair are as they were.

## Turn 1204 — Hair without gloss: strands, curls and stubble

- **Date:** 2027-01-01
- **Area:** rendering | peds
- **Files:** `port/3D/shader/models.frag.glsl`, `models.vert.glsl`, `port/3D/models3d_draw.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden games with the hero wearing all eleven haircuts at 10 h on Vulkan, some at 16 h on OpenGL and at 22 h on Vulkan; passers-by from nearby; the head filling the screen with the afro: 403 to 420 frames a second against 407 to 415. Haircuts 8 and 9 with PATH TRACING; 13/13 ctest. Beards close up and a phone were not looked at.

**Problem.** The owner: hair should have no gloss, it looks like plastic, and the cuts could be better altogether. Turn 1202 had given it a shine, and a cut is
a smooth shell under it.
**Fix.** No gloss. The shader draws the hair on the shell: locks and strands with a relief, a tone for each and an outline that frays; the buzz cut is
stubble, the afro curls. The combed cuts (0, 1, 8, 10) have only a flat uv, which made a plank of them: their strands fall from the crown round the
axis of the head. The watch cap and the cap are knitted cloth. The fade along the heroes' hairline ends in the hair's own colour instead of a black line.
The pattern goes by the rest pose, so it rides with the head.
**Not changed.** The meshes of the cuts, as `build_ped.py` was being worked on at the time.

## Turn 1205 — One light for the map, cars and people; shoes made over a last

- **Date:** 2027-01-01
- **Area:** rendering | peds
- **Files:** `port/3D/shader/lighting.glsl`, `models.frag.glsl`, `tools/models/blender/pedshoes.py` (new), `build_ped.py`, `assets/models/peds/*.glb`, `docs-3d/REFERENCE-3D.md`, `docs-3d/models-kb/06-peds.md`
- **Verified:** six places with the hero, a car and passers-by before and after: Vulkan at 10, 17 and 22 h, PATH TRACING and OpenGL at 10 h; 336 to 354 frames a second against 326 to 335, measured with a heavier mesh of the shoes than the final one; the shoes in Cycles and in the game, standing and walking, the knee boots in Cycles only; check_shaders sound, 13/13 ctest. A phone and a headset were not looked at.

**Problem.** The owner wants one render in which everything agrees, lit as in Blender, and better shoes. Cars and people had taken the light of their
Blender renders since turn 1202, while on the map the sun was still a share of the sky's light: a sunlit spot between tall houses stayed dull, and a
wall square to the sun was no brighter than the road. The shoes were stacks of ovals on a flat slab.
**Fix, light.** `Shade` adds the sky and the sun as light for whatever it lights. Corners and narrow streets take from the sky only, the sun falls by
its angle up to 1.35 of a level street, and a shadow keeps a little more than before. A person's own light reads the same sky, ground and sun
(`gLightSky`, `gLightGround`, `gLightSun`) instead of numbers of its own. The mean brightness of the streets stays within 6 of 255 of what it was.
**Fix, shoes.** `pedshoes.py` makes them over a last: a footprint with a waist and a ball, a toe box, an instep. Toe cap, heel counter, facings, eyelets
and crossed laces with a bow lie on that surface; the sole has a welt, a heel, an arch and a tread. The knee boot has an ankle, a calf and two straps.
**Not changed.** The map's lamps, the view from above, and the phone's lowest profile (`REG2_LOW`), which keeps its cheaper sum. A pair of shoes with its sole
is about 6 000 triangles now, 2 200 before.

## Turn 1206 — CLASSIC hero: a broader, shorter head

- **Date:** 2027-01-01
- **Area:** peds
- **Files:** `port/3D/models3d_draw.cpp`, `tools/models/blender/build_ped.py`, `assets/models/peds/*.glb`, `docs-3d/models-kb/06-peds.md`
- **Verified:** close-ups in the game of CLASSIC (front, sides, back, two hours of the day) and of NEW; 13 of 13 tests

**Problem.** The owner: the face is too long. In the game the head was about 1.6 times as high as wide, the owner's reference sheet has 1.46.
**Fix.** `ShapeHead` scales the head bone of face 8, as the cranium is shared by all faces; the head is now about 1.4. The jaw is nearly as wide as the
cheeks, the brows are heavier and slant to the nose, the eyes narrower, and there is more stubble. The neck's buried end is made narrower by the same share, or it came
out at the nape. The black line along the edge of the crop is gone: the hair's mesh had the dark shade of the gaps between long locks there.
**Also fixed.** The peds built in turns 1196-1204 had not been through `pedshoulders.py`, so their shoulders were narrow again, in commit d4e57cdb6 too. The
step was missing in the knowledge base and is there now.
**Not changed.** The NEW hero and the faces of passers-by.

## Turn 1207 — Z-Type: a radiator like the official render; Romero: a domed tail with less glass

- **Date:** 2027-01-01
- **Area:** cars
- **Files:** `tools/models/carsmith/{parts,car,extras,styles}.py`, `port/3D/models3d_draw.cpp`, `assets/models/cars/car_000.glb`, `car_070.glb`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** carcheck and cabincheck 0 flagged, pixelcheck as before, the other 81 cars come out of the builder unchanged; both cars in a hidden game; 13 of 13 tests

**Z-Type.** The grille climbed over the nose onto the bonnet. It now stands upright just ahead of the nose: a broad chrome shell with a round head and a groove
round its edge, ten blades set back in a dark opening, and a painted casing that runs back into the bonnet. On its head stands a gold Z over a bar with the name ZAIBATSU.
**Gold.** All of a car's chrome took its colour from the sprite. A material with `gold` in its name now keeps the model's own.
**Romero.** The sprite draws no glass behind the doors, so those two panes are gone, and the two rear panes are narrower, with a pillar at each side. The rear
slope is an arch that leaves the roof level; before it was a straight cut.

## Turn 1208 — Real grass; limousines with full grilles and straight roofs; narrower vans

- **Date:** 2027-01-01
- **Area:** rendering | cars
- **Files:** `port/3D/world3d.cpp`, `world3d.hpp`, `vk3d.cpp`, `shader/world_frag_main.glsl`, `world_vert_main.glsl`, `vulkan3d/world.*.glsl`, `tools/models/carsmith/{hull,extras,styles}.py`, `assets/models/cars/car_{028,032,033,067,068}.glb`, `docs-3d/REFERENCE-3D.md`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** hidden games with OpenGL and Vulkan (day, night, rain, top-down); check_shaders all sound; carcheck and cabincheck 0 flagged, pixelcheck of the outlines as before; 13 of 13 tests

**Grass.** The owner asked for real grass on the grass tiles. They now grow blades in the tile's own colour that bend in the wind, where the picture is
green and nowhere else. Sixteen plain layers looked right but cost 0.9 ms each on a small chip, and fell apart into dots when seen aslant; four
slabs with a short ray walk in each look denser. See "Grass" in the reference. Blades near a neon sign sparkled, so they have no gloss.
**Limousines (28, 32, 33).** The grille ended below the top of the nose. It runs from the bumper up over the edge of the bonnet now, with upright bars. The
roofs were domed and wider at one end; they are level and keep one width.
**Vans (67, 68).** The owner was right: the sprite's roof is about 60 % of the body's width, the model's was 87 %. The cabin is narrower with a shoulder of
the body beside it. The roof has the sprite's lengthwise pressings and a raised field over the driver, and the sliding door has the dark pane drawn there.
**Not changed.** The cars' outlines in plan, and the burnt-out van (80).

## Turn 1209 — Romero and Stinger: the tail of the cabin is one dome that ends in a point

- **Date:** 2027-01-01
- **Area:** cars
- **Files:** `tools/models/carsmith/hull.py`, `styles.py`, `assets/models/cars/car_000.glb`, `car_046.glb`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** carcheck and cabincheck 0 flagged, pixelcheck as before, cars 2, 7, 18, 27 and 70 come out of the builder unchanged; both cars in a hidden game

**Problem.** Where turn 1207 took the Romero's rear side windows away, the sheet metal was wavy. The wall and the roof of a cabin are two curves that meet at the
roof's edge, and on a cabin that narrows to a point they turn against each other. The Stinger had the same shape behind its glass, and a straight, flat tail.
**Fix.** The option `dome` makes every section of the tail one half ellipse from foot to foot. The foot is a smooth pointed oval on both cars, and the Stinger's rear
slope is an arch now. Its roof is a little wider at the doors, where it had a waist.

## Turn 1210 — The menus' cursor wakes only for a hand on the mouse

- **Date:** 2027-01-01
- **Area:** input, menus
- **Files:** `port/compat/src/mouse.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden games before and after the change, OPTIONS of the pause menu run with a virtual pad: two jumps of the pointer and a nudge of 9 px took the selection before and leave it alone now, a real move still takes the row it ends on. The motions
  were sent by the test API. **Not looked at:** a real window on a Wayland desktop, where the owner sees it.

**Problem.** The owner: the cursor still blocks the menu though nobody moves the mouse. Since turn 1148 a motion of 6 units woke it. The window system sends motions of its own, most likely as the 3D view lets go of the locked pointer when
the pause opens; two of them far apart were enough to show the cursor and take the row under it away from the keys or the pad.
**Fix.** A menu opens with the mouse at rest, whatever it did in the game, and no motion counts for the first 300 ms. Then it takes four motions or more and 24 units of travel, with jumps left out of the count. A click, the wheel and a finger count at once.

## Turn 1211 — Grass: no more bare squares in the lawns

- **Date:** 2027-01-01
- **Area:** rendering
- **Files:** `port/3D/world3d_bake.cpp`, `docs-3d/REFERENCE-3D.md`
- **Verified:** hidden games in all three districts, before and after, with Vulkan; the Industrial District with OpenGL; 13 of 13 tests

**Problem.** The owner: some tiles have trouble with the grass, and not in the top-down view (which draws no blades). Blades grew only on tiles of the kind
`grass_dirt_floor`. The tile sets file some lawns elsewhere: tile 210, a plain lawn, is `grass_dirt_wall`, and the lawns beside the brick and pink paths have no kind.
**Fix.** `AddGrassLikeTiles` adds the `grass_dirt_wall` tiles that show the colours of the map's own lawn, and sixteen others by number. Colours alone could not
find those: the yellow stripes on a road have them too. Three of the numbers are a metal floor in the Industrial District and are left out there.

## Turn 1212 — Limousines: noses after the sprites; the GTA2 3D icon on Linux

- **Date:** 2027-01-01
- **Area:** cars | packaging
- **Files:** `tools/models/carsmith/{car,extras,hull,parts,styles}.py`, `assets/models/cars/car_{028,032,033}.glb`, `port/resources/make_icon.py`, `port/resources/reg2_{256,512,1024}.png`, `docs-3d/models-kb/14-carsmith.md`
- **Verified:** sprite and model side by side from above, renders, a hidden game with OpenGL; carcheck and cabincheck 0 flagged; the new picture is in the Linux binary. **Not looked at:** the icon on a real desktop

**Problem.** The owner: the limousines were not put right in turn 1208; look at the sprites for the bonnets and where the grilles end. The grilles folded over the
edge of the nose and lay on the bonnet in a zigzag, and a headlamp of the Sports Limousine stood in its grille's side.
**Limousines.** Each has a radiator of its own in a chrome shell. Dementia (28): upright, it ends at the edge of the nose; a wide smooth bonnet with the bright
piece under the windscreen. Stretch (32): broad and round-headed, lying back to art row 16; a long bonnet with nearly parallel sides and a bright strip
from the windscreen to the radiator. Sports (33): narrow, to row 13, on a prow that flares behind the headlamps, which stand on the wings' noses now.
**Roofs.** The owner asked for the pressings the sprites draw: a ridge along the middle (28), three square fields in a row (32), a field between two ribs and a
long one behind it (33). They show with the brightness along the car taken out of the picture; rows and columns were read there.
**Icon.** The exe and the Android app had the GTA2 3D badge since turn 1180, Linux still the old reG2 logo. `make_icon.py` writes `reg2_256/512/1024.png` too, which
the window, the AppImage, the tarball, the macOS bundle and the web page take.

## Turn 1213 — The trucks' faces; cheaper grass, poses and model vertices

- **Date:** 2027-01-01
- **Area:** cars | renderer
- **Files:** `tools/models/carsmith/{trucks,styles,car}.py`, 21 `assets/models/cars/*.glb`, `port/3D/shader/world_frag_main.glsl`, `port/3D/world3d.cpp`, `port/3D/models3d_draw.cpp`, `port/3D/models3d_lod.inl`, `port/3D/models3d.cpp`, `port/3D/{mesh_order,env_switch}.hpp`, `port/CMakeLists.txt`
- **Verified:** carcheck 83 cars, 0 flagged; cabincheck 0 flagged; check_shaders all sound; ctest 13 of 13; Box Truck, the player and the lawn looked at in the game

**Problem.** The Box Truck's front was flat: a low bonnet, a small grille, no bumper to speak of. The grass took 12 ms on an integrated Radeon, and nobody had looked at what else the
frame wasted.
**Fix.** A raised bonnet, a larger grille and a chrome bumper for the trucks and vans (`FACE`), radiators of their own for 1, 7, 21, 34 and 63, larger grilles for 67 and 68. The
grass marches fewer steps, in two slabs on HIGH. The poses ask for a third of the sines, the models' triangles are ordered for the vertex cache, OpenGL's model vertices are packed.
**Measured.** RENDER-PERF.md, turn 1213: grass 11.7 to 7.9 ms (610M), shadows at night on Vulkan 2.78 to 2.23 ms, near shadow on the processor 0.57 to 0.42 ms. No phone was measured.

## Turn 1214 — One way to save, LOAD GAME under GAME, the autosave question in the new menu; car noses, a boot

- **Date:** 2027-01-01
- **Area:** frontend | cars
- **Files:** `port/src/{menu,settings,saveany,pause_menu,pause_menu_gta2,day_night}.cpp`, `port/src/menu_{front,modern}.inl`, `port/vr/vr_menu.cpp`, `tools/models/carsmith/{hull,styles}.py`, 67 `assets/models/cars/*.glb`
- **Verified:** the question answered with the mouse, a save, a load and SAVE AND QUIT in hidden games, both menu styles looked at; carcheck 83 cars and cabincheck 0 flagged; 5, 31, 33 and 36 looked at in the game

**Problem.** The owner: the page YOUR ... AUTOSAVE WILL BE REPLACED did not take the mouse; AUTOSAVE and SAVE ANYWHERE ran side by side; LOAD belongs beside SAVE; some
cars still had flat noses (Schmidt), and the Sports Limousine's boot hung below its wings.
**Menus.** The question came up in the original's frontend when it was reached from AREA COMPLETE: `FrontPage` answers for that state now. LOAD GAME is a row of the GAME tab,
greyed without a save; five tabs are left.
**Saving.** One row, SAVING: CHURCH ONLY, AUTOSAVE or SAVE ANYWHERE. Older profiles are migrated (RE-G2 with both on: AUTOSAVE). With SAVE ANYWHERE a game keeps to its own slot, and SAVE
AND QUIT writes that; a new game takes the first empty one.
**Cars.** `nose_cleft` and wider use of `nose_rake`: the radiator on a prow, the wings' noses ahead of the metal between. The Sports Limousine has a boot lid above its wings.

## Turn 1215 — Fewer calls into the OpenGL driver, for phones

- **Date:** 2027-01-01
- **Area:** renderer
- **Files:** `port/3D/{world3d,models3d_draw,frame3d}.cpp`, `port/3D/models3d_lod.inl`, `port/renderer/{gl_funcs,gl_renderer}.cpp`, `port/src/radio_dial.cpp`, `port/CMakeLists.txt`
- **Verified:** joined and single draws in PHOTO MODE differ no more than two pictures of one setting (leaves and clouds move); ctest 13 of 13; check_shaders all sound. **Not measured:** any ARM device

**Problem.** The owner: what else makes it faster on Android, is anything worked out too often?
**Fix.** Ranges under one state go in one call, a model's meshes share a vertex array, lamps' covers, finger poses and radio options are kept. The list is in RENDER-PERF.md.
**Found on the way.** The floor's very first draw failed (GL_INVALID_OPERATION): the cube map's sampler was still on the tile's unit. It left an `OpenGL error 0x0502` line in the log and the floor out of the first frame.
**Measured.** OpenGL calls a frame 13,288 to 9,692 by day and 14,764 to 8,895 at night; CPU time a frame 2.60 to 2.28 ms and 4.87 to 4.06 ms.

## Turn 1216 — Smaller vertices on Vulkan

- **Date:** 2027-01-02
- **Area:** renderer
- **Files:** `port/3D/packed_vertex.hpp`, `port/3D/vk3d.cpp`, `port/3D/vk3d_{rays,trace}.inl`, `port/3D/world3d.cpp`, `port/3D/shader/models.vert.glsl`, `port/3D/vulkan3d/trace_rt.comp.glsl`
- **Verified:** pictures by day and at night and with PATH TRACING beside turn 1215's; check_shaders all sound

**Problem.** The map's vertices took 36 bytes and a body's 64 on Vulkan; OpenGL's had been packed in turn 1213.
**Fix.** Normals in four bytes or half floats, joints and weights in bytes: 28 and 44 bytes. The ray tracing's skinning reads them packed.
**Measured.** The integrated card's time a frame: 7.80 to 7.26 ms, with every post effect 17.22 to 16.75 ms.

## Turn 1217 — Vulkan: the processor no longer waits for its own frame

- **Date:** 2027-01-02
- **Area:** renderer
- **Files:** `port/3D/vk3d.{cpp,hpp}`, `port/3D/vk3d_{taa,gather,clouds}.inl`, `port/3D/pass3d.{cpp,hpp}`, `port/3D/frame3d.cpp`
- **Verified:** old and new order differ no more than two pictures of one setting; 46 random steps in a moving car (places, hours, views, PATH TRACING, post effects) and 62 changes of renderer and render scale without an error. **Not measured:** a fast card

**Problem.** The processor built a frame, sent it and stood still until the card was done, about 0.6 ms in the street.
**Fix.** What a frame writes exists twice and the frames take turns, each with its own fence and shared picture. The picture shown is the one of the frame before. PATH TRACING, a headset, test
pictures and a frame after uploads keep the old order, and `REG2_3D_VKAHEAD=0` keeps it everywhere.
**Measured.** The wait is 0.5 to 0.8 ms shorter. The frame rate of the integrated card is the same: it was busy all the time before, too.

## Turn 1218 — The map's tiles in ASTC on phones

- **Date:** 2027-01-02
- **Area:** renderer
- **Files:** `port/3D/texture_astc.{hpp,cpp}`, `port/3D/world3d.cpp`, `port/renderer/gl_funcs.{hpp,cpp}`, `port/tests/test_texture_astc.cpp`, `port/CMakeLists.txt`, `port/cmake3d.cmake`
- **Verified:** the blocks read back by a second decoder (test_texture_astc) and by Mesa's OpenGL ES in the game, pictures side by side; ctest 14 of 14. **Not measured:** any phone

**Problem.** Every tile of the map lay in memory as raw RGBA8, and a phone's card shares that memory with the processor.
**Fix.** An encoder of our own packs the art and the relief of the tiles while the level loads. A map that loses too much stays raw, and so do the specular maps. Phones only; `REG2_3D_TEXPACK` switches it.
**Measured.** 1311 of 1665 maps packed, 33 MB less for a district, 71 ms on eight desktop cores.

## Turn 1219 — Even red lines and centred tabs, a pause that stops the world, the weather in the save

- **Date:** 2027-01-02
- **Area:** menus, saves, renderer
- **Files:** `port/src/{menu_shell,menu,pause_menu_gta2,frame_loop,weather,day_night,saves}.cpp`, `port/src/{menu_front,menu_modern}.inl`, `port/renderer/{gl_renderer,gbh_api}.cpp`, `port/3D/{frame3d,pass3d,world3d}.cpp`
- **Verified:** the red lines measured on the pause menu's pages at 720, 845 and 960 lines; two pictures of a pause; a save put in a coming storm, one without weather and a damaged one loaded; ctest 14 of 14; check_shaders all sound. **Not looked at:** the main menu, which draws its lines with the same code

**Problem.** The owner: some red lines are thicker than others, the pause menu's tabs are off centre, the pause has to stop time and weather, and a save should keep the weather as it keeps the hour.
**Fix.** A menu's rectangle is laid on whole pixels and a line gets its thickness from its size, not from two rounded edges: 1, 3 and 9 pixels became 3 everywhere at 960 lines. The tabs are centred on the page.
**The pause.** The clock, the clouds and the rain already stood still. Water, grass, leaves and people's idle movements ran on by the system's clock; they now take the game's (`PortFrameLoop::DrawnWorldSeconds`).
**The save.** The port's part of a save is version 3: 256 bytes of weather after the hour (`PortWeather::Keep` and `Restore`). It is used when DYNAMIC WEATHER is on in the save and in the game. Older saves load as before, and a damaged weather is left out.

## Turn 1220 — The pause menu with the tabs at the bottom is gone

- **Date:** 2027-01-02
- **Area:** menus
- **Files:** `port/src/{menu,pause_menu,pause_menu_gta2,menu_shell}.{cpp,hpp}`, `port/src/menu_modern.inl`, `port/src/title_bar.hpp`, `port/3D/frame3d.cpp`
- **Verified:** every page of CLASSIC's pause menu, the map by its row and by M, MENU STYLE changed both ways in the open menu, NEW's pages; ctest 14 of 14. **Not tested:** a headset, a network game

**Problem.** The owner: the old pause menu with the tabs at the bottom can go from the code; the original one and the new one stay.
**Fix.** The 3x2 grid of tabs (turn 303), its centred pages, header and hints are deleted. MENU STYLE CLASSIC has the original port's list in a panel again, which until now only lay unused in the code.
**Around it.** The 3D picture is drawn under CLASSIC's panel (`PortPauseMenu::CoversGame`; a pause used to skip it always). The selected row's bar stands on its own line. A headset always gets NEW, as its page leads to the tabs.

## Turn 1221 — One red line in the main menu, flatter roofs, movies with more frames and a larger picture

- **Date:** 2027-01-02
- **Area:** menus, cars, movies, renderer
- **Files:** `port/src/{menu_front,menu_modern}.inl`, `port/src/{menu_shell,loading,settings}.cpp`, `tools/models/carsmith/styles.py`, `assets/models/cars/*.glb`, `port/compat/src/{movie_flow,movie_play,bink,video_port}.cpp`, `port/renderer/{gl_renderer,vid_system}.cpp`, `port/3D/shader/movie_{between,clean,scale}.glsl`, `tools/audit/movie_check.cpp`
- **Verified:** the main menu, the pause menu's tabs and the DISPLAY page by pictures; carcheck and cabincheck of all 83 cars, 0 flagged, pixelcheck 0.5 % missing and 0.6 % extra, and a side view before and after; the intro in a hidden window with the option on and off, skipped by a key, and with the pretended headset; ctest 14 of 14; check_shaders all sound, the movie shaders with both headers by the reference compiler. **Not tested:** a phone, a real headset, the sound beside the picture by ear

**The line.** The owner: the main menu has a thicker red stretch in one place. It was a second, brighter rule of 120 units on top of the dark one. It is gone there, in the pages' header and on the loading screen, and so is the bright underline of the pause menu's open tab: its red name and a pale bar behind it show it.
**The roofs.** The owner: a little flatter. A passenger car's roof keeps 70 % of its arch (`ROOF_ARCH`); beetles and vans stay as they were. The cars' height and plan are the same.
**The movies.** The owner: can a decoder play the intro scaled up and with more frames, without converting the file? Yes: SMOOTH MOVIES, on by default. The game already holds the next frame while it shows one, so the pictures between are made with no delay, one for every refresh of the screen, and each is cleaned and enlarged on the card.
**Measured.** 15 frames a second became about 210 in a hidden window; the motion takes 5 ms of a second thread per frame. With every second frame left out, the made ones are 26.8 dB from the real ones, a plain mean 25.7, the held frame 22.9. Drawn titles gain most; the filmed scenes are blurred and blocky in the file, and no filter brings back what is not there.
**No outro.** The game's data has `intro.bik` only (and the code knows `preintro.bik`); what follows QUIT is the credits page, which the menu draws. Any movie that goes through the decoder gets the same.
**Also.** The texts r2_814 and r2_815 (CHURCH ONLY, turn 1214) were missing in the seven port languages; added.

## Turn 1222 — Level bonnets, the tank's window beside its gun, and a screen that shows where the gun points

- **Date:** 2027-01-02
- **Area:** cars, first-person view
- **Files:** `tools/models/carsmith/{styles,trucks,turret,tubes}.py`, `assets/models/cars/*.glb`, `port/3D/models3d_draw.cpp`, `port/3D/shader/models.frag.glsl`
- **Verified:** all 83 cars by a side picture, twelve of them from the front too; carcheck and cabincheck of all 83 cars, 0 flagged, pixelcheck 0.5 % missing and 0.6 % extra; the tank in the game from inside at six directions (OpenGL) and two (Vulkan), and from behind: the screen's direction agrees with the board's place in the view and with the minimap; ctest 14 of 14; check_shaders all sound. **Not tested:** a real headset, a phone

**The bonnets.** The owner: they stick up at the front. Many noses stood as high as the foot of the windscreen or higher. Now each falls at least .045 towards the grille (`level_bonnet`); the shells, mouths and scoops came down with it.
**The tank.** The owner: no glazed cupola, a window in the turret beside the gun. The dome is gone: a flat plate with a hatch, and a window of armoured glass in the turret's front. Inside there is one window, and the walls round it turn with the turret, so it is always before the driver's eyes.
**The screen.** With no window to the sides nothing told which way the hull points. A green tube left of the window shows the hull from above with its front marked, the gun over it, and the angle in degrees.
**Found.** The first version showed the gun on the wrong side: the game's angles run to the left. The gun's breech also ran through the wheel's rim; it is higher now.

## Turn 1223 — The tank's driver beside the gun; in a headset its shells are loaded by hand and a lever fires

- **Date:** 2027-01-02
- **Area:** cars, first-person view, VR
- **Files:** `tools/models/carsmith/{turret,trucks,core,cabincheck}.py`, `tools/models/propsmith/{weapons,build}.py`, `assets/models/cars/car_{054,081}.glb`, `assets/models/weapons/wpn_{28,29}.glb`, `port/3D/{frame3d.cpp,boarding.inl,models3d.*,models3d_draw.*}`, `port/vr/{vr_play.*,vr_wrist.inl}`, `port/src/settings.cpp`, `port/resources/translations/*_ui.txt`
- **Verified:** the tank in the game from inside at five directions and through a shot (OpenGL and Vulkan), from behind (Vulkan); with the pretended headset (OpenGL): a shot empties the gun, the empty gun does not fire, a shell taken from the rack goes into the breech, a shell let go falls, the lever fires, the stick turns the room, and the game's gun agrees with it to .003 rad; carcheck and cabincheck of 83 cars, 0 flagged, pixelcheck of 54 and 81; ctest 14 of 14; check_shaders all sound. **Not tested:** a real headset, a phone

**The room.** The owner: the window beside the gun, not over it, the seat and the wheel moved aside. The gun is in the middle now, the driver with his window, wheel and board on its left. Before, the seat stood still in the hull while the window turned; with the seat off the axis that no longer works, so all of the room turns and he with it.
**The headset.** The owner: shells to load and a lever to fire, if possible. There is a rack on the gun's right, a breech that takes the shell, a red lever, and a case that comes out. The turret goes by the right stick and not by the head, or the walls would run from his hands. With RELOAD at BY BUTTON or AUTO the gun loads itself.
**Found.** The plate under the window was one polygon with a hollow corner: a dark sliver of it hung in front of the wall. Two pieces now.

## Turn 1224 — The NEW hero after the man of GTA2's film

- **Date:** 2027-01-02
- **Area:** pedestrians
- **Files:** `tools/models/blender/build_ped.py`, `tools/models/pedpose.py`, `assets/models/peds/*.glb`, `port/3D/{ped_looks.hpp,frame3d.cpp}`
- **Verified:** Blender pictures of the head from four sides, the bust and the whole body; the yellow scientist, who wears the same jacket; in the game (OpenGL, a hidden run) from four sides in daylight and in a dark alley, with a weapon in hand.

**The reference.** The owner gave four frames of the film: a long face with a square jaw, straight brows low over narrowed eyes, hollow cheeks, a thin mouth, short tousled dark brown hair with clipped sides, a black jacket with a stand-up collar over a white T-shirt. Until now he was after the man of GTA III, and the jacket after a render with rolled sleeves.
**The head.** `JAWS[4]`, the last entry of `FACE_TRAITS` and hair cut 10 are new. `hair_mass` has `relief`: how high the locks stand, by place.
**The jacket.** `standing_collar` takes the place of the turned collar that read as a hood; zipped higher, long sleeves, no watch.
**Found.** `pedpose.py` drew the bare arm under long sleeves, where the game does not: an elbow came through in the pictures only. The patches of light on faces in a dark alley were there before; they are the lighting's, and are left as they were.

## Turn 1225 — AUTOSAVE and SAVE GAME together again

- **Date:** 2027-01-02
- **Area:** menus, saves
- **Files:** `port/src/{settings,menu,pause_menu}.cpp`, `port/src/{settings,saveany}.hpp`, `port/resources/translations/*_ui.txt`
- **Verified:** four hidden games (OpenGL): a profile with both old switches on, one turn 1214 had put at SAVE ANYWHERE, one at SAVE ANYWHERE by choice, one at CHURCH ONLY; SAVE GAME wrote its slot and SAVE AND QUIT the autosave (the slot at SAVE ANYWHERE). **Not looked at:** LOAD GAME, grey in a game started past the main menu, which fills the list of cities

**Problem.** The owner: only SAVE AND QUIT was left, SAVE GAME had gone; the two systems were to be joined, not one of them removed. Turn 1214 had made them values of one switch, and a profile with both on lost one.
**Now.** SAVING at AUTOSAVE has both: autosaves, and SAVE GAME into ten slots. SAVE ANYWHERE is SAVE GAME without autosaves, CHURCH ONLY neither. MODERN starts at AUTOSAVE; a MODERN profile that had both gets them back once (`port_saving_1225`).

## Turn 1226 — gait solved from the feet, a boxer's punch, grenades held, smooth bonnets, the intro as it was

- **Date:** 2027-01-02
- **Area:** peds
- **Files:** `tools/models/gait.py`, `tools/models/pedpose.py`, `tools/models/pedclips.py`, `port/3D/ped_clips.hpp`, `port/3D/models3d_draw.cpp`, `port/3D/frame3d.cpp`, `tools/models/carsmith/{hull,car,core,styles}.py`, `assets/models/cars/*`, `port/compat/src/bink.cpp`
- **Verified:** ctest 14/14; check_shaders all sound; carcheck 83 cars 0 flagged; cabincheck 0 flagged; pixelcheck 0.53 % missing, 0.62 % extra; poses of walk, run, punch, grenade and bottle written from the game; intro at 15 frames a second

**Problem.** Feet slid in a run, arms swung only ahead in a walk and stretched behind in a run; the punch was a crooked reach with open hands; fingers did not close round a grenade, which stood in the thigh; bonnets were uneven and their black lines broke off; SMOOTH MOVIES (turn 1221) made the intro worse, and its logo has black to the right and below.
**Fix.** `gait.py` solves hip, knee and hips' height from a foot that goes back at one speed; new `FreeArm`; `Punch` keys with guard, hips and shoulders in the blow, played as a ring through a smooth curve; grenade and bottle fitted to the hand, `ThrowArm` with a real wind-up, a throw starts at its beginning. Cars: `hood_fair`, `_join`, front line always drawn. SMOOTH MOVIES removed; `bink.cpp` shows only the logo's own 627 x 467 over the window for the first 122 frames of intro.bik (the black is in the file).
**Measured.** Speed of a planted foot: walk .32–.48 -> .40–.43 cells a cycle, run .31–.55 -> .70–.72 (the ground goes by at 1.0).

## Turn 1227 — Arrow buttons to steer a car on a touch screen

- **Date:** 2027-01-02
- **Area:** touch controls, menus
- **Files:** `port/src/touch_controls.cpp`, `port/src/settings.{hpp,cpp}`, `port/resources/translations/*_ui.txt`
- **Verified:** a desktop build with the touch controls, hidden, 2340 x 1080, scripted fingers: left, right, a slide from one arrow to the other, two fingers, a press above the arrow; the slider as before; both settings in the Polish menu; ctest 14/14; check_shaders all sound. Not run on a phone

**Asked.** A player wanted left and right buttons for driving.
**Now.** CONTROLS > GENERAL > TOUCH SCREEN has CAR STEERING: SLIDER (default) or BUTTONS. The group is also shown in a desktop test build with the touch controls.

## Turn 1228 — A lower camera behind the tank

- **Date:** 2027-01-02
- **Area:** camera
- **Files:** `port/3D/frame3d.cpp`
- **Verified:** the tank in the 3D view (OpenGL, hidden) at six pitches from the highest look up to the steepest down, and from three other sides: the crosshair is clear of it in all; ctest 14/14; check_shaders all sound. Not tested: a phone, shooting on the move

**The owner.** The tank's camera is too high; lower it, but the tank must not hide the crosshair.
**Now.** The camera looks over a point 0.84 cells above the road (1.31 before; the turret is 0.54 high), tilts 0.14 down (0.20) and stands a little nearer (2.5 for 2.7). Aimed steeply down it rises, as the gun's end would come under the crosshair; before, it did so at the steepest.

## Turn 1229 — Release 0.4.0

- **Date:** 2027-01-02
- **Area:** packaging, docs
- **Files:** `port/version.txt`, `port/src/menu_shell.cpp`, `README.md`, `docs-3d/screenshots/grass.png`
- **Verified:** see the notes of the release

**Now.** Turns 1192 to 1228 go out as 0.4.0: Linux (AppImage and tar.gz), Windows, Android. Android's versionCode is 400.
**The picture.** Taken with `REG2_3D_GRASSLAYERS=3`, which is what ULTRA draws: on the integrated card the slow frames turn the blades off by themselves (`PortDeviceTier::Relief`).
**Found.** The Windows build had been broken since 0.3.0: `menu_shell.cpp` took `xr_session.hpp` before `Draw.hpp`, and with it the short `<windows.h>`, which has no `timeGetTime`. The order is changed. Build Windows too now and then.
