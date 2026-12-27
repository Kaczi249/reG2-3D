# AI car manual — 01: the spec and the profile tables

> **Historical.** This describes the Blender car builder `build_car.py`, removed on 2026-12-27. The cars are built by
> `tools/models/carsmith`: see [14-carsmith.md](../14-carsmith.md).

Every car is built from one JSON spec, `tools/specs/cars/car_spec_NNN.json` (NNN = game model id), which holds
**measurements only** (no geometry). Everything the builder knows about a car comes from here or from the shared
tables in `tools/cars/vehicle_types.py` (§3). Change a measured number → change the measurement tool and re-dump
(§4); change a guessed height → change `vehicle_types.py` and re-dump.

## 1. Typed schema — `car_spec_NNN.json`

`I` integer, `F` float, `B` bool, `S` string, `[..]` array. Lengths marked *(px)* are sprite pixels of the art
(1 cell = 64 px); `cells` are model units. Rows are **spec art rows: row 0 = the front**.

| field | type | unit | what it is / who reads it |
| --- | --- | --- | --- |
| `car` | I | — | model id (0..86, gaps 9, 15, 20, 43) |
| `name`, `type`, `style` | S | — | display name, body kind (`car, sports, compact, limo, beetle, van, bus, apc, buggy, train, wreck, truck, tow, pickup, tractor, trailer, tank`), style variant; `type`/`style` drive the builder's dispatch |
| `shape.body` | S | — | `BODY_SHAPES` name (`""` = default three-box; `tapered`, `pontoon_40s`, `finned_50s`, `hypercar`, `fastback`, `bubble`) |
| `shape.doors` | S | — | `"up"` for lifting doors (`DOOR_SWINGS`), else `""` |
| `hood_shape` | obj | fraction | `{present: B, half_front: F, half_cowl: F, row_front: F, row_cowl: F}` — the measured narrow bonnet (catwalk); `half_*` as a fraction of the half width |
| `sprite` | I | — | the car sprite index in the atlas (`[sprite]` in the runtime sheet) |
| `size_px` | `[I, I]` | px | the game's `car_info` `w, h` → `width = w/64`, `length = h/64` cells |
| `art_px` | `[I, I]` | px | size of the opaque art (`art_w, art_h`); rows and columns are in this space |
| `cells_per_px` | `[F, F]` | cells/px | `[size_px[0]/64/art_w, size_px[1]/64/art_h]` = `cell_x, cell_z` |
| `canvas_px`, `art_rect` | `[I, …]` | px | sprite canvas `[w, h]` and the art's bounding box `[x0, y0, x1, y1]` in the canvas (the bbox is measured at `ALPHA_SOLID` = 128 since t983, not any alpha > 0) |
| `table` | obj | **px** | the game's car table: `{front_window, rear_window, front_wheel, rear_wheel}` — offsets **in sprite pixels from the car's centre, positive towards the front** (same space as `door_px`). Fallback for the cabin band and the axle rows; `z = -value / 64` for a window/wheel offset |
| `station_half_widths_px` | `[[F, F] × 25]` | `[row, half]` half in cells | the silhouette at 25 stations: `[station_row, half_width]`; `half_width_at(z)`, `straight_side`, `carcheck.plan_iou` |
| `row_half_widths_px` | `[F × art_h]` | cells | the silhouette at **every art row** (index = row, row 0 front); the dense outline (`DENSE_OUTLINE`, `outline_half_at(z)`) |
| `wheels` | `[{x, y, rx, ry, area} × n]` | px | measured tyre blobs in the art: centre `x, y` and radii `rx, ry` (px), pixel `area` |
| `lamp_front`, `lamp_rear` | `[{front, x, y, w, h, area, shape, fill, colour[, kind]} × n]` | px | measured lamp blobs: centre, size, `shape` (`round`/`bar`), `fill` (fill ratio), colour name; optional `profile` (row-wise outline, cells) |
| `lamp_px` | `[[found, x, y], [found, x, y]]` | px from the sprite centre, front = +y | the **game's** own lamp pixels (`REG2_3D_CARDBG`), the same pixels the top-down view puts its light cones on |
| `glass.roof`, `glass.windscreen`, `glass.rear_window` | `[I, I]` or `null` | rows | the cabin bands along the centre line (`[first_row, last_row]`) |
| `glass.canopy` | B | — | whole cabin is glass (convertible / bubble canopy) |
| `glass.windscreen_split`, `glass.rear_window_split` | B | — | two panes with a centre pillar (the pillar is a **gap**, see 03 §4) |
| `glass.windscreen_post`, `glass.rear_post` | obj | `x` fraction of half width, `w` share of the width | `{present: B, x: F, w: F}` — where the pillar stands and how wide it is |
| `glass.windscreen_band`, `glass.rear_band` | obj | — | the measured plan of each screen: `half` (widest share of the half width), `half_front`, `half_rear` (taper), `corner_front`, `corner_rear` (share of the band the corners round over), `apex` (row where a V rear window closes), `glass_rows: [r0, r1]`, **`coherent: B`** (no row jumps by > 45 % of the widest row), **`arc: [F × 6]`** (the pane's plan profile cowl → roof as six width shares, cumulative max; `[]` if the band is not a dome) |
| `glass.windscreen_bow` | obj | `px`, `half_px` | `{px: F, half_px: F}` — how far the screen's front edge bows back at its outer columns, and at which half width |
| `glass.windscreen_measured`, `glass.rear_window_measured` | B | — | `false` = the band was placed from the table (**synthetic** — a position, not proof of glass) |
| `glass.roof_livery` | B | — | the roof carries a painted emblem/livery (> 12 % of its pixels with `chroma_dist > 0.10`; 24 cars, t983): `bake_plan_uv` keeps that roof on the plan art instead of a flat roof colour |
| `beacon`, `roof_sign` | obj or `null` | — | measured roof beacon / taxi sign |
| `doors`, `seats` | I | — | doors in the game table; seats from `car_info` |
| `door_px` | `[[rx, ry] × n]` | px | the game's door entry points: `rx` lateral from the centre (wraps by 64: `±64` = a rear-face door), `ry` along, positive = front |
| `door_art` | `[{…} × n]` | mixed | the measured doorway per door (see §2): `door, side (left/right), rx, ry, kind (swing/lift/slide/rear-swing/ramp/hatch/none), hinge_end (front/rear), lift, row0, row1, col0, col1, hinge_row, hinge_col, art_h, art_w, length_px, z0, z1, hinge_z` (cells), `open_frac: [F × 4]`, `leaf_deg: [F × 4]`, optionally `slide_px`, `slide_cells` |
| `sections` | obj | — | the anatomy: `layout`, `y_first`, `y_last`, `length_px`, `half_max`, `corner {front, rear}`, `axles`, `wheel_rows`, `sections: [{name, row0, row1, fraction, half, half_start, half_mid, half_end, half_max, taper} × 5]` (`nose, windscreen, roof, rear_window, tail`) — **documenting, the builder does not read it** |
| `parts` | obj | — | pixel parts: `layout`, `body_px`, `art_px`, `classes: {body, hood, trunk, glass, door_left, door_right, lamp_front, lamp_rear, bumper_front, bumper_rear, mirror, detail, trim, tyre}` (px counts), `panels: {hood, roof, trunk, glass, side_glass}` (each `null` or `{z0, z1, x, width, width_max, area}` — `z0/z1` as a fraction of the length!), `bumpers: {front, rear}` (`{present, rows, width, height, area, material}`), `grille` (or `null`), `mirrors` (`{z0, z1, x, width, width_max, area, profile}` or `null`), `lamps: [{front, x, z, w, h, area, shape, fill, kind, colour, profile}]` (cells), `details: [{kind (ornament/vent), panel, x, z, w, h, area, material, colour, profile}]` (cells), `doors`, `materials: {paint, glass, chrome, trim, dark, lamp_white}` (px counts), `material_confidence` |
| `relief` | obj | — | `{shares: [F × 5], values: [F × 25][F × 5]}` — high-pass brightness grid (25 rows × 5 shares across the half width), `LID_RELIEF` sampler |
| `rim` | obj | px | `{depth_px, half_px, ratio, band_px, end_rear_px, end_front_px}` — the side/end bands (`bake_plan_uv`'s rim/end tests) |
| `profile` | obj | shares of height/width | the side elevation merged by `vehicle_types.profile(kind, style)`: `height, sill, belt, win_top, top_scale, window, rake, rear_rake[, bonnet, bonnet_top, cab, cargo_top, hood_top], kind, style` |

## 2. A real excerpt — `car_spec_013.json` (Minx, compact convertible), one element per array

```json
{
 "car": 13, "name": "Minx", "type": "compact", "style": "convertible",
 "shape": {"body": "", "doors": ""},
 "hood_shape": {"present": true, "half_front": 0.492, "half_cowl": 0.647, "row_front": 11.0, "row_cowl": 30.0},
 "sprite": 12,
 "size_px": [30, 58], "art_px": [60, 114], "cells_per_px": [0.0078125, 0.007949561403508772],
 "canvas_px": [116, 116], "art_rect": [23, 0, 93, 116],
 "table": {"front_window": 9, "rear_window": -13, "front_wheel": 17, "rear_wheel": -15},
 "station_half_widths_px": [[0, 0.1471507353708148], [1, 0.20741421589627862], "… 25 pairs"],
 "row_half_widths_px": [0.141268, 0.147151, 0.188174, "… 114 floats"],
 "wheels": [{"x": 57.5, "y": 15.5, "rx": 2.0, "ry": 6.0, "area": 27}, "… 4"],
 "lamp_front": [{"front": true, "x": 30.011, "y": 14.261, "w": 12.0, "h": 9.0, "area": 88,
                 "shape": "round", "fill": 0.815, "colour": "amber"}],
 "lamp_px": [[1, 11, 23], [1, -12, 23]],
 "glass": {
   "roof": [48, 72], "windscreen": [37, 48], "rear_window": [72, 84], "canopy": true,
   "windscreen_split": false,
   "windscreen_post": {"present": false, "x": 0.0, "w": 0.0},
   "rear_window_split": false, "rear_post": {"present": false, "x": 0.0, "w": 0.0},
   "windscreen_band": {"half": 0.714, "corner_front": 0.0, "corner_rear": 0.0, "half_front": 0.625,
                       "half_rear": 0.625, "apex": 0.0, "glass_rows": [37, 48],
                       "coherent": true, "arc": [0.89, 0.939, 1.0, 1.0, 1.0, 1.0]},
   "rear_band": {"half": 0.69, "corner_front": 0.0, "corner_rear": 0.0, "half_front": 0.634,
                 "half_rear": 0.473, "apex": 86.0, "glass_rows": [72, 84], "coherent": true, "arc": []},
   "windscreen_bow": {"px": 1.38, "half_px": 9.75},
   "windscreen_measured": true, "rear_window_measured": true},
 "beacon": null, "roof_sign": null,
 "doors": 2, "seats": 2, "door_px": [[13, 4], [-13, 4]],
 "door_art": [{"door": 0, "side": "right", "rx": 13, "ry": 4, "kind": "swing", "hinge_end": "front",
               "lift": false, "row0": 22, "row1": 35, "col0": 39, "col1": 42, "hinge_row": 35, "hinge_col": 42,
               "art_h": 58, "art_w": 58, "length_px": 14, "z0": -0.1192, "z1": 0.1033, "hinge_z": -0.1113,
               "open_frac": [0.84, 0.96, 0.98, 1.0], "leaf_deg": [5.5, 34.8, 64.5, 76.9]}, "… one more (left)"],
 "parts": {
   "layout": "canopy", "body_px": 6480, "art_px": [60, 114],
   "classes": {"body": 1581, "hood": 804, "trunk": 525, "glass": 1528, "door_left": 314, "door_right": 316,
               "lamp_front": 88, "lamp_rear": 106, "bumper_front": 98, "bumper_rear": 46, "mirror": 31,
               "detail": 184, "trim": 575, "tyre": 284},
   "panels": {"hood": {"z0": 0.115, "z1": 0.327, "x": 0.0, "width": 0.579, "width_max": 0.6, "area": 804},
              "roof": null, "trunk": "…", "glass": "…", "side_glass": "…"},
   "bumpers": {"front": {"present": true, "rows": [0, 3], "width": 0.6, "height": 0.035, "area": 98,
                         "material": "chrome"},
               "rear": {"present": true, "rows": [111, 113], "width": 0.867, "height": 0.026, "area": 46,
                        "material": "trim"}},
   "grille": null,
   "mirrors": {"z0": 0.301, "z1": 0.496, "x": "…", "width": "…", "width_max": "…", "area": 31, "profile": "…"},
   "lamps": [{"front": true, "x": 0.0, "z": 0.124, "w": 0.2, "h": 0.079, "area": 88, "shape": "round",
              "fill": 0.815, "kind": "amber", "colour": [0.974, 0.804, 0.535], "profile": [[0.088, -0.049, 0.115], "…"]}],
   "details": [{"kind": "ornament", "panel": "trunk", "x": -0.158, "z": 0.969, "w": 0.55, "h": 0.035,
                "area": 105, "material": "chrome", "colour": [0.803, 0.713, 0.687], "profile": [[0.956, -0.684, 0.333], "…"]}],
   "doors": {"left_px": 314, "right_px": 316, "rows": [37, 84]},
   "materials": {"paint": 3916, "glass": 1530, "chrome": 170, "trim": 295, "dark": 483, "lamp_white": 86},
   "material_confidence": 0.897},
 "sections": {"layout": "canopy", "y_first": 0, "y_last": 113, "length_px": 114, "half_max": 0.2344,
              "corner": {"front": 0.0702, "rear": 0.0526}, "axles": [0.2069, 0.7586],
              "wheel_rows": [0.136, 0.1404, 0.7237, 0.7588],
              "sections": [{"name": "nose", "row0": 0, "row1": 36, "fraction": 0.3246, "half": 0.224, "half_start": 0.183,
                            "half_mid": 0.2344, "half_end": 0.2333, "half_max": 0.2344, "taper": 0.224}, "… 4 more"]},
 "relief": {"shares": [0.0, 0.25, 0.5, 0.75, 1.0], "values": [[0.059, 0.083, 0.083, -0.003, 0.005],
                                                               [-0.133, 0.139, -0.257, -0.434, "…"], "… 23 rows"]},
 "rim": {"depth_px": 7.0, "half_px": 30.0, "ratio": 0.233, "band_px": 7, "end_rear_px": 2, "end_front_px": 2},
 "profile": {"height": 0.84, "sill": 0.1, "belt": 0.64, "win_top": 0.93, "top_scale": 0.78, "window": "cab",
             "kind": "compact", "style": "convertible"}
}
```

Notes on units inside `parts`: `panels` `z0/z1` are **fractions of the length** (0 front .. 1 rear) while `x` and
`width` are fractions of the half width; `lamps`/`details` positions (`x, z`) are already transformed to **cells**
(centre line x = 0, front = 0, positive towards the rear); a `profile` is a list of `[row, -x, +x]` triples in
cells relative to the detail's centre. `parts.classes` counts are pixels.

## 3. `tools/cars/vehicle_types.py` — the tables (the *guessed* part)

A top-down sprite has no height: heights, sills, belt lines, roof tumblehome and rake come from one table per kind
plus per-style overrides. All are fractions of the body's height (or `height` = body height as a multiple of the
sprite's width).

| table | key | contents |
| --- | --- | --- |
| `VEHICLES` | car id | `(name, kind, style)` for the 83 cars (the roster; names from `nyc.gci`) |
| `PROFILES` | kind | `{height, sill, belt, win_top, top_scale, window (cab/full/slit/none), rake, rear_rake, [bonnet, bonnet_top]}` |
| `STYLE_OVERRIDES` | `(kind, style)` | per-style values over the kind's (e.g. `("van","medicar"): {"bonnet_top": 0.61}`, `("truck","fire"): {"cab": 0.21, "cargo_top": 0.98, "hood_top": 0.66}`, `("van","hotdog"): {"window": "cab"}`) |
| `BODY_SHAPES` | car id | body shape family: `tapered`, `pontoon_40s`, `finned_50s`, `hypercar`, `fastback`, `bubble` (absent = default three-box) |
| `SPLIT_SCREENS` | car id | `True/False` override of the measured split windscreen (`None` = trust the measurement) |
| `DOOR_SWINGS` | car id | `"up"` for a lifting door |
| `profile(kind, style)` | — | merges `PROFILES[kind]` + `STYLE_OVERRIDES[(kind, style)]` + `kind`, `style` — this dict is copied into the spec's `profile` |
| `body_shape(car)`, `split_screen(car)`, `door_swing(car)` | — | the lookups used by `cars.py` |

Rules when editing:

- A change that should apply to every car of a kind goes in `PROFILES`; one car's style goes in `STYLE_OVERRIDES`
  under its `(kind, style)` (several cars may share a style: `limo` = 28, 32, 33 — check `VEHICLES` first).
- After editing any table, **re-dump the affected specs** (`cars.py --dump-spec --only <ids>`) — the builder reads
  `spec["profile"]`, not the table.
- `BODY_SHAPES` / `SPLIT_SCREENS` / `DOOR_SWINGS` also feed the **measurement** (`cars.py` constructs `SpriteParts`
  with `shape=`/`style=` and writes `shape`, `glass.windscreen_split`); a change there needs a re-dump too.
- Never rename an existing `type`/`style` without updating the `kind in (...)` / `style == "..."` branches in
  `build_car.py` and the overrides keys.

## 4. Regenerating a spec (and what it overwrites)

```sh
python3 tools/cars/cars.py --atlases "$GTA2_DIR/addons/atlases" --cars tools/specs/cars/cars.json \
    --dump-spec tools/specs/cars            # ALL 83 specs (rewrites them); --only 13,57 for a subset
python3 tools/cars/cars.py --refresh-doors tools/specs/cars   # only door_art from doors.json
python3 tools/cars/spritescan.py doors --dump /tmp/gta2-atlas --cars tools/specs/cars/cars.json \
    --out tools/specs/cars/doors.json
```

- `--dump-spec` needs the authoring atlas pages (`REG2_3D_DUMPATLAS` → `tools/atlas/build_atlases.py --out
  "$GTA2_DIR/addons/atlases"`) and the `cars.json` dump (`REG2_3D_CARDBG`).
- **`build_models.py` re-dumps the specs as its first step** — see [04](04-build-audit-playbook.md) §1 for the safe
  rebuild paths. After a re-dump, `git status` shows which specs really changed; review the diff before committing.
- Measurement changes live in `tools/cars/spritescan.py` (`SpriteParts`: outline rows, station median, glass bands
  `_glass_band` with `coherent`/`arc`, `_find_glass`, `hood_catwalk`, wheels, lamps, rim, relief) and `carparts.py`
  (pixel parts) — not in the builder. See [02-cars-pipeline-and-spec.md](../02-cars-pipeline-and-spec.md).
  Note `carparts.py` has two look-alike functions: the British `analyse(parts)` (part segmentation → `parts`) and
  the American `analyze(parts)` (paint layers; calls `analyse`). Check which one you need.
