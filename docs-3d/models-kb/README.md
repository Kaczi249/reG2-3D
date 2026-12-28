# Models — knowledge base (reG2-3D)

One place for everything about **making, measuring, building, auditing and debugging the 3D model assets** of the
port: cars, pedestrians, weapons, pickups, street props and vegetation — plus their textures, the runtime that draws
them and the workflow that keeps them consistent.

Built from three sources:

1. **the code** — `tools/cars/`, `tools/models/`, `tools/audit/`, `tools/atlas/` and the runtime in `port/3D/`
   (`models3d_draw.*`, `frame3d.cpp`, `ped_looks.hpp`, `car_livery.*`, the model shaders);
2. **the work log** — [STATUS-3D.md](../STATUS-3D.md) (open items + the newest turns), [status/INDEX.md](../status/INDEX.md)
   (every turn), [CARS-PLAN.md](../CARS-PLAN.md) (the car plan + the full car entries from t831),
   [REFERENCE-3D.md](../REFERENCE-3D.md), [CARS-3D.md](../CARS-3D.md) (car anatomy), [DOORS-2D.md](../DOORS-2D.md);
3. **ten external review PDFs** (Gemini sessions) in `/mnt/Storage/Downloads/model-docs/1.pdf … 10.pdf`, plus the
   **two audits pasted into the session in turn 983** (the "full architectural & geometric audit" D1-1.1…6 and the
   "10 systemic measurement rules" S1–S10) — all distilled in [11-external-reviews.md](11-external-reviews.md). They
   review **older snapshots** of the scripts: the table there says what was adopted, what was rejected and what is
   still open.

State: **turn 998** (2026-12-27) — the audit rules that passed the gate are in the code and all 83 specs + models
were re-dumped/rebuilt with them (plan mean 0.9583, `--intersect`/`--overlaps`/`--doubles` 0, `--slivers` 20 699,
fleet 660 955 tri / 545 367 vert); t988 added the audit's welded detail sheets and the V-wedge split screen; t989
landed the audit's D1-1.1 (the arch `y_cut`, `--insides` 149/165, fleet 660 955 tri) with a 12-car per-model list
(`ARCH_SECTION_PINCH`); t990 fixed the roof over the doorways coming out `car_trim` (the cabin skirt rule matched
band −1 above the rail too; 1 570 triangles TRIM → PAINT in 39 models, gate unchanged); t991 put the 1940s bonnet
(`wing_top_section`: domed narrow bonnet, catwalk valley, fender crests) on the whole non-pontoon three-box fleet
(18 models, +6 154 tri, fleet 667 109 tri / 552 470 vert, slivers 20 613, gate unchanged); t994 raised the tub ring
to 8 chords a side on 78 cars (`TUB_ARC = 8`, `TUB_ARC_KEEP = (19, 26, 72, 82, 85)`) — fleet 710 301 tri / 581 749
vert, plan 0.9582, slivers 21 532, `--insides` 149/165 unchanged); t995 closed the flat roofs (the arch clip dropped
every horizontal lid band outboard of 0.55 of the half width — 24 trucks/vans/buses got 3 730 up faces back, fleet
721 175 tri / 588 678 vert, slivers 22 664); t996 moved the three per-model keep lists into the spec JSON
(`build: {tub_arc, bonnet_wings, arch_pinch}`, from `vehicle_types.BUILD_OVERRIDES`) — all 83 specs re-dumped, the
models byte-identical; t998 gave the lenses a chrome rim (`lamp_bezel`, 74 cars, +31 640 tri, fleet 752 815 tri /
614 106 vert, slivers 22 700). Every number in this folder was either re-measured for this document or quoted from
the journal with its turn.

## Where to look first

| I want to… | read |
| --- | --- |
| **change a car model, deterministically, as an AI agent** | **[ai-car-manual/00-contracts-and-axes.md](ai-car-manual/00-contracts-and-axes.md)** (the 5-file spec-style manual: contracts → spec → builder API → invariants → playbook) |
| know how the model pipeline works end to end and where everything lives | [01-pipeline-overview.md](01-pipeline-overview.md) |
| understand what a car spec holds and how the sprite is measured | [02-cars-pipeline-and-spec.md](02-cars-pipeline-and-spec.md) |
| change the old Blender car builder (`build_car.py`, `--car-builder blender`) | [03-car-builder.md](03-car-builder.md) |
| know the measured rules and traps before touching car geometry | [04-car-rules-and-pitfalls.md](04-car-rules-and-pitfalls.md) |
| see the current gate numbers, what is open, what was already rejected | [05-car-state-and-open-items.md](05-car-state-and-open-items.md) |
| change a pedestrian (rig, face, hair, beard, hands, clothes, poses) | [06-peds.md](06-peds.md) |
| change a weapon, a pickup or a powerup medal | [07-weapons-and-pickups.md](07-weapons-and-pickups.md) |
| change a street prop, the phone booth, traffic light, crane mast, trees | [08-props-and-vegetation.md](08-props-and-vegetation.md) |
| understand materials, plan UVs, the car sheet and the runtime livery | [09-textures-materials-livery.md](09-textures-materials-livery.md) |
| find the exact command to build, audit, render or test | [10-running-debugging.md](10-running-debugging.md) |
| know what an external review said and what came of it | [11-external-reviews.md](11-external-reviews.md) |
| **change a weapon, pickup, street prop or the map tree (the current builder)** | **[15-propsmith.md](15-propsmith.md)** — `tools/models/propsmith/`, plain Python, seconds for all |
| **change how a car looks (the current builder)** | **[14-carsmith.md](14-carsmith.md)** — `tools/models/carsmith/`, plain Python, seconds for the fleet |
| **build / review a hero (render) car model** — the five Gemini references (051, 070, 004, 063, 068) and the H83 plan for all 83 cars | [13-hero-car-pipeline.md](13-hero-car-pipeline.md) |
| decode a term or find the turn a feature landed in | [12-glossary-and-history.md](12-glossary-and-history.md) |

## The files

| file | what is inside |
| --- | --- |
| [ai-car-manual/00-contracts-and-axes.md](ai-car-manual/00-contracts-and-axes.md) | **the operating manual for car work** (t914), 5 files: `00` hard rules + coordinate cheat-sheet + UV roles, `01` the typed spec schema + a real JSON excerpt, `02` the builder API / line map / `BODY` contract / `fit_sprite_bounds` algebra, `03` the geometry invariants as rule → why → fix, `04` the build/audit playbook with diagnostics. Self-contained; the files below are the background |
| [01-pipeline-overview.md](01-pipeline-overview.md) | the philosophy, folder map, the five pipelines (cars, peds, weapons+pickups, props, vegetation), data contracts (units, axes, names), the whole rebuild |
| [02-cars-pipeline-and-spec.md](02-cars-pipeline-and-spec.md) | `spritescan.py`, `carparts.py`, `spriteanalysis.py`, `vehicle_types.py`, `cars.py`; every field of `car_spec_NNN.json`; doors and anatomy documents |
| [03-car-builder.md](03-car-builder.md) | `build_car.py`: body kinds, sections and lofts, glass, doors, wheels/arches, bumpers, lamps, grilles, plates, mirrors, details, UV bake, fit, weld, normals, export; switches |
| [04-car-rules-and-pitfalls.md](04-car-rules-and-pitfalls.md) | the measured rules (outline, chords, coplanar steps, slivers, glass, doors, mirrors, tyres, normals, UV) with the numbers behind them; audit thresholds; what was tried and rejected (§14) and the t983 audit rules that were adopted (§15) |
| [05-car-state-and-open-items.md](05-car-state-and-open-items.md) | the gate commands, the fleet baseline (t983: plan 0.9584, `--slivers` 20 745, 131/165 doors, 678 915 tri), door statistics, the open items list (P6–P9, R1–R8, the t983 audit leftovers) and the "do not touch without a new measurement" list |
| [06-peds.md](06-peds.md) | `peds.py`, `ped_spec.json`, `build_ped.py` (rig, materials/outfit bits, faces, hair, beards, hands, boots, clothes), `pedpose.py`, test switches, lessons |
| [07-weapons-and-pickups.md](07-weapons-and-pickups.md) | `build_weapon.py` (rest-pose space, scale, support point, budget, helpers), `build_pickup.py` (car weapons, medals, briefcase), pickups of the hand weapons, runtime support, sheets |
| [08-props-and-vegetation.md](08-props-and-vegetation.md) | `build_phone.py`, `build_traffic_light.py`, `build_crane_mast.py`, `build_props.py`, `build_tree.py`; object numbering, orientation contract, materials |
| [09-textures-materials-livery.md](09-textures-materials-livery.md) | material classes and names, plan UV regions (`bake_plan_uv`), the runtime car sheet and livery scanner, detail textures, vegetation atlas, ped colours and cloth |
| [10-running-debugging.md](10-running-debugging.md) | every command: builds, measuring, audits, model sheets/viewer, hidden game test stand and `gameapi.py`, the `REG2_3D_*` model switches, recipes, Windows notes |
| [11-external-reviews.md](11-external-reviews.md) | the 10 PDF reviews **and the two t983 audits** (documents 11–12): what each one is, its top findings and the status of each finding in today's code |
| [13-hero-car-pipeline.md](13-hero-car-pipeline.md) | the hero (render) car models: the five Gemini references (Z-Type, Taxi Xpress, G4 Bank Van, Truck Cab, Van) measured (parts, tris, modifiers, proportions vs the sprite), how each is built, the defects fixed in the repo copies, the diff against `build_car.py`, and the **H83 plan** to rework all 83 cars (principles, tri budget, generator steps G1–G9, family batches B1–B5, acceptance) |
| [12-glossary-and-history.md](12-glossary-and-history.md) | terms, and the turn-by-turn history of the model work with pointers to the full entries |

## Ground rules (the most expensive lessons, one line each)

- **Geometry is measured, not invented.** The car's plan comes from the sprite's alpha mask (row by row), the wheels,
  windows and door openings from the game's own car table and opening frames; the only guessed numbers — heights —
  live in one table (`PROFILES` / `STYLE_OVERRIDES` in `tools/cars/vehicle_types.py`).
- **Everything is generated.** The `.glb` files in `assets/models/` are build products of the scripts; edit the spec
  or the generator, rebuild, commit both. No hand-edited `.blend` files.
- **The model follows the sprite's own outline** — every car inside its sprite footprint (`fit_sprite_bounds`), the
  plan IoU judged at the sprite's 25 stations.
- **Details stand on the surface they stand on** (mirror base on the flank's max, plates with a standoff, arch lips
  on the hull's stations, roof pads on the lid) and **never share a plane** with another detail (≥ 0.3 mm step that
  survives the audit, 1 mm at the van tail).
- **Connected, not intersecting.** Zero crossing pairs (`audit_car_models.py --intersect`), near-zero coplanar
  overlaps (`--overlaps`), no duplicate triangles (`--doubles`).
- **Smooth faces shade by normals from the file**: `weld_body()` → `set_sharp_from_angle(40°)` →
  `unify_paint_normals()` — a crease is a real crease, a seam between two paint materials is not.
- **Every change to a car goes through the gate** ([05](05-car-state-and-open-items.md)) and is recorded in the
  journal with the measured numbers — including the experiments that were tried and rejected (so nobody repeats them).
- **A sprite is the only reference for the top; the side view is guessed.** When the art has no signal for a feature
  (a catwalk on a two-colour bonnet, a waist on a Pontoon), the answer is "don't build it", not "tune the threshold".

## Inventory of `assets/models/` (counted from the GLB index buffers)

| folder | models | triangles | notes |
| --- | ---: | ---: | --- |
| `cars/` | 83 | 545 902 | `car_NNN.glb`, one per car model id (0..86 minus the unused slots 9, 15, 20, 43); t907 cut 46 624 tri off the panes |
| `peds/` | 3 | 182 967 | `ped_000/158/316.glb`, 60 989 tris each (all face/hair/beard/outfit layers at once, plus the `ped_mannequin` base-body layer of turns 934-938) |
| `weapons/` | 11 | 14 920 | `wpn_0..10.glb`, one per `weapon_type` in the hand |
| `objects/` | 46 | 29 976 | static props (`obj_0`, `obj_2`, `obj_21`, `obj_137`, `obj_142`, `obj_150`, `obj_170`, `obj_255`), weapon pickups `obj_200..210` + `obj_218`, car weapons `obj_215..217`, powerup medals `obj_228..240`, briefcase `obj_175`, secret token plaque `obj_266`, kill-frenzy coin `obj_286`, 7 gang badges `obj_287..293` (the last nine, t893) |
| `vegetation/` | 5 | 4 498 | `tree_0..2`, `bush_0..1` |
| **total** | **148** | **778 263** | the game's own `[models3d]` line at t938 printed `149 models, 783 817 triangles, 0 failed` (it counts the loaded runtime set) |

## Conventions used in every file

- **Units**: 1 model unit = 1 cell = 64 sprite pixels. Lengths are in cells (sometimes metres — the same thing: the
  code writes 1 cell = 1.0 m). Angles in radians unless a switch or a comment says degrees.
- **Model space (glTF, what ends up in the `.glb`)** for cars, props, vegetation and pickups: **+X lateral (the left
  of the vehicle), +Y up, −Z forward** (the nose / the side the sprite faces). Blender is Z-up and the glTF exporter
  converts it (`export_yup=True`). In `build_car.py` the authoring coordinates are **(x across, z along the car with
  the nose at −z, y up)**, converted by `to_blender(p) = Vector((p[0], -p[2], p[1]))`.
- **Ped model space**: the ped's own rig frame — x lateral (the ped's left on +x), y up, the front on −z. The weapon
  models are authored in the same frame, in the rest pose.
- **Art rows**: row 0 of the sprite is the **front** of the car (the scanner flips the art so every module agrees).
- **Turn numbers** `tNNN` are entries of [STATUS-3D.md](../STATUS-3D.md) / [CARS-PLAN.md](../CARS-PLAN.md) (the car
  journal duplicates the car turns in full).
- **Material names are the API** — the renderer picks the shader state, colour slot and door behaviour from the
  material name (`car_paint*`, `car_glass*`, `ped_*`, `wpn_*`, `pwr_*`, `pck_*`, `booth_*`, `traffic_*`, `veg_*`).
  See [09-textures-materials-livery.md](09-textures-materials-livery.md).
