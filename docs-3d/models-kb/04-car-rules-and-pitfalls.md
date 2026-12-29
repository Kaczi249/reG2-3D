# 04 — Cars: measured rules, thresholds and traps

> **Historical.** This describes the Blender car builder `build_car.py`, removed on 2026-12-27. The cars are built by
> `tools/models/carsmith`: see [14-carsmith.md](14-carsmith.md).

> Invariant form (rule → why → fix): [ai-car-manual/03-geometry-invariants.md](ai-car-manual/03-geometry-invariants.md).

Every rule here was paid for by a measured turn. If you are about to change car geometry, read this first — and add
your own measured rule to it when you learn one.

## 1. The outline is the sprite's own silhouette

- **Per-row profile**: `row_half_widths_px` (one measure per art row, since t735) is the truth for the wavy bodies.
  `DENSE_OUTLINE`/`dense_outline_allowed()` makes the `wreck` style and the one-box/box kinds loft through it; the
  tractors' mudguards/fuel tank use `outline_rail()` (turn 735: 063 0.9492 → 0.9802, 064 0.9378 → 0.9806).
- **The 25 stations stay the audit measure**: a station is the median of the rows between its neighbours
  (`sample_rows`), so a one-row notch is dropped; `carcheck.plan_iou` samples the model at the same stations. Do not
  replace the stations with the raw rows in the audit.
- **Sub-pixel edge** (t860, R4): a row's half width is read from the alpha **coverage** of the column just outside
  the solid part (`row_half`), not a binary alpha ≥ 128 cut. Zigzag of the row widths −24 %, plan 0.9571 → 0.9574.
  Turn 983 (S5): that coverage is the **single adjacent pixel** with a **shadow floor 0.25**
  (`edge_cov(a) = max(0, (a − 0.25)/0.25)`) — the old sum of three alpha columns each side let the art's drop
  shadow widen the row; plan 0.9575 → 0.9584. The `ALPHA_SOLID = 128` cut is used where the *opaque* box matters
  (`art_rect`, `measure_door_detail`, t983).
- **`straight_side()`** lifts the middle of the body to its widest point for the classic three-boxes (72 % of the
  length); `MEASURED_SHAPES` (`hypercar`, `bubble`) skip it; the train keeps its coupling dip. Do not "fix" the
  outline by post-deforming the ends — see §14 (R6).
- **`fit_sprite_bounds(keep_x=0.95, keep_z=0.92)`** stays: 0/83 models outside their sprite footprint (t818). It
  compresses the outer 8 % of the length by up to ~2×; any step between stacked details must survive that
  compression (×0.7 in the end band — see §3).

## 2. Between two loft rings the hull is a chord, not the curve

The most frequent "somebody else's wall stands in mine" (turn 882):

- `cabin_base_half = min(tub_half(z), tub_edge_half(z))` — `tub_half(z)` is the measured **curve**,
  `tub_edge_half(z)` reads the **rings** of `tub_used` linearly. The cabin wall was standing outside the chord and
  cutting the door quad (Land Roamers 022/030: 14 + 8 pairs → 0). Thresholds measured: 2 mm → 6 pairs, 4 mm → 14,
  0.8 mm → 0, so the clamp is unconditional.
- Arch lips take the cab/cargo stations **ahead of the axle** (`r[0] < z_front_wheel`): the 12 even angles stepped
  over the hull's ~9 mm rings (Fire Truck 017: 8 pairs → 0; all stations gave `--overlaps` 17 → 28, `segments=24`
  gave 36).
- `loft_quad()` splits a twisted ring-to-ring quad along the **inner** diagonal (the exporter's outer diagonal stood
  2.5 mm proud of the bilinear surface the glass sits 2.2 mm off — through the pane at its rounded corners).

Rule of thumb: any helper that computes a side wall from `half_width_at(z)` is reading the curve; the wall that was
really lofted is the chord between the two rings. Prefer the ring readers (`loft_wall_points`, `tub_edge_half`,
`loft_lid_y`, `loft_bottom_at`).

## 3. Details stand on the surface; two faces never share a plane

- **Coplanar overlaps** (`audit_car_models.py --overlaps`): two triangles of one material, facing the same way,
  within **0.3 mm**, overlapping by ≥ 2e-7 m² without sharing a vertex, normals within cos 0.995. Baseline **4 pairs**
  (t900: 072 1, 073 1, 074 2 — the wrecks; 19 at t897, 45 at t888, 373 at t884).
- **The screen pane runs the whole rake to the roof row** (t902): `ws_glass_end = roof_front`; a pane stopped at
  80 % left a painted brow at exactly the screen's widest rows (the band's last row), so the arch read as a
  truncated trapezoid. Two exceptions measured: the bubble canopy (046 Stinger — the pane met the cockpit side
  glass, 35 pairs) and the rear screen (`rw_glass_start = 0.82` — a wedge tail pane to the roof folded at its top,
  035 Benson).
  The one-box screens follow the same rule since t958 (`ws_t1 = cab_rake` in `build_onebox`, was 0.74 of the rake:
  a painted brow over the top quarter) — and since t961 `ws_t1` is pulled back off the roof: after
  `stations` the rake's own rings are walked (the first ring past `cab_rake` included, it is the roof) and the pane
  ends at the ring before the first chord whose slope `dy/dz` is under `WS_ROOF_SLOPE = 1.0` (45°). `body_top` eases
  to the roof, so the last chord of the rake is nearly flat and the pane sat on the roof's front lip there (003's
  top rows n.y 1.00, 067 / 085 0.88 → 0.62 / 0.16 / 0.19).
- **A requested station snaps onto the loft's own ring within 3 mm (t963)**: `with_stations` moves an existing
  station onto a requested z (a door edge, a pane edge, an arc ring) when it stands within `STATION_SNAP = 0.003`
  (0.1 mm before) — otherwise a second ring lands a millimetre beside the first and the band between them is a
  needle quad (Schmidt's 0.1–0.4 mm ring pairs, −1 052 slivers fleet-wide, −3 074 triangles).
- **A glass band is a pane only when its plan widths are coherent** (t900): `_glass_band` reports `coherent`
  (one row's width cannot jump by 45 % of the pane's own width to the next) and the synthetic-band gate needs it
  besides `_band_glass_share >= 0.18`. A screen painted as a bright reflection (the Bank Van, the Bulwark) leaves
  scattered dither in the dark-glass mask and read 0.5 where the art draws ~0.7 — those cars now fall back to the
  0.82 default width. The pane's `arc` profile (six shares, cumulative max) is the measured arch; it is read only
  from the spec, never invented.
- Give every stacked piece its own step off the common plane — small enough to be invisible, large enough to stay
  > 0.3 mm after `fit`:
  - van tail (t884): door seam `+0.0005`, belt strip `+0.0015`, handles `+0.0025` (faces 0.0005/0.0105,
    0.0015/0.0115, 0.0025/0.0145; after fit ×~0.7 still above 0.3 mm);
  - ice-cream roof (t884): cone at `roof_top + 0.0004`, scoops lifted `0.0010 / 0.0016 / 0.0022`;
  - the arch lip's minimum stand-off is **`ARCH_LIP_MIN_PROUD = 0.0012`** (t897): at 0.0006 the `fit` x compression
    turned it into 0.25 mm on the Fire Truck (017, 17 pairs) — the tolerance has to be met *after* the fit;
  - the van roof skin stands `ROOF_SKIN_RAISE = 0.008` over the crown and **everything on the roof reads
    `roof_skin_y`** (skin plate, `roof_panel_raise`, `add_roof_extras(roof_at=…)`, the Medicar `_rail_y`):
    the 5 mm plate was flush with the loft roof at the panel's outer columns (052, 3 pairs), and raising the plate
    alone buried the siren and beacons (034 236, 052 130 crossings, t897);
  - roof pads on the crown (`add_roof_pad` 0.8 mm over the roof, `columns=10`; the Cop Car light-bar pad
    `columns=24`, t857);
  - mirror base on `max(flank)` over the head's own footprint + 0.6 mm (read on a **7 × 5** grid, not 3 × 3 — a
    Wreck 9 bend between 3 × 3 samples put the wall in front of the base, t876).
- **A dome, not a ridge**: `LID_STEP_FRACTIONS = (0.75, 0.50, 0.25)` — three intermediate points on the crown
  parabola (t831); before that the lid was two flat triangles meeting in a sharp ridge on x = 0.
- **The lid relief**: `LID_RELIEF = 0.006` m (`lid_relief_sampler`) lifts the lid along the sprite's own high-pass
  relief (`spec["relief"]`, 25 × 5). Applied to: the three-box tub lid, the one-box box, the three-box cabin roof
  (t853/t857). **Measured and rejected** for cabbox/tractor/tank/train/beetle/trailer (equipment still stands on
  fixed heights: Fire Truck 389 pairs, Tow 118, Tank 97, Garbage 32, Pickup 15; the train's rows alias; the beetle's
  dome has a 3-point lid). Return when the equipment is seated on `deck_surface` / `loft_lid_y`.

## 4. Slivers ("needle triangles")

`audit_car_models.py --slivers`: a triangle counts when `area / longest² < 0.02`. Fleet **20 426** (t889). They come
from a rounded section landing almost on a straight one, from an n-gon cap fanned from a single point, from clipping
a quad against an arch polygon, from horizontal slats squeezed by `fit`. Rules that came out of measured turns:

- grille slats: **upright** (a horizontal slat 60 × 2.2 mm after the nose squeeze is a 0.016 needle; upright ones are
  16 mm tall → 0.06–0.2 — t873);
- the grille frame `fr` ≥ **8.5 %** of the grille's half width (5 mm on a 131 mm grille = 0.0197 → 8 slivers on 083);
  corner radius ≥ `fr` + 4 mm (the fan's 2.1 mm chamfer is shorter than 4 % of its radius → 4 slivers);
- number plates: 8-point rounded rectangle with a **hand-made cap** (inner rectangle + 4 corner triangles + 4 edge
  strips); an 8-gon cap made the exporter fan two slivers a plate (97 × 5 mm; `--slivers` 20 514 → 20 590, back to
  20 502 with the explicit cap — t872);
- glass corners: the pane's rows crowd at the ends (17 shares) so the corner arc is a curve, not a step;
- `thin_shares`, `thin_z_rows`, `loft_quad` help avoid degenerate quads.

## 5. Bumper ends

`curved_bumper` rounds the last 12 % of each end (`BUMPER_END_SHARE = 0.12`, three rings a side,
`end_scale = 1 − 0.48 t²`) and shrinks **only the height**:
- shrinking height **and** depth cost plan IoU (0.9574 → 0.9570; 14 Eddy 0.9887 → 0.9862);
- shrinking only height holds the plan to 1e-6 on all 83.
Bar details (rubber strip to 0.81, guards 0.46, indicators 0.80) all stand inside the rounded stretch.
Cost +94 tris a bar (t874).

## 6. Glass

- A pane is a separate sheet, `offset = 0.0022` (canopy `0.0030`) off the wall, born with rounded corners from
  `glass_round_allow` (never by moving vertices after the fact on a curved wall).
- **Pane columns (t907):** a screen's column shares are the **lid's own vertices** (`wall_polyline`'s `lid_edge`
  index onwards — the `LID_STEP_FRACTIONS` points and the edge) read at the pane's **widest row** and reused as
  shares of every row's own width; `thin_shares(0.020)` merges the rest. Taking every wall vertex of every row gave
  14–20 columns per half where the lid has 4 (Minx 013: 22×14 + 21×20 = 2 746 glass triangles; the fleet's glass
  84 844 → 45 428). A ring without `lid_edge` (hand-made section) keeps every point; the `wide` beetle path keeps
  its fixed shares; the canopy (`wall_columns=True`) uses `col_step`.
- `follow=True` when the screen stands on a warped cabin (`windscreen_warp`) — the row lies 2–3 cm further back
  after the warp where the cabin ring is higher; `add_wipers` reads the wall the same way (t840: 040 `--intersect`
  10 → 4). `follow=True` only when the loft did **not** get `warp_z`.
- `windscreen_bow` (the measured bow) applies also to table-placed bands (t868: 10 cars); the three-box cabin loft
  takes `warp_z=windscreen_warp`.
- Canopy glass (`add_glass_panel(plan_art=True)`, `CANOPY_GLASS_OFFSET = 0.0030`) gets `uv_role` 2 and reads the
  sprite's own glass band from the plan region (Schmidt, Stinger canopy) — the door and side glass keep `(-1,-1)`.
- A split screen's centre pillar is **the gap in the glass** (turn 527) — not a geometry of its own.
- A lifting door's measured art rows are its landing place on the bonnet, not a doorway — the builder takes the
  table's span for it, and `carcheck.door_span_off` skips it.
- `carparts.isClassGlass` (t861): class-map glass with saturation ≤ 0.40 is never painted as lacquer (a bright warm
  patch on a window is not paint) — glass-class px ending as lacquer 1 628 → 798.

## 7. Doors

- A door is **cut out of the loft** (paint and glass faces); never hung on the body.
- The doorway comes from the measured art (`door_art`: `z0`, `z1`, `hinge_end`, `kind`, `slide_cells`, `leaf_deg`),
  the fallback is the game's table. `carcheck` checks the panel ends against the measured doorway (`DOOR_SPAN_TOL =
  0.030` cells) and the doorway against the cabin band (`DOOR_BAND_FRONT = 0.050`, `DOOR_BAND_REAR = 0.025` of the
  length).
- Cars on one sprite share one cabin band (`shared_cabin_bands`, t848) — 26/85 were reading the hot dog as their cab.
- The door glass is a material of its own (`car_glass_door_N`) strapped on the same door; the rear leaves use the
  `L`/`R` names; the extras (`hinge`, `swing`, `motion`, `slide`, `angle`) carry the measured motion.
- `add_door_seams` default `steps=6`, `offset=0.0030`; handles, seams and glass appear only where a door is.
- **The door carries its own frame (t904).** In `cabin_material` the flank band over a doorway (`glass_panels`
  path: `band == 0`, `|n.x| > 0.5`, `door_at(n.x, z)`) is `DOOR_FIRST + index`, so the window pane lies on the door
  and swings with it; `tub_material` makes the tub's shoulder band over a doorway (its top skin outboard of the
  lid's edge, `|x| > tub_half(z) * tub_top_scale`, `n.y > 0.5`) the door too. Left as paint, both stayed behind the
  open door as a painted frame/ledge.
- **The skirt is only below the belt (t990).** In `cabin_material`'s `glass_panels` branch `band` has just two
  values: 0 (belt → roof rail) and −1, and −1 is **both** the cabin's skirt below the deck **and** the entire roof
  above the rail. The trim rule (the skirt over a doorway, t947) therefore needs `y <= belt + 1e-4`
  alongside `band < 0 and abs(n.x) > 0.2`; without it the roof's shoulders and crown over every doorway were
  `car_trim` — a grey rectangle on the roof above the doors seen from above (051, 070, 001 …; 1 570 triangles in 39
  models, all TRIM → PAINT when fixed). Any new `band < 0` rule in a two-level cabin has the same trap.
- **The bonnet wings are the three-box fleet's maska (t991).** `build_threebox` sculpts the tub's top over the
  bonnet rows with `wing_top_section` (a domed narrow bonnet, a catwalk valley at `wing_x_at` of the half width,
  the fender crest `wing_crest` below the centre line) for **every** three-box body that has a bonnet:
  `bonnet_wings = (not pontoon_body) and shape not in ("hypercar", "bubble") and bool(_BUILD.get("bonnet_wings", True))`,
  `wings_on = police_wings or bonnet_wings` — `wing_k`, `wing_fade_rows` and `wing_crest` all follow `wings_on`.
  `wing_crest` = 26 mm on the police cruiser, `clamp((tub_h(z_front_wheel) − base)·0.16, 0.012, 0.028)` elsewhere.
  A part lying flat across the bonnet (a chrome lip ornament) is pierced by the sculpted dome: 016 and 045 are in
  `build.bonnet_wings` (t996 moved the list into the spec: `vehicle_types.BUILD_OVERRIDES`), and `BODY.deck_surface_x = tub_mesh_lid_y` made it **worse** (30 + 24 → 34 + 60 pairs),
  because the plate spans the valley. Measure a bonnet profile with a top-most-surface probe across x at a z in
  the bonnet rows (082 at z −0.30: 0.196 centre → 0.163 valley → 0.172 crest).
- **The arch clip only touches faces near an arch (t995).** In `loft()` a face with `abs(n_mid.x) > 0.42` or
  `outboard` (`abs(x_mid) > hw_mid * 0.55`) goes to `_clip_poly_to_arches`, which builds the **polygon in the
  (z, y) plane** and keeps only pieces with `_poly_area > 1e-12`. A flat lid quad (`crown = 0`, no `lid_relief` — the
  boxy bodies: trucks, vans, buses, trains) is a zero-area line there, so it was thrown away while `removed` stayed
  False: every lid band outboard of 0.55 of the half width of every flat roof was missing (the Box Truck 007's
  cargo box open either side of the centre, |x| 0.156 of 0.26). `loft` now tests the squared distance from the
  face's (z, y) rectangle to each arch centre against the radius (`_near_arch`) and emits the plain `loft_quad`
  when it is clear — 24 bodies got 3 730 up faces back (`--slivers` 21 532 → 22 664).
- **The chrome lamp rim shares the lens's side count (t998).** `lamp_bezel` draws a chrome ring round a lens: a
  closed profile in the (radius, ahead) plane (foot on the lens's base circle → rise → drop back to the face plane),
  normals from the profile's own tangent (-da, dr), no face lying in the face plane (so no coplanar overlap with
  the nose cap). **Its polygon must have the lens's `sides`** — a 12-gon rim inside an 8-gon lens sits inside the
  lens's corners at the vertices' angle and the lens's corners poke out through it (40–112
  `car_chrome/car_lamp` pairs fleet-wide). The flare is cut per lamp by `lamp_bezel_flare(w, room_in, room_out)`
  (grille slab inboard, nose edge outboard; `< 1.10` → no rim), so 9 of 83 cars keep the plain lens.
- **What is behind the open door.** The hull is closed and backfaces are culled, so a doorway has to back onto
  `car_trim`: the three-box `build_threebox` builds a **tub shell** (`door_interior` over the door span with
  `bottom_at = loft_bottom_at`, `width_at = min(tub_flank, tub_half*tub_top_scale) * 0.92`, ceiling at the old
  box's `lid_min - 0.02`) and a **cabin shell** above the belt (floor 6 mm over the belt, walls `cabin_wall_x *
  0.96`, `wall_rows=3`, `warp = windscreen_warp`, `top_at` following the roof's crown — a flat ceiling poked
  through the rake). Measure it with `audit_car_models.py --insides` (the outermost front-facing surface behind
  each door panel: trim / body paint / nothing).
- **The door carries its window band everywhere (t931, the one-box/cab-box/tractor bodies; t904 the three-box).**
  The flank inside a doorway is `car_paint_door_N` from the sill to the **window band's top** (`y <= win_top +
  1e-3` in `build_onebox`'s `body_material`, `build_cabbox`'s and `build_tractor`'s `cab_material`). Left as body
  paint, the pane hung over paint that showed through the glass and stayed behind when the door swung away.
- **Shell ceilings follow the body's lid per z (t927 hypercar, t931 one-box/cab-box/tractor):** `door_interior(...,
  top_at=lambda z: ...)` reading `loft_lid_y(<loft>, <sections>, z, w) - 0.012` at the shell's own width in two
  passes. A single height 2 cm under the span's lowest station left the top rows of the doorway showing the roof's
  paint (14-16 cells on the Fire Truck / Tow Truck / pickups) — and a flat ceiling at the belt is what made the
  cab's window band look open.
- **An interior shell has a minimum span of its own (t933):** `door_interior` only needs > 1 cm; the three-box
  cabin shell's trim loops and guard use `SHELL_MIN_SPAN = 0.02`, never a share of the body length — a
  `length * 0.05` guard skipped the Land Roamers' whole cabin shell (their doorway is 6 cm long, 3.9 cm of it with
  the cabin's top clear of the belt).
- **The hypercar's dome floor sits 2 mm under the belt (t956):** the canopy's inner dome floor is `belt - 0.002`
  inside the doorway envelope (so the arch's `sill = y_bottom + 0.002` lands on the belt and the first arc band
  backs the belt row, which otherwise sat between the deck and the floor) and `belt + 0.004` outside; the deck
  and the dome's skirt are trim across the whole envelope (`_door_z` exactly, no 4 mm margin) so the two lofts'
  trim boundaries fall on the same z. Lowering the floor onto the deck, or making it follow the deck's own shape,
  cuts the deck's paint (32-48 pairs): the floor must stay above the deck outside the envelope.
- **The canopy bodies (t948, t951):** the **hypercar** teardrop takes the belt rule too — its deck inside a
  doorway is `TRIM` and its dome's skirt below the belt (`cabin_material`, canopy branch, `y <= belt` and
  `|n.x| > 0.2` in a doorway) as well; the skirt dives through the deck there, so darkening the deck alone shows
  the (pre-existing) overlap as paint/trim pairs (224 on the Schmidt) until both are trim. The **bubble**
  (046 Stinger) is left as paint — its dome is warped (`windscreen_warp`) and the darkening gives nothing back
  (4 pairs).
- **The cabin shell's ends are trimmed at `belt + 0.02` (t950):** the two `while` loops in `build_threebox` start
  (and end) the cabin interior shell where the cabin's own top stands at least 2 cm over the belt — at 3 cm it
  began 1-2 cm too late on a doorway whose measured span starts ahead of the cabin (over the cowl): 040 0.944 →
  0.972. A doorway corner further forward than that stays uncovered: there the cabin's top is under the belt and
  the body has no interior to back it.
- **The belt band over a doorway is trim, and the cabin's foot is not warped (t948).** The tub's top skin inboard
  of the lid's edge inside a doorway is `TRIM` (the cabin floor), the cabin's skirt (band -1, `|n.x| > 0.2`) and its
  end caps below the belt are `TRIM` — but they only agree if their trim/paint boundaries fall on the *same* ring:
  the cabin loft is warped by the windscreen bow and the tub is not, so the cabin's warp is made y-aware
  (`cabin_bow_warp(x, y, z)`: 0 below the belt) and `loft()`/`loft_dome()` pass the vertex's y to a 3-argument
  warp (and `loft_sheet_warp` the wall's y, so the panes agree). Also `with_stations` moves a station within
  0.1 mm onto a requested door edge instead of skipping it — the tub skipping a ring the cabin inserted left the
  two door rings 0.07 mm apart and the deck's paint quad and the skirt's trim quad crossed there. Canopy shapes
  (hypercar, bubble) are excluded: under a warped dome the darkening gave nothing back and cut the dome's skirt.
- **A shell's ceiling must reach the doorway's top edge (t937):** every body's shell ceiling follows the body's own
  top line per z (`top_at`), never one flat height under the doorway — the Tank's 0.88-of-the-hull cap and the
  beetle's belt-height ceiling each left the doorway's last row see-through. On the beetle the door is cut on face
  midpoints (`y <= belt`), so the panel's top band reaches the dome's first ring above the belt: `int_y1` is raised
  to that ring (computed once per ring, never by mutating the value inside the loop — that walked the ceiling up to
  the roof and made 25 `car_paint/car_trim` pairs).
- **A doorway is the door panel's own outline, not its bounding rectangle (t933):** `--insides` counts a grid cell
  only where the panel or its own glass covers it. The rectangle reached past the outline (a doorway starting on
  the cowl, the belt gap under the cabin's skirt), so those cells read as outside-the-car see-through or as body
  paint that is not part of the doorway. The **belt strip** (the cabin's skirt band -1) that stays on the body when
  the door opens is therefore not measured by `--insides` any more — it is still open item 43 P8a.
- **Anything a door carries must say `door_<n>` in its material name (t932).** The renderer finds door meshes by
  substring (`strstr(name, "door_")`) and takes the colour slot from the other words: `car_chrome_door_0` is bright
  metal that swings with door 0. The builder's door-extras loop (`hinge`, `swing`, `motion`, `angle`) lists those
  names explicitly — add a new door material there too, or its part swings at the default 1.30 rad while the panel
  uses the sprite's measured angle. The Truck Cab's fuel tank drum uses this: its quads over a doorway are
  `car_chrome_door_N` (`add_flank_drum` takes a callable material of z, and the door edges are put into the drum's
  z grid so the split falls on a quad edge). All door meshes of one door share one hinge: the outermost face's x
  and the minimum hinge z (`models3d_draw.cpp`), so a 3 cm proud tank becomes the hinge face of that door.
- **The hypercar's interior (`shape == "hypercar"`, t927) is a shell too, not a box:** the Schmidt's box was cut
  back by its fit loop until only 0.11..0.16 m of it stood above the floor (`--insides` 0.50/0.21). It runs
  `door_interior` with `width_at = min(tub_flank, tub_half * tub_top_scale) * 0.92`, `bottom_at = loft_bottom_at
  + 1.8 mm`, rows on the tub rings and a **per-z ceiling** `min(belt - 0.012, tub_mesh_lid_y(w, z) - 0.012)` (the
  deck dives to 1.3 cm at the teardrop tail; 6 mm margin still crossed the dome between two rows, 218 pairs).
- **`door_interior` traps (t904):** (a) the `breaks` rows are appended to `zs` but `steps` was computed before —
  every shell with `breaks` stopped a third of the way along its doorway; `steps = len(zs) - 1` after the sort;
  (b) `top_at` / `wall_rows` / `warp` exist since t904 (a wall cell is one chord of the section: up to 10 mm out of
  the loft's triangles); (c) a break row within 1 mm of a grid row makes a needle strip across the full width
  (590 slivers on the Train); (d) `width_at` past the wall's top (`tub_wall_top`) reads the lid's edge and comes
  out too wide. `in_side_glass_band(band)` is always false with only the two `cabin_levels` — use `band == 0`.
- The tub's **deck inboard of the lid's edge stays body paint** (it is what the doorway still shows in the last
  1-2 cm above the door edge): colouring it (or the cabin's skirt, `band < 0`) dark crossed the deck's own faces
  (100-170 `car_paint/car_trim` pairs per car). Open item P8.
- **Bubble / teardrop cabins have no three-box shell** (`build_threebox`, `if teardrop or bubble:`, t906): their dark
  inside is a **dome 12 mm inside the canopy's own** — the same `greenhouse` stations with half width and top pulled
  in 12 mm, lofted with `loft_dome(..., material_of = TRIM)` through `arch_section(half, bottom, top, belt)`
  (teardrop) or `bubble_arch(...)` + `windscreen_warp` (bubble), floor at `belt + 0.004`, stations whose crown is
  within 20 mm of the belt dropped. A box shell (`door_interior`) cannot back a half-cylinder: its flat ceiling either
  poked through the dome (442 pairs) or dropped to the belt (trim 0.29/0.08); a floor at the belt itself crossed the
  deck (57/23 pairs).
- `--insides` skips a door panel with no grid cell — a rear door's leaves (`2L/2R`) are a cap on the tail plane and
  there is no flank doorway to sample. Since t933 a grid cell counts only where the panel (or its own glass) covers
  the (z, y) sample, so the grid is the doorway's outline and not its bounding rectangle.

## 8. Wheels and arches

- `check_wheels()` (in the builder): no body face inside a tyre's volume by more than 3 mm (tyre, rim and `well_layer`
  skipped); it aborts the build. `carcheck` also flags a tyre proud of the flank by more than `TYRE_PROUD_MAX = 0.020`
  cells.
- `wheel_seat()` seats the tyre against the body's flank (`BODY.wheel_flank`), not the plan's widest point.
- `car_wheel_radius()` stays between 0.85× and 1.55× the sprite-trim formula.
- Arch surfaces: hole cut by clipping quads against the 18-gon (`_clip_quad_to_arches`), well drum `arch_liner`,
  lips `add_arch_lips` (`ARCH_LIP_OFFSET = 0.004`, end taper 0.45).
- Wheel counts/sides: `WHEEL_SIDES = 14`, `HEAVY_WHEEL_SIDES = 16` (`truck, tow, pickup`) — both raised in t980
  (were 10 / 12), `ARCH_HOLE_SIDES = 18`.

## 9. The 1940s/50s front (Medicar 34, Cop Car 12, pontoon_40s cars)

- `wing_top_section()` (t831) builds the bonnet as the high crowned dome with its cheek and a horizontal tangent on
  x = 0; the fender crest sits **below** the bonnet centre (Cop Car: bonnet 0.233 vs fender 0.208 at z = −0.34;
  before t831 it was the other way round 0.237 vs 0.257); the catwalk valley between them; the bonnet narrows towards
  the nose (0.40 → 0.60 three-box; 0.42 → 0.62 Medicar) with the full profile from the bumper (fade only at the
  cowl).
- Cop Car: `fins=False` (`style == "police"`), the two `add_deck_plate` chrome bars on the bonnet removed (they are
  reflections in the sprite), `finned_50s` is the flank/spear family only.
- Medicar: `bonnet_top` 0.55 → 0.61 (`STYLE_OVERRIDES[("van", "medicar")]` + spec 034).
- `wing_zone` makes `bake_plan_uv` paint the fender (outboard of the valley) in the side's lacquer and the bonnet
  with its valley wall in the roof's colour (t870).
- `hood_catwalk()` cannot tell a two-colour bonnet edge from a valley: measured on the 12 remaining pontoon cars, the
  best dip is 0.10–0.49 and jumps around u 0.19–0.77; the same detector on 9 cars with a measured catwalk lands
  0.21–0.71 where the truth is 0.36–0.51 (t871). **The fallback taper (`hull_scale` 0.38 → 0.84) stays** until a new
  signal exists (e.g. an RGB edge instead of luminance).

## 10. Normals, welding, mesh checks

- `weld_body(1e-5)` welds duplicates **inside one material** — never across a door/body boundary (the door has to
  swing).
- `me.set_sharp_from_angle(40°)` — crease vs smooth; `unify_paint_normals(me, 40°)` unifies paint + door paint loops
  at one point within 40° (a smooth shut line, hard edges stay hard).
- `check_mesh()` refuses non-finite vertices or a bad material slot; boundary edges are reported, not raised.
- Known: **every** build reports non-manifold edges — the Wellard `car_spec_001` and the Minx `car_spec_013` 12, the
  Sports Limousine 033 20, the Box Car 006 32 (edges shared by more than two faces; pre-existing before t831 for the
  Wellard). `check_mesh()` reports it without failing; `test_build_car.py` shows it as its one allowed FAILED line on
  any spec — the verdict is **40 ok** (re-measured t914).

## 11. Texturing rules that bite geometry

- `bake_plan_uv` reads position + normal; a steep shoulder goes to the flank so the sprite's top-down windows never
  appear on a painted shoulder; faces within the rim band of the widest x are sent to the flank too.
- A roof is one flat colour sampled from the sprite's roof band, **except** `PLAN_ROOF_STYLES = ("fire", "taxi")`
  (the art's hose bed / checker stripe).
- Do **not** map the bonnet/tail to the roof colour for `medicar`/`police` — that erased the two-colour paint
  (t831/PDF 8).
- `PLAN_UV_PAD = 0.008` keeps bilinear taps inside their region.
- Details are read from the art only after the reflection filter (`DETAIL_DIFFUSE_GRADIENT 0.25`,
  `DETAIL_ORNAMENT_PEAK 0.0`, t863): a soft blob or a patch that does not outshine the paint around it is a
  reflection, not chrome.

## 12. Audit thresholds — one table

| audit | rule | threshold |
| --- | --- | --- |
| `carcheck.py` | required materials `car_paint`, `car_trim`, `car_tyre`; optional `car_chrome`, `car_lamp`, `car_lamp_rear`; glass required for `car, sports, compact, van, truck, pickup, limo, bus, tractor` | — |
| | tyre proud of the flank | `TYRE_PROUD_MAX = 0.020` cells |
| | windscreen reads flat (model bow) | `BOW_FLAT = 0.004` cells |
| | plan IoU model half widths vs the sprite's stations | `PLAN_IOU_MIN = 0.89` |
| | the flank's ripple in plan (the crease alarm) | `WAVE_MAX = 0.18` sprite px |
| | door panel end vs measured doorway | `DOOR_SPAN_TOL = 0.030` cells |
| | doorway ahead of the windscreen band / behind the rear band | `DOOR_BAND_FRONT = 0.050`, `DOOR_BAND_REAR = 0.025` of the length |
| | split screen gap at the centre line | `POST_GAP_MIN = 0.008` m |
| `audit_car_models.py` | overhang outside the painted shell (done by the shell's own box) | side 0.030, end 0.060, top 0.230, bottom 0.120 m; `car_tyre`, `car_rim`, `car_underbody` exempt |
| | sliver | `area / longest² < 0.02` |
| | double | same 3 corners within `0.0001` m |
| | overlap (coplanar) | same plane within `0.0003` m, area ≥ `2e-7` m², normals cos ≥ `0.995` |
| | `--doors`: door glass vs panel | overhang > 0.001 m, body > `DOOR_BODY_GLASS_TOL`, or the pane's bottom line > `DOOR_TOP_TOL` below the panel's bottom |
| | `--insides`: the surface behind a door panel | trim share < `INSIDE_TRIM_MIN = 0.95`, any body paint or see-through cell (8x6 grid over the panel's own outline, backface-culled) |
| `test_build_car.py` | geometry helpers + one built model | 41 checks; 40 ok + the one expected `mesh: non-manifold edges N` FAILED on any spec |

## 13. Where the numbers to change live

| number | where |
| --- | --- |
| heights, belt, sill, roof tumblehome, rake, bonnet | `tools/cars/vehicle_types.py` `PROFILES` / `STYLE_OVERRIDES` |
| body shape family, split screen override, door swing override | `vehicle_types.py` `BODY_SHAPES`, `SPLIT_SCREENS`, `DOOR_SWINGS` |
| measured car data (outline, glass, doors, relief, parts) | `tools/cars/*` → `tools/specs/cars/car_spec_NNN.json` |
| glass corner radius, offsets, corner shares | `build_car.py` (`kGlassCorner = 0.34`, `GLASS_CORNER_DEFAULT = 0.22`, `offset = 0.0022`, `CANOPY_GLASS_OFFSET = 0.0030`) |
| crown / lid / relief / arcs | `TUB_CROWN = 0.10`, `LID_RELIEF = 0.006`, `LID_STEP_FRACTIONS`, `TUB_ARC = 4`, `CABIN_ARC = 6` (t907) |
| wheels, arches, lips | `WHEEL_SIDES`, `HEAVY_WHEEL_SIDES`, `ARCH_HOLE_SIDES = 18`, `ARCH_RADIUS = 1.10`, `ARCH_LIP_OFFSET = 0.004` |
| outline densification | `PROFILE_TOLERANCE`, `DENSE_PROFILE_TOLERANCE`, `DENSE_OUTLINE`, `OUTLINE_FRAC = 1.0`, `STRAIGHT_SIDE_MAX_LIFT = 0.5`, `END_TIP_ROUND = 1.0` |
| bumper ends | `BUMPER_END_SHARE = 0.12` |
| fit | `fit_sprite_bounds(keep_x=0.95, keep_z=0.92)` |

## 14. Tried and rejected (do not retry without a new measurement)

- **a fleet-wide chord raise for a smoother hull (t992 experiment, landed in t994 with a per-car keep list)**: `TUB_ARC` 4 → 8 and `CABIN_ARC` 6 → 12 on the
  non-pontoon bodies (the pontoon family's own 8/12, t972) gave fleet 727 271 tri (+60 162) but plan 0.9583 →
  0.9582, `--insides` 149/165 → **145/165** (6 paint, 20 see-through), `--slivers` 20 613 → 25 488 and three
  `--intersect` cars (019 110 chrome/paint, 082 46, 072 4). `TUB_ARC` 6 with `CABIN_ARC` 8 (695 326 tri) was worse
  still (`--insides` **137/165**, 32 paint, 70 chrome/paint pairs); `TUB_ARC` 6 with `CABIN_ARC` 6 was the same
  137/165 — so it is the **tub** chord count that moves the door-interior cells, not the cabin's. The density has to
  be won per car (a keep list like `build.arch_pinch`) or with a curved cage (G1) that leaves the ring's points
  on the same (`safe_y`) levels; a blanket raise is rejected. Reverted, build byte-identical to t991.
  **t994 landed it per car**: `tub_arc` 8 by default, 4 on 19, 26, 72, 82, 85 (`build.tub_arc` in the spec since t996) and `tub_arc()` (4 for those
  five, 8 for the rest; the pontoon family's own `arc=8` unchanged, `CABIN_ARC` stays 6) — plan 0.9582, `--insides`
  149/165 / 0.997 trim, `--intersect` / `--overlaps` / `--doubles` 0, `--slivers` 21 532, fleet 710 301 tri / 581 749
  vert.
- **R1 rounded loft end caps** (2–3 shrinking rings with `smooth=True`): shrinking rings cut the details standing on
  the end section — 801 `car_chrome/car_paint` + 245 `car_lamp/car_paint` + 188 `car_bumper/car_paint` pairs. First
  seat the end details on the dome, then the rings.
- **R6 end shift / axle clamp**: "rigid end shift" restored detail depth (grille 12.9 → 24.8 mm) and slivers
  20 493 → 20 220, but the hull cap landed on the first station (45/83 cars lose > 5 mm half width; plan 0.9574 →
  0.9564); the axle clamp (45's front tyre rounder 0.598 → 0.823) cost plan 0.9723 → 0.9580 (45) and 0.9694 → 0.9509
  (7). **What remains:** build end details to the sprite's width at their rows (or end the hull open with the end
  face made of the details) before `keep_z = 1.0`.
- **R7** `hood_catwalk` thresholds on the 12 two-colour bonnets — the art has no valley there (see §9).
- **R8 `nose_warp_z`** (pull the fenders back in z): `loft(warp_z=…)` also disables the arch cuts — needs splitting
  first.
- **bevelled `box()`** (2 mm bevel on bumpers, handles, grilles): +49 752 triangles, +16 212 slivers fleet-wide for
  1.6 mm invisible in game.
- **door seams flush at 0.6 mm**: 13 cars / 240 pairs (a skewed loft quad rolls the seam into the flank).
- **more `parts.details` blobs** (beyond 1–2 a car): they are reflections — chrome cutting the paint (24/10/10 pairs
  on 060/067/068).
- **mirrors straight from `parts.mirrors` 1:1**: widths up to 1.0 are bands, and `z` lands in the screen wedge.
- **lid relief** on cabbox/tractor/tank/train/beetle/trailer (see §3).
- **`bake_plan_uv` role `roof` on the bonnet** of medicar/police — erased the two-colour paint.
- **bumper end shrinking depth** (plan loss, §5).
- **soft `fit` zones for details only** (t840): plan came back, but details compressed differently from the hull cut
  the paint — `--intersect` 58 → thousands of pairs (car_000 363, 004 677, 023 836).
- **raising the screen's lower rows (`floor`)** in `add_screen_glass_panel` (t833): 28/43/76/68/24 pairs on
  031/039/042/070/082.
- **the paint colour of `_measured_windows` taken from the roof emblem** (t983, the Gemini audit's D1-5.1): the
  windscreens moved onto the roof signs on the Taxis, the hot-dog dummies and Wreck 0 and the Jefferson lost its
  screen — 32 windscreens and 43 rear windows changed. The roof-livery read that *was* adopted is the narrower
  `glass.roof_livery` (roof pixels with `chroma_dist > 0.10` over 12 %, 24 cars; the plain "non-paint > 12 %" gave
  57/83 and was rejected).
- **S2 of the second audit** (t983): the `find_lamps` centre-axis and rear-8 % rejection, the DETAIL corner
  exclusion in `carparts.py`, the `add_measured_details` twin-pick (larger area) / grille / overlap / deck-half
  changes — `car_chrome/car_lamp` and chrome/paint crossings on 005/017/083 and overlaps on 000/001/018/040.
- **S7 wheel pair consensus and the median wheel radius/tyre width** (t983): paint/trim crossings on 077.
- **S8 the `windscreen_bow` rewrite** (t983: centre column plus four outer columns, sign fix): glass/paint crossings
  on 046.
- **D1-1.1 the arch `y_cut` was built, reverted once (t988) and landed in t989 with a per-car list.** A station inside
  a wheel arch no longer squeezes its section: `rounded_section(..., y_cut=)` keeps the nominal `y_bottom` for the
  flank curve, the shoulder and the crown and starts the ring at `y_cut = flank_x(y_cut)` on that same curve;
  `loft`/`loft_dome` pass `y_nom` + `y_cut`, `sections_out`/`sections_by_station` keep every wall reader on the
  loft's own rings, the flank readers default to `_FLANK_OUTER` (the bilinear reading, True for the fleet), the
  tyre seat and the well drum read the diagonal, and the tangent underside strip at the arch top is dropped
  (`--insides` 131/165 → 149/165 doors, 14 → 4 paint cells, 28 → 16 see-through; slivers 20 745 → 20 699; fleet
  678 915 → 660 955 tri). **`build.arch_pinch` — 12 cars (12, 17, 23, 24, 25, 27, 36, 37, 41, 60, 71, 76) keep
  the old squeezed section and the old diagonal flank default (`_FLANK_OUTER` False): each of them was measured to
  lose either a crossing (`--intersect`: 037 the side marker, 060 the Train Cab side glass, 076 the tyre) or an
  `--insides` door cell (the door faces' triangulation changes with the section and the audit's discrete grid
  shifts). Anything added to that list must be re-gated. Two fixes came out of the same rule and stay global:
  - the lip ring point `_lip_x` (one rule shared by `arch_lip_faces` and `arch_lip_width`, so a detail under the
    lip reads the lip the mesh has) and the 6 mm wall stencil `_lip_wall`;
  - the one-box interior ceiling `cab_cap` = the first section row **above** `win_top` over the doorway span,
    because the door faces are chosen by their mid height and their top row runs on to the next section point
    (Hot Dog Dummy 4 085: 6 see-through cells → 0, 44/44 trim).

The full measurements of every rejected experiment are in [CARS-PLAN.md](../CARS-PLAN.md) (search the turn numbers
listed in [12-glossary-and-history.md](12-glossary-and-history.md)).

### Curvature rules for the pontoon family (t972)

- Chord counts are what "angular" means in `build_car.py`: there is no subsurf, so the tub ring (`TUB_ARC`),
  cabin ring (`CABIN_ARC`) and fender wing are the whole curvature budget. The 1940s pontoons run **8 / 12**
  chords per half (`rounded_section(arc=8)`, `cabin_section_at` → `cab_arc = 12`) and their wing section is a
  monotone cubic through the 5 anchors (`wing_cols`, 13 points) — the other shapes keep 4 / 6 (`CONE_ARC` 16).
- The roof arc is `sin(pi t)` on every shape; the pontoon uses `sin²(pi t)` so the junction with the screen is C1.
  **Do not raise `roof_arc` for the pontoon**: 0.14/0.18 gives 039 two unbacked door cells, 0.22 gives 042 four
  (and 056's `car_paint_door_2/3` × `car_trim` crossings while the arcs were low). `cabin_crown` 0.20 (the dome
  across the roof) is safe, `roof_arc` stays 0.10.
- Every such change costs triangles: +41 % on the 18 cars. Check `--insides` (see-through cells) before accepting:
  higher arcs move the first non-door hit and may expose the doorway.

## 15. The t983 audit rules that were adopted (do not re-litigate; they are in the code)

- **S5 `row_half()` shadow floor**: one adjacent pixel, `edge_cov(a) = max(0, (a − 0.25)/0.25)`; fleet plan
  0.9575 → 0.9584.
- **S3 disjoint, kind-aware canopy anatomy** (`spritescan.py`): 25 % split at the canopy ends; `_reconcile_cabin`
  measured-only for train/trailer/tank, no synthetic rear window for van/bus/apc, truck/tow/pickup cabin band
  clamped at `max(door_rows) + 0.04·art_rows`, passenger `t0` via `_waist_cabin_start()`; `sections()` keeps
  `max(2, 0.02·length)` tail rows. The Fire Truck: roof 43..219 → 34..68.
- **S6 masked relief**: `relief_rows` blurs clean paint only (`spriteanalysis._masked_blur`), the detail grid is
  zeroed outside it and `cols` come from the full mask; the builder caps the lid lift at `CABIN_LID_RELIEF = 0.0025`.
- **S7 art box**: `art_rect` and `measure_door_detail` use `ALPHA_SOLID` (128).
- **D1-4 sub-0.8 mm clipped vertices dropped and `_fan_triangles()`** in `loft`/`loft_dome`: slivers 21 321 →
  20 745.
- **D1-3.2/D1-3.3**: split screens keep their inner glass column square (`bevel_cols=`); the B-pillar gap is
  `max(length·0.004, 0.005)` and its frame margin `max(0.006, length·0.006)` (`door_window_frame`).
- **D1-5.2**: `build_car_inscene.py` execs the module with `REG2_IN_SCENE: True` instead of rewriting its source.
- **D1-4 welded detail sheets (t988)**: the arch flare (`arch_lip_faces`) is one welded grid per side
  (`add_welded_grid(..., smooth=True, sharp_perimeter=True)`) instead of loose `smooth=False` quads, and the rocker
  strip, the flank strip (`flank_strip`) and the flank drum (`add_flank_drum`) share their vertices along their
  length — the ribbons shade as one surface; faces unchanged (503 530), exported vertices 563 667 → 563 659.
- **D1-3.1 / S8 V-wedge split screen (t988)**: `screen_bow_warp` returns a wedge for every `glass.windscreen_split`
  car (29 models): `depth · (0.82·u + 0.18·u³) · (1 − t)` with `u = |x| / edge_x` and
  `depth = max(bow, 0.022 · width)` — the centre line stands forward of the corners; before, the quartic bow was
  flat over the middle 70 % and a car without a measured bow got no warp at all.
- **S4 `front_arch`/`rear_arch` split**: `pontoon_body` reads the front arch only; `_hood_narrow` from
  `hood_shape` + cowl.
- The Fire Truck's own rules (t983): no boot ornaments on `style == "fire"`, the chrome rear step clamped under the
  measured tail lamp, 1.2 mm stand-off on the fire lockers' flank read (its cargo's first loft quad chords across
  the outline's one-row step).

What of the two audits was **not** attempted is listed in [05-car-state-and-open-items.md](05-car-state-and-open-items.md)
§3 and in the t983 turn.
