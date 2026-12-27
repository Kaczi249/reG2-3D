# 03 — The car builder (`tools/models/blender/build_car.py`)

> **Historical.** This describes the Blender car builder `build_car.py`, removed on 2026-12-27. The cars are built by
> `tools/models/carsmith`: see [14-carsmith.md](14-carsmith.md).

> API reference form: [ai-car-manual/02-builder-api-and-bodystate.md](ai-car-manual/02-builder-api-and-bodystate.md).

12 502 lines of Python + `bmesh`, run inside Blender. It reads one spec `car_spec_NNN.json` at import time and writes
one `.glb`. This file is the map of what is inside.

```sh
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- \
    tools/specs/cars/car_spec_NNN.json assets/models/cars/car_NNN.glb
```

`--python-exit-code 1` is essential: without it Blender exits 0 after a Python traceback and the old `.glb` stays in
place, so the run looks green while the model is stale. `test_build_car.py` imports `build_car.py` as a module (the
build happens at import) and then checks the helpers and the built file.

## 1. Order of a build

1. **spec** — JSON load, `validate_spec()` (required fields, `KNOWN_KINDS`, finite numbers, stations monotonic;
   a malformed field is named instead of surfacing as a `KeyError` deep in a builder).
2. **constants from the spec** — `PIXELS_PER_CELL`, the `MATERIALS` table, door spans (`DOOR_SPANS`, `DOORS`),
   the silhouette (`half_widths`, `stations_z`, `smoothed`, `row_half_widths`), the wheels' radius (`WHEEL_RADIUS`),
   `BODY = BodyState()`.
3. **body** — dispatch by `kind` (table below).
4. **`add_measured_details(roof_top)`** — the parts measured from the sprite (details, ornaments, vents, grille,
   badges, wipers…), clipped to the body surfaces `BODY` recorded.
5. **`check_wheels()`** — every face against every tyre volume (corners, edge midpoints, centres); a penetration
   deeper than 3 mm raises `SystemExit` (bypass: `REG2_SKIP_WHEELCHECK=1`). The tyre, the rim and the
   `well_layer` faces of the arch liner are skipped. `REG2_3D_WHEELDBG=1` prints per-tyre numbers.
6. **material merge** — `car_underbody` faces become `car_trim` (same shader state; fewer draw calls).
7. **UV layer** — one `UVMap`, initialized to `(-1, -1)` (a negative u = "no sheet, use the material colour"); each
   bumper bar gets its own island's 0..1 UV (into `details.rgba`); tyres get the cylindrical tread UV
   (`TYRE_TREAD_TILES = 5` repeats round the circumference); then `bake_plan_uv()` writes the plan-atlas UVs of the
   paint faces (see [09](09-textures-materials-livery.md)).
8. **`fit_sprite_bounds(keep_x=0.95, keep_z=0.92)`** — compresses the outer bands in x/z so the model stays inside
   the sprite footprint; returns `(fit_sx, fit_sy)` and prints them.
9. **`weld_body(dist=1e-5)`** — `bmesh.ops.remove_doubles` **per material** (never across doors: a door must not
   weld to the body it swings from).
10. **`check_mesh()`** — counts vertices/faces/zero-area/boundary/non-manifold; raises on non-finite vertices or a
    face on a bad material slot; boundary edges are normal (glass panes are open sheets).
11. `bm.to_mesh(me)` → **`me.set_sharp_from_angle(40°)`** — smooth faces shade by vertex normals, an edge is hard
    only where the surface really creases.
12. **`unify_paint_normals(me, 40°)`** — paints and painted doors (`car_paint` + `car_paint_door_*` + the rear
    leaves) are one shading surface: loops at the same point within 40° are given the same normal
    (`normals_split_custom_set`), so the shut line between a door and its flank is not a visible shading seam.
13. **export** — `export_scene.gltf(export_format='GLB', use_selection=True, export_yup=True, export_apply=True,
    export_animations=False, export_extras=True)` (extras carry the door metadata on the materials).
14. a one-line summary: `built … (kind/style, name) -> path (faces, verts, zero-area, boundary, non-manifold,
    welded, unified, fit sx sy)`.

With `REG2_BUILD_STATS=1` the builder also prints the wall time of each stage (`stage_done`):
`spec, build, details, check, uv, weld, fit … export`.

## 2. Body kinds and builders

| `kind` | builder | notes |
| --- | --- | --- |
| `car`, `sports`, `compact`, `limo`, `wreck` | `build_threebox()` | tub + greenhouse; `tapered` (0), `pontoon_40s`, `finned_50s`, `fastback`, `bubble` shape branches |
| `beetle` | `build_beetle()` | one dome from bonnet to fastback tail (`dome_section`) |
| `van`, `bus`, `apc`, `buggy`, `train` | `build_onebox(bus_style)` | one-box; bus gets its own branch; bonneted vans (Medicar) read `bonnet`/`rake` from the art |
| `truck`, `tow`, `pickup` | `build_cabbox()` | cab + cargo box, pickup bed |
| `tractor` | `build_tractor()` | two cabs |
| `trailer` | `build_trailer()` | tanker / container / transporter |
| `tank` | `build_tank()` | turret, hatches |
| anything else | `build_threebox()` | default |

**The front and the rear are two decisions** (t983, the audit's S4): `build_threebox` derives `front_arch`
(`pontoon_40s` when the shape says so **or** the sprite measures the narrow bonnet widening to the cowl —
`_hood_narrow`: `hood_shape.present` with `half_front ≤ 0.50` and `half_cowl > half_front + 0.04`; `winged_50s` for
the police car; else `flush`) separately from `rear_arch` (`fastback`, `tapered_cone`, `finned_50s`, `teardrop`,
`notchback`). `pontoon_body = front_arch == "pontoon_40s"`; a `tapered` (Romero) tail is no longer a pontoon front
(it measures no bonnet at all). 8 cars change shape with this (0, 2, 13, 32, 33, 40, 47, 48).

Each builder sets `BODY.body_layout` (`threebox`, `onebox`, `cabbox`, `beetle`, `tractor`, `trailer`, `tank`) and
records on `BODY` what the later stages need: the flank function (`wheel_flank`, `wheel_flank_plain`, …), the arch
circles (`arch_circles`), the belt line (`belt_line`), the deck surface (`deck_surface`, `deck_top_at`,
`deck_surface_x`), the roof (`roof_surface`, `roof_zs`, `roof_plates`), `cabin_half`, `window_top`,
`windscreen_post_z`, the bonnet core (`bonnet_core_half`, `bonnet_core_z0`), `wing_zone` (the 1940s bonnet wings,
turn 870), `wheels`. `BODY.reset()` clears everything — a build never reads a value another build left behind;
`test_build_car.py` checks that reset.

## 3. Materials (indices in `MATERIALS`, the renderer reads the names)

Base: `car_paint`, `car_glass`, `car_trim`, `car_chrome`, `car_lamp`, `car_lamp_rear`, `car_underbody`
(merged into `car_trim` before export), `car_tyre`, `car_rim`, `car_bumper` (reads our own `details.rgba`).
Then: `car_beacon_red/blue/amber`; `car_paint_door_0..3` and `car_glass_door_0..3` (one draw range per door —
the renderer swings each panel about its own hinge); `car_paint_door_0..3L/R` and `car_glass_door_0..3L/R`
(the two leaves of a rear-face door pair); `car_paint_turret`, `car_trim_turret`, `car_chrome_turret` (rotate about
the `car_paint_turret` mesh's pivot); `car_roofsign` (taxi sign, lit by the game's taxi-light bit).

Material names carry meaning: a name containing `paint` wears the sprite (plan UVs); `door_<n>` names are parsed
with `atoi`; `glass` + `door_<n>` = door glass; `turret` names the rotating group.

## 4. Cross-sections and lofts

- `rounded_section(half_width, y_bottom, y_top, radius, top_scale, arc=4, extra_levels=(), barrel=True, crown=0.0,
  lid_relief=…)` — the tub section. `Section(list)` carries `lid_edge` (the index of the lid's edge point, so the
  later stages can walk the lid) and band tags for the wall helpers.
- `greenhouse_section(half_base, y_bottom, y_top, top_scale, arc=8, extra_levels=(), crown=0.0, round_frac=0.0,
  …)` — the cabin.
- `dome_section(...)` — the Beetle's dome.
- `arch_section(...)` — a section around the wheel arch region (lowered bottom).
- `wing_top_section(base, half, y_bot, y_top, ts, k, x_edge_frac, crest, crown…)` — the **1940s/50s front** (turn
  831): the bonnet is the high crowned dome with its cheek and horizontal tangent at x = 0, the fender crest sits
  **below** the bonnet centre, the valley (`catwalk`) between them, the bonnet narrows towards the nose
  (`half_front` 0.40 → `half_cowl` 0.60 on three-box; 0.42 → 0.62 Medicar). `wing_zone` records the panel's
  (z0, z1, x_edge) so `bake_plan_uv` paints the fender in the side lacquer and the bonnet in the roof's colour.
- `clamp_band_levels(y_bottom, y_top, extra_levels)` — squeezes the extra window levels into the body's height.
- Lid dome: `LID_STEP_FRACTIONS = (0.75, 0.50, 0.25)` — three intermediate points on the crown parabola (turn 831;
  before that the lid was two flat triangles meeting in a ridge on x = 0 — the "tent").
- `loft(...)` — the main loft: rings along z, `section_of(z)`, per-material assignment (`material_of`), arch
  clipping (`arches`), caps (a flat fan; `cap_material_of`), `warp_z`, `lid_relief`; it records its rings in
  `BODY.loft_rings` (the wheel-well drum and the tyres read them).
- `loft_dome(...)` — the dome/fender loft with `offset_x`, its own cap material and `section_of`.
- Turn 983 (the audit's S6): the lid relief is capped — `CABIN_LID_RELIEF = 0.0025` is passed to
  `lid_relief_sampler(spec, z_first, z_last, limit=…)` for the three-box greenhouse roof, which is read with
  `cabin_relief_at(z)`; the one-box lid keeps `LID_RELIEF = 0.006`.
- `_IN_SCENE = bool(globals().get("REG2_IN_SCENE"))` (t983, D1-5.2): when the module is exec'd inside a running
  Blender (`build_car_inscene.py` passes the flag in its globals instead of rewriting the source text with
  `str.replace`), the builder skips `read_factory_settings()` and the `.glb` export (`_skip_export`).
- `loft_quad(...)` — a twisted ring-to-ring quad is split along the **inner** diagonal (the exporter's outer diagonal
  stood proud of the bilinear surface the glass sits 2.2 mm off).
- `loft_sheet_warp(...)`, `lid_y_from_section`, `loft_lid_y`, `loft_lid_y(used, sections, z, x)`, `loft_bottom_at`,
  `loft_wall_points`, `loft_surface_half`, `loft_wall_top`, `pierced_slab`, `wall_polyline`, `wall_x_at`,
  `wall_y_at`, `rounded_half_at`, `dome_half_at`, `section_half_at` — the wall readers (the *curve* helpers vs the
  *ring* helpers: read the ring, not the curve — see the chord rule in [04](04-car-rules-and-pitfalls.md)).

## 5. Outline and profile helpers (the silhouette)

- `half_widths` — the 25 stations (`station_half_widths_px`), `stations_z` their z positions;
  `smoothed` — the smoothed stations; `straight_side(widths, lo, hi, outline)` flattens the middle of the body to
  the widest point (`STRAIGHT_SIDE_MAX_LIFT = 0.5`), except for the measured shapes (`MEASURED_SHAPES =
  ("hypercar", "bubble")`); the train keeps its coupling dip.
- `DENSE_OUTLINE` / `dense_outline_allowed()` — since turn 737 the `wreck` style and the one-box/box kinds
  (`van, bus, apc, train, truck, tow, pickup`) loft through **`row_half_widths_px`** (every art row) instead of the
  25 station medians; `dense_z(sub=2, …)` adds rings; `outline_breaks(z0, z1)` puts rings at the profile's turns;
  `DENSE_PROFILE_TOLERANCE = 0.006` vs `PROFILE_TOLERANCE = 0.0025` (RDP, `simplify_profile`; `smooth_profile`),
  `END_TIP_ROUND = 1.0`, `END_TAPER_MAX_CUT = 5.0`.
- `outline_half_at(z)` (row profile), `half_width_at(z)` (smoothed stations), `measured_half_at(z)`,
  `raw_half_width_at(z)`, `station_half_width(index, z)`.
- `outline_rail(offset_x, z0, z1, half_x, y_bottom, y_top, material, top_scale=0.82, min_share=0.35)` — a rail
  lofted with a ring every second art row: outer face on `outline_half_at(z) * OUTLINE_FRAC` (`OUTLINE_FRAC = 1.0`),
  inner face on `rail_inner(...)` (turn 735, tractors' mudguards / fuel tank).
- `rail_inner`, `flank_panel(...)`.

## 6. Glass

- Panes are **separate sheets** standing `offset = 0.0022` (2.2 mm) off the body wall, with rounded corners:
  `add_glass_panel(grid, material, out_hint, offset=0.0022, bevel=(True, True), plan_art=False, bevel_cols=(True, True))`,
  `add_screen_glass_panel(stations, section_of, z0, z1, allow_at, material, warp=None, follow=False, wide=False,
  …)` (the windscreen; 17 z-shares crowding the ends, `screen_bow_warp`), `add_side_glass_panel(...)` (side
  windows), `add_canopy_glass_panel(..., corner, side, offset=CANOPY_GLASS_OFFSET=0.0030)` (the canopy/teardrop cars),
  `add_flat_glass_pane`.
- Corner rounding: `glass_round_allow(half, radius, edge, span)` (`kGlassCorner = 0.34`, `GLASS_CORNER_DEFAULT =
  0.22`), `panel_window_ok(..., margin_rear=None)`, `band_half_at(half, half_front, half_rear, t)` (the tapered
  band), `split_pillar_half(glass, key, lo, hi, frac)` (the gap for a split screen — the centre pillar is the gap in
  the glass, not a geometry of its own since turn 527).
- Turn 983 (the audit's D1-3.2/D1-3.3): `bevel_cols=(bool, bool)` switches the two column bevels of a panel off —
  the split screen's two panes pass `(False, True)` / `(True, False)` so they do not round where they meet at the
  pillar; the B-pillar window gap is `max(length·0.004, 0.005)` with `pillar_before` / `pillar_after` on
  `door_window_bounds`, the slim margin is `door_window_frame(index, z0, z1)` = `max(0.006, length·0.006)`
  (`side_panel`, `cabin_material`, `pane_stations`), and `panel_window_ok` / `add_side_glass_panel` take
  `margin_rear=` for the rear edge of a pane.
- `add_glass_panel(..., plan_art=True)` sets `BODY.glass_plan_uv` — that pane gets `uv_role` 2 and reads the
  sprite's own glass band from the plan region (only the canopy/teardrop cars; door/side glass uses `(-1,-1)` and the
  flat glass tint).
- Sources of the band: `glass.windscreen_band` / `rear_band` (`half`, `half_front`, `half_rear`, `corner_front/rear`,
  `apex`), `windscreen_bow` (the measured bow, now also for table-placed bands — t868), `windscreen_split` /
  `rear_window_split`, `windscreen_post` / `rear_post`; `windscreen_arc` shapes the three-box cabin's front rings
  (t818): the measured six-share `arc` profile when the sprite has one (t900, 33 cars), else the quarter-ellipse
  from `ws_tip = half_front/half`; `ws_arched` picks the nine windscreen stations. The windscreen pane runs
  `windscreen_base .. ws_glass_end` with `ws_glass_end = roof_front` (t902; `0.80` on the bubble canopy only, and
  the rear screen keeps `rw_glass_start = 0.82`).

## 7. Doors

- `door_spans()` turns the spec (`doors`, `door_px`, `door_art`, `shape.doors`, the game's table) into `DOORS`: one
  record per door — `index`, `side`, `z0`, `z1`, `hinge_z`, `hinge_end`, `hinge_rear`, `kind` (`swing`, `lift`,
  `slide`, `rear-swing`, `ramp`, `hatch`), `swing_deg`, `slide_cells`, `lift`, `measured`. `door_at(side, z)`,
  `rear_door_material`, `rear_door_span`, `rear_cap_material`.
- The doors are **cut out of the loft faces** (`car_paint_door_N` / `car_glass_door_N`, the rear leaves are the rear
  cap faces) — nothing is hung on the body. Helpers: `door_interior` (the dark shell behind an open door: tractor
  63/64, tank 54, every one-box and cab-box body, and since t904 the three-box's tub shell below the belt and its
  cabin shell above it), `add_door_seams`, `add_door_handles`, `rear_door_cap`, `tyre_inner_x`, `interior_half`.
  `door_interior(z0, z1, half, y0, y1, material, half_at, width_at, bottom_at, breaks, top_at, wall_rows, warp)`:
  `width_at(z, y)` follows the body's own wall, `bottom_at(z)` the arch-lifted floor, `top_at(z)` the roof line,
  `wall_rows` subdivides a wall cell, `warp` follows `screen_bow_warp`. The bubble/teardrop canopies (046, 036)
  instead get a **dome** `loft_dome(..., material_of = TRIM)` 12 mm inside the canopy's own stations (t906) — a box
  cannot back a half-cylinder.
- Material extras written for the renderer: `hinge="rear"`, `swing="up"` (lift), `motion="slide"` + `slide=<cells>`,
  `motion="ramp"`, `angle=<deg>` (the measured final swing angle; the renderer's default is 1.30 rad).
- Per-door glass rides on the door (`car_glass_door_N`); the door material names carry `paint`/`glass`/`door_N` so
  the renderer's name parser finds the door, its glass and its hinge. Since t904 the door panel also carries its
  window frame: `cabin_material` returns `DOOR_FIRST + index` for the flank band over a doorway, and `tub_material`
  does the same for the tub's shoulder band outboard of the lid's edge (`_deck_z` = the side doors' z stretch).

## 8. Wheels and arches

- `car_wheel_radius(radius_scale, sprite_adjust)` → `WHEEL_RADIUS` (capped between 0.85× the formula and 1.55×),
  `wheel_seat(axle_z, half)` (seats the tyre against the body's flank, not the plan's widest point),
  `wheel(x, z, radius, wheel_width, sides=10, hub=True, inner_cap=True)` (`WHEEL_SIDES = 14`, `HEAVY_WHEEL_SIDES = 16`
  for `HEAVY_WHEEL_KINDS = truck, tow, pickup`), `add_wheels(...)`.
- Turn 980 (H83 G5, wheels v2 — the Gemini hero models' and the atelier's `wheels.py` reference): the tyre profile is
  a rounded outer shoulder into the tread crown (inner side keeps the old slope — the fuller inner crown crossed the
  Schmidt's clipped tub corner, 2 pairs on 036), the outer sidewall has a real hole (`hole_r = 0.56 r`, cut for every
  wheel including the tractors' `hub=False` inner duals — their full fan crossed the outer wheel's rim dish, 168 pairs
  on 063/064), and `hub=True` builds a lip ring (`0.52..0.58 r`), a dished barrel (`0.52 r`, `0.22 r` deep), a dark
  `car_trim` backing disc (marked `well_layer`), five `car_rim` spokes and a `car_chrome` centre cap (`0.18 r`, the
  pontoon bodies keep `0.30 r`) instead of the old flat rim fan. The whitewall band moved to `0.62..0.82 r` to stay
  outside the new lip.
- The wheel arch is a hole cut in the hull: `arch_hole_ring` (`ARCH_HOLE_SIDES = 18`), `_clip_halfplane`,
  `_clip_quad_to_arches` (Sutherland–Hodgman clip of loft quads against the arch polygon, fan-triangulated),
  `_clip_poly_to_arches` (its per-piece sibling: pieces come out of `_fan_triangles(pts)` since t983 — the
  best-shaped fan for 3–5 corners, a centroid fan from 6 — and vertices closer than 0.8 mm are dropped first:
  slivers 21 321 → 20 745),
  `arch_liner` (the well drum, `well_layer`), `arch_stations(stations, arches, steps=8)`, `in_arch`,
  `arch_low_at`, `arch_section`, `add_arch_lips` (`ARCH_LIP_OFFSET = 0.004`, `ARCH_LIP_END_TAPER = 0.45`,
  `ARCH_LIP_PLAN_SCALE = 1.02`, `ARCH_LIP_MIN_PROUD = 0.0012`, `arch_lip_ring`, `arch_lip_width`,
  `arch_lip_faces`), `add_floor_pan(half, length_frac=0.84, width_frac=0.76, …)`, `add_mud_flaps`.
- `ARCH_RADIUS = 1.10`, `ARCH_STATION_GAP = 0.004`; `arch_circles` and `last_arch_cuts` on `BODY` tell doors, floor
  pan, arch lips and interiors where the cuts really are.

## 9. Bumpers, lamps, noses, grilles, plates, mirrors

- **Bumper** — `curved_bumper(z_sign, half, y, bar_h, depth, material, sweep=None, stations=7, sides=6)` with
  rounded ends (`BUMPER_END_SHARE = 0.12`, three rings a side, `end_scale = 1 − 0.48 t²` shrinking **only the
  height** — shrinking the depth cost plan IoU, t874), `bumper_geometry`, `bumper_finish`, `bar_top`,
  `bumper_guard_at`, `add_front_bumper_details`, `add_simple_bumpers` (`PLAIN_BAR_KINDS`), `add_exhaust`.
- **Lamps** — `lamp_dome(centre, width, height, depth, material, face=-1.0, sides=8, bezel=0.0)` (sides=14 for the
  van/yellow lamps; with a bezel the fallback lenses go to 12), `lamp_bezel(centre, width, height, CHROME, face,
  sides, flare, rise)` (the chrome rim round the lens, turn 998 — `lamp_dome` draws it when `bezel > 1.0`),
  `lamp_bezel_flare(w, room_in, room_out)` (how far the rim may flare before it reaches the grille slab / the plate
  / the nose's edge; `< 1.10` → no rim; `LAMP_BEZEL = 1.24`), `add_lamps(lamp_y, size_frac=0.16, rear_hook,
  front_hook, …)` (measured lamps + fallback), `measured_lamp_like`, `lamp_side_profile`, `measured_side_lamps`,
  `add_side_markers` (`LAMP_MAX_WIDTH = 0.40`). Since turn 869 the headlamp lens is a band at the nose
  (`kHeadlampClear` in C++); the lamp position also drives the runtime beams. **The rim must share the lens's side
  count**: a 12-gon rim inside an 8-gon lens has its chords inside the lens's corners and the lens's corners poked
  through the rim (40–112 `car_chrome/car_lamp` pairs).
- **Noses** — `add_van_nose(flank, nose_z, nose_top, bar_top_y, lamp_x, twin_lamp)` (chrome frame `add_front_ring`,
  dark backing `rrect_face_fan`, 4–8 chrome bars clipped to the opening, two round lamps with chrome bezel and an
  indicator, plate on the bumper face), `add_fire_nose` (chrome-barred grille between two round headlamps over a
  chrome bumper), `add_front_grille(...)` and the generic three-box grille: `add_front_ring` surround +
  `rrect_face_fan` backing + 3–5 **upright** chrome slats (t873; `rounded_rect_outline`, `steps=3`).
- **Plate** — `add_plate(z, y, material=LAMP, face=1.0, clear_above=None, standoff=0.0)` (t872): an 8-point rounded
  rectangle with a hand-made cap (inner rectangle + 4 corner triangles + 4 edge strips — an n-gon cap fans into a
  97 × 5 mm sliver).
- **Mirrors** — `add_mirror_head(flank, z, y, side, head_w, head_h, material, depth=0.009, ground=0.0006, skirt=False)`
  (t871/t876): four rounded-rectangle rings in the (z, y) plane, base plane = max(flank) over the head's own
  footprint + 0.6 mm, read on a 7 × 5 grid, outer ring pulled in to a flat cap; `skirt` only where the head stands on
  paint. `add_mirrors`, `mirror_profile`, `mirror_base`. Three-box mirrors use `add_mirror_head` since t876
  (`head_w = clamp(L·0.020, 0.013, 0.022)`, `head_h = max(0.010, W·0.018)`, `ground = mirror_ground`).

## 10. Measured details, roof extras, flank details

- `add_measured_details(roof_height)` — reads `spec["parts"]` (details, ornaments, vents, grille, mirrors, lamps…)
  and builds them on the body surfaces (`BODY.deck_top_at`, `deck_surface_x`, `roof_surface`, `bonnet_core_half`,
  `wing_zone`, `windscreen_post_z` …). Helpers: `add_contour_part` / `add_contour_part_sym`, `contour_rows`,
  `densify_rows`, `simplify_contour_rows` (`CONTOUR_TOL = 0.0020`), `ornament_intervals`, `ornament_covered`,
  `add_deck_plate`, `add_flank_details`, `add_flank_badge`, `add_flank_plate`, `add_flank_drum`.
- Roof extras: `add_roof_extras(roof_top, roof_z0, roof_z1, roof_half, beacon_share=0.20, roof_at, roof_half_at)` —
  beacons, taxi sign, light bars, hot dog, ice cream (`icecream`: scoops lifted 1 / 1.6 / 2.2 mm, t884), roof pads,
  fire cab roof `add_fire_cab_roof`, `add_roof_pad(cx, cz, half_x, half_z, height, material, roof_y, columns=10,
  z_rows)`, `add_roof_pod`, `add_roof_lobe`, `add_aerial`.
- Flank: `add_rocker_strip`, `add_door_seams(flank, y0, y1, material=TRIM, offset=0.0030, steps=6, top, bottom)`,
  `add_door_handles`, `add_wipers`, `side_door_seams`, `add_flank_drum`, `add_arch_lips`, `flank_panel`.
- `forced_panel_uv(...)` / `forced_plan_uv(...)` context managers set `BODY.uv_force_panel` / `uv_force_plan` for the
  faces built inside them (fender tops, bonnet, etc.).

## 11. UV bake and post-processing

- `PLAN_UV_PAD = 0.008`; `PLAN_UV_REGIONS`: `plan` (0,0,0.75,0.75), `flank_l` (0.75,0,0.875,0.75), `flank_r`
  (0.875,0,1,0.75), `rear` (0,0.75,0.45,1), `front` (0.45,0.75,0.90,1), `roof` (0.90,0.75,1,1);
  `PLAN_ROOF_STYLES = ("fire", "taxi")` — only those two wear the sprite's plan art on the roof (every other car
  samples one flat roof colour). `plan_uv(region, fu, fv)`.
- `bake_plan_uv()` picks the region per face from position and normal: top faces / faces inside the outline → plan;
  flank faces inside the rim band → flank; nose/tail inside the end band → end panel; the rest → plan; `uv_role` 2 =
  canopy glass. Faces over the sprite's tyres are forced to the flank panel (`forced_panel_uv`), steep shoulders are
  sent to the flank (so the sprite's top-down windows never show on a shoulder), the `wing_zone` paints the fender
  in the lacquer and the bonnet in the roof colour.
- `fit_sprite_bounds(keep_x=0.95, keep_z=0.92)`; `weld_body(dist=1e-5)` per material; `check_mesh()`;
  `me.set_sharp_from_angle(40°)`; `unify_paint_normals(me, 40°)`; export.

## 12. Switches

| switch | effect |
| --- | --- |
| `REG2_BUILD_STATS=1` | per-stage wall times after the build line |
| `REG2_BUILD_SKIP=wipers,seams,…` | comma list of builder parts to leave out (checked by `skipped(name)`); e.g. `REG2_BUILD_SKIP=split` returns 0 for the old single-sheet split; used for A/B experiments |
| `REG2_SKIP_WHEELCHECK=1` | do not abort on a body face inside a tyre (> 3 mm) |
| `REG2_3D_WHEELDBG=1` | print per-tyre penetration / wheel-check details |

## 13. What is deliberately *not* in the builder

- no read of `sections` (the anatomy report is documenting, not driving geometry);
- no `scipy`, no `PIL`: only `bpy`, `bmesh`, `mathutils`, stdlib;
- no external texture files: the sprite is read by the **renderer** at runtime (the model only carries UVs);
- no hand-tuned per-car geometry tables beyond the shared `vehicle_types.py` profile and the `BODY_SHAPES` /
  `STYLE_OVERRIDES` / `SPLIT_SCREENS` / `DOOR_SWINGS` dictionaries.
