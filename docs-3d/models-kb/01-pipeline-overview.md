# 01 — Pipeline overview

How a model comes to exist in this port: what is measured, what is generated, where the files live, and which
contract the renderer expects.

## 1. The idea

The game ships a top-down 2D picture of every car, pedestrian, weapon and prop. The port turns those pictures into
3D models in three stages:

1. **measure** — the sprite (plus the game's own tables) is scanned into a JSON spec: the plan silhouette, the
   heights guessed from one table, the pixels classified into parts (paint, glass, chrome, trim, lamps, bumpers,
   grille, details), the windows, wheels, doors, relief, livery pieces;
2. **build** — a Blender script (`bpy` + `bmesh`) reads the spec and assembles the mesh procedurally, bakes its UVs,
   welds it, fixes normals and exports a `.glb`;
3. **draw** — the renderer (`port/3D/models3d_draw.cpp`, `frame3d.cpp`, shaders) loads the `.glb` by name, paints it
   from the sprite (the runtime car sheet / livery, the ped palette, the material names) and animates doors,
   weapons, peds and pickups.

There are no hand-modelled `.blend` files in the repo: every `.glb` under `assets/models/` is a **build product** of a
script. To change a model you change its spec (measured data) or its generator, rebuild, run the gate, commit both
the script/spec and the `.glb`.

The only numbers that are *not* measured are the **heights** a top-down sprite cannot show — body height, sill, belt
line, window top, roof tumblehome, rake. They live in one table per kind:
`PROFILES` / `STYLE_OVERRIDES` in [`tools/cars/vehicle_types.py`](../../tools/cars/vehicle_types.py) (cars) and in
the code of `build_ped.py` (peds — the rig's rest pose is the spec).

## 2. Folder map

| path | what it is |
| --- | --- |
| `tools/specs/cars/cars.json` | the game's `car_info` table, dumped with `REG2_3D_CARDBG` |
| `tools/specs/cars/car_spec_NNN.json` | one measured spec per car (83): everything the builder reads |
| `tools/specs/cars/doors.json` | every door measured from the game's opening frames (`spritescan.py doors`) |
| `tools/specs/cars/car_anatomy.json` + [`CARS-3D.md`](../CARS-3D.md) | the anatomy report (`sprite_study.py anatomy`) |
| `tools/specs/peds/ped_spec.json` | the ped rig's rest pose, bones, parents, three builds (`peds.py --dump-spec`) |
| `assets/models/cars/car_NNN.glb` | 83 car models |
| `assets/models/peds/ped_000/158/316.glb` | 3 ped builds (girth/height variants) |
| `assets/models/weapons/wpn_0..10.glb` | the hand weapons, one per game `weapon_type` |
| `assets/models/objects/obj_NNN.glb` | props, weapon pickups, car weapons, powerup medals, briefcase (see [08](08-props-and-vegetation.md), [07](07-weapons-and-pickups.md)) |
| `assets/models/vegetation/{tree,bush}_N.glb` | 3 trees, 2 bushes |
| `assets/atlases/` | runtime sheets (`details.rgba`, `veg.rgba`, `ped_*.rgba`, `car_*.rgba`); the authoring atlas pages (car_body, user, code_obj…) are only needed to re-measure |
| `tools/cars/` | the car measurements: `spritescan.py`, `spriteanalysis.py`, `carparts.py`, `vehicle_types.py`, `cars.py`, `sprite_study.py`, `door_report.py` |
| `tools/models/` | `build_models.py` (whole pipeline), `peds.py`, `pedpose.py` (poses outside the game), `modelsheet.py`, `render_model.py`, `modelviewer.py`, `weapon_sheet.py` |
| `tools/models/blender/` | the Blender builders: `build_car.py` (12 502 lines), `build_ped.py`, `build_weapon.py`, `build_pickup.py`, `build_tree.py`, `build_phone.py`, `build_traffic_light.py`, `build_crane_mast.py`, `build_props.py`, `test_build_car.py` |
| `tools/atlas/` | `atlas.py` (shared reader), `build_atlases.py` (authoring pages from a dump), `detail_textures.py`, `veg_atlas.py`, `player_atlas.py`, `ped_atlas.py`, `weapon_atlas.py` |
| `tools/audit/` | `carcheck.py`, `audit_car_models.py` (the car gate), `car_sheet_dump.py`, `car_livery_fleet.py`, `gameapi.py` (drives a hidden game), `rgba_to_png.py` |
| `port/3D/` | runtime: `models3d_draw.{hpp,cpp}`, `frame3d.cpp`, `ped_looks.hpp`, `car_livery.{hpp,cpp}`, `shader/` |
| `docs-3d/` | the log: `STATUS-3D.md` (open items + newest turns), `status/INDEX.md` + `status/tNNNN-MMMM.md` (every turn), `CARS-PLAN.md` (car plan + full car entries from t831), `REFERENCE-3D.md` (reference), `DOORS-2D.md`, `CARS-3D.md`, `models-kb/` (this folder) |

## 3. The five pipelines

### 3.1 Cars (the biggest thread)

```
sprite atlas pages  ─┐
game car table      ─┼─► tools/cars/spritescan.py  (SpriteParts: outline rows, stations, glass bands,
REG2_3D_CARDBG        │                              wheels, lamps, rim, relief, doors)
                      ├─► tools/cars/carparts.py   (pixel parts: paint classes, panels, details, bumpers…)
                      ├─► tools/cars/vehicle_types.py (roster, kind/style, side elevation PROFILES)
                      ▼
      tools/cars/cars.py --dump-spec  ──► tools/specs/cars/car_spec_NNN.json
                      ▼
      tools/models/blender/build_car.py  ──► assets/models/cars/car_NNN.glb
                      ▼
      the gate: carcheck.py, audit_car_models.py, test_build_car.py, modelsheet.py
                      ▼
      runtime: models3d_draw.cpp (car sheet / livery), frame3d.cpp (doors, lamps, damage)
```

Details: [02-cars-pipeline-and-spec.md](02-cars-pipeline-and-spec.md) (measurement + spec),
[03-car-builder.md](03-car-builder.md) (builder), [04](04-car-rules-and-pitfalls.md) (rules),
[05](05-car-state-and-open-items.md) (gate + state), [09](09-textures-materials-livery.md) (UV/livery).

### 3.2 Pedestrians

```
tools/models/peds.py --dump-spec ──► tools/specs/peds/ped_spec.json   (57 bones, rest pose, 3 builds, ground_lift)
tools/models/blender/build_ped.py ──► assets/models/peds/ped_{000,158,316}.glb
tools/models/pedpose.py           ──► posed strips (mirror of the renderer's JointPose / JointAnim / VaultAnim)
tools/models/pedclips.py          ──► port/3D/ped_clips.hpp (the action clips solved from the sprite frames)
```

The ped model carries **all** looks at once (faces 0..7, hair 0..9, beards 0..4 × face, every clothing layer as its
own material); the renderer draws only the ones a look's outfit bits and the instance's hash select
(`ped_looks.hpp`, `PedWears`). Details: [06-peds.md](06-peds.md).

### 3.3 Weapons and pickups

```
tools/models/blender/build_weapon.py  ──► assets/models/weapons/wpn_0..10.glb
                                      └─► assets/models/objects/obj_200..210.glb (+ obj_218)
tools/models/blender/build_pickup.py  ──► assets/models/objects/obj_215..217, obj_228..240, obj_175
```

The hand weapons are authored in the pedestrian's rest-pose frame around the right fist (`HX, HY, HZ`); the street
pickups of the same weapons are exported by `export_pickup()` from the same geometry (re-centred, re-oriented,
green-painted). Details: [07-weapons-and-pickups.md](07-weapons-and-pickups.md).

### 3.4 Props (no spec — the art is in the script)

| script | output | what |
| --- | --- | --- |
| `build_phone.py` | `obj_0.glb` | phone booth (U-shaped alcove, console, handset) |
| `build_traffic_light.py` | `obj_170.glb`, `obj_255.glb` | signal housing with three unlit lenses; the lit lens |
| `build_crane_mast.py` | `obj_137.glb` | the crane's tower (one cell tall) |
| `build_props.py` | `obj_142.glb`, `obj_150.glb`, `obj_21.glb`, `obj_2.glb` | crusher ram + base, road block, concrete bollard block |

Details: [08-props-and-vegetation.md](08-props-and-vegetation.md).

### 3.5 Vegetation

`build_tree.py -- <tree_0|tree_1|tree_2|bush_0|bush_1> <out.glb>`: broadleaf, conifer, palm and two shrubs from
leaf cards cut out of `assets/atlases/veg.rgba` (tiles 0/1 broadleaf clusters, 2 conifer spray, 3 palm frond),
materials `veg_bark`, `veg_leaf`, `veg_leaf_dark`. Details: [08](08-props-and-vegetation.md).

## 4. Data contracts the renderer relies on

| contract | value | enforced by |
| --- | --- | --- |
| units | 1 model unit = 1 cell = 64 sprite px | every builder |
| axes (glTF) | +X lateral (left), +Y up, −Z forward | `to_blender()` in the builders, `export_yup=True` |
| car extents | length along z at `±length/2`, base on y = 0; `fit_sprite_bounds` keeps the model inside the sprite footprint | `build_car.py`, `carcheck` |
| naming | file prefix = kind: `car_`, `ped_`, `obj_`, `wpn_`, `tree_`, `bush_`; the loader reads the prefix (and `wpn_` as kind 6) | `models3d*` loader |
| material names | `car_paint*`, `car_glass*`, `car_trim`, `car_chrome`, `car_lamp*`, `car_bumper`, `car_tyre`, `car_rim`, `car_beacon_*`, `car_roofsign`, `car_*_turret`, `car_*_door_N[LR]`, `ped_*`, `wpn_*`, `pwr_*`, `pck_*`, `booth_*`, `traffic_*`, `veg_*` | the renderer reads state/colour/door behaviour off the name |
| door metadata | material extras on the door materials: `hinge="rear"`, `swing="up"`, `motion="slide"` + `slide=<cells>`, `motion="ramp"`, `angle=<deg>` | written by `build_car.py`, read by `ReadCarDoors` |
| UVs | paint faces carry the plan-atlas UVs (`PLAN_UV_REGIONS`), glass/trim/chrome/lamps/tyres use `(-1,-1)` (material colour); `car_bumper` and `car_tyre` carry tile UVs into `details.rgba` / `car_tyre.rgba` | `bake_plan_uv`, the shader |
| ped rig | 57 bones (27 body + 30 hand) named exactly as the renderer addresses them | `peds.py` / `build_ped.py`, `pedpose.py` mirrors the renderer |
| ped layers | every face/hair/beard/outfit layer in one file as its own material, selected by `PedWears` / outfit bits | `build_ped.py`, `ped_looks.hpp` |

## 5. How the runtime finds the models

- `assets/models/` is copied into `<runtime>/assets/` by the CMake target `reg2_assets` (part of `tools/build3d.sh`,
  which builds `gta2 reg2_assets`); the loader reads `assets/models` next to the binary, or `<game folder>/addons/models`
  (also `<data>/addons/models` and `<data>/assets/models`) recursively — subfolders are transparent.
- For an APK the model list is a generated `models/index.txt` (all `.glb` under `assets/models`, relative); on the
  desktop it is only a fallback.
- Objects are found by the game's object definition index: `FindObject(objectIdx)` → `obj_<idx>.glb` (so `obj_0` is
  the phone booth, `obj_170`/`obj_255` are the traffic light, `obj_200..210` weapon pickups, `obj_228..240` powerup
  medals, etc.); a missing `.glb` falls back to the sprite card/billboard.
- Car models are selected by the car's model number (`car_NNN`), peds by `ped_000/158/316` (body block 0/158/316),
  weapons by `weapon_type` (`wpn_N`).

## 6. The whole rebuild

```sh
python3 tools/models/build_models.py --atlases "$GTA2_DIR/addons/atlases" --cars tools/specs/cars/cars.json
```

The driver runs, in order:

1. `tools/models/peds.py --dump-spec tools/specs/peds/ped_spec.json`;
2. `tools/cars/cars.py --atlases … --cars tools/specs/cars/cars.json --dump-spec tools/specs/cars`;
3. in parallel (Blender, `--jobs` processes):
   - `build_ped.py -- <ped_spec.json> <out.glb> <0|1|2>` for the three builds,
   - `build_car.py -- <car_spec_NNN.json> car_NNN.glb` for all specs,
   - `build_tree.py -- <name> <out.glb>` for `tree_0..2`, `bush_0..1`,
   - `build_phone.py -- <out>` (writes `obj_0.glb`),
   - `build_traffic_light.py`, `build_crane_mast.py`, `build_props.py -- <models/objects folder>`;
4. a per-family triangle audit (`audit cars / peds / vegetation / objects`).

Options: `--out` (models root), `--specs`, `--blender`, `--only <word>` (keeps every job whose argument basenames
contain the word — e.g. `--only car_057`, `--only ped`, `--only props`, `--only tree`), `--jobs`.

**Careful:** the driver re-dumps the specs, and the dump is not a no-op: with an atlas folder that carries the car
door frames, `cars.py --dump-spec` refreshes `door_art` in the specs (turn 388); re-dumping can otherwise rewrite
spec files. To rebuild **models only** from the committed specs, call Blender on each spec directly:

```sh
for s in tools/specs/cars/car_spec_*.json; do
  n=$(basename "$s" .json | sed 's/car_spec_/car_/')
  blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- "$s" "assets/models/cars/$n.glb"
done
```

`build_models.py` does not build the weapons or the pickups — run `build_weapon.py` / `build_pickup.py` by hand
(see [10](10-running-debugging.md) and [07](07-weapons-and-pickups.md)).

## 7. What to edit for what

| change | edit | rebuild |
| --- | --- | --- |
| a measured number of one car (outline, glass, doors, relief, parts) | `tools/cars/*` (measurement) + `cars.py --dump-spec` → `car_spec_NNN.json` | that car (`tools/models/carsmith/build.py --only NNN`) |
| a height / side-profile guess for a kind or style | `vehicle_types.py` (`PROFILES`, `STYLE_OVERRIDES`, `BODY_SHAPES`, `SPLIT_SCREENS`, `DOOR_SWINGS`), then re-dump the spec(s) | the affected cars |
| geometry of a body kind, a detail, a rule | `tools/models/carsmith/` ([14-carsmith.md](14-carsmith.md)) | the affected cars |
| a ped's geometry, clothes, hair, face | `tools/models/blender/build_ped.py` (rig in `tools/models/peds.py`) | the three ped builds |
| a weapon or a pickup | `build_weapon.py`, `build_pickup.py` | the weapon/pickup set |
| a prop / tree | its `build_*.py` | that object |
| a material name / colour rule / livery | `build_car.py` / builder + `port/3D/models3d_draw.cpp` / `car_livery.cpp` / shaders | runtime build (+ the models if names change) |
| a test switch or the test stand | `port/3D/*` + `docs-3d/REFERENCE-3D.md` | `tools/build3d.sh` |
