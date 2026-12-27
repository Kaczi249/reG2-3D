# STATUS — reG2-3D work log

`README-3D.md` says *how*; this file says *what and when*: the **open items** and the **recent turns**.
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

6. **OPEN — another sprite pass: details and ornaments per car.** Focus on the bonnets/grilles ("maski"): everything
   the sprite draws per car should be geometry, and a detail must sit on the body (no floating trim — turn 258
   removed the belt strip, the vent plates and the belt-height mirror box for that reason).
   Done since t264: screens taper/split/V-apex (t311–314), end panels and the truck windscreen (t318), roof as paint
   and wheels clear of the body (t323), 1940s pontoon fenders closed (t616, 618), `straight_side` limited to the
   cabin span (t628), trains' coupling gap (t629), Fire Truck widest at the cab (t630), Beetle mudguards (t635),
   Tank track pods (t636), glass winding and canopy rows (t639), passenger cars +9 % (t642), flat wagon (t644), rail
   cars keep their measured flank (t645), wrecks' burnt waist (t648), Fire Truck cargo (t650), Tank end prongs
   (t653) — details in those turns.
   **Still open:** the wing is a shell on the hull's flank rather than a shaping of the hull; the 12 pontoon cars
   whose sprite fails the catwalk test keep the wide bonnet; the sprite's *detail* art inside the outline (the Box
   Car's two wagon bodies with their coupling gap, the trains' inset side rails, per-car bonnet vents/ornaments) is
   still modelled only as a plain top.

11. **OPEN — weapon hold and walk animation — more bones.** The body is still stiff: add skeleton joints (spine,
    shoulder/upper-arm twist, wrists) in `BuildBones` / `JointAnim` (`port/3D/models3d_draw.cpp`, ~3900–4800).

18. **OPEN — code review, propose further improvements** for the 3D layer.

21. **OPEN — the 3D view to Vulkan.** Design and the stage log: [VULKAN-3D.md](VULKAN-3D.md). Done: V0–V5
    (t278–t292), per-frame path the desktop default since t341, the `RENDERER` option OPENGL / VULKAN since t353
    (registry `port_3d_renderer`, a switch needs no reload). **Left:** the shared-frame hand-off (Linux EGLImage /
    Windows NT handle, opt-in `REG2_3D_VKSHARED=1`), the GL capture loop, retiring the GL 3D passes (queue item 4 in
    [VULKAN-3D.md](VULKAN-3D.md)).

22. **OPEN — Android device checks.** `adb logcat | grep render3d` for the `light budget` line and any `link error`;
    `REG2_3D_PROF=1` per-pass timings if the Mi 9 Lite frame rate is still low (try `REG2_3D_DYNLIGHTS=48`,
    `REG2_3D_LAMPSLOTS=4`, `REG2_3D_NOLAMPSHADOW=1`); next lever if still too slow: render the 3D target at a
    fraction of the frame size (`TargetWidth/TargetHeight` in `pass3d.cpp`, the post pass reads `sWidth`/`sHeight`)
    — trades sharpness.

25. **PARTLY DONE — `build_car.py` follow-ups (turn 298 review).** Done: `REG2_BUILD_STATS` (stage timings, t428) and
    `tools/models/blender/test_build_car.py`. Open: the `CarBuilder` refactor of the module globals (`kind`, `style`,
    `width`, `length`, `base`, `belt_line`, `window_top`, `cabin_half`, `DOORS`, `WHEEL_RADIUS` make the builders
    order-dependent).

26. **OPEN — the plan texture on the wrong surfaces and the flat lacquer** (turn 301; the measurements are in the
    Turn 301 section — the old `car-texturing-fragment.md` code extraction was dropped in t889):
    a. arch lips (`add_arch_lips`) and the Beetle fender domes stand over the sprite's wheel pixels and get the
       sprite's tyre/arch colours (measured 2–3× darker than the paint) — give them a material or a plan uv that
       skips the wheel rows, or force the paint lacquer there;
    b. the nose/tail caps sample `uEndTex` with `u` across the width and only a few sprite rows in `v` → vertical
       stripes; taper the caps or paint them from the flank band (`PlanUv`'s `0.26` cap fallback goes with it);
    c. the lacquer (`mix(texel, lacquer, 0.90)`) and the 25-tap above-band average erase the sprite's own shading,
       stripes and vents on the bonnet/roof — lower the lacquer inside a panel (or bring back the analyser's
       high-pass detail the pass comment still mentions);
    d. glass is a flat material tint only (the Stinger/Schmidt dome is one black balloon): put the sprite's measured
       glass band on the dome, paint the rest.

31. **OPEN (partly) — night shadows after turn 387.** Verified in t390 (Linux OpenGL): b (map-light flicker is the
    original's behaviour), c (the night look numbers), e (lamp shadow direction with bodies in the pool).
    **Done in t925:** d — the Vulkan night look re-measured after t387 (shared `Shade`, `core.glsl`,
    `BeginLampShadows`): `vkmodels`/`glmodels` **0.195–0.286/255** mean and `vkpost`/`glpost` **0.22–0.32/255** at
    the construction yard, the spawn alley and the lamp pool (hours 0 and 22), the lamp shadows live in Vulkan
    (`REG2_3D_NOLAMPSHADOW=1` A/B 1.53/255, 6.99 % > 8; `REG2_3D_LAMPSHADOWVIEW=1` draws the player's shadow at his
    feet). **Open:**
    a. the shipped Windows release exe was still t386 (`build-release.sh windows` failed with Permission denied
       while the user's game ran from `release/release-windows/`; the private A/B build `build/build-windows-opt`
       also carries a parallel car WIP and must not be copied into `release/`).

35. **OPEN — port candidates from Grand-Theft-Auto-2-Recompiled.** Plan and status table §0:
    [PLAN-GTA2-RECOMPILED.md](PLAN-GTA2-RECOMPILED.md). Done: P1.1 (t422), P1.3 sprint/jump (t425), P1.2 (t433),
    P1.4 (t436), P1.5 (t442), P1.6 (t449, 453, 461, 465), P2.1 (t472), P2.2 (t480, 487), P2.3 analogue feel (t488),
    PUNCH (t492); P2.5 mods skipped (t488). Open: the rest of P2.3 (mapping by function, CAMERA PAN, TURRET AIM,
    device button symbols + pad picture, on-screen keyboard), P2.4 minimap extras, P2.6 librashader, P3.1 CJK,
    P3.2 ped/traffic density, the P1.3 cheat switches, the P1.6 neon mask.

36. **OPEN — port candidates from gta2-frontend-fix.** Plan: [PLAN-GTA2-FRONTEND-FIX.md](PLAN-GTA2-FRONTEND-FIX.md).
    Done: P2.1 menu style details (t430), P1.3 loading screen (t443), P1.1 MOUSE AIM (t450), P1.2 weapon-reach
    reticle (t558), `rat_watch.py` watch table. Open: the rest of the PS1 skin.

37. **OPEN — the measured door spans (`door_art`) in the car specs (turn 500).** `doors.json` has the opening frames
    for 68 of the 83 cars and `cars.py --dump-spec` writes `door_art`, but the committed specs keep it empty: filling
    it moves the door-edge stations and broke the Box Truck's wheel seat (a lamp 3.9 mm into the front tyre) and the
    Fire Truck's trim (2 crossings, 1 overhang +0.042). Left: seat the wheels on `WHEEL_FLANK_PLAIN`, re-clamp the
    Fire Truck's trim to the measured door edges, turn `door_art` on and re-run `--intersect` / `--doors` / the
    overhangs on all 83.

38. **PARTLY DONE — complete rebuild of the particle effects (user, t610).** One 3D system, the same picture in
    the top-down view and in 3D. Done: the shared layer `PortParticles` (t619; one quad per particle, the shared
    effect textures exported to the 2D renderer, `Flush2D`), the game's own particle sprites on it (t626 —
    `ParticleQuadForSprite` / `CigaretteQuadForSprite` in `frame3d.cpp`), `fire_smoke` (t631), `gun_fx` (t632),
    `blastextras` (t634), `weather`'s rain (t637) and fog wisps (t643), the 3D ground-decal path for the oil slick,
    the mines and the blood pools (`IsGroundDecal` + `AddFlatSprite`, t646), `blood_effects`' tyre tracks, footprints
    and stains in the 3D view (upstream `fefb7054b`: `AddTopDownQuad` → `AddFlatQuad`), the tracer in both views
    (`EmitTracer` / `EmitTracer2D`, t908) and the 3D views' heat haze (turn 921 —
    `PortHeatHaze::Sources3D` into the post pass, `PostHeatOffset` in `shader/post.frag.glsl`, behind the back and
    in the top-down 3D frame, GL and Vulkan).
    **Still open:** the ground decals are not one list — the classic top-down frame draws the game's own sprites
    (skids, oil, mines, blood pools) and `blood_effects` its quads through `pgbh_DrawQuad`, while the 3D views draw
    `AddFlatQuad` / `AddFlatSprite` quads of the same art; no recorded shot pair (2D + 3D, same moment) per effect
    yet (the checks were single screenshots).

40. **OPEN — upstream GitHub triage.** `reG2-project/reG2` has (2026-12-25) 39 open issues and 62 open PRs. Merged
    in our `main`: the 26 clean jochenparm crash/regression PRs `#232`–`#262` (t652) plus the conflict resolutions
    `#242` (`city_map.cpp`), `#251` (particle files), `#261` (`menu.cpp`/`saves.cpp`), `#255`/`#256`
    (`PedGroup.cpp`); fork PRs `#45`–`#59` (t705–t759). Still to do: the rest of the upstream PR series (test-merge
    each with `git merge-tree --write-tree HEAD <ref>` first), the issues with no PR (`#200`, `#178`, `#171`, `#172`,
    `#140`, `#168`, `#228` on the 3D layer), then the feature PRs (take/defer/decline). The triage notebook
    `PLAN-NAPRAWCZY.md` was dropped in turn 889.

42. **OPEN (t875) — occlusion culling is cost neutral at the current batch granularity.** The screen-space grid
    (`port/3D/cull3d.cpp`) and the cluster gate drop 84 of 5 787 batches (1.5 %) in a wide street view, against
    0.045 ms of grid rebuild a frame while the camera moves; in Vulkan the drops break the contiguous-tile merges
    (1 917 -> 1 945 draws). A batch is a tile's faces over a 32-cell cluster, so its box rarely fits inside a hidden
    region. To make occlusion pay: split the batches finer (per tile, or per face group inside a tile) — a bake change
    that has to be weighed against the GL draw call count (a draw is ~1 us) — or occlude in the vertex/index range
    of a batch (the Vulkan path merges draws anyway). The mass cells are computed in `world3d_bake.cpp` (6 203 of
    72 743 solid cells, 1 086 boxes); a level whose roofs are closed differently may want that revisited
    (`REG2_3D_CULLDBG=1` prints the per-level counts).

43. **OPEN — the car-model plan's legacy list (folded from CARS-PLAN.md, which is no longer maintained).** The
    measured state is in [models-kb/05-car-state-and-open-items.md](models-kb/05-car-state-and-open-items.md), the
    per-turn numbers in `status/INDEX.md` (Area = cars). Left, in the plan's order:
    - **P6 — the arc in the cabin — done in t900, the screen filled the rake in t902.** The pane's plan profile
      (`glass.windscreen_band.arc`, six width shares from the cowl to the roof, cumulative max) shapes the
      three-box cabin's front rings and the pane: 33 cars carry one (32 built; the train cab is excluded), the Panto,
      Sports Limousine and Taxi from a synthetic band. In t902 the pane runs the **whole rake** up to the roof's own
      edge (`ws_glass_end = roof_front`, was 80 %: a painted brow sat at the screen's widest rows); 46 models
      changed. **t958**: the one-box screens run the whole rake too (`ws_t1 = cab_rake` in `build_onebox`, was
      0.74 of the rake — a painted brow over the top quarter), 12 models; **t961** pulled the pane back off the
      roof's front lip (the ring before the first chord under `WS_ROOF_SLOPE`, 13 models, 003 n.y 1.00 → 0.62, 067
      0.88 → 0.16). What is still open: the same arc + full rake for the *rear* screen (`rear_band` has no profile,
      and `rw_glass_start` keeps 82 %: a wedge rear pane to the roof folded at its top on 035) and the bubble's 0.80.
    - **P7 — the last 4 coplanar `--overlaps` pairs — done in t930, the fleet is at 0.** 072 1, 073 1, 074 2
      (`car_paint`, the wrecks) came from the fan triangulation of an arch-clipped twisted loft quad (0.3 mm twist
      in the (z, y) patch): the quad is cut as the two triangles `loft_quad` would draw, each clipped on its own
      and mapped inside its own plane. Closed in t900:
      047 13 and 040 2 (`car_glass` — the arc's new rings stopped the pane's corner cells folding). Closed in t897:
      017 17 (the arch lip clamped to `base_x + ARCH_LIP_MIN_PROUD`, 0.6 mm before `fit` compresses it to 0.25 mm),
      041/069 3+3 (pickup tailgate lip 1 mm into the gate's top band), 052 3 (van roof skin flush with the loft roof
      at the outer columns).
    - **P2 — the floating strips**: `flank_strip` (chrome spear), `add_rocker_strip`, `add_door_seams` are quads laid
      on the flank; target is a strip cut from the loft's own wall (or a section level).
    - **R1 — rounded loft end caps** (a flat fan `cap=True` → 2–3 rings); the end details have to be seated on the
      dome first (t833 measured and rolled back: 801 `car_chrome/car_paint` pairs).
    - **R2 — tub + greenhouse as one multi-zone loft** (two lofts with T-junctions at the A/C pillars today).
    - **R3 — glass and door seams inset** (1.5 mm inward instead of +2.2 / +3.0 mm outward), `box()` bevels (measured
      and refused t858), fins as a section swelling instead of `tri/quad`.
    - **R4 (second half) — adaptive sampling by curvature** instead of RDP (`simplify_profile`). Measured in t907:
      `DENSE_PROFILE_TOLERANCE` 0.006 → 0.008 costs plan IoU 0.9574 → 0.9569 (−0.0005) for −12 000 tris, 0.010 →
      0.9566 for −17 100 — refused on the "plan may not get worse" rule; the triangle budget came from the pane
      columns and `CABIN_ARC` instead (t907: 592 526 → 545 902 tri, `--slivers` 21 859 → 18 501, plan unchanged).
    - **R6 — `fit_sprite_bounds` without the post-deformation** (end details seated on the sprite's width at their
      rows, then `keep_z = 1.0`; t833 / t840 / t867 measured and rolled back).
    - **R8 — `nose_warp_z`** (fenders set back in z): `loft(warp_z=…)` must stop disabling the arch cuts first.
    - **P5 remnant** — the table band off the doorways on 12 more cars (t845 list: 4, 34, 26, 85, 59, 36, 22/30, 21,
      41, 63, 69, 28) where `_band_from_profile` refuses.
    - **P8 — the doorway behind an open door (turns 904, 906).** `--doors` is clean and the doorway is now backed by
      dark trim (`--insides` 0.820 fleet trim, 157 see-through cells). Done in t906: the `bubble` (046 Stinger) and
      `teardrop` (036 Schmidt) canopies get an interior shell — a dome 12 mm inside the canopy's own, lofted with
      `loft_dome` through the same arch stations (`arch_section` / `bubble_arch`), floor at belt + 4 mm; 046 trim
      0.50 → 0.83 (see-through 18 → 2), 036 0.17/0.00 → 0.50/0.21 (see-through 38/39/24/24 → 22/23/16/16); `--insides`
      no longer counts a rear leaf (`2L/2R`, 0 cells — a tail cap has no flank doorway).
      Left: (a) the belt band, the last 1–2 cm where the doorway still shows body paint — the tub's deck and the
      cabin's skirt's top edge. Measured in t928 (five cars 013/018/035/042/057, worktree only, all reverted):
      - **dark deck (inboard of the lid's edge) + dark skirt, both tested on the *warped* z** (`zz = z +
        windscreen_warp(x, z)`, the skirt's own `door_at(n.x, zz)` for band 0 too): `--insides` **0.989** trim
        (4 paint cells, 2 see-through), **`--intersect` 2–4 pairs per car** (013 4, 035 2, 042 2, 057 2, 018 0) —
        the pair is the trim skirt just inside a doorway's edge cutting the paint face just outside it (the tub's
        rings are unwarped, so a ring pair straddling the door edge can never agree);
      - dark deck + skirt painted (unwarped z): 8–12 pairs per car;
      - **per-z tub-shell ceiling** (`tub_int_ceil` = `min(belt, tub_mesh_lid_y(w, z)) - 12 mm`, the hypercar's own
        t927 rule) + skirt dropped in the doorway (`return None` from `cabin_material`, `loft` skips a `None`
        material): trim only 0.82 — the shell's *end wall* at the doorway's ends then cuts the deck (8–14 pairs);
        with the deck dark too: 0.947 trim, 50 pairs.
      The blocking coupling: the cabin's skirt is warped at its foot (`windscreen_warp`) and the tub's deck is not,
      so the two lofts' rings never line up and any material boundary inside the belt band leaves a strip where one
      is trim and the other paint. `windscreen_warp` is computed *after* the tub loft (line ~7233; the tub's
      `tub_material` is at ~6870), so the deck cannot be given the same warped test without moving the cabin-rows
      block (glass/roof_rows … windscreen_warp) above the tub loft — the next attempt's first step; (b) **closed in t927** — the 036 Schmidt's interior box (`shape == "hypercar"`) is a shell that follows the tub,
      with its ceiling read off the deck the loft built at the shell's own width (the deck dives to 2 cm at the
      tail): trim 0.50/0.50/0.21/0.21 → 0.83/0.83/0.58/0.58, see-through 22/23/16/16 → 6/7/2/2, `--insides` fleet
      0.820 → 0.828, 157 → 97 see-through;
       (c) **closed in t909** — the 3 `--overlaps` pairs on 026 `car_trim` (the one-box shell's floor
      2 mm higher over the arch, `bottom_at=lambda z: box_wall_bottom(z) + 0.002`; `--overlaps` 7 → 4, only the
      wrecks left); (d) **closed in t931** — the one-box, cab-box and tractor doors now carry their **window band**
      (the flank between the belt and the window top over a doorway is `car_paint_door_N`, so the pane hangs on the
      door's own frame), and the three shells' ceilings follow the body's own lid per z (`top_at` with
      `loft_lid_y` at the shell's own width); 017 Fire Truck 0.55 → 0.84, 058 Tow Truck 0.67 → 0.79, 041 Pickup
      0.81 → clean, 069 U-Jerk 0.73 → 0.96, 063 Truck Cab 0.17 → 0.67, 064 Truck Cab SX 0.35 → 0.85, 023-026
      0.88-0.91 → 0.85-0.89, 059/060 0.80-0.82 → 0.85-0.89, 085/086 0.73-0.79 → 0.80-0.90; fleet `--insides`
      0.828 → **0.842** trim, 1 241 → **1 123** paint cells;
       (e) **closed in t932** — the Truck Cab's fuel tank drum (63/64) that stood across the doorway: the drum's
      quads over a door are `car_chrome_door_N` (the door's own bright metal: `chrome` for the colour slot,
      `door_<n>` for the hinge and the door extras), so the tank swings with the panel; 063 0.67 → 1.00, 064 0.85
      → 1.00, fleet `--insides` 0.842 → **0.848**, 1 123 → **1 077** paint cells, 25 → 29/165 doors at >= 0.95.
       (f) **the audit reads the doorway's own outline since t933** (`insides_report` counts a grid cell only where
      the panel or its own glass covers it; the bounding rectangle reached past the panel at the top corner of a
      doorway that starts on the cowl and across the belt gap where the cabin's skirt starts above the tub's door
      part). Fleet on the same models: **0.950 trim, 245 paint cells, 99 see-through, 93/165 doors >= 0.95** — the
      old rectangle read 0.848 / 1 077 / 99 / 29. With the Land Roamers' shell (t933) 0.955 / 67 see-through.
      **closed in t948** — the belt strip: over a doorway the tub's deck inboard of the lid's edge is trim, the
      cabin's skirt (band -1) is trim, the cabin's end caps below the belt are trim, and the cabin's foot below the
      belt is no longer warped by the screen (`cabin_bow_warp`), so the two lofts' trim boundaries sit on the same
      ring; `with_stations` moves a station within 0.1 mm onto the door edge so the tub's and the cabin's door
      rings agree. `--insides` 0.9584 → **0.9904** trim, paint 245 → **21**, doors with trim share >= 0.95
      127 → **155/165** (clean doors, as `--insides` prints them: 95 → 127),
      `--intersect` 0. Open: 4 new see-through cells on 040 (the unwarped skirt no longer covers the doorway's
      front edge where the cabin shell's end was trimmed) and the canopy shapes (036/046) are excluded from the
      belt rule (their roadway already backs on the dome's own inside).
       (h) **from t948, hypercar closed in t951**: the **canopy** bodies (036 Schmidt, 046 Stinger) keep their own
      interior (the dome's inside); the hypercar's teardrop deck inside a doorway is trim and its dome skirt below
      the belt too (036 paint cells 3 → 0, `--insides` 0.861 → 0.882, no crossing: the 224 pairs the dark deck
      alone showed were the *paint* skirt crossing the deck, hidden while the deck was paint too). The **bubble**
      (046 Stinger) keeps the deck paint — under its warped dome the darkening gave no trim cell back and cut the
      dome's skirt (4 pairs).
       (j) **closed in t956** — the hypercar's belt row: the dome's inner floor sits **2 mm under the belt** over
      the doorway envelope (was belt + 4 mm, which left the row under the floor and above the deck), so the dome's
      first arc band starts at the belt and backs the row; the deck and the dome's skirt are trim across the whole
      envelope (the pillar between the Schmidt's two doors included) so the two lofts' trim edges agree. 036 trim
      0.882 → **0.972**, see-through 17 → **4** (doors 0/1 clean; doors 2/3 keep 2 cells of 24 each, the deck's
      tail dive where no surface exists above it), `--intersect` 0, fleet `--insides` 0.9911 → **0.9930**,
      see-through 43 → **30**.
       (i) **from t950**: the shell's trim threshold is `belt + 0.02` (was `belt + 0.03`), which recovered 2 of the
      4 cells the t948 unwarping had opened on 040. What is left of the see-through list is one class: a doorway
      whose measured `door_art` span starts ahead of the cabin (over the cowl) — 040 at z=-0.072 and 001 at z=0.083
      / 0.109, where the cabin's own top is under the belt and no interior exists above the deck; the deck below
      the belt there is still the tub shell's flat ceiling (`shell_top`) and the front bottom corner (001 at
      z=0.261) is the wheel arch lip's paint. 001: 6 cells, 040: 2, 042/022/030/059/060/083/085: 1-2 each.
       (g) **closed in t937** — the Tank's and the Big Bug's shell ceilings reach the doorway's own top edge: the
      Tank's flat 0.88-of-hull cap → `top_at` on `hull_top_y(z)`, the beetle's belt-height ceiling → the first dome
      ring above it. 054 0.833 → 1.000 (16 → 0 see-through), 038 0.870 → 0.978 (10 → 0), fleet `--insides`
      0.955 → **0.958**, 67 → **41** see-through, 95/165 doors at >= 0.95. What is left of the see-through list is
      all the deck behind the doorway (P8a): 036 Schmidt 17, 001 Wellard 6, 046 Stinger 4, the rest 1-2 cells.

44. **OPEN (t942) — the scan ped GLBs carry only the default outfit's 9 materials.** `build_ped_scan.py` builds the
    three `ped_*.glb` files from `assets/models/peds/src/human_src.blend` with `ped_skin`, `ped_eye`, `ped_iris`,
    `ped_pupil`, `ped_shirt`, `ped_pants`, `ped_shoes`, `ped_sole`, `ped_hair`; none of `build_ped.py`'s clothing
    layers (`ped_jacket`, `ped_vest`, sleeves, `ped_belt`/`ped_gloves`, `ped_shoes_boot`, hair styles 0..8, beards,
    faces) are in those files, so those outfit bits draw nothing and the NEKKID cheat's `kPedMannequin` look (remap
    26) has no `ped_mannequin` part to show. Either port the layers onto the scan's geometry or keep
    `build_ped.py`/`peds.py --procedural` as the fallback for the layered looks.

45. **OPEN (t966) — hero (render) car models: 2 of 83 started, the reference and the plan written down.** The user
    wants the per-car hand-authored Blender models rendered like the Gemini `TaxiXpress.py` reference
    (`/mnt/Storage/Games/GTA 2/tmp/atlas-pojazdy/referencje/gemini/`, 44 068 tri, 4.8 m, subsurf, inset windows with
    a recessed seal, separate fender solids with Boolean arches). Plan, technique map, materials, the diff against
    `build_car.py` and the per-car checklist: [models-kb/13-hero-car-pipeline.md](models-kb/13-hero-car-pipeline.md).
    State: 051 Taxi Xpress — the Gemini script now in the repo (`tools/models/hero/taxi_xpress.py`) and exported to
    the viewer (`assets/models/hero/car_051_hero.glb`, Hero group, 43 748 tris, t969, via `export_hero.py`);
    070 Z-Type — the second Gemini reference is in the repo too (`tools/models/hero/z_type.py`) and exported
    (`assets/models/hero/car_070_hero.glb`, 184 604 tri, Hero group, t972); the port's own `narzedzia/build_ztype.py`
    in progress; the other 81 to do — first one template per body type
    (001 Wellard saloon, 035 Benson coupe, 068 Van, 007 Box Truck, then a bus/train/tank), then the variants.
    These are **hero/render** assets only (metres, `TX_*` materials) — the in-game models stay `build_car.py` +
    `car_NNN.glb`. The in-game rebuild towards that geometry started t972 (1940s pontoon family, 18 cars: PCHIP wing,
    8/12-chord arcs, deeper roof crown); the portable techniques and the spec→hero-station mapping are
    [models-kb/13-hero-car-pipeline.md](models-kb/13-hero-car-pipeline.md) §7–8.

46. **OPEN (t971) — what is still unused in the 56 concept-art files** (`/mnt/Storage/Games/GTA 2/tmp/gta2-artwork/`,
    38 concepts + 18 renders, `manifest.csv`). Used so far: the police and SWAT palettes, the helmet's goggle band and
    shield badge, the vest's reflective stripes, the shoulder pads and the SWAT chest star (t957–964), the gang and
    service palettes (t964), the night city glow (t968) and the Race render's magenta dusk with the darker nights
    (t973). Left, in order of value:
    a. **the special agent / FBI** (`ConceptArts-GTA2-SpecialAgent2.jpg`: long black leather coat, swept white hair,
       dark glasses, two teal pistols). The game's FBI is the character body (158) in remap 0, drawn from its own
       sprite (a blue jacket and blue trousers — sampled shirt 0.15/0.23/0.33, pants/sleeve 0.16/0.36/0.58) with no
       garment layers; a coat needs new geometry (the jacket shell ends at the waist), the hair slot is white;
    b. **the characters' own details**: the scientist's black eye mask and the yellow/black hazard panel on the chest
       (`ConceptArts-GTA2-Scientist.jpg`), the Loonies' red "L" on the green hoodie (`ConceptArts-GTA2-Gangs.jpg`),
       the SWAT's balaclava (`Sketch-SWAT3`), the redneck's plaid pattern (a flat green now), a gang emblem on the
       Zaibatsu / Yakuza suits;
    c. **the weapons' art** (`ConceptArts-GTA2-Pistol / SUziMachineGun / Electrogun / RocketLauncher`, the Weapons
       render sheet, `Sketch-Weapons`): the shapes follow the game's HUD icons already; left are the art's teal/cyan
       receivers and the ElectroGun's blue muzzle glow (emission on `wpn_coil` / a muzzle light);
    d. **atmosphere**, what is left of it: the Anywhere City green-lit doorway (a green map light) and the cyan/blue
       neon accents (the traffic lights' blue lens already reads blue) — the dusk magenta went in t973;
    e. **the car renders and wireframes** (Z-Type, Wellard, CopCar, Benson, The Chase, WantedLevel, PoliceChase,
       `TAXI-GTA2-RENDERWIREFRAME.png`, `COPCAR-GTA2-RENDERWIREFRAME.png`) are hero-model references — item 45's
       workstream decides.
    The "Unknown 1..9" / Shooter / HareKrishna2 sheets have no canonical game look; the promo logo and the magazine
    covers have no in-game use.

### Closed (dropped from this list in t889; details in the turn log)

1–5, 7–10, 12–14, 16–17, 19–20, 23–24, 27–30, 32–34, 39, 41.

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

### Recent turns (the newest; older turns: [status/INDEX.md](status/INDEX.md))

## Turn 863 — R9: `parts.details` stops reading paint reflections and dark patches as ornaments

Full entry in [CARS-PLAN.md](CARS-PLAN.md). The detail list of `carparts.analyse` accepted every small non-paint
blob (`DETAIL`), soft shading on a roof or a boot included, and `add_measured_details` turned an "ornament" into a
chrome plate — the Box Car 6 carried two on its roof (231 px) and its wagon bed (197 px). Two filters in the details
block (`tools/cars/carparts.py`, constants `DETAIL_DIFFUSE_GRADIENT = 0.25`, `DETAIL_ORNAMENT_PEAK = 0.0`, helper
`_dilate`): a blob whose 1-px outline gradient is under 25 % of the panel's paint contrast (p92 − median) is a
reflection, and an "ornament" whose brightest pixel does not beat the paint 2-3 px around it is a shadow or a dark
fitting. Measured on the 83 sprites (605 accepted details): `gr/span` median 1.02 on ornaments, 0.67 on vents; the
cut is deliberately conservative — at 0.5 real pieces dropped out (SWAT lightbar pods 0.27-0.34, the hot rod's
spear 0.29, the ice cream's swirl 0.36). 17 ornaments and 18 vents gone (e.g. Tanker 55 roof 16 px, hot dog vans
roof −0.044, train 60 roof 259 px, Truck Cab 63 tyre −0.216, Meteor 48 lamp cluster −0.148); 19 specs, **3 models**
(006, 055, 078). carcheck **83 / 0**, plan 0.9574 (unchanged), `--intersect` **30**, `--overlaps` **373**,
`--slivers` 20 501 → **20 493**, `--doubles` 0; fleet 546 640 → **546 584 tri**.

## Turn 864 — the car's light cone sits at its lamp (dynamic), and the headlights cast dynamic shadows

- **User report**: the light cones added as effects on cars are sometimes placed above the car's bonnet; they should
  follow the car's lamps dynamically. And: can the car lights also cast dynamic shadows? (Plus: keep improving the
  lighting and its cost.)
- **What was measured first** (hidden run, bil, `day_start = 22` in the profile so the *game's own* clock is at
  night — with the `hour 22` override the game's `gLightScale` stays 0 and `port_FrameLights` drops every submitted
  car light, `[framelights] … bright 0.000`, which is why the 3D view showed `[shaftdbg] 0 beams` in the test
  profiles): at night the traffic submits 40 lights, 6–14 beams reach the 256-light set
  (`[shaftdbg] 256 lights -> 0 halos, 14 beams`), all at z 2.00 (the car's sprite z = road plane).
- **The cone was placed from the road plane** (`EmitLightShafts`, `frame3d.cpp`): the beam light is submitted at
  the car's ground z (`CarLights`, `port/src/lights.cpp`), so the shaft sat at `z + 0.22` with a flat quad
  `0.30·range + 0.30` = 0.70 cells wide — taller than a low car's whole body (roof 0.37, headlamp 0.12), so the
  glow hovered over the bonnet on short cars and sat inside a tall van.
- **Fixed — the lamp anchor is dynamic from the model**:
  - `Model::mLampFront` / `mLampRear` (`models3d.hpp`, computed in `Load`, `models3d.cpp`): the centroid of the
    front-lamp meshes ("lamp" material, not `lamp_rear`/`roofsign` — the `CarSlot` rule) and of the tail-lamp
    meshes, in the model's space. Measured over the 83 cars: headlamp 0.119–0.236 cells over the road.
  - `PortModels3DDraw::HeadlampNear(x, y, maxDist, &z)` (`models3d_draw.cpp`): places both lamp centroids with the
    car instance's transform — scale, slope tilt (`mTilt`), facing, offset, the vertex shader's own order
    (`CarLampWorld`) — and returns the z of the nearest lit lamp of the frame's cars.
  - `GatherFrameLights` (`frame3d.cpp`): for every submitted beam (`mBeam > 0.5`) within 1.2 cells of a car's lamp
    the light's z becomes the lamp z and its ceiling `lamp z + 0.5` (what `port_LampLight` had set from the old
    z). Measured (`[headlampdbg]`): `beam at 50.69 96.17: matched (nearest 0.21 cells, z 2.213)`; lamp lights
    `[lampshadow] slot 0: … 3.14 beam 1` on the level-2 ramp (was 2.00/3.00).
  - `EmitLightShafts`: centre `z = light z + 0.02`; the quad's height follows the lamp —
    `wide = 2·lampAbove·mist` with `lampAbove = light z − LampGroundZ(x, y)` — so the glow spans from the road up
    to twice the lamp height (0.29–0.49 cells instead of 0.70; `[shaftdbg] beam at 54.15 95.27 3.23 (0.21 over
    the road), len 0.90 wide 0.45`). A beam with no model lamp nearby (a car behind the camera) keeps the old
    height and size.
- **Headlight shadows** (`BeginLampShadows`, `pass3d.cpp`): beams take lamp shadow slots again — turn 186 had
  removed them as the suspected source of the amdgpu ring timeout, whose real cause was the non-uniform derivative
  fixed in turn 185 (`gFacetNormal`, `uDynShadowSlot`). What the return adds: a cap of 2 beams
  (`kBeamShadowSlots`), a 14-cell reach cut (`kBeamShadowReach`), a narrower cone (`tan` 1.8 instead of 2.4 — the
  beam's half width is `0.06 + 0.58·ahead` and the shadow camera sits at the lamp looking along the beam, tilted
  0.35 down), and the beams sit behind the point lamps (a beam beyond the cap never displaces a street lamp).
  `REG2_3D_BEAMSHADOW=0` is the A/B switch. Measured: `[lampshadow] 16 slots active` with 2 beam slots
  (`slot 0: light 142 at 48.36 95.36 3.14 beam 1 range 1.5`); `REG2_3D_PROF` at the night traffic street — lamp
  shadows **0.70 → 0.95–1.02 ms** of CPU command time (+0.27 ms a frame on 16 slots), frame 6.8–7.1 ms, fps 144.6
  with beams vs 144.0 with `BEAMSHADOW=0`; no `amdgpu ring gfx timeout` / mesa error in any of the runs (RX 9070
  XT, 2560×1440, GL).
- **Switches / logs**: `REG2_3D_BEAMSHADOW=0`, `REG2_3D_HEADLAMPDBG=1` (`[headlampdbg]`), the new
  `[shaftdbg] beam at …` lines under `REG2_3D_LIGHTSHAFTDBG=1`.
- **Docs**: README-3D (env rows `REG2_3D_BEAMSHADOW`, `REG2_3D_HEADLAMPDBG`, `REG2_3D_LIGHTSHAFT` extended,
  `### Turn 864`), PLAN-3D.

## Turn 865 — bonnet wings (`wing_top_section`): the profile anchored to the ring, fade rows — Medicar 34 clean, Cop Car 12 too

**What was wrong.** `wing_top_section` (turn 831) laid the fender crest and the catwalk valley on the section's
`up` points by arc-length resampling (`on_path`) of a polyline whose shape changes with z: the wing's valley runs
from 0.42 to 0.62 of the half width over the Medicar's bonnet and the crest height varies with it, so the same
vertex index sat on a different feature from ring to ring and slid across the crest and the valley. The loft's rows
zig-zagged, the ring beside the cowl folded over itself, and where the wing blended back into the box (`k` → 0 over
0.22 of the bonnet) the folded profile sprang open in a single quad — a fan of long triangles into the shoulder.
The user: "maska jest strasznie pofałdowana i lakier się krzywo rozchodzi, trzeba ją wygładzić i zoptymalizować".

**The change** (`tools/models/blender/build_car.py`):

* `wing_top_section`: the profile is a fixed list of waypoints over u ∈ [0, 1] (shoulder → bonnet centre: outer
  fender wall, crest, inner wall, valley, cheek, dome) and the ring's j-th point above the shoulder takes
  u = (j + 1) / (n + 1) — the same feature on every ring, so the mesh lines run straight along the bonnet.
  `on_path` is gone; `lid_edge` is the vertex the profile put nearest `x_edge` (the valley) instead of the fixed
  index 3 of the `up` run.
* `wing_fade_rows(stations, wing_z0, wing_z1, fade, pitch=WING_FADE_PITCH, clear=0.010)` (new, beside
  `with_stations`): the station rows where the wing fades back into the plain section — every 2.2 cm and at least
  1 cm from the stations the body already has (a row a hair beside one of them is a needle triangle). It replaces
  the 11 evenly spaced bonnet rows both builders got in turn 824 (`build_onebox` Medicar, `build_threebox` Cop
  Car): those were spread over the whole bonnet and its wheel-arch band filter dropped them exactly in the fade
  stretch, which is why the fan survived them.
* `WING_FADE = 0.22` (the wing's fade share, both cars) and `MEDICAR_WING_FADE = 0.36` — the Medicar's box ring
  has further to unroll than the Cop Car's tub; at 0.22 the van's cowl corner still showed a small tuft.

**Measured.** Fleet rebuilt (83 / 83, only 34 and 12 differ from the committed models): Medicar 34
5 645 → **5 442 faces** (−203, the fade rows are fewer than the 11 bonnet rows they replace), Cop Car 12
6 098 → **6 040** (−58). `carcheck --all` **83 / 0**, plan 34 0.9234 → **0.924**, 12 0.9608 → **0.961**;
`audit --intersect` 0 / 0, `--doubles` 0, `--overlaps` 15 / 0 (unchanged), `--slivers` 34 166 → **161**,
12 340 → 353 (needles under 0.002 of the longest edge: 34 14 → 17, 12 23 → 23). Hidden run: `[models3d] 139
models, 748 581 triangles, 0 failed`. Offline renders with the Medicar's own sprite sheet (sprite 29): the cream
bonnet / red wing boundary is a straight line and the bonnet shades as a dome with the two valleys — the committed
build showed the lumpy patches and the wavy boundary.

## Turn 864 — a window is not a decoration: the sprite's glass bands are ignored, the model's own panes show

**The user's direction.** "Dalej jakieś artefakty, szyb nie nakładaj jako lakieru, ignoruj je jako dekorację,
samochody mają własne panele szyb."

**What the shader already does** (`port/3D/shader/models.frag.glsl`, the `glassFace` block): a car's own glass faces
keep the glass material's smoked tint and never read the sheet — only a canopy's dome (`glassArt`) wears the plan's
glass band. So the sprite's window pixels reached the bodywork only as plan detail on the **paint** faces beside and
beyond the pane: sharpened window art on the bonnet, the roof and the cockpit (the Pickup's cab, the Tank's, the
Beamer's cockpit, the Minx's cab, 7 159 glass-class detail pixels over the fleet, all material class 1).

**The change** (`car_livery.cpp`, `Analyze`, a final pass after the shares and the region picks): a window is the
glass-class detail component (`isClassGlass`) that runs across the body — 4-connected, at least 40 pixels and a row
at least 35 % of the body's width (`bx1 - bx0 + 1`). Its pixels lose the detail bit and take the panel's own lacquer
(`mLabel = mFillLabel`, `mPaint = 255`), the same fill the silhouette ring uses: the panel's lacquer carries on
under the pane and the model's own glass handles the window.

**Measured** (77 sprites, the standalone harness over the class maps, verified equal to the rebuilt game dump on
sprite 36: 423 detail / 1 634 paint pixels): detail **58 442 → 54 033** (−4 409 over 21 sprites): Beamer 5 −386,
Pickup 36 −389, Arachnid 38 −372, Maurice 35 −372, Morton 34 −356, T-Rex 51 −323, Miara 32 −308, Hachura 43 −128,
Minx 12 −203, Tank 48 −215, Furore GT 76 −63, Michelli Roadster 47 −240, Meteor 41 −263, Taxi 50 −127,
Taxi Xpress 56 −83, Truck Cab 57 −105, Eddy 13 −175, Bug 8 −47, GT-A1 17 −135, Pacifier 3 −269, Benson 40 −51,
Armed Land Roamer 19 −68.

**Rejected (measured)**: ignoring every `isClassGlass` pixel — 7 146 px, but the material model reads small grey
fittings as glass too: the Fire Truck's hose reel (104 px, its widest row 29 % of the body's width) and the vans'
grilles. Without the size/span gate the Fire Truck's reel came out as speckled lacquer with a dotted ring of the
pixels the mask missed. The gate leaves them as art.

**Open**: the ignored area carries the panel's lacquer; under a canopy's dome pane that reads as darkened body
paint. If the user wants the flat glass tint (the sprite's glass colour) there instead, it is a reserved label in
`mLabel` plus a `ColourAt` branch — measured next to the current result.

## Turn 867 — R6 (koniec karoserii w stopie) zmierzone i odrzucone: trzy warianty, żaden nie przechodzi bez zwężenia nosa

Full entry in [CARS-PLAN.md](CARS-PLAN.md). `fit_sprite_bounds` trzyma model w stopie, ściskając zewnętrzne 8 %
każdej połowy długości (`k = 0.52` na car 12) — i razem z kadłubem ściska detale końca. Sonda przed `fit` na 83
autach: przód średnio **33.0 mm** ponad stopę (mediana 31.3, max 55.5 — pociągi), tył **21.9 mm**; kto wychodzi:
`car_lamp` 79 aut (3.1 cm), `car_lamp_rear` 76 (1.8 cm), `car_bumper` 73 (3.0 cm), `car_trim` 74 (do 5.6 cm),
`car_chrome` 58 (do 5.2 cm), `car_tyre` 2 (4.2/4.5 cm), `car_glass` 13 (1.0 cm). Wariant A „sztywny koniec" (rampa
Z o nachyleniu ≥ 0.5, wszystko za płaszczyzną końca przesuwane sztywno): detale odzyskują głębokość (grill 12.9 →
24.8 mm, domek lampy 8.1 → 15.7 mm), `--slivers` 20 493 → 20 220, `--intersect` 30 bez zmian, ale czapka kadłuba
(wiersz 0 sztuki) wjeżdża na pierwszą stację: **45/83 aut traci > 5 mm półszerokości** tam (Wreck 6: 174 → 125 mm
wobec 173 mm sylwetki), plan 0.9574 → 0.9564. Wariant B (klamrowanie osi koła): koło Spritzer 45 okrąglejsze 0.598
→ 0.823, ale plan 45: 0.9723 → 0.9580, 7: 0.9694 → 0.9509. Kod wrócił do HEAD; zostaje zadanie: detale końca
budowane do szerokości sylwetki na swoich wierszach albo kadłub kończony otwarty.

## Turn 868 — P6 first slice: the measured `windscreen_bow` now bows the screen on table-placed bands too (10 cars)

Full entry in [CARS-PLAN.md](CARS-PLAN.md). `screen_bow_warp` (build_car.py) required `windscreen_measured`, so the
10 cars whose band came from the game's table (32, 7, 17, 33, 86, 56, 34, 41, 18, 75) stayed flat even though the
art's own glass in those very rows bows (3.50 px on the Stretch Limousine, 2.95 on the Box Truck). The bow is
measured in the rows the builders place the screen from (`windscreen_base = z_of_row(ws_rows[0])`), so the gate is
dropped. Model bow (carcheck): 32 0.0001 → 0.0125 m, 7 0.0000 → 0.0079, 33 → 0.0060, 86 → 0.0038, 34 → 0.0069,
56 → 0.0018, 18 → 0.0033, 75 → 0.0057 (41 −0.0021 → −0.0004; 17 not sampled). Three-box lofts the cabin itself
(`warp_z=windscreen_warp`); cabbox/onebox bow the screen pane with `follow=True` on the unwarped wall. Gate: carcheck
**83 / 0**, plan 0.9574 (unchanged), `--intersect` **30**, `--overlaps` **373**, `--slivers` 20 493 → **20 514**,
`--doubles` 0, tris unchanged (450 403 → 450 406 verts). Left for P6: the plan arc (taper to the cowl) — needs a new
measurement (the `windscreen_band` is zero on all 21 onebox / 8 cabbox / 2 tractors).

## Turn 868 — a sheen closed inside the paint folds away; the lacquer colour is the averaged paint

**The user's direction.** First: "dalej jakieś piksele z dupy na masce itd." (the Pickup's bonnet still showed gold
blobs after turn 864), then: "może inaczej, zbierz dane dominującej barwy, uśredniaj ich odcienie i jasność i na
tej podstawie twórz lakier."

**What the gold blobs were.** Ran the gloss-folding pass with `REG2_3D_CARGLOSSDBG=1` over the 77 dumped sprites:
221 gloss-candidate patches, 124 rejected. The Pickup's two bonnet chevrons (14 px at (23,55), 15 px at (32,55))
are gloss candidates (same hue/sat family as the brown paint, 2.66–2.72× brighter) rejected by the rim tests: rim
share 0.30 / 0.14 (the paint around them is the dark side of the shading, below the mid-luminance) and 15 px < 24
so not "big". Their rim is **100 % paint** — no outline, no glass, no other material around them (the class map
reads them as a lamp, mat 6, but that is the classifier fooled by the bright warm pixels). Same pattern on the
Meteor's bonnet oval (19 px), the Beamer's nose marks, the Spritzer's nose, the GT-A1, the Bus, the Stretch
Limousine.

**Change 1 (`car_livery.cpp`, `Analyze`, the gloss-folding patch loop): `closedPaint`** — a gloss patch that is
`<= 32 px`, sits on `>= 6` opaque non-gloss neighbours with `>= 80 %` of them labelled paint, and is `>= 1.45×`
brighter than its paint is the artist's sheen drawn inside a panel: fold it (`foldWashOut`, like the other
accepted gloss patches). A real lamp, grille or emblem sits on its own dark outline or against glass / the
silhouette, so its rim is not all paint. Measured (77 sprites, harness on the class maps): **detail 54 033 →
52 875 (−1 158 over 38 sprites)**; the biggest: Spritzer 39 −111, Bus 10 −88, Arachnid 38 −84, Stretch Limousine
27 −84, Train FB 55 −66, Shark 16 −65, Garbage Truck 18 −61, A-Type 37 −60, Dementia 23 −59, GT-A1 17 −58,
Beamer 5 −42, Benson 30 −41, Truck Cab SX 58 −36, Tank 48 −33, Medicar 29 −31, Pickup 36 −29 (exactly its two
chevrons), Furore GT 76 −28. Three sprites gained a few pixels (+40 Aniston, +11 T-Rex, +3) — folding changes the
neighbourhood the ridge pass reads.

**Change 2 (the same block of `Analyze`): the lacquer colour is the averaged paint.** The cluster's representative
colour was the weighted median of one histogram peak step (a single palette step; many cars came out darker than
the paint the sprite shows: 88/51/42 where the paint's own pixels average 128/92/71). Now it is the average of the
cluster's own pixels — circular mean of the hue (a hue straddling the 0/2π seam does not average to cyan), mean
saturation, mean value, weighted by `sat² + 0.01` as the medians were — converted back with a new `HsvToRgb`, and
the extremes still stay out (25th–85th luminance percentiles: the deepest shadow and the brightest gloss are the
artist's light, not the paint). `WeightedMedianOf` is now unused and removed. Fleet: every sprite's segment raw
colour changes, e.g. Bug 8 raw 88,51,42 → 129,86,66 (lacquer 70,41,34 → 103,68,53), Cop Car pale 182,197,220 →
170,185,203 and dark 34,59,93 → 61,91,137 (lacquer 27,47,74 → 48,73,110), Pickup 98,60,48 → 99,63,50,
Tank 49,64,21 → 66,79,34, Fire Truck 96,23,16 → 91,25,16, Bus 191,168,157/113,77,60 → 175,154,144/112,79,61.

**Measured together** (t864 HEAD → this build, 77 sprites): **detail 54 033 → 52 372 (−1 661)**; the averaging alone
is −503 net with shifts both ways (less detail: Train FB 55 −151, Transporter 60 −418, Wreck 0 65 −189,
Van 68 −111, Tank 48 −106, Hot Dog Dummy 3 24 −97, Transporter 66 −84, Rumbler 71 −80, A-Type 37 −71, Train 59 −71;
more detail: Hot Dog Dummy 4 20 +504 — its two yellow bun bands are no longer a shade of the averaged brown and
stay art, Wreck 9 74 +183, Tanker 49 +116, Garbage Truck 18 +89, Meteor 41 +83, SWAT Van 52 +71, T-Rex 57 +63).
Game rebuilt, all 83 sheets redumped to `/tmp/reg2-livery`; in the viewer the Bug is an even medium brown, the
Cop Car a slate-blue flank under its pale roof, the Pickup's bonnet clean of the gold chevrons.

## Turn 869 — car lamp source in front of the nose, closer/lower camera, per-batch GL texture cache

**The user's direction.** "światła z aut, źródła nie mogą się wbijać w model, bo potem jest rzucany przez sam
model, trzeba je dać troszkę przed reflektorami. popraw kamere, odrobine bliżej w pojeżdzie, dla postaci trochę ją
obniż i przybliż" — and, before that, "kontynuuj dalszą optymalizacje i usprawnienia, render musi być jak
najbardziej wydajny nie tracąc na jakości".

**What was wrong with the lamp anchor** (`models3d.cpp`). `Model::mLampFront` was the centroid of the whole
`car_lamp` material, and that material is not only the headlamps: a police car's roof light bar is in it, and so
are marker lamps on the wings. The centroid landed up to 0.44 cells behind the bumper, i.e. inside the body — the
beam's light was then shadowed by its own car in the lamp tile. `Load` now picks a **band**: the `car_lamp`
vertices within `kLampBand = 0.12` of the model's front-most lamp vertex (rear: `lamp_rear` at the rear-most),
and stores `Model::mFrontZ` / `mBackZ` (the whole model's extreme vertices). Fleet measurement: the lens sits
0.002–0.043 cells behind the nose, 0.092–0.236 high.

**The light is pushed out in front of the body** (`GatherFrameLights` in `frame3d.cpp`,
`PortModels3DDraw::HeadlampNear` in `models3d_draw.cpp`). `HeadlampNear(x, y, maxDist, &z, &lampX, &lampY,
&bodyAhead)` now returns the lens's ground position and how far the body reaches past it along the beam
(`(lampZ − mFrontZ)·scale` front, `(mBackZ − lampZ)·scale` rear). A beam light (`mBeam > 0.5`) is moved along its
own direction to `lens + bodyAhead + kHeadlampClear`, `kHeadlampClear = 0.10` cells, only as far as it needs
(`need = bodyAhead + kHeadlampClear − already`). A light inside the nose was occluded by the car in its own shadow
tile; now it starts in front of the bumper. Measured: `[headlampdbg] light 51.67 96.89 -> 51.67 97.09 (lamp 51.50
96.96, nose 0.03 ahead, pushed 0.194, z 2.145)`; the lamp z's are 2.118–2.181 (turn 864's band fix brought them
there, this turn keeps them while moving the source 0.19–0.20 cells forward).

**Camera** (`frame3d.cpp`). `kCameraDistance` 0.78 → **0.74** (the headlamp/ped framing tightens by ~5 %) and a new
`kFootPitchRaise = 0.04f` added to the view pitch when the view is on foot (`footView`: TPP, not in a vehicle or a
tank, not the top-down views, not the API's own camera — so `gameapi.py yaw/pitch/dist` still sets an exact
camera). Measured on foot at (50,95): `[camdbg] pitch -0.0200 view -0.0600 distance 0.740 eye 50.000 94.260 2.475
focus 50.000 95.000 2.460` (eye was 0.507 above the focus, now 0.475; the character is bigger and its feet sit at
the bottom edge instead of the middle of the lower half). In a car (`sInVehicle` from `pPed->get_car()`, set in
`PresentTpp` beside `sDistanceScale`): `[camdbg] distance 1.628 wanted 1.63` (0.74 × 2.2; was 0.78 × 2.2 = 1.716).

**Render: each batch's GL texture resolved once per map change** (`world3d.cpp`). The world draw looked the batch's
albedo up in `sTextures`, its relief in `sBumpTextures` and its specular in `sSpecTextures` with a `std::map`
lookup **per batch per pass** — three tree walks a batch in the colour pass over ~3 700 batches, one in each
shadow pass. New `sBatchGl/sBatchBump/sBatchSpec` arrays, filled by `ResolveBatchTextures()` when `sBatchGlDirty`
is set (by `ShowTile` for animated tiles, the batch build, and `Reset`); the loops read the arrays, the flat
normal/matte maps stay the fallback for a missing map. Measured at the night traffic street (50,95, day_start 22,
vsync off): `[prof]` world pass **0.36–0.43 → 0.26–0.29 ms**, near shadow 1.19–1.36 → 1.15–1.20, lamp shadows
0.72–0.99 → 0.68–0.78, models 1.12–1.47 → 1.10–1.32 ms; `[render3d] stats: world draw 0.19 ms/frame, 3690
batches/frame` (≈ 51 ns a batch — the `glDrawArrays` itself). Night fps median 140 → 218, though the baseline was
taken while other sessions loaded the same GPU, so the per-pass numbers are the isolated effect. Day and night
screenshots at (50,95) check out: tiles, relief and specular as before.

**Not a regression, left alone**: at (90,96) and (90.06,94.06) the player's own ped model is not in the 3D instance
list at all (no ped instance within 3 cells of the eye, even with the API boom at 3.0) — the game's own sprite
culling decides that, and the same build draws the ped at 88,96, 89.25, 98.08, 90,100, 95,96 and 50,95.

## Turn 870 — the bonnet wings' paint follows the sprite: fender tops in the flank lacquer, valley wall with the bonnet

**What was wrong.** The Medicar's bonnet read all cream: the fender tops either side of the bonnet (which the
sprite paints the body's second colour — red on the Medicar, navy on the Cop Car) were the flat roof lacquer, and
the only red on the bonnet was the steep valley wall *beside* the bonnet — the opposite of the art. The user:
"te boki błotnika od góry powinny być lakierowane na czerwono, a boki po bokach głównej maski już na kremowo, nie
wiem czy to kwestia modelu czy naszej biblioteki" — the sprite was right, the model's uv roles were the problem.

Where the split comes from (checked against the sprite, not guessed): the Medicar's art (64 x 190, sprite 29) paints
the bonnet rows as a cream strip down the middle — columns 10..53, 0.62–0.69 of the half width — with a red band
outside it on both sides (columns 0..9 and 54..63, solid 'R' in every bonnet row 134..186); the Cop Car's sprite
(64 x 126, sprite 11) draws the same layout in navy outside and pale blue inside. The valley of the 3D wing
(`x_edge`, the lid edge) sits on that boundary: 0.58 of the half width at the cowl, 0.42 at the nose.

**The change** (`tools/models/blender/build_car.py`):

* `wing_edges(half, x_edge_frac)` (new, beside `wing_top_section`): the wing's two x landmarks of one ring — the
  catwalk valley `x_edge` and the fender crest `x_crest` — read by both the geometry and the paint.
* `BodyState.wing_zone` (reset with the rest of the build state): `(wing_z0, wing_z1, wing_x_at)` recorded by the
  Medicar's `build_onebox` and the 1950s Cop Car's `build_threebox` where they build their wing rings.
* `bake_plan_uv()`: inside that zone a top face (ny > 0.7) outboard of the valley takes role **flank** (the sheet's
  side-segment lacquer — the sprite's red / navy band) instead of **roof** (the flat top colour); inboard stays
  roof. A sideways face (|nx| ≥ |nz|) in the zone inboard of the crest is the **valley wall** — the bonnet's own
  paint, not the flank — and takes roof: it was the red strip beside the bonnet that should have been cream.

**Measured.** Geometry untouched: the triangle soup of car_034 (7 749 triangles) and car_012 (7 856) is identical
to the committed models — only the uv of the paint faces changed (Medicar 34: the shelf faces from |x| 0.55–0.60 of
the half width out to the crest now read the flank panel, the valley wall face at 0.51–0.55 the roof panel; Cop Car
12 likewise). Fleet rebuild 83/83, only 34 and 12 differ from HEAD. `carcheck --all` **83 / 0**, plan 34 0.9236,
12 0.9609 (unchanged); `audit --intersect` 30, `--overlaps` 373, `--doubles` 0 (unchanged); slivers 34 174 / 12 353
(unchanged — the mesh is the same). Hidden run: `[models3d] 139 models, 748 581 triangles, 0 failed`; in-game test
stand (`REG2_3D_TESTCAR=34 REG2_3D_TESTSKIN=29`, and 12 with skin 11) from a three-quarter view and the audit
`topdown` camera: cream bonnet with red wings either side, valley wall cream, the Cop Car's bonnet pale with navy
wings — the sprite's own bonnet layout.

## Turn 871 — P2: rounded mirror heads on the vans, trucks, tractors and bugs (27 cars); R7 measured (no catwalk on the 12 pontoon bonnets)

Full entry in [CARS-PLAN.md](CARS-PLAN.md). `add_mirrors` built a `box()` 8 x 10 x 20 mm whose inner face floated
1.5 mm off the flank (a gap in a three-quarter view). New `add_mirror_head`: four rounded-rectangle rings in the
(z, y) plane (8-point outline, `cut = 0.55 min(hw, hh)`), base plane `max(flank)` over the head's own footprint +
0.6 mm, outer ring pulled in to a flat cap. First version read the flank point by point and **cut the paint**
(8/21/38/41/58/63: `car_paint/car_trim` 8/121/36/32/16/8 — the twisted loft quad's diagonal runs outside `flank()`
there, the same effect as `arch_lip_width` in turn 640); the conservative base plane brought it back to 0 pairs.
27 models (onebox, cabbox, tractor 63/64, beetle 8/38); the three-box mirror is its own flank plaque, untouched.
R7: the 12 pontoon/finned cars without `hood_shape` show no catwalk — binned luminance dip depth 0.10–0.49 at
u 0.19–0.77 (cars with a measured catwalk: 0.26–0.56), colour edge strength 0.01–0.34 and front/cowl inconsistent
(14: 0.667/0.833, 28: 0.500/0.667); the same detector on 9 cars with a measured catwalk lands 0.21–0.71 against
their 0.36–0.51 → the fallback taper stays. Gate: carcheck **83 / 0**, plan 0.9574, `--intersect` **30**,
`--overlaps` **373**, `--slivers` **20 514**, `--doubles` 0; fleet 546 356 → **548 624 tri** (+2 268), 450 434 →
**452 785 vert**.

## Turn 872 — P2: number plates with rounded corners instead of a box (72 cars)

Full entry in [CARS-PLAN.md](CARS-PLAN.md). `add_plate` built a `box()` up to 11 x 3 cm with four square corners.
Now an 8-point rounded rectangle (corner cut 0.5 of the short side) with the cap built by hand (inner rectangle +
4 corner triangles + 4 edge strips), so the exporter no longer fans an 8-gon: that fan put **2 slivers a plate**
(`car_lamp` 2-4 a car, a 97 x 5 mm needle, area/longest² 0.018) and pushed `--slivers` 20 514 -> 20 590; with the
explicit cap it comes to **20 502** (-12). Gate: carcheck **83 / 0**, plan 0.9574, `--intersect` **30**,
`--overlaps` **373**, `--doubles` 0; 72 models changed, fleet 548 624 -> **550 172 tri** (+1 548), 452 785 ->
**454 505 vert**. Deferred (measured): rounding the bumper bars' ends (`curved_bumper`) costs ~+48 tris a bar
(~+4 000 over the fleet) for a close-up-only gain.

## Turn 873 — P2: the generic three-box nose grille is a chrome frame with upright slats (19 cars)

Full entry in [CARS-PLAN.md](CARS-PLAN.md). The 19 three-box cars without a measured grille carried a plain dark
`box()` (slab_half·2 x (belt-base)·0.16 x 12 mm). Now the van-nose recipe (`add_van_nose`): `add_front_ring` chrome
surround (`steps=1`), `rrect_face_fan` dark backing 3.5 mm behind it and 3-5 upright CHROME slats clipped to the
opening's rounded corners. Three measured fixes on the way: horizontal slats become 60 x 2.2 mm needles after the
fit compresses the nose (ratio 0.016, 8 slivers on 045) → upright slats (16 mm tall); the rim must be >= 8.5 % of
the grille's half width (a 5 mm rim on a 131 mm grille measured 0.0197 → 8 slivers on 083) and the corner radius
>= rim + 4 mm (the backing fan's chamfer was 2.1 mm → 4 slivers). Gate: carcheck **83 / 0**, plan 0.9574,
`--intersect` **30**, `--overlaps` **373**, `--slivers` **20 502** (same as t872; 21 086 without the three fixes),
`--doubles` 0; fleet 550 172 -> **552 440 tri** (+2 268), 454 505 -> **458 300 vert**.

## Turn 874 — P2: the bumper bars' ends are rounded (75 cars)

Full entry in [CARS-PLAN.md](CARS-PLAN.md). `curved_bumper` ended the bar on a flat vertical cut (7 stations + a
cap fan). Now three extra rings a side (|s| = 0.934, 0.97, 1.0) and the bar's **height** section shrinks over the
last 12 % (`BUMPER_END_SHARE = 0.12`, `end_scale = 1 - 0.48 t²`). First version shrank the whole section (y and
z): plan 0.9574 → 0.9570 (14 Eddy 0.9887 → 0.9862, 19 cars — the widest points at the end stations vanish when
the bar's depth shrinks); shrinking only y (depth kept) holds the plan to 1e-6 on all 83 and gives the same zoom
picture. Bar details (rubber strip to 0.81, guards 0.46, indicators 0.80) all stand inside the rounded 0.88..1.0
stretch. Gate: carcheck **83 / 0**, plan 0.9574, `--intersect` **30**, `--overlaps` **373**, `--slivers` **20 502**,
`--doubles` 0, `test_build_car` 39 ok; 75 models, fleet 552 440 -> **559 496 tri** (+7 056), 458 300 ->
**464 128 vert**.

## Turn 875 — frustum + occlusion culling in one place (PortCull3D), cluster gate, screen-space occlusion grid

What was wrong: the frustum test lived inline in the world draw (8 corners, ~5 800 batches a frame at a wide view)
and the models pass had its own copy; the sprite cards of the 3D view had **no** frustum test at all; and nothing
tested occlusion — everything in the view was drawn, including the streets and buildings behind a block.

New `port/3D/cull3d.hpp/.cpp` (`PortCull3D`, added to `port/cmake3d.cmake`): the view (eye + basis + tanX/tanY,
stored by `PortPass3D::SetCamera`), `SphereInView` (3 dot products, rejects only what the box test rejects) and
`BoxInView` (sphere pre-test + the exact 8-corner test, the same margin 0.05 as before), and the occlusion grid:
96 x 54 screen tiles; an occluder box marks only the tiles its projected **convex hull** covers *entirely*, with the
depth of its farthest corner; an occludee box is dropped only when **every** tile of its projected rect holds an
occluder whose far corner is nearer than the box's nearest corner (margin 0.05). Occluder boxes are shrunk by
0.03 cells (the bake lifts an edited face by 0.02) — the hull can then only be smaller than the solid body.

`port/3D/world3d.cpp`: the batches are grouped by the bake's own 32-cell cluster (`BuildClusters`: 9 866 batches in
64 clusters, cluster box = union of its batches' boxes); `EnsureViewCull()` builds once per view the cluster
visibility (`BoxInView` per cluster: 44 of 64 in view at a wide street view) and the occlusion grid.
`BuildOccluders()` greedy-meshes the mass cells (max 8 cells a side) once per bake: measured 6 203 cells of the
72 743 solid ones → **1 086 boxes**. `world3d_bake.cpp` computes the mass cells as a closure over the block grid
(flat block, captured geometry, level >= 2; **up** = lid drawn or the cell above is up; **down** = up and the cell
below is down, the ground storey excepted; **closed** = every side whose neighbour is not mass carries a wall face
tile in the block itself). Two measured corrections on the way: the mass must start at level 2 (level 1 is the
street plane, one open sheet that the side rule strips to nothing, and the map leaves the block under a building
empty), and the side rule is **one pass against a snapshot** — iterating to a fixed point strips a whole building
behind one missing wall face and culled a visible batch at the far view (A/B: 10 505 px > 64 before, 0 px after).

Where the tests now run: the world's view pass (cluster gate, `BoxInView`, `BoxOccluded`), the GL and Vulkan
shadow/lamp passes (cluster gates: nearest point of the cluster box within the reach for GL's nearest-point rule,
centre within reach + 2 x the cluster's diagonal for the centre + radius rule of the depth path and the Vulkan
pass — the wrong one of the two dropped shadow casters at yaw 90/180: a global ~940 000 px, <= 32 diff; 0 px with
the right rule), the Vulkan colour pass (cluster gate + `BoxOccluded`, not in the reflection shot), the models
(instances: `SphereOccluded` after the frustum test) and the sprite cards (a new `SphereInView` + `SphereOccluded`
in the colour pass). The occlusion grid is **off in the top-down frame** (`TopDownFrame()`): that picture is the
game's own isometric projection, so a perspective screen depth does not exist there (it changed 48 % of the 2D
picture before the switch was added; the cards also keep no frustum test there, 0 px after). `REG2_3D_OCCLUSION=0`
turns the grid off, `REG2_3D_NOCLUSTER=1` the cluster gates (both read at runtime / at start for A/B).

Measured (hidden run, 2560 x 1440, tp 44.5 102, hour 12, wide view pitch -0.45 dist 9, 5 787 batches drawn):

| | batches/frame | world draw | cull (grid build) | CPU ms/frame |
|---|---|---|---|---|
| `REG2_3D_NOCLUSTER=1`, occlusion off | 5 787 | 0.44-0.48 ms | 0.001 ms | 14.1 / 14.8 / 17.3 |
| cluster gate, occlusion off | 5 787 | 0.44-0.45 ms | 0.002 ms | 14.5 / 15.5 / 17.5 |
| cluster gate + occlusion | 5 703 (84 dropped) | 0.40-0.46 ms | 0.045-0.059 ms (598 occluder boxes) | 13.1 / 14.5 / 17.4 |

Vulkan (`[vk3d] world:`): occlusion off 1 917 draws (5 787 batches in view of 9 866); on **5 703 batches (84
occluded) -> 1 945 draws** — the drops break the contiguous-tile merges, so the draw count goes up a little; CPU
6.56 / 6.56 / 7.58 vs 6.40 / 6.98 / 7.67 ms/frame (noise). The occlusion grid therefore comes out **cost neutral**
at this batch granularity (a batch is a whole tile's faces over a 32-cell cluster, so its box rarely fits inside a
hidden region): 84 of 5 787 = 1.5 % of the draws, against 0.045 ms of grid rebuild a frame while the camera moves.
It is left on (correct and neutral); the win would need a finer batch granularity, which is a bake change.

Correctness A/B with `REG2_3D_OCCLUSION` toggled in one process at one game time (`glworld` / `vkworld` pictures,
16 views: 4 yaws, looking down/up, far, a second location, night, top-down): on/off difference equals the off/off
frame-to-frame noise on every view (e.g. yaw 0: 0 px; far: 0 px; down: 0 px; Vulkan yaw 0: 46 550 vs 47 285 px
noise). Top-down 2D: 0 px. No crash in GL or Vulkan through tpp -> 2d -> tpp and a teleport.

## Turn 876 — P2: the three-box cars get a rounded mirror head instead of the 8 x 7 mm flank tile (48 models)

Full entry in [CARS-PLAN.md](CARS-PLAN.md). `build_threebox` hung an `add_flank_plate` tile 8 x 7 mm on the cabin
wall — invisible in a three-quarter view (zoom 012: a 9 x 7 mm square). Now the t871 `add_mirror_head`: 8-point
rounded rectangle, 4 rings, cap 0.60, head_w = clamp(L·0.020, 0.013, 0.022), head_h = max(0.010, W·0.018),
depth = max(0.007, min(0.011, mirror_proud + 0.002)), ground = mirror_ground (0.2 mm on paint, 3.6 over the door
glass, 4.4 on the canopy, 2.8 on the pontoon shoulder). Three gate-driven fixes: the skirt (foot to the wall) only
where it stands on paint (`mirror_ground < 0.0015` — over the door glass it cut the pane: 005/013/035/036/037
`car_glass_door/car_trim` 3-6 pairs; on the pontoon shoulder too), the base read on a 7 x 5 grid instead of 3 x 3
(081 Wreck 9 wall bend between samples: 8 `car_paint/car_trim` pairs). Gate: carcheck **83 / 0**, plan 0.9574,
`--intersect` **30**, `--overlaps` **373**, `--slivers` **20 502**, `--doubles` 0, `test_build_car` 39 ok;
48 models, fleet 559 496 -> **563 092 tri** (+3 596), 464 128 -> **467 896 vert**.

## Turn 877 — the lights get the same cull: frustum and occlusion test on the dynamic light list

The geometry got frustum + occlusion culling in turn 875; the frame's lights did not: `GatherFrameLights`
(frame3d.cpp) scored every light the map grid, the renderer's submitted lamps and the neon signs handed it inside a
160-cell square around the character by reach x brightness / distance — never by the view — and the 256 best went to
the shaders and to the lamp shadow slot picker. Lights behind the camera and lights behind a wall took slots of the
256 the shader loops over and of the 16 lamp shadow slots.

The fix (`GatherFrameLights`, after the lights are collected, before the ranking):
- `PortWorld3D::EnsureViewCull()` for this frame's view (cheap when the world draw has already built it; the camera
  set in `PresentTpp` is the one tested), then **every point light** is tested with `PortCull3D::SphereInView(view,
  pos, reach)` — reach `mRadius * 1.1 + 1.5` (the pool plus a margin for the halo a lamp throws past it): a light
  whose sphere does not touch the view lights no pixel on screen — and with `PortCull3D::SphereOccluded(pos,
  mRadius + 0.25)`: a light whose sphere lies wholly behind the solid mass of the occlusion grid lights nothing
  the eye can see. Dropped lights lose their colour and fall out of the ranking, so the shader list and the lamp
  slot candidates hold visible lights only.
- Beams (a car headlight, `mBeam > 0.5`) pass **unculled**: a beam's lit cone runs far past its own 1.2-cell range,
  and there are only a few of them. The top-down frame is the game's own isometric picture with no perspective
  view to test against, so nothing is culled there (`!TopDownFrame()`).
- `REG2_3D_LIGHTCULL=0` turns it off (read every frame, so the API `env` command A/Bs it in one process);
  `REG2_3D_LIGHTCULLDBG=1` prints once a second `[lightcull] gathered N: K out of view, J behind mass, B beams, M
  kept`. `PortPass3D::ActiveDynLightCount()` (pass3d.cpp) is the count the frame actually sent; the `[lampdbg]` line
  now prints it.

Measured (hidden run, night hour 23, tp 44.5 102, 2560 x 1440, GL):
- gathered **1 753** lights -> **1 092** out of view, **0** behind mass, 0 beams, **661** kept; the shader list is
  still 256 (256 frame lights, 256 in the shader) — there are more than 256 visible lamps in reach, so the count
  does not drop, only the set changes (all of it now visible).
- lamp shadow slots: 4 drawn, 12 skipped both ways (the walk's own view test already skipped lamps behind the
  camera; the slot picker now hands them to visible lamps).
- CPU ms/frame with the camera spinning (yaw +0.15 every 0.1 s, night): **16.08 -> 15.42** (-4 %); the profiler's
  lamp shadows 0.79-0.82 -> 0.72-0.78 ms, world 0.19, models 0.56.
- Vulkan night: `[vk3d] world: 1198 draws (3278 batches in view, 45 occluded by mass)` both ways, CPU 8.36 -> 8.31
  ms/frame; `[vk3d] shadow passes drew 1713 world batches in 18 slices (far 0, near 1, lamp passes 4)` — the lamp
  passes follow the GL walk's capture mask.
- Night A/B of the light cull (`glworld`, 6 frames averaged a side, yaw 0 and yaw 180): mean difference 1.2 and 0.8
  of 255, **no pixel above 64** — the night world pass changes slightly every frame on its own (the lamps' flicker
  and the light smoothing: consecutive identical frames differ by a mean of 7), and the cull is inside that noise.
- `REG2_3D_DYNLIGHTS` 256 / 128 / 64 / 16 at night: frame period 6.88-6.95 ms and CPU 17.3-17.7 ms on all of them —
  the night frame is vsync-capped at 144 fps, so the light count is not what the frame waits for.

Honest note: the frustum cull removes 62 % of the gathered lights from the shader's set and the lamp slot picker,
which is a real relevance win (and 4 % of process CPU with the camera spinning), but the shader list stays full
(256) and the occlusion test finds nothing to drop at this camera (a street lamp's 5-8 cell pool almost never has
its whole sphere covered by the level's 1-2 cell walls). A lamp hidden inside a closed courtyard would be dropped;
this street has none.

## Turn 878 — the six glass-canopy cars: the canopy is the roof, never the lacquer

**The user's direction.** "Arachnid, Beamer, Maurice, Minx, Morton i T-rex mają własną odzielną teksturę dachu
i nie powinny te kolory być mieszane. dopracuj alkofrytm, sprawdz te modele i ustaw dla nich stałą teksturę
dachu."

**What was wrong.** Turn 864's "window is not a decoration" pass took *any* glass-class component ≥ 40 px with a
row ≥ 35 % of the body width and turned it into lacquer. For the six cars whose sprite paints the whole cabin as
one glass canopy (spec `glass.canopy: true`: Beamer 5, Minx 13, Morton 39, Maurice 40, Arachnid 44, T-Rex 57 —
their sprites are 12, 34, 35, 38, 51, 5) that component **is the roof**: the pass lacquered 203–386 px of canopy
per car into body brown, so the plan tile and the dome (the model's paint faces read the plan; the canopy band is
their roof) came out brown lacquer with two glass panes, i.e. body colour mixed with glass. Separately, the dome's
flat top (the builder's roof plate, `bake_plan_uv` role "roof") wears the sheet's roof tile, which took the
livery's `mTop` = the dominant body segment — the same brown. The models checked (`car_005.glb` etc.): their
`car_glass` is a dome of 2 278–2 412 triangles over the rear half with uv (−1, 2) (no plan art: the glass slot
tint), the painted dome underneath reads the plan, its flat top reads the roof tile — so the roof is glass in the
art and must be glass in the sheet.

**The change** (`car_livery.cpp`, `Analyze`):
- the window pass now recognises a **canopy**: the glass component runs at least a quarter of the body's length in
  rows and is glass-bright (mean luminance ≥ 0.70 × the fill segment's raw luminance). Measured on the class maps:
  the six canopies 0.28–0.44 of the body long and 0.76–0.97 of the paint's luminance; the Pickup's cargo bed —
  the only other glass-class component near that size (0.34 of the body long) — is 0.60 and stays a "window" to
  ignore, and the Tank's 0.21 is far under the quarter. A canopy is left as detail, its colours are never folded
  into lacquer.
- new `Analysis::mRoof` (`car_livery.hpp`): the sheet's roof tile colour. Normally `mTop`; on a canopy sprite the
  canopy band's own mean colour × `mShade` (the same shade the lacquer segments take), so the dome's flat top and
  the glass panes read as one glass roof.
- `models3d_draw.cpp` (`BuildCarSheet`, the roof tile): `liveryToRgb(e.mLivery.mRoof, roofRgb)`.

**Measured** (77 sprites, the t876 build against this one, harness on the sprite sources + class maps): detail
52 372 → **54 384** (+2 012), exactly the six canopies and nothing else: Beamer 5 +386, Maurice 35 +372,
Arachnid 38 +372, Morton 34 +356, T-Rex 51 +323, Minx 12 +203. Roof tile colour per sheet (u 0.95, v 0.85):
Beamer (55,53,61), Minx (52,50,59), Morton (62,60,70), Maurice (63,60,70), Arachnid (57,54,60), T-Rex (61,59,69) —
the canopy band colour, against body brown (92,60,47) before; every other sprite's roof tile is unchanged
(Cop Car 136,148,163, Bug 103,68,53). Game rebuilt, the six sheets redumped, checked in the model viewer:
Beamer and T-Rex show a grey-blue glass dome with dark panes on a brown body, the canopy band's sheen kept as
sharpened detail on the dome shoulders.

## Turn 879 — do the vibrations work on an Xbox / XInput pad? yes — only the trigger effects are DualSense-only

**Question.** "czy wibracje będą też działać z padami xbox/xinput?"

**Answer (code).** No pad-type gate anywhere on the rumble: the event shakes (`port_Rumble`: hit, explosion, crash,
kerb bump) and the continuous surface rumble (`port_SurfaceRumble`, `haptics.cpp`) are mixed in
`compat/src/pad.cpp` (`MixedRumble`/`ApplyRumble`) and sent with `SDL_RumbleGamepad(pPad, low, high, ms)` to the
active pad. In SDL 3.4.22 (the tree's `build/tools/dl/SDL3-3.4.22.tar.gz`) the Windows XInput driver implements that
as `XInputSetState` (`src/joystick/windows/SDL_xinputjoystick.c` `SDL_XINPUT_JoystickRumble`: low →
`wLeftMotorSpeed`, high → `wRightMotorSpeed`); on Linux it is the evdev force-feedback. The DualSense-only parts are
the adaptive trigger effects (`pad.cpp` `port_SetAdaptiveTriggers`, early return unless
`SDL_GetGamepadType(pPad) == SDL_GAMEPAD_TYPE_PS5`) and the gun's trigger break (`GunTriggerDown`: with no DS5
section effect armed it uses the plain `kThreshold / 2`). DUALSENSE does nothing on an Xbox pad; VIBRATION (default
ON in all three MODE presets) gates the rumble. The shake goes to the active pad only (`sActivePad`), and
`port_RumbleAllowed()` keeps it quiet in a pause, a menu, the frontend, with VIBRATION off and during a network
rollback.

**Measured** (hidden run, bil, virtual pad without `GTA2_TEST_PAD` — vendor/product 0, SDL's
`SDL_GAMEPAD_TYPE_STANDARD`, the same non-PS5 path an Xbox pad takes; `REG2_3D_HAPTICSDBG=1`): a fall from
`tp 44.5 102 9` hurt the ped and fired the hit shake — `[haptics] event 0.285 0.228 for 120 ms` and the pad's own
rumble callback logged `GTA2_INPUT: rumble 18431 15359 at 3308` (0.281 low / 0.234 high of 65535 on the two motors),
then `GTA2_INPUT: rumble 0 0 at 3318` (stop). No `triggers …` report was sent to this pad.

## Turn 880 — the six soft-top cars: the band is a folding roof (a livery segment), not glass

**The user's correction.** "To nie jest szklana kopuła, tylko pewnie składany dach, w każdym razie nie traktuj
tego jako szyby." Turn 878 kept the canopy band as sharpened glass art (the sprite's glass blob stayed as detail
on the plan) with the roof tile taking its mean colour — the roof still read as a glass dome and the livery still
classified those pixels as glass (`isClassGlass`).

**The change** (`car_livery.cpp`, `Analyze`, the canopy branch of the window pass): the band on those six sprites
is treated as the roof it is — a **folding roof (soft top)** — so it becomes a livery segment of its own:
- the colour is the average of the band's own pixels (circular mean hue, mean saturation, mean value, weighted
  by `sat² + 0.01`, over the 25..85 luminance percentile window — the sheen trimmed off, the same averaging the
  segments take since turn 868), never mixed with the body colour;
- the band's pixels become that segment's lacquer (`mLabel` = the new segment, `mPaint` = 255, `mDetail` = 0) —
  a flat painted roof instead of glass art; its share is `count / opaque`;
- `mRoof` (the sheet's roof tile) wears the same colour; `HsvToRgb` is reused from turn 868;
- the unused `MedianOf` helper left over from turn 868 is removed (compiled clean with -Wall -Wextra).

**Measured** (77 sprites, the t879 build against this one, harness on the sprite sources + class maps): detail
**54 384 → 52 372** (−2 012), paint 143 184 → 145 196 (+2 012) — exactly the six bands, nothing else:
Beamer 5 −386 / +386, Maurice 35 −372, Arachnid 38 −372, Morton 34 −356, T-Rex 51 −323, Minx 12 −203. Each car
gets a second segment (the roof): Beamer roof 56,55,65 (share 0.19), Minx 51,50,58 (0.13), Morton 62,60,72 (0.21),
Maurice 62,59,70 (0.23), Arachnid 55,52,61 (0.20), T-Rex 59,57,67 (0.16), against the body brown 92,60,47 /
87,57,44 / 96,65,50. Sheets of cars 5, 13, 39, 40, 44, 57 re-dumped: the plan tile shows the roof as one flat
colour (the earlier glass blob and its sheen are gone), the roof tile pixel equals the roof segment colour, and in
the model viewer the Beamer and T-Rex wear a solid dark blue-grey soft top on the brown bodywork (the models' own
windscreen / rear-window panes are the only glass left on them).

## Turn 881 — the frame round the folding roof: no more blobs round the cabin

**The user's complaint.** T-Rex in the model viewer after turn 880: "nie no, to trzeba poprawić, nie może być takich
artefaktów-pixeli przy kabinie jak na tym zdjęciu" — a chain of pale grey-green blobs along the top edge of the
flat roof and dark blobs round its sides and rear.

**What they were.** Turn 880 lacquered the canopy band itself (the `isClassGlass` component), but the sprite draws
the soft top as that glass blob wrapped in a 2-5 px ring that is not glass-class and so stayed detail art: the dark
surround round the glass, the pale sheen along its top edge, the glint line across the rear deck. Sharpened, those
pixels landed on the plan round the flat roof and the top-down mapping put them on the dome shoulders as a chain of
blobs. On the T-Rex the ring is one 200-px detail component (rows 16..41, cols 16..42, mean luminance 0.17); on the
other five it is a strip fused to the body outline component (281 / 321 / 382 / 271 px).

**The fix** (`car_livery.cpp`, `Analyze`, the canopy branch — right after the roof segment is created): walk out
from the band's own pixels through **detail pixels only**, up to `kFrameReach = 6` steps (8-connected), and take
every one of them off the detail map — `mLabel = mFillLabel` (the body segment beneath), `mPaint = 255`,
`mDetail = 0`. Walking only through detail pixels stops the growth at the ring: the body's own art beyond it
(bonnet scoop, deck stripes, the Tanker's hatch ring) is untouched. The ring wears the **body** lacquer rather than
the roof colour on purpose — tried roof-coloured first: the ring's own wiggly outline then gave the roof a ragged
blue-grey fringe spilling over the shoulders, while body lacquer leaves the roof a clean rounded band.

**Measured** (77 sprites, the t880 build against this one, harness on the sprite sources + class maps): detail
**52 372 → 51 129** (−1 243), paint 145 196 → 146 439 (+1 243); exactly the six soft-top sprites, nothing else:
Beamer 5 −100, Minx 12 −228, Morton 34 −224, Maurice 35 −263, Arachnid 38 −217, T-Rex 51 −211. Segment colours and
shares unchanged (T-Rex roof 59,57,67 share 0.16; Beamer 56,55,65 share 0.19). Sheets of cars 5 and 57 re-dumped and
looked at in the model viewer (`tools/models/modelviewer.py --livery`): the roof is one flat dark blue-grey band, the
body lacquer runs right up to it, the pale blobs and dark speckles round the cabin are gone.

## Turn 882 — the last `--intersect` pairs (30 on 3 cars) are gone: the cabin wall stands on the hull's chord, the arch lip on the cab's stations

Full entry in [CARS-PLAN.md](CARS-PLAN.md). The 30 crossing pairs that the gate carried since t860 came from two
causes, both "somebody else's wall stands in mine":

1. **Land Roamers 022/030** (14 + 8 `car_paint/car_paint_door_0/1`, at the door's top edge): the cabin wall's base
   (`cabin_base_half` in `build_threebox`) used `tub_half(z)` — the measured curve — while the hull loft is a
   **chord** between its rings; where the curve bulged outside the chord the cabin wall ran through the tub's door
   quad. New `tub_edge_half(z)` reads the hull's width from `tub_used`'s rings (linear), `cabin_base_half` takes
   `min(tub_half(z), tub_edge_half(z))`. Thresholds measured: 2 mm → 022 back to 6 pairs, 4 mm → 14 (unchanged),
   0.8 mm → 0, so the clamp is unconditional.
2. **Fire Truck 017** (8 `car_paint/car_trim`, at `(±0.307, 0.19, -0.738)`): the arch lip (`add_arch_lips` in
   `build_cabbox`) has 12 even angles while the cab's rings are ~9 mm apart, so the lip's arc stepped over the
   hull's vertices and its inner edge read `flank(pz, py)` (the curve) 5.6 mm inside the wall's chord. `zs` now
   gets the cab/cargo stations **ahead of the axle** (`r[0] < z_front_wheel`): all stations gave `--overlaps` 17
   → 28 on 017 (the plan-clamped flare is a flat `x = const` plane, extra columns overlap), `segments=24` gave 36;
   ahead-of-axle only: 17 pairs and 0 crossings.

**Gate**: `carcheck` **83 / 0** (plan 0.9574, unchanged — min 0.9048 SWAT Van 52, max 0.9887 Eddy 14),
`--intersect` **30 → 0**, `--overlaps` **373**, `--slivers` 20 502 → **20 516** (+14: 013 +35 and 035 +8 glass
needles, 078 +6, 074 +4, 018 +2, 051 +1 against 056 −10, 048 −9, 070 −5, 042 −4, 047 −3), `--doubles` 0,
`--doors` clean, `test_build_car` 39 ok (pre-existing `non-manifold 12` on car_001). **51 models** (48 three-box
+ 017, 007, 021 cabbox), fleet 563 092 → **563 737 tri** (+645), 467 896 → **468 479 vert** (+583).

## Turn 883 — Android: no soft particles, a far mesh LOD, an effect-quad budget, mesh dump switch

Continuing the phone profile: what the phone frame still pays beyond the turn-694/773 profile, measured on this
host with the Android switches set by hand (`REG2_3D_LOW=1 CLUSTER=64 WORLDFAR=120 MODELREACH=100 TREEREACH=90
DYNLIGHTS=16 LAMPSLOTS=2 3DSHADOWS=0 PCF=1 CLOUDSHADOW=0 SKYSTEPS=2 SKYOCT=2 POST=0 WATERREFLECT=0 RENDERSCALE=0.4
SHADOWSIZE=1024 NEARSHADOWSIZE=512 LAMPSHADOWSIZE=256 SHADOWSNAP=16`, 2560 x 1440, tp 44.5 102 yaw 0 dist 4 day):
world draw 0.10-0.17 ms (1 434 batches), **models 0.8-1.1 ms (1 100-1 900 draw calls)**, present 1.0-1.3 ms,
process CPU 6.2-8.9 ms/frame (the frame is vsync-capped at 6.95 ms).

- **Soft particles off on Android** (`port/3D/pass3d.cpp` `SoftFxDistance`): the fade is a depth-buffer copy of the
  whole 3D target every frame (`CaptureSoftFxDepth` -> `glBlitFramebuffer`), a depth sample and two view-depth
  linearisations for every effect fragment. On Android the distance is **0** (desktop 0.35); `REG2_3D_SOFTFX=0.35`
  brings the fade back. Measured (Android profile): the models pass 1.04-1.08 -> **0.76-0.95 ms** with the blit gone.
- **Far mesh LOD on Android** (`port/3D/models3d_draw.cpp`, `GpuModel::mMaxIndexCount`, `REG2_3D_MESHLOD=<cells>`,
  Android **20**, desktop 0 = off): a car or a body is a handful of material meshes and every mesh is a draw call
  with its own colour/door uniforms. Past the reach only the meshes holding at least 1/8 of the model's largest mesh
  are drawn in the colour pass (the depth passes keep their own culling). Measured at the test street (747
  instances, 1 710 draws): 25 cells skips 20 meshes (nothing), **20 cells skips 290 (17 % fewer draws, 1 435)**,
  15 cells 1 704 (half). The `shot` A/B at 20 cells (one process, `env REG2_3D_MESHLOD`, 4 views) is within the
  frame-to-frame noise on 3 of 4 views (yaw 0: 60 337 px > 16 against a 60 779 px noise baseline; yaw 1: 60 647 vs
  60 621; far: 8 464 vs 8 230; yaw 2: 96 353 vs 87 093, mean 3.76 vs 3.61) — 25 cells was cleanly inside the noise.
- **Effect-quad budget on Android** (`DrawEffects`, `REG2_3D_FXREACH=<cells>` Android **60** / desktop 0,
  `REG2_3D_FXCOUNT=<n>` Android **900** / desktop 4 096 = the buffer's own cap): every effect quad is a draw call
  with five uniforms and a blended, over-drawn fragment; a fire or an explosion is hundreds. Quads beyond the reach
  from the eye are skipped and at most the first N a frame are drawn. Measured at the test spot the ordinary
  frame holds 0-39 quads, so the cap is a guard for the bursts (not exercised by a script — no spawn command).
- **`REG2_3D_MESHDBG=1`** (`BuildModel`): one `[meshes] model <i> kind <k> (N meshes, max T tri): <tris>:<material>
  ...` line per model, which is how the LOD thresholds were chosen (e.g. model 84: 144 460 416 48 196 12 with the
  largest at 1 380 -> the 144-tri mesh is dropped past the reach).

## Turn 884 — coplanar `--overlaps` 373 → 131: the van tail (190 pairs) and the ice-cream roof (52 pairs)

Full entry in [CARS-PLAN.md](CARS-PLAN.md). `audit_car_models.py --overlaps` reported 373 coplanar overlapping
triangle pairs on 24 cars. Grouping the pairs by position showed two big families, both "two details on one plane":

1. **Van tail** (12 cars, 190 pairs: 004 023 024 025 026 027 034 052 067 068 080 085; 15–16 each): in
   `build_onebox`'s rear-door block the door seam, the two handles and the belt strip are `box()`es 10–12 mm thick
   whose backs all stood on `z_r + 0.0005` — the planes coincided and the pieces cross each other (the seam runs
   through the belt strip, the handles stand on it). Now each piece takes its own step: seam `+0.0005`, belt strip
   `+0.0015`, handles `+0.0025` (faces 0.0005/0.0105, 0.0015/0.0115, 0.0025/0.0145; after `fit_sprite_bounds`
   in the end band ×~0.7 still above the audit's 0.3 mm). Step ≤ 2 mm is invisible (zoom 068 tail: identical).
2. **Ice-Cream Van 027 roof** (52 pairs): `add_roof_extras` (style `icecream`) — the cone and the three scoops are
   `loft_dome` pieces with flat undersides all at `roof_top + 0.0004` (y = 0.7 m) while their outlines cross
   (21 + 16 + 4 + 4 + 4 + 3). The scoops get `lift` 0.0010 / 0.0016 / 0.0022 m (cone stays at 0.0004): 0 pairs,
   roof unchanged (zoom 027, 45°/-25°).

**Gate**: `carcheck` **83 / 0** (plan 0.9574, unchanged — min 0.9048 SWAT 52, max 0.9887 Eddy 14),
`--intersect` **0**, `--overlaps` **373 → 131** (−242), `--slivers` **20 516** (unchanged), `--doubles` 0,
`test_build_car` 39 ok (pre-existing `non-manifold 12` on car_001). **12 models** rebuilt, fleet 563 737 tri /
468 479 vert (unchanged — planes moved, no new geometry). Remaining 131 pairs: 017 17, 066 36, 054 28, 047 13,
059 8, 067/068 7 (floor pan under the front arch), 052/041/069 3, 040 2, 072/073/074 1–2.

## Turn 885 — the hair pass: a crown hole on the long cut closed, the receded corner rounded, the mop's fringe off the brows, the ponytail's tail tightened

The hair was the one part of the ped the earlier geometry turns had not touched. Rendered from above and close up, all
ten cuts × three views, four things stood out.

- **The long cut (hair 1) let the skull show through the crown.** A ray cast straight down over the head (a 1 mm grid,
  `ped_skin`'s top field against `ped_hair_1`'s) found 21 cells where the skin stood above the hair — worst
  **+0.79 mm** at angle 117..180°, 28.4 mm above the head joint, the patch the top view showed as a bald spot. Cause:
  the cranium's last sections shrink fast (0.433·s at 0.0302 → 0.14·s at 0.0337) and `hair_cap()` spaced its seven
  rows evenly in height, so one quad spanned that whole dome and its **chord** cut up to 1 mm inside it at the back
  (where the hairline sits low, the step is 11.5 mm). Fix: the row heights take an ease, `ty = 1 − (1 − t)^1.25`
  (rows denser towards the crown), `kk` keeps its own `t^1.4`; measured: hair 1 **+0.79 → −0.40 mm, 21 → 0 cells**,
  and every other cap clears too (hair 8 −0.46, hair 9 +0.05, hair 5 −0.26, hair 3 +0.05, hair 2 −0.43, hair 7 +0.05,
  hair 4 −4.57). (hair 0 still shows +2.25 mm on 2 cells at the sideburn's hairline, under the `rip` notch — not a
  hole in the render.)
- **The hero's cut (hair 9) had a scissor-cut corner** at the temple: the four-point `hairline()` climbed 13 → 20.8 mm
  and back to 2 mm in two smoothsteps (16.6 mm at 60°, 8.8 at 68°, 1.6 at 75°), a straight diagonal in the front and
  profile views. New helper **`hairline_curve(points)`** (monotone cubic Hermite, Fritsch-Carlson, zero slope at
  each station, no overshoot): the receded line now runs through eleven stations — 13.0 flat to 24°, 17.4 at 40°,
  peak **19.6 at 56°**, 14.0 at 70°, 3.0 at 82°, −1.0 at 93°, −4.8 at 112°, −17.0 at the nape. The corner is
  rounded, the peak is the same height, the line leaves the brow's tail 7° later, and the sideburn reaches the ear
  top instead of cutting across mid-ear in a vertical line.
- **The mop (hair 8) wore its fringe over the eyes.** The centre lock hung to 7.6 mm above the head joint — the brow
  arch is at 9.0 mm and the eye's top at 5.8 — and the outer locks (|a| 1.02) hung to the outer corner of the eye
  (their hairline is the temple's). The hairline is raised (0.0138 → 0.0156 at the front, 0.0042 → 0.0086 at the
  temple, −0.0080 → −0.0040 beside the ear, −0.0275 → −0.0250 at the nape), the lock drop cut from 0.0062 to
  0.0042 with a bigger taper to the sides (0.0020 → 0.0024) and the temple lock from 12.0 to 7.0 mm: the fringe now
  ends **1.3 mm above the brow** at the centre and the outer locks stop at the hairline; the eyebrows are visible
  again and the profile no longer has a strand across the eye.
- **The ponytail (hair 5) splayed into three prongs.** The two side locks started ±8 mm off the tail's axis and ended
  at ±16.5 mm, with the main lock 7.2 mm thick: from behind it read as a claw. The side locks now hug the main one
  (x 0.0056 / 0.0100 / 0.0114 / 0.0092, radii 0.0026 / 0.0036 / 0.0028 / 0.0009) and the main lock is slimmer
  (0.0072 / 0.0066 / 0.0050 → 0.0066 / 0.0062 / 0.0048): the tail reads as one clump with two thin strands.

**Measured.** Triangles unchanged (50 129: none of this adds or removes a face), vertices 31 236 → 31 259 on build 1;
0 degenerate, 0 duplicate triangles, 0 non-manifold; index-space boundary edges 9 327 → 9 375 (hair 8 +50 from the
shortened fringe's normals, hair 9 −2); coplanar-overlap sweep on five looks (hero h9, cop h0, mop h8, tail h5,
long h1): 0 pairs. Three builds rebuilt (27 228 faces, no `!!`); all ten cuts rendered at three views and all ten
from above after the change; hidden run `[models3d] 139 models, 765 962 triangles, 0 failed`, TPP shot of the hero's
back clean.

## Turn 884 — stutters, and the level load's streaming work (shader binary cache, prewarm, relief/spec off on the low profile, sheet budget)

**Audit.** `REG2_3D_FRAMELOG` (one line a frame: period, present, every pass, instances, uploads) over a 5 506-frame
hidden tour (TPP at 44.5,102 — a yaw spin, a 20-cell walk, a teleport to 84.5,243.4, a night walk, tpp -> 2d -> tpp):
median **6.94 ms** (144 fps), p99 12.5, 46 frames over 2x median. Of those: the cold first frame (the far shadow
pass 32.7 ms), a visit to the car-sheet path when a new car class appeared (models 40-127 ms on frames 1739-1758:
`BuildCarSheet` + upload + mipmaps of a 2x-8x sheet), and ~30 frames of 15-20 ms whose *passes* are under 2 ms —
those are vsync misses (the next frame is 1.4 ms), not a stall inside the 3D frame. `[gameprof]` (Game.cpp) shows the
whole game draw at 0.9 ms.
The one real, deterministic stall the 3D view has is the **level load**: `[stream] level:` on this host, 2560x1440:
**bake 185-198 ms** (the capture walk through the game's MapRenderer), **world build 425-440 ms**, **minimap
146-152 ms** — 770-780 ms in one frame. `PortWorld3D::Build`'s own phases (`[render3d] build ...`): tile scan 2.5,
shaders 0.0-2.4, tile load 8.3, **relief 300-334**, batches 88-95, GPU upload 6-20, clusters 0.2.

**What changed.**
- **Shader binary cache** (`port/3D/shader_common.cpp`, `gl_funcs.hpp/.cpp`): every launch compiled the 3D programs
  from source. `BuildWithAttributes` now hashes the version header (REG2_LOW, REG2_GL_VKLOOK), both shader bodies,
  the attribute bindings and the driver's `GL_VERSION`/`GL_VENDOR`/`GL_RENDERER` strings, and stores the compiled
  program with `glGetProgramBinary` under `SDL_GetPrefPath("reG2-3D","shadercache")`; the next launch loads it with
  `glProgramBinary` (a stale or foreign binary fails `GL_LINK_STATUS`, is deleted and compiled from source). The
  entry points are **optional** in `GLFuncs` (core in GLES 3.0 / desktop GL 4.1, an extension on a 3.3 context):
  `Load()` looks them up apart from the mandatory list, and the cache is off when `GL_NUM_PROGRAM_BINARY_FORMATS`
  is 0. Switches: `REG2_3D_SHADERCACHE=0`, `REG2_3D_SHADERCACHE_DIR=<dir>`, `REG2_3D_SHADERDBG=1` (a `[shader]`
  line per program: compiled or cache hit, with the ms).
  Measured with Mesa's own shader cache **disabled** (the phone's situation — a GLES driver keeps no disk cache):
  7 programs compile in **213 ms** (world 73.0, sprites 64.7, models 45.7, sky 18.4, post 9.1, depth 1.2, present
  1.1) and load from the cache in **5.4 ms**. On this desktop with Mesa's cache the compile is 0.1-3.3 ms and the
  load 0.1-1.9 ms — the win is on drivers without their own cache.
- **Prewarm** (`port/3D/stream3d.cpp/hpp`, called from `GLRenderer::BeginScene`, `PortWorld3D::PrewarmPrograms`): all
  3D programs (world, depth, models, sprites; present, post, sky and the 3D target via `PortPass3D::Ensure`) are
  built once on the game's **first frame** instead of inside the frame that first enters the 3D view (where the
  level bake already runs). Measured: `[stream] prewarm 6.2 ms` on the desktop (Mesa cache on), 4.3 ms at the
  Android profile, 12.7 ms in Vulkan mode. `REG2_3D_PREWARM=0` turns it off.
- **Android low profile: no tile relief and no specular map** (`world3d.cpp` `BumpEnabled` follows
  `PortShader::LowProfile()` — the REG2_LOW shader has no relief block; `SpecMapEnabled()` -> `Config::mSpec`,
  `tile_relief.cpp`): the bake was building, uploading and keeping the normal and specular maps of ~600 tiles that
  the low-profile shader never samples (the shader drops every specular term in `Shade`). Measured at the Android
  profile (REG2_3D_LOW=1 etc., this host): relief **334.4 -> 25.0 ms** (padded albedo only), level load
  **780.5 -> 445.5 ms (-43 %)**; the world build's rest (batches ~69-77, upload 5) unchanged. Same shader profile:
  A/B shot with `REG2_3D_BUMP=1 REG2_3D_TILESPEC=1` vs the new default, 8 shots each: the only differing region is
  the animated neon sign (it flickers between two frames; the best-matching pair differs by **0 px of 70 400**), the
  street 0.18/255 mean, the upper-left 0.00. `REG2_3D_BUMP=1` / `REG2_3D_TILESPEC=1` restore the old bake.
- **Car-sheet rebuild budget** (`models3d_draw.cpp`, `REG2_3D_SHEETBUDGET=<ms>`, default 3): a sheet rebuild is a
  Lanczos resample + `glTexImage2D` + mipmaps (1-7 ms measured at 2x/4x); rebuilds past the frame's budget wait for
  the next frame (the sheet keeps its old texture for a frame; the first sheet of a sprite is always built). The
  model stats line now carries `N car sheets rebuilt (X ms)`. In the audit tour the sheets rebuilt 0.05 a frame.
- **Level-load timing** (`frame3d.cpp` BakeWorld `[stream] level: ...`, `world3d.cpp` Build `[render3d] build ...`):
  the phase line the numbers above come from.

## Turn 886 — the models knowledge base: one folder for how models are made, measured, built and checked

**What was asked.** One place, based on the scripts, the session history and the ten external review PDFs
(`/mnt/Storage/Downloads/model-docs/1..10.pdf`), to come back to when working on models (all families: cars, peds,
weapons, pickups, props, vegetation, textures/livery, workflow). English, like the rest of `docs-3d/`; no links added
to `README-3D.md` / `PLAN-3D.md` (the user's choice).

**What was done.** `docs-3d/models-kb/` — 13 files, 2 444 lines:

- `README.md` — index ("I want to…" → file), the six ground rules, the inventory of `assets/models/` counted from the
  GLB index buffers (**139 models, 760 854 triangles**: 83 cars 563 737, 3 peds 150 387, 11 weapons 14 920, 37 objects
  27 312, 5 vegetation 4 498), the conventions (cell = 64 px, axes, art rows, material names as the API);
- `01-pipeline-overview.md` — the five pipelines, the folder map, the data contracts the renderer relies on, how the
  runtime finds models, the whole rebuild and what to edit for what;
- `02-cars-pipeline-and-spec.md` — `spritescan` / `carparts` / `spriteanalysis` / `vehicle_types` / `cars.py`, every
  top-level field of `car_spec_NNN.json`, `door_art`, the anatomy and door documents, how to re-measure;
- `03-car-builder.md` — `build_car.py` from the spec load to the export: body kinds, sections/lofts, glass, doors,
  wheels/arches, bumpers/lamps/grilles/plates/mirrors/details, UV bake, fit, weld, normals, switches;
- `04-car-rules-and-pitfalls.md` — the measured rules with their numbers (dense outline, chords vs curves, coplanar
  steps, slivers, bumper ends, glass, doors, wheels, 1940s front, normals, UV) and the audit thresholds table, plus
  the rejected experiments;
- `05-car-state-and-open-items.md` — the gate commands, the baseline (t884: carcheck 83/0, plan 0.9574, `--intersect`
  0, `--overlaps` 131, `--slivers` 20 516, `--doubles` 0, 563 737 tri), the open items (P6, P7, P8, R1–R8) and the
  "do not touch without a new measurement" list;
- `06-peds.md` — the rig (47 bones), the builds, `ground_lift`, the layers/materials, the rules of t717–t885, tools,
  numbers, open points;
- `07-weapons-and-pickups.md` — the rest-pose frame and `SUPPORT`, the budget, `export_pickup()`, `build_pickup.py`,
  runtime support, sheets and lessons;
- `08-props-and-vegetation.md` — the object numbering, orientation contract, the phone booth / traffic light / crane
  mast / crusher / road block / bollard and the five vegetation models with their materials and triangle counts;
- `09-textures-materials-livery.md` — material names, plan UV regions, the runtime car sheet and the livery library,
  the detail textures and the authoring atlas pages;
- `10-running-debugging.md` — every command (builds, measuring, audits, sheets, viewer, `pedpose`, hidden game and
  `gameapi.py`, the model test-stand switches), recipes and troubleshooting;
- `11-external-reviews.md` — the ten PDFs distilled: what each reviewed, its top findings and their status in today's
  code (what landed, what was rejected, what is still open) plus the never-adopted list;
- `12-glossary-and-history.md` — the terms and the turn-by-turn history of the model thread (t43–t885).

**Checked against the code, not only quoted.** Re-measured for this turn: the GLB triangle/material inventory above;
`carcheck.py` → **83 cars, 0 flagged**; `audit_car_models.py` → `--overlaps` **131**, `--slivers` **20 516**,
`--intersect` **0**, `--doubles` none, `--doors` clean; `test_build_car.py` on the default Wellard → **39 ok, 1 failed**
(`mesh: non-manifold edges 12`, pre-existing on car_001); `blender --version` 5.3.1; `ped_000.glb` 50 129 tri / 101
materials / 101 primitives; internal links: none broken. PDF text extracted with `pdftotext -layout` and read in
full.

## Turn 887 — the pickups the crusher's generator spawns now get their models, and the briefcase gets one of its own

The user crushed a police car in the crane/crusher and saw two pickups still drawn as their flat `code_obj1` sprite
cards: the dollar (the cop bribe) and the briefcase. Both are now 3D models.

**What was wrong.** `IsModelledPickup` (`port/3D/frame3d.cpp`) listed only the clone pickup definitions 200..210,
215..218 and 228..240. But the pickups a *script generator* creates are the base definitions: the crusher's reward
conveyor calls `DECIDE_POWERUP` (`ScriptThread.cpp: Handle_DECIDE_POWERUP`), which sets the generator's type from
`kDecidePowerupGenTypes` — 0x41..0x49 (65..73 = `weapon_type` 1..9: smg, rocket, shocker, molotov, grenade,
shotgun, baton, flamethrower, silenced smg) and 0x5E..0x67 (94..103 = `power_up_indices` 2..11: health, armor,
jailcard, cop bribe, invulnerability, double damage, fast reload, electrofingers, respect, invisibility), with 65 as
the fallback. `ObjectDefinitions.cpp` clones 200..244 from definitions 64..108
(`CloneDefinition(def_idx - 0x88, def_idx)`), so those base objects carry the very same sprite art (verified with
`REG2_3D_DEFDBG`: object 64's sprite `code_obj1` base 18 is object 200's, object 97's base 191 is object 233's, ...) —
they just had no `obj_<n>.glb`, so `StaticPropModel` returned -1 and `HideSprite` left a sprite card.

**The fix.**
- `port/3D/frame3d.cpp`: `IsModelledPickup` covers 64..108 (delegating to the clone, `objectIdx + 136`) and object
  175; new `PickupModelIndex(objectIdx)` maps 64..108 → 200..244 (65 → `obj_201`, 97 → `obj_233`, 102 → `obj_238`),
  which `StaticPropModel` now hands to `PortModels3D::FindObject`. All 19 crusher rewards (`kDecidePowerupGenTypes`)
  are modelled ones.
- `tools/models/blender/build_pickup.py`: object **175** is the briefcase — `CodeObjectTemplate(175, 5, 2, ...)`
  (`animated_2`, five turning frames, `code_obj1` 10..14, 16x16 px, a red case on the teal disc the art paints round
  it), a mission item (not one of the `HandlePickupCollision` pickups). New model `assets/models/objects/obj_175.glb`:
  148 tris — octagonal red-leather case (materials `pck_brief` / `pck_brief_light`), a lighter panel proud of both
  faces, a strap round the middle, two brass latches (`pck_brass`) on the top edge and a dark handle (`pck_dark`),
  0.25 cells across (the sprite's own 16 px).

**Measured.** Rebuild: 17 pickup models in `assets/models/objects` (`obj_175.glb` 148 tris, 0.25 x 0.101 x 0.237
cells), the other sixteen byte-identical. Hidden game (test level `bil`, Industrial): `[models3d] 140 models,
766 110 triangles, 0 failed` (139 → 140 with the briefcase); `REG2_3D_TESTOBJ=97,175` and `=65,70,102` spawn the
crusher reward objects on the roof ahead of the spawn point — screenshots show the green "$" cop-bribe medal
(`obj_233`), the briefcase (`obj_175`), the green smg (`obj_201`) and the shotgun (`obj_206`) as 3D models, the
briefcase spinning through its five frames like the sprites do.

**Left as sprites (deliberate).** `objects::secret_token_266` (the GTA2 logo sprite, 0.58 x 0.27 cells, one frame)
and the mission/marker icons 286..293 (kill frenzy / gang icons) are not pickups of this class; the placeholder
letter pickups (211..214, 219..227, 241..244) stay `code_obj1` letters.

## Turn 888 — coplanar `--overlaps` 131 → 45: the Transporter (36), the Tank (28) and the door interior's floor vs the arch lip (22)

Full entry in [CARS-PLAN.md](CARS-PLAN.md). Three families of the 131 remaining coplanar pairs, each "two pieces
on one plane":

1. **Transporter 066** (36 pairs: 30 `car_paint`, 6 `car_trim`). (a) The rack rail's bar (`build_trailer`,
   `rail_x = half_w·0.90`, `rail_w = half_w·0.10`) had its underside at `deck_top − 0.5 mm`, so its inner face
   (x = 0.85 of the half width — where the art's slot columns 6..7 start) lay in the deck's own slot walls' plane:
   30 pairs along every slot row. The bar now stands on the deck (`deck_top + rail_h/2 + 0.2 mm`). (b) The hitch
   frame's foot top was `bottom − 1 mm`, the chassis rails' top `bottom − 0.8 mm` — 0.2 mm apart, under the audit's
   0.3 mm tolerance: `leg_top = bottom − 2.2 mm`.
2. **Tank 054** (28 `car_tyre` pairs). The road wheels on the short pod (two discs 0.13 m apart at a 0.152 m
   diameter) overlap in z: their outer and inner cap planes coincide at x = ±0.36. Shifting only the outer cap gave
   28 → 14 (inner caps left); the odd wheel (`i % 2`, `shift` 0.6 mm) now sits 0.6 mm deeper as a whole, hub
   included: 0 pairs (0.51 mm apart after `fit_sprite_bounds`, still over 0.3 mm).
3. **Door interior floor vs arch lip** (067/068 7 pairs each, 059 8). `door_interior` lays the floor strip at
   `bottom_at(z) + 0.6 mm`; on the van and the locomotive that strip runs along the body's floor ramp in the same
   plane as `arch_lip_faces`' inner band at the arch's trailing edge. Raising the interior floor from 0.6 to 1.2 mm
   (`yb_list`, `bottom_at + 0.0018`) clears all three (0 crossings; 004 and 027 unchanged).

**Gate**: `carcheck` **83 / 0** (plan 0.9574 unchanged — min 0.9048 SWAT 52, max 0.9887 Eddy 14), `--intersect`
**0**, `--overlaps` **131 → 45** (−86), `--slivers` **20 516 → 20 514** (059 −2), `--doubles` 0, `test_build_car`
39 ok (pre-existing `non-manifold 12` on car_001). **17 models** (017 023 024 025 026 027 041 054 058 059 060 066
067 068 069 085 086), fleet 563 737 tri / 468 479 vert (unchanged — planes moved). 45 pairs left: 017 17, 047 13,
041/052/069 3, 040 2, 072/073/074 1–2.

## Turn 889 — the steel-pot helmet: the mushroom flare and the duckbill peak off it — the brows and the face are visible under the rim

The close-up sweep took the garment layers the previous turns had not looked at: gloves, watch, helmet, cigarette,
cargo pockets, duty belt, rolled and short sleeves. Helmets are worn by five looks (blue / green / red / yellow police
and army — all on the cop body, `ped_looks.hpp`), so the helmet is the one that matters most, and it was wrong:

- **Why.** (1) The rim was a sun hat's: the rim row stood `1.230·skull + 5.6 mm` at the sides — 35.5 mm against the
  skull's 24.3, 11 mm proud — and `1.190` below it, a bell that flared into the dome. (2) The front peak was
  `0.0090·cos⁵(a)·(1 − 2.5t)` — 14 mm at the rim row — *and* its `−peak·0.30` y-drop pulled the front rim down
  4.2 mm: the rim sat at **6.97 mm above the head joint, below the brow strip's top (8.8 mm)**, so the eyebrows were
  hidden under the rim and the eyes were cut at their upper lid; in profile the peak read as a cap's duckbill (the
  top view's outline was a teardrop). (3) The underside ring is at `edge − 1.2 mm` (11.6 mm at the front) — above
  the dipped rim row, so the lip folded down and back.
- **The fix** (`build_ped.py` `helmet()`): rows `(-0.22, 1.180, 0.0032), (-0.06, 1.200, 0.0040), (0.08, 1.185, 0.0028),
  (0.28, 1.180, 0.0022), (0.52, 1.200, 0.0022), (0.76, 1.250, 0.0020), (1.00, 1.320, 0.0018)` — the flare is 1.18–1.20
  (half width 33.2 mm at the roll against 24.3 of the skull, 8.5 mm proud, was 35.5 / 11.2), the peak `0.0036` (3.6 mm
  at the rim row, 5.6 with its 1.55 factor) and the y-drop gone. The front rim now sits at **11.15 mm** — 2.4 mm above
  the brow strip — and the front reach of the rim is 43.7 mm against the old 53.75 (the face is at 29.6).
- **Measured.** Front reach at the rim 53.75 → 43.7 mm; side half width 35.5 → 33.2 mm; front rim height 6.97 → 11.15 mm
  above the head joint (brow top 8.8). Triangles unchanged (50 129), vertices 31 259 (build 1); 0 degenerate,
  0 duplicate, 0 non-manifold; open edges 9 375; coplanar-overlap sweep on the cop, army, hero, tee and mop looks:
  0 pairs; three builds rebuilt (27 228 faces, no `!!`). Rendered helmet-only in flat grey and the cop look in its
  colours at six angles before/after (brows visible, the dome a round pot, the peak a small visor); hidden run
  `REG2_3D_TESTPEDMODEL=316 REG2_3D_TESTPED=0` — `[testped] remap 0 blue police: outfit 0xb4`, the face and brows
  read under the rim, the dome from behind is a smooth pot.

## Turn 890 — the vsync-off baseline (415 fps at 1440p, CPU ceiling ~700) and the near cascade's redraw rate: 370 → 415 fps

**The uncapped test.** The user asked to see what the game can really push with the vsync off. In the test registry
`port_vsync = 0` (`port_max_fps` 0; restored to 1 after the measuring), `GTA2_PRESENT_LOG=<file>` gives each frame's
GPU timestamps (`gpu_begin_ns`/`gpu_end_ns`) and the swap times — `[gameprof-swap] swap 0.03 ms`, so nothing waits —
2560x1440, TPP at 44.5,102, hidden run, idle machine:

| configuration | frame p50 | GPU p50 | fps |
| --- | --- | --- | --- |
| desktop, day (default) | 2.41 ms | 2.49 | **414-422** |
| desktop, night (23:00) | 3.01 | 3.08 | 333 |
| desktop, `REG2_3D_RENDERSCALE=0.4` (GPU cheap) | 1.44 | 1.31 | **697** — the CPU ceiling |
| Android profile (LOW, 0.4 scale, 1024/512 maps, 16 lights, 3x3 PCF, no post) | 1.10 | 0.90 | 909 |

So at 1440p the frame is GPU-bound: 2.4 ms of GPU in a 2.4 ms frame, and the CPU alone could feed ~700 fps. The 144 Hz
vsync hides ~4.5 ms of that headroom (144 fps = 6.94 ms). Night costs 0.6 ms (lamp shadows and lights).
**Where the 2.4 ms goes** (interleaved A/B in one process with the API's `env`, clean windows): the near cascade's
8192² depth pass alone is **0.73 ms, 28 % of the frame** — GPU 2.49 ms with it against 1.76 ms with
`REG2_3D_NONEARSHADOW=1` — because some ped on the street always moves and the turn 382 cache compares
`PortModels3DDraw::ShadowCasterHash`. The far map is cached (0.00 ms), the models pass ~0.7 ms.

**What changed** ([frame3d.cpp](../port/3D/frame3d.cpp) `PresentTpp`, near cascade): the redraw is now capped by
**rate** instead of being skipped only when nothing moved — `REG2_3D_NEARSHADOWHZ` (default **160**, `0` = every
frame, the old behaviour). `nearStale` is split into the map's own frame (`nearFrameStale`: the snapped box, the sun's
0.002 drift, a re-baked world, the Vulkan capture) which still redraws at once, and a caster-only change, which waits
for the next tick (`nearRateWait`). A body's shadow one frame late is 7 ms of a walk at 144 fps and invisible; at
30 fps the tick (6.25 ms) never arrives late, so a slow device keeps redrawing every frame. Vulkan-only mode is
untouched: there the walk is the backend's caster capture and its own per-map keys decide (`vk3d.cpp`).
**Measured** (vsync off, 1440p, day, clean machine): frame p50 **2.71 → 2.41/2.37 ms = 370 → 414/422 fps (+12-14 %)**;
contended pair: GPU p50 3.96-4.41 → 3.02-3.16 ms (**−29 %**), the near pass' CPU 1.1-2.2 → 0.64-0.68 ms. The picture is
the same pass with the same content — only a moving caster's shadow may be a frame older.
**Tried and rejected**: shrinking the near map to 4096 (`REG2_3D_NEARSHADOWSIZE=4096`) halves the fill the same way
but changed 8.0 % of the noon pixels (>8/255) and 45 % by >2 — the PCF disk is measured in texels, so the penumbra
doubles; the rate cap keeps the 8192 look.

## Turn 891 — docs-3d cleanup: the work log is split into `status/` + a generated index, the obsolete notebooks are gone

- **Date:** 2026-12-25
- **Area:** docs
- **Files:** `docs-3d/STATUS-3D.md`, `docs-3d/status/`, `tools/repo/status_log.py`, `docs-3d/CARS-PLAN.md`, `docs-3d/UPSTREAM-3D.md`, `docs-3d/README-3D.md`, `.github/copilot-instructions.md`
- **Verified:** `status_log.py --check` green, 856 turns indexed; the split lost no block (888 blocks -> 890, 0 missing); docs-3d markdown 71 575 -> ~53.7k lines, 6 notebooks + 129 diffs (1.2 MB) removed

**Problem.** `docs-3d/` had grown past the point where an agent could read it: `STATUS-3D.md` 31 293 lines
(2.8 MB), `CARS-PLAN.md` 13 232 lines of which 12 101 were a verbatim copy of the STATUS journal (t43–t828),
`PLAN-3D.md` 3 118 lines outlining the same turns again, `car-texturing-fragment.md` 2 637 lines of pasted code
from the turn 301 review, `AUDIT-OPT.md`, `PLAN-NAPRAWCZY.md`, `TEST-API.md`, `UPSTREAM-DIFF.md` partly superseded,
and `docs-3d/upstream/*.diff` — 129 generated diffs (1.2 MB) regenerable with `upstream_report.py --patches`.
The open items list kept 28 closed entries next to the 15 open ones.

**Fix.**
- `STATUS-3D.md` is now the front door (1 082 lines): how to append (a compact header block — Date / Area / Files /
  Verified, then Problem / Fix / Measured), the **open items only** (renumbered never, closed ones dropped; the
  note in item 40 and 26 updated for the removed notebooks), and the last 30 turns.
- the older turns live in `docs-3d/status/tNNNN-MMMM.md` (100-turn buckets, 2.8 MB) + `00-pre-turns.md`; the full
  journal is kept — the split was checked block by block (0 missing).
- `docs-3d/status/INDEX.md` (856 rows): turn, title, **Area**, file — generated by
  `tools/repo/status_log.py --index`; `--rotate [--keep 30]` moves the oldest turns out of STATUS-3D.md into the
  archive and refreshes the index, `--check` fails on a stale index.
- deleted: `car-texturing-fragment.md`, `PLAN-3D.md` (the index is the turn-by-turn outline), `PLAN-NAPRAWCZY.md`,
  `AUDIT-OPT.md`, `UPSTREAM-DIFF.md`, `TEST-API.md`, `docs-3d/upstream/*.diff`.
- merged: `UPSTREAM-DIFF.md` -> `UPSTREAM-3D.md` (remotes, `sync_upstream.py`, rules for the future, the ledger PR
  fold; the turn-251 leftovers dropped), `TEST-API.md` -> `README-3D.md` ("Test API", the switch table now links it).
- `CARS-PLAN.md` 13 232 -> 1 148 lines: the plan and the car journal from turn 831 only (the copied t43–t828
  journal is in the STATUS log); `README-3D.md` docs table and the `models-kb/` pointers updated;
  `.github/copilot-instructions.md` "Docs per turn" now names the new format, the index/rotate commands and no
  `PLAN-3D.md`.

**Measured.** docs-3d markdown 50 files / 71 575 lines -> 55 files / 53717 lines; `STATUS-3D.md` 2 846 277 ->
98 921 B; `CARS-PLAN.md` 1.2 MB -> 104 KB; 129 `.diff` (1.2 MB) removed; index 856 turns in 866 lines;
9 archive shards 593–4 189 lines each.

## Turn 889 — the windscreen's plan band for the table-placed screens (11 cars) and the wipers follow the pane

- **Date:** 2026-12-25
- **Area:** cars
- **Files:** `tools/cars/spritescan.py`, `tools/models/blender/build_car.py`, `assets/specs/cars/car_spec_{004,010,011,016,027,028,033,041,056,064,086}.json`, 11 `assets/models/cars/*.glb`, `docs-3d/CARS-PLAN.md`
- **Verified:** `carcheck.py` 83 / 0 (plan mean 0.9574, min 0.9048 SWAT 52, max 0.9887 Eddy 14), `--intersect` 0, `--overlaps` 45, `--slivers` 20 514 → **20 426**, `--doubles` 0, `test_build_car.py` 39 ok + the known `non-manifold 12` on car_001, fleet 563 737 → **564 877 tri / 468 479 → 469 056 vert**

**Problem.** P6's leftover: for the cars whose cabin band the game's table placed (`synthetic` windscreen —
the art's brightness profile did not yield the band), `SpriteParts._find_glass` wrote a zero `glass_band`, so
the builder fell back on the generic screen width (0.82 / 0.74 of the body's half width) — the Aniston's screen
was built 0.82 half wide where the sprite draws 0.44 (glass columns 12..50 of 68).

**Fix.** `_find_glass` measures `glass_band.windscreen` (`_glass_band`) for a synthetic band too when the band
really is on glass — the same gate the split post uses: `_band_glass_share(ws, x0, x1) >= 0.18`. 11 cars pass:
4 (0.500), 10 (0.441, hf 0.441 → hr 0.287), 11 (0.675), 16 (0.625), 27 (0.650, hf 0.600 → hr 0.425), 28 (0.538),
33 (0.600, hf 0.375 → hr 0.600), 41 (0.676), 56 (0.656), 64 (0.690), 86 (0.632). The builder already reads
`band_half_at(half_frac, half_front, half_rear, t)` on every body, so the pane tapers in plan at once; the
**wipers** had to follow it: `_wiper_half = min(old, band(0.18)·body_half·1.25)` in `build_threebox`
(`cabin_width * 0.80` before) and `build_onebox` (`width * 0.30` before) — otherwise the blades stood out over
the pillars (Bank Van 004, Aniston 010).

**Measured.** carcheck 83 / 0 (unchanged mean 0.9574), `--intersect` 0, `--overlaps` 45 (unchanged),
`--slivers` 20 514 → 20 426 (−88), `--doubles` 0, `test_build_car` 39 ok. Tri deltas: 010 +780, 027 +480, 028 +204,
033 +128, 016 +96, 004 +52, 041 −88, 011 −160, 064 −296, 086 −56, 049 0 (wiper vertices moved only). Zoom renders
010 / 004 / 033 / 028 / 027 / 086: the screens narrow to the art's glass band and the wipers sit on the glass.
**Left:** the arc in the cabin itself (`windscreen_arc` / `ws_tip` needs `windscreen_measured`), so those 11 cars
still have rectangular cabin rings — only the pane narrows.

## Turn 893 — the last sprite-only in-world icons get models: the GTA2 secret-token plaque (266), the kill-frenzy coin (286) and the seven gang badges (287..293)

- **Date:** 2026-12-25
- **Area:** props
- **Files:** `tools/models/blender/build_pickup.py`, `assets/models/objects/obj_{266,286..293}.glb`, `port/3D/frame3d.cpp`
- **Verified:** `blender -b --factory-startup --python tools/models/blender/build_pickup.py` → 26 models, 10 544 tris, 0 `!!`; `modelsheet.analyse` on the nine new GLBs: degenerate 0, inverted 0, edges_used_once 0, edges_used_more_than_twice 0; `[models3d] 149 models, 769914 triangles, 0 failed` (140 → 149); hidden run `REG2_3D_TESTOBJ=287..292` + `REG2_3D_POOLDBG` (the map's own 15 × 286) → all render as 3D models, spinning

**Problem.** After t887 (the generator-spawned pickups) and t808/t832 (the weapons) the last objects the game draws
as a flat `code_obj1` card were the icons that are not in `HandlePickupCollision`'s weapon/powerup ranges: the
secret token **266** (the GTA2 logo plaque, `touch_behavior 9`, its own branch in `Ped::HandlePickupCollision`,
`CodeObjectTemplate(266, 1, 1, 0, 0, 0, 9, 0, 3, …)`, one frame, 37 × 17 px = 0.58 × 0.27 cells, the art fills its
box), the **kill-frenzy icon 286** (8 turning frames, 30 × 30 px, the lime coin with the cream skull — 15 of them
in the `bil` pool, and the one `Car::AttachGangIcon` hangs over a target car) and the **seven gang badges
287..293** (one frame each: 287 loonies, 288 yakuza, 289 zaibatsu, 290 redneck, 291 scientists, 292 krishna,
293 russian — 12..22 px of art sitting at its own height inside a 0.41..0.59 × 0.72..1.56-cell sprite box).

**Fix.**
- `build_pickup.py`: 9 new models, 2 664 tris (266: 468, 286: 568, 287: 516, 288: 204, 289: 100, 290: 204,
  291: 144, 292: 316, 293: 144), 15 new `pck_ico_*` materials (grey/red/blue/white/yellow/green/amber/slate/cyan —
  none matching the renderer's shiny/glow keywords, so they take the plain pickup look). `finish(..., anchor=True)`
  exports geometry as authored — already in cells, x centred, y up from the sprite box's **bottom edge** — so the
  icons land exactly where the card drew them (a gang badge floats 0.5..0.7 up its 1-cell box).
  The plaque: beveled grey `slab` + silver face + the letters as stroke boxes on pixel columns/rows of the art,
  relief on both faces. The coin: `medal_base(GREEN)` + skull silhouette/eyes/nose/tooth gaps. The badges: yellow
  smiley disc with a green `torus_xy` rim; blue plate + pale frame + the white glyph; slate plate + yellow Z; dark
  frame + red field + blue cross + 3 pale stars; yellow shield + 3 bars + chevron; amber column + rails and 5
  lozenges; red star on a dark backing star.
- `emblem(fn, turn=False)`: the −z copy of a relief is now a **half turn** about the vertical axis (x and z
  flipped) instead of a plain mirror, so a lopsided emblem reads the right way round from behind (a plain mirror
  read the plaque's back as "2ATG"). `_lx(c)` of the logo mirrors the art's pixel columns: an in-game shot of the
  authored way round showed `GTA2` backwards (the sprite is seen from the front of the card, the model from the
  other side).
- Overlapping relief elements (a letter's bowl, the glyph's stem and cross bars, the Z's corners, the blue X, the
  chevron's point) are staggered 0.4–0.6 mm in depth — before that they shared their drawn face's plane on the
  same normal (obj_266 250 same-normal coplanar overlaps, 288 52, 289 12, 290 16, 291 8, 287 3); now 0 on the
  exposed faces.
- `frame3d.cpp`: `IsModelledPickup` accepts `objectIdx == 266 || (objectIdx >= 286 && objectIdx <= 293)` (both
  are their own model numbers, `PickupModelIndex` unchanged), and the `kPropPickup` branch of `AddStaticPropModel`
  gives a one-frame icon a **slow spin on the clock** (`fmodf(hoverClock * 0.55f, 2π)`, `hoverClock` is the
  per-object-offset clock the hover already used) — the 8-frame coin keeps the game's own frame phase. Without it a
  flat plaque/badge model is edge-on from half the street.

**Measured.** 149 models, 0 failed; tris 769 914. Models 0.562 × 0.247 (266), 0.47 across (286), 0.28 × 0.273
(287), 0.266 × 0.25 (288), 0.25 × 0.266 (289), 0.344 × 0.234 (290), 0.21 × 0.263 (291), 0.282 × 0.828 (292),
0.295 × 0.312 (293) cells — the sprite art's own sizes. In game the plaque, the coin (both the map's and the test
one), the smiley and the Z badge render as models and turn. Evidence:
`/mnt/Storage/Games/GTA 2/tmp/pickup_icons.png` (9 model renders + 3 in-game crops).
**Left:** in the `bil` test level object 266 cannot be spawned with `REG2_3D_TESTOBJ` — the level has exhausted
`mUncollectedTokens` (index 50; `Object_5C::CreateObject` refuses a token past the array), so the plaque was
checked with a temporary `mUncollectedTokens[0] = true` reset that is not in the tree.

## Turn 896 — fog walked in layers, cloud shadows from the cloud's column, the sun behind the clouds, sun god rays and the lights' lens flare

- **Date:** 2026-12-25
- **Area:** renderer
- **Files:** `port/3D/shader/core.glsl`, `port/3D/shader/post.frag.glsl`, `port/3D/pass3d.cpp`, `port/3D/pass3d.hpp`,
  `port/3D/scene_shader.cpp`, `port/3D/vulkan3d/post_frame.glsl`, `port/3D/vk3d.hpp`, `port/src/settings.cpp`,
  `port/src/settings.hpp`
- **Verified:** `sh tools/build3d.sh` green (GL text header + all Vulkan SPIR-V); GL and Vulkan 3D frames and the 2D view render;
  `python3 port/tools/ui_translations.py check` 0 problems; `[flaredbg]` numbers below.

**Problem.** The fog was one midpoint bank sample over a closed-form height integral (it read as a flat veil); the cloud
shadows were one footprint sample at the cloud base (`1 − 0.70·d`) with no relation to a cloud's height or density; the
post pass's god rays were a faint 12-tap march (and their strength was a `static const`, so it could not be A/B'd), and
the sun's lens flare and rays ignored the clouds entirely — only the sky shader hid the disc. There was no lens flare from
the frame's own lights and no option for one.

**Fix.**
- `core.glsl` `SceneFog`: the segment is walked in `REG2_FOG_STEPS` layers (4 desktop, 1 low profile, `REG2_3D_FOGSTEPS`
  overrides; `PortScene::WithCore` prepends the device's `#define`), each layer taking the height profile and the 3D
  bank noise at its own point, with single-scattered light accumulated per layer (`colour·exp(−τ) + Σ dτ·lit`); the far
  cut is under `#ifndef REG2_VK_UNIFORMS` (the Vulkan block has no cut).
- `core.glsl` `SceneCloudField` (raw field) + `SceneCloudShadow`: three layers through the 120..175-cell slab along the
  sun's ray, each weighted by the column's own top profile (`0.58 + 0.42·f`, the sky's `CloudSample` curve), Beer's law
  `exp(−0.52·Σ d·prof)` calibrated to the old 0.30 at full density.
- `pass3d.cpp` `SunCloudVisible` + `CldField/CldSample/CldDensity` (CPU float copy of the sky's cloud field): the sky's
  `sunClear` × the transmittance of a `SkySteps()` march through the slab at the sun's own ray; `mSunCloud` → `uSunCloud`
  (Vulkan row 15.z) scales the post pass's sun flare and god rays.
- `post.frag.glsl`: god rays 20 taps (10 low), interleaved-gradient jitter, sun-side weighting, knee 0.86 → 0.74, gain
  0.55 → 1.35, `REG2_3D_GODRAYS` read every frame; new light-source flare (`uLightA/uLightB`, 6 lights from
  `FillFlareLights`): core + halo + two ghosts mirrored through the screen centre, occluded by the depth at the light's
  own pixel (`dz < z·0.82 − 0.5`).
- `settings`: **LENS FLARE** (`kLensFlare`, `port_lens_flare`, EFFECTS subpage after MOTION BLUR, CLASSIC 0 / RE-G2 1 /
  MODERN 1, `r2_580..r2_582`), `PortSettings::LensFlare()` → `uFlare` and `uLightFlare`.
- Vulkan `PostFrame` 15 → 28 rows (`kPostFrameRows`, `PostParams::mRows[kPostFrameRows][4]`).

**Measured.** Cloud shadow A/B `REG2_3D_CLOUDSHADOW` 0/1 at hour 12 aerial: 6.7 % of pixels darker by > 5/255, p95
6.3/255. `[flaredbg] sunCloud` 0.004 (thick cloud) .. 0.518 .. 1.000 (clear). God rays A/B `REG2_3D_GODRAYS` 0 vs 1.0 at
hour 12: +20/255 at 200 px from the disc, +14..16 at 320..480 px. Light flare A/B `REG2_3D_LIGHTFLARE` 0/1/2: the ghost
of a light at uv (0.93, 0.58) lands at (0.23, 0.45), scaling with the multiplier; 6 of 256 lights picked. Night street
(50,95 vsync off, three other games on the shared GPU): `[prof]` passes 3.83–4.20 ms unchanged; fps 54 (4 fog layers)
vs 58 (1 layer).

## Turn 895 — the jump and the vault over a car: the body is lifted and tucked, so it clears the car instead of going through it

- **Date:** 2026-12-25
- **Area:** peds
- **Files:** `port/3D/models3d_draw.cpp` (`JumpAnim`), `tools/models/pedpose.py` (`joint_anim_jump`)
- **Verified:** `pedpose` + `modelsheet` over `car_005` (roof 0.320): the lowest point at the vault's hang 0.25 + 0.179 = **0.429** above the road (was 0.233, under the roof); plain jump 0.349 (was 0.242); hidden run `REG2_3D_TESTPEDMODEL=158 REG2_3D_TESTPED=25 REG2_3D_TESTJUMP=0.667 REG2_3D_TESTVAULT=1` — the body in the tucked vault pose, 0 failed

**Problem.** Vaulting a car the body went *through* it. The game's jump is a z arc of its own (`Source/char.cpp`
`Char::DoJump` → `Jumping_5`: frames 0..4 each add 0.05 to the character's z, so +0.25 at the hang; frame 5 no change;
frames 6/7 halve the fall; frame 8 lands) and a vault over a car only *holds* frame 5 and raises the draw layer —
`Char::HandleSpriteCollision` sets `mForceTopLayer` and calls `Sprite::ResolveZOrder`, which writes `mZCol` (the
sprite's z order), never `mZpos`. So the body is 0.25 above the road while the car's roof is 0.31–0.37 tall (83 car
models: min 0.225, median 0.375, p75 0.642, max 0.910). `JumpAnim` kept the body standing at its origin (its lowest
vertex −0.017 on a vault — the pelvis was even lowered 0.012·rise): the legs and the boots went through the roof and
into the cabin (lowest point over the road 0.233, clear of 1 of 83 cars). The torso leaned only 0.60 rad and the
head brought back 0.27 rad, so the vault read as a crouch facing forward.
- **A mirror bug came out of the audit:** the Python `joint_anim_jump` had the torso signs of the C++ `JumpAnim`
  *reversed* (pelvis +0.20 vs −0.20, chest +0.18 vs −0.18, neck/head −0.10/−0.12 vs +0.10/+0.12), so every offline
  render of the jump (and the old docs) showed a backward-leaning "limbo" pose the game never drew. Both are
  rewritten from one set of numbers now.

**Fix.** `JumpAnim` (both the renderer's and the Python mirror, same numbers):
- **lift** — `out[13] += (vault ? 0.160 : 0.060) * rise` on the Pelvis (the translation is in model units; the body
  is 0.422 tall). The lowest vertex is 0.179 of the body above its origin at the vault's hang (`t` 0.667, `rise`
  0.866), i.e. 0.429 over the road — clear of a 0.43 car, **47 of 83 models** (the old 0.233 cleared 1).
- **tuck** — hip swing 2.10/1.60 rad (lead/trailing leg, was 0.95) split 0.66/0.34 over the Hip and Thigh bones
  (the walk's split), knee fold 2.00/1.70 (was 0.95/0.70), leg roll −0.60/−0.32 (was −0.30/−0.12), foot −0.45.
- **lean** — pelvis −0.60 rad forward (was −0.20) and the back through the chain: Spine −0.10 (was −0.06),
  Spine2 −0.08 (−0.06), Spine3 −0.08 (−0.06), Chest −0.16 (−0.18) → 1.02 rad (58°) forward over the bonnet;
  Neck +0.20, Neck2 +0.18, Head +0.35 bring the head back up to look ahead (was 0.10 / 0.05 / 0.12).
- **arms** — the left reaches down onto the bonnet (upper arm 1.35 rad, roll −0.50, elbow 0.15, hand 0.55), the
  right swings out for balance (0.20, roll −0.90, elbow 0.85, hand −0.20) — was 1.15 / 0.30 forward.
- **plain jump** — a smaller tuck: lift 0.060, thighs 1.30, knees 1.50, torso forward 0.29 rad, arms 0.75,
  elbows 0.55: the lowest point 0.349 over the road at the top (was 0.242).

**Measured.** Lowest point over the road, per jump frame 0..5 (z arc 0.05, 0.10, 0.15, 0.20, 0.25, 0.25):

| frame | 0 | 1 | 2 | 3 | 4 | 5 (hang) |
| --- | --- | --- | --- | --- | --- | --- |
| vault, before | 0.040 | 0.084 | 0.133 | 0.185 | 0.235 | 0.233 |
| vault, after | 0.109 | 0.220 | 0.329 | 0.419 | 0.469 | **0.429** |
| plain, before | 0.042 | 0.087 | 0.138 | 0.192 | 0.242 | 0.238 |
| plain, after | 0.074 | 0.153 | 0.230 | 0.299 | 0.349 | **0.330** |

Offline renders over `car_005` (roof 0.320) before/after: the boot inside the cabin → the body above the roof with
11 cm of air; the vault sequence (9 frames, side and back) reads as a leap with the knees tucked and the head up.
`[models3d] 149 models, 769 914 triangles, 0 failed`; in the game the test ped at `TESTJUMP=0.667 TESTVAULT=1`
shows the tucked vault pose.

## Turn 897 — the last coplanar overlaps that had a clean cause (45 → 19 pairs)

- **Date:** 2026-12-25
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, 22 models rebuilt (004 005 007 017 019 021 023 024 025 026 027 034 036 041 052 067 068 069 076 079 080 085), `docs-3d/models-kb/05-car-state-and-open-items.md`, `docs-3d/models-kb/04-car-rules-and-pitfalls.md`, `docs-3d/models-kb/12-glossary-and-history.md`
- **Verified:** `carcheck.py` 83 cars, 0 flagged, plan mean 0.9574 (min 0.9048 SWAT Van, max 0.9887 Eddy); `--intersect` 0 pairs; `--overlaps` 45 → **19**; `--slivers` 20 426; `--doubles` 0; `--doors` clean; `test_build_car.py` 39 ok; fleet **564 877 tri / 469 056 vert** (unchanged — only vertex positions moved)

**Problem.** Three of the five remaining overlap groups were small geometric bugs, each traceable with the
`add_face` stack-trace hook (`dbg` face layer, printed after `fit_sprite_bounds` and `weld_body`):

- **017, 17 pairs `car_paint`** — the fender lip, not the cab loft: `arch_lip_faces` clamps its stand-off to
  `min(base_x + off, max(base_x + ARCH_LIP_MIN_PROUD, half_width_at(pz) * ARCH_LIP_PLAN_SCALE))`. On the Fire Truck
  the plan term (`half_width * 1.02`) is *inside* the cab's own flank, so only `ARCH_LIP_MIN_PROUD` (0.6 mm) was
  left — and `fit_sprite_bounds` compresses x by 0.4114 there, so the lip ended **0.25 mm** proud of the paint,
  under the 0.3 mm audit tolerance: the lip's outer band and the loft's flank read as coplanar. The 15 "cab loft"
  faces in the trace were the paint under it.
- **041 and 069, 3 pairs each `car_paint`** — the pickup tailgate: the lip box (centre `cargo_top + 0.002`, height
  0.014) reached down to `cargo_top - 0.005` while the gate's own top is `gate_y1 = cargo_top - 0.004`, and both the
  gate's front face and the lip's front face stand on `bed_z1 + 0.002`. The two faces overlapped in that 1 mm band.
- **052, 3 pairs `car_paint`** — the SWAT Van's roof skin (`add_deck_plate(..., raise_top=0.005)`): the crown model
  `roof_mesh_y` drops 5 % of the roof's height linearly in x, the loft's rounded section stays above it near the
  panel's outer columns, so the plate's top met the loft roof within 0.12 mm and ran through it.

**Fix.** `tools/models/blender/build_car.py`:

- `ARCH_LIP_MIN_PROUD` 0.0006 → **0.0012** (0.6 → 1.2 mm before the fit; 0.49 mm after the Fire Truck's 0.4114 x
  compression — clear of the 0.3 mm tolerance). 8 cars move (005 007 017 019 021 036 076 079): the ones where the
  plan clamp is not the binding term.
- pickup tailgate lip box height 0.014 → **0.012**: its bottom lands exactly on `gate_y1` (041, 069).
- the van roof skin gets one named constant: `ROOF_SKIN_RAISE = 0.008`, `roof_skin_y(x, z) = roof_mesh_y(x, z) +
  ROOF_SKIN_RAISE + 0.002`, and everything that stands on the roof reads it — `add_deck_plate(..., raise_top=…)`,
  `roof_panel_raise`, `add_roof_extras(roof_at=…)` and the Medicar's `_rail_y`. 12 vans move (004 023 024 025 026
  027 034 052 067 068 080 085). Raising only the plate was measured first: the Medicar's siren trumpet then sat
  inside the new panel (034: 236 `car_chrome/car_paint` crossings) and the SWAT van's beacons the same (052: 130
  crossings, `car_paint/car_trim` 100, `car_beacon_red/car_paint` 7) — the extras have to rise with the skin.

**Measured.** `--overlaps` per car, before → after:

| car | before | after | cause |
| --- | --- | --- | --- |
| 017 | 17 | 0 | arch lip 0.25 mm proud after fit |
| 041 / 069 | 3 / 3 | 0 / 0 | tailgate lip 1 mm into the gate's top band |
| 052 | 3 | 0 | roof skin flush with the loft roof |
| 047 | 13 | 13 | `car_glass`: the windscreen pane's outer cells fold at the front corner |
| 040 | 2 | 2 | `car_glass` (windscreen corner, two layers) |
| 072 / 073 / 074 | 1 / 1 / 2 | 1 / 1 / 2 | `car_paint`, the wrecks |
| **fleet** | **45** | **19** | |

Everything else held: carcheck 83/0 and plan mean 0.9574 exactly as at t892 (the lip's plan clamp is unchanged; only
the minimum stand-off moved), `--intersect` 0 (the roof change first produced 034 236 + 052 130 crossings until the
extras followed the skin), `--slivers` 20 426, `--doubles` 0, `--doors` clean, `test_build_car.py` 39 ok + the
known `non-manifold 12` on car_001, fleet triangles identical (564 877 / 469 056).

## Turn 898 — a gang's badge is the roof decal again: the badge model (287..293) is not stood up over the car

- **Date:** 2026-12-25
- **Area:** props
- **Files:** `port/3D/frame3d.cpp`, `docs-3d/README-3D.md`
- **Verified:** hidden run `REG2_3D_TESTNEWCAR=45.5,101,90,1 REG2_3D_TESTGANG=1` (the new switch attaches gang icon 1 = loonies to the spawned car): with the bypass build the 3D badge model stands on the car, with the fix only the roof decal is drawn; `REG2_3D_TESTOBJ=287,288` (badges placed on the map, no car) still render as models; `[models3d] 149 models, 769914 triangles, 0 failed`

**Problem.** Turn 893 gave the seven gang badges (objects 287..293) their own models through `IsModelledPickup`, and
`AddStaticObjectModels` walks the whole object pool — which holds the icon object the game attaches to a gang car's
sprite for the car's whole life (`Car::AttachGangIcon`: `gObject_5C->NewPhysicsObj(arrow_colour + 286, …)` then
`mCarSprite->AttachSprite(pIcon->mSprite, …)`). So beside the roof decal `HideSprite` has drawn since turn 179
(`AddRoofSprite`, the badge flat on the roof at the game's own top-down size and angle), the pool pass also stood
the badge's model up at the attached sprite's position in the middle of the car — a spinning image floating over
the car the user did not want.

**Fix.** `AddStaticObjectModels`: an object whose id is a gang icon (287..293) and whose sprite a car holds
(`CarryingCar(object.mSprite)`, forward-declared at the top of `PortFrame3D`) is skipped — the sprite hook already
draws it as the roof decal, the icon is not a pickup lying in the street. A badge placed on the map on its own
(no car holding its sprite) keeps its model. New test switch `REG2_3D_TESTGANG=<1..7>`: on the `REG2_3D_TESTNEWCAR`
car, calls `Car::AttachGangIcon(arrow)` so the roof decal can be checked in a hidden run.

**Measured.** A/B on the same spawned car (car info 1 at 45.5,101, facing 90°): bypass build = the loonies badge
model visible on the car (`before_sheet`/`gang_close` pair); fixed build = the badge only as the roof decal from
above and from a low view, no model; the map-placed badges (`REG2_3D_TESTOBJ=287,288`) unchanged. Evidence:
`/mnt/Storage/Games/GTA 2/tmp/gang_icon_roof_before_after.png`.

## Turn 899 — closer and lower on-foot camera (boom 0.74 → 0.62, eye 0.475 → 0.417 above the ground)

- **Date:** 2026-12-25
- **Area:** renderer
- **Files:** `port/3D/frame3d.cpp`, `docs-3d/README-3D.md`
- **Verified:** hidden run (bil, 2560×1440, OPENGL, `REG2_3D_CAMDBG=1`) at (50, 95): `[camdbg] pitch 0.0700 view -0.0600 distance 0.622 wanted 0.62 eye 50.000 94.380 2.417 focus 50.000 95.000 2.460` (was `pitch -0.0200 … distance 0.740 wanted 0.74 eye 50.000 94.260 2.475`); on-foot aim view `distance 0.485 wanted 0.62 eye 49.870 94.516 2.426`; `view 2d` / `view tpp` toggle unchanged

**Problem.** The user asked a second time for the player's camera to be closer and lower (turn 869 had done only 0.78 → 0.74 and a 0.04 pitch raise: the character still stood small and the eye still sat over his head).

**Fix.** `frame3d.cpp`: `kFootPitchRaise` 0.04 → **0.13** (on-foot view pitch −0.02 → +0.07) and a new `kFootBoomScale = 0.84` multiplying the boom on foot only, read through a new `FootView()` helper (TPP, not in a vehicle or a tank, not the top-down views, not a script's own camera) — `wanted = sDistance * sDistanceScale * (footView ? kFootBoomScale : 1) * BoomScale * (1 - kAimBoomDolly * aimK)`. The vehicle boom (× 2.2, tank × 2.7), the aim boom dolly, the top-down views and the API's exact camera are untouched; `[camdbg]`'s `wanted` now prints the on-foot boom too. CAMERA DISTANCE still scales it (60..200 %), so the old framing is ~120 %.

**Measured** (hidden run, `before` = t897 binary, `after` = this build, same spots):

| | before | after |
|---|---|---|
| boom (on foot) | 0.740 | 0.622 (−16 %) |
| view pitch | −0.02 | +0.07 |
| eye over the ground | 0.475 cells | 0.417 cells |
| head / feet on screen (projection) | 0.544 / 1.03 | 0.553 / 1.17 |
| aim view boom | 0.577 | 0.485 |

The character is ~27 % bigger on screen and his head keeps its place just under the crosshair; his feet now leave the bottom of the frame. Evidence: `/mnt/Storage/Games/GTA 2/tmp/footcam_899_before_after.png` (before/after at (53.5, 116.5) and (50, 95)).

## Turn 900 — the windscreen arch from the sprite's own pane profile; the Bank Van's screen back to full width

- **Date:** 2026-12-25
- **Area:** cars
- **Files:** `tools/cars/spritescan.py`, `tools/models/blender/build_car.py`, 83 specs regenerated (the `arc`/`coherent` fields; 004 and 010 lose a bogus band), 31 models rebuilt (004 005 010 012 013 014 016 019 029 032 033 035 037 039 040 042 044 045 047 048 049 050 051 053 056 057 062 070 077 083 084), `docs-3d/models-kb/02/03/04/05/12`
- **Verified:** `carcheck.py` 83 cars, 0 flagged, plan mean 0.9574 (min 0.9048 SWAT Van, max 0.9887 Eddy); `--intersect` 0 pairs; `--overlaps` 19 → **4**; `--slivers` 20 426 → **20 055**; `--doubles` 0; `--doors` clean; `test_build_car.py` 39 ok; fleet 564 877 → **564 918 tri / 469 056 → 468 885 vert**

**Problem.** Two things the user asked for, and they share one root:

1. **The G4 Bank Van (004) had a screen half the width the sprite draws** (`half` 0.5 against the art's ~0.7, and
   the Bulwark 0.44). The sprite paints those screens as a *bright reflection*, not dark glass: the classifier's
   `glass_like` only sees the scattered dark dither round the cowl, and `_glass_band`'s row widths jumped
   `0.4 → 0.5 → 0.125 → 0.2 → 0.4` (a jump of 0.75 of the pane's width between two rows). t892 accepted such a band
   on the 0.18 glass share alone, so the builder narrowed the screen.
2. **Most passenger cars still had rectangular screens.** The cabin's frontal arch (`windscreen_arc`, t818) came
   from a single number — `ws_tip = half_front / half`, a Theil-Sen line through the band's rows — so a screen the
   sprite draws as a dome read as flat: the T-Rex measured 0.98 (the sprite draws 0.47 → 0.69 with a fast rise),
   Eddy/Aniston/Jefferson 1.00. Only the cars whose *linear* taper happened to be steep got an arch.

**Fix.**

- **`SpriteParts._glass_band`** now returns two fields per band: `coherent` (one row's width cannot jump by 45 % of
  the widest row to the next) and `arc` — the pane's plan profile as **six width shares** from the cowl to the roof
  (linear-interpolated over the rows that carry glass, 3-row smoothed, **cumulative max**: a screen only widens
  towards the roof, so a glint or the wiper line cannot cut a notch in the pillars — the T-Rex's non-monotone
  profile 1.0 → 0.87 → 1.0 cut the door glass, 20 `car_glass_door/car_paint` crossings). The profile is kept only
  when it is a dome at all: `prof[0] <= 0.92 · prof[-1]` and no step over 0.30 of the pane's width.
- **The synthetic-band gate** in `_find_glass` needs `coherent` besides `_band_glass_share >= 0.18`. The Bank Van
  (0.28) and the Bulwark fail it, so their band is dropped and the builder falls back to the generic `0.82`
  screen width — the Bank Van's windscreen and its cab door glass both read full width again (pre-t892 behaviour).
- **`build_threebox`**: `windscreen_arc(t)` interpolates the measured `arc` when the spec has one (else the old
  quarter-ellipse from `ws_tip`); `ws_arched` (arc with a tip under 0.97, or `ws_tip < 0.995`) picks the nine
  windscreen stations and the `ws_taper` pane. The arc is read without `windscreen_measured`, since a synthetic
  band only carries a profile after passing both gates — so the Panto, the Sports Limousine and the Taxi get the
  arch too.

**Measured.** 33 cars carry an `arc` (05 08 12 13 14 16 19 29 32 33 35 37 39 40 42 44 45 46 47 48 49 50 51 53 56 57 60
62 70 76 77 83 84; one is the train cab, excluded), 31 models changed:

| check | before (t897) | after |
| --- | --- | --- |
| `carcheck.py` | 83 / 0, plan 0.9574 | 83 / 0, plan **0.9574** (unchanged — the tub sets the silhouette) |
| `--intersect` | 0 | **0** (the non-monotone arc first gave 057 20 `car_glass_door/car_paint`) |
| `--overlaps` | 19 | **4** (072 1, 073 1, 074 2) — 047's 13 and 040's 2 `car_glass` pairs gone with the new rings |
| `--slivers` | 20 426 | **20 055** |
| `--doubles` / `--doors` | 0 / clean | 0 / clean |
| `test_build_car.py` | 39 ok | 39 ok (+ the known `non-manifold 12` on car_001) |
| fleet | 564 877 tri / 469 056 vert | **564 918 / 468 885** |

The Bank Van's front view: two 0.5-wide panes → panes spanning the cab; its door window follows. The T-Rex,
Meteor, Maurice, Beamer and the other 27 reshaped cars now carry the dome the sprite draws instead of a trapezoid.

## Turn 901 — the lens flare is removed entirely (light-source halos + sun ghosts + the LENS FLARE option)

- **Date:** 2026-12-25
- **Area:** renderer
- **Files:** `port/3D/shader/post.frag.glsl`, `port/3D/pass3d.cpp`, `port/3D/pass3d.hpp`, `port/3D/vulkan3d/post_frame.glsl`,
  `port/3D/vk3d.hpp`, `port/src/settings.cpp`, `port/src/settings.hpp`
- **Verified:** `sh tools/build3d.sh` green (GL text header + Vulkan SPIR-V); binary has no `uFlare`/`uLightA` string; night
  street no blobs, day sun keeps sky glow + god rays, Vulkan frame and 2D view render; `[sunclouddbg] … sunCloud 1.000`.

**Problem.** The turn-896 lens flare (halos and ghosts at the dynamic lights' screen positions, plus the sun's halo and
ghost row) read as floating blobs on lights and was not wanted: "usuń mi całkowicie te lens flare to jakieś latające
bloby, nie dość że wygląda okropnie to jeszcze nie działa".

**Fix.** Deleted the sun lens flare and the light-source flare blocks from `post.frag.glsl` (`uFlare`, `uLightFlare`,
`uLightA`, `uLightB`, `REG2_POST_LIGHTS`), `FillFlareLights` and the flare `PostValues` fields in `pass3d.cpp` with
their uniform locations/uploads, the `LENS FLARE` option (`kLensFlare`, `port_lens_flare`, `LensFlare()`, the
`kEffectsSettings`/`kNames`/`kModeValues`/`Help`/`Change`/`nofx` wiring, translations `r2_580..r2_582` — settings.cpp
is byte-identical to pre-turn-896 again), and shrank the Vulkan `PostFrame` from 28 back to 16 rows (`mCloudSun.x` =
`uSunCloud`). God rays stay, still gated by `uSunCloud`; the debug switch is `REG2_3D_SUNCLOUDDBG=1` (was
`REG2_3D_FLAREDBG`); `REG2_3D_FLARE` and `REG2_3D_LIGHTFLARE` are gone.

**Measured.** Night street (50,95, day_start 22) both yaw directions: no halos or ghost discs on any light; the midday
sun shot keeps the sky's disc/glow and the god rays, no ghost row; the post shader lost two per-pixel loops (6 lights ×
halo/ghosts, 5 sun ghosts); `vk3d.hpp` `PostParams::mRows` back to 16 rows; the Vulkan frame renders.

## Turn 902 — the windscreen fills the whole rake (the painted brow above the glass is gone)

- **Date:** 2026-12-25
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, 46 models rebuilt (000 001 002 005 010 012 013 014 016 018 019 022 028 029 030 031 032 033 035 037 039 040 042 044 045 047 048 049 050 051 053 056 057 062 070 071 072 073 074 075 077 078 081 082 083 084), `docs-3d/models-kb/02`, `04`, `05`, `12`
- **Verified:** `carcheck.py` 83 cars, 0 flagged, plan mean 0.9574 (min 0.9048 SWAT Van, max 0.9887 Eddy); `--intersect` 0 pairs; `--overlaps` 4 (072 1, 073 1, 074 2); `--slivers` 20 055 → **20 207**; `--doubles` 0; `--doors` clean; `test_build_car.py` 39 ok; fleet 564 918 → **573 066 tri / 473 188 vert**

**Problem.** The windscreen geometry stopped short of the roof: `ws_glass_end = lerp(windscreen_base, roof_front,
0.80)` — the top 20 % of the rake was a painted brow. That is exactly where the sprite draws the screen at its
widest (`_glass_band`'s `widths` peak at the band's last row: the Meteor 0.633 at row 44, the T-Rex 0.688 at row
56), so the pane read as a truncated arch with a red strip above it, and the measured plan arc from t900 only
reached 80 % of its own profile. Measured on the model, the 047 pane ended at z −0.160 while the sprite's glass
runs to row 44 (z −0.145), the T-Rex at −0.082 against row 56 (−0.059): 2.5–3 cm of glass missing per car.

**Fix.** `tools/models/blender/build_car.py` — `build_threebox`:

- `ws_glass_end = lerp(windscreen_base, roof_front, 0.80 if bubble else 1.0)` — the pane runs to `roof_front`, the
  roof's own edge, which is the sprite's last band row (rows 29..44 → z −0.266..−0.145 on the Meteor; the sprite's
  glass covers rows up to the roof row). The 0.80 stays for the **bubble** canopy: the Stinger's windscreen pane
  met its cockpit side glass when it reached the roof (046: 35 `car_glass/car_glass_door` + `car_glass/car_paint_door`
  pairs). The rear screen keeps `rw_glass_start = 0.82` — extending it folded the wedge tail pane at its top
  (035 Benson: 2 coplanar `car_glass` pairs).
- the `screen_panel`/`ws_taper` pane path is unchanged, so the t900 arc now spans the full rake: the widest rows of
  the sprite band are covered.

**Measured.** Row-by-row glass span, model max |x| against the sprite band's own columns (sprite: glass mask cell
coordinates; model: pane vertices within ±0.75 art row):

| car | art row | sprite | model before | model after |
| --- | --- | --- | --- | --- |
| 047 Meteor | 43 | −0.129..0.121 | – (no pane) | ±0.140 |
| 047 Meteor | 44 | ±0.145 | – (no pane) | ±0.139 |
| 057 T-Rex | 54 | ±0.121 | – (no pane) | ±0.159 |
| 057 T-Rex | 56 | ±0.157 | – (no pane) | ±0.147 |

The 057 pane has glass in 11 of the band's rows (was 9), mean half width 0.1468 → 0.1496. `car_glass` area over the
46 rebuilt cars 2.449 → 2.691 m² (+0.0053 m² per car, +10 %). Whole fleet: `--slivers` 20 055 → 20 207 (+152 tiny
triangles in the new pane rows), `--intersect` 0, `--overlaps` 4 (unchanged), carcheck 83/0 and plan 0.9574 (the
tub sets the silhouette), fleet 564 918 → 573 066 triangles / 473 188 vertices (+8 148 / +4 303, top: 039 +576,
014 +564, 071 +496). 3/4 renders of 057, 005, 044, 083, 014, 031: the windscreen meets the roof's leading edge,
no painted brow.

## Turn 903 — a uniform lacquer: every speck and every same-paint shading patch is folded into the panel

- **Date:** 2026-12-25
- **Area:** textures
- **Files:** `port/3D/car_livery.cpp`
- **Verified:** 77 sprites: detail **51 129 → 36 469** (−14 660), paint 146 439 → 161 099 (+14 660), detail components
  1 824 → 371, segment colours identical on all 77; six soft-tops: Beamer 5 80 → 2, Minx 12 121 → 45, Morton 34
  158 → 18, Maurice 35 132 → 38, Arachnid 38 88 → 0, T-Rex 51 43 → 3; sheets of 14 cars re-dumped and looked at in
  the model viewer (T-Rex, Morton, Beamer, Cop Car, Trance-Am): flat body, flat roof, no stray pixels.

**Problem.** The user, after turn 881: "chuj ralej są pixele z dupy, robimy jednolity lakier i tyle, jeśli nie
potrafisz ogarnąć śmieciowych pixeli." After the window pass, the canopy frame walk and the glint folds the sprites
still carried 1 824 detail islands — 1 399 of them 1–16 px (5 579 px): sheen dots, shadows under handles, rivets,
glass glints, plus larger shading patches of the paint's own colour (the T-Rex's roof ring, the Beamer's side strip,
Morton's rear patch, the Maurice corner blobs). Stretched 16× over the body they read as stray pixels on the paint.

**Fix.** `car_livery.cpp`, `Analyze`, one traversal of the detail components at the very end (after the window pass,
so it sees the canopy segments too), with a new `isLamp` helper (class 5 tail / 6 head / 7 beacon):
- **(a) speck**: a component of at most `kSpeckMax = 16` pixels is folded into the body lacquer — its `mFillLabel`,
  `mPaint` 255, `mDetail` 0. A speck with a lamp pixel is kept as is.
- **(b) shading**: a component of up to `kShadeMax = 256` pixels whose mean colour (lamps excluded) is still the
  panel's own paint — same hue within 0.20 rad (or both near-neutral), saturation 0.55..1.45×, luminance
  0.55..1.65× the fill segment's — is the artist's shading, not a decoration, and is folded whole the same way.
  A stripe of another colour, chrome, glass, trim and anything larger keep their art (checked across the fleet: the
  foldable components ≤ 256 px are paint / dark / trim class only, no chrome, no glass).
- a lamp-class pixel inside a folded shading patch survives when it sits beside another lamp pixel (a real lens is
  a small cluster); an isolated one is the class map reading a highlight as a lens (e.g. Morton's (55,16) 198,150,102
  "headlamp" inside a shadow) and goes with the patch.

**Measured** (77 sprites, the t881 build against this one, dumps from the game with `REG2_3D_CARLIVDUMP`): detail
51 129 → 36 469, paint +14 660, detail components 1 824 → 371, every segment colour unchanged. The six soft-tops:
Beamer 5 80 → 2, Minx 12 121 → 45 (the dark seam under the roof stays — desaturated, sat ratio 0.39), Morton 34
158 → 18, Maurice 35 132 → 38, Arachnid 38 88 → 0, T-Rex 51 43 → 3 (a 3 px headlamp). Rejected: a lower saturation
floor (0.30) — it starts folding glass and chrome (Cop Car 206 px roof, 027 chrome 97 px). 14 sheets re-dumped
(T-Rex, Morton, Beamer, Arachnid, Cop Car, Taxi, Medicar, Fire Truck, Tank, Tanker, Train, Truck Cab, Trance-Am,
Romero) and checked in the model viewer: flat lacquer with the real art (the Taxi's checker, the Medicar's cross,
the Cop Car's light bar, bumpers, grilles) intact.

## Turn 904 — the doors carry their own frame and the doorway looks into dark trim

- **Date:** 2026-12-25
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `tools/audit/audit_car_models.py`, `assets/models/cars/car_*.glb` (66 rebuilt)
- **Verified:** carcheck 83 cars 0 flagged (plan 0.9574), `--intersect` 0, `--overlaps` 7 (072 1, 073 1, 074 2, **026 3 new**), `--doubles` 0, `--doors` clean, `--slivers` 20 207 → 21 821, `--insides` 0.810 trim / 237 see-through cells, fleet 573 066 → 590 502 tri / 473 188 → 489 661 vert, `test_build_car.py` 39 ok

**Problem.** The user: "w niektórych modelach dalej jest problem z drzwiami w autach, szyba drzwi nie jest spójna i odstaje, dodatkowo drzwi się nakładają na karoserię, przez co przy ich otwieraniu widać dalej karoserię a chcę żeby było wnętrze modelu." With the cabin's flank band over a doorway still body paint, opening a door left the window frame and the wall behind it standing (the pane swung off its frame). Under the belt the dark interior was a *box* that was cut away whole wherever a doorway crossed a wheel arch (its flat floor ran through the arch-clipped rings, turn 440) — the lower half of those doors was see-through (Benson 035, Minx 013, Shark 018, Ice-Cream Van 027). And the tub's shoulder band over a doorway (its top skin outboard of the lid's edge) was body paint too, so a painted ledge stayed behind the open door.

**Fix.** `build_car.py`:
- `cabin_material` (`glass_panels` branch): band 0 with |n.x| > 0.5 in a doorway is `DOOR_FIRST + index` — the door's upper frame, so the pane lies on the door and swings with it.
- a new **cabin interior shell** (`door_interior` over the side doors' z span, clamped to the greenhouse, floor 6 mm over the belt, ceiling `min(roof_rail, cabin's roof at the shell's own width)`, walls following `cabin_wall_x * 0.96` with `wall_rows=3`, `warp=windscreen_warp` so the shell follows the bowed screen, `top_at` following the roof's crown instead of a flat ceiling that poked through the rake: 120 `car_paint/car_trim` pairs on the T-Rex).
- the three-box tub's interior **box → shell**: `door_interior` over the whole door span with `bottom_at = loft_bottom_at` (the floor follows the arch instead of the box being cut away), `width_at = min(tub_flank, tub_half*tub_top_scale) * 0.92` (inside both the flank and the cabin's skirt), ceiling at the old box's own `lid_min - 0.02` (a per-row dome ceiling rose above the deck between two loft rings: 28 pairs on 018).
- `tub_material`: the top skin over a doorway outboard of the lid's edge is the **door** (that shoulder band was the painted ledge left behind the open door).
- `door_interior`: new `top_at`, `wall_rows` and `warp` arguments; `steps = len(zs) - 1` after the `breaks` rows are appended (**bug**: every shell with `breaks` stopped a third of the way along its doorway — the Train, the one-box and cab-box vans/cars were all half-backed); break rows within 1 mm of a grid row dropped (590 needle `car_trim` slivers on the Train).
- `audit_car_models.py`: `--doors` measures the pane against the panel's own top/bottom line (the panel now carries the frame), and a new **`--insides`** audit samples the doorway on an 8×6 grid, backface-culls like the renderer and reports what stands behind the door (trim / body paint / nothing). `doors_report` also keeps a rear door's `2L/2R` leaves out of the per-door sweep.

**Measured.** A doorway probe over all 174 door panels (the outermost surface behind each panel, 8x6 cells):
t902 models **trim 0.15 / body paint 0.74 / nothing 0.11**, this turn **trim 0.81 / body paint 0.20 / nothing
0.07**. The new `--insides` audit (same idea with the renderer's backface culling, 48 cells per door) reports 0.810
trim, 1 239 cells body paint, 237 see-through, 25 of 174 doors at >= 0.95 trim. Per car, probe trim before -> after:
T-Rex 057 0.21 -> 0.81, Benson 035 0.42 -> 0.83, A-Type 042 0.28 -> 0.81, Minx 013 0.85 -> 0.98, Shark 018 0.57 ->
0.93. Still open in `--insides`: the belt band (1 row of 6 - the tub's deck and the cabin's skirt's top edge, both
body paint; colouring the skirt dark crossed the deck's faces, 100-170 pairs per car) and the `bubble`/`teardrop`
cabins (046 Stinger 0.67 - they carry no cabin shell). New overlap: 026 `car_trim` 3 pairs, the van's interior shell
now reaching the floor pan's rim at the arch (it stopped a third of the way along the doorway before).

## Turn 904 — the t903 shade fold reverted: only paint-class specks fold, the art is back on the other cars

- **Date:** 2026-12-26
- **Area:** textures
- **Files:** `port/3D/car_livery.cpp`
- **Verified:** 77 sprites: detail **50 893 (t902) → 47 532** (t903 had cut it to 36 397), pixel diff t904 vs t902 =
  3 361 folded paint-class specks and nothing else (0 pixels unfolded, 0 labels/paint changed off the folded pixels);
  segment colours identical on all 77.

**Problem.** The user after t903: "dalej inne wozy mają zjebane lakierowanie, jest chujowo, mieszasz wszystko i
wychodzi gówno. nie sprawdzasz tego co robisz." The t903 rule (b) — fold any detail component up to 256 px whose
mean colour was still the panel's paint — swallowed real art on the cars I did not look at: the Tank's turret ring
and camo boxes (sprite 48, 788 → 351 detail), the Taxi Xpress' dark panels (52, 635 → 155), the Dementia
Limousine's stripes (28, 697 → 86), the Box Car's chevrons (6, 906 → 65), the Tanker's tank shading (54, 1312 →
920), the army jeep's camo (19). Each folded patch was painted with the neighbouring segment (its fill label), so a
two-tone body came out one flat colour — "mieszasz wszystko".

**Fix.** `car_livery.cpp`, `Analyze`, the final pass is now rule (a) only: a detail component of at most
`kSpeckMax = 16` pixels is folded into the body lacquer (`mLabel = mFillLabel`, `mPaint` 255, `mDetail` 0) **only
when the class map reads it as body paint** (paint-class majority; a component with a lamp pixel — class 5 / 6 / 7 —
is never folded). A trim / chrome / dark / glass island is a fitting (handle, rivet, grille bit, glint) and stays,
and anything over 16 px is art. The shade rule and its lamp-pairing case are gone.

**Measured** (77 sprites, the t902 build against this one; t902 = t881's code, only the models moved on):
detail 50 893 → 47 532 (−3 361); t903 had folded 14 757 px. Restored: Tank 48 351 → 685, Taxi Xpress 52 155 → 584,
Dementia Limousine 28 86 → 697, Box Car 6 65 → 785, Tanker 54 920 → 1 274, Garbage Truck 21 750 → 1 004, Pickup 36
4 → 358. The six soft-tops: Beamer 5 80 → 33, Minx 12 121 → 46, Morton 34 158 → 152, Maurice 35 132 → 121, Arachnid
38 88 → 47, T-Rex 51 43 → 24 (trim strips + the 3 px headlamp). Checked in the model viewer with fresh 83-car sheets
(`tools/audit/car_sheet_dump.py --out /tmp/reg2-livery`): Tank (turret ring and camo boxes back), Taxi (checker), T-Rex
(flat body, flat roof, no blobs round the cabin), Morton; the preview of every sprite against its own sprite picture
in the 77 dumps: the t902 look plus the paint specks gone.

## Turn 905 — deleting saved states from the save/load menus

- **Date:** 2026-12-26
- **Area:** frontend
- **Files:** `port/src/saves.cpp`, `port/src/saves.hpp`, `port/src/menu.cpp`, `port/src/menu.hpp`,
  `port/src/options_menu.cpp`, `port/src/pause_menu.cpp`, `port/src/saveany.cpp`, `port/src/saveany.hpp`,
  `port/src/settings.cpp`, `port/resources/translations/*_ui.txt`, `docs-3d/README-3D.md`
- **Verified:** `tools/build3d.sh` (gta2 + reg2_assets) green; hidden `skip_frontend` run with the pause menu driven by
  `tools/audit/gameapi.py` (a temporary `IsLevel` bypass to list saves without a frontend, reverted before the
  build): LOAD GAME listed AUTOSAVE / SLOT 1 / SLOT 2 / DELETE SAVE / BACK and the footer showed `DEL DELETE`;
  Delete on AUTOSAVE opened `DELETE SAVE — DELETE AUTOSAVE? / DELETE / CANCEL` (CANCEL first); ESC returned to the
  selected row; confirming removed `plyslot0_auto_downtown.svg` and its `.bak`; DELETE SAVE then `DELETE SLOT 2?`
  removed `anyslot0_2.svg`; `DELETE CHURCH?` removed `plyslot0.svg`, `plyslot0.svg.bak`,
  `plyslot0_church_downtown.svg` and its `.bak` (4 files); deleting the last save showed NO SAVE / BACK; the pause
  GAME tab's SAVE GAME row took Delete (`DELETE SLOT 1?`, footer `DEL DELETE`) and its value became `SLOT 1  EMPTY`.
- **Measured:** files removed as listed above (main + `.bak` for manual/autosave/church); the list re-read on each
  delete, selection kept on a remaining save row or BACK, and the SAVE GAME line refreshed to EMPTY.

**Problem.** The save/load menus could only load a save: there was no way to delete a saved state (church, autosave,
retry checkpoint or a SAVE ANYWHERE slot) from the frontend LOAD GAME list or the pause LOAD tab, and the SAVE GAME
row could only overwrite the selected slot.

**Fix.** `PortSaves::Delete(slot, entry)` removes the entry's file and its `.bak` copy (`RemoveSaveFile`), and for a
church save both `plyslotN.svg` and the city's `plyslotN_church_<city>.svg` when their header is that city's save
(never another city's latest file); a retry checkpoint calls `RefreshCheckpoint`. `PortSaveAny::Refresh()` drops the
slot line's cache. In `menu.cpp` the saves page gained a DELETE SAVE row and the `kDelete` input (Delete key, pad X);
`kDeletePage` asks `DELETE <save>?` (`SaveTitle`) with DELETE / CANCEL (CANCEL first, Back returns to the row it came
from) and `FinishDelete` deletes, re-lists (`ReloadSaves`, keeping the city tab), re-clamps to a save row (or BACK),
clears RETRY if the checkpoint went and refreshes SAVE GAME; the pause SAVE GAME row takes the same Delete key for its
filled manual slot. `options_menu.cpp` maps `Frontend::mDeletePressed` and `pause_menu.cpp` maps `DIK_DELETE` (the pad's
X already becomes it) to `PortMenu::kDelete`. Hints: `DEL`/`X` `DELETE` on the saves page and selected SAVE GAME row.
Strings `r2_580..582` (four base languages + seven `_ui.txt` files).

## Turn 906 — a canopy shell for the Stinger and the Schmidt (bubble and teardrop cabins)

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `tools/audit/audit_car_models.py`, `assets/models/cars/car_036.glb`, `assets/models/cars/car_046.glb`
- **Verified:** carcheck 83 cars 0 flagged, `--intersect` 0, `--overlaps` 7 (unchanged), `--doubles` 0, `--doors` clean, `--insides` 0.820 trim / 157 see-through cells (was 0.810 / 237), `--slivers` 21 821 → 21 859, fleet 590 502 → 592 526 tri / 489 661 → 490 876 vert

**Problem.** The two cars whose cabin is a canopy instead of a three-box greenhouse — the Stinger 046 (`bubble`) and
the Schmidt 036 (`teardrop`/hypercar) — had no cabin interior shell at all: with a door open you looked straight
through the car. `--insides` on the t904 fleet: 046 trim 0.50, 18 see-through cells per door; 036 trim 0.17 and 0.00 on
the two halves, 38/39 and 24/24 see-through.

**Fix.** `build_threebox`, a new block `if teardrop or bubble:` right after the canopy loft: the canopy's dark inside
is a dome **12 mm inside the canopy's own** — the same `greenhouse` stations with every half width and top pulled in
by `_cap_inset = 0.012`, lofted with `loft_dome(..., material_of = TRIM)` through the canopy's own section function
(`arch_section(half, bottom, top, belt)` for the teardrop, `bubble_arch(...)` with `windscreen_warp` for the bubble).
A box-shaped `door_interior` shell cannot back a half-cylinder (its ceiling is flat: at the dome's crown it poked
through, lowered to the belt it left the upper rows empty — measured 0.29/0.08 trim and 442 pairs before the dome),
and the stations whose crown is within 20 mm of the belt are dropped (a dome there is a sliver that pokes through the
outer one); the floor sits at belt + 4 mm (at the belt itself its flat bottom crossed the deck, 57/23 pairs).
`audit_car_models.py --insides` skips a door panel with no grid cell — the rear doors' leaves (`2L/2R`) are a cap on
the tail plane and there is no flank doorway to sample (denominator 174 → 165 doors).

**Measured.** 046 Stinger: trim 0.50 → 0.83, see-through 18 → 2 per door, 7 543 → 8 071 tris. 036 Schmidt: trim
0.17/0.17 → 0.50/0.50 (front doors) and 0.00/0.00 → 0.21/0.21 (rear), see-through 38/39/24/24 → 22/23/16/16,
9 096 → 10 592 tris. Whole fleet: trim 0.810 → 0.820, see-through 237 → 157, `--slivers` +38 (036 +30, 046 +8),
`--intersect` and `--overlaps` unchanged. The belt row of every three-box door stays body paint for now (open item
P8a: the dark deck works, 0.81 → 0.98, but the cabin's skirt is warped while the deck is not, so the two lofts'
rings zip at any material boundary — left for the next turn).

## Turn 907 — geometry budget: screen panes keep only the lid's own columns, the cabin six chords

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (72 rebuilt)
- **Verified:** carcheck 83 cars 0 flagged, plan mean 0.9574 (min 0.9048, max 0.9887 — unchanged), `--intersect` 0, `--overlaps` 7 (unchanged), `--doubles` 0, `--doors` clean, `--insides` 0.820 trim / 1 241 paint / 157 see-through, `--slivers` 21 859 → **18 501**, fleet 592 526 → **545 902 tri** / 490 876 → **465 446 vert**

**Problem.** The user: "skup się na optymalizacji geometrii i nadaniu płynniejszego kształtu". The two windscreen / rear
screen panes were the worst-meshed part of a model: `add_screen_glass_panel` took its columns from *every* wall
vertex of *every* row — 14–20 columns per half (the flank's points sit below the lid and mapped onto it only added
clusters a few millimetres apart; and reading each row's own width mapped the same lid point to a different share in
every row), e.g. Minx 013: windscreen 22×14, rear screen 21×20 → 2 746 glass triangles on one car, 84 844 over the
fleet (14 % of the whole budget). The three-box cabin's `CABIN_ARC` (8) also drew eight chords over a tumblehome of
~8 cm of height.

**Fix.** `build_car.py`:
- `add_screen_glass_panel`: the column shares are taken from the **lid's own vertices** (the wall polyline's
  `lid_edge` index onwards — the `LID_STEP_FRACTIONS` points and the edge) at the **widest row** of the pane and
  reused as shares of every row's own width; `thin_shares` (0.020) then merges whatever stays closer than 2 % of the
  half width. A ring without a lid edge (a hand-made section) keeps every point, the `wide` beetle path and the
  split screens are untouched.
- `CABIN_ARC` 8 → 6 (the cabin's rings are the densest part of a three-box body; six chords stay within a fraction
  of a millimetre of the curve — the plan IoU is unchanged).

**Measured.** `--glass` triangles 84 844 → 45 428 (Minx 2 874 → 1 109, Stinger 2 456 → 1 616, Romero 1 906 → 1 514);
fleet **592 526 → 545 902 tri** (−46 624, −7.9 %) and **490 876 → 465 446 vert** (−25 430, −5.2 %); `--slivers`
**21 859 → 18 501** (−3 358 needle triangles — they shaded as noise). Plan IoU 0.9574 unchanged, no new crossing,
overlap or door flag; `--insides` paint cells 1 239 → 1 241 (+2, the thinner panes' edge rows). Sheets of the Minx,
Romero and Schmidt checked in the model viewer: the panes still fill their frames, the split windscreen's pillar is
intact.

## Turn 908 — the bullet tracer in the top-down views too

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `port/3D/frame3d.cpp`, `port/src/particles.cpp`, `docs-3d/README-3D.md`
- **Verified:** hidden runs (bil, 2560×1440, OPENGL, `REG2_3D_TRACERDBG=1`): top-down 3D view — `[tracerdbg] bullet at 46.25 102.00 z 2.06 flown 0 dz 0.000 fore 1.000 len 0.95 angle -0.00 eye 45.5 102.0 9.0`, streak visible in the frame (background-subtracted row profile x 1326..1470 px, centred on the card at 1398); classic 2D view (`REG2_3D_TD2D=1`) — `[tracerdbg] 2d bullet at 46.10 102.00 z 2.06 len 0.95 angle 0.00`; `port_gun_effects = 0` → 0 tracer lines; TPP unchanged (`flown 1 dz 0.025`, z 2.35 → 2.88); storm in the classic 2D `3582` particle quads drawn in 30 `Draw2DLayer` calls

**Problem.** The tracer (turn 806) was drawn only in the behind-the-back view: in the top-down views a shot is the
game's own bullet card, a few texels wide, and from above the flight reads barely at all. The user asked for the same
tracer in the top-down view ("dodać trace kul też w top-down, który robiliśmy dla tpp").

**Fix.** `frame3d.cpp`: `addBillboard` now computes `isShot` once and, in the top-down 3D view (`sTopDown3D`), calls
`EmitTracer(p)` for the shot card — the same streak (texture 8) and spark head (texture 2) the 3D view draws. The
camera there looks straight down, so the flight projects into the map plane whole (foreshorten 1, length 0.95 cells),
and the two quads are passed **flat** (`AddEffect(..., flat = true)`): the flat plane is the camera plane in that
view, and a flat quad is the one the soft-particle fade leaves alone (a billboard 0.06 cells over the road — the
top-down card's own lift, `z += sTopDown3D ? 0.06 : 0.30` — faded to nothing against the street under it). New
`EmitTracer2D` right after `EmitTracer`: the classic 2D frame's tracer (`REG2_3D_TD2D=1`, Android's default top-down)
through the shared particle layer (`PortParticles`), the same two quads, sizes and tints at the bullet's z + 0.06,
angle `atan2f(-dy, dx)` (the flight in the map plane); queued from `HideSprite`'s classic-2D branch. `TracerLength()`,
`kTracerWidth`, `kTracerHead` hoisted beside `EmitTracer` so both views share the numbers. `particles.cpp`
`ScreenCorners`: the quad is turned in the map plane before the scaling (the old code turned the unit corner and then
scaled x by the width and y by the height separately — right for a square quad only, a thin streak at 45° collapsed
into a diamond) and its angle is now the 3D flat quad's own, so one description turns the same way in both views.

**Measured** (hidden runs, bil, 2560×1440, OPENGL, `REG2_3D_TRACERDBG=1`):

| view | what the frame shows |
|---|---|
| top-down 3D (`view 2d`), pistol east | `[tracerdbg] bullet at 46.25 102.00 z 2.06 flown 0 dz 0.000 fore 1.000 len 0.95 angle -0.00 eye 45.5 102.0 9.0`; background-subtracted row profile x 1326..1470 px centred on the card at 1398 (±72 px) — the streak horizontal along the flight |
| top-down 3D, pistol south | `angle -1.57` — the streak vertical (seen above the card, the forward half behind the wall) |
| classic 2D (`REG2_3D_TD2D=1`), east | `[tracerdbg] 2d bullet at 46.10 102.00 z 2.06 len 0.95 angle 0.00`; brightness 101–131 against the 88–93 tile on both sides of the red card |
| `port_gun_effects = 0` | 0 tracer lines — the card alone |
| TPP (regression) | `flown 1 dz 0.025`, z 2.35 → 2.88 on a climbing shot — unchanged |
| classic 2D storm (`REG2_3D_WEATHER=storm`) | rain streaks still draw: `3582` quads in 30 `Draw2DLayer` calls |

## Turn 909 — the one-box interior shell's floor clear of the wheel arch's liner (the last `--overlaps` of the van family)

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_{023,024,025,026,027,059,060,067,068,085,086}.glb`
- **Verified:** carcheck 83 cars 0 flagged, plan mean 0.9574 (min 0.9048), `--intersect` 0, `--overlaps` 7 → **4** (only the wrecks 072 1, 073 1, 074 2 left), `--doors` clean, `--insides` 0.820 trim / 1 241 paint / 157 see-through (unchanged), `--slivers` 18 501 → 18 497, fleet 545 902 tri / 465 446 vert (unchanged)

**Problem.** `car_026` carried three coplanar `car_trim` pairs left over from the t904 interior shells: the one-box
shell's floor cell (its `bottom_at = box_wall_bottom` lifted over the arch) lay on the arch liner's own drum — both
surfaces `car_trim`, 0.3 mm apart over a 6 mm stretch at z −0.214..−0.208 (traced: the floor quad of the side shell
at `build_onebox` line 9888 vs `add_wheels` → the liner drum).

**Fix.** `build_onebox`, the side shell's `bottom_at=lambda z: box_wall_bottom(z) + 0.002` (was the bare
`box_wall_bottom`, the floor then stood 1.8 mm over the body floor). Two millimetres more keeps the floor clear of
the liner drum; the floor is only seen through the doorway and nothing else in the shell moves.

**Measured.** `--overlaps` **7 → 4** (026 3 gone; 072 1, 073 1, 074 2 — the wrecks — left), `--intersect` stays 0,
the 11 box-bodied models rebuilt (023/024/025/026/027/059/060/067/068/085/086) do not move a single other number
(plan 0.9574, `--insides` 0.820, fleet 545 902 tri).

## Turn 910 — micro-stutters: the first sight of a car sprite paid its whole entry in one frame (analysis, livery, sheet), and a flushed log line cost 6.3 ms

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/models3d_draw.hpp`, `port/3D/frame3d.cpp`, `port/src/frame_loop.cpp`, `Source/Game.cpp`, `docs-3d/README-3D.md`
- **Verified:** hidden TPP tour (walk 10 s, turn, walk 6 s, teleport 84.5,243.4, walk 8 s; 2560×1440, OPENGL, 144 Hz): frames over 9 ms **41 → 3** in the walk-only run (2 225 frames, median 6.94 ms) and 7 in the 6 273-frame tour incl. the level load, the teleport and the screenshot; `[paintprof]` 2.4-5.2 → 1.4-3.2 ms (matmap 2.6-4.1 → 1.0-1.4); `[pedlook]` 6.3 ms → 0; clean exit after the API's `quit`

**Problem.** The user reported micro-stutters in play (144 fps, vsync). `REG2_3D_FRAMELOG` + the new per-frame spike lines
(under `REG2_3D_PROF`: `[loop-spike]` from `frame_loop.cpp`, `[gameprof-spike]` from `Game.cpp`) found two kinds of slow
frame, both 10-24 ms against the 6.94 ms refresh: (a) the first time the 3D view **draws a car sprite variant** (a car
model and its paint remap — traffic brings new ones all the time: 38 in a 14 s walk) — `EnsureSpriteEntry` runs
`AnalyzeCarSpritePaint` (2.4-5.2 ms, `BuildCarMaterialMap` 2.6-4.1 of it: ~350k `expf` in its bilateral passes),
`BuildLiveryAnalysis` (1.5-3.5 ms — and on pedestrian/prop sprites, which never read it, 1.5-3.5 ms of nothing) and the
strips, in the 2D sprite draw (the `map` phase of `Game::Draw`); the same frame's models pass adds the sheet's first
`BuildCarSheet` (1-2 ms at 2x, 4-6 ms at 4x); (b) `LogLine`'s `fputs` + `fflush` to `reG2-3d.log` on this checkout's NTFS
disk: **6.3 ms** per flushed line, and the new-ped-look line lands in the frame that draws the body first (`[pedlook]`
6.30 ms = `[pedlook3] logline 6.30 ms`, insert 0.00).

**Fix.** `models3d_draw.cpp`: `BuildSpriteEntry` factored out of `EnsureSpriteEntry` (pure: pixels → rect, analysis,
strips, livery); a prepare thread (`PrepareWorkerMain`, queue of pixel copies — the game's sprite loader stays on the
main thread) builds the entry, `EnsureSpriteEntry` takes it (`TakePrepared`, including the billboard→car-plan upgrade
path) or builds on the spot as before; the sweep `PrepareCarSprites` in `frame3d.cpp` (`PresentTpp`, before `BakeWorld`)
queues the car pool's sprites; `ResetLevel` clears queued/prepared entries by generation; `BuildLiveryAnalysis` only for
`carPaint`; `BuildCarMaterialMap`'s bilateral colour weight is `CarBilateralWeightLut()` (the same `expf` by the integer
squared distance of two 8-bit colours). `frame3d.cpp`: `LogLine` queues the formatted line for a writer thread (stderr
unchanged; thread and state joined/leaked at exit — a detached thread still touching destroyed statics hung `quit`).
`frame_loop.cpp` / `Game.cpp`: the per-frame spike lines under `REG2_3D_PROF`.

**Measured.** Walk-only 14 s (2 225 frames): frames > 9 ms 41 → **3** (level load + 2 first car-sheet builds); the full
tour incl. teleport (6 273 frames): 7 (level load, 3 small, the teleport's new district 34+12 ms, the screenshot's
249 ms). Paint analysis 2.4-5.2 → 1.4-3.2 ms (`kmeans 0.2-0.3, matmap 1.0-1.4, class+roof 0.15, parts 0.1-0.3, shade
0.2-0.4`); the prepare thread does ~2.5 ms per car (87 entries in 14 s), the pool's cars finish during the level bake.
Ped look line no longer in the frame. Not fixed in this turn: a car's **first sheet build at tier 4** (4-6 ms, e.g. a
new colour appearing close, or a teleport) — prebuilding the sheets in the prepare thread was tried and reverted (14 ms
of sheet builds per car stalled the worker: 47 → 52 spikes). A/B: screenshot at 2560×1440 renders the scene unchanged.

## Turn 911 — modern default pad map and redrawn pad pictures: the left stick moves, the d-pad is the weapon wheel / camera view / weapons and radio

- **Date:** 2026-12-26
- **Area:** input
- **Files:** `port/compat/src/pad.cpp`, `port/compat/src/port_platform.hpp`, `port/src/menu.cpp`, `port/src/pad_layout.cpp`, `port/src/pad_layout.hpp`, `port/src/touch_controls.cpp`, `port/renderer/gbh_api.cpp`, `port/resources/pad_pics.py`, `port/resources/pad_xbox.{svg,png}`, `port/resources/pad_playstation.{svg,png}`, `port/resources/pad_nintendo.{svg,png}`, `port/resources/CREDITS-pads.md`, `docs-3d/README-3D.md`
- **Verified:** `tools/build3d.sh --target gta2` green; hidden 2560×1440 runs, GAMEPAD LAYOUT screenshots for XBOX / PLAYSTATION / NINTENDO, ON FOOT and IN A CAR (picture 272×174 at y 140 in 112..342, label columns 154 / 124 wide); KEYBINDINGS shows STICK UP/DOWN/LEFT/RIGHT and D-PAD LEFT/RIGHT/UP/DOWN; virtual pad d-pad up opened the wheel (`[wheel] open`, 2 pieces with a pistol), d-pad down toggled the view both ways (`[render3d] view: top-down (sprites)` → `behind the back (3D)`), left stick read `move 1.00 0.00 axis 32767` / `[ped] mx 1.00 my 0.00 moving 1` (temporary debug prints removed)

**Problem.** The user: "wygeneruj mi lepsze grafiki pada w ustawieniach, zdejmij ruch z urzyrzaka i przypisz nowe funke jak koło wyboru broni, radia itd. ustaw domyślne ustawienia pada aby były jak najbardziej współczesne i standardowe dla takich gier." The GAMEPAD LAYOUT page drew a flat procedural pad, and the default pad map was the original's: the d-pad moved the character (FORWARD / BACKWARD / LEFT / RIGHT on the d-pad's codes, which also read the left stick), ATTACK on A, HORN OR TAUNT and PUNCH on X, PREVIOUS WEAPON + WEAPON WHEEL on LB, NEXT WEAPON on RB, SPRINT on L3, NEXT STATION + RADIO DIAL on L3, CAMERA VIEW on R3.

**Fix.** `port/compat/src/pad.cpp` + `port/compat/src/port_platform.hpp`:
- **New left-stick binding codes** `kStickLeft..kStickDown` (228..231): the d-pad's codes 224..227 now read only the d-pad buttons and the stick's codes only its axes (with `StickDeadZone()`), so the d-pad can carry other controls while the stick moves. `CarPadDown`, `CarAnalog`/`sCarForward`/`sCarBackward`/`sCarSteer`, `port_TwinStickInput` and `port_MoveStickDeflected` follow the new codes (the car's pedals and steering accept the stick's up/down and x; the d-pad steers only if a movement control is rebound to it). Menu navigation (`MenuDir` in `port_AddPadMenuKeys` and the pause directions) accepts the d-pad and the left stick.
- **Modern default map** (`kDefaultPad`): left stick = FORWARD/BACKWARD/LEFT/RIGHT; d-pad up = WEAPON WHEEL (hold), down = CAMERA VIEW, left/right = PREVIOUS/NEXT WEAPON on foot and PREVIOUS/NEXT STATION in a car (NEXT STATION held = RADIO DIAL); RT = ATTACK (GAS), LT = AIM (BRAKE), A = SPRINT, B = HORN OR TAUNT (PUNCH shares it), X = JUMP OR BRAKE, Y = ENTER OR EXIT, RB = LOOK AROUND, R3 = LOOK FURTHER, Back = SCORES, Start = MENU; L3 and LB free. The pad layer keeps the two d-pad sets apart (weapons' key back in a vehicle unless the wheel is open, stations' key back on foot and while the wheel is up); the roof gun's RB fire is no longer tied to NEXT WEAPON's button. `menu.cpp`'s `PadName` shows **STICK UP/DOWN/LEFT/RIGHT** and **D-PAD UP/DOWN/LEFT/RIGHT**.
- **Touch controls** follow the same map: attack RT, jump X, prev/next the d-pad's left/right, car fire RB, horn B; CLASSIC's pointing stick feeds the left stick axes.
`port/src/pad_layout.cpp` + `port/resources/pad_pics.py`: the three pad pictures are generated modern vector drawings (shaded bodies with rims and grips, glossy buttons in each pad's colours / PlayStation symbols, dished sticks, d-pads, shoulders, guide buttons, soft shadow), rendered to 1000-wide PNGs and embedded again in slots 13..15. The layout has four d-pad direction anchors (each reading its own binding) plus stick anchors; labels are drawn at 0.78 of the menu text size so the picture fits the wider label set. README's GAMEPAD LAYOUT, SPRINT, WEAPON WHEEL, PUNCH and RADIO sections updated.

**Measured.** Layout at 2560×1440 (PLAYSTATION and XBOX, ON FOOT and IN A CAR): left column AIM / MOVE / SCORES / WEAPON WHEEL / PREVIOUS WEAPON / NEXT WEAPON / CAMERA VIEW (car: BRAKE / STEER / SCORES / WEAPON WHEEL / PREVIOUS STATION / RADIO DIAL / CAMERA VIEW); right column ATTACK / LOOK AROUND / ENTER OR EXIT / TAUNT / JUMP / SPRINT / MENU / AIM / LOOK FURTHER (car: GAS / ENTER OR EXIT / HORN / HANDBRAKE / MENU / CAMERA / LOOK FURTHER); picture 272×174 in 112..342 (was clamped to 140 wide with the old full-size labels), label columns 154 / 124 wide. Virtual pad hidden runs: `pad.dpup` opened the weapon wheel (`[wheel] open: driving 0, foot set 0, 2 pieces, sel 1`, pistol), `pad.dpdown` toggled 2D ↔ 3D in the log, `pad.a` entered pad mode and `pad.leftx=1` reached `port_TwinStickInput` as `move 1.00 0.00 axis 32767` and `PedControls` as `mx 1.00 my 0.00 moving 1`; KEYBINDINGS showed the STICK / D-PAD names.

## Turn 912 — the car sheet's first sight (4-6.5 ms at 4x) and a far shadow redrawn 5×/s by the day clock

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/models3d_draw.hpp`, `port/3D/frame3d.cpp`, `port/3D/vk3d.cpp`, `docs-3d/README-3D.md`
- **Verified:** hidden TPP, 2560×1440, 144 Hz. OpenGL: frames > 7.5 ms in 35 s **2 of 4 896** (median 6.94, present median 2.22, p95 3.06, > 6 ms: 3); before the turn (with t910's entry prepare only, 72 s) models > 2.5 ms 2, present > 6.3 ms 8, period > 7.5 ms 7. Vulkan (`REG2_3D_VULKAN=1`, the user's `port_3d_renderer = 1`): frames > 7.5 ms **675 of 12 188 (8.0/s) → 46 of 7 219 (0.9/s)**, > 9 ms 56 → 4, present median 5.43 → 4.75, p95 6.80 → 6.08. Sheet builds 26 sync in 32 s (13 at 4x, 4.0-6.5 ms) → 2 sync (both 2x, 1.2/1.8 ms) and 32 taken from the worker (upload 0.17-0.54 ms).

**Problem.** The user reported the micro-stutters still there after t910. Hidden runs with `REG2_3D_FRAMELOG=1 REG2_3D_PROF=1` on both renderers showed two things left. (a) The sprite entry was prepared off the frame, but the **car sheet** built from it (`CarSheetTexture` → `UploadCarSheet` → `BuildCarSheet`: a Lanczos resample of the whole sprite, 0.8-2.3 ms at 2x, 3-6.5 ms at 4x) still ran in the models pass on the first frame a car was drawn close: 13 sheets at 4x (4.0-6.5 ms) in 35 s, models pass 5.2-7.5 ms, frame over 6.94 ms → a dropped refresh for every new car colour the traffic brings. (b) The far shadow cascade redrew **~5.5 times a second while standing still** (`[far]` 167 redraws in 30 s, `sunmoved 1`, box unchanged): the day clock moves the sun 0.5°/s and the cascade was keyed on a 0.002 drift, so every ~0.2 s the whole 8192² far map was redrawn — world 0.3-0.5 + models 1.8-2.3 ms on the capture (OpenGL present 2.6 → 5.9-8 ms), and in the Vulkan path the same redraw took compose 4.4 → 7.4-7.7 ms. Vulkan's own baseline is close to the budget (median period 6.53-6.59 ms, present 5.4), so those redraws were most of the late frames: 8.0 frames > 7.5 ms per second.

**Fix.** `models3d_draw.cpp`: `PreparedSheet` (the sheet's pixels, layout and scale) built by the prepare worker right after the entry from the car's plan size and model top; stored in a map keyed by the sprite beside the prepared entry (bounded to 48 keys, oldest dropped, cleared with the entry on a carPaint mismatch and on `ResetLevel`); `TakePreparedSheet` in `UploadCarSheet` takes the finished pixels for the layout and scale the draw asks for and only uploads them. `frame3d.cpp` `PrepareCarSprites` passes `ReadCarPlan(pCar)` and the model's top (capped at the plan width, as the models pass does). `models3d_draw.hpp`: `RequestPrepare(..., planW, planH, sheetTop)`. Far shadow: `farSunMoved` (GL, `frame3d.cpp`) and the Vulkan shot cache's `farSunDrifted` (`vk3d.cpp`, `mFarDrawnNs`) now require **500 ms since the last far draw** for a sun-only change (a drift over 0.05 or any box/extent/world change still goes at once): ~5 redraws/s → 2/s standing still. `REG2_3D_CARSHEETDBG=1` marks a taken sheet `(prepared)` and prints the layout.

**Measured.** OpenGL, 35 s idle + walk: 2 frames > 7.5 ms of 4 896 (was 7 of 10 331 with the prebuild only, 198 of 25 092 before t910); present p95 2.6 → 3.06 (median 2.22). Sheet builds: 26 sync → 2 sync, 32 prepared (upload 0.17-0.54 ms). Vulkan, 50 s incl. a 12 s walk: 46 frames > 7.5 ms (0.9/s) and 4 > 9 ms (was 675 and 56 in 85 s); present median 4.75, p95 6.08. Remaining late frames are the Vulkan `compose` (the Vulkan frame render, 4.2-5.0 ms a frame at 1440p) sitting near the 6.94 ms refresh all by itself.

## Turn 913 — Vulkan frame is CPU+GPU serialized at the 144 Hz budget; the near cascade's 8192² map is the one GPU pass to halve

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `port/3D/pass3d.cpp`, `docs-3d/README-3D.md`
- **Verified:** Vulkan hidden TPP 2560×1440, 20 s walk after the load: `REG2_3D_NEARSHADOWSIZE` 8192 → 4096: present median 5.39 → 5.14 ms, p90 6.37 → 6.07, p95 6.79 → 6.44, frames over the 6.94 ms budget (present > 6.64) **8.86/s → 3.86–5.40/s** (two 4096 runs); 2048: 5.00 / p95 6.58 / 6.21 per s. OpenGL after: present median 2.48, p95 3.50, 0 frames over 6.64 in 35 s. Screenshots at 8192 and 4096 at the same fixed camera: 1:1 crops the same.

**Problem.** The user asked for a smooth, stable frame. The last two turns left the Vulkan path (the user's `port_3d_renderer = 1`) at 5.0–6.8 ms a frame against the 144 Hz budget (6.94 ms). `REG2_3D_VULKANFRAMEDBG=1 REG2_3D_VKGPU=1` on a walking run puts the frame together: the Vulkan shot is build 0.4–0.6 + record 0.3–0.5 + **GPU wait 3.5–4.3 ms** (the CPU blocks on `vkQueueWaitIdle` inside the frame), and the GL caster walks around it add near shadow 0.5–0.65 + models 0.3 ms — CPU ~2 ms and GPU ~3.6 ms run back to back, not in parallel. GPU stages (median): shadow 1.24–1.30, sky+world 1.47–1.84, models 0.24–0.30, post 0.25–0.32, copy 0.07 ms. The shadow stage is the near cascade: the 8192² map (0.78 cm a texel) redrawn every frame — 38 % of the GPU frame. Measured while walking: **8.9 frames/s over budget**, each one a dropped refresh at vsync.

**Fix.** `pass3d.cpp` `NearShadowSize()`: desktop default 8192 → **4096** (1.56 cm a texel; desktop only — Android stays 512 and `REG2_3D_NEARSHADOWSIZE=8192` restores the old map). The near cascade's GPU pass halves. Tried and rejected: throttling the near redraw (`REG2_3D_VKNEARLAG`, caster-only change waits 10 ms, sun-drift key as the far map has): the uneven GPU work makes the tail worse — walking 9.3 → 10.4 frames/s over budget, idle 4.7 → 10.4 — reverted.

**Measured.** Near shadow size 8192 → 4096: over-budget frames 8.86/s → 3.9–5.4/s, present p95 6.79 → 6.44 ms, median 5.39 → 5.14; 2048 is no better (6.2/s, the rest of the frame is unchanged). The remaining over-budget frames are `compose` (the Vulkan shot + GPU wait) with nothing else to blame — the frame cannot get well under the budget while CPU and GPU run serially; the next lever is overlapping them (a GPU-side fence from the Vulkan submission to the GL composite instead of the CPU wait, or the composite one frame behind).

## Turn 914 — the Vulkan frame is pipelined: the shot is submitted without waiting and the next frame composites it

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `port/3D/vk3d.cpp`, `port/3D/vk3d.hpp`, `port/3D/pass3d.cpp`, `port/3D/frame3d.cpp`, `docs-3d/README-3D.md`
- **Verified:** Vulkan hidden TPP 2560×1440, 20 s walk after load, same build, `REG2_3D_VKPIPELINE=0` vs default: present median **5.20 → 1.92 ms**, p90 6.28 → 2.65, p95 6.94 → 3.24, p99 8.27 → 6.72; frames over the 6.94 ms budget **10.31/s → 1.48/s**; frame period median 6.04 → 6.94, p95 7.46 → 7.04. Composite wait (`post`) median 0.01, p95 0.37, p99 3.59 ms. Screenshot of the pipelined TPP frame correct; 2D → TPP view switch correct; OpenGL renderer present median 3.08 ms, 0.44/s over; Vulkan readback fallback (`REG2_3D_VKSHARED=0`) still runs (its own ~6.9 ms present, unchanged).

**Problem.** Turn 913 left the Vulkan frame CPU+GPU serialised: `WorldShotBody` submitted the picture and then blocked on `vkQueueWaitIdle` (3.5–4.3 ms) inside the frame, so the CPU did nothing while the GPU rendered and the frame ran 5.2–6.9 ms against 6.94 ms — 10 frames/s over the budget while walking.

**Fix.** The picture shot is submitted and **not** waited: `pass3d.cpp` `RenderFullFrame` sets `vk.mDeferWait` for the shared-frame shot (the existing deferred-shot machinery of turn 479, which lets the reflection shot defer to the colour shot's wait), `vk3d.cpp` `WorldShotBody` accepts a deferred shared shot (`!pPixels || wantShared`), and `CompositeVulkanFrame` (now called at the start of `PresentTpp`, before the capture passes — `frame3d.cpp`) waits for that submission first (`PortVk3D::WaitDeferredShot` → `FlushDeferredWait`) and draws the previous frame's picture. The upload staging release and the world cache's CPU-copy drop move into `ReleaseAfterShotWait`, run by whoever waited. A picture older than 200 ms (a view switch, a loading screen) is dropped instead of flashed. `REG2_3D_VKPIPELINE=0` is the A/B switch back to the same-frame wait.

**Measured.** present p95 6.94 → 3.24 ms, over-budget frames 10.3 → 1.5 per second, the wait free in 96 % of frames (median 0.01 ms); the rest are bursts that follow a heavy GPU frame (e.g. a 12.6 ms models-pass transient, then 4–5 ms waits for four frames). GL path and Vulkan readback fallback unaffected.

## Turn 915 — the models knowledge base gets an operating manual: the 5-file `ai-car-manual/` and `audit_car_models.py --where`

- **Date:** 2026-12-26
- **Area:** docs
- **Files:** `docs-3d/models-kb/ai-car-manual/{00-contracts-and-axes,01-spec-and-profiles,02-builder-api-and-bodystate,03-geometry-invariants,04-build-audit-playbook}.md`, `docs-3d/models-kb/{README,01-pipeline-overview,02-cars-pipeline-and-spec,03-car-builder,04-car-rules-and-pitfalls,05-car-state-and-open-items,09-textures-materials-livery,10-running-debugging,11-external-reviews,12-glossary-and-history}.md`, `tools/audit/audit_car_models.py`, `tools/models/blender/test_build_car.py`
- **Verified:** `carcheck.py --all` 83 cars 0 flagged, plan mean 0.9574 (min 0.9048 SWAT Van, max 0.9887 Eddy); `--intersect` 0; `--overlaps` 4 (072 1, 073 1, 074 2) with `--where` positions; `--slivers` 18 497; `--doubles` 0; `--doors` clean; `--insides` 0.820 trim / 1 241 paint cells / 157 see-through / 25 of 165 doors ≥ 0.95; `test_build_car.py`: **41 checks, 40 ok** + the one expected `mesh: non-manifold edges N` on both the default Wellard (N 12) and `car_spec_013` (N 12), 033 N 20, 006 N 32 (before the turn the helper check `straight_side: the cabin span is flattened` failed on every non-pontoon spec: 38 ok); inventory 148 models / 745 683 tris (cars 83 / 545 902, peds 3 / 150 387, weapons 11 / 14 920, objects 46 / 29 976, vegetation 5 / 4 498); a rebuild of `car_000.glb` leaves `git status assets/models/cars` empty

**Problem.** The user pasted a critical review of the models knowledge base (`docs-3d/models-kb/`, t886): it reads like a human chronicle rather than something an agent can execute deterministically — it lacks the hard contracts (axes, units, the single-mesh rule, the material names), the typed spec schema with a real excerpt, the builder API with line numbers and the `BODY` state contract, the exact `fit_sprite_bounds` algebra, the invariant rules written as rule → why → fix, and a build/audit playbook with diagnostics. Checked against the code, most of the review holds (the `arc`/`coherent` band fields exist, `--insides` exists, `tub_edge_half` is a local helper, `bpy.ops` is used only for the factory reset / select / gltf export, `REG2_BUILD_SKIP` carries fixed tokens), a few points are off (the "keep 0.95/0.92" is 95 %/92 % of the **half** extent, not an edge margin). While measuring the review's gate, `test_build_car.py` turned out to have a spec-dependent helper check: `straight_side: the cabin span is flattened` passes only on a spec whose `shape.body` is a named 1940s body or `kind == "limo"` (uncapped flatten), so on `car_spec_013` it was failing (the function lifts at most `STRAIGHT_SIDE_MAX_LIFT * cell_x` since t677).

**Fix.** New `docs-3d/models-kb/ai-car-manual/` (5 files, 1 050 lines): `00` — eight hard rules, the coordinate cheat-sheet (model/Blender/glTF/spec rows/raw rows, pixel↔cell formulas, the left-right sign trap cars +x vs peds `.L`), the single-mesh contract, materials, door metadata, the UV contract with `uv_role` 0/1/2/3; `01` — the typed `car_spec_NNN.json` schema (units fixed: `table` and `door_px` are px from the car's centre, positive towards the front), a real verified excerpt of `car_spec_013.json` with the `arc`/`coherent` band fields, `vehicle_types.py`, regeneration commands with the overwrite warning; `02` — the `build_car.py` pipeline line map (1–12 502), mesh layers and the override contexts, every primitive/section/loft/wall-reader signature, the wall-reader wrong-vs-right snippet (`tub_edge_half`), the full `BODY` table (type, setter, reader), the `bake_plan_uv` rule, the `fit_sprite_bounds` algebra with the min-step rule (0.0003 / kk, kk 0.41–0.56), the `skipped()` tokens, `check_wheels`/`weld_body`/`check_mesh`/`unify_paint_normals`; `03` — the invariants as rule → why → fix (chords, outline density and the straight flank, proud details after the fit, no crossings, glass, doors and `--insides`, wheels/arches, the 1940s wing, normals, UV, the rejected list); `04` — the playbook (build one car with the summary fields explained, the fleet loop, the determinism check, the gate sequence with today's baseline, the inventory script, `--where`, a diagnostic tree per failure, the modelsheet checklist, the journal rules). `audit_car_models.py --where` (new, usable with `--slivers`/`--doubles`/`--overlaps`/`--intersect`) prints up to 12 hit centroids per model (`    car_paint          (+0.269 +0.204 +0.255)`, model axes — verified: `car_lamp` z −0.237 vs `car_lamp_rear` +0.414); the plain output is unchanged. `test_build_car.py` isolates the flank-rule helper checks from the loaded spec and adds `straight_side: a plain car's lift is capped`. The KB files got the corrections the review asked for: `04` `CABIN_ARC` 8 → 6, line count 12 337 → 12 502 in `01`/`03`/`11`, `05` gate with `--insides`, `--where`, the determinism check and the 40-ok verdict, `09` a car-UV contract summary, `10` the new audit modes and the `REG2_BUILD_SKIP` token list, `11`/`12` "background / archival only" banners, `README` the manual row and the t914 inventory, links from `02`–`05` to the manual.

**Measured.** docs-3d/models-kb 13 files / 2 537 lines → 18 files / 3 639 lines (manual 1 050); 0 broken internal links; `--where` on `--overlaps` prints 4 pairs with positions (072/073/074), on `--slivers --only car_013` 122 paint + 50 trim + 35 glass; gate numbers unchanged against the t909 baseline (83/0, 0 crossings, 4 overlaps, 18 497 slivers, 0 doubles, doors clean, 0.820 trim); `test_build_car.py` 40 ok / 1 expected FAIL on both specs (was 38 ok / 2 FAILED on 013).

## Turn 916 — the 2D ↔ 3D view change's veil is pure blur: the warm light burst, the fringe and the vignette are gone

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `port/renderer/gl_renderer.cpp`, `port/3D/frame3d.cpp`, `port/3D/frame3d.hpp`, `docs-3d/README-3D.md`
- **Verified:** hidden `bil` run, TPP, 2560×1440, `GTA2GL_CAPTURE` stills of one spot (52,100) and a dive/climb capture: `REG2_3D_VEIL=1` vs `REG2_3D_VEIL=0` centre-crop mean RGB (−4.65, −5.87, −7.01) — blur mixing only, warm cast (R−B) −8.47 → −6.12 of 255; `REG2_3D_BLUR=1` delta (−0.10, −0.15, −0.30); the dive f900..f944 and climb f1500..f1565 blur/veil curves unchanged (dive blur peak 0.9992 at f919, climb blur peak 1.0000 at f1540, veil 0.9846 on the first 2D frame f1565); `tools/build3d.sh` clean.

**Problem.** The user: "nie chcę tego żółtawego filtra tylko rozmycia i blur" — the view change still read as a yellow filter. `kVeilFS` (turn 468, softened in 513) still lifted every veil frame towards warm white: a glow `vec3(1.0, 0.93, 0.80) * burst * 0.22 * exp(-r * 2.6)` and a wash `mix(col, vec3(1.0, 0.97, 0.90), burst * 0.26)` with `burst = uVeil²`, plus a chromatic fringe and a lens vignette on top of the two blurs.

**Fix.** `port/renderer/gl_renderer.cpp` `kVeilFS`: the two blurs stay — the `uVeil` radial zoom blur toward the centre (8 taps + the pixel) and the `uVeilBlur` 12-tap golden-angle disc defocus — and the burst, the wash, the fringe and the vignette are removed; `Veil()` only averages samples of the frame now, so it cannot change the picture's colour. Comments in `gl_renderer.cpp` / `frame3d.cpp` / `frame3d.hpp` and the README veil paragraph say pure blur; uniforms, `REG2_3D_VEIL` / `REG2_3D_BLUR` still overrides and `[veildbg]` are unchanged.

**Measured.** Stills at (52,100) TPP: plain frame centre mean R 98.34 G 103.83 B 106.82; `REG2_3D_VEIL=1` R 93.69 G 97.96 B 99.81 (the zoom blur averaging sky and buildings, no tint), `REG2_3D_BLUR=1` R 98.24 G 103.68 B 106.52, `VEIL=1 BLUR=1` R 99.42 G 105.06 B 108.14 (R−B −8.72 vs −8.47 plain). Dive/climb frames captured at 52,100: neutral grey radial blur through the sprite → model stagger, no colour cast.

## Turn 917 — the pad pictures as one flat Xbox-outlined diagram with per-pad markings, and the PlayStation left-stick / d-pad swap

- **Date:** 2026-12-26
- **Area:** input
- **Files:** `port/resources/pad_pics.py`, `port/resources/pad_xbox.{svg,png}`, `port/resources/pad_playstation.{svg,png}`, `port/resources/pad_nintendo.{svg,png}`, `port/resources/CREDITS-pads.md`, `port/src/pad_layout.cpp`, `port/src/pad_layout.hpp`, `docs-3d/README-3D.md` (+ the `reG2-3D` marker comments on the t911 hunks of `port/compat/src/pad.cpp`, `port/compat/src/port_platform.hpp`, `port/src/menu.cpp`, `port/src/touch_controls.cpp`)
- **Verified:** `tools/build3d.sh --target gta2` green; hidden 2560×1440 runs, GAMEPAD LAYOUT screenshots XBOX / PLAYSTATION / NINTENDO, ON FOOT and IN A CAR; `[padlayout] kind playstation in car 0 picture 264x230 at 188,112 in 112..342, labels 154 124 wide`, `kind playstation in car 1 … labels 149 124 wide`; on the PlayStation page MOVE lands on the low-left stick and WEAPON WHEEL / PREVIOUS WEAPON / NEXT WEAPON / CAMERA VIEW on the high-left d-pad

**Problem.** The user on the t911 shaded drawings: "okropne są te grafiki pada, zobacz w necie jak wyglądają pady zamiast zgadywać, i bardziej chce diagram niż całą grafikę", then on the first per-pad diagram rewrite: "chujowe te pady, zostaw sam xboxowy, tylko zoinaczenia przyciskóœ zmieniaj", and last: "w playstation zamień gałkę i d-pad miejscami".

**Fix.** Looked the real pads up first (the Xbox Wireless Controller, DualSense and Switch Pro Controller front views and the hardwaretester.com gamepad-tester diagram, which gave the Xbox outline path) and redrew `pad_pics.py` as a diagram generator in a 100 × 87 design box:
- **One diagram for all three styles**: the Xbox front view — flat top, rounded shoulders, two grips, shallow centre edge; left stick high-left (25.2, 36.4), d-pad low-left (37.5, 54.5, reach 6.5), face diamond high-right (75.1, 36.4, offset 4.7), right stick low (63.4, 54.5), guide ring top-centre, Back/Start beside it, LT/RT pills above the LB/RB capsules. Thin light outline (`#DCE3EC`, 0.8 design units) on a transparent background, a faint body tint, dark wells, plain circles for the sticks and buttons — no gradients, gloss or shadows.
- **Only the markings change** (`MARKINGS` in the generator): Xbox letters coloured (A green, B red, X blue, Y yellow) with LT/LB/RB/RT; PlayStation coloured shapes (cross / circle / triangle / square) with L2/L1/R1/R2 and the create / options icons; Switch white letters in the Switch order (B, A, Y, X) with ZL/L/R/ZR and minus / plus. Shoulder names are printed inside the pills (upper half) and capsules (middle).
- **PlayStation swaps the two left controls** (`swap_left`): its d-pad is drawn at the high-left spot (25.2, 36.4) and its left stick at the low-left spot (37.5, 54.5); the other two pictures keep the Xbox positions.
- `pad_layout.cpp`: the per-pad `PadSpec` table is gone — one set of geometry constants and `AnchorPoint AnchorAt(s32 kind, s32 anchor)`, which for `kPadPlayStation` swaps the `kLStick` / `kL3` anchors with the d-pad's four, so the labels follow the swapped controls. Anchors moved off the markings onto rims and edges: face buttons on the rim at 2.65 from the centre, Back/Start 2.4 below, shoulder pill at 76 % of its height, capsule at its bottom edge, anchor dot half-height 1.6 px. `kLabelScale` 0.78, the picture 264 × 230 of the page's 640 × 480 canvas, label step min(18, (area − 10) / (n − 1)).
- `reG2-3D` marker comments added on the remaining t911 hunks (upstream ledger: only the 8 pre-existing unmarked hunks left, none from these turns' files).

**Measured.** Layout at 2560×1440: picture 264×230 at (188, 112) in 112..342; label columns 154/124 (on foot) and 149/124 (in car). PlayStation ON FOOT: AIM (L2) / WEAPON WHEEL (d-pad up) / PREVIOUS WEAPON (d-pad left) / NEXT WEAPON (d-pad right) / CAMERA VIEW (d-pad down) / SCORES (create) / MOVE (left stick, the low-left one) and ATTACK (R2) / LOOK AROUND (R1) / ENTER OR EXIT (triangle) / TAUNT (circle) / JUMP (cross) / MENU (options) / SPRINT (square) / AIM (right stick) / LOOK FURTHER (R3); IN A CAR: BRAKE (L2) / WEAPON WHEEL / PREVIOUS STATION / RADIO DIAL / CAMERA VIEW / MOVE (STEER) on the left, GAS (R2) / HORN / HANDBRAKE / CAMERA / LOOK FURTHER on the right.

## Turn 919 — the sprite ↔ model defocus is nearly twice as wide: kVeilBlurHeight 0.016 → 0.030 with 24 taps and a per-pixel rotation

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `port/renderer/gl_renderer.cpp`, `docs-3d/README-3D.md`
- **Verified:** hidden `bil` TPP 2560×1440 stills at (52,100) `GTA2GL_CAPTURE`, `REG2_3D_BLUR=1`: gradient energy 2.02 (0.40 of plain) → 1.74 (0.35); the fixed pattern read as a lattice at the wide radius, the per-pixel rotation removes it (fine-grain std over the sky 1.71 → 1.97 against 7.44 plain); dive capture f900..f944 and `REG2_3D_FRAMELOG` no-capture run: blur window (f903..f927) present median 0.37 ms (idle before 0.74 ms); `tools/build3d.sh` clean.

**Problem.** The user: "zrób proszę większy blur podczas podmiany spriteów i modeli" — the defocus that peaks on the sprite card → model gap (turn 513) had a peak radius of only 0.016 of the screen height (~23 px at 1440p).

**Fix.** `port/renderer/gl_renderer.cpp`: `kVeilBlurHeight` 0.016 → **0.030** (~43 px at 1440p); `kVeilFS` disc blur 12 → 24 taps (`sqrt(fi / 24.0)`, sum / 25), and each pixel turns the golden-angle pattern by its own rotation (`fract(sin(dot(gl_FragCoord.xy, …))) * 2π`): at the wider radius a fixed 12- or even 40-point pattern showed as a crosshatch on walls and lettering. Everything else (the bell `kSwapBlurCentre` 0.335 / `kBlurSpan` 0.25, the veil, the sprite/model stagger) is unchanged.

**Measured.** Still at (52,100), `REG2_3D_BLUR=1` vs `REG2_3D_BLUR=0` on the same frame: high-pass texture energy 2.02 → 1.74 of the plain 5.00; the fixed 40-tap pattern at the wide radius still showed the lattice, the 24-tap rotated one does not; `REG2_3D_FRAMELOG` (no capture): present median during the blur window 0.37 ms vs 0.74 ms idle before; dive log unchanged (blur peak 0.9996 at f918, veil 0.557 on the gap frame).

## Turn 920 — the pad's left stick no longer changes the radio station; the weather cycle runs three times faster; three synchronized cloud decks; a smoother day curve

- **Date:** 2026-12-26
- **Area:** input
- **Files:** `port/compat/src/pad.cpp`, `port/src/weather.cpp`, `port/src/day_night.cpp`, `port/3D/shader/sky.frag.glsl`, `docs-3d/README-3D.md`
- **Verified:** `REG2_3D_PADDBG=1` in a car (`REG2_3D_TESTNEWCAR="45.5,102,0"`, `GTA2_INPUT="2600:pad.leftx=-1:900"`): before the fix `[paddbg] control 2 down (pad code 228, key 203)` **and** `[paddbg] control 13 down (pad code 224, key 59)` (DIK_F1), after it only control 2; `REG2_3D_WEATHERDBG=1` run: `clear` held 96 s, blend 19 s, `partly cloudy` held 73 s, blend 19 s, `overcast` reached at 209 s (holds 69 s, 74 s, 93 s in the other run; blends 17–21 s) against 35–300 s holds and 20–110 s blends; `REG2_3D_SUNDBG=1` dump: largest daylight step per half hour 0.344 → **0.290**, steepest slope 0.0125 → **0.0104** per game minute, day 0.035 at 5:00 / 0.210 at 5:30 / 0.500 at 6:00 / 0.790 at 6:30 / 0.965 at 7:00 / 1.000 at 7:30; sky A/B at the same camera, preset and step (the two extra decks gated off vs on): partly cloudy sky-band mean |diff| 0.89/255, storm 5.51/255 with 126 800 of 1 024 000 sky-band pixels changed > 8; `tools/build3d.sh --target gta2` green, Vulkan sky shader compiles from the same text

**Problem.** Four things from the user: "coś mi ciągle przełącza stacje radiowe, chociaż nie klikam krzyżaka" (the radio station changes while steering with the pad), "zrób ładniejsze przejścia między porami dnia i pogodami", "popraw cykl pogodowy, mam wrażenie że zmienia się za wolno albo w ogóle", "dodaj więcej warstw chmur, żeby efekt był głębszy, ale muszą być między sobą zsynchronizowane".

**Fix.** **Pad.** `CarPadDown` (`port/compat/src/pad.cpp`) returned the left stick's x for *any* control that carried a d-pad code, so since the t911 modern default map — PREVIOUS / NEXT STATION on the d-pad (13, 14, `kPadLeft` / `kPadRight`) — steering left pressed control 13 → `Press(13)` → DIK_F1 → `PortPauseMenu::HandleKey` → `CycleRadioStation(0)`. The stick's x now only belongs to the steering controls 2 and 3; every other control reads its own d-pad button as before. New `REG2_3D_PADDBG=1` prints every press with its control, pad code and key (`[paddbg] …`) — this is what named the stray press. **Weather cycle.** `weather.cpp`: the holds in `kStages` are about a third (clear 45–150 s, partly 30–100, overcast 30–100, drizzle 25–70, light rain 22–65, rain 22–75, storm 18–50, fog 35–110; were 90–300 / 60–240 / 60–240 / 60–180 / 40–120 / 40–150 / 35–100 / 60–240), `WetFatigue` follows the shorter wet stages (45 + 90 s instead of 90 + 150), `BeginChange` blends over 10–48 s (`8 + 24·distance + 6·random`, was 20–110 s), the WEATHER-off fade to clear 10–40 s (was 18–80 s), and the blend weight is `0.30·u + 0.70·u²(3 − 2u)` so a change moves from its first second instead of sitting still through a pure smoothstep's flat start. **Day curve.** `day_night.cpp`: `DaylightAtHour` uses a quintic smootherstep (zero slope and curvature at both ends) and a half-hour wider window each side — dawn 4.5–7.5, dusk 17.5–20.5 (was cubic smoothstep 5–7 / 18–20) — which every 3D value follows through `Daylight()` / `LightingAtHour`. **Clouds.** `sky.frag.glsl`: a `CloudDeck(...)` march (6 jittered steps, one sun probe, same Beer's law + wide scatter lobe, haze, lightning and palette as the cumulus) drives two new sheets on the *same* `CloudBaseField`, `kCloudWind` and `uClouds` cover: an altostratus sheet 200..232 cells up (detail scale 1.75 → the wind divided by it, so it drifts slower and slides against the deck, in from 0.24 cover) drawn before the cumulus, and a ragged scud sheet 78..94 cells up (scale 0.70, faster, nearest, from 0.52 cover) drawn after it; the same masses pass through all three decks, so they cannot disagree about the weather, only their height and detail scale differ. `CirrusAlpha` now drifts on `kCloudWind` too (× 1.55) instead of its own (5.0, 1.6) vector, and `fwd` is computed once for every deck. The two extra decks are gated on `REG2_SKY_OCT >= 3`, so the Android 2-octave path is untouched; the ground shadow (`SceneCloudDensity`) still reads the cumulus slab.

**Measured.** Weather: a stage change now comes every 1–2 minutes of play (clear 96 s → 19 s blend → partly cloudy 73 s → 19 s blend → overcast at 209 s) instead of 3–7, and the blend into the next stage takes 17–21 s (was 20–110 s). Day: the steepest daylight change fell from 0.344 to 0.290 per half hour with flat, knee-free ends — 0.035 at 5:00, 0.210 at 5:30, 0.500 at 6:00, 0.790 at 6:30, 0.965 at 7:00, 1.000 at 7:30, the street lights 1.000 → 0.035 over the same window and the evening symmetric from 17:30. Clouds: the two new decks leave a partly cloudy sky almost as it was (sky-band mean |diff| 0.89/255) and fill a closed one (storm: 5.51/255, 12 % of the sky band changed by more than 8) — screenshots `sky916_{clear,partly,overcast,storm}.png`, `sky916_AB_off/on.png`, `sky916_storm_off/on.png`. Pad: with the fix the stick presses only control 2 in a car (`pad.leftx=-1`); the d-pad's left still presses control 13 with its DIK_F1 (`pad.dpleft` → `[paddbg] control 13 down (pad code 224, key 59)`), and the d-pad's right stays on the radio's own tap / hold path (`RadioSharesNext`), unchanged.

## Turn 921 — heat haze in the 3D views: the post pass reads the picture a little off over every fire

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `port/src/heat_haze.hpp`, `port/src/heat_haze.cpp`, `port/3D/pass3d.hpp`, `port/3D/pass3d.cpp`, `port/3D/shader/post.frag.glsl`, `port/3D/vulkan3d/post_frame.glsl`, `port/3D/frame3d.cpp`, `docs-3d/README-3D.md`
- **Verified:** hidden GL run (`REG2_3D_TESTFIRE=1,3`, `REG2_3D_HAZEDBG=1`): `[testfire] spawned fire at 44.50 104.99 z 2.00`, `[hazedbg] 3D heat sources: 1 of 1` (level 0.90); TPP 2560×1440 stills `REG2_3D_HAZE3D` 1 vs 0: 3.3 % of the pixels change by > 8 (mean 1.11) in the column over the fire against 0.11 % (0.18) for the fire's own frame-to-frame animation, two haze frames of different noise phase 7.0 %, no fire 0.17 %; top-down 3D frame (`view 2d`) 0.8 % around the fire; `GTA2_HAZE3D_DEBUG=1` draws the column above the fire as a colour ramp; Vulkan (`port_3d_renderer=1`, RADV on the RX 9070 XT): ramp visible, on-off 1.9 %; `REG2_3D_PROF=1` post 0.01 ms on both, fps 66–69 with vs 66–67 without; `tools/build3d.sh` green, the GL shader text and `post.frag.spv` rebaked

**Problem.** The last effect of item 38 with no 3D path: HEAT HAZE (`port/src/heat_haze.cpp`) filled the 2D renderer's heat mask from the flame sprite quads as the game drew them (`port/renderer/haze.cpp` `AddHeat` / `DrawHaze`). The 3D pipeline draws no game sprite quads (`SkipsWorld2D`), so on desktop — the top-down 3D frame and the behind-the-back view alike — fires had no shimmer at all; only the classic 2D frame (`REG2_3D_TD2D=1`, the Android default) had it (the turn-646 note).

**Fix.** `PortHeatHaze::Sources3D` (`heat_haze.cpp`) hands the 3D post pass the frame's heat list — x, y, z in cells and the level, strongest first, up to 8 (`Heat` now keeps the sprite's x/y, so the pass never reads a freed sprite); `REG2_3D_HAZE3D=0` turns it off. `PostValues` carries the list to the GL uniforms (`uHeatCount`, `uHeat[8]`, `uHeatDebug`) and to the Vulkan PostFrame block (row 15.y the count, rows 16..23 the sources; `kPostFrameRows` 16 → 24, `post_frame.glsl` macros). `post.frag.glsl` `PostHeatOffset`: each fire is projected into the picture, the pixel is lifted to the fire's depth plane and measured against a column 1 cell wide that starts at the fire's base and fades out 2.4 cells above it (a pixel nearer than the fire gets nothing); the offset is a scrolling two-phase value-noise turbulence anchored in the world (flows upward, +z, does not swim with the camera), ±3 cm at the fire's depth, taken from the strongest source's column only (a flamethrower stream or stacked fires report many sources in one spot), and a pixel whose offset would read a nearer body (the player standing in front of the fire) keeps its own colour. In the top-down 3D frame `PostProcess` now runs when a fire is present with every other effect zeroed (DOF, rays, blur, bloom, GI, FXAA, tonemap), so the picture stays the one Compose would blit; Vulkan's `mWithPost` follows row 15.y too. `REG2_LOW` (Android low profile) skips the shimmer. New hidden-run hook `REG2_3D_TESTFIRE=<frame>[,<cells>]` (`frame3d.cpp`, `explosion_type::fire_3` ahead of the camera focus, `[testfire]` log line) — `REG2_3D_TESTBLAST`'s blasts die in a second.

**Measured.** One fire 3 cells ahead at (44.5, 105), TPP at 2560×1440: haze on vs off 3.3 % of the pixels differ by > 8 (mean 1.11) against the fire's own animation 0.11 % (0.18); two haze frames of different noise phase 7.0 %; no fire 0.17 % (animation only); top-down 3D 0.8 %; the ramp debug shows the column from the fire base up to the sign; Vulkan 1.9 % with the ramp visible; post pass 0.01 ms (`REG2_3D_PROF=1`), fps 66–69 with vs 66–67 without; build green.

## Turn 922 — the remaining 3D-view stutter: the car sheet's 8x/16x tier was built in the frame the first time a car came close

- **Date:** 2026-12-26
- **Area:** models
- **Files:** `port/3D/models3d_draw.cpp`, `docs-3d/README-3D.md`
- **Verified:** hidden 3D walk, 2560×1440, 144 Hz. OpenGL: models pass max **86.4 → 2.5 ms** (p99 1.6), frames with period > 9 ms 0.11/s, present median 2.50 p95 3.59; Vulkan: models max 0.64 ms, present median 2.11 p95 2.97, period > 9 ms 0.04/s. Sheets in a 32 s walk: 2x 48, 4x 18, **8x 2 — all `(prepared)` at 0.00 ms in the frame**, 3 sync 2x builds at 0.85-1.13 ms. Forced 8x (`REG2_3D_CARTEXSCALE=8`): 58 sheets, all prepared, screenshots of both renderers identical.

**Problem.** The user reported the micro-stutters still there, **3D view only, both renderers** ("problem z modelami?"). A per-instance timing in `PortModels3DDraw::Draw` (temporary `[modelslow]` / `[modelspike]`) found whole car instances taking **10-86 ms** in the colour pass: `CarSheetTexture` → `BuildCarSheet` at the 8x tier (10-26 ms) and **16x (59-78 ms)**. Turn 912's prepare thread only built the 2x and 4x sheets with the entry; `CarTextureTier` (turn 832) raises the demand to 8x/16x when the car comes close, and since the sprite has a sheet already (`mSheetId != 0`) the old `REG2_3D_SHEETBUDGET` gate deferred a rebuild at most one frame — then built it synchronously anyway. 3D is the only view that draws the car models (the 2D view uses the game's sprites), and the models pass runs in both renderers' paths — which is exactly the reported shape. `[carsheet]` builds at 8x/16x: 26.4, 19.4, 15.7, 10.4, 59.0, 77.7 ms.

**Fix.** `RequestSheet(entry, scale)`: the draw asks the prepare worker for the wanted tier (deduped per sprite and tier by a token, queue cap 12, served before the un-seen entries; the job carries a value copy of the sprite entry and the matched layout). `CarSheetTexture`: exact prepared tier → upload; no sheet yet → a prepared lower tier (4x, 2x) is uploaded and the wanted one requested; nothing prepared at all → built here, **capped at 4x**, and the rest requested; a tier change or a stale sheet → requested, the sprite keeps the sheet it has (one tier step softer for the frames the build takes). `UploadCarSheet` split into `BuildAndUploadCarSheet` + `UploadCarSheetPixels`; the kept sheet pixels are bounded by bytes (96 MB) as well as keys (48); `StorePreparedSheet` evicts the oldest sprite's sheets; `ResetLevel` clears the sheet jobs and tokens.

**Measured.** Car instance max 86.4 → ≤ 2.5 ms (the remaining sync fallbacks are first sheets with nothing prepared: 2x, 0.85-1.13 ms); 8x/16x sheets come from the worker at 0.00 ms in the frame; no change to the picture (8x screenshots GL vs Vulkan compared). `REG2_3D_SHEETBUDGET` no longer gates anything (rebuilds are requests now).

## Turn 923 — in a vehicle the left stick only steers (the triggers are the pedals alone)

- **Date:** 2026-12-26
- **Area:** input
- **Files:** `port/compat/src/pad.cpp`, `docs-3d/README-3D.md`
- **Verified:** hidden run, `REG2_3D_PADDBG=1`, `REG2_3D_TESTNEWCAR="45.5,102,0"`: after — `pad.lefty-` / `pad.lefty+` give no `[paddbg]` press and the car stays at 45.50 102.00, `pad.righttrigger=1` → `control 0 down (pad code 230, key 200)` 102.00 → 102.50, `pad.lefttrigger=1` → `control 1 down (key 208)` 102.50 → 100.50, `pad.leftx-` → `control 2 down`; the same script on the build before the change pressed `control 0` on `pad.lefty-` (102.00 → 102.50) and `control 1` on `pad.lefty+` (102.50 → 100.50); on foot `pad.lefty-` still walks (y 102.00 → 109.94); `tools/build3d.sh --target gta2` green

**Problem.** The user: "w pojeździe na lewej gałce ma być tylko skręcanie, bez akceleracji i hamulca, bo mamy to już na triggerach" — since turn 911 the triggers were added as gas / brake while the movement controls kept their own stick directions, so pushing the left stick up or down still drove the car.

**Fix.** `CarPadDown` (`port/compat/src/pad.cpp`), controls below 2 (forward / back): the stick's y is no longer read — `own` is only a rebound d-pad direction (`kPadUp` / `kPadDown`), plus the control's trigger (`Axis(RIGHT_TRIGGER)` / `Axis(LEFT_TRIGGER)` over the dead zone). `port_UpdatePad`: `fullForward` / `fullBackward` lost their stick terms too (otherwise the analog pedal would still read 1.0 from a stick held up / down), and the now unused `y` was removed. Nothing else changed: the keyboard's forward / back, a rebound d-pad direction, touch controls (their car layout writes only the steering axis, GAS / BRAKE are on the triggers there) and walking on foot.

**Measured.** Before (the t920 build): `pad.lefty-` → `[paddbg] control 0 down (pad code 230, key 200)` and the car moved 45.50 102.00 → 102.50; `pad.lefty+` → `control 1 down (key 208)` and 102.50 → 100.50. After: both stick directions produce no press and no movement; RT → `control 0 down` 102.00 → 102.50, LT → `control 1 down` 102.50 → 100.50; steering (`pad.leftx-`) still presses control 2. On foot the stick still walks (102.00 → 109.94).

## Turn 924 — the jump and the vault run on real time: eased pose, vault weight and height, the crossing driven over the car

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `port/3D/frame3d.cpp` (`HideSprite`, `PedAnimState`, `VaultCar`), `port/3D/models3d_draw.cpp` (`JumpAnim`, `BuildBones`, `AddPed`, `Instance::mVault`), `port/3D/models3d_draw.hpp`, `tools/models/pedpose.py` (`joint_anim_jump`), `docs-3d/README-3D.md`
- **Verified:** hidden run `REG2_3D_JUMPDBG=1 REG2_3D_TESTNEWCAR=44.5,105.0,0,1` at 2560x1440 / 144 fps: vault — max per-frame pose-weight step **0.054**, lift 0 → 0.250 → 0, across 0.19 → 1.00, t 0.543 → 0.776 over the 0.53 s hold (weight 0.99 → 0.65), landing weight 0.35 → 0.18 → 0.08 → 0.03 → 0 monotonic; plain jump — lift peak 0.250, weight peak 0.995, max step 0.068; `pedpose.py` jump/vault strips re-rendered, vault min_y 0.196 at t 0.65 / 0.224 at 0.50 (+0.25 lift = 0.446 over the road at the hang); `tools/build3d.sh --target gta2` green; TPP stills over the car show the body above the roof through the crossing and landing past it

**Problem.** The user: "popraw mi animacje skoku, zwłaszcza przez pojazdy, bo ruch nie jest za płynny". `frame3d.cpp` handed the model the game's raw jump frame as `t = (frame+1)/9`, `JumpAnim` replaced the walk outright with `sin(pi*t)`-scaled angles, and `vault` was a bool: the pose stepped with the game's frames, cut from the walk to a rest pose at take-off and from the tuck to the walk at the landing, and the vault numbers cut in the frame the car collision began. While over a car the game pins `mAnimationFrame` at 5 (`DoJump` / `HandleGenericCollision` clamp it), so the pose **froze** for the whole ~0.5 s crossing. And the game's jump z arc never reached the sprite: `Jumping_5` adds +0.05 a frame to `gCharB4_Saved_Zpos`, but `ManageZCoordAndSlopes` reads the sprite's own `mZpos` and `Char::Update` re-syncs it from the sprite every tick (`[jumpdbg]` showed `saved 2.050` while `mZpos` stayed 2.000) — the 2D view draws a jump by scaling the sprite up to 1.33 — so the body's world z stayed on the road and the turn-895 pose lift was the only height there was.

**Fix.**
- **Pose** (`models3d_draw.cpp`): `JumpAnim` is the full jump pose and `vault` is a 0..1 weight mixing the plain and vault numbers (`mix(plain, over)`); `BuildBones` always builds the walk/stand pose first (the `PrepareJointPose` skip for jumping is gone) and blends the jump over it with `MatBlend` by `sin(pi*t)`, so the body takes off and lands mid-stride. `Instance::mVault` and `AddPed(..., vault)` are float weights; the shadow hash mixes the weight with `mixf`. Python `joint_anim_jump` mirrors the same numbers and blend.
- **Easing** (`frame3d.cpp` `PedAnimState`): `mJump` eases to the frame target at 18/s and, once the game leaves the jump, is carried on to t 1 (the pose mixes out to the walk, not back through the tuck); `mJumpVault` eases to the over-car flag at 14/s; `mJumpH` eases to the frame's height at 22/s; a body knocked down resets the three.
- **Height**: `climbTarget` = 0.05·(frame+1) on frames 0..4, 0.25 at frame 5, 0.125 / 0.0625 on frames 6/7, 0 — the game's own `Jumping_5` steps — added to `SpriteZ(p)` for the drawn z only.
- **Vault across the car**: while the pinned frame 5 is over a car, `VaultCar` finds the nearest car in the pool within 2.5 cells (the game's collision returns before it records `mCollidedEntity`), `ReadCarPlan` gives the footprint and the body's position along its facing maps to 0 (near edge) .. 1 (far edge). `t` holds 0.60 to 55 % across and smoothsteps to 0.78 (the frame-6 target). New switch `REG2_3D_JUMPDBG=1` logs the state every frame (`[jumpdbg]`).

**Measured.** Before: pose t stepped 0.111 per game frame (weight steps up to 0.33), blocked 0.667 for the whole vault hold, body z 2.000 throughout (no height); after: weight steps ≤ 0.068 per rendered frame (plain) / 0.054 (vault), vault t 0.543 → 0.776 across the hold, lift 0.250 peak, draw z 2.000 → 2.250 at the hang, landing monotonic to 0.

## Turn 925 — the Vulkan night look re-measured after turn 387: parity with GL is back to ~0.2/255 at night

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md` (open item 31d closed; no code)
- **Verified:** hidden Vulkan run (`REG2_3D_VULKAN=1 REG2_3D_VULKANFRAME=1 REG2_3D_WATERREFLECT=1`, TPP 2560×1440, isolated game folder `/tmp/reg2-night`, `REG2_3D_API=4611`): construction yard (84.5,243.4) hour 22, 4 pairs — `vkmodels`/`glmodels` **0.195–0.206/255** mean (> 8: 0.001–0.002 %, > 40: 13–16 px), `vkpost`/`glpost` **0.263–0.264/255** (> 8: 0.079 %, > 40: 7–9 px); spawn alley (44.5,102) hour 22 (the "SAVE OR GAS" neon, which the game's own map-light cycle switches on and off), 3 pairs — models **0.285–0.286/255**, post **0.220–0.317/255** on the 7 of 9 pairs whose two frames fell in the same light state (2 pairs across a light flip: 15.2 and 14.7/255, both renderers show both states); lamp pool (42.5,107) hour 0, the t390 spot, 3 pairs — models **0.228–0.247/255**, post **0.258–0.278/255**, brightness 34.5–34.9 vs 34.7–34.9; lamp shadows in Vulkan: `REG2_3D_NOLAMPSHADOW=1` A/B mean **1.53/255** (6.99 % > 8, max 149), `REG2_3D_LAMPSHADOWVIEW=1` shows the player's shadow at his feet; reference t291 (before t387): night `vkmodels`/`glmodels` 0.44–1.4/255, `vkpost`/`glpost` 0.081

**Problem.** Open item 31d: the Vulkan night look was never re-measured after turn 387 rewrote `Shade` (the light split into an ambient term the moon's shape darkens and a lamp term the per-lamp maps darken with `shade²`), moved the shared code into `core.glsl` and `lighting.glsl` and turned the Vulkan lamp shadow passes into `BeginLampShadows` — plus turn 767 then gave the GL 3D programs the Vulkan lighting extras (`uVkLook`), so the 566-era 5.18/255 night gap between the backends no longer described the code.

**Fix.** No code. Measured `vkmodels`/`glmodels` (the model pass, before post) and `vkpost`/`glpost` (the post pass) in one Vulkan run at three night spots, each pair one capture command after the other (so adjacent frames; the frame-to-frame noise of the neon is the game's own light cycle, item 31b), and A/B'd the lamp shadows in Vulkan.

**Measured.** Vulkan vs GL at night after t387: models **0.195–0.286/255** mean (0.001–0.08 % > 8), post **0.220–0.317/255** (0.02–0.08 % > 8 away from a light flip), brightness within 0.2/255. Before t387 (t291) the same comparison read 0.44–1.4 (models) / 0.081 (post) — same order, and the t767 shared look closed the 5.18/255 gap t566 reported. Lamp shadows are active in Vulkan: `REG2_3D_NOLAMPSHADOW=1` changes 6.99 % of the frame > 8, the `REG2_3D_LAMPSHADOWVIEW=1` debug view shows the player's shadow at his feet.

## Turn 926 — the libraries and what can be bumped: every pinned source is at its latest upstream release

- **Date:** 2026-12-26
- **Area:** docs
- **Files:** `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md` (open item 15 closed; no code)
- **Verified:** `port/packaging/versions.sh` and the two `deps.sh` scripts against the upstream release/tag/commit lists (`gh api`, 2026-12-26): SDL3 3.4.22 = latest, OpenAL Soft 1.25.2 = latest, unshield 1.6.2 = latest, libarchive 3.8.12 = latest, zlib 1.4 = latest, xz 5.8.5 = latest, llvm-mingw 20261215 = latest, ANGLE 2026-12-20 = latest, ENet 1.3.18 = latest tag, dr_libs `dfbebc36e7a1` = latest commit, libbink `73d884f45b0d` = latest commit, stb_vorbis 1.25 / stb_truetype 1.26; naett (PPSSPP `aa2a55c883d1`) has one newer upstream commit (864f4ba43560, Windows proxy) whose change the fork already carries as a local patch (`naett_win.c` `WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY`)

**Problem.** Open item 15 asked what the top-down engine is written in and which libraries are pinned and could be bumped (`port/CMakeLists.txt`, `port/3rdParty/`).

**Fix.** No code. The inventory is now in `docs-3d/README-3D.md` ("Libraries and their versions"): the game logic is the reG2 decompilation of the original GTA 2 C++ (`Source/`), the port layer is `port/` — link-time deps SDL3 ≥ 3.4 (static), libarchive, unshield, zlib, Threads, and OpenAL Soft loaded at run time for 3D sound; vendored sources: ENet 1.3.18, naett, libbink, stb_vorbis 1.25, dr_libs, stb_truetype 1.26; packaged toolchains: llvm-mingw 20261215 + ANGLE 2026-12-20 + the AppImage runtime; Android: Gradle 9.9.4, AGP 9.5.3, NDK 30.0.16248370, compileSdk 37.2, targetSdk 36, minSdk 26. SDL3_image and bzip2, named in the item, are not linked at all.

**Measured.** None to measure — every pinned source equals the newest upstream release/tag/commit on 2026-12-26, so the list of bumps is empty; the only newer upstream commit (naett) is already covered by the fork's local change.

## Turn 927 — the Schmidt's interior is a shell that follows the tub (the hypercar box was cut away over the doorway)

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_036.glb`
- **Verified:** carcheck 83 cars 0 flagged (plan 0.9574), `--intersect` 0, `--overlaps` 4 (unchanged), `--doors` clean, `--insides` 0.820 → **0.828** trim / 157 → **97** see-through cells / 1 241 paint (unchanged), `--slivers` 18 497 → 18 549, fleet 545 902 → 546 510 tri / 465 446 → 465 908 vert

**Problem.** Open item P8b: the Schmidt 036 (`shape == "hypercar"`) was the worst doorway in the fleet — `--insides`
0.50/0.50 (front lift doors) and 0.21/0.21 (rear), 22/23/16/16 see-through cells per door. Its dark inside was
still an interior **box** cut to the belt, and the fit loop of turn 808 (which trims a box that will not fit under
the sinking teardrop tail) cut it back until it stood only 0.11..0.16 m above the floor at 0.11 m half width — the
whole lower half of every doorway was open.

**Fix.** `build_threebox`, the `shape == "hypercar"` branch of the `if DOORS:` interior block: the box and its fit
loop are replaced by the same `door_interior` shell the saloons get — walls on `min(tub_flank, tub_half *
tub_top_scale) * 0.92`, floor `loft_bottom_at + 1.8 mm`, rows on the tub's own rings — with a **ceiling that follows
the deck** (`top_at = hc_int_ceil`): `min(belt - 0.012, tub_mesh_lid_y(w, z) - 0.012)` read at the shell's own
width in two passes. The deck dives to ~1.3 cm at the tail, so a flat ceiling either poked through it or dropped
below the belt; the 12 mm margin is the dome's bulge between two rows (6 mm still cut the deck, 218 pairs).

**Measured.** 036: trim 0.50/0.50/0.21/0.21 → **0.83/0.83/0.58/0.58**, see-through 22/23/16/16 → **6/7/2/2**; fleet
`--insides` 0.820 → 0.828, see-through 157 → 97, paint cells unchanged; `--intersect` 0, `--overlaps` 4; one model
rebuilt (the branch is the hypercar's only), 9 096 → 11 200 tris, `--slivers` +52.

## Turn 929 — the gang emblems line up with their respect bars in the NEW HUD

- **Date:** 2026-12-26
- **Area:** frontend
- **Files:** `port/src/hud_sa.cpp`, `docs-3d/README-3D.md`
- **Verified:** hidden bil run, NEW HUD (`port_hud_style = 1`), 2560×1440: emblem centre vs tube centre 9 px below → −1 / 0 / −1 px (rows 1/2/3), gap emblem → tube outline 7–12 px (classic HUD measured the same day: 12 px, icon centred on the tube at 42.5/42.5); `tools/build3d.sh --target gta2` green; classic HUD path untouched (`DrawGangRespectSa` is NEW-only)

**Problem.** The user: "możesz lepiej wypozycjonować ikony gangów przy paskach respektu?" (NEW HUD) — the gang emblems hung below their bars: a screenshot measurement showed their centres 9 px under the tube's midline.

**Fix.** `DrawGangRespectSa` (`port/src/hud_sa.cpp`): the emblem's y is `rowTop + kGangBarTop + kGangBarHeight * 0.5f` instead of `rowTop + kGangRow * 0.5f` — centred on the tube (as the classic HUD draws emblem and tube at the same y, `ypos + 2`), not on the row that also counts the dashes under the tube.

**Measured.** Before: row 1 icon centre (59.0, 59.5) vs tube centre y 50.5, row 2 (60.5, 129.5) vs 120.0, row 3 (58.0, 197) vs 189.0 — 9 px low. After: (59.0, 49.5), (60.5, 120.0), (58.0, 188.0) — within 1 px; emblem-to-tube gap 7–12 px (the Z's art is widest); classic HUD unchanged. Evidence: `hud_gang_before_after.png`.

## Turn 930 — the wrecks' last 4 coplanar `--overlaps` pairs: an arch-clipped twisted quad is cut as its two triangles

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/*.glb` (75 of 83), `docs-3d/models-kb/05-car-state-and-open-items.md`
- **Verified:** `--overlaps` 4 → **0** (072 1, 073 1, 074 2 gone), `--intersect` 0 (unchanged), `--doubles` 0, `--doors` clean (unchanged), `--insides` 0.828 trim / 1 241 paint / 97 see-through (unchanged), overhangs 0/83, carcheck **83 cars, 0 flagged**, plan mean **0.9574** (no car worse), `--slivers` 18 549 → **18 559**, fleet 546 510 → **546 080 tri** / 465 908 → **467 798 vert**, `test_build_car.py` 40 ok + the pre-existing `mesh: non-manifold edges` 12 on 001 (identical before/after)

**Problem.** Open item 43 P7: the last 4 coplanar overlapping face pairs in the fleet (072 1, 073 1, 074 2, all
`car_paint`, the wrecks). Traced to the arch cut in `loft()`: a loft quad is clipped in (z, y) param space against
the arch ring's 18 half-planes and every kept piece is drawn as a fan from `pv[0]` through the quad's **bilinear**
`_quad_unmap`. Where the quad is twisted (`loft_quad` splits it for exactly that reason) the bilinear patch is two
planes meeting along a diagonal, so a fan triangle from one piece crossed the neighbouring piece of the same quad
(074: the needle triangle (A0, A3, A4) against (B2, B3, B4), same shape on 072's rear and 073's front arch). The
twist there is 0.3 mm.

**Fix.** `build_car.py`: the arch cut takes the twist the way `loft_quad` does
(`twist = ((p0.x + q1.x − p1.x − q0.x) * n.x + (p0.y + q1.y − p1.y − q0.y) * n.y) * 0.5`) and clips the two base
triangles separately — `(p0, p1, q1) + (p0, q1, q0)` for twist < 0, `(p0, p1, q0) + (p1, q1, q0)` for twist > 0, one
bilinear polygon still for a flat quad. Each triangle's pieces are mapped with `_quad_unmap` called with a folded
corner pair (`(p0, p1, q1, q1)` etc.), which is the affine map of that triangle only — every piece stays in its
base triangle's plane, so none can cross another, and the diagonal is the one `loft_quad` draws. The clipping loop
is factored out to `_clip_poly_to_arches(poly, arches)`; `_clip_quad_to_arches` keeps its old signature on top of
it. Rejected: a sliver skip (min altitude < 0.8 mm — fixed all 4 pairs but dropped 30-55 real wall triangles a
car), a canonical fan apex (2 pairs a car), both together (20-52 triangles dropped).

**Measured.** `--overlaps` **4 → 0** — the coplanar list of the car plan is empty for the first time (373 at t884,
45 at t888, 7 at t909, 4 after). 75 models rebuilt (every car with an arch-clipped twisted quad; 8 have none): no
other number moves — plan mean 0.9574 with no car worse, `--intersect` 0, `--doors` clean, `--insides` 0.828 /
1 241 / 97, overhangs 0/83, symmetry's unmatched counts identical, `--doubles` 0. `--slivers` +10 (18 549 → 18 559),
fleet −430 tri / +1 890 vert. The `--seams` open-edge count grows 108 822 → 112 224: the body is cut into the arch
holes per triangle, so a ring chord crossing the diagonal lands a vertex there — the rim is the same 18-gon polyline
the liner drum closes.

## Turn 931 — the door carries its window band in the one-box, cab-box and tractor bodies, and their shell ceilings follow the body

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (24 rebuilt)
- **Verified:** carcheck 83 cars 0 flagged (plan 0.9574, min 0.9048), `--intersect` 0, `--overlaps` 0, `--doubles` 0, `--doors` clean, `--insides` 0.828 → **0.842** trim / 1 241 → **1 123** paint cells / 97 → 99 see-through, `--slivers` 18 549 → 18 771, fleet 546 510 → 546 080 tri / 465 908 → 468 248 vert

**Problem.** Open item P8d (smallest first): on the one-box, cab-box and tractor bodies the door was cut only up to
the belt — the flank **between the belt and the window top** over a doorway stayed body paint, and the door's glass
pane (`car_glass_door_N`, a sheet of its own) hung just outside it. So the cab's paint was visible *through* the
pane and, with the door open, stood in the opening behind the glass (017 Fire Truck `--insides` 0.55, 058 Tow Truck
0.67, 063 Truck Cab 0.17, 064 Truck Cab SX 0.35, 069 U-Jerk 0.73). The three shells' ceilings were also one flat
height (`min(...) - 0.020` over the door span), so the top rows of a doorway showed the roof's paint (14-16 cells).

**Fix.** `build_car.py`:
- `build_onebox` `body_material`, `build_cabbox` `cab_material`, `build_tractor` `cab_material`: the flank inside a
  doorway is the door from the sill **to the window band's top** (`y <= win_top + 1e-3`) — the door's own frame, as
  the three-box cabin got in turn 904.
- `build_onebox`, `build_cabbox`, `build_tractor`: the interior shell's ceiling follows the body's own lid per z —
  `top_at` with `loft_lid_y(<loft>, <sections>, z, w) - 0.012` read at the shell's own width in two passes (the
  hypercar's rule of turn 927) — instead of one height 2 cm under the lowest station of the span.

**Measured.** `--insides` per door (before → after): 017 Fire Truck 0.55 → 0.84 (paint 21 → 7), 058 Tow Truck 0.67 →
0.79 (16 → 10), 041 Pickup 0.81 → clean (9 → 0), 069 U-Jerk 0.73 → 0.96 (13 → 2), 063 Truck Cab 0.17 → 0.67, 064
Truck Cab SX 0.35 → 0.85, 023/024/025 0.91 → 0.89, 026 0.88 → 0.85, 059 0.80/0.82 → 0.85/0.89, 060 0.81 → 0.85, 067 /
068 clean → 0.98, 085 0.79 → 0.80, 086 0.73 → 0.90. Fleet: trim **0.828 → 0.842**, paint cells **1 241 → 1 123**,
see-through 97 → 99 (026 −1, 059/060/085 +1 each — the sampled doorway is taller now that the panel includes the
band), 25/165 doors at ≥ 0.95. No new crossing, overlap or door flag; plan IoU unchanged; `--slivers` +222, fleet
−430 tri / +2 340 vert (the taller panels). Sheets of the Tow Truck and Truck Cab with `--doors`: the open doorway
is dark trim all the way up (the Truck Cab still has its fuel-tank drum across it — noted in P8).

## Turn 932 — the Truck Cab's fuel tank swings with the door it stands on

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_{063,064}.glb` (2 rebuilt)
- **Verified:** carcheck 83 cars 0 flagged (plan 0.9574), `--intersect` 0, `--overlaps` 0, `--doubles` 0, `--doors` clean, `--insides` 0.842 → **0.848** trim / 1 123 → **1 077** paint cells / 99 see-through, 25 → **29/165** doors at >= 0.95, `--slivers` 18 771, fleet 546 080 tri / 468 248 → 468 334 vert, `test_build_car.py` 40 ok

**Problem.** Open item 43 P8e (the smallest of the list, found in t931): the Truck Cab's (063) and Truck Cab SX's
(064) **fuel tank drum** (`add_flank_drum`, `tank_y = frame_y + (car_height - frame_y) * 0.20`) runs along the cab's
flank where the sprite draws the outline wide, and the door spans the same z band — so 11 of the drum's quads stand
over the doorway, 1.7-3 cm proud of the panel (`car_chrome` |x| 0.275-0.309 against the panel's 0.270-0.281). With
the door open the tank stayed where it was, hanging in the opening: 16 chrome cells behind the door on 063 (2 x 8)
and 7 on 064.

**Fix.** `build_car.py`:
- new material family `car_chrome_door_0..3` (`CHROME_DOOR_FIRST`, after the rear glass; colour (0.78, 0.80, 0.84);
  the door extras loop (`hinge`/`swing`/`motion`/`angle`) now writes them for the `car_chrome_door_%d` name too —
  without the door's measured `angle` the tank would swing at the default 1.30 rad while its panel stopped at
  75.4/88.3 deg). The renderer needs no change: the name carries `chrome` for `CarSlot` and `door_<n>` for the
  swing (`models3d_draw.cpp`, one hinge per door slot taken as the outermost mesh's face);
- `add_flank_drum` takes `material` as a callable of z (each quad its material at its mid z, the caps at their own
  end z);
- `build_tractor`: the fuel tank's z grid gets the door edges and its material is `door_at(side, z)` ->
  `CHROME_DOOR_FIRST + index` inside a doorway, `CHROME` outside (the 1.8 cm rear stub on 063 and the 2 cm tail on
  064 stay on the flank).

**Measured.** `--insides`: 063 0.67 → **1.000** (both doors), 064 0.85 → **1.000** (both doors, was 7 chrome
cells); fleet **0.848** trim, paint cells **1 123 → 1 077** (the 46 chrome cells are gone), 29/165 doors at >= 0.95
(was 25), see-through 99 (unchanged). `--doors` clean (the door panel, its glass and the tank share one hinge: the
panel's front edge, the outermost face's x), no new `--intersect`, `--overlaps` or `--doubles` pair, plan IoU
0.9574 unchanged (063 0.9458, 064 0.9422), `--slivers` 18 771, fleet vert +86 (the split's seam). A right-view
sheet of 063 with `--doors`: the open doorway is dark from sill to window top.

## Turn 933 — `--insides` reads the door panel's own outline, and the Land Roamers get their cabin shell

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/audit/audit_car_models.py`, `tools/models/blender/build_car.py`, `assets/models/cars/car_{022,030}.glb`
- **Verified:** `--insides` **0.955** trim (0.950 with the audit fix alone), 245 paint cells, 67 see-through, 93/165 doors at >= 0.95; 022/030 0.727 → **0.970**; `--intersect` 0, `--overlaps` 0, `--doubles` 0, `--doors` clean, carcheck 83 cars 0 flagged (plan 0.9574), `--slivers` 18 779, fleet 546 200 tri / 468 462 vert, `test_build_car.py` 40 ok

**Problem.** Two faults, both in how the door opening is measured and built on a short-door body:
- `insides_report` (`--insides`) sampled the door panel's **bounding rectangle**. Where the panel's outline is
  cut by the body (a doorway whose front runs onto the cowl, the belt gap where the cabin's skirt begins above the
  tub's part of the door), the cells inside the rectangle are not part of the doorway at all — outside a car the
  Land Roamer's top-front corner read as "see-through" (9 cells per door) and a strip of the *body* at the belt read
  as body paint on nearly every car (1 077 cells in all).
- The Land Roamers (022/030) had **no cabin interior shell**: `build_threebox` guards it with `length * 0.05`
  (4.9 cm on a 98 cm car) and `door_interior` returns below 5 cm, while their doorway is 6 cm long and the cabin's
  top clears the belt on only 3.9 cm of it — so the shell was skipped and the doorway showed through the car
  (0.727 trim, 9 cells per door).

**Fix.**
- `audit_car_models.insides_report`: a grid cell belongs to the doorway only where a triangle of the panel or of
  its own glass covers the (z, y) sample (`covers()` — the same 2-D point-in-triangle test the hits use).
- `build_car.py`: `SHELL_MIN_SPAN = 0.02` (the shell's trim loops and the build guard no longer use `length *
  0.05`), and `door_interior` returns only below 1 cm instead of 5 cm.

**Measured.** Audit alone, same models: trim 0.848 → **0.950**, paint cells 1 077 → **245**, 29 → **93/165** doors
at >= 0.95, see-through 99. With the Land Roamers' shells: 022 and 030 each 0.727 → **0.970** (see-through 18 → 2,
the two cells at the very front where the cabin's top is still under the belt + 3 cm), fleet **0.955** trim, 67
see-through. Nothing else moved: a full rebuild of all 83 models leaves 81 byte-identical (only 022/030 changed);
`--intersect` 0, `--overlaps` 0, `--doubles` 0, `--doors` clean, carcheck 83/0 (plan 0.9574, min 0.9048), `--slivers`
18 771 → 18 779 (+8: the two new shells), fleet 546 080 → 546 200 tri / 468 334 → 468 462 vert, `test_build_car.py`
40 ok.

## Turn 933 — the HUD card above the radar shows the sprite of every model the crosshair rests on (cars, props, pickups, the crane's mast) — not only cars, and no bodies

- **Date:** 2026-12-26
- **Area:** props
- **Files:** `port/3D/frame3d.cpp`, `port/3D/frame3d.hpp`, `port/3D/tpphud.cpp`, `port/3D/tpphud.hpp`, `Source/Hud.cpp`
- **Verified:** hidden bil run `REG2_3D_AIMDBG=1 REG2_3D_TESTOBJ=201,228,142` + `REG2_3D_TESTNEWCAR` — `[aimdbg] aimed sprite 30 (type 4, palette 2)` on the smg pickup (card = the green gun sprite above the radar), `268 (type 4)` on the crusher piston, `20 (type 2)` on the hot dog van (unchanged); noted list types only 2 (cars) and 4 (objects), never 3 (peds); `[models3d] 149 models, 0 failed`

**Problem.** The card above the radar (`PortTppHud::DrawAimedCar`, `tpphud.cpp`; `NoteTppCar` / `ResolveAimedCar` in
`frame3d.cpp`) only knew the cars: `NoteTppCar` was called from `HideSprite`'s car branch alone. Every other model the
3D view draws (the phone booth, a traffic light, a pickup, a gang badge lying on the map, the GTA2 plaque, the
kill-frenzy coin, the bollard, the roadblock, the crusher piston/base, the shrub, the crane's mast) had no card:
looking at a pickup from behind, or a phone booth, gave nothing above the radar.

**Fix.**
- `NoteTppCar` → `NoteTppModel` (forward-declared at the top of `PortFrame3D`, since the prop passes run before its
  definition): one list of `AimSprite` notes (was `AimCar`), the same box test `RayMeetsAimSprite`. The list grew
  64 → **1024** (was sized for cars) and a note further than `kAimSpriteRange + 6` cells (34) from `sFocus` is
  dropped before the mesh bounds walk — the pool pass notifies every modelled prop of the level and most are out of
  sight.
- New call sites: the end of `AddStaticPropModel` — with the instance's **drawn** position and turn (the traffic
  lamp's lens offset, the pickups' spin and hover, the rest at the object's own place) so the box lands where the
  model is — and `AddCraneArt` for the crane's mast (`crane_base_137`, the one modelled crane part).
- `ResolveAimedCar(camera)` moved from beside `ResolveAimedPed` (where only HideSprite's cars had been noted) to
  right after `AddCraneArt / AddStaticObjectModels` in `PresentTpp`, so the ray chooses the nearest among all the
  frame's models at once. Bodies (peds) are still not noted — the card would be a walking frame and the aim assist's
  reticle already marks the body; the player's own car is excluded as before.
- `TppAimedCarSprite` → `TppAimedSprite`, `PortTppHud::DrawAimedCar` → `DrawAimedSprite` (caller `Hud::DrawGui`),
  `kTppCarGap/Height` → `kTppSpriteGap/Height`; `REG2_3D_AIMDBG` now logs `[aimdbg] aimed sprite N (type T, palette P)`
  and `[aimdbg] N sprites noted` with `type` in each dump row.

**Measured.** Hidden run, bil, TPP: aiming at the spawned smg pickup (201, at 45.30 104.19 z 5.03) logs aimed sprite
26..33 type 4 and the HUD draws the green smg sprite above the radar; the crusher piston (142) logs 268 type 4 with its
sprite card; the test car logs 20 type 2 with the car's own sprite (the hot dog van, car_020) as before. Noted list
~40-56 entries a frame near a street (cars + props within 34 cells), types 2 and 4 only — peds never noted. Evidence:
`/mnt/Storage/Games/GTA 2/tmp/aimed_sprite_preview.png`.

## Turn 934 — the mannequin body: the NEKKID cheat's look is a neutral store dummy (ped_mannequin, kPedMannequin)

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_{000,158,316}.glb`, `port/3D/models3d_draw.hpp`, `port/3D/models3d_draw.cpp`, `port/3D/ped_looks.hpp`, `tools/models/pedpose.py`, `tools/models/modelsheet.py`, `docs-3d/README-3D.md`, `docs-3d/models-kb/06-peds.md`, `docs-3d/models-kb/README.md`
- **Verified:** 3 ped GLBs 50 129 → **58 901** tris / 101 → **102** materials (+8 772 `ped_mannequin`, every other material's triangle count identical), mannequin min y 0.0 / size 0.146 × 0.402 × 0.086, build 1 verts 31 259 → **35 855**; hidden bil run `REG2_3D_TESTMODEL=0 REG2_3D_TESTPEDMODEL=0 REG2_3D_TESTPED=26`: `[testped] remap 26 mannequin: outfit 0x802`, `[models3d] 149 models, 777 553 triangles, 0 failed`, the screenshot shows the pale smooth dummy on the test stand; `pedpose.py --outfit 2048` walk / gun2 / prone strips render the smooth body with the weapon and in the collapse

**Problem.** The NEKKID cheat (`Source/Char_Pool.cpp`: dummy peds spawn with `ped_remap_naked_dummy` 26) only
recolours the 2D sprite; the 3D body carried clothes, hair and a detailed face for every outfit, so in the 3D view
the cheat looked like an ordinary dressed pedestrian wearing skin-coloured clothes. There was no unclothed/neutral
body in the model to draw — and the user asked for a mannequin body ("manekiny") rather than anatomically explicit
models.

**Fix.**
- `build_ped.py`: new material `ped_mannequin` (neutral plastic, base (0.80, 0.78, 0.74), roughness 0.42). Before
  the UV pass the mannequin layer copies the ped's own body faces into that material — torso (`ped_shirt`), hips and
  legs with their ankle hems (`ped_pants`), arms (`ped_skin_arm`), neck, cranium, ears and hands (`ped_skin`),
  low-shoe feet on their sole (`ped_shoes_low` + `ped_sole`) and smooth face shape 0 with its nose (`ped_skin_f0`;
  lips, eyes, brows, hair, beards and every garment layer stay out). The copies get new verts (shared per source
  vert) with the source points and skin weights, so the mannequin takes every pose; `seam_normals()` glues the
  copied cranium/face seam ring with the same averaged normal.
- `models3d_draw.hpp` / `.cpp`: `kPedMannequin = 1u << 11`. `PedPartOf` returns `needs = kPedMannequin` for
  `ped_mannequin` and ORs `kPedMannequin` into every other ped part's `mHides`, so `PedWears` draws the mannequin
  alone; `ComputeGpuLook` gives it a mild tight highlight (spec 0.30 / shininess 72); `PedSlot` stays -1, so the
  material keeps the file's neutral colour rather than a sprite palette slot.
- `ped_looks.hpp`: `Of(blockBase, remap)` returns `{"mannequin", kPedMannequin, false}` for remap 26 — the NEKKID
  cheat's dummy peds and `REG2_3D_TESTPED=26`.
- `pedpose.py` / `modelsheet.py`: `MANNEQUIN` / `PED_MANNEQUIN` (bit 11) mirror the renderer filter; `modelsheet`
  carries the material's stand-in colour.

**Measured.** Every other material's triangle count is unchanged (50 129 + 8 772 = 58 901; 102 primitives, +4 596
verts on build 1); the mannequin's lowest vertex is y = 0.0 (its `ped_sole` copy stands on the pavement) and it is
0.146 × 0.402 × 0.086, the plain ped's 0.150 × 0.404 × 0.086 minus hair and soles. `modelsheet` mannequin sheet: 1
material, 8 772 tris, 0 degenerate, 12 inverted-winding (the plain ped's 18 in 20 materials), 268 open edges. The
hidden run draws it on the test stand (`outfit 0x802` = mannequin + bare arms sampled from the sprite), the game
starts with 149 models / 777 553 tris / 0 failed; the player and ordinary peds are unchanged (kPedMannequin only
hides when the look's bit is set).

## Turn 935 — the mannequin's waist: no trouser waistband rim, the body tapers hips → torso in one surface

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_{000,158,316}.glb`, `docs-3d/README-3D.md`, `docs-3d/models-kb/06-peds.md`, `docs-3d/models-kb/README.md`
- **Verified:** GLB 3 peds 58 901 → **58 789** tris (only `ped_mannequin` changed: 8 772 → **8 660**, −112 = the 56 dropped waistband faces; every other material identical), build 1 verts 35 855 → **35 799**; waist ring 14 unique points (both rings coincide, normals equal at each point, e.g. (−0.819, 0.478, −0.318) ×6 corners), `modelsheet` mannequin 1 material, 0 degenerate, 12 inverted-winding, open 268 → 240; `pedpose` walk strip clean; hidden bil run `REG2_3D_TESTPED=26`: `[testped] remap 26 mannequin: outfit 0x802`, `[models3d] 149 models, 777 217 triangles, 0 failed`, screenshot shows no belt band at the hips

**Problem.** The user: "po co ten pas przy biodrach, zlikwiduj go" — the mannequin (turn 934) copied the whole trouser
shell, whose top rows are the **waistband**: a rim 2.4 mm proud of the shirt (pelvis + 0.017 .. + 0.024) that rolls
back in under the shirt. With no belt or cloth to justify it the rim read as a belt round the hips.

**Fix.** `build_ped.py`:
- `trouser_shell` returns the faces it built (`TROUSER_FACES`); `section` / `bone_of` lifted to module level as
  `trouser_section(a, y, grow)` / `trouser_bone(point)` so the mannequin can quote them.
- Mannequin copy drops the shell faces above the shirt's hem ring (`MANNEQUIN_WAIST_Y = pelvis + 0.012`) — the
  waistband rows — and moves the shirt's hem ring onto the shell's last kept row (the hip ellipse at that height):
  the shell samples its ellipse in parameter space and the shirt loft in angle space, so hem vertex `a` maps to
  `trouser_section(-a, ...)`; the moved ring takes the hips' weights (`trouser_bone`) and both coincident rings
  share one averaged normal in `seam_normals()` (with the `ground_lift` offset — the lift is applied before it).
- Mannequin's 8 772 → 8 660 tris (−56 quads).

**Measured.** The torso now flows from the hips (0.0416 half width at the waist ring) up to the shirt's next ring
(0.0372 at pelvis + 0.022, then 0.0363 at the waist) with no ledge; only `ped_mannequin` changed. Sheet: 0 degenerate,
12 inverted-winding (unchanged), 268 → 240 open edges (the coincident rings). Game: `[models3d] 149 models,
777 217 triangles, 0 failed`; the test-stand screenshot at hour 12 shows the smooth waist.

## Turn 936 — NPC animation: the run gets a real stride, and a weapon drawn or swapped blends the arms instead of snapping

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `port/3D/models3d_draw.cpp` (`PrepareJointPose`, `JointPose`, `BuildBones`, `AddPed`, `Instance`), `port/3D/models3d_draw.hpp`, `port/3D/frame3d.cpp` (`PedAnimState`, `HideSprite`), `tools/models/pedpose.py` (`joint_pose`), `docs-3d/README-3D.md`
- **Verified:** `pedpose` over 64 phases on `ped_158` — run foot travel per contact 0.107 → **0.119** cells, flight height 1.3 → 1.5 cm, slip against the run stride 54 → **46 %**, contact 0.23 → 0.22 of the cycle per foot (walk, run 0, unchanged); hidden run `REG2_3D_PEDSYNC=1`, API `weapon 0 100`: `weapon 1 (from 0, 0.06)` … `(from 0, 0.94)` over 15 rendered frames at 144 fps (was one frame); hidden street run (bil, 2560×1440, OPENGL): `149 models, 777 217 triangles, 0 failed`; `tools/build3d.sh --target gta2` green

**Problem.** The user: "poprawiaj dalej modele i animacje npc". Two rough spots were left in the pedestrian pose code:
(a) the **run** was a walk-sized shuffle at a run's speed — the leg swing grew only 0.72 rad at run 1 while the gait
moves the body 1.0 cell per cycle; measured: the foot travelled 0.107 cells during its 23 % contact while the ground
moved 0.23, a 54 % slide, and the whole body lifted just 1.3 cm off the road; (b) the **weapon class** (`Ped::
mSelectedWeapon` and its type: 1 pistol / 2 two-handed / 3 thrown / 4 paired / 0 unarmed) is a stepping value the
game changes in one tick, and `JointPose` read it directly — the free arms snapped to the gun hold (or between holds)
in a single frame whenever a weapon was picked up, put away or swapped.

**Fix.**
- **Run stride** (`models3d_draw.cpp` `PrepareJointPose`/`JointPose`, `pedpose.py` `joint_pose`, same numbers): leg
  swing `(0.56 + 0.16·run)` → `(0.56 + 0.28·run)` (0.84 rad at run 1), swing knee `0.92 + 0.30·run` →
  `0.92 + 0.34·run`, arm swing and the weapon's step swing `(1.0 + 0.40·run)` → `(1.0 + 0.55·run)`, pelvis step dip
  × `(1 + 0.5·run)`. Walk unchanged.
- **Weapon hold blend** (`frame3d.cpp` `PedAnimState::mWeaponTgt/mWeaponPrev/mWeaponBlend`: a class change sets prev =
  the old class and blend = 0, then blend += dt·9; `models3d_draw.hpp` `Instance::mWeaponPrev/mWeaponBlend` and
  `AddPed(..., weaponPrev, weaponBlend)`; `models3d_draw.cpp` `BuildBones`): while blending, `JointPoseValues` for the
  previous class is prepared too and each joint's pose is `MatBlend(prev, current, blend)` — the old class's pose is
  built only for the ~0.1 s the blend runs. `REG2_3D_PEDSYNC=1` logs `weapon <class> (from <class>, <blend>)`.

**Measured.** Run: travel 0.107 → 0.119, flight 1.3 → 1.5 cm, slip 54 → 46 %; strips `pedpose.py run` before/after
show the longer stride and the trailing heel kicking up behind. Weapon: blend 0.06 → 0.94 in 15 rendered frames at
144 fps (0→1, unarmed → pistol), previously an instant cut; the hidden street run is clean.

## Turn 937 — the Tank's and the Big Bug's interior shell ceilings reach the doorway's top edge

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_{008,038,054}.glb`
- **Verified:** `--insides` 0.955 → **0.958** trim, 245 paint cells, 67 → **41** see-through, 93 → **95/165** doors at >= 0.95; 054 Tank 0.833 → **1.000** (16 → 0 see-through), 038 Big Bug 0.870 → **0.978** (10 → 0); `--intersect` 0, `--overlaps` 0, `--doubles` 0, `--doors` clean, carcheck 83 cars 0 flagged (plan 0.9574), `--slivers` 18 779, fleet 546 200 tri / 468 462 vert, `test_build_car.py` 40 ok

**Problem.** Two interior shells ended a band below the doorway's own top edge, so the last row of the opening looked
through the body (open item 43 P8, the smallest of the see-through list):
- the **Tank** (054) shell's ceiling was one flat height at 0.88 of the hull (`min(door_y1, car_height * 0.88)`,
  0.443) while the hatch's top edge (`door_y1 = car_height * 0.94`) runs 3 cm higher: 8 see-through cells per hatch
  (16 in all, `--insides` 0.833);
- the **Big Bug** (038, `build_beetle`) shell's ceiling stopped at `int_y1` (= the belt, 0.2463) while the door is cut
  on face midpoints (`y <= belt`), so the panel's own top band reaches the dome's first ring above the belt — the
  doorway's top row stands 8 mm over the ceiling: 5 see-through cells per door (10 in all, 0.870).

**Fix.** `build_car.py`:
- `build_tank`: the shell takes `top_at=_tank_ceil` = `min(door_y1 - 0.004, hull_top_y(z) - 0.012)` (the hull's own
  top line per z, the t927/t931 shell-ceiling rule) instead of the flat `car_height * 0.88` cap;
- `build_beetle`: `int_y1` is raised to the first dome-ring vertex above its old value over the doorway
  (`min(y for y in ring if y > int_y1) + 0.001`, the largest over the rings inside the door span), so the shell's
  wall backs the panel's top band. The ceiling is computed once per ring, not per update (mutating `int_y1` inside
  the loop walked the ceiling up to the roof, 25 crossings).

**Measured.** 054 Tank: 0.833 → **1.000** (16 → 0 see-through, 4 paint cells gone), 038 Big Bug: 0.870 → **0.978**
(10 → 0 see-through; its 2 paint cells stay — the tub's deck behind the doorway, open item 43 P8a), 008 Bug: ceiling
raised too, metrics unchanged (1.000, no crossings). Fleet: trim **0.955 → 0.958**, paint cells 245 (unchanged),
see-through **67 → 41**, 93 → **95/165** doors at >= 0.95. No `--intersect` pair, `--overlaps` 0, `--doubles` 0,
`--doors` clean, plan IoU 0.9574 unchanged, `--slivers` 18 779 and the fleet's triangle/vertex counts unchanged
(only y positions of existing rows moved), `test_build_car.py` 40 ok.

Left of the see-through list: 036 Schmidt 17 cells, 001 Wellard 6, 046 Stinger 4 — all the **deck behind the doorway**
(the belt band, P8a): the tub's deck is body paint and below the belt at the flank, so the doorway looks onto it.
The t928 recipe (dark deck + dark skirt on the *warped* z) needs `windscreen_warp` moved above the tub loft.

## Turn 938 — the mannequin as the base body: slimmer hips, armpit webbing, bare feet with toes, face detail

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_{000,158,316}.glb`, `tools/models/modelsheet.py`, `docs-3d/README-3D.md`, `docs-3d/models-kb/06-peds.md`, `docs-3d/models-kb/README.md`
- **Verified:** 3 peds 58 789 → **60 989** tris / 102 → **106** materials (only the mannequin changed: `ped_mannequin` 9 772 + new `ped_mannequin_eye` 280, `_iris` 144, `_brow` 288, `_lip` 376 = **10 860** visible; every other material identical); mannequin width at the hip rows 0.048 → **0.042** (0.046 chest), min y 0.0, size 0.150 × 0.402 × 0.092; 0 degenerate, 12 inverted-winding, 292 open edges; hidden bil run `REG2_3D_TESTPED=26`: `[testped] remap 26 mannequin: outfit 0x802`, `[models3d] 149 models, 783 817 triangles, 0 failed` — screenshot shows eyes/brows/lips, slim waist/hips, armpit webs, bare feet with toes

**Problem.** The user: "popraw bioda, żeby były bardziej smukłe, popraw pachy bo są dziury, popraw stopy, dodaj detale twarzy" and "przygotuj to jako bazowy model postaci, a ubrania będziemy nakładać osobno" — the mannequin (t934/t935) had: hips 0.048 half width (wider than the 0.046 chest, the trousers' 1.7 mm margin on a 0.94 thigh shell), a pair of dark slivers at the hip sides where the thigh loft's top poked through the 14-gon shell, an open slit between the arm (the 0.84 bare arm, cut to fit under sleeves) and the torso from under the shoulder down the chest, the low shoe on a boot-sized sole slab with trouser-hem cuffs, and a blank face (no eyes, brows or lips).

**Fix.** `build_ped.py`:
- `loft` returns its faces; the long-sleeve arm loft is captured (`SLEEVE_ARM_FACES`), the ankle hems (`HEM_FACES`).
- Mannequin copy: arms from the sleeve's arm loft (fuller deltoid and forearm); hems, low shoe and sole dropped; face detail copied into `ped_mannequin_eye` (EYE), `_iris` (IRIS, PUPIL), `_brow` (HAIR — brows/lashes), `_lip` (`ped_lip_f0`, `ped_seam_f0`); four new materials in MATERIALS/MATERIAL_BASE/MATERIAL_PBR and in modelsheet's colours.
- Slimmer hips: `_mannequin_slim(y)` scales the lower-body copies horizontally about the centre line (1.0 at the waist ring, 0.86 (`MANNEQUIN_SLIM`) 6 mm below), legs extra 4.5 % (`_mannequin_leg`) over their top 25 mm so the thigh top stays inside the hip shell (no sliver).
- Armpit webbing: a vertical fillet (8 rows under the arm's top ring, 10 sides) whose ring quotes `torso_section` and `_mannequin_arm_ring` at each depth so it sinks into both surfaces, weights blend torso → arm across its width.
- Bare feet: a loft per foot (9 stations heel → toe, 14 sides, underside on `-ground_lift`, ring half height `radius` with `width = hw/hy` — the horizontal loft's ring plane is (x, y)) whose instep swallows the leg's open bottom ring, plus five toe spheres (big toe inboard).

**Measured.** 3 peds 58 789 → 60 989 tris, 102 → 106 materials; build 1 verts 35 799 → 37 053; only the mannequin materials changed (`ped_mannequin` 8 660 → 9 772, new eye 280 / iris 144 / brow 288 / lip 376); hip width 0.0483 → 0.0420, chest 0.0463; sheet: 0 degenerate, 12 inverted-winding, 292 open edges, min y 0.0, size 0.150 × 0.402 × 0.092; `modelsheet` face crop shows brows/eyes/lips, shoulder crop the filled armpit, side crop the bare foot; hidden run 149 models / 783 817 tris / 0 failed.

## Turn 939 — the level's 3D preparation (models, the map's bake, the top-down sun map) runs on the loading screen

- **Date:** 2026-12-26
- **Area:** renderer
- **Files:** `port/3D/frame3d.cpp`, `port/3D/frame3d.hpp`, `port/src/loading.cpp`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** Vulkan, user's registry (2D top-down, MODERN lighting, 2560×1440), `REG2_3D_NOPRELOAD=1` A/B in one
  build: `[gameprof-spike] frame 0` **1034.66 → 71.83 ms** (grids 929.66 → 0.04, map 7.99 → 7.03, present 55.61 →
  23.00, hud 41.38 → 41.76); `[stream] preload 952.0 ms: models 29.2, bake 737.1, programs 3.4, sun map 182.2`;
  3D view (`port_view_3d=1`): frame 0 **984.04 → 206.53 ms** (preload 808.2 ms: models 29.9, bake 774.9, programs 3.4,
  sun map 0.0); bake numbers unchanged (`bake level 0..7` 5382 / 81236 / 78121 / 77901 / 53302 / 34348 / 18959 / 0,
  `world baked: 358045 triangles, 932 tiles`); hold path (`REG2_3D_LOADINGHOLD=900`): `Loading: done, hold 900 ms` →
  preload 982.4 ms → frame 0 71.25 ms; OpenGL renderer (`port_3d_renderer=0`): frame 0 **819.41 → 59.66 ms**
  (preload 826.3 ms: models 30.5, bake 790.8, programs 3.5, sun map 1.5); day and 22:00 screenshots vs the no-preload
  run: mean |diff| 1.86 / 1.94 of 255 (traffic timing only), same picture

**Problem.** The user: "chciałbym aby shadery ładowały się na etapie ładowania gry, a nie już po załadowaniu, bo widać
przeskok". After `Loading: done` the level's first frame carried all of the 3D layer's one-time work in one go:
`BakeWorld` (`[stream] level: bake 178.6 ms, world build 424.3 ms, minimap 144.4 ms`), the addons' 149 models
(29 ms) and the atlases, the model/sprite programs, and the top-down sun map — on the Vulkan path a shadow-only shot
(`[vk3d] world shadows: far 1024` + `[vk3d] shaders loaded from …`). Measured on the user's registry: frame 0 drew
in 1120–1366 ms with the loading picture already gone (and the video mode had just switched), frames 1+ in 13–15 ms.

**Fix.** `PortFrame3D::PreloadLevel()` (`frame3d.cpp`, declared in `frame3d.hpp`) runs the level's preparation in the
order the first frame used to: `EnsureModelsLoaded()` (the `!sTried` block of `PresentTpp` — `Load(".")`, the sprite
stand-ins, the sprite loader, the build/drive-keys log lines — extracted so both callers share it), `BakeWorld()`,
`PortModels3DDraw::Ensure(PortPass3D::Funcs())` (the model and sprite programs and the atlases; the model program is
built only once the models are in, hence the order) and, when the level starts in the top-down view,
`TopDownLighting()` — the same call the game's renderer makes at the start of its first scene, so the sun's map (and
on Vulkan the `far 1024` shadow shot) is made for the box and sun the first frame will ask for and the frame finds it
cached. `Finish()` (`port/src/loading.cpp`) calls it once `sActive = false`, right after `Loading: done`: nothing is
flipped, so the finished loading picture stays on the screen while it runs. `PreloadLevel` sets `gViewCamera` to
`gGame_0x40->mDrawPlayer->mViewCamera` first — `Game::Draw` sets it every frame and `MapRenderer::PortBeginLayer`
reads the camera's height and screen scale off it (without it the bake dereferenced a null camera); it bails out
without a map, a camera or a renderer target, and in the classic 2D lighting mode with the 3D view off. The 3D view
skips `TopDownLighting` (it draws its own maps). `[stream] preload %.1f ms: models …, bake …, programs …, sun map …`
prints the split; `REG2_3D_NOPRELOAD=1` keeps the old first-frame path for the A/B.

**Measured.** Per the Verified block: ~0.96 s of the first frame's ~1.03 s moved into the loading screen (the loading
screen is that much longer, the level starts 14× sooner on the first frame); what is left in frame 0 is the game's own
first-frame work (present 23 ms = the first full Vulkan frame, hud 41 ms = the first HUD glyphs, map 7 ms). The bake
is bit-identical to the old one (same triangle counts per level, `358045 triangles, 932 tiles`), so the preload's
camera state does not change the captured world. In the 3D view the remaining 206 ms is the first Vulkan frame with
the models (shadow maps 8192/4096, model pipeline, the shared frame), left for a later turn.

## Turn 940 — the two vehicle atlases: every car in its default paint, and the cars with all their paint variants

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/atlas/car_atlas.py`, `tools/README.md`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `atlas_pojazdy.png` **1412×2580** (83 cars, 83 rects); `atlas_pojazdy_lakiery.png` **3318×9594**
  (52 cars, 585 variants + 52 default = **637** rects); `CARI` parse vs `assets/specs/cars/cars.json`: 83 records,
  0 mismatches (sprite / w / h / remaps); `ste`/`wil`/`bil.sty` `CARI` byte-identical; `PALB` car remaps
  base **3081**, count **37** (`p3081..p3117` = `r0..r36`); 3 shared sprites (13: 14/84, 20: 23/24/25/26/85,
  61: 67/68); 31 cars `num_remaps = 0`

**Problem.** The user: "potrzebuje 2 atlasy pojazdów, jeden to wszystkie auta z domyślnym lakierowaniem a drugi to
tylko auta ze wszystkimi wariantami lakieru." The `atlas_car` dump holds every car at its own palette (`p2_r0`) and
at all 37 `car_remaps_3` palettes (`car_<sprite>_p3081..3117_r<r>`), but nothing linked a car to the palettes the
game actually paints it with and laid the two sets out for viewing.

**Fix.** `tools/atlas/car_atlas.py` (new): `parse_car_table` reads the style's `CARI` chunk the way
`gtx_0x106C::BuildCarInfoContainer` (`Source/gtx_0x106C.cpp:355`) walks it — 14-byte header, `num_remaps` remap
bytes, `num_doors` + two-byte door records, `sprite` byte is a "new sprite" flag turned into the running index — and
returns per car the sprite, table `w`/`h`, `num_remaps` and the `remap[]` list; `PALB` (`virtual_offsets` set 2)
gives the `car_remaps_3` base (3081) and count (37). Names come from `tools/cars/vehicle_types.py` (`VEHICLES`).
- **`atlas_pojazdy.png`** — all 83 car models in the default paint: `car_<sprite>_p2_r0` (the sprite's own palette
  `sprites_2`, what `Sprite::SetPaletteSprites()` restores, `Source/sprite.hpp:346`), grid of 10 columns in
  `car_model_enum` order, each cell labelled `#model Name` + `sprite <n> · <w>×<h> px` (table size). The 3 shared
  sprites appear once per model (the dump's sprite index is the car table's cumulative one, not the model id: sprite
  12 = Minx, 11 = Cop Car, ...).
- **`atlas_pojazdy_lakiery.png`** — only the 52 cars with `car_info::num_remaps > 0`: one row per car, the default
  cell first (`domyślny p2_r0`, green), then every `car_info::remap[]` entry in list order (`rN` = palette N of
  `car_remaps_3`, `p3081+N` under it) — the order `Car::AssignRandomRemap` (`Source/Car.cpp:2228`) rolls:
  `rng % (num_remaps + 1)` → `SetRemap(remap[idx])`, or `SetPaletteSprites()` when it lands on `num_remaps`
  (1/(n+1) each). Left of each row: model, name, sprite, table size, variant count and the `remap[]` list.
- Each atlas is written with a `.md` (tables + the code references: `AssignRandomRemap`, gang car remap
  `Car.cpp:7799`, respray `Car::ResprayOrCleanPlates` `Car.cpp:6470` with `has_remaps()` = `num_remaps > 1`) and a
  `.json` (every placed rectangle + the mapping tables). `--scale` (default 2) and `--which all|cars|variants`.

**Measured.** Default atlas 83 rects (77 distinct sprites, 3 shared groups), ×2 sprites in 10×9 grid; variants atlas
52 rows × up to 21 cells (Romero, Shark: 20 variants + default), 637 rects; `remap[]` usage 3..25 cars per palette
(`r36` = 3: G4 Bank Van, Cop Car, SWAT Van — one-entry lists, so `has_remaps()` = false and the respray shop cannot
repaint them). Both PNGs + `.md` + `.json` generated from `build/atlas-dump` + `ste.sty` into
`/mnt/Storage/Games/GTA 2/tmp/atlas-pojazdy/` (6 files).

## Turn 941 — why the Hot Dog Van repeats 5 times: HOTDOG_D1..D4 are physics profiles, not paint variants

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/atlas/car_atlas.py`, `docs-3d/STATUS-3D.md`
- **Verified:** `CARI` for #23 / #24 / #25 / #26 / #85: all `num_remaps = 0`, `sprite` flag 1 only on #23 (24, 25,
  26, 85 point at sprite 20); `nyc.gci` handling differs per dummy (D1 mass 16, thrust 0.100, max_speed 0.238;
  D2 turbo 1, mass 16.288, max_speed 0.482; D3 mass 8, value 50, thrust 0.080; D4 mass 45, thrust 0.617,
  max_speed 0.639); atlases regenerated, same **1412×2580** / **3318×9594**

**Problem.** The user: "dlaczego hot-dog van ma 5 wariantów?" — the default atlas shows 5 cars on the Hot Dog Van's
sprite 20 (and the atlas header line named the group "Hot Dog Van + dummies + Karma Bus", which is wrong: the
dummies are 1..4, Karma Bus has its own sprite 26). These are not paint variants of the van.

**Fix.** `car_atlas.py`: the default atlas header line now reads "Hot Dog Van + Hot Dog Dummy 1..4"; the
`atlas_pojazdy.md` shared-sprite section and the `atlas_pojazdy_lakiery.md` skipped list explain the group:
`Hot Dog Dummy 1..4` (24, 25, 26, 85 = `car_model_enum::HOTDOG_D1..D4`, `Source/enums.hpp:91-93,152`) are **physics
profiles** — `Car::GetCarModelForPhysics` (`Source/Car.cpp:2249`) returns them in place of the car's own model id to
pick its `car_info` + `nyc.gci` handling (`CarPhysics::SetCurrentCarInfoAndModelPhysics`,
`Source/CarPhysics.cpp:3671`): D1 = non-player-driven traffic and chase cars (`mFollowingRoute`), D2 = SWAT Van,
Gun Jeep, Cop Car, Edsel FBI, Jeep, D3 = a car scaled below full size (`mScale < 1`), D4 = `IsTank()`. The dummy
records set the `sprite` flag 0 (inherit the previous car's sprite = 20) and `num_remaps = 0`, and differ only in
table size (44×86, 44×86, 30×58, 46×81) and handling — the game never draws their sprite.

**Measured.** Both atlases regenerated into `/mnt/Storage/Games/GTA 2/tmp/atlas-pojazdy/` (sizes unchanged; only the
header line and the descriptions changed).

## Turn 942 — the pedestrian GLBs rebuilt from the scanned character

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `tools/models/blender/build_ped_scan.py`, `tools/models/blender/save_ped_src.py`,
  `tools/models/peds.py`, `tools/models/build_models.py`, `assets/models/peds/ped_000.glb`,
  `assets/models/peds/ped_158.glb`, `assets/models/peds/ped_316.glb`,
  `assets/models/peds/src/human_src.blend`, `docs-3d/README-3D.md`
- **Verified:** `peds.py --dump-spec` → `ped_spec.json` unchanged (47 bones); Blender 5.3.1 `build_ped_scan.py` on
  builds 0/1/2: 25 449 verts, 50 618 tris, 9 materials (`ped_skin, ped_pants, ped_shoes, ped_sole, ped_shirt,
  ped_hair, ped_eye, ped_iris, ped_pupil`), 47 joints, heights 0.425 / 0.412 / 0.438 units; hidden game
  (`REG2_3D_HIDDEN=1`, `bil`) loaded 152 models and drew the player and a walking NPC with the new body (screenshots
  via `tools/audit/gameapi.py`)

**Problem.** The ped builder changed: `ped_000/158/316.glb` are now built by `tools/models/blender/build_ped_scan.py`
from the scanned character in `assets/models/peds/src/human_src.blend` (saved by `save_ped_src.py`), while
`peds.py` only dumps the spec; the previous `.glb`s were still the procedural body from `build_ped.py`.

**Fix.** Re-ran the spec dump (`tools/models/peds.py --dump-spec assets/specs/peds/ped_spec.json`, byte-identical)
and the three builders by hand (`blender -b --factory-startup --python-exit-code 1 --python
tools/models/blender/build_ped_scan.py -- assets/specs/peds/ped_spec.json assets/models/peds/ped_<NNN>.glb <0|1|2>`),
copied the files into `release/release-linux/assets` with the `reg2_assets` target, removed the stale
`assets/models/peds/backup/` copies (old models stay in git history), and updated README-3D to name
`build_ped_scan.py` in the build pipeline and the ped-layer section.
The scan build carries only the default outfit's 9 materials — the clothing layers of `build_ped.py` (`ped_jacket`,
`ped_vest`, sleeves, `ped_mannequin` …) are not in these GLBs yet, so the NEKKID cheat's mannequin look has no
`ped_mannequin` part to draw.

**Measured.** Old procedural GLBs: 60 989 tris, 106 materials each (182 967 tris total). New scan GLBs: 50 618 tris,
9 materials each (151 854 tris total); in-game hidden run (`bil`, `tp 44.5 102`, TPP) — player and NPC rendered from
the new files, no load errors.

## Turn 943 — the livery's common part measured from the paint-variant atlas

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/cars/car_livery_common.py`, `assets/specs/cars/car_livery_common.json`,
  `assets/specs/cars/car_livery_common.png`, `assets/specs/cars/car_livery_common.rgba`,
  `assets/specs/cars/car_livery_specs.md`
- **Verified:** the tool re-run into a scratch folder writes the json, the raw mask and the review sheet
  byte-identical to the checked-in ones (`cmp`); 50 sprites / 52 cars / 587 variants over the 1024 × 1184
  `atlas_pojazdy_lakiery` canvas; 4 sprites are `lowerBound` (4, 11, 22, 46 — the default plus one remap);
  `commonPx > 0` on six sprites (4 2 476, 7 32, 11 1 948, 18 144, 46 4 812, 60 888); alpha mismatches 0;
  the cross-check table has 50 rows

**Problem.** The game paints a car in the engine: the lacquer palette entries (`p3081..p3117` of the style file's
CARI remap) are recoloured per livery, so a model (or a sheet) must not bake the default livery's paint colour.
The heuristics that guess where the lacquer is (`spriteanalysis.material_posterior`, the runtime
`PortCarLivery::Analyze`) have no ground truth to be checked against.

**Fix.** `tools/cars/car_livery_common.py` compares the livery-variant cells of the vehicle atlas pixel by pixel
against the default cell: `lacquer(p)` = opaque and ANY variant differs at p; `common(p)` = opaque and EVERY
variant equals the default at p. Outputs: the RGBA mask atlas (R = lacquer, G = common, A = opaque), a per-sprite
json (sheet rect, cars sharing the sprite, pixel counts, variants, remaps, median lacquer colour per variant), a
review sheet (default art | mask | common-only art | recoloured) and `car_livery_specs.md`
(`body_px` vs lacquer, `materials.paint` vs lacquer per car — the 52 rows show the spec's `body_px` matches the
measured lacquer wherever the sprite has no common part; the SWAT Van 46 is the largest common part, 4 812 px).

## Turn 944 — the rear screen follows the measured band and fills the rake; the V-tails keep their stop

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/cars/spritescan.py` (`_glass_band(..., rear=True)`), `tools/models/blender/build_car.py`
  (`rear_arc`, `rw_arched`, the rear rings of the three-box cabin, `rw_taper_plan`, `rw_glass_start`),
  `assets/specs/cars/car_spec_000|002|005|013|035|039|040|044|046|047|048|049|050|051|053|056|057|062|070.json`,
  39 `assets/models/cars/car_*.glb` rebuilt
- **Verified:** full fleet rebuild 83 / 83 (`--factory-startup`, 0 failures), git shows **39** .glb and **19** .spec
  files changed — the rebuilt fleet reproduces exactly that set. carcheck **83 cars, 0 flagged**, plan mean
  **0.9574** (min 0.9048 SWAT Van 52, max 0.9887 Eddy 14 — unchanged); overhangs **0/83**; `--doors` clean;
  `--insides` 0.958 trim / 245 paint / 41 see-through / 95 of 165 (unchanged); `--intersect` **0**;
  `--overlaps` **0**; `--doubles` **0**; `--slivers` 18 779 → **18 851** (+72); `test_build_car.py` **40 ok** + the
  one expected `mesh: non-manifold edges N`; fleet **549 632 tri / 470 495 vert** (was 546 200 / 468 462,
  +3 432 tri / +2 033 vert)

**Problem.** The windscreen got its measured `arc` in t900 and runs the whole rake since t902, but the rear screen
was still a straight trapezoid: `rear_band` carried no profile and `rw_glass_start` stopped at 82 % of its rake,
leaving an 18 % painted brow the sprite does not draw. Only 7 of the 20 measured rear bands are V-shaped
(`rear_wedge`, apex past the band rows); the rest are plain three-box rear screens.

**Fix.** `spritescan._glass_band(rear=True)` measures the rear band's profile from the boot end to the roof (the
same six cumulative shares as the windscreen; `arc[0]` is the boot-end share, `arc[-1]` = 1.0 at the roof), and the
19 specs that did not carry one got `rear_band.arc` (019 already had it). In `build_threebox`:
`rw_arc = band['arc']`, `rw_arched = len(rw_arc) >= 3 and rw_arc[0] < 0.97 and not bubble`; the rear rings of the
cabin use **7** stations with `plan = rear_arc(1 - t)` (the windscreen uses 9 — see the rejected alternative), the
rear pane gets `taper_fn = rw_taper_plan` (the same plan narrowing), and `rw_glass_start = lerp(rear_window_base,
roof_back, 0.82 if (bubble or rear_wedge) else 1.0)` — the bubble canopy is lofted into the roof, and the V-tail's
pane narrows to the apex by the sprite's own taper and folded at its top on the last ring when laid up to the roof
edge (Benson 035, 1 `car_glass` overlap pair in the first rebuild, back to 0 with the 82 % stop). 12 cars build
with the arched rear screen (002 019 039 040 044 047 049 050 051 053 056 057), the 7 V-tails and the bubble 046
keep their flat pane, and the 27 plain three-box rear screens get the whole rake without a profile.

**Rejected alternatives.** Nine stations for the rear rings (the windscreen's count): `--slivers` 18 996 (+217 over
the baseline) and no visible gain over seven — the extra needles land in `car_paint` on the roof rail / C pillar
where the arc narrows the rings. Four stations with the arc plan measure the same slivers as seven on car_039
(205) and lose the arc between stations. Dropping the arc plan (`plan = 1.0`, seven stations) measures 193 vs the
194 of HEAD on car_039 but 188 vs 173 on car_057 — the probe shows the arc plan is where the +72 needle cells come
from; accepted and recorded here as the stated reason for the sliver delta. Keeping the 82 % stop on every car
(the t944 pane, no wedge exception) re-measures 1 overlap pair on car_035 — the wedge stop is the fix, not a
preference.

**Left.** Onebox / cabbox screens: `ws_t1 = 0.74` of the rake in `build_onebox` and the bubble's 0.80 stay as
they are (P6's remaining half).

## Turn 945 — build_car.py builds straight into the open Blender scene (build_car_inscene.py)

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car_inscene.py` (new), `docs-3d/STATUS-3D.md`
- **Verified:** in-scene build of car_011 (5512 tris, dims 0.625×1.984×0.788, 0.27 s) and car_027 (7804 tris, 0.30 s) into the `Cars` collection; rebuilding car_011 replaces its object; 45 shared `car_*` materials, no `.001` duplicates; no temp GLB left.

**Problem.** The plugin's agent rebuilds cars with `blender -b … build_car.py spec out.glb` and only a GLB lands on
disk; to work on the model in the user's Blender window the file had to be imported back. `build_car.py` runs top
to bottom at import (argv, factory reset, geometry, export), so it can't simply be called from an open session.

**Fix.** `tools/models/blender/build_car_inscene.py`: runs `build_car.py` on a temporary GLB path with three
targeted text substitutions — `read_factory_settings` kept out (the open scene survives), the export call
stubbed to a marker file (the generator's own export check still passes) and the export selection skipped.
The built `Car` object is renamed `car_NNN <name>`, tagged `reg2_car`/`reg2_spec`, moved into the `Cars`
collection, a rerun replaces the previous object of that car, and the mesh is re-pointed at the `car_*`
materials already in the file so all in-scene cars share one palette. Use: `exec(open(...).read())` in the
open session (through the plugin's `run_python`) or `blender -b --python … -- <spec.json> [collection]`.

**Measured.** car_011: 5512 tris in 0.27 s; car_027: 7804 tris in 0.30 s; second build of 011 replaces its
object (collection still 2 objects, material count unchanged at 45, no suffixed copies).

## Turn 946 — car_vision.py + reg2-car-fix skill: a number for "how close is the car to its sprite"

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/audit/car_vision.py` (new), `.blender_ai/skills/reg2-car-fix/SKILL.md` (new), `docs-3d/STATUS-3D.md`
- **Verified:** `car_vision.py --only car_011` renders the ortho side view (256 px RGBA) and prints the silhouette profile per station; JSON parses; missing sprite mode prints render/profile/aspect.

**Problem.** The agent could only steer by sliver/overlap counts, which say nothing about whether a car
looks like its sprite, so "improve the model" had no measurable success.

**Fix.** `tools/audit/car_vision.py` renders the car's orthographic side view headless (workbench, transparent
film) and extracts the silhouette's half width per station (share of the art width, 12 stations by default);
with `--sprite <png>` it reports `profile_delta_pct`, `score = 100 - 2*delta` and both aspects — a number the
agent can move. `.blender_ai/skills/reg2-car-fix/SKILL.md` (read by the plugin's project skills) writes the
loop down: analyze_sprite → build_car_inscene in the open scene → car_vision with the sprite → capture_viewport
/compare_view → fix one thing → carcheck + audit_car_models → report numbers. Note: `car_spec` half widths are
plan (top view), so the side silhouette is compared with the sprite, not with the spec.

**Measured.** car_011 side render 256 px, art profile computed, aspect printed; run time ~1 s (one Blender
start per car).

## Turn 947 — the scan ped models reverted: the procedural layered body is back

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`, `assets/models/peds/ped_316.glb`,
  `tools/models/peds.py`, `tools/models/build_models.py`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** restored GLBs byte-identical to 6fa3b18ca (sha1 3a8013a8… for ped_158): **60 989 tris, 106 materials
  (incl. `ped_jacket`, `ped_mannequin`), 47 joints** each; `peds.py`/`build_models.py` compile; hidden game
  (`bil`, `tp 44.5 102`, TPP) shows the player in the black leather jacket, rolled sleeves, belt, boots and holster

**Problem.** The user: "wpadły nowe modele npc, ale są okropne, popraw twarze i animacje, model się zniekształca
przy animacjach. są dziury w ubraniach, gdzie jest kurtka na bohatera gry jaka była poprzednio?" — the turn 942
scan GLBs carry only the plain T-shirt/jeans default outfit (9 materials), so the hero's leather jacket, every
clothing layer and the mannequin disappeared, and the single scanned skin collapsed in the walk/run poses.

**Fix.** Reverted the three `ped_*.glb` to the last procedural build (6fa3b18ca, turn 938), reverted `peds.py`
(writes the GLBs again) and `build_models.py` (calls `build_ped.py` again) to the same commit; README-3D ped
sections restored and noted that `build_ped_scan.py` / `human_src.blend` stay in the repo as an unused experiment.
Copied the restored GLBs into `release/release-linux/assets/models/peds/`.

**Measured.** Before (t942 scan GLBs): 50 618 tris, 9 mats, no jacket. After: 60 989 tris, 106 mats, player in the
leather jacket in game.

## Turn 948 — the belt strip: the deck and the cabin's skirt over a doorway are dark, and the cabin's foot is no longer warped

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (42 rebuilt)
- **Verified:** clean fleet (HEAD-built vs patched, same builder otherwise): `--insides` 0.9584 → **0.9904** trim, 245 → **21** paint cells, 41 → 45 see-through, doors with trim share >= 0.95 127 → **155/165** (clean doors, the
  `--insides` summary line: 95 → **127/165**); `--intersect` 0 (both), `--overlaps` 0, `--doubles` 0, `--doors` clean, `--slivers` 18 851 → **18 757**, triangles 549 632 (equal), vertices 470 495 → 472 494; carcheck 83 cars 0 flagged (plan 0.9574, min 0.9048); `test_build_car.py` 40 ok

**Problem.** Open item 43 P8a — the last strip of the doorway: through an open door the last row above the tub's
interior shell showed the **deck** (body paint) and the **cabin's skirt** (band -1, paint), not trim. 245 of the
fleet's 6 878 doorway cells were body paint (20 cars: 010/012/016/018/028/029/050/051/056 16 cells each, 032 18, 001
10, 083 12, 037 10, 035/053/071 8, 005 4, 031/040 2). t903 refused the change because darkening the deck alone cut
the cabin's skirt (which dives through the deck at the lid edge: 130 pairs on the A-Type) and t928's recipe (both
dark, tested on the warped z) left 2-4 `--intersect` pairs per car: the cabin loft is warped by the windscreen bow
and the tub is not, so their door rings and their trim/paint boundaries never lined up.

**Fix.** `build_car.py`:
- **the deck**: `tub_material` — the tub's top skin inboard of the lid's edge (`|x| <= tub_half * tub_top_scale`)
  inside a doorway is `TRIM` (it is the cabin floor), the outboard shoulder stays the door as before;
- **the skirt**: `cabin_material` (glass_panels) — band -1 with `|n.x| > 0.2` (the wall and its under-turn) inside a
  doorway is `TRIM`;
- **the cabin's end caps** (`cabin_cap_material`, the loft's `cap_material_of`): below the belt inside a doorway
  `TRIM` (the caps are buried in the tub; at the doorway's front the opening looks onto one);
- **the warp**: `cabin_bow_warp(x, y, z)` — the bow below the belt is 0 (the skirt follows the unwarped tub);
  `loft()` and `loft_dome()` now pass the vertex's own y to a warp taking three arguments (`warp_z(x, z, y)`), and
  `loft_sheet_warp` passes the wall's y at the sampled column so a pane laid on a y-aware-warped loft agrees with
  it;
- **`with_stations`**: a station already standing within 0.1 mm of a requested z is *moved* onto it instead of being
  skipped — the tub skipped a door ring the cabin inserted on the T-Rex, leaving the two rings 0.07 mm apart and the
  deck's paint quad and the skirt's trim quad cutting each other there (2 pairs);
- the canopy shapes (`shape` hypercar / bubble) keep their old deck and skirt: under a warped dome the darkening
  gave back no trim cell while cutting the dome's skirt with the deck's edge (4 pairs on the Stinger).
- `audit_car_models.py` unchanged.

**Measured.** Per car (`--insides`, before → after): 010 0.906 → 1.000, 012 0.875 → 1.000, 016 0.830 → 1.000, 018
0.905 → 1.000, 028 0.897 → 1.000, 029 0.833 → 1.000, 050/051 0.902 → 1.000, 053 0.905 → 1.000, 056 0.900 → 1.000,
071 0.905 → 1.000, 005 0.943 → 1.000, 031 0.974 → 1.000, 035 0.907 → 1.000, 037 0.886 → 1.000, 083 0.841 → 0.977,
032 0.877 → 0.959, 001 0.814 → 0.930 (its 6 see-through stay: the deck behind the belt). Regressions: 040 0.971 →
0.944 — the unwarped skirt no longer covers the doorway's front edge at 4 sampled cells (was covered only by the
warped skirt): 0 → 4 see-through. Fleet: **155/165** doors with trim share >= 0.95 (was 127; clean doors 127/165,
was 95), paint cells **21** (was 245),
see-through 41 → 45. Geometry is otherwise identical (42 models differ, the same triangle count on every one; the
+2 000 vertices are the glTF splits where the dark faces meet paint). No crossing, overlap, double, sliver or door
regression; `--slivers` fell 94. Plan IoU unchanged.

## Turn 949 — ped boots, hands, fingers and face: a shaped boot, a clean grip hand, a human face

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`,
  `assets/models/peds/ped_316.glb`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** builds 0/1/2 with `build_ped.py`: **60 549 tris**, 106 materials, lowest vertex 0.0002 above the ground
  (sole), boot top 0.0892; `peds.py --dump-spec` byte-identical to `assets/specs/peds/ped_spec.json`; hidden game
  (`bil`, `tp 44.5 102`, TPP): `149 models, 782497 triangles, 0 failed`, the player in the jacket with the new boots
  and face; closeups rendered for the head (3 faces), hand (walk/rest), boots (flat and walk) and the low shoe

**Problem.** The user: "możesz poprawić te modele? popraw buty, ręce, palce i twarz" — the boot was a blob foot under
a 12-sided cylinder (a ragged seam at the ankle, the trouser leg through the shaft as a crown of spikes, lace boxes
floating off the round shaft), the open hand showed four knuckle beads on the back of the palm and four pointed
finger tips, the nose ran from the brow to the mouth as a thin blade and the mouth was half the face wide with fat
lipstick lips.

**Fix.** `build_ped.py`:
- **Shoes / boots**: one shell of horizontal sections (`shoe_shell`, `BOOT_SECTIONS` / `LOW_SECTIONS`): an egg-shaped
  superellipse plan per height (toe reach `F`, heel `B`, half width `W`, heel `taper`, power `p`), the boot's last
  section equal to the shaft's own ellipse so the shaft loft (`BOOT_SHAFT`, 22 sides, cuff to 0.0892) continues it
  with the same vertices — no ankle seam; heel counter vertical, instep and toe box shaped; sole built from the upper's
  plan as a welt slab (`sole_sections`); laces as four curved tubes hugging the shaft; the low shoe low under the hem.
  All anchored to `FOOT_GROUND = -ground_lift` so the soles stand on y = 0.
- **Hands / fingers**: the Hand-weighted knuckle spheres removed (the palm's rounded end and the fingers' own knuckle
  ring follow the bones instead), fingertips keep their width to the last ring (rounded, not pointed), thumb 10
  stations, slimmer, rounded tip.
- **Face**: nose shorter/lower and wider at the root (`FACE_SHAPES`, `nose_shell` depth 0.78), alae lower and nostrils
  in front; mouth half width 0.25 / 0.29 / 0.21 (was 0.34 / 0.40 / 0.29), lips thinner/flatter, seam at -0.0166
  (beard constants moved with it), brows thicker with the same slight scowl; short crop (hair 0) tighter with locks
  ending above the hairline.

**Measured.** Ped GLB 60 989 → 60 549 tris (106 materials); boot sole bottom -0.0000 → 0.0002 above the ground
(was floating 0.0196 in the first draft of the new shell until `FOOT_GROUND` was added); ankle seam gone (one welded
ring), lace tubes on the shaft surface, knuckle beads gone, nose length 18.5 → 12.8 mm, mouth width 21.4 → 15.7 mm
(shape 0, build 1).

## Turn 950 — the cabin interior shell starts where the cabin's top is 2 cm over the belt (the last of the t948 see-through)

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_{001,005,039,040}.glb` (4 rebuilt)
- **Verified:** fleet built from HEAD (`abfcdb860`) vs HEAD + this change: `--insides` 0.9904 → **0.9907** trim, 21 paint cells, 45 → **43** see-through, doors with trim share >= 0.95 155 → **157/165** (clean doors 127/165, unchanged); 040 0.944 → **0.972** (4 → 2 see-through); `--intersect` 0, `--overlaps` 0, `--doubles` 0, `--doors` clean, `--slivers` 18 757 → 18 773, triangles 549 632 → 549 728 (+96, the 4 cars' extra row), vertices 472 494 → 472 574; carcheck 83 cars 0 flagged (plan 0.9574, min 0.9048); `test_build_car.py` 40 ok

**Problem.** Open item 43 P8i: the t948 belt-strip change (the cabin's foot below the belt left unwarped so its trim
boundary falls on the tub's ring) opened 4 see-through cells on 040 — the warped skirt had been covering the
doorway's **front upper corner**, and the cabin's interior shell is trimmed where the cabin's own top is under
`belt + 0.03`, so on a doorway whose measured span starts ahead of the cabin (040: door z -0.119, the windscreen
base is ≈ -0.065 — the same on 001, door z 0.071 against the shell's 0.108) the shell began 1-2 cm too far back.
Measured (040): `_shell_top` is belt + 0.007 at z=-0.101, belt + 0.027 at -0.083, belt + 0.044 at -0.064; the
doorway's cells at z -0.072 and -0.046 were in front of the shell's own front row.

**Fix.** `build_car.py` `build_threebox`: the two `while` loops that trim the cabin shell's ends use
`belt + 0.02` instead of `belt + 0.03` (the shell may start where the cabin's top stands only 2 cm over the belt).

**Measured.** 040: 0.944 → **0.972** (2 of its 4 cells recovered; the remaining two are at z=-0.072, where the
cabin's top is still below belt + 2 cm — the doorway's corner there lies over the cowl and there is no cabin to
back it). 001 / 005 / 039 get one more shell row (+16, +32, +16 triangles); their trim share is unchanged (001
0.930: its 6 cells are the same front-corner class plus the arch lip at the rear bottom; 005/039 1.000). Fleet:
trim 0.9904 → **0.9907**, see-through 45 → **43**, share >= 0.95 **157/165**, paint cells 21 (unchanged). No
crossing, overlap, double or door flag; +96 triangles and +16 slivers from the longer shells; plan IoU unchanged.
An honest correction to turn 948's log: the "155/165 doors at >= 0.95" there is the share >= 0.95 count (127 before
t948); the `--insides` summary's **clean** door count (no paint and no see-through cell) went 95 → 127 in t948 and
is 127 now.

## Turn 951 — the hypercar's deck and dome skirt over a doorway are trim (036 Schmidt)

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_036.glb` (1 rebuilt)
- **Verified:** fleet built from HEAD vs HEAD + this change: `--insides` 0.9907 → **0.9911** trim, 21 → **18** paint cells, 43 see-through (unchanged), 036 0.861 → **0.882** (paint 3 → 0); `--intersect` 0, `--overlaps` 0, `--doubles` 0, `--doors` clean, `--slivers` 18 773, triangles 549 728, vertices 472 574 → 472 624, carcheck 83 cars 0 flagged (plan 0.9574, min 0.9048), `test_build_car.py` 40 ok

**Problem.** Open item 43 P8h: the **hypercar** (036 Schmidt, the teardrop canopy) doorway still showed the tub's
**deck as paint** at its belt row (3 cells in all). t948 had excluded the canopy shapes from the belt rule: the dark
deck alone produced 224 `car_paint/car_trim` pairs on the Schmidt.

**Fix.** Those pairs were the **paint skirt of the dome** (the arch section running down below the belt) crossing the
deck — a pre-existing overlap the audit could not see while both faces were paint. `build_car.py`:
- `_belt_dark` now excludes only the **bubble** (`shape not in ("bubble",)`), so the hypercar's deck inside a
  doorway is `TRIM` as on every other three-box body (t948);
- `cabin_material`, canopy branch: the dome's skirt below the belt (`y <= belt`, `|n.x| > 0.2`) inside a doorway is
  `TRIM` (the same rule the glass-panel cabins got in t948), so both sides of the overlap are trim and the pairs
  stop being a paint/trim crossing.
The bubble (046 Stinger) is left as it was: with its warped dome the two rules gave no trim cell back and 4
`car_paint/car_trim` pairs.

**Measured.** 036: trim 0.861 → **0.882**, paint cells 3 → **0**, `--intersect` **0** (from 224 with the deck rule
alone), overlaps 0, doubles 0, slivers unchanged (425), triangles unchanged (the faces only changed material),
vertices +50 (the glTF splits at the new trim/paint boundary). Fleet: trim **0.9911**, paint **18** (was 21),
see-through 43, fleet triangles/vertices 549 728 / 472 624. Its 17 see-through cells stay: the belt row where the
deck's crown is the only surface (2 cells per door) and 4 cells per front door with nothing between the tub shell's
flat ceiling (0.194 — capped 12 mm under the deck at the shell's own narrow 5 cm width) and the dome's inner floor
(belt + 4 mm); a ceiling crowned like the deck needs a per-x `top_at` that `door_interior` does not have.

## Turn 952 — ped fingers shortened with their bones; face, hair and boot polish

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `tools/models/peds.py`, `assets/specs/peds/ped_spec.json`, `tools/models/blender/build_ped.py`,
  `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`, `assets/models/peds/ped_316.glb`,
  `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `peds.py --dump-spec`: 47 bones, only the 10 distal finger joints moved; builds 0/1/2 with
  `build_ped.py`: **62 996 tris**, 106 materials, 47 joints, lowest vertex 0.0000, build 158 height 0.4080;
  finger length Index 30.2 → 21.5 mm, Middle 30.6 → 22.0, Ring 29.7 → 21.3, Little 27.9 → 20.1 (72 %); hidden game
  (`bil`, `tp 44.5 102`, TPP): `149 models, 789838 triangles, 0 failed`, hero rendered with the new face, hand and
  boots; closeups rendered: head x4 views (3 faces, 8 face shapes, 4 beards, 9 hair styles), hand rest/walk, boots

**Problem.** The user: "popraw modele postaci, popraw twarz i dłonie, skróć palce wraz z kościmi" — the fingers
were 29–31 mm past a 20 mm palm (the hand read as a rake — the little finger as long as the middle one), the fist
had no knuckles or nails, the nose was still a flat blade with two lip-coloured nostril beads, the ear rims ended
in beads, the hair comb ridges and locks were too coarse and the boot's toe box and heel were plain.

**Fix.** `tools/models/peds.py` `_finger_bones`: the distal bone offsets shortened (`<Name>2` (−0.0096, −0.0026) →
(−0.0075, −0.0020), 9.95 → 7.76 mm; `Thumb2` (0.0045, −0.0055, −0.0010) → (0.0034, −0.0041, −0.0008)); spec
re-dumped. `build_ped.py`:
- **Fingers**: `PHALANX = 0.78` scales every station past the knuckle (station 2, the `<Name>1` bone) toward it; the
  distal stations are re-spaced along their own curl by `length_scale` and scaled by `PHALANX` from the shortened
  PIP, so station 8 lands on the new `<Name>2` bone; FINGERS length scales 0.97 / 1.00 / 0.93 / 0.80 → 0.78 / 0.82 /
  0.76 / 0.64. The tips still sit inside the grip channel (Index tip x 0.0591, y 0.1634 vs |x| 0.0584..0.0656,
  y 0.154..0.170), the weapon strips show the grip intact. Nail plates on the dorsal side of every distal phalanx
  (flattened sphere 0.6 r off the axis, weighted to the distal bone) and a thumbnail placed from `THUMB[7]`/`[8]`
  (0.7 r in front — the first fixed coordinate sat at the old tip and floated 4 mm off the hand); thumb 10 stations
  to dy 0.0119.
- **Face**: nose tip rolled under (two extra sections per shape), `nose_shell` 16 sides, fuller lower alae,
  nostrils as dark `ped_seam_fN` openings tucked under the tip, `ped_lip_f0..7` given their stand-in colour, lips
  0.034 / 0.040 s wide 0.42, ear rim/antihelix tubes tapered at their ends.
- **Hair**: comb ridges and ragged hairline at ~60 % (short 0.038 → 0.0228, rip 0.0011 → 0.0006; long/tail 0.034 →
  0.0204; beanie 0.042 → 0.0252; mop 0.030 → 0.0180; buzz/recede comb 0.004, rip 0), `hair_flow` locks 0.0046 →
  0.0031, receding hairline re-cut, one flat widow's-peak lock.
- **Boots**: longer/fuller toe box (F 0.0508 → 0.0536), rubber heel block under the heel, sole 5.8 mm (was 7.8),
  shaft to 0.0790 with its first ring equal to the boot's top section (0.0183 at 0.0380 — the 0.0178 first run left
  a 0.5 mm step all round the ankle).

**Measured.** Ped GLB 60 549 → **62 996 tris** (106 materials, 47 joints); finger length ~72 % of before; game
`782497 → 789838` triangles over the 149 models, 0 failed.

## Turn 953 — the vehicle atlases from the style file, plus two new ones: door-opening frames and damage frames

- **Date:** 2026-12-26
- **Area:** cars
- **Files:** `tools/atlas/car_atlas.py`, `tools/README.md`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `atlas_pojazdy_drzwi.png` **3182×13446** (68 models, 172 table doors / 170 with art, 852 rects =
  170 × (f0 + f1..f4)); `atlas_pojazdy_uszkodzenia.png` **2820×7870** (72 models × 7 cells = 504 rects); all 852
  door cells and all 77 base + 637 paint cells pixel-identical to the game dump (`atlas_car`, `atlas_car_open`);
  354 damage bit cells in their expected quadrant + 6 no-art windscreen cells = base; 72 cars with damage art, 11
  without (10 wrecks + Tank); `ste`/`wil`/`bil.sty` `SPRG`/`SPRX`/`DELX`/`DELS`/`CARI` identical (only `PPAL`/
  `PALX` differ); 0 truncated text lines

**Problem.** The user: "okej, wykonaj jeszcze 2 atlasy, jeden z klatkami animacji dzwi dla każdego modelu oraz drugi
z uszkodzeniami." The t940/t941 atlases read their art from the `REG2_3D_DUMPATLAS` dump (`atlas_car`), which has
no delta art for the damage frames — its `atlas_damage` page is the 48 blank mask-cache slots plus out-of-bounds
garbage (11×220 / 9×163 strips) — and nothing laid the door frames out per model.

**Fix.** `tools/atlas/car_atlas.py` now reads all its art from the style file: `StyleArt` (`SPRG`/`SPRX` index rows,
`PPAL`/`PALX`/`SPRB`/`PALB` palettes, `DELX`/`DELS` deltas with `sprite_delta::ApplyToPixels` /
`ApplyMirroredToPixels` re-implemented in numpy, `CARI` with `doors {rx, ry}`) and `CarPage` (the
`car_<sprite>_p<pal>_r<remap>` names the first two atlases use, now drawn from the style — their 83 and 637 art
rects stay pixel-identical). New:
- `atlas_pojazdy_drzwi.png` — a row per model (68 with doors), columns = doors d0..d3 × 5 frames (f0 = closed body,
  f1..f4): `Car_Door::AnimateOpening`'s bits `kDoorFirstDeltaIdx[d] + f - 1` (`{7, 24, 11, 28}`, Source/Car_10.cpp);
  doors 1 and 3 are the mirrored art of doors 0 and 2 (bits 22..31 → slot bit − 17). Per-door header `dN ·
  prawa/lewa/tył · kind · zawias …` from `assets/specs/cars/doors.json` (swing/slide/lift/rear-swing/ramp/hatch);
  under each cell `fN` and the tick it shows on (5, 8, 11, 14, `Car_Door::Service`). #42 A-Type d2/d3 (delta slots
  11..14 empty) show "brak artu"; the 15 doorless models are in the footer and the `.md`.
- `atlas_pojazdy_uszkodzenia.png` — the 72 models whose sprite carries damage deltas, two per row, 7 cells each:
  base, `CarDeltaBitsEnum` 0..4 (= delta slots 0..4: 0 rear-right `TopLeftDamage_0`, 1 rear-left `TopRightDamage_1`,
  2 front-left `BottomRightDamage_2`, 3 front-right `BottomLeftDamage_3`, 4 windscreen `WindshieldDamage_4`; the
  sprite's front is at the bottom), then all five at once (mask `0x1F`, ascending order as `ApplyDamageDeltas`).
  The 6 cars without windscreen art (#6, #55, #59, #61, #65, #66) repeat the base with "brak artu"; the 11 cars
  without damage deltas (10 wrecks + Tank) are listed in the `.md`.
- CLI: `--sty ste.sty --out <dir> [--scale N] [--which cars|variants|doors|damage] [--doors doors.json]` — `--dump`
  removed (the style has the deltas, the dump did not).

**Measured.** Per the Verified block: the style reader is the game's own art (852 door cells and 77 + 637 paint
cells equal to the dump); the two new PNGs are 3182×13446 and 2820×7870, both with `.md` (tables + code
references) and `.json` (rects + mappings), generated into `/mnt/Storage/Games/GTA 2/tmp/atlas-pojazdy/`.

## Turn 954 — hair caps clear the skull and the hairline runs over the ear (no see-throughs)

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`,
  `assets/models/peds/ped_316.glb`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** builds 0/1/2: **62 996 tris** (unchanged), 106 materials, lowest vertex −0.0000; 360° hole scan on
  face 0 (skin enclosed by hair, 4 pitches × 12 yaws): buzz 10 227 → **2 248** px, short 3 464 → 1 894, tail 3 714
  → 2 206, afro 2 266 → 2 017, cap 782 → 737, beanie 3 875 → 3 674, mohawk 850 → 850; crown cluster of buzz,
  beanie and afro 0 px; hidden game (`bil`, `tp 44.5 102`, TPP): `149 models, 789838 triangles, 0 failed`, hero
  seen with the new hair; closeups rendered: 9 hair styles × game-like 3/4 views, buzz/short/beanie/… at the
  temple and the crown, cop helmet look, hero, receding cut

**Problem.** The user: "popraw jeszcze głowy i fryzury, żeby nie było prześwitów" — hair showed skin through:
the buzz cut had a bright arc of scalp across the crown (a chord of the hair cap running inside the skull
between two rows), the beanie and afro small skin dots at the crown, and every style had the ear top poking into
the hair side with a skin wedge / a horn at the temple corner, because the hairline's `side` value (0.000 / −0.002)
sat below the ear's top (0.0056) and the temple drop happened in one 28-side column.

**Fix.** `build_ped.py`:
- `hair_cap`: builds the rows as a table `[a, y, radial factor, offset, extra lift]`, then samples every chord
  between rows (10 fractions) against `skull_at_widest(y)`: a chord closer than `clearance` 0.3 mm to the skull
  lifts its upper ring radially (`deficit / f`, capped at 2.5 mm); rows above the skull's flat top (0.0337) are
  skipped. Fixes the buzz crown arc and the beanie/afro dots without changing k/k_top or the row count.
- `hairline`: `temple_a` 1.00 → 1.18 (the temple drop over three columns instead of two), `side_a` 1.50 → 1.64
  (`side` held across the whole ear, 81..94°), new `nape_a` 2.30 (the line reaches `nape` by 132°; the old
  smoothstep to 180° left the mastoid bare once `side` rose). Styles pass `side` 0.0060 (flat cap 0.0062) so the
  hair sits ~0.4–0.8 mm over the ear's top instead of through it; beanie keeps its own curve (`temple_a` 1.00,
  `side_a` 1.50, `side` −0.0140: it covers the ears); the receding cut's control points run 0.0064 → 0.0062
  across the ear and drop behind it; the helmet call is unchanged.

**Measured.** Ped GLB 62 996 tris, 106 materials (unchanged count); buzz crown hole cluster 2 000+ px → 0; hole
scan totals above; hidden game 149 models / 789 838 tris / 0 failed.

## Turn 955 — the hero's boots are ankle boots, not rubber wellingtons

- **Date:** 2026-12-26
- **Area:** peds
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`,
  `assets/models/peds/ped_316.glb`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `port/3D/ped_looks.hpp`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.hpp`, `port/3D/models3d_draw.cpp`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`, `assets/models/peds/ped_316.glb`, `port/3D/ped_looks.hpp`, `port/3D/frame3d.cpp`, `port/3D/models3d_draw.hpp`, `port/3D/models3d_draw.cpp`, `tools/models/modelsheet.py`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `port/3D/shader/veil.glsl` (new), `port/3D/shader/present.frag.glsl`, `port/3D/shader/post.frag.glsl`, `port/cmake3d.cmake`, `port/3D/pass3d.cpp`, `port/3D/frame3d.cpp`, `port/3D/frame3d.hpp`, `port/renderer/gl_renderer.cpp`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`, `docs-3d/status/INDEX.md`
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
- **Files:** `tools/models/blender/build_ped.py`, `assets/models/peds/ped_000.glb`, `assets/models/peds/ped_158.glb`, `assets/models/peds/ped_316.glb`, `port/3D/ped_looks.hpp`, `port/3D/models3d_draw.hpp`, `port/3D/models3d_draw.cpp`, `tools/models/pedpose.py`, `tools/models/modelsheet.py`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `port/3D/car_livery.cpp`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `port/3D/car_livery.cpp`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `port/3D/frame3d.cpp`, `port/3D/shader/sky.frag.glsl`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `port/3D/models3d_draw.cpp`, `port/3D/car_livery.cpp`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `port/3D/car_livery.cpp`, `port/3D/car_livery.hpp`, `port/3D/models3d_draw.cpp`, `tools/audit/car_livery_fleet.py`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `port/3D/ped_looks.hpp`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `port/3D/day_night3d.cpp`, `port/3D/frame3d.cpp`, `port/3D/shader/sky.frag.glsl`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
  `assets/models/peds/ped_316.glb`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
  `assets/models/peds/ped_158.glb`, `assets/models/peds/ped_316.glb`, `docs-3d/README-3D.md`,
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
  `tools/models/pedpose.py`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_*.glb` (82 of 83 rebuilt; `car_054.glb` Tank is byte-identical — it has track pods, no wheels), `docs-3d/models-kb/{03-car-builder,05-car-state-and-open-items,13-hero-car-pipeline}.md`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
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
- **Files:** `tools/models/blender/build_car.py`, `assets/models/cars/car_071.glb`, `docs-3d/README-3D.md`, `docs-3d/STATUS-3D.md`
- **Verified:** `build_car.py` car 071: 5 586 faces / 7 644 triangles (was 7 806); `carcheck.py --all --only 71`: 0 flagged, plan 0.9653 (was 0.9624); `audit_car_models.py --only car_071`: overhangs 0, `--overlaps` 0, `--doubles` 0, `--intersect` 0, `--slivers` 153 (was 165); hidden test stand (`REG2_3D_TESTMODEL=1 REG2_3D_TESTCAR=71 REG2_3D_TESTSKIN=64`): the two white stripes run from the bonnet over the roof, no raised rib on the roof, no glass patch on the roof top

**Problem.** The user's list for the Rumbler: the roof carried two raised strips (the part map's two long roof ornaments) where the sprite paints white racing stripes; the roof should get the same stripe painting as the bonnet. The door glass showed on the roof's own top (the measured roof band sits on the 0.62 clamp floor, so the cabin wall leaned under the glass and the panes lay on the roof from above). The tail fell flat from the rear screen to the bumper and the user wanted the boot raised a little and a sportier tail.

**Fix.** `build_car.py`:
- `roof_stripe_livery()` — a `roof` ornament narrower than 8 % of the body's width and longer than 15 % of its length (the Rumbler's two stripes; the only other car matching is the taxi, whose roof already reads the plan) is paint on the roof skin: `add_measured_details` skips it (`decorated_roof`) and `bake_plan_uv` keeps the roof on the plan art (`flat_roof` off), exactly as the bonnet is mapped.
- `BODY_TWEAKS` / `body_tweak()` — per-car body numbers a top-down sprite cannot show: car 71 `roof_share` 0.62 → **0.68** (roof top faces |x| ≤ 0.153 → 0.172 m) so the door glass stands on the flank (|nx| 0.92 → 0.95, ny 0.35 → 0.28), and `ducktail` **0.030** — `deck_rise()` lifts the tub top behind the rear screen (z 0.4375..0.5) by 0.030·t², zero slope at the screen, so the boot lid kicks up to the tail edge (deck top at z 0.48: 0.178 → 0.201 m).
- The ducktail is applied in `tub_height()` only; `tub_top_for_stations()` stays on `tub_base_height()` so the loft's station list (and the interior shells that read its rings) are not re-cut (that re-cut was 5 car_paint/car_trim crossings at z 0.24..0.26).
- Rebuilt with `blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- assets/specs/cars/car_spec_071.json assets/models/cars/car_071.glb`.

**Measured.** Triangles 7 806 → 7 644; roof top y max 0.327 → 0.313 (the raised ribs are gone), roof top |x| ≤ 0.153 → 0.172; tail deck at z 0.48: 0.178 → 0.201 m; plan IoU 0.9624 → 0.9653; slivers 165 → 153; overhangs 0, `--overlaps` 0, `--doubles` 0, `--intersect` 0; test stand top view: stripes continue from bonnet over the roof and no dark glass patch on the roof.
