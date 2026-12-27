# AI car manual — 02: builder API, mesh layers, the BODY contract

> **Historical.** This describes the Blender car builder `build_car.py`, removed on 2026-12-27. The cars are built by
> `tools/models/carsmith`: see [14-carsmith.md](../14-carsmith.md).

`tools/models/blender/build_car.py` is one 12 502-line script that **builds the whole model at import time** (there
is no `main()`): it reads `sys.argv` after `--` for `<car_spec.json> <out.glb>`, then executes top to bottom.
`test_build_car.py` sets `sys.argv` the same way and imports the file as a module. Any top-level side effect you
add runs in tests too — keep new code in functions called from the pipeline.

## 1. The pipeline as the file executes it (line numbers at t914)

| lines | what runs |
| ---: | --- |
| 1–97 | args, spec load, `KNOWN_KINDS`, `validate_spec`, `stage_done` (`REG2_BUILD_STATS=1`) |
| 99–165 | scene reset; the `MATERIALS` list and its index constants (`PAINT`, `GLASS`, …, `DOOR_FIRST`, `TURRET_*`, `ROOFSIGN`); `TUB_NARROW`, `TUB_CROWN`, `WING_FADE*`, `LID_RELIEF`, `lid_relief_sampler` |
| 166–265 | arc/wheel constants (`TUB_ARC = 4`, `CABIN_ARC = 6`, `ARCH_RADIUS`, `WHEEL_SIDES`, `HEAVY_WHEEL_SIDES`, `CONE_ARC`, `ARCH_STATION_GAP`, `CORE_ARC`, `FENDER_ARC`, `GR_MAX_*`); `kind, style, length, width, art_w, art_h, cell_x, cell_z, table`, `half_widths`, `stations_z`, `smoothed`, `row_half_widths` |
| 266–600 | outline helpers: `STATION_ONLY`, `dense_outline_allowed`, `DENSE_OUTLINE`, `MEASURED_SHAPES`, `STRAIGHT_SIDE_MAX_LIFT`, `END_*`, `straight_side`, `cabin_stations`, `measured_cabin_z`, axle z (`z_front_wheel`, `z_rear_wheel`), `car_wheel_radius`, `BASE_CLEARANCE`, `wheel_seat`, `passenger_car_height` |
| 601–975 | doors: `DOOR_SWINGS`, `DOORS = door_spans()`, `door_at`, `rear_door_material/span`, `rear_cap_material`, `rear_door_cap`, `tyre_inner_x`, `interior_half`, `door_interior`, `with_stations`, `wing_fade_rows` |
| 1003–1117 | `BodyState` + `BODY = BodyState()` (§6) |
| 1120–1335 | profile maths: `lerp`, `clip_profile_at`, `truncate_profile_at`, `clamp`, `simplify_profile`, `dense_z`, `outline_breaks`, `half_width_at`, `outline_half_at`, `measured_half_at`, `raw_half_width_at`, `station_half_width`; `MATERIAL_COLOURS` |
| 1328–1510 | **`bm = bmesh.new()`**, the two face layers (`uv_role_layer`, `well_layer`), `forced_panel_uv` / `forced_plan_uv`, material creation, `to_blender`, `V`, `add_face`, `box`, `tri`, `quad`, `add_welded_grid`, `tube`, `poly_tube` |
| 1548–1640 | glass helpers: `glass_round_allow`, `panel_window_ok`, `glass_band_params`, `band_half_at`; `class Section`, `clamp_band_levels` |
| 1656–1936 | sections and walls: `rounded_section`, `greenhouse_section`, `wall_polyline`, `wall_x_at`, `wall_y_at` |
| 1959–2410 | glass panes: `add_glass_panel`, `add_flat_glass_pane`, `thin_shares`, `thin_z_rows`, `add_side_glass_panel`, `loft_sheet_warp`, `add_screen_glass_panel`, `add_canopy_glass_panel`, `screen_bow_warp`, `arch_section`, `loft_quad` |
| 2431–2847 | loft core: `pierced_slab`, `loft`, `loft_bottom_at`, `loft_wall_points`, `_wall_half`, `loft_surface_half`, `loft_wall_top`, `lid_y_from_section`, `loft_lid_y` |
| 2847–3243 | wheels/arches: `wheel` (records `BODY.wheels`), `arch_hole_ring`, `_clip_halfplane`, `_clip_quad_to_arches`, `arch_liner` (marks `well_layer`), `arch_low_at`, `arch_stations`, `in_arch`, `add_floor_pan` |
| 3243–3930 | bumpers, rails, lamps: `bumper_finish`, `bumper_geometry`, `curved_bumper`, `rounded_rail`, `rail_inner`, `outline_rail`, `lamp_dome`, `mirror_profile`, `symmetrize_profile`, `add_contour_part_sym`, `measured_lamp_like`, `lamp_side_profile`, `measured_side_lamps`, `add_lamps`, `bumper_guard_at`, `add_front_bumper_details`, `bar_top`, `add_simple_bumpers` |
| 3931–4366 | measured contours and roof pieces: `simplify_contour_rows`, `contour_rows`, `densify_rows`, `add_contour_part`, `add_deck_plate`, `add_roof_pad`, `add_roof_pod`, `add_roof_lobe`, `wing_edges`, `wing_top_section`, `add_flank_badge`, `add_flank_details`, `ornament_*` |
| 4366–5044 | `add_measured_details(roof_height)`, `add_wheels`, `add_roof_extras`, `add_fire_cab_roof`, `rest_on_surface`, `split_pillar_half`, `section_half_at`, `rounded_half_at`, `dome_half_at`, `skipped` |
| 5048–5941 | the detail builders: `add_rocker_strip`, `arch_lip_ring/width`, `add_arch_lips`, `arch_lip_faces`, `add_flank_plate`, `add_flank_drum`, `add_door_handles`, `add_side_markers`, `add_mirror_head`, `add_mirrors`, `mirror_base`, `add_plate`, `add_front_grille`, `rounded_rect_outline`, `add_front_ring`, `rrect_face_fan`, `add_van_nose`, `add_fire_nose`, `add_exhaust`, `add_wipers`, `side_door_seams`, `add_door_seams`, `add_mud_flaps`, `add_aerial`, `dome_section`, `loft_dome`, `smooth_profile` |
| 6076–6493 | `build_beetle` |
| 6493–9049 | `build_threebox` (the three-box family: `tapered`, `pontoon_40s`, `finned_50s`, `fastback`, `bubble`, `teardrop`) |
| 9049–10247 | `build_onebox` (van, bus, apc, buggy, train) |
| 10247–11052 | `build_cabbox` (truck, tow, pickup) |
| 11052–11381 | `build_tractor` |
| 11381–11598 | `build_trailer` |
| 11598–11893 | `build_tank`, `flank_panel` |
| 11955–11979 | **the dispatch** (by `kind`, sets `BODY.body_layout`), then `add_measured_details(roof_top)` |
| 11982–12040 | `check_wheels()` (aborts > 3 mm), underbody→`car_trim` merge |
| 12052–12123 | UV layer init `(-1, -1)`, bumper islands, tyre tread UV |
| 12125–12303 | `PLAN_UV_PAD/REGIONS`, `PLAN_ROOF_STYLES`, `plan_uv`, **`bake_plan_uv`** |
| 12303–12344 | **`fit_sprite_bounds()`** |
| 12344–12379 | **`weld_body()`** |
| 12379–12404 | **`check_mesh()`** |
| 12404–12476 | `me.set_sharp_from_angle(40°)`, materials append, **`unify_paint_normals`** |
| 12476–12502 | glTF export + the one-line `built …` summary |

## 2. Mesh layers and override contexts

| layer | defined | set by | read by |
| --- | --- | --- | --- |
| `uv_role_layer` (`bm.faces.layers.int.new("uv_role")`) | 1331 | `add_face` from `BODY.uv_force_plan`→3, `BODY.uv_force_panel`→1, `BODY.glass_plan_uv`→2, else 0 | `bake_plan_uv` (3=plan, 1=panel, 2=canopy glass, 0=rule) |
| `well_layer` (`…int.new("wheel_well")`) | 1334 | `arch_liner`'s `well_face` → 1 | `check_wheels` (skips those faces), nothing else |

- `with forced_panel_uv():` → faces built inside read the flank panel colour (mudguards/arch lips over the sprite's
  tyres). `with forced_plan_uv():` → faces inside read the sprite's plan art (Fire Truck deck, taxi checker, roof
  drawings). Both save/restore the previous value, so they nest.
- `add_glass_panel(..., plan_art=True)` sets `BODY.glass_plan_uv` for the faces it builds (restore it yourself if
  you call it mid-flight — the builders wrap it).
- Do **not** write `uv_role_layer` or `well_layer` by hand except where `arch_liner` does (`face[well_layer] = 1`).

## 3. Primitive signatures (model space throughout)

Points are tuples `(x, y, z)` in **model space**; `outward` / `normal` vectors are model-space too.

```python
to_blender(p) -> Vector((p[0], -p[2], p[1]))        # model space -> Blender space (only V() calls it)
V(p) -> BMVert                                       # bm.verts.new(to_blender(p))
add_face(verts, material, outward, smooth=True) -> BMFace | None
    # dedupes coincident corners, drops zero-area, sets material_index / smooth / uv_role, flips winding to `outward`
box(centre, size, material)                          # axis-aligned box, 6 flat quads (triple = full size)
tri(p0, p1, p2, material, normal)   quad(p0, p1, p2, p3, material, normal)   # flat, smooth=False
add_welded_grid(grid_pts, mat_of, outward_of=None, smooth=True, sharp_perimeter=False) -> [BMFace]
    # grid_pts[r][c] = (x, y, z); rows along z decreasing, columns along x increasing; shared BMVerts
loft_quad(v0, v1, v2, v3, p0, p1, q1, q0, material, outward)
    # one ring-to-ring quad; p0..q1 are the section points (x, y) of the same corners; splits a twisted quad
    # along the diagonal whose middle lies further inside (keeps the hull under the glass sheets)
tube(p0, p1, radius, material, sides=10, radius_end=None, cap=True)
poly_tube(points, radius, material, sides=8, radius_end=None, cap=True, side=None)
```

Sections (each returns a list of `((x, y), (nx, ny), tag)` points in perimeter order; `tag` = flank band tag or −1):

```python
rounded_section(half_width, y_bottom, y_top, radius, top_scale, arc=4, extra_levels=(), barrel=True,
                crown=0.0, bulge=0.0, lid_relief=None)
greenhouse_section(half_base, y_bottom, y_top, top_scale, arc=8, extra_levels=(), crown=0.0, round_frac=0.0,
                   lid_relief=None)
dome_section(half, y_bottom, y_top, top_scale=0.45, sill=0.72, shoulder=0.42, arc=8)
wing_top_section(base, half, y_bot, y_top, ts, k, x_edge_frac, crest, crown=TUB_CROWN)
arch_section(half_width, y_bottom, y_top, belt)
clamp_band_levels(y_bottom, y_top, extra_levels) -> [y, …]   # sorted, ≥ 2 % of the height apart
```

`Section` is a `list` subclass with one extra attribute `lid_edge` = the index of the point where the flank wall turns
over into the lid (the screen panes clamp their width to it; `wall_polyline` and `add_screen_glass_panel` read it).

Lofts:

```python
loft(stations, material_of, top_scale, arches=(), extra_levels=(), cap=True, barrel=True, cap_material_of=None,
     cap_rear=True, warp_z=None, crown=0.0, bulge=0.0, section_of=None) -> used
    # stations: [(z, half_width, y_bottom, y_top)]; returns `used` (stations after arch clipping) and records it in
    # BODY.loft_rings; cap=True closes both ends with a flat fan (cap_rear=False leaves the rear open)
loft_dome(stations, material_of, arches=(), cap=True, offset_x=0.0, cap_material=PAINT, section_of=None,
          extra_levels=(), warp_z=None, centre_of=None)                 # returns None; records nothing
outline_rail(offset_x, z0, z1, half_x, y_bottom, y_top, material, top_scale=0.82, min_share=0.35)
    # a rail lofted every second art row on outline_half_at(z) * OUTLINE_FRAC (tractors' guards/tank)
```

Wall readers — **read the rings the loft actually built, never the smooth curve** (the chord rule, 03 §1):

```python
loft_wall_points(used, sections, z, bilinear=False)      # the ring section at z (used = what loft() returned)
loft_surface_half(used, sections, z, y, outer=False)     # half width of the loft's surface at (z, y)
loft_wall_top(used, sections, top_scale, z)              # where the wall ends and the lid begins
loft_lid_y(used, sections, z, x)                         # lid height at (x, z) from the rings
loft_bottom_at(used, z)                                  # underside height (arch-clipped) at z
wall_polyline(stations, section_of, z) -> Section        # re-sampled polyline of a section at z (keeps lid_edge)
```

Wrong vs right — the same wall, read two ways:

```python
# WRONG: the measured curve while the hull loft is a chord between its rings
cabin_base_half = tub_half(z)
# RIGHT: the chord the loft really built (tub_edge_half is a local helper of build_threebox; the last --intersect
# pairs of the fleet were exactly this, Land Roamers 022/030, turn 882)
def tub_edge_half(z):
    ...  # linear interpolation of the half width between the two rings of tub_used that bracket z
cabin_base_half = min(tub_half(z), tub_edge_half(z))
```

The same rule for arch lips on a cab: pass the cab's/cargo's ring stations into `zs` (the stations ahead of the
axle) — never place the lip on a curve.

Glass panes (sheets lying `offset = 0.0022` off the wall; `CANOPY_GLASS_OFFSET = 0.0030`):

```python
add_glass_panel(grid, material, out_hint, offset=0.0022, bevel=(True, True), plan_art=False,
                bevel_cols=(True, True))   # bevel_cols = the two column bevels; a split screen passes
                # (False, True) / (True, False) so the panes stay square at the pillar (t983)
add_screen_glass_panel(stations, section_of, z0, z1, allow_at, material, warp=None, follow=False, wide=False,
                       plan_art=False, wall_columns=False, split=0.0, col_step=0.2, offset=0.0022)
add_side_glass_panel(stations, section_of, z0, z1, y0, y1, margin, radius, side, material, margin_rear=None)
add_canopy_glass_panel(stations, section_of, z0, z1, inner_at, outer_at, material, corner=0.0, side=1.0,
                       round_inner=True, round_front=True, round_rear=True, out_hint=(0.0, 1.0, 0.0),
                       glass_offset=CANOPY_GLASS_OFFSET)
glass_round_allow(half, radius, edge, span)   band_half_at(half, half_front, half_rear, t)
```

## 4. The `BODY` contract (`BodyState`, line 1003)

Every builder (`build_<kind>`) fills the fields the later stages read; `BODY.reset()` clears **all** of them
(`test_build_car.py` checks it). If you write a new builder or a new detail that depends on the body, record what it
needs here — never stash state in a module global.

| field | type / signature | set by | read by |
| --- | --- | --- | --- |
| `body_layout` | str: `threebox`, `onebox`, `cabbox`, `beetle`, `tractor`, `trailer`, `tank` | the dispatch (11955) | `bake_plan_uv` (onebox roof rule), tests |
| `wheels` | `[(x, axle_y, axle_z, radius, half_width)]` (append by `wheel()`) | `wheel()` | `check_wheels`, tyre tread UV, arch builders |
| `loft_rings` | `[used, …]` (append by `loft()`) | `loft()` | `add_floor_pan`, interior helpers |
| `arch_circles` | `[(axle_z, axle_y, radius)]` (`BODY.arch_circles[:] = arches`) | each body builder | doors, floor pan, arch lips, interiors, `add_measured_details` |
| `last_arch_cuts` | `[(z0, z1)]` | `loft` | floor pan, details near the arch |
| `wheel_flank` | `callable(z, y[, outer]) -> half` | each body builder | `add_wheels` (`wheel_seat`), `add_arch_lips`, details on the flank |
| `wheel_flank_plain` | `callable(z, y) -> half` | three-box, one-box, cabbox | details that sit on the unlifted (pre-arch) wall (`arch_lip_width`, mud flaps, liners) |
| `wheel_flank_min`, `wheel_flank_min_plain` | `callable(z, y) -> half` | `build_cabbox` (the narrowest of cab/cargo shells) | `arch_liner` clamp |
| `liner_flank` | `callable(z, y, outer=False) -> half` | three-box (pointed at `tub_flank`) | `arch_liner` when it differs from `wheel_flank` |
| `belt_line` | float **y** | three-box, one-box, cabbox, tractor, beetle, tank | doors (panel top), glass, details |
| `window_top` | float **y** | one-box, cabbox, tractor, three-box | the door glass top |
| `cabin_half` | float **half width** | one-box, three-box, beetle | glass, door windows |
| `deck_surface` | `callable(z) -> y` | three-box, one-box, tractor, beetle | measured details on the deck (`add_measured_details`) |
| `deck_top_at` | `callable(x, z) -> y` | three-box | measured details (bonnet ornaments/vents across x) |
| `deck_surface_x` | `callable(x, z) -> y` | three-box | measured details on the narrow 1940s bonnet (`bonnet_top_at`) |
| `deck_bonnet_end` | float **z** | three-box, one-box | measured details (clamp at the windscreen foot) |
| `deck_glass_edge` | float **z** or None | three-box | measured boot details (start under the rear glass) |
| `deck_half_at` | `callable(z) -> half` | three-box | measured details on a tapered deck |
| `deck_zs` | `[z, …]` (ring stations) | three-box | measured details sampled across the deck |
| `bonnet_core_half` | `callable(z) -> half` | three-box, one-box | details on the narrow bonnet core |
| `bonnet_core_z0` | float **z** | three-box, one-box | same (start of the core) |
| `wing_zone` | `(z0, z1, wing_x_at)` with `wing_x_at(z) -> fraction` | three-box (Medicar / Cop Car `wing_top_section` path), one-box | `bake_plan_uv` (fender = flank lacquer, valley wall = roof), `wing_edges` in details |
| `roof_surface` | `callable(x, z) -> y` | three-box | `add_roof_extras(roof_at=…)` (decorated roofs), measured roof details |
| `roof_zs` | `[z, …]` (cabin ring stations) | three-box | roof pads sampled at the cabin's rings |
| `roof_plates` | `[(roof_top, z0, z1)]` (append by `add_roof_extras` / `build_beetle`) | roof builders | `bake_plan_uv` (`on_roof` → flat roof colour) |
| `dome_surface`, `dome_half_at_height` | `callable(z) -> y`, `callable(h) -> half` | `build_beetle` | details on the Beetle dome |
| `rear_door_ys` | `(y0, y1)` | `build_cabbox` (truck rear doors) | rear door face + glass |
| `windscreen_post_z` | float **z** or None | three-box | measured hood details clipped ahead of the split post |
| `glass_plan_uv` | bool | `add_glass_panel(plan_art=True)` | `add_face` → `uv_role` 2 (canopy glass reads the plan) |
| `uv_force_panel`, `uv_force_plan` | bool | `forced_panel_uv()` / `forced_plan_uv()` | `add_face` → `uv_role` 1 / 3 |

Things that **stay module-level** (the spec's numbers, the same for the whole build): `width`, `length`, `half_widths`,
`stations_z`, `row_half_widths`, `DOORS`, `cell_x`, `cell_z`, `art_w`, `art_h`, `WHEEL_RADIUS`, `kind`, `style`,
`table`, `PART_INFO`.

## 5. UV bake (`bake_plan_uv`) — what the rule does, per face of a `paint` material

1. A face with `uv_role == 2` and a glass material (canopy): the **plan** UV of its (x, z) — handled before the rule.
2. `uv_role == 3` → `plan`; `uv_role == 1` → `panel` (the flank panel's colour at the top height).
3. A top face (`ny > 0.7`) on a `roof_plates` range → `roof` (the flat roof colour) — except `PLAN_ROOF_STYLES =
   ("fire", "taxi")` where the roof wears the plan art, the `medicar`/`police` style rule (fender → `flank`, bonnet →
   `roof`), and one-box bodies (every top face outside the roof plate → `roof`).
4. Any other top face → `plan` (for the pontoon/finned bodies: fender tops outboard of the valley → `flank`).
5. A sideways face (`|nx| ≥ |nz|`, `|nx| > 0.15`): the valley wall (`|x| < wing_crest`) → `roof`; inside the rim
   band (`local_half − |cx| ≤ band_x + 0.5·cell_x`, `local_half = raw_half_width_at(cz)`) → `flank`; else `panel`.
6. A face near the end (`0.5·length − |cz| ≤ end_band + 0.5·cell_z`) → `front`/`rear`; else `panel`/`flank`.
7. `side_region = "flank_r" if cx > 0 else "flank_l"`.
8. `plan` UV = `(fx, along)`; `flank`/`panel` UV = `(t, along)`; `roof` = `(0.5, 0.5)`; `front`/`rear` = `(fx, t)`
   where `fx = x/width + 0.5`, `along = 0.5 − z/length`, `t = y/top`, `top = min(mesh top, width)`.

`PLAN_UV_REGIONS`: `plan` (0,0,0.75,0.75); `flank_l` (0.75,0,0.875,0.75); `flank_r` (0.875,0,1,0.75); `rear`
(0,0.75,0.45,1); `front` (0.45,0.75,0.90,1); `roof` (0.90,0.75,1,1); every region inset by `PLAN_UV_PAD = 0.008`.

## 6. `fit_sprite_bounds(keep_x=0.95, keep_z=0.92)` — the exact algebra

Run **after** the body, details and wheels (the whole `bm`), before `bake_plan_uv`/`weld_body`/normals. Per axis
(`x` with `extent = width`, `y` — which is model **z** — with `extent = length`):

```
half = extent / 2
for each side s ∈ {+1, −1}:
    amax = max(coord·s over all verts)                 # the extreme on that side
    if amax <= half + 1e-6: continue                   # this side already fits
    lim = half · keep                                  # the compression zone starts here
    kk  = (half − lim) / (amax − lim)                  # maps [lim, amax] onto [lim, half]
    for every vertex with coord·s > lim:
        coord ← s · (lim + (coord·s − lim) · kk)       # only the overshooting side is touched
returns (kx, ky)  = the smallest kk of each axis (1.0 = the axis already fitted)
```

Consequences you must design for:

- Only the outer **2.5 % of the full width** (`keep_x = 0.95` is 95 % of the **half** width) and the outer **4 % of
  the full length** per end (`keep_z = 0.92` of the half length) are compressed — the middle is untouched.
- A detail standing a distance `p` outside `lim` keeps `p · kk` after the fit. `kk` is measured per model: the
  fleet's end zones compress to **0.48–0.56** (`fit_sy`), the Fire Truck's x zone to **0.41** (t897). So a
  pre-fit step `p` must satisfy `p · kk ≥ 0.0003` (the `--overlaps` tolerance): with `kk = 0.5` that is **p ≥ 0.6 mm**,
  with `kk = 0.41` **p ≥ 0.73 mm**. `ARCH_LIP_MIN_PROUD = 0.0012` exists for exactly this (0.6 mm → 0.25 mm after a
  0.41 fit was under the tolerance, t897).
- The fit prints `fit %.4f %.4f` (sx, sy) in the `built …` line: read it for the car you are editing; a smaller
  `kk` means a bigger compression.
- Do not compensate by moving the detail after the fit — the order is fixed; compute the pre-fit offset.

## 7. `skipped(name)` — `REG2_BUILD_SKIP`

`REG2_BUILD_SKIP=lamps,wipers` makes `skipped("<token>")` true, for A/B isolation (which detail causes an overlap /
sliver). Tokens currently tested in the builder: `lamps`, `deck`, `badges`, `flank`, `measured`, `roof`, `split`,
`rocker`, `archlips`, `handles`, `markers`, `mirrors`, `plate`, `grille`, `exhaust`, `wipers`, `seams`, `mudflaps`,
`aerial`, `spear`. A new detail builder should check a token of its own.

## 8. `check_wheels`, `check_mesh`, `weld_body`, `unify_paint_normals` (what they demand)

| function | demand | override / debug |
| --- | --- | --- |
| `check_wheels()` (11982) | every face (corner, edge midpoint, centre) against every tyre in `BODY.wheels`; a point deeper than **3 mm** inside a tyre aborts `SystemExit` — skipped: `car_tyre`, `car_rim`, faces with `well_layer` | `REG2_SKIP_WHEELCHECK=1` (do not commit a model that needed it); `REG2_3D_WHEELDBG=1` prints the spots |
| `weld_body(1e-5)` (12344) | `remove_doubles` **per material** (a vertex shared by 2 materials is left alone); a door never welds to the body | — |
| `check_mesh()` (12379) | non-finite vertices, a face on an invalid material index → abort; reports zero-area, boundary, non-manifold counts | zero-area is 0 because `add_face` dedupes |
| `me.set_sharp_from_angle(40°)` | an edge is hard only above 40° between smooth faces | — |
| `unify_paint_normals(me, 40°)` (12407) | loops of paint + painted door materials at one point within 40° get one normal | — |
