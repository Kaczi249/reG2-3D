# AI car manual — 03: geometry invariants (rules, not history)

> **Historical.** This describes the Blender car builder `build_car.py`, removed on 2026-12-27. The cars are built by
> `tools/models/carsmith`: see [14-carsmith.md](../14-carsmith.md).

Every rule below is stated as **what must be true**, **why** (what breaks without it), **what measures it** (the tool
that turns red) and **the fix pattern**. Keep this file as the checklist for any edit to `build_car.py`. Section 04
is the command sequence; `00-contracts-and-axes.md` is the coordinate system; `02-builder-api-and-bodystate.md` has
the exact signatures.

The gates that must stay green after any change to the builder or to a spec:

| gate | command | healthy value today |
| --- | --- | --- |
| plan IoU / placements | `python3 tools/audit/carcheck.py --all` | 83 cars, **0 flagged**; plan mean **0.9583** (min 0.9040 SWAT Van 052, max 0.9890 Eddy 014 / Maurice 040) — t989 |
| hull vs hull | `audit_car_models.py --intersect` | **0 pairs** |
| coplanar faces | `audit_car_models.py --overlaps` | **0** (since t930; was 4 pairs, the wrecks 072–074) |
| slivers | `audit_car_models.py --slivers` | **20 699** (t989; a count, not a gate on its own — it must not grow) |
| duplicate triangles | `audit_car_models.py --doubles` | **0** |
| doors | `audit_car_models.py --doors` | clean |
| doorway interior | `audit_car_models.py --insides` | **149/165** doors ≥ 0.95 trim, 4 paint cells, 16 see-through, 0.997 trim (t989) |
| helper + mesh checks | `test_build_car.py` (spec 013 or the default) | **40 ok** + the one expected FAIL `mesh: non-manifold edges <N>` |
| triangle budget | `git diff` of the build log, or the summary line | the fleet is **660 955 tri / 545 367 vert** over 83 cars (t989) — a change must explain every added triangle |

## 1. The hull is chords — read the loft's rings, never the curve

`half_width_at(z)` / `outline_half_at(z)` describe the **measured curve**. What the mesh actually has is a chain of
flat quads between the loft's rings (spaced at `stations_z`, densified near arches by `arch_stations`). Any geometry
that has to sit on, or clear, the hull must read the hull itself:

- `used = loft(...)` returns the stations the loft really built (arch-clipped); it is also in `BODY.loft_rings`.
- `loft_wall_points(used, sections, z)`, `loft_surface_half(used, sections, z, y)`, `loft_wall_top(used, sections,
  top_scale, z)`, `loft_lid_y(used, sections, z, x)`, `loft_bottom_at(used, z)` — all interpolate between the ring
  corners, so they agree with the faces.
- For the three-box tub the same idea is the local helper `tub_edge_half(z)` in `build_threebox` (linear interpolation
  between the two tub rings bracketing `z`); the cabin base is `min(tub_half(z), tub_edge_half(z))` (t882 — this
  closed the last `--intersect` pairs of the fleet).
- `arch_lip_width(...)` reads the wall's half width at the z samples it is given; passing the **chord** stations and
  `ARCH_LIP_PLAN_SCALE = 1.02` widens the lip's plan so its inner face clears the chord, and `ARCH_LIP_MIN_PROUD =
  0.0012` keeps it proud after the fit. A lip laid on the curve instead lies outside the chord over the whole span.

Symptom → cause: `--intersect` pair between `car_paint`/`car_trim` or cabin/glass and the body ⇒ a sheet was placed
from the curve. Fix: rebuild from `used` (loft return) instead of from `half_width_at`/`outline_half_at`.

## 2. Outline density and the straight flank

- `DENSE_OUTLINE` (L278): wrecks, trains, trucks, tows, pickups, cars, sports, compacts and limos with enough rows use
  **every sprite row** as a station (`half_widths = row_half_widths`); `STATION_ONLY` (spec `car` numbers 7, 41, 58,
  69, 86, 33, 36, 45, 46, 57, 62, 83) and vehicles without row widths keep the sparse stations; `STATION_ONLY_BREAKS`
  = (58, 69).
- `MEASURED_SHAPES = ("hypercar", "bubble")` (the Schmidt teardrop, the Stinger bubble) keep their measured plan:
  they are the only shapes allowed to be visibly non-straight.
- `straight_side(widths, lo, hi, outline=None)` flattens the cabin span to its widest station, lifted at most
  `STRAIGHT_SIDE_MAX_LIFT = 0.5` art px above the measured width (`cell_x` × 0.5), eased over one station either
  side; the ends (first/last 14 % of the length) keep their own taper; a named 1940s body (`pontoon_40s`,
  `fastback`, `tapered`, in `spec.shape.body`) and `kind == "limo"` take the uncapped flatten; `outline=` (a body that
  is its own outline: train, wreck, box body) keeps the measured stations and sharpens a train's coupling dip.
- `PROFILE_TOLERANCE = 0.0025`, `DENSE_PROFILE_TOLERANCE = 0.006` (t907: 0.008 measured and refused — plan IoU
  −0.0005). Do not raise either without a measured fleet delta.
- `END_TAPER_MAX_CUT = 5.0` art px, `END_TIP_ROUND = 1.0` art px — the end stations are the 3-point average pulled
  back towards the raw art station; the pull-back is skipped at an end whose arch is clipped by the end plane
  (Roadster 045).
- Enforced by `carcheck.py` plan IoU (per car): min 0.9040 (SWAT Van 052), mean 0.9584 (t983). A change that lowers
  the fleet plan IoU by more than 0.0001 in the mean, or pushes any car under 0.90, is a regression.

## 3. Every detail stands proud of its host — after `fit_sprite_bounds`

The only step that moves vertices after the body is built is `fit_sprite_bounds(keep_x=0.95, keep_z=0.92)`
(02 §6): it compresses the outer 2.5 % of the half width and the outer 4 % of the half length per end. Practical rule:

- **step ≥ 0.0003 / kk**: the `--overlaps` tolerance is 0.0003, `kk` is printed in the build line (`fit %.4f %.4f`,
  it is 0.41–0.56 at the fleet's ends). A 0.6 mm step becomes 0.25 mm at kk = 0.41 and is invisible ⇒ coplanar.
  This is why `ARCH_LIP_MIN_PROUD = 0.0012` (not 0.0006, t897).
- Any step that only has to survive the **interior** of the car can be smaller; anything near an end or near the
  outer edge must be sized for the fitted `kk`.
- Details on a deck/roof are placed by the recorded surface (`BODY.deck_surface`, `deck_top_at`, `deck_surface_x`,
  `roof_surface`, `dome_surface`), never by a computed height; they sit `proud` above it and `ground` into it only
  when the ground strip is hidden (e.g. `add_flank_plate`'s `ground=0.0012`).
- A detail that has to be visible through the sprite must be inside the silhouette: `forced_panel_uv()` paints its
  faces with the flank panel's colour; `forced_plan_uv()` paints them with the sprite's plan art (Fire Truck deck,
  taxi checker).
- Enforced by: `--overlaps` (coplanar face pairs: `dmax 0.0003`, `amin 2e-7`, `cos 0.995`), `--slivers` (a thin
  sliver = `area / longest² < 0.02`), `--doubles` (duplicate triangle sets, tol 0.0001), and the default overhang
  run (SIDE 0.030 / END 0.060 / TOP 0.230 / BOTTOM 0.120 m).
- `--where` (t914) prints up to 12 hit positions per model in **model axes** (x lateral, y up, z along; the front is
  −z — verified: `car_lamp` at z −0.237, `car_lamp_rear` at z +0.414 on the Minx) so the fix is a local step change:
  `    car_paint          (+0.269 +0.204 +0.255)` — model space, x right, y up, z front-negative.

## 4. No `--intersect`: sheets must not cross

- Glass panes are offset sheets (`add_glass_panel(... offset=0.0022)`, canopy `CANOPY_GLASS_OFFSET = 0.0030`) — they
  must clear the wall they lie on by the offset *on the chords*, not on the curve (§1).
- `loft_quad` splits a ring-to-ring quad only when its diagonal bulges outside the panes; do not fight it with a
  bigger offset.
- Arch lips, floor pans, interior shells and door leaves all read the ring stations of the part they touch; a shell
  crossing a loft's underside is a crossing, not an overlap (e.g. the one-box interior shell floor sits
  `box_wall_bottom(z) + 0.002` above the body floor (t909), not on the liner drum).
- `--intersect` = 0 pairs on the whole fleet. `REG2_3D_WHEELDBG=1` and `check_wheels()` cover the tyres; a body part
  inside a tyre aborts the build (3 mm) — fix the part, never set `REG2_SKIP_WHEELCHECK=1` in a commit.

## 5. Glass panes

| rule | value / mechanism | check |
| --- | --- | --- |
| a pane fills the whole rake | `ws_glass_end = roof_front` in `build_threebox`; the **bubble** keeps 0.80 of the rake (046's pane would meet the cockpit side glass); the **rear** screen keeps 0.82 (a wedge pane to the roof folded at its top on 035); one-box `ws_t1 = lerp(bonnet, cab_rake, 0.74)` | `carcheck.py` bow (`BOW_FLAT 0.004`), `--overlaps` |
| screen width comes from the sprite | `glass.windscreen_band` / `rear_band`: `half, half_front, half_rear, corner_front, corner_rear, apex, glass_rows, coherent, arc`; `arc` = six cumulative width shares along the rows, only when the band is coherent (`coherent`); 33 cars carry an arc, the rest use `band_half_at` with `half_front/half_rear` | `carcheck.py` plan; `--intersect` |
| pane rows come from the lid's own columns | `add_screen_glass_panel` reads the column shares from the lid's vertices (`lid_edge` onwards, the `LID_STEP_FRACTIONS` points + the edge) at the pane's widest row and reuses them for every row: 4–6 columns per half; glass 45 428 tri (t907) | `--slivers`, `--doubles` |
| corner rounding | `glass_round_allow(half, radius, edge, span)` and `panel_window_ok(...)` keep a pane inside its rounded corner | — |
| a bowed screen slopes the loft | `screen_bow_warp(z0, z1)` → `loft(warp_z=…)` / `add_screen_glass_panel(warp=…)`; `follow=True` only when there is no `warp_z` (two independent slopes cross) | `carcheck.py` bow |
| `split` = the gap left for a post | `split=0.0` default; `split_pillar_half(glass, key, lo, hi, frac)` for the split windscreens | `carcheck.py` post / postS (`POST_GAP_MIN 0.008`) |
| canopy glass reads the plan | `plan_art=True` → `BODY.glass_plan_uv` → `uv_role` 2 → `bake_plan_uv` gives it the plan UV; `CANOPY_GLASS_OFFSET = 0.0030`; `add_canopy_glass_panel(inner_at, outer_at, corner, side, round_*, out_hint)` | — |
| the rear band has no profile of its own | `rear_band` is read as a half-width band; a `rear` screen profile is not implemented | — |
| synthetic bands need glass under them | `sprights`: the table-placed band is accepted only if `_band_glass_share >= 0.18` (t892) and `coherent` plus `arc` gate (t900) — otherwise the band is a painted highlight, not glass | `carcheck.py` |

## 6. Doors

- **Doorway**: taken from `door_art` (measured) when present, else from `table.door_px`; `DOORS = door_spans()`;
  `door_at(side, z)`, `rear_door_span()`. Count and sides come from `doors` in the spec (2 or 4 in the fleet, wing
  doors on the sporty bodies).
- **Cut from the loft**: the cabin flank band and the tub shoulder over a doorway are door paint (t904):
  `cabin_material` band == 0 with `|n.x| > 0.5` in a doorway → `DOOR_FIRST + index`; the tub top skin over a doorway
  → door. The door leaf is closed by its own cap at `door_interior(...)`.
- **Glass on the door**: `add_side_glass_panel(...)` on the door spans; `add_door_seams` draws the shut lines; the
  seam step is `offset=0.003`.
- **`--doors` compares the pane against the panel's own top line** (`DOOR_TOP_TOL = 0.006`, body-to-glass 3 mm) —
  a pane top below the panel top is a painted strip or a gap; clean today.
- **Interior**: every doorway looks into trim (not see-through): `door_interior(z0, z1, half, y0, y1, material=TRIM,
  half_at=None, width_at=None, bottom_at=None, breaks=(), top_at=None, wall_rows=1, warp=None)`; `top_at` follows the
  roof crown, `wall_rows` gives the wall thickness, `warp` mirrors the doorway's slope. The bead steps inside the
  shell are `steps = len(zs) - 1` (the old off-by-one stopped a shell a third of the way along its doorway, t904).
  The three-box tub interior is an arch-following shell (`bottom_at`, `width_at`); the bubble/teardrop cabins have a
  dome 12 mm inside the canopy (`loft_dome` on the same greenhouse arch stations, `_cap_inset = 0.012`, floor
  `belt + 4 mm`, t906); one-box floor `bottom_at = box_wall_bottom(z) + 0.002` (t909).
- **Enforced by** `--insides`: for each door leaf an 8 × 6 grid of rays (back-face culled) must hit trim over
  `INSIDE_TRIM_MIN = 0.95` of the doorway. Today (t989): 149/165 doors ≥ 0.95 trim, 4 cells paint, 16 see-through,
  0.997 trim overall. A new door/interior change must not lower the fleet trim or raise the see-through count.
- `--seams` checks the seam steps, `--symmetry` that left/right agree.

## 7. Wheels and arches

- `wheel(x, z, radius, wheel_width, sides=14, hub=True, inner_cap=True)` (`WHEEL_SIDES = 14`; heavy wheels
  `HEAVY_WHEEL_SIDES = 16` — both raised in t980, wheels v2)
  appends `(wx, wy=radius, wz, wr, ww)` to `BODY.wheels`. Axles: `z_front_wheel`, `z_rear_wheel` (measured rows),
  radius `car_wheel_radius(radius_scale=1.0, sprite_adjust=True)`, seat from `wheel_seat(axle_z, half)` on
  `wheel_flank(z, y)`.
- `BODY.arch_circles = [(axle_z, axle_y, radius)]` with `ARCH_RADIUS = 1.10` (the hole is 10 % larger than the tyre).
- **The arch cuts the floor, not the section** (t989, the audit's D1-1.1): a station inside a wheel arch passes its
  nominal `y_bottom` (the flank curve, shoulder and crown) and the arch's `y_cut` separately; `rounded_section(...,
  y_cut=)` starts the ring at `flank_x(y_cut)` on that curve. `loft`/`loft_dome` own that pair, `sections_out` +
  `sections_by_station(used, sections)` are what a `*_section_of(station)` rebuild must look up (a ring the arch
  lifted carries the cut height, a rebuilt section would be squeezed), the builders' `flank(z, y, outer=None)`
  defaults to `_FLANK_OUTER` (True = the bilinear reading), the tyre seat and the well drum read the diagonal
  (`outer=False`), and the tangent underside strip at the arch top is dropped. **`build.arch_pinch`** (12 car ids — spec field since t996, `vehicle_types.BUILD_OVERRIDES`:
  12, 17, 23, 24, 25, 27, 36, 37, 41, 60, 71, 76) keeps the pre-D1-1.1 squeezed section and the diagonal flank
  default — each one measured with a crossing or a lost `--insides` door cell under the rule.
- Arches cut the loft (`loft(arches=…)` → `arch_stations` densifies, `arch_low_at` lifts the sill, `_clip_quad_to_
  arches` splits faces, `pierced_slab` handles the floor), so the sill of a station inside an arch starts at the arch
  curve, never at `y_bottom`.
- `arch_liner(x, z, radius, width, sides=12, cap_inner=None, axle_y=None)` closes the well and marks its faces
  `well_layer = 1` (skipped by `check_wheels`, used by `--overlaps` to ignore the well's own wall pairs).
- `--doors`/`--insides`/`--symmetry` all read the recorded circles; change the arch radius on the spec, not in a
  detail.
- Tyre proud `carcheck.py`: `TYRE_PROUD_MAX = 0.020` (the tyre may stand at most 20 mm outside the flank).

## 8. The 1940s front (wing/pontoon bodies) — `wing_top_section`

- `wing_top_section(base, half, y_bot, y_top, ts, k, x_edge_frac, crest, crown=TUB_CROWN)` builds the pontoon's
  bonnet-valley profile: a `crest` at `x_edge_frac` of the half width and the valley inboard; `wing_zone = (z0, z1,
  wing_x_at)` records it for `bake_plan_uv` (fender tops → flank, valley wall → roof, t870).
- `wing_edges(half, x_edge_frac)` gives the two edge lines; `add_flank_details(flank, y_mid, material_default=None)`
  places fender badges/spears on `wheel_flank_plain`, not on the lifted wall.
- The valley is a real surface: details there read `BODY.deck_surface_x` / `bonnet_core_half` / `bonnet_core_z0`,
  not `deck_top_at`. A flat "catwalk" plate across the valley was rejected (it erased the valley in the plan).
- `WING_FADE = 0.22`, `WING_FADE_PITCH = 0.022`, `wing_fade_rows(...)` fade the fender into the nose/tail so the
  pontoon seam never runs into the end cap.
- `TUB_NARROW = 1.00`, `TUB_CROWN = 0.10`, `LID_RELIEF = 0.006`, `LID_STEP_FRACTIONS = (0.75, 0.50, 0.25)` — the lid's
  step points; `lid_relief_sampler` makes the lid curve the same in the section builders and in `bake_plan_uv`.

## 9. Normals, welding, shading

- `weld_body(1e-5)` merges vertices **per material**; a vertex shared by two materials keeps its duplicates (the
  weld must never bridge two materials). A door (`DOOR_FIRST + i`) never welds to the body.
- `me.set_sharp_from_angle(40°)`: an edge is hard only above 40°.
- `unify_paint_normals(me, 40°)`: paint and painted-door loops within 40° at the same point get one normal, so the
  closed door's seam does not shade as a crease (t832).
- `add_face(..., outward)` fixes the winding (an inward-facing face is back-face culled — the `--insides` probe sees
  through it). Every face must give a correct model-space `outward`; `poly_tube(..., side=…)` takes `side` for the
  axis-aligned tubes.
- `check_mesh()` aborts on: no faces / non-finite vertex / a face on a material slot that does not exist. It reports
  zero-area (must be 0), boundary edges (normal — panes are open sheets) and non-manifold edges (> 2 faces at an
  edge; **present on every model** 12–32 and **not** a build failure — `test_build_car.py` prints it as its one
  expected FAIL, do not chase it).

## 10. UV contract (see 09 for the atlas)

- `bake_plan_uv` is the only writer of the UV's last two channels: `uv_role` 0 = rule, 1 = panel (forced), 2 = canopy
  glass plan, 3 = plan (forced). Do not set UVs by hand on a face after it is built.
- Regions (`PLAN_UV_REGIONS`, `PLAN_UV_PAD = 0.008`): `plan` (0,0,.75,.75), `flank_l` (.75,0,.875,.75), `flank_r`
  (.875,0,1,.75), `rear` (0,.75,.45,1), `front` (.45,.75,.90,1), `roof` (.90,.75,1,1).
- `PLAN_ROOF_STYLES = ("fire", "taxi")` paint the roof with the plan art; other roofs use the flat roof region
  (or the panel region for the medicar/police rule).
- A new material must be added to `MATERIALS` (it creates the slots and their node colours) and to
  `MATERIAL_COLOURS`; a face on a slot that does not exist aborts `check_mesh()`. `carcheck.py` treats
  `car_paint`, `car_trim`, `car_tyre` as required and `car_chrome`, `car_lamp`, `car_lamp_rear` as optional.

## 11. Rejected ideas (do not re-try without new evidence)

| idea | why it was rejected |
| --- | --- |
| lifting the flank to the fenders without a cap (full flatten) | bowed the sprite's own waist — bricks 2 px too wide per side (Sports Limousine 033, Furore GT 083); the 0.5 px cap is the measured optimum (t677/686) |
| `DENSE_PROFILE_TOLERANCE = 0.008` | plan IoU −0.0005 fleet-wide (t907) |
| a raised bonnet "catwalk" plate across the 1940s valley | erased the valley in the plan (t870) |
| `ARCH_LIP_MIN_PROUD = 0.0006` | under the `--overlaps` tolerance after the fit's 0.41 x compression (t897) |
| a wedge rear pane to the roof (full rake) | folded at its top on 035; 0.82 stays |
| a full-rake windscreen on the bubble | met the cockpit side glass (046), 35 pairs; 0.80 stays |
| giving every station the arc's six widths | only the coherent, arc-carrying bands (`coherent` gate, t900) |
