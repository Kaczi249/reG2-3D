# AI car manual — 00: contracts and axes

> **Historical.** This describes the Blender car builder `build_car.py`, removed on 2026-12-27. The cars are built by
> `tools/models/carsmith`: see [14-carsmith.md](../14-carsmith.md).

How to change a **car** model without breaking the engine. Read this file first, then:

| file | what it covers |
| --- | --- |
| [01-spec-and-profiles.md](01-spec-and-profiles.md) | the typed `car_spec_NNN.json` schema, a real excerpt, `vehicle_types.py` tables |
| [02-builder-api-and-bodystate.md](02-builder-api-and-bodystate.md) | `build_car.py` line map, primitive signatures, mesh layers, the `BODY` contract, `fit_sprite_bounds` algebra |
| [03-geometry-invariants.md](03-geometry-invariants.md) | the geometric rules as invariants (rule → why → code) |
| [04-build-audit-playbook.md](04-build-audit-playbook.md) | build commands, the gate, `--where`, `REG2_BUILD_SKIP`, red-light diagnostics, determinism, visual check |

Background (not instructions): [README of the knowledge base](../README.md) (all model families),
[02](../02-cars-pipeline-and-spec.md), [03](../03-car-builder.md), [04](../04-car-rules-and-pitfalls.md),
[05](../05-car-state-and-open-items.md), [09](../09-textures-materials-livery.md),
[10](../10-running-debugging.md), [11](../11-external-reviews.md) (stale scripts — background only),
[12](../12-glossary-and-history.md) (glossary useful; the turn history is archival).

## 1. Hard rules (do not break them)

1. **One mesh, one object, one `bmesh`.** The whole car — wheels, door panels, door glass, turret, lamps — is built
   in one `bm` and exported as one `Mesh` object `Car` (`bpy.data.meshes.new("Car")`,
   `bpy.data.objects.new("Car", me)`). **No child objects, no hierarchy, no armature, no modifiers, no vertex
   groups.** The engine finds the moving parts by **material name** and door metadata (§4); it derives a door's hinge
   and a turret's pivot from the bounds of the mesh that carries that material.
2. **Export flags are fixed**: `export_scene.gltf(filepath=glb_out, export_format='GLB', use_selection=True,
   export_yup=True, export_apply=True, export_animations=False, export_extras=True)`.
3. **Only these imports**: `bpy`, `bmesh`, `mathutils.Vector`, and the stdlib (`json`, `math`, `os`, `sys`, `time`).
   No `numpy`, `scipy`, `PIL`. No `bpy.ops.mesh.*` operators; the only `bpy.ops` calls in the file are
   `wm.read_factory_settings(use_empty=True)` (a clean scene), `object.select_all(action='SELECT')` and the glTF
   export. Everything else is `bmesh` calls on `bm`.
4. **New geometry goes through `add_face(verts, material, outward, smooth=True)`** — never `bm.faces.new(...)`
   directly. `add_face` drops duplicate corners and zero-area faces, sets `material_index` and `smooth`, writes the
   `uv_role` face layer from the current override flags (`BODY.uv_force_plan`, `BODY.uv_force_panel`,
   `BODY.glass_plan_uv`), and flips the winding so the normal points along `outward` (a **model-space** vector).
   A raw `bm.faces.new` skips all of that: wrong winding, `uv_role` 0 even inside `forced_panel_uv()`, and no
   deduplication.
   - Vertices: `V(p)` = `bm.verts.new(to_blender(p))` (a new vertex), or an existing `BMVert` (shared rings).
   - Ring-to-ring quads: `loft_quad(...)` (splits a twisted quad on the inner diagonal); welded patches:
     `add_welded_grid(...)`.
   - Wheel-well drum faces must carry the `well_layer` flag (`face[well_layer] = 1`, done by `arch_liner`'s
     `well_face`) or `check_wheels()` aborts the build (§5, [02](02-builder-api-and-bodystate.md) §3).
5. **No per-car hacks in the builder.** A difference between cars comes from the **spec** (measured: outline, glass,
   doors, parts, relief) or from the shared tables in `tools/cars/vehicle_types.py` (`PROFILES`,
   `STYLE_OVERRIDES`, `BODY_SHAPES`, `SPLIT_SCREENS`, `DOOR_SWINGS`) — not from `if spec["car"] == 12:` in
   `build_car.py`. The file already carries a few exceptions keyed by **style** / **kind** (e.g. `style == "fire"`,
   `"hotdog"`, `"icecream"`, `style in ("medicar", "police")`): extend those instead of keying on a car number.
6. **Never edit a `.glb` by hand** and never generate one outside the builder. Change the spec/measurement or the
   builder, rebuild with Blender, run the gate, commit the spec/script **and** the `.glb`.
7. **The material names are the engine API** (§4). Renaming a material changes what the renderer does; a new name
   is a new draw range with no sheet, no door behaviour, no colour slot — add names deliberately (and mirror them in
   the renderer and in the audits' material lists).
8. **Do not break the data contract**: model units are cells (1 cell = 64 sprite pixels, 1.0 = one cell); axes per §2.

## 2. Coordinate systems — the whole cheat sheet

One model, four frames. **All geometry helpers in `build_car.py` take and return model-space points**; only `V()`
converts to Blender space, and the exporter converts to glTF.

| frame | x | y | z | where |
| --- | --- | --- | --- | --- |
| **model space** (the builder's own; what the `.glb` holds) | lateral, **+x = the car's right** (`flank_r`, door `side = +1`) | up, 0 at the ground line | along, **−z = front (nose)**, +z = rear | inputs of `to_blender`; `outward` vectors of `add_face`/`quad`/`box`; section points `(x, y)` |
| **Blender space** (`bmesh`/`BMVert.co`) | x | **−z model** (so +y Blender = the car's rear) | **y model** (up) | `to_blender(p) = Vector((p[0], -p[2], p[1]))`; `BMVert.co`; `fit_sprite_bounds` and `bake_plan_uv` read `co.x`, `co.y` (= −z), `co.z` (= y) |
| **glTF in the `.glb`** | x | y | z | same numbers as model space (`export_yup=True` turns Blender's (x, −z, y) back to (x, y, z)) |
| **spec art rows** (`station_half_widths_px`, `row_half_widths_px`, `glass.*`, `relief`, `door_art` rows) | column | — | **row 0 = the front**, row grows to the tail | `z = -length/2 + row/art_h · length` (`z_of_row` in `build_threebox`) |
| **raw sprite art rows** (what the renderer's car sheet draws, `art_z_of_row`) | column | — | **row 0 = the rear** (top of the sprite image) | `z = +length/2 - row/art_h · length`; the plan UV's `along = 0.5 − z/length` is 0 at z = +L/2 |

The two row conventions are **not** interchangeable: the spec rows are the flipped art ("row 0 = front"), the
renderer's plan sheet is the sprite as stored ("row 0 = rear"). When you place something from `spec["parts"]` or
`glass`, the spec row → z is `-L/2 + row/art_h·L`. When you place something from the raw art inside
`add_roof_extras` (`art_z_of_row`, the hot-dog / ice-cream drawings), it is `+L/2 − row/art_h·L`.

### Pixel ↔ cell ↔ model

```
PIXELS_PER_CELL = 64
length = spec["size_px"][1] / 64        # cells along z   (size_px = the game's car_info w, h in sprite pixels)
width  = spec["size_px"][0] / 64        # cells across x
art_w, art_h = spec["art_px"]           # the opaque art's size in pixels (scale 2 of the sprite)
cell_x, cell_z = spec["cells_per_px"]   # cells per art pixel = [size_px[0]/64/art_w, size_px[1]/64/art_h]
```

- **x from a sprite column**: `x = (col - centre_col) * cell_x`; the model's centre line is the sprite's centre
  column (the sprite is seen from above with the nose up, so column → +x is the car's right).
- **z from a spec row**: `z = -length/2 + row/art_h * length` (row 0 → `-length/2`, the nose).
- **y** (up): 0 at the ground line; `BASE_CLEARANCE` is the floor height; `WHEEL_RADIUS` = the axle height. The
  body height is `profile["height"] * width`, capped for passenger kinds by `passenger_car_height()` (~0.33 cells,
  the NPC height).
- **UV-space fractions** (used by `bake_plan_uv`): `fx = x/width + 0.5` (0..1 across), `along = 0.5 − z/length`
  (0..1 along, 0 at the rear), `t = y/top` (0..1 up, `top = min(mesh top, width)`).
- `to_blender(p)` must be applied **once**, at `V()`. It is a proper rotation (det +1): handedness and winding are
  preserved.

### Left and right — the sign trap

- **Cars: +x is the car's right.** `flank_r` when `cx > 0`, `flank_l` when `cx < 0` (`bake_plan_uv`'s `side_region`);
  door `side = +1` is "the car's right", `-1` its left, `0` a rear-face door (`door_spans`); `door_px` `rx > 0` is
  the right side of the sprite.
- **Peds and weapons are the other way round**: the ped model's `.L` limbs are at **+x**, `.R` at −x (`Hand.R` rests
  at x = −0.062); the weapon models are authored in that ped frame. Do not copy the ped sign into car code.

## 3. The single-mesh contract in practice

- Material slots come from the `MATERIALS` list (order = material index; all appended to `me.materials` at the end;
  unused ones are harmless). Add a material by adding its **name** to `MATERIALS` at the end — never reorder
  existing entries: index constants (`PAINT`, `TRIM`, `DOOR_FIRST`, `TURRET_PAINT`, …) are positional.
- The exporter splits the mesh into one primitive **per material**; that is why the engine can treat each door /
  glass / turret material as its own draw range. Do not emulate that with object hierarchy.
- **Smooth/sharp**: `me.set_sharp_from_angle(40°)` after `to_mesh` (a crease is a real crease, a smooth edge is
  smooth), then `unify_paint_normals(me, 40°)` makes paint + painted doors one shading surface (no shading seam on
  a closed shut line). Per-face `smooth=False` (from `quad`/`box`/`tri`) stays flat.
- **Order is fixed** ([02](02-builder-api-and-bodystate.md) §1): body → measured details → `check_wheels` →
  underbody merge → UV layer → `fit_sprite_bounds` → `bake_plan_uv` → `weld_body` → `check_mesh` → `to_mesh` →
  sharp → `unify_paint_normals` → export.

## 4. Material names, door metadata, UV roles

### 4.1 Car materials (`MATERIALS` in `build_car.py`, in order)

| index group | names | engine behaviour |
| --- | --- | --- |
| paint | `car_paint` | wears the sprite sheet (plan UVs); lacquer |
| glass | `car_glass` | flat tint unless the face has a sheet UV (canopy `uv_role` 2) |
| trim | `car_trim` (also the merged `car_underbody`) | matte plastic colour slot |
| chrome | `car_chrome` | steel slot, metallic |
| lamps | `car_lamp`, `car_lamp_rear` | lens glow, a broken lamp dims; the headlamp lens also places the beam and its anchor |
| tyres / rims | `car_tyre`, `car_rim` | tyre tread UV + sidewall shader; rim steel slot |
| bumper | `car_bumper` | 0..1 UV island into `details.rgba` (rubber bar) |
| beacons | `car_beacon_red`, `car_beacon_blue`, `car_beacon_amber` | flash and light the roof |
| doors (4) | `car_paint_door_0..3`, `car_glass_door_0..3`, `car_chrome_door_0..3` | one draw range per door; the panel, its window and any bright-metal part of the door ride the same hinge |
| rear leaves | `car_paint_door_{0..3}L/R`, `car_glass_door_{0..3}L/R` | the two leaves of a back-door pair |
| turret | `car_paint_turret`, `car_trim_turret`, `car_chrome_turret` | rotate about the `car_paint_turret` mesh's bounds |
| roof sign | `car_roofsign` | lit by the taxi-light bit |

The renderer parses the names: `paint` → sheet; `door_<n>` → door number (`atoi`); `glass` + `door_<n>` → door
glass; `turret` → rotating group. Keep those tokens in any new name.

### 4.2 Door metadata (`bpy.data.materials[name][key] = value`, written from `DOORS`)

`export_extras=True` turns these into the glTF material `extras` the engine reads (`ReadCarDoors`).

| key | value | when |
| --- | --- | --- |
| `hinge` | `"rear"` | a swing door whose hinge is its rear edge (default: front edge) |
| `swing` | `"up"` | a lifting door (kind `lift`) |
| `motion` | `"slide"`, plus `slide = <cells>` (float) | a sliding door (positive = towards the rear) |
| `motion` | `"ramp"` | the APC's rear plate folding down |
| `angle` | `<degrees>` (float) | the door's final swing angle read from the sprite's last opening frame (default when absent: 1.30 rad) |

The extras are written for every `DOORS` span's materials (paint + glass of that door; for a rear door, both leaves).
A door without extras swings about its front edge by 1.30 rad.

### 4.3 UV contract (faces)

- One UV map `UVMap`, every loop initialised to **`(-1, -1)`** = "no sheet, use the material colour".
- `plan` atlas (paint material faces) — `PLAN_UV_REGIONS` + `PLAN_UV_PAD = 0.008` in `plan_uv()`. The region is
  chosen per face by `bake_plan_uv()` from position and normal (summary in [02](02-builder-api-and-bodystate.md) §5).
- `car_bumper`: each bar is a connected island → its own 0..1 UV into the 128 × 64 `details.rgba` rubber sheet
  (u across the bar, v underside→top).
- `car_tyre`: cylindrical tread UV into `car_tyre.rgba` (`TYRE_TREAD_TILES = 5` repeats around the wheel, v across
  the tyre's width).
- `uv_role` face layer (int, set by `add_face` — do not write by hand):
  - `3` = forced **plan** (`forced_plan_uv()` context; the Fire Truck deck, taxi checker, hot-dog art),
  - `1` = forced **flank panel** (`forced_panel_uv()` context; mudguards and arch lips over the sprite's tyres),
  - `2` = **canopy glass** (`add_glass_panel(..., plan_art=True)` sets `BODY.glass_plan_uv`; the pane reads the
    sprite's own glass band through the plan region),
  - `0` = the normal rule in `bake_plan_uv`.
- Any face that is **not** a plan face (glass, trim, chrome, lamps, tyres, rims, interior trim) must end with
  `(-1, -1)`. Only paint faces (and canopy glass through `uv_role` 2) get a sheet UV.
- Full details: [09-textures-materials-livery.md](../09-textures-materials-livery.md).

## 5. What the engine expects of a car model (short list)

- `length × width` = `size_px / 64` cells; the whole mesh inside the sprite footprint after `fit_sprite_bounds`
  (no vertex outside `±width/2`, `±length/2`; `0/83` outside at t818).
- Materials at least `car_paint`, `car_trim`, `car_tyre`; `car_chrome`, `car_lamp`, `car_lamp_rear` optional; glass
  required for the passenger kinds (`car, sports, compact, van, truck, pickup, limo, bus, tractor`) — the
  `carcheck.py` `REQUIRED` / `OPTIONAL` / `GLASS_REQUIRED_FOR_KINDS` lists.
- Doors in the measured doorways (`door_art` `z0`/`z1`), the doorway backed by a dark interior (`door_interior`
  shell, `--insides`), the panel carrying its own window frame (t904).
- `check_wheels()` green: no body face inside a tyre by > 3 mm; the tyre sits on the body's flank
  (`wheel_seat` → `BODY.wheel_flank`).
- 0 crossing triangle pairs, coplanar overlaps no worse than the baseline, no duplicate triangles (the gate,
  [04](04-build-audit-playbook.md)).
- No non-finite coordinates; every face on a valid material index; zero-area faces are dropped inside `add_face`.
