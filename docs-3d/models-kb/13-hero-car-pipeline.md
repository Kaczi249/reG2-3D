# 13 — Hero (render) car models — the five Gemini references and the plan for all 83 cars

> **This is not the in-game car pipeline.** The game draws `assets/models/cars/car_NNN.glb` built procedurally by
> `tools/models/carsmith` (until 2026-12-27 the Blender script `build_car.py`) from the sprite (measured plan, plan UVs, `car_*` materials — see
> [03-car-builder.md](03-car-builder.md)). This file covers the **hero models**: per-car, hand-authored Blender
> assets at real-world scale, built for studio renders, taken as the **quality and style reference** for the
> game's cars, and the **plan (H83)** to bring the 83 in-game models up to that class.

> **Closed on 2026-12-29 (the owner's decision): no more hero models and no H83 rework.** The six references of §9
> stay in `tools/models/hero` for looking at; the game's cars are carsmith's. §5 is kept as a record of the plan.

## 1. The five references — measured (turn 974)

All five are standalone Blender scripts (bpy + bmesh + mathutils, no data files): they build a complete scene
(collections, procedural PBR materials, geometry, floor + 3 area lights + camera) and render nothing — the
render settings are set at the end. Every dimension is a **hard-coded table in real metres** written per car
(LLM-authored from the sprite + the concept art). Run headless in Blender 5.3.1 with
`blender -b --factory-startup --python-exit-code 1 --python <script>`.

| car | hero script (in repo) | lines | parts (meshes) | tris | bbox W × L × H (m) | materials | modifiers on the model |
| --- | --- | ---: | ---: | ---: | --- | ---: | --- |
| 070 Z-Type | `tools/models/hero/z_type.py` | 1 471 | 125 | **184 604** | 2.100 × 4.955 × 1.690 | 13 | SUBSURF 32, SHRINKWRAP 55, SOLIDIFY 55, BEVEL 35, BOOLEAN 13 (71 parts) |
| 051 Taxi Xpress | `tools/models/hero/taxi_xpress.py` | 1 406 | 34 | **43 748** | 2.019 × 4.798 × 1.666 | 10 | MIRROR 27, SUBSURF 17, BOOLEAN 2, EDGE_SPLIT 2, SHRINKWRAP 2, SOLIDIFY 2 (26 parts) |
| 004 G4 Bank Van | `tools/models/hero/g4_bank_van.py` | 1 425 | 21 (10 solids + 11 text) | **163 286** | 2.870 × 8.233 × 3.365 | 12 | BEVEL 3 (3 parts) |
| 063 Truck Cab | `tools/models/hero/truck_cab.py` | 1 517 | 17 | **109 210** | 2.564 × 3.910 × 2.862 | 15 | BEVEL 10, WEIGHTED_NORMAL 10 (10 parts) |
| 068 Van | `tools/models/hero/van.py` | 1 326 | 26 | **37 692** | 2.298 × 4.194 × 1.961 | 15 | EDGE_SPLIT 16, BEVEL 6, SUBSURF 1, BOOLEAN 1 (22 parts) |

"Parts" = mesh objects the exporter keeps (studio floor, lights, cameras, hidden Boolean cutters, the Z-Type
`*_Ref` helper surfaces and the hollow-cabin cutters excluded). `tris` = the exported `tools/models/hero/glb/
car_NNN_hero.glb`. The reference sheets (7-view renders) sit beside the scripts in
`/mnt/Storage/Games/GTA 2/tmp/atlas-pojazdy/referencje/gemini/*.webp`; the sources live there too.

Where the triangles go (largest parts, measured):

| reference | top parts (tris) |
| --- | --- |
| Z-Type | Main_Body 23 120 · Front_Fender ×2 10 090 · Rear_Fender 9 152 / 9 086 · Rear_Oval_Glass 8 064 ×2 (subsurf 3 on 4 032-quad ovals) · Beltline_Chrome 5 340 ×2 · Roof_Logo_Dark_BG 4 352 |
| Taxi Xpress | Karoseria_Glowna 9 888 · front fenders 3 376 · rear fenders 2 928 · 4 wheels 2 400 each · arch flares 2 280 ×2 · checker stripe 2 264 · bumpers 2 016 ×2 · fangs 896 ×2 · lamps 768 · grille frame 412 |
| G4 Bank Van | Cab_Hood_Front 40 494 · Armored_Vault 29 276 · 6 wheels 6 996 each · rivets 7 536 · **3D text decals 45 004** (Decal_*_Sub 10 476 ×2 alone) |
| Truck Cab | Chassis_Drivetrain 24 080 · MainBody_And_Interior 18 156 · RearFenders_Lights_Mudflaps 13 152 · FuelTanks_Steps_Catwalk 9 388 · FrontFenders_Lights 8 584 · Grille 4 936 · FifthWheel 4 128 · wheels ~3 800 each (dual) |
| Van | Body 10 730 · 4 wheels 2 496 each · Cab_Interior 2 340 · Rear_Taillights_And_Hardware 1 952 · Roof_Ribs 1 682 · Chrome_Side_Mirrors 1 504 · Panel_Shutlines 1 480 |

### 1.1 Proportions: the references are not the sprite's

The sprite's 2D footprint is `size_px / 64` cells; a car's plan aspect (width ÷ length) is fixed by the art.
The references chose their own real-world proportions and **do not match** it (except the truck cab):

| car | sprite `size_px` (w×h) | sprite aspect | reference bbox W × L | reference aspect | diff |
| --- | --- | ---: | --- | ---: | ---: |
| 004 G4 Bank Van | 40×79 | 0.506 | 2.870 × 8.233 | 0.349 | **−31 %** |
| 051 Taxi Xpress | 36×64 | 0.562 | 2.019 × 4.798 | 0.421 | **−25 %** |
| 063 Truck Cab | 40×63 | 0.635 | 2.564 × 3.910 | 0.656 | +3 % |
| 068 Van | 42×72 | 0.583 | 2.298 × 4.194 | 0.548 | −6 % |
| 070 Z-Type | 34×64 | 0.531 | 2.100 × 4.955 | 0.424 | **−20 %** |

The render titles say "1:1 exact sprite proportions" — they are not. The references are also at 4 different
metres-per-cell scales (G4 6.7 m/cell → an 8.2 m armoured semi-truck for a sprite that is a 40×79 px van; Taxi
4.8 m/cell; Van 3.7 m/cell). `export_hero.py` first scaled them anisotropically to the game footprint
(`--size W H L`), which stretched the Taxi +34 % wide and +52 % tall and the Z-Type +25 % wide; **turn 974 fixed
this**: `--length L` scales uniformly so the reference keeps its own proportions with the sprite's cell length,
and the five hero GLBs in the viewer are now exported that way:

| hero GLB | tris | size in cells (W × H × L), uniform | old footprint export |
| --- | ---: | --- | --- |
| `tools/models/hero/glb/car_004_hero.glb` | 163 286 | 0.430 × 0.505 × 1.234 | new |
| `tools/models/hero/glb/car_051_hero.glb` | 43 748 | 0.415 × 0.348 × 1.000 | 0.5625 × 0.53 × 1.0 (+34 % wide) |
| `tools/models/hero/glb/car_063_hero.glb` | 109 210 | 0.646 × 0.721 × 0.984 | new |
| `tools/models/hero/glb/car_068_hero.glb` | 37 692 | 0.616 × 0.526 × 1.125 | new |
| `tools/models/hero/glb/car_070_hero.glb` | 184 604 | 0.425 × 0.344 × 1.000 | 0.5312 × 0.3126 × 1.0 (+25 % wide) |

**Consequence for the rework:** the silhouette must come from the sprite's measured stations (`carcheck` plan
IoU ≥ 0.95, `fit_sprite_bounds`), never from a reference's metres. The references give the *language* (curvature,
parts, detail), not the dimensions.

## 2. What each reference builds (section map)

### 2.1 Z-Type (070) — 184 604 tri, the densest

- **Hull**: 11 stations × 14-point closed ring (`build_body_ring(y, z_bot, z_belt, z_upper, z_roof, w_bot, w_flank,
  w_belt, w_upper, w_roof, dy_top, dy_bot, dy_pillar)`) — the fore/aft `dy_*` offsets shift the top/bottom/pillar
  points *inside* a station, so rake and taper come out of 11 rings. `loft_closed_rings(..., subsurf=3)`.
- **Reference surface**: an invisible copy of the hull (`ZType_Body_Surface_Ref`, subsurf 3) is the Shrinkwrap
  target for every surface-hugging piece — 55 Shrinkwrap + 55 Solidify modifiers (glass patches, chrome frames,
  beltline, louvres, roof logo, shutlines).
- **Hollow body**: 5 inner stations (`Helper_Cabin_Hollow_Cutter`) + Boolean DIFF (`Bool_Cabin_Hollow`) — the
  cabin is see-through, with a full interior: two front seats, rear bench, dashboard, 3 gauges, steering wheel
  (rim + spokes + column), mahogany/leather materials.
- **Fenders**: separate closed solids, 10-point `build_fender_ring` × 8 front / 7 rear stations, subsurf 3; wheel
  arch = Boolean DIFF with a 48-step cylinder cutter + dark liner; rear wheel pocket stops before the skirt; chrome
  stone guard + skirt wing spear + skirt seam ribbons.
- **Glass**: separate patches (windshield split L/R + centre divider, door windows, quarter windows, rear oval
  L/R) with chrome frames + black gasket, Shrinkwrapped on the body ref; the split screen leaves a body-colour
  divider.
- **Details**: waterfall grille (frame + vertical bars + gold badge), split front bumper + brackets, rear bumper +
  guards, headlight pedestals/pods/bezels/lenses ×2, tail light pods/bezels/ruby lenses, hood centre spear +
  brass strip + 6 louvers per side + hood ornament + cowl shutline, beltline chrome, running boards with 3 chrome
  ribs, door handles + shutlines, trunk emblems + handle + shutline, twin exhaust tips, wipers ×2, seam lines,
  3-layer roof Z logo (geometry, not a texture), hubcaps + steel rims + beauty rings.
- **Wheels**: tire + rim + hubcap + beauty ring as separate revolved parts per wheel.
- **No** mirrors, plates, tread lugs; very heavy subsurf on everything (32 SUBSURF).

### 2.2 Taxi Xpress (051) — 43 748 tri, the cleanest template

- **Hull**: 15 stations × 7-point **half** profile (nose, bonnet loops, cowl, screen foot/top, door middle,
  B-pillar front/back, rear door, C-pillar, boot, tail), 4 cap quads per end on the X=0 plane, `MIRROR` + Subsurf 2.
- **Windows are inset into the shell** (`inset_window`): three `bmesh.ops.inset_region` passes — 15 mm plain inset
  (paint rim) → 16 mm inset, −20 mm depth (rubber seal) → 10 mm inset (glass rim); the faces become glass.
  `split_at_center=True` leaves the V-windscreen centre pillar as body colour.
- **Fenders**: closed solid lofts (`make_fender_section`, 8 pts × 7 sections), Boolean EXACT wheel arch (24-step
  cutter), arch flare ring (5-pt profile × 26 steps, subsurf 1), dark liner.
- **Details**: checker band laid on the body with offset (side 2 264 + roof 576), grille frame + 5 slats + centre
  strip, `sweep_bumper` (round profile along a path) front/rear + fangs + fog lamps, chrome bezel tube + emissive
  dome headlamps, tail lamps, exhaust pipes, 2 door handles, sill strips, boot emblem, floor plate, dark interior
  box, roof sign housing + mounts + 2 text objects ("TAXI").
- **Wheels**: one `create_wheel_mesh` reused ×4 (2 400 tri each).
- No mirrors, wipers, shutlines, interior.

### 2.3 G4 Bank Van (004) — 163 286 tri, the "box + parts" approach

- **No subsurf, no booleans**: pure bmesh primitives — `add_box`, `add_frustum`, `add_curved_pipe`,
  `add_lofted_solid`, `add_rivet`; three BEVEL modifiers on the big assemblies.
- **Chassis first**: frame rails, cross members, engine sump/gearbox, front beam + leaf springs, tandem rear bogie
  (2 axles + diffs), prop shafts, reaction bars (4 744 tri).
- **Wheels**: 6 truck wheels, each a revolved tire profile (22 points × 48 segments) **plus 36 radial tread lugs per
  shoulder**, rim, hub, lug nuts (6 996 tri each).
- **Cab + hood**: lofted hood with centre spine, 7 side louvres per side, cab with roof marker lights, glass
  guards, mirrors, bull bar, grille, bumper.
- **Armoured vault**: lofted blue body + brushed-steel roof, 2 roof hatches with wheels, rivet fields (instanced,
  7 536 tri), tie-downs, rear doors with hinges/bars, lights.
- **Typography**: 11 `FONT` text objects converted to mesh — **45 004 tri (28 % of the model)** for "G$ BANK VAN",
  "$", "SECURITY". This is the one thing not to copy.
- It is the longest and tallest reference (8.2 m × 3.36 m) — a semi-truck where the sprite is a 0.625 × 1.234
  cell van.

### 2.4 Truck Cab (063) — 109 210 tri

- **Lofts of rounded-rectangle rings** (`rounded_rect_2d` + `add_loft`), `add_rounded_box`, `add_cylinder`,
  `add_tube` (hollow wall), then BEVEL + WEIGHTED_NORMAL on the 10 model parts.
- **Chassis**: 24 080 tri — frame rails, axles, leaf springs, driveshaft, fifth-wheel coupler (mount 4 128 + plate
  670), air tanks, fuel tanks, steps, catwalk, exhaust stacks with perforated shrouds (808), air-brake hoses.
- **Wheels**: 4 (front single, rear dual): 36-segment revolved profile + 3D tread lugs + rim profile + hub + 10
  lug nuts + vent holes (~3 800 tri each).
- **Cab**: interior (seats, dash, steering column), west-coast mirrors on stays, snub hood, grille (4 936),
  front bumper (1 318), fenders + lights, rear fenders/lights/mudflaps, roof horns/lights.
- No subsurf/boolean; the parts are faceted solids with bevels — the "hard-surface" recipe.

### 2.5 Van (068) — 37 692 tri, the BVH-snap approach

- **Hull**: 16 stations × 20-point closed ring, Subsurf 1, **plus a BVH of the evaluated smooth hull**
  (`hull_bvh = BVHTree.FromBMesh`) built before the cuts; every rib, gasket, trim, seam, mirror and lamp is
  snapped to that surface (`snap_hull`) — panel convergence to a fraction of a mm.
- **Boolean body cut-outs** (one hidden `GTA2_Body_Boolean_Cutters` object): cabin box, 6 window openings, 4 wheel
  arches, grille recess, headlight recesses.
- **Details**: 6 roof ribs + hood crease, roof rain gutter (drip rail), panel shutlines (door, sliding door, rear
  50/50 doors, hood), split windscreen (2 panes + centre post) + side/rear glass with rubber gaskets + vent-window
  dividers, wipers, 4-slot grille with emblem, chrome bumpers (front, rear + exhaust), headlights, turn signals,
  tail lamps + reverse lamps + hardware, chrome side mirrors, rocker trim, handles + markers + side rail, arch
  flares, inner wheelhouse liners, cab interior (2 340 tri), chassis/undercarriage.
- **Wheels**: 4 × 2 496 tri — revolved tire + whitewall + steel rim + hub cap.

## 3. How the references are made (the shared craft)

1. **One script per car, ~1.3–1.5k lines, no external data.** Polish comments, section banners: helpers/compat →
   materials → geometry toolkit → hull → fenders → glass → trim/grille → bumpers/lights → wheels → interior →
   typography → studio → `generate_*()` entry point guarded by `__main__`.
2. **Scene = a collection tree** (`01_Bodywork`, `02_Chrome_And_Trim`, `03_Glass_And_Lights`, `04_Wheels`,
   `05_Interior`, `06_Studio_And_Helpers` or similar), a root Empty, a studio floor, 3 area lights and a camera,
   Cycles 128 samples.
3. **Materials**: 10–15 procedural Principled-BSDF trees (paint = noise → colour ramp + coat; chrome/rubber/glass;
   emissive lamps with Emission Strength 2–6; checker via UV). No UV unwrap — procedural uses Object coordinates.
   The exporter flattens them to flat colours (`HERO_COLOURS` in `tools/models/hero/export_hero.py`).
4. **Geometry is a mix of hand-built bmesh tables and live Blender modifiers**:
   - *loft*: list of station rings → quads; ring = 7-point half profile (+ Mirror) or 10–20-point closed ring;
   - *subdivision*: Subsurf 1–3 on the loft (the curvature is a control cage, not chords);
   - *surface-hugging parts*: Shrinkwrap + Solidify on a hidden reference copy of the hull (Z-Type) or BVH
     `find_nearest` snapping (Van) — ribbons, shutlines, frames, decals;
   - *cuts*: Boolean DIFF with solid cutters (wheel arches, cabin hollow, window openings);
   - *small solids*: extrude 2D profiles (prisms), revolve profiles around an axis (tires, rims, hubcaps, lamps),
     sweep a profile along a path (bumpers, tubes, pipes), rounded-rect rings + loft (Truck Cab), boxes with
     BEVEL / WEIGHTED_NORMAL (hard-surface families);
   - *text*: `FONT` → mesh (only G4 and the Taxi sign).
5. **Detail vocabulary** (which reference carries which part):

   | part | Z-Type | Taxi | G4 | Truck | Van |
   | --- | :-: | :-: | :-: | :-: | :-: |
   | split / V windscreen | ✓ | ✓ | – | – | ✓ |
   | recessed glass seal | (frames on ref) | inset 3-step | guards | – | boolean + gasket |
   | separate fender solids | ✓ | ✓ | – | ✓ | flares only |
   | hollow body / interior | ✓ full | dark box | – | ✓ cab | ✓ cab |
   | grille with slats | ✓ waterfall | ✓ | ✓ | ✓ | ✓ 4-slot |
   | swept bumper + guards | ✓ | ✓ | ✓ bull bar | ✓ | ✓ |
   | lamp bezel + lens | ✓ | ✓ | ✓ | ✓ | ✓ |
   | wipers | ✓ | – | – | – | ✓ |
   | mirrors | – | – | ✓ | ✓ west-coast | ✓ |
   | door handles / shutlines | ✓ | handles | ✓ bars | ✓ | ✓ |
   | exhaust | ✓ tips | ✓ pipes | – | ✓ stacks | ✓ |
   | emblems / logos | ✓ geometry | ✓ | ✓ text | ✓ | ✓ |
   | tread lugs / whitewall | – | – | ✓ lugs | ✓ lugs | ✓ whitewall |
   | roof ribs / gutter | – | – | – | – | ✓ |
   | rivets | – | – | ✓ 7 536 tri | – | – |
   | chassis / underbody | ✓ undertray | ✓ plate | ✓ full frame | ✓ full frame | ✓ |

6. **Defects found in the references** (fixed in the repo copies/exporter in turn 974):
   - `Van.py` did not parse: a stray indent on line 107 (`add_oriented_box`, `signs = [` with 5 spaces) — the
     repo copy is fixed; the original in `referencje/gemini` still has it.
   - `truck_cab.py` never clears the default scene: run under `--factory-startup` the factory `Cube` (2 m box) was
     exported with the truck and lifted the whole model 1 m in the hero GLB. `export_hero.py` now starts from
     `read_factory_settings(use_empty=True)`.
   - `export_hero.py` had no uniform mode and no studio-collection rule: now `--length L` (uniform) and any object
     in a collection whose name contains "studio" is dropped.
   - Aspect not taken from the sprite (§1.1); no doors (all closed, no hinge/pivot, nothing the runtime can open);
     no game UVs / livery; invented lettering not in the sprite; tri counts 38k–185k (28× the game's 004).

## 4. Diff against the in-game pipeline (why the two are kept apart)

| | in-game `build_car.py` | hero (Gemini references) |
| --- | --- | --- |
| shape comes from | the top-down sprite, measured (stations, rows, wheels, doors, glass bands, door frames) | hand-authored tables per car (concept art + sprite by eye) |
| scale | 1 unit = 1 GTA2 cell (a car ≈ 0.5 × 1.0) | real metres, aspect not the sprite's |
| smoothing | `weld_body` + sharp edges at 40° + unified paint normals | Mirror/Subsurf 1–3 + Bevel + Weighted normals + EdgeSplit |
| glass | pane laid +2.2 mm over the wall, plan UV | inset 3-step with recessed seal, or patches on a ref surface |
| wings / arches | `wing_top_section` + analytic arch cut on the hull | separate closed fender solid, Boolean arch, flare ring, liner |
| materials | `car_paint`, `car_glass`, `car_chrome`, `car_lamp`, … + plan UV onto the sprite sheet (runtime livery) | procedural PBR `TX_*` / `ZT_*` / `G$_*` / `GTA2_*` (10–15) |
| triangles | 1.7k–11.9k per car, fleet 597k | 38k–185k per car, avg 108k |
| doors | cut out of the hull, `hinge` / `swing` / `motion` extras, opened by the runtime (172 doors) | closed, static |
| interior | shells behind the doorways + cabin/tub shells | full (Z-Type), cabs (Truck, Van), box (Taxi), none (G4) |
| structure | one mesh, one object, one bmesh, ~13 primitives (material ranges) | 17–125 objects, one material each, live modifiers |
| audit | `carcheck.py`, `audit_car_models.py`, `test_build_car.py` | none (a 6-view sheet + proportions by eye) |

**Do not** copy hero techniques blindly into `build_car.py` (the measured rules there — flat fan cap, +2.2 mm
pane, 40° sharp — are each the result of an audit, see [04-car-rules-and-pitfalls.md](04-car-rules-and-pitfalls.md)).
The plan below changes them deliberately, one at a time, each behind the gate.

## 5. PLAN — H83: hero-grade rework of all 83 cars

The goal: every `assets/models/cars/car_NNN.glb` reads like the references in shape, curvature and detail while
staying a sprite-measured, game-contract car (plan IoU, footprint, materials, plan UV/livery, doors, lamps).
The references are the **style bar**; the **data** stays the sprite.

### 5.1 Principles (non-negotiable)

1. **Sprite is the authority** — stations, widths, heights, glass rows, doors, wheels and every part position come
   from `car_spec_NNN.json`; a hero reference never supplies a dimension.
2. **Runtime contract unchanged** — one mesh, one object, one bmesh, `car_*` material names, plan UV and livery
   sheet, door materials + extras, lamp anchors (`port/3D/models3d_draw.cpp` `CarSlot`, `ComputeGpuLook`),
   `fit_sprite_bounds`. The hero GLBs stay a viewer/render group.
3. **Budget first** — every family has a triangle ceiling (§5.2); a step that crosses it is refused or pays with
   a decimation elsewhere.
4. **One step per turn, gated**: `carcheck.py --all`, `audit_car_models.py --doors|--insides|--intersect|
   --overlaps|--slivers|--doubles`, `test_build_car.py`, a `modelsheet.py` look, deterministic rebuild (`git
   status` shows exactly the touched `.glb`s), journal + `CARS-PLAN.md`.
5. **All 83, family by family** — a technique lands in the shared builder (a profile table, a helper, a section
   function), not in a `if spec["car"] == N:` branch.

### 5.2 Triangle budget (target for the game tier)

References for scale: the five hero models average 108k tri (37.7k Van … 184.6k Z-Type); today's fleet is 597k
total, 7.2k avg, max 11.9k (063/064 tractor).

| spec `type` | cars | today avg | **target per car** | reference |
| --- | ---: | ---: | ---: | --- |
| `car` (incl. the 10 pontoon saloons 001…056, 074–077) | 14 | 8.9k | 18–24k | 051 43.7k · 070 184.6k |
| `sports` (incl. 3 pontoon, 2 fastback, 1 finned, bubble) | 22 | 7.2k | 14–22k | 070 184.6k |
| `compact` (6 + pontoon 029 + hypercar 036) | 8 | 6.8k | 14–20k | — |
| `van` | 12 | 6.5k | 20–28k | 068 37.7k · 004 163k |
| `truck` | 5 | 7.9k | 26–38k | 063 109k · 004 163k |
| `tractor` | 2 | 11.8k | 26–38k | 063 109k |
| `tow` | 1 | 5.3k | 22–30k | 063 109k |
| `limo` | 3 | 8.3k | 20–26k | — |
| `bus` | 2 | 5.5k | 22–30k | — |
| `train` | 4 | 5.5k | 15–22k | — |
| `trailer` | 3 | 2.3k | 6–10k | — |
| `beetle` | 2 | 9.4k | 16–22k | — |
| `pickup` | 2 | 5.7k | 18–24k | — |
| `apc` / `tank` | 2 | 5.4k | 25–35k | — |
| `wreck` | 1 | 7.3k | 14–20k | — |

Fleet ceiling: **≤ 1.8M tris after phase 2** (3× today's 597k), hard cap 2.2M. Per-car cap enforced by a build
check (fail the build over budget, like `check_mesh`).

### 5.3 Phase 0 — reference catalog (done in turn 974)

- 5 scripts in `tools/models/hero/` (van.py line-107 fix), `export_hero.py` gains `--length` (uniform scale),
  the studio-collection drop, the empty-scene start and the flat colours for the three new references.
- 5 hero GLBs in `tools/models/hero/glb/` (viewer group **Hero**), uniformly scaled to the sprite length — §1.1.
- This analysis (§1–§3).

### 5.4 Phase 1 — generator upgrades in `build_car.py` (in this order)

Each step is one turn: implement, rebuild the affected family or fleet, run the gate, compare tri/sliver/plan.

| # | upgrade | what the references do that today's builder does not | files / helpers | acceptance |
| --- | --- | --- | --- | --- |
| **G1** | **curvature by cage, not chords** | subdivide the hull cage and keep the edges as creases (Subsurf 1–2 feel). t972 already did the chord route on the pontoon family (8/12-chord arcs, PCHIP wing) | `loft()`, `rounded_section`, `greenhouse_section`, `dome_section`; a hull-only CC subdivide applied before the weld (temp object + Subsurf modifier applied, or `bmesh.ops.subdivide_edges` smooth) | plan IoU ≥ 0.95 (no drop), no new `--intersect`/`--overlaps`, tri inside §5.2 |
| **G2** | **inset glass** | Taxi: paint rim → recessed rubber seal (−20 mm) → glass (3 `inset_region` passes). Today a +2.2 mm pane over the wall (open item R3) | `add_side_glass_panel`, `add_screen_glass_panel`, `add_canopy_glass_panel`; the loft's glass cells pushed in, rim+seal as bands | `carcheck` glass columns unchanged; `--insides` 0.99; plan/glass UV kept on canopy; no `car_glass`↔`car_paint` crossings (`--intersect` 0) |
| **G3** | **fender solids + arch cut** | Z-Type/Taxi: closed solid loft (`make_fender_section` 8 pts, `build_fender_ring` 10 pts) + Boolean arch + flare ring + liner. Today: wing shell on the flank and an analytic arch clip (open item 6 "the wing is a shell") | `wing_top_section`, `pontoon_fender`, `_clip_poly_to_arches`; a closed fender builder: outer + inboard wall + bottom cap, arch clipped analytically, flare ring, liner | closes the 12 pontoon cars' wide bonnet / wing-shell item; `--overlaps`/`--intersect` 0; tri inside budget |
| **G4** | **interior kit** | Z-Type seats/bench/dash/gauges/steering wheel; Truck/Van cabs; today only shells behind doorways | behind side/door glass: seat backs + bench (3-box), dash + steering wheel (torus + 3 spokes), cargo floor (vans) | `--insides` stays ≥ 0.99 trim / no see-through growth; +0.3–0.8k tri per car |
| **G5** | **wheels v2** — **done in t980** | revolved tire profile + whitewall ring + steel rim + hub cap + lug nuts; G4/Truck tread lugs; dual wheels on truck/trailer axles | `wheel()` (10-sided today; t967 got the whitewall + chrome cap on pontoons) → profile revolve (12–16 segments), cap, 5–10 nut dimples, optional tread blocks, `add_wheels` duals | all wheels stay inside the arch (`check_wheels`); ~+0.4–0.9k tri per car. **t980:** 14/16 sides, rounded outer shoulder + crown, rim hole `0.56 r`, lip `0.52–0.58 r`, dish `0.22 r` deep, trim backing, 5 rim spokes, chrome centre cap; all 83 rebuilt (054 Tank has no wheels), **+933 tri/car** (fleet 596 814 → 674 294), plan 0.9574 → 0.9575, `--overlaps`/`--intersect`/`--doubles` 0, slivers 21 321 unchanged, `--insides` unchanged; lug nuts/tread blocks left |
| **G6** | **front-end vocabulary** | slatted grilles (waterfall/frame+bars/4-slot), swept bumpers with rounded ends + guards/fangs, lamp = bezel ring + lens dome, indicators | `add_front_grille` (slats exist for 19 cars since t873), `curved_bumper`, `lamp_dome`, `add_lamps`, `add_front_bumper_details` | all 83: grille slats where the sprite draws a grille; lamps at measured `lamp_px`; budget |
| **G7** | **trim, seams, small parts** | beltline/rocker chrome ribbons, hood/trunk/door shutlines, wipers with arm+blade, mirrors on stays, handles, exhaust tips, plates, mud flaps — all seated on the surface (Shrinkwrap/BVH in the refs; `rest_on_surface`/`flank` here) | `add_rocker_strip`, `add_door_seams`, `add_wipers`, `add_mirrors`, `add_exhaust`, `add_plate`, `add_measured_details` | no floating part (turn-258 rule): every part on the measured hull; overlaps not worse |
| **G8** | **emblems & signs, no 3D text** | roof Z logo built as geometry (3 layers), badges, hood ornament, taxi sign housing + text. G4's 45k-tri 3D text is the anti-pattern | `add_roof_extras`, `add_flank_badge`, `add_flank_details`, spec `parts.details`/`roof_sign`/`beacon` | emblem geometry only where the sprite draws it; text stays hero-tier |
| **G9** | **per-sprite details (rest of item 6)** | bonnet vents/ornaments, train side rails, Box Car double body, per-car grille/bonnet art | `ornament_intervals`, `add_measured_details`, `relief` sampler | measured per car from the spec; carcheck plan |

### 5.5 Phase 2 — family batches (after the G steps that unblock them)

| batch | cars | template reference | unlocks after |
| --- | --- | --- | --- |
| B1 pontoon 1940s (15) | 001, 010, 014, 018, 028, 029, 031, 035, 039, 050, 051, 056, 074, 075, 077 | TaxiXpress (051) + Z-Type (070) | G1–G3, G5–G7 |
| B2 vans (12) | 004, 023, 024, 025, 026, 027, 034, 052, 067, 068, 080, 085 | Van (068) + G4 Bank Van (004) | G1, G4–G7 |
| B3 trucks / tractors / tow (8) | 007, 017, 021, 058, 063, 064, 076, 079 | Truck Cab (063) + G4 Bank Van | G5 (duals), G6–G7 |
| B4 passenger cars, 3-box / coupes / sports / limo / finned / fastback (32) | 000, 002, 005, 012, 013, 016, 019, 022, 030, 032, 033, 036, 037, 040, 042, 044, 045, 046, 047, 048, 049, 053, 057, 062, 070, 071, 073, 078, 081, 082, 083, 084 | Taxi hull + Van detail set | G1, G2, G4–G7 |
| B5 specials (16) | bus 011/086 · train 006/059/060/061 · tank 054 · APC 003 · trailers 055/065/066 · pickups 041/069 · beetle 008/038 · wreck 072 | nearest template, own chassis | G1–G9 |

Order: B1 → B2 → B3 → B4 → B5 (the references cover B1–B3 directly; B4/B5 follow the same toolkit).

### 5.6 Phase 3 — hero tier (one hand-authored script per family)

Kept for renders and as the visual acceptance sheet; **not** the game path. Done: 051, 070, 004, 063, 068.
Next, one per uncovered family: a saloon (**001 Wellard** — concept art exists), a coupe (**035 Benson** —
concept art exists), the finned Cop Car (**012** — concept art + wireframe exist), a box truck (**007**), a bus
(**010**), a train (**059**), the **054 Tank**. A hero script gives its family the "what good looks like" render
and its parts inventory (the detail vocabulary in §3.5, item 5).

### 5.7 Phase 4 — budget gate, LOD, device measurement

- `--budget` on `audit_car_models.py` (per-family cap, §5.2) and a per-build assertion.
- Far LOD already exists (`REG2_3D_MESHLOD`, turn 883 — skips every mesh under an eighth of the biggest past 20
  cells on Android); re-measure with the heavier models (`REG2_3D_STATS` model pass ms on the Mi 9 Lite, item 22).
- Draw-call rule: a game car stays ~13–20 material ranges (one mesh); never the 17–125 objects of a hero script.
- If a family needs more than its budget: cut the smallest-of-the-small (rivets, lug nuts, threads) first; subsurf
  level 1 only on the visible hull.

### 5.8 Acceptance — "done" for a car

1. Shape: plan silhouette IoU ≥ 0.95 vs the sprite (`carcheck`), inside the footprint (`fit_sprite_bounds`),
   curvature continuous on the hull (no flat panel that the sprite draws curved).
2. Glass: recessed/inset with seal; split screens where the sprite splits; plan glass UV kept where a canopy.
3. Fenders/arches: closed solids with a lip and a liner; wheels clear.
4. Detail: every sprite-visible element is geometry seated on the body (grille slats, lamps with bezel+lens,
   bumper shape, mirrors, handles, wipers, trim, emblem/sign, exhaust, plate, wheels with whitewall/cap).
5. Interior behind glass; doorways backed by trim (`--insides`), doors open (hinge/swing/slide/ramp extras).
6. Material contract: `car_*` names only; lamp anchors correct; plan UV on paint/glass; no new unnamed slots.
7. Gate clean: `carcheck` 0 flagged; `--intersect` 0; `--overlaps` 0; `--doubles` 0; `--slivers` not worse;
   `test_build_car.py` 40 ok; tris ≤ family budget.
8. Deterministic rebuild; journal + plan + commit + push.

## 6. Geometry refinements the references suggest (short)

- **Windows**: inset 3-step (paint rim → recessed seal → glass) instead of an overlay pane — first visible upgrade.
- **Nose/tail caps**: 4 quads on the centre plane (subsurf rounds the nose) instead of one fan.
- **Fenders**: closed solid + arch cut + flare ring + liner (the separate solid wins on pontoons).
- **Smoothing**: subsurf 1 on the paint hull with creases + sharp edges at panel gaps only; weighted normals on
  beveled hard-surface parts (Truck Cab).
- **Details that read**: whitewall tyres with caps (landed in t967), chrome spears/rockers, checker band on the
  body surface, bumper guards, indicator bullets, roof sign with a glowing face, tread lugs on truck tyres.

## 7. What is NOT in the references (gaps to fill ourselves)

- **Doors**: no hinge/pivot/opening in any reference — the game's `doors.json` contract (172 doors) stays ours
  (`tools/models/blender/build_car.py` door meshes + extras).
- **Livery**: hero materials are procedural PBR, never the sprite's liveries; the runtime `car_livery` sheet and
  plan UVs are ours (see [09-textures-materials-livery.md](09-textures-materials-livery.md)).
- **Lettering**: G4's 3D text and the Taxi sign text are not in the sprite; do not copy (45k tri for 28 % of G4).
- **Chassis on passenger cars**: Z-Type has an undertray, Taxi a floor plate — the rest is usually below the
  sprite; add only where the sprite/silhouette shows it (trucks, vans, tank).
- **Right scale/aspect**: none of the five matches the sprite plan (§1.1) — always measure against the spec.
- **Cleanliness**: the references have no audit (doubles, crossings, overlaps, slivers, manifold) — our gate rules.

## 8. From the spec JSON to a hero-style station table

The hero tables are hand-written; our 83 cars each have the data to generate one. Fields already in
`tools/specs/cars/car_spec_NNN.json` (checked on 070):

| hero column | spec source | notes |
| --- | --- | --- |
| station y (length) | `art_px[1]` rows, `row_half_widths_px[row]` | 128 art rows → `z = -L/2 + row/art_h * L`, `L = size_px[1]/64` |
| `w_belt` | `row_half_widths_px[row]` (max 0.2656 on 070 = the model's own half width) | the top-view silhouette = `station_half_widths_px` medians |
| `z_bot` (sill) | `profile.sill` (0.10) + `passenger_car_height()` | `car_height = clamp(passenger_car_height(width, profile.height), 0.20, 0.42)` |
| `z_belt` | `profile.belt` (0.62) | fraction of the same height |
| `z_upper` / `z_roof` | `profile.win_top` (0.93), `profile.height` (0.68) | plus `parts.panels.roof.z0/z1` |
| `w_roof` / `w_upper` | `profile.top_scale` (0.78) × `w_belt` | refined by `glass.windscreen_band.half`, `rear_band.half` |
| `dy_top` (rake per station) | `glass.windscreen_band.arc` / `rear_band.arc`, `windscreen_bow` | the plan-view curve of the screen |
| `dy_pillar` | `profile.rake` / `rear_rake` | where the roof starts |
| fender stations | `parts` (body/hood classes per row) + `wheels` (axle z, radius) | arch radius = wheel radius (Z-Type 0.425 m ≈ 0.36 cell wheel) |

A generator `hero_stations(spec)` can emit the 11–15 × 7..14 table the references hand-write — a new
`build_car_hero` path (subsurf 1, see-through hull, inset glass), fed by the same spec, never changing the
existing loft's calibrated arcs directly (they are the gate baseline).

## 9. State table (hero references)

| car | hero script | hero GLB (uniform, cells) | tris | state |
| --- | --- | --- | ---: | --- |
| 004 G4 Bank Van | `tools/models/hero/g4_bank_van.py` | `tools/models/hero/glb/car_004_hero.glb` 0.430 × 0.505 × 1.234 | 163 286 | in repo + viewer (Hero), t974 |
| 051 Taxi Xpress | `tools/models/hero/taxi_xpress.py` | `car_051_hero.glb` 0.415 × 0.348 × 1.000 | 43 748 | in repo + viewer, t974 (was footprint-stretched) |
| 063 Truck Cab | `tools/models/hero/truck_cab.py` | `car_063_hero.glb` 0.646 × 0.721 × 0.984 | 109 210 | in repo + viewer, t974 |
| 068 Van | `tools/models/hero/van.py` (line-107 fix) | `car_068_hero.glb` 0.616 × 0.526 × 1.125 | 37 692 | in repo + viewer, t974 |
| 070 Z-Type | `tools/models/hero/z_type.py` | `car_070_hero.glb` 0.425 × 0.344 × 1.000 | 184 604 | in repo + viewer, t974 (was footprint-stretched) |
| 013 Minx | `tools/models/hero/minx.py` (collection `GTA2_Classic_GT`) | `car_013_hero.glb` 0.356 × 0.272 × 0.906 | 128 972 | script in the repo since t1008, exported 2026-12-29 (`--length 0.906`: 114 art px × 0.00795); not measured as the five of §1 were |
| the other 77 | — | — | — | not to be done (closed 2026-12-29) |

Not in the repo (the folder never landed; the status list named `narzedzia/build_ztype.py` as in progress): the
port's own `narzedzia/` hero builds (a second session's working copy:
`build_taxi.py` + `taxi_geo.py` + `taxi_util.py` for 051, `build_ztype.py` + `ztype_geo.py` for 070, shared
`auto_utils.py`; renders in `…/atlas-pojazdy/tmp_ref/`). Concept art / promo renders:
`…/atlas-pojazdy/referencje/`: `ConceptArt-GTA2-Render-Benson.webp` (035), `…-Race.webp` (019 GT-A1),
`…-CopCar.webp` + `COPCAR-GTA2-RENDERWIREFRAME.webp` (012), `…-Wellard.webp` (001), `…-ZType.webp` (070).
