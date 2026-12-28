# AI car manual — 04: build & audit playbook

> **Historical.** This describes the Blender car builder `build_car.py`, removed on 2026-12-27. The cars are built by
> `tools/models/carsmith`: see [14-carsmith.md](../14-carsmith.md).

The order of operations for any change to a car model. Everything here is a command you run from the repo root
(`/mnt/Storage/Games/GTA 2/reG2-3D` on Linux, `D:\Games\GTA 2\reG2-3D` in Git Bash on Windows); `blender` is on
`PATH` (5.3.x).

## 0. What a car is addressed by

- **car number** = `car` in the spec and the number in the file names: `tools/specs/cars/car_spec_<NNN>.json` →
  `assets/models/cars/car_<NNN>.glb`. The two always agree (verified over the 83 specs, 0 mismatches).
- The audit tools name a model `car_<NNN>.glb`; `--only` takes a **comma-separated list of prefixes**
  (`--only car_013` or `--only car_01` matches 010–019).
- Spec fields used constantly (file `01-spec-and-profiles.md`): `car`, `name`, `type`, `sprite`, `size_px`, `art_px`,
  `cells_per_px`, `table`, `row_half_widths_px`, `wheels`, `lamp_front/lamp_rear/lamp_px`, `glass`, `doors`,
  `door_px`, `door_art`, `parts`, `rim`, `profile`, `sections`, `shape.body`.
- Specs are generated: `tools/cars/cars.py --atlases … --cars tools/specs/cars/cars.json --dump-spec
  tools/specs/cars` (optionally `--only 0,15`), which re-measures the sprite and **overwrites the whole spec
  file**. A hand edit to a spec survives only until the next dump — if the number is measured, fix the measuring
  tool (`tools/cars/`), not the JSON. `--refresh-doors <folder>` rewrites just `door_art` from `doors.json`.
  `tools/models/build_models.py` rebuilds **everything including the specs** — do not use it as a car build loop.

## 1. Build one car

```bash
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- \
    tools/specs/cars/car_spec_013.json assets/models/cars/car_013.glb
```

- `--factory-startup` is required (the add-ons would change the exporter); `--python-exit-code 1` is required
  because Blender exits 0 after a Python traceback otherwise.
- The last line is the summary the whole turn will quote:

```
built tools/specs/cars/car_spec_013.json (compact/convertible, Minx) -> assets/models/cars/car_013.glb (5269 faces, 3935 verts, zero-area 0, boundary 1033, non-manifold 12, welded 1469, unified 504, fit 0.7143 0.5249)
```

| field | meaning |
| --- | --- |
| `faces`, `verts` | the mesh before export; compare with the previous build — the delta is your triangle budget |
| `zero-area` | must be 0 (`add_face` drops them) |
| `boundary` | open edges — normal (glass panes, open shells) |
| `non-manifold` | edges with > 2 faces; **12–32 on every model**, reported, not a failure (03 §9) |
| `welded` | vertices merged by `weld_body` (per material) |
| `unified` | paint loops given one normal by `unify_paint_normals` |
| `fit sx sy` | the `fit_sprite_bounds` scale factors (`kk`) for the x and the z axes; **0.41–0.56 at the ends** — the detail-step rule in 03 §3 uses it |

- A wheel inside a body part aborts the build (`check_wheels`, 3 mm). Debug with `REG2_3D_WHEELDBG=1`; never commit
  with `REG2_SKIP_WHEELCHECK=1`.
- `REG2_BUILD_STATS=1` prints per-stage timings. `REG2_BUILD_SKIP=lamps,wipers,…` drops a detail builder for an A/B
  isolation (complete token list: 02 §7).

## 2. Build the fleet

```bash
python3 - <<'EOF'
import glob, os, subprocess
specs = sorted(glob.glob('tools/specs/cars/car_spec_*.json'))
cmd = ['blender','-b','--factory-startup','--python-exit-code','1','--python',
       'tools/models/blender/build_car.py','--', None, None]
def one(sp):
    n = os.path.basename(sp)[len('car_spec_'):-len('.json')]
    c = list(cmd); c[8], c[9] = sp, 'assets/models/cars/car_%s.glb' % n
    r = subprocess.run(c, capture_output=True, text=True)
    line = [l for l in r.stdout.splitlines() if l.startswith('built ')]
    return r.returncode, (line[-1] if line else r.stderr[-300:])
from concurrent.futures import ThreadPoolExecutor
with ThreadPoolExecutor(max_workers=os.cpu_count()) as ex:
    for rc, out in ex.map(one, specs):
        if rc: print("FAILED", out)
EOF
```

- All 83 build in ~1–2 minutes with cores. Never call `build_models.py` for a car turn (it re-measures the specs).
- Sum the tris afterwards (see §5) and compare with the fleet budget **545 902 tri / 465 446 vert**.

## 3. Determinism check

`git status --short assets/models/cars tools/specs/cars` must be **empty** after a fleet rebuild when you changed no
builder code (and must list exactly the cars a builder change touched). A `.glb` that changes without a code change
is a non-deterministic build (set order, `hash`, time) — find it before committing.

## 4. The gate sequence (run all of it every turn, after the build)

```bash
python3 tools/audit/carcheck.py --all                       # 83 cars, 0 flagged; plan mean 0.9583 (min 0.9040, max 0.9890)
python3 tools/audit/audit_car_models.py --intersect         # 0 pairs
python3 tools/audit/audit_car_models.py --overlaps          # 0
python3 tools/audit/audit_car_models.py --slivers           # 20 699
python3 tools/audit/audit_car_models.py --doubles           # 0
python3 tools/audit/audit_car_models.py --doors             # clean (no lines)
python3 tools/audit/audit_car_models.py --insides           # 0.997 trim, 4 paint cells, 16 see-through, 149/165 doors >= 0.95
python3 tools/audit/audit_car_models.py                     # default: overhang report (SIDE .030 END .060 TOP .230 BOTTOM .120)
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py -- \
    tools/specs/cars/car_spec_013.json /tmp/t013.glb        # 40 ok + the 1 expected FAIL (non-manifold)
```

Optional, when the turn touches outline density, seams, symmetry or lights:

```bash
python3 tools/audit/audit_car_models.py --seams
python3 tools/audit/audit_car_models.py --symmetry
python3 tools/audit/audit_car_models.py --overlaps --overlap-tol 0.0005
python3 tools/audit/audit_car_models.py --only car_013,car_072 --slivers
```

`test_build_car.py` with no `--` argument uses the default spec (Wellard 001, `pontoon_40s`); the helper checks read
the loaded spec, so a check that depends on the spec (the straight-flank rule) is only meaningful with its own
globals — it is isolated in the script now, but expect the spec-dependent numbers in the output to move between
specs. Its one FAIL (`mesh: non-manifold edges <N>`) is expected on every car: the verdict is **40 ok**.

The gate verdict is a **delta**: compare every number with the baseline above; a turn that changes one must state the
new value in the journal and why it moved (e.g. `--slivers 18 497 → 18 501`, `fleet 545 902 → 546 102 tri`).

## 5. Inventory (the numbers the docs quote)

```bash
python3 - <<'EOF'
import json, struct, glob
def tris(path):
    data = open(path, 'rb').read(); off = 12; g = None
    while off + 8 <= len(data):
        l, k = struct.unpack('<II', data[off:off+8])
        if k == 0x4E4F534A: g = json.loads(data[off+8:off+8+l]); break
        off += 8 + l
    n = 0
    for m in g.get('meshes', []):
        for p in m.get('primitives', []):
            n += int(g['accessors'][p['indices']]['count']) // 3 if 'indices' in p else \
                 int(g['accessors'][p['attributes']['POSITION']]['count']) // 3
    return n
tot = n = 0
for grp in ('cars', 'peds', 'weapons', 'objects', 'vegetation'):
    fs = glob.glob('assets/models/%s/*.glb' % grp); s = sum(tris(f) for f in fs)
    print('%-11s %3d models %8d tris' % (grp, len(fs), s)); tot += s; n += len(fs)
print('total       %3d models %8d tris' % (n, tot))
EOF
```

Last measured (t914): cars 83 / 545 902; peds 3 / 150 387; weapons 11 / 14 920; objects 46 / 29 976;
vegetation 5 / 4 498; **total 148 models / 745 683 tris**.

## 6. `--where` — from a count to a coordinate

`--where` works with `--slivers`, `--doubles`, `--overlaps` and `--intersect`: every model's report line is followed
by up to 12 lines `    <material or pair>  (±x ±y ±z)` in **model axes** (x lateral, y up, z along; front is −z):

```
$ python3 tools/audit/audit_car_models.py --overlaps --where
car_072.glb  car_paint 1
    car_paint          (+0.269 +0.204 +0.255)
car_073.glb  car_paint 1
    car_paint          (+0.268 +0.150 -0.119)
car_074.glb  car_paint 2
    car_paint          (+0.172 +0.114 -0.118)
    car_paint          (-0.173 +0.116 -0.122)
fleet: 4 overlapping coplanar face pairs
$ python3 tools/audit/audit_car_models.py --slivers --where --only car_013
car_013.glb  car_paint 122, car_trim 50, car_glass 35
    car_paint          (+0.201 +0.122 -0.307)
    car_paint          (+0.199 +0.132 -0.285)
    ...  (12 lines per model)
```

Use it to localise the offending part, then read that part's builder call (`add_flank_plate`, `add_arch_lips`,
`arch_liner`, …) and move it off its host by the rule in 03 §3. Without `--where` the output of the audit is
byte-identical to the previous version.

## 7. Diagnostic trees

**`--intersect` > 0** (a sheet crosses another). `--where` the pair → both materials named → locate the geometry:
- `car_paint`/`car_trim` at a flank z inside the cabin → a detail or a lip placed from `half_width_at` instead of the
  loft's ring stations (03 §1: `loft_surface_half`, `tub_edge_half`).
- `car_paint`/`car_glass*` → pane offset lost on the chords, or a screen pane wider than `lid_edge`.
- `car_tyre`/anything → the part enters the wheel; `check_wheels` aborts at 3 mm before this gate.

**`--overlaps` > baseline** (coplanar faces): `--where` gives the centroid → on that part check
- is the detail's `proud` ≥ 0.0003 / `fit kk` near the ends (`fit` in the build line)? (03 §3)
- do two independent details share a plane (they each took their own constant offset off the same host)? Give one a
  different step (t884: handles, belt strip and seam each got its own 1 mm step).
- is a panel lying inside its host's plane (`add_deck_plate` `raise_top=0.016`, `add_roof_pad` height).

**`--slivers` growth**: slivers come from a rounded section landing almost on a straight one or from a detail
sampled densely along a chord (area / longest² < 0.02). `--where` shows which material; look for a loop that
generated rows without merging duplicates (`thin_shares`, `loft` steps) or a plate whose z samples include the
neighbouring ring z.

**`--doubles` > 0**: two identical triangles — a part built twice (a detail called both in the builder and in
`add_measured_details`), or a mirrored contour that coincides at x = 0 (`add_contour_part_sym`, `ornament_intervals`).

**`--doors` reports a door**: the pane's top line vs the panel's own top line (`DOOR_TOP_TOL 0.006`) — the door
window band or `BODY.belt_line`/`window_top` moved. Compare `carcheck.py`'s `door`/`door band` columns for the car.

**`--insides` trim drops / see-through rises**: the doorway interior shell (03 §6). Check the shell is closed on its
own doorway span (the `steps = len(zs) - 1` trap), `bottom_at` clears the floor, the new interior doesn't reuse
`arch_circles` of a different generation; for a bubble/teardrop car check the `loft_dome` shell's `_cap_inset`.
Use `--insides --only car_0NN` to see the per-door lines.

**`carcheck.py` flags a car**: read the columns — `plan` (IoU vs sprite; outline density, `straight_side`,
`END_TAPER`), `door`/`door band` (doorway from `door_art`/`table`; span tolerance 0.030, front 0.050, rear 0.025),
`bow`/`bow sprite` (windscreen band vs the art; `BOW_FLAT 0.004`), `post`/`postS` (split post gap ≥ 0.008),
`tyre` (proud ≤ 0.020), `materials` (a required material missing: `car_paint`, `car_trim`, `car_tyre`).

**`test_build_car.py` fails** (other than the expected non-manifold):
- a **helper** check: the helper's contract changed or the spec-dependent global it reads is off;
- `built mesh: faces built` / `glb written`: the builder raised after `check_mesh` (export problem);
- `model: mirror-symmetric within 3%` — a detail was added on one side only (use the `_sym` variants or loop
  `for side in (1, -1)`);
- `body state: …` — a `BODY` field was not reset/set (`BodyState.reset()` must clear every field; 02 §4).

**The build aborts in `check_wheels`**: a body part is inside a tyre. `REG2_3D_WHEELDBG=1` prints the spots; the
part's `wheel_flank(z, y)` keeps the wall outboard of the tyre, `arch_low_at` lifts the sill inside an arch, the
arch liner's faces are marked `well_layer` and skipped.

## 8. Visual check (before judging geometry by numbers alone)

```bash
python3 tools/models/modelsheet.py --models assets/models/cars --out /tmp/sheets --only 13 --plan --doors
```

- `views_car_013.png` — eight yaw angles plus top, bottom, front, side, with the numbers; look for holes,
  z-fighting, floating parts. `views_car_013_tex.png` paints the game's sprite on the model (the plan projection the
  renderer uses) — the truest picture of what the user will see.
- `plan_car_013.png` — the model's outline over the sprite's: the flank should sit inside the art's silhouette, the
  lens/plate dots on their art.
- `views_car_013_doors.png` — doors swung open: the doorway must be dark trim, not a see-through hole.
  `--hide <material parts>` drops materials (e.g. `--hide glass`) for an interior view.
- `--cars` + `--atlases` adds the sprite comparison (the plan IoU column); `--size` sets the view size; `--no-sheets`
  analysis only. Plain `python3` (numpy + PIL), no Blender, no window. Car numbers in `--only` are bare numbers
  (`--only 13,72`), not `car_013`.

## 9. Turning a fix into a turn

1. Rebuild the affected cars, run the full gate (§4) and the inventory (§5).
2. Journal in `docs-3d/STATUS-3D.md`: a `## Turn <N> — <title>` block at the very end with
   `- **Date:**`, `- **Area:**`, `- **Files:**`, `- **Verified:**` (every gate number, before → after), then
   `**Problem.**` / `**Fix.**` / `**Measured.**`; run `python3 tools/repo/status_log.py --index` (and `--rotate`
   above ~4 000 lines). Update the Open items block at the top when an item closes or opens.
3. Docs: `docs-3d/REFERENCE-3D.md` for every new `REG2_3D_*` switch or changed player-visible behaviour;
   `docs-3d/CARS-PLAN.md` for the car workstream's plan; this KB (`docs-3d/models-kb/`) when a contract, a threshold,
   a gate baseline or a diagnostic changes.
4. Commit `t<N>: <what changed>` with the trailer `Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>`,
   then `git push origin main`, then `python3 tools/repo/upstream_report.py --check`.
