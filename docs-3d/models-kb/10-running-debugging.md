# 10 — Running, checking and debugging

Every command that builds, measures, audits, renders or previews a model. Run everything from the repository root.

## 1. What you need

- **Blender 5.3** in `PATH` on Linux (`blender`). On the Windows host it is
  `C:\Program Files\Blender Foundation\Blender 5.3\blender.exe` (Git Bash: `"/c/Program Files/Blender Foundation/Blender 5.3/blender.exe"`).
- **Python 3** with `numpy` and `PIL` (the car tools use both; the builders run inside Blender's Python, stdlib only).
- **Game data** for the runtime and for measuring: `$GTA2_DIR`, `$RECOMPLAUNCHER_DATA`, or the per-user folder
  (`~/.local/share/reG2-3D`). The atlases (`addons/atlases`) are only needed to **re-measure**; rebuilding a model from
  an existing spec needs Blender alone.
- The game binary after a build: `release/release-linux/reG23D` (or `release/release-windows/reG23D.exe`).

## 2. Build the runtime (only when C++/shaders change)

```sh
tools/build.sh                       # build/build-linux + release/release-linux (targets: gta2 reg2_assets)
tools/build.sh windows               # or: linux-portable, android, all; --help lists the options
```

`reg2_assets` copies `assets/` (models, atlases, specs …) into `<runtime>/assets` and writes
`models/index.txt`. The game reads `assets/models` next to the binary or `<game folder>/addons/models` recursively.
On Windows the script runs from Git Bash:
`& 'C:\Program Files\Git\bin\sh.exe' tools/build.sh windows`.

**A rebuilt `.glb` must still be copied to `<runtime>/assets/models/...`** — either by the `reg2_assets` target or by
copying the file next to the binary; the game does not read `assets/models` from the source tree.

## 3. Build models

### One car (from its spec)

```sh
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- \
    tools/specs/cars/car_spec_057.json assets/models/cars/car_057.glb
```

### All 83 cars from the committed specs (no re-measure)

```sh
for s in tools/specs/cars/car_spec_*.json; do
  n=$(basename "$s" .json | sed 's/car_spec_/car_/')
  blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- "$s" "assets/models/cars/$n.glb"
done
```

### The whole pipeline (re-dump the specs from the atlases, then everything)

```sh
python3 tools/models/build_models.py --atlases "$GTA2_DIR/addons/atlases" --cars tools/specs/cars/cars.json
#   --only car_057 | ped | props | tree      --jobs N      --out <models root>      --specs <specs root>   --blender <path>
```

Runs `peds.py --dump-spec`, `cars.py --dump-spec`, then the Blender builds of peds, cars, trees and the four prop
scripts (not weapons/pickups). **Re-dumping specs rewrites them** (and refreshes `door_art` when the atlases carry
the car door frames — turn 388). Check `git status` afterwards.

### Peds

```sh
python3 tools/models/peds.py --dump-spec tools/specs/peds/ped_spec.json
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_ped.py -- \
    tools/specs/peds/ped_spec.json assets/models/peds/ped_000.glb 0       # 158 → 1, 316 → 2
```

### Weapons and pickups

```sh
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_weapon.py
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_pickup.py
```

(they default to `assets/models/weapons`, `assets/models/objects`; pass `-- <dir>` to override).

### Props / vegetation

```sh
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_phone.py -- assets/models/objects/obj_0.glb
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_traffic_light.py
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_crane_mast.py
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_props.py
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_tree.py -- tree_0 assets/models/vegetation/tree_0.glb
```

(`build_traffic_light.py`, `build_crane_mast.py`, `build_props.py` take an optional out folder `-- <dir>`.)

Always keep `--python-exit-code 1`: a Blender traceback otherwise exits 0 and leaves the previous `.glb`.

## 4. Measure a sprite again

```sh
# 1. the game dumps its own sprite cache
REG2_3D_DUMPATLAS=/tmp/gta2-atlas ./release/release-linux/reG23D
# 2. pack the authoring pages the tools read
python3 tools/atlas/build_atlases.py --dump /tmp/gta2-atlas --out "$GTA2_DIR/addons/atlases"
# 3. measure
python3 tools/cars/spritescan.py doors --dump /tmp/gta2-atlas --cars tools/specs/cars/cars.json \
    --out tools/specs/cars/doors.json
python3 tools/cars/cars.py --atlases "$GTA2_DIR/addons/atlases" --cars tools/specs/cars/cars.json \
    --dump-spec tools/specs/cars                 # --only 0,15  --refresh-doors
python3 tools/cars/door_report.py                 # regenerates docs-3d/DOORS-2D.md
python3 tools/cars/sprite_study.py anatomy --atlases "$GTA2_DIR/addons/atlases" \
    --cars tools/specs/cars/cars.json --out tools/specs/cars/car_anatomy.json --doc docs-3d/CARS-3D.md
```

Other `spritescan.py` subcommands: `scan` (default; `--atlases --cars --out --only --scale`, default scale 4),
`sections` (`--json`), `rim`; `carparts.py [parts|map|review]`; `sprite_study.py [study|anatomy|sheet]`.

## 5. Check

```sh
python3 tools/audit/carcheck.py                    # fleet, flags only; --all; --only 47,37; --json out.json
python3 tools/audit/audit_car_models.py            # overhangs [--min 0.05]
python3 tools/audit/audit_car_models.py --doors    # door glass vs panel (silent = clean; DOOR_TOP_TOL 0.006)
python3 tools/audit/audit_car_models.py --insides  # doorway probe: trim / paint / see-through cells (INSIDE_TRIM_MIN 0.95)
python3 tools/audit/audit_car_models.py --intersect
python3 tools/audit/audit_car_models.py --overlaps [--overlap-tol 0.001]
python3 tools/audit/audit_car_models.py --slivers
python3 tools/audit/audit_car_models.py --doubles
python3 tools/audit/audit_car_models.py --symmetry
python3 tools/audit/audit_car_models.py --seams
python3 tools/audit/audit_car_models.py --only car_036 ...              # comma-separated prefixes
python3 tools/audit/audit_car_models.py --overlaps --where --only car_072   # + up to 12 hit positions per model
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py -- \
    tools/specs/cars/car_spec_013.json
```

`--slivers` prints per car/material counts (no fleet total printed — the journal's number is their sum, 18 497 at
t914); `--intersect` prints the material pairs under `totals:` only when there are crossings. `--where` (t914) works
with `--slivers`, `--doubles`, `--overlaps` and `--intersect`: after each model's line it prints up to 12 lines
`    <material or pair>  (±x ±y ±z)` — the hit centroid in model axes (x lateral, y up, z along, front = −z); without
`--where` the output is unchanged. The gate, its baseline and the diagnostic trees are in
[05](05-car-state-and-open-items.md) and [ai-car-manual/04-build-audit-playbook.md](ai-car-manual/04-build-audit-playbook.md).

## 6. Look at a model (no game)

### `modelsheet.py` — software rasteriser + measurements

```sh
python3 tools/models/modelsheet.py --models assets/models --out /tmp/sheet --size 256
python3 tools/models/modelsheet.py --models assets/models --out /tmp/sheet --only car_057 --plan --doors --size 420
python3 tools/models/modelsheet.py --models assets/models --out /tmp/sheet --cars tools/specs/cars/cars.json \
    --atlases "$GTA2_DIR/addons/atlases" --only car_000,car_030
```

Output in `--out`: `views_<model>.png` (8 yaws + top, bottom, front, side), `views_<model>_tex.png` (the game's
sprite painted on through the plan UVs), `plan_<model>.png` (`--plan`: the model's outline over the sprite),
`views_<model>_doors.png` (`--doors`: doors open), `sheet_<set>.png` (one front view per model), `report.json`
(bounds in cells, triangles per material, degenerate triangles, open edges, inverted winding, plan IoU).
Flags: `--no-sheets`, `--hide <material substrings>`, `--ped-hair/--ped-beard/--ped-face/--ped-outfit`,
`--all-ped-variants`. The sheets shade with the model's own normals from the file (since t823).

### `render_model.py` — Blender renders of the `.glb`

```sh
python3 tools/models/render_model.py assets/models/cars/car_062.glb --out /tmp/car62 --views 4 --size 512 --samples 32
```

Writes `_0` three-quarter front, `_1` side, `_2` three-quarter rear, `_3` top; prints bounds and triangle counts.
Needs Blender in `PATH`.

### `modelviewer.py` — interactive WebGL viewer

```sh
python3 tools/models/modelviewer.py                       # serves assets/models, opens a browser
python3 tools/models/modelviewer.py --port 8765 --no-open
python3 tools/models/modelviewer.py --livery /tmp/reg2-livery   # L / Livery toggle: the runtime livery on the paint
```

Searchable list, orbit/zoom/pan, a grid of every model in a group, wireframe, paint colours, an NPC height marker
(a ped scaled to ~0.36), the car sprite's plan outline, live rescan. The livery folder comes from
`tools/models/carsmith/lacquer.py --sheets <folder>` (see [09](09-textures-materials-livery.md) §3).

### `pedpose.py` — posed ped strips

```sh
python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/walk.png walk
python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/gun2.png gun2 --weapon-model 1
python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/prone.png prone --dir 1 --pose 0
```

Actions: `walk, run, walk1, run1, walk2, run2, gun1, gun2, rest1, rest2, punch, throw, throwwalk, recoil, smoke,
jump, vault, airfall, prone`; flags: `--hair --beard --face --outfit --all --weapon-model --yaw --pitch --size
--dir --pose`.

### `weapon_sheet.py`

```sh
python3 tools/models/weapon_sheet.py --out /tmp/weapons.png [--atlas /tmp/gta2-atlas] [--weapons 0,10] [--size 360]
python3 tools/models/weapon_sheet.py --pickups --atlas /tmp/gta2-atlas --out /tmp/pickups.png [--cellpx N]
```

## 7. The hidden game and the model test stand

Start the game **hidden and windowless** in the background from the game data folder (the user does not want a game
window popping up; never `pkill` — stop it by PID or through `gameapi.py quit`):

```sh
GAME_DIR="${GTA2_DIR:-${RECOMPLAUNCHER_DATA:-$HOME/.local/share/reG2-3D}}"
REG2="$(pwd)/release/release-linux/reG23D"
cd "$GAME_DIR" && SDL_AUDIODRIVER=dummy GTA2_NO_MESSAGEBOX=1 \
  REG2_3D_HIDDEN=1 REG2_3D_NOKEY=1 REG2_3D_API=4599 "$REG2" > log 2>&1 &
```

Wait ~40 s, then drive it with `tools/audit/gameapi.py`:

```sh
python3 tools/audit/gameapi.py state
python3 tools/audit/gameapi.py tp 84.5 243.4 view tpp yaw 4.33 dist 4.0 shot /tmp/view.png
python3 tools/audit/gameapi.py hour 21
python3 tools/audit/gameapi.py env REG2_3D_MESHDBG 1
python3 tools/audit/gameapi.py quit
```

API commands: `state, tp x y [z], view tpp|2d, yaw, pitch, dist, hour h, shot <png>, env NAME VALUE, quit`.

On startup the log prints the model line — look for `[models3d] 139 models, 765 962 triangles, 0 failed` — and with
`REG2_3D_MESHDBG=1` one `[meshes] model …` line per model.

### The car test stand

| switch | effect |
| --- | --- |
| `REG2_3D_TESTMODEL=1` + `REG2_3D_TESTCAR=<car number>` | hold that car's model in front of the camera |
| `REG2_3D_TESTSKIN=<sprite index>` (+ `REG2_3D_TESTSKINREMAP=<n>`) | give the model that sprite's colours/art (default: the fixed `kTestCar` colours) |
| `REG2_3D_TESTDIST=<cells>` | distance from the camera (default 1.6) |
| `REG2_3D_TESTANGLE=<rad>`, `REG2_3D_TESTPITCH=<rad>` | turn / tilt the test model (e.g. `2.4`, `-0.40`) |
| `REG2_3D_TESTDAMAGE=<0..1>` | dents, soot, cracked glass on the test model |
| `REG2_3D_TESTLAMPS=<bits>` | damaged lamps and dents (`mDamagedAreas` bits, e.g. `0x04`, `0x10`) |
| `REG2_3D_TESTWRECK=1` | the wreck pose |
| `REG2_3D_TESTDOORS=<0..1>` (+ `REG2_3D_TESTDOORIDX=<0..3>`) | open the test car's doors by that fraction |

### The ped test stand

| switch | effect |
| --- | --- |
| `REG2_3D_TESTMODEL=0` `REG2_3D_TESTPEDMODEL=<model number>` (e.g. 158, 316) | hold that ped model (addons index vs model number: `TESTPEDMODEL` picks by model number) |
| `REG2_3D_TESTPED=<remap>` | dress it in another pedestrian's colours |
| `REG2_3D_TESTHAIR`, `REG2_3D_TESTBEARD`, `REG2_3D_TESTFACE` | variant (the README table still says hair 0..8 / face 0..2 — the model has 10 hair cuts and 8 faces since t764) |
| `REG2_3D_TESTWALK=<phase>`, `REG2_3D_TESTJUMP=<0..1>`, `REG2_3D_TESTVAULT=1` | gait / jump / vault |
| `REG2_3D_TESTWEAPON=<1\|2\|3>`, `REG2_3D_TESTWEAPONMODEL=<0..10>`, `REG2_3D_TESTATTACK=1`, `REG2_3D_TESTRECOIL=<0..1>`, `REG2_3D_TESTMUZZLE=1` | armed pose, chosen weapon, firing pose, recoil, muzzle flash |
| `REG2_3D_TESTSMOKE=<0..1>`, `REG2_3D_TESTPUNCH=<0..1>` | smoke drag, punch/throw |
| `REG2_3D_TESTCLIP=<clip>,<key>[,<mirror>]`, `REG2_3D_CLIPDBG=1` | one key of an action clip on the test body; log of the clips the bodies play |
| `REG2_3D_PLAYERHAIR`, `REG2_3D_PLAYERBEARD`, `REG2_3D_PLAYERFACE` | the player's own look |

### Any model

`REG2_3D_TESTMODEL=<n>` holds a single model (index from `models/index.txt`/`index.json` — `readdir` order, not the
object number; `REG2_3D_TESTMODEL=83` shows `obj_0.glb`) 1.6 cells in front of the camera.

### Debug switches worth knowing

`REG2_3D_MESHDBG=1` (per-model mesh/material triangle dump), `REG2_3D_MESHLOD=<cells>` (far mesh LOD), 
`REG2_3D_CARSHEET=0`, `REG2_3D_CARSHEETDBG=1`, `REG2_3D_CARLIVERY=0`, `REG2_3D_CARSHARP=0`,
`REG2_3D_CARSHEETDBG`, `REG2_3D_CARSEGDBG=1`, `REG2_3D_CARLIVDUMP=<folder>`, `REG2_3D_NORIM=1`,
`REG2_3D_SPRITEBANDS=1`, `REG2_3D_PEDSYNC=1`, `REG2_3D_STATICDBG`, `REG2_3D_PHONEDBG`, `REG2_3D_HEADLAMPDBG=1`,
`REG2_3D_BEAMSHADOW=0`, `REG2_3D_MESHDBG`, `REG2_3D_LIGHTDBG`/`[lampdbg]` (lights), `REG2_3D_MEM=1`.
Build-time switches: `REG2_BUILD_STATS=1` (per-stage timings), `REG2_BUILD_SKIP=…` (drops a detail builder: `lamps, deck, badges, flank, measured, roof, split, rocker, archlips, handles, markers, mirrors, plate, grille, exhaust, wipers, seams, mudflaps, aerial, spear`), `REG2_SKIP_WHEELCHECK=1` (bypass `check_wheels`, do not commit a model that needed it), `REG2_3D_WHEELDBG=1` (prints the body points inside a tyre).
The complete list with descriptions is in [REFERENCE-3D.md](../REFERENCE-3D.md) (the switch tables).

## 8. Recipes

### "Popraw model X" (the user's usual request) — a car

1. Identify the car number (`tools/specs/cars/car_spec_NNN.json` `name`/`type`/`style`; `vehicle_types.py types`).
2. Look at the model and the sprite: `modelsheet.py --only car_NNN --plan --doors --tex` (with `--atlases`), or
   `modelviewer.py`, or the hidden test stand (`REG2_3D_TESTMODEL=1 REG2_3D_TESTCAR=NN REG2_3D_TESTSKIN=…`).
3. Decide **what** is wrong: the measurement (spec field), the profile table (`PROFILES`/`STYLE_OVERRIDES`), or the
   builder rule. Measure the sprite (`spritescan.py`, `carparts.py`) to confirm before changing numbers.
4. Change the smallest place: `vehicle_types.py` + re-dump the spec; or `cars.py`/`spritescan.py`/`carparts.py` +
   re-dump; or `build_car.py`.
5. Rebuild **that** car; re-run the gate whole; compare to the baseline; look again.
6. Journal (STATUS-3D.md — `## Turn NNN — …` with what was wrong, the fix, the measured numbers, what was rejected),
   `status_log.py --index`, commit `tNNN: …`, push.

### Add a detail that the sprite draws

1. Check it is really a detail and not a reflection: `parts.details` filters (`DETAIL_DIFFUSE_GRADIENT 0.25`,
   `DETAIL_ORNAMENT_PEAK 0.0`).
2. Add a builder (or extend `add_measured_details`) that **stands on the surface** the body recorded
   (`BODY.deck_top_at`, `deck_surface_x`, `roof_surface`, `wing_zone`) and takes a step off any neighbouring plane.
3. Run the gate: `--overlaps`, `--slivers`, `--intersect` are the checks that catch the usual mistakes.

### Make the shape of a new car kind (or fix a front)

- Add / change `PROFILES[kind]`, `STYLE_OVERRIDES`, `BODY_SHAPES`, or the section builder (`rounded_section`,
  `greenhouse_section`, `wing_top_section`). Remember the rules in [04](04-car-rules-and-pitfalls.md):
  the ring is a chord, details stand on the surface, no coplanar planes, upright slats, rounded caps by hand.

### A ped change

`build_ped.py` → three `build_ped.py` runs → `pedpose.py` strips for the affected poses/looks →
`modelsheet.py` views → hidden ped test (`REG2_3D_TESTMODEL=0 REG2_3D_TESTPEDMODEL=158 REG2_3D_TESTHAIR=…`).
The rig is contract-frozen (`BODY`-free, 57 bones).

### A weapon change

`build_weapon.py` (or `build_pickup.py`) → `weapon_sheet.py` / `--pickups` → `modelsheet.py --only wpn_N` (open 0 /
inverted 0 / degenerate 0) → hidden ped test with the weapon model. Watch `finish()`'s `!!` lines: over budget,
unused material slots, the SUPPORT gap.

## 9. Troubleshooting

| symptom | cause / what to do |
| --- | --- |
| the game still shows the old model | the `.glb` was rebuilt in `assets/models` but not copied to `<runtime>/assets/models` (build `reg2_assets` or copy by hand); or the build failed silently — check `--python-exit-code 1` and the `built …` line |
| `built …` line missing, Blender exit 0 | you forgot `--python-exit-code 1` (Blender exits 0 after a traceback) |
| the model vanished from the 3D view | look at the startup line (`[models3d] … failed`); a `.glb` name without a known prefix is ignored; a missing `obj_N.glb` falls back to the sprite card |
| `test_build_car.py` fails `mesh: non-manifold edges  N` | **expected on every car** (N = 12 saloons, 20 the limo, 32 the Box Car) — `check_mesh` reports it, the builder does not fail on it; the verdict is **40 ok** and only that one FAILED |
| `wheel check failed (the body hangs over the tyre)` | `check_wheels()` found > 3 mm of body inside a tyre; `REG2_3D_WHEELDBG=1` prints the spots; `REG2_SKIP_WHEELCHECK=1` bypasses (do not commit a model that needed it) |
| the gate's `--slivers`/`--overlaps` jumped | read the per-material lines it prints; usually an n-gon cap, a slat, a rim < 8.5 %, or a detail on a shared plane |
| `carcheck` flags `plan` | the model's half width at the 25 stations against the sprite's: the outline changed (dense profile? `straight_side`? `fit_sprite_bounds`?) |
| `carcheck` flags `door` / `door off band` | the door panel is away from the measured doorway or the doorway is outside the cabin band (`door_art`, `shared_cabin_bands`) |
| a sprite does not load in the tools | the authoring atlas pages are missing — dump them (`REG2_3D_DUMPATLAS` → `build_atlases.py`) |
| Windows path / toolchain | see [REFERENCE-3D.md](../REFERENCE-3D.md) "Moving the checkout" and the custom build scripts (Git Bash, `pip` cmake/ninja, llvm-mingw in `build/tools`) |
| a `.glb` edit that git shows as changed after an identical rebuild | the builder is deterministic for the same Blender version; check Blender version / spec bytes; a changed timestamp is not written into the GLB |
