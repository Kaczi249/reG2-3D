# 05 — Cars: the gate, the state, the open items

## 1. The gate

Run after **every** change to a car's spec or to `build_car.py`; all of it must stay at least as good as the
baseline below.

```sh
# build (one car; the whole set: see 01-pipeline-overview.md §6)
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- \
    assets/specs/cars/car_spec_NNN.json assets/models/cars/car_NNN.glb

# the model checks
python3 tools/audit/carcheck.py                      # whole fleet, one line per car, only flags; --all = all columns; --only 47,37; --json out.json
python3 tools/audit/audit_car_models.py              # overhangs outside the painted shell
python3 tools/audit/audit_car_models.py --doors      # door glass against its panel
python3 tools/audit/audit_car_models.py --intersect  # crossing triangle pairs (must be 0)
python3 tools/audit/audit_car_models.py --overlaps   # coplanar overlapping pairs (count must not grow)
python3 tools/audit/audit_car_models.py --slivers    # needle triangles (count must not grow)
python3 tools/audit/audit_car_models.py --doubles    # coincident triangle sets (must be 0)

# the builder's own checks (one car, inside Blender)
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py -- \
    assets/specs/cars/car_spec_013.json

# a look at the result (no game needed)
python3 tools/models/modelsheet.py --models assets/models --out /tmp/modelsheet --only car_057 --plan --doors --size 420
```

What each check is looking at (thresholds in [04](04-car-rules-and-pitfalls.md) §12):

| check | "what the model *is*" |
| --- | --- |
| `carcheck.py` | the materials the model carries (paint/trim/tyre, glass where a kind needs it), the windscreen the sprite drew (bow, split post), the plan silhouette against the sprite's own 25 stations (`plan`), the tyres against the flank (`tyre`), the door panel against the measured doorway (`door`) and the doorway against the cabin band (`door off band`) |
| `audit_car_models.py` | overhangs: parts reaching outside the painted body's own box; `--doors`: door glass outside its panel / body-glass faces in the doorway; `--intersect`: triangle pairs that cross; `--overlaps`: coplanar overlapping faces; `--slivers`: needle triangles; `--doubles`: triangles built twice; `--symmetry`: mirror symmetry; `--seams`: open/overlapped edges per material |
| `test_build_car.py` | the pure helpers (`lerp`, contour mirroring, every `PLAN_UV_REGIONS` rect, sections, glass corner, band, wheel radius), the built mesh (faces, zero-area, non-manifold) and the model's mirror symmetry |

**Expected noise on the default `test_build_car.py` run**: it builds the Wellard (`car_spec_001.json`), which has a
**pre-existing `non-manifold 12`** (since before t831) — that one check fails and the process exits 1; the other 39
checks pass. Pass a clean spec (`car_spec_013.json`) for a green run.

## 2. The baseline (turn 906)

| metric | value |
| --- | --- |
| models / specs | 83 / 83 (77 unique sprites) |
| `carcheck.py` | **83 cars, 0 flagged** — plan mean **0.9574**, min 0.9048 (SWAT Van 52), max 0.9887 (Eddy 14) |
| `audit_car_models.py` overhangs | **0/83** |
| `--doors` | clean (since t904 the panel carries its window frame, so the check compares the pane with the panel's own top/bottom line) |
| `--insides` | **0.820 trim** average over 165 doors (rear leaves skipped), 1 239 cells body paint, 157 see-through, 25/165 doors at >= 0.95 trim (t906; 0.810 / 237 at t904) |
| `--intersect` | **0 pairs** |
| `--overlaps` | **7 pairs** (072 1, 073 1, 074 2 + **026 3** from t904; 4 at t902, 19 at t900, 45 at t888) |
| `--slivers` | **21 859** (21 821 at t904, 20 207 at t902, 20 055 at t900; +1 614 from the t904 interior shells, +38 from the t906 canopy domes) |
| `--doubles` | **0** |
| `test_build_car.py` | 39 ok + pre-existing non-manifold 12 on car_001 |
| fleet triangles / vertices | **592 526 / 490 876** (t906; 590 502 / 489 661 at t904; 573 066 / 473 188 at t902) |
| windscreen plan band | measured for synthetic (table-placed) bands too when the band's glass share ≥ 0.18 (t889): 11 cars |
| models in the sprite footprint (`fit_sprite_bounds`) | **0/83** outside (t818) |
| smoothing | `weld_body` + `set_sharp_from_angle(40°)` (t815) + `unify_paint_normals` (t833) |
| doors in 3D | `door_art` in 68 specs; 67 of 83 models rebuilt for the measured doorways (t814) |
| lid relief | three-box tub lid, one-box box, three-box roof (t853/t857) |
| 1940s front | `wing_top_section` anatomy on the pontoon/finned cars + Medicar (t831), Cop Car without fins (t831) |
| interior shells | tractor 63/64, tank 54 (t836); three-box cabin + tub shell behind every doorway (t904); bubble/teardrop canopy inner domes (t906); every `door_interior` shell now spans its whole doorway (the `steps` bug fixed, t904) |

Remaining 4 overlaps (t900): 072 1, 073 1, 074 2 (`car_paint`, the wrecks). Closed in t900: 047 13 and 040 2
(`car_glass`) — the measured screen arc reshaped the cabin's front rings and the pane's own corner cells no longer
fold. Closed in t897: 017 17 (the arch lip clamped to `ARCH_LIP_MIN_PROUD` 0.6 mm before `fit` compresses x by
0.41 → 0.25 mm proud of the paint; now 1.2 mm → 0.49 mm), 041/069 3+3 (the pickup tailgate lip 1 mm into the gate's
top band), 052 3 (the van roof skin flush with the loft roof at the panel's outer columns). Closed in t888: 066
(Transporter rail on the deck, hitch-frame foot), 054 (Tank road wheels), 067/068/059 (the door interior's floor vs
the arch lip).

Door statistics (from `docs-3d/DOORS-2D.md`, t807): 172 doors — 83 right, 84 left, 5 on the rear face; 170 with
opening frames; 15 cars with 0 doors, 47 with 2, 6 with 3, 15 with 4; kinds: swing 138 (front 136, rear 2 <n>
Karma Bus 86 d2/d3), lift 10 (1, 35, 36, 83), slide 15 (3, 11, 59, 60, 67, 68), rear-swing 4 (4, 7, 34, 52),
ramp 1 (3), hatch 2 (54), none 2 (42 d2/d3 — no art).

## 3. Open items (the car thread's own plan, [CARS-PLAN.md](../CARS-PLAN.md) §Plan)

Ordered by value; the detailed text (with the numbers) is in the plan.

1. **P6 — the windscreen arc — done in t900, the screen fills the rake in t902.** The plan band is measured for a
   table-placed band too (share ≥ 0.18 + `coherent`), the pane's `arc` profile (six shares, cumulative max) reshapes
   the three-box cabin's front rings and the pane itself: 33 cars carry an arc (32 built — the train cab is
   excluded), the Panto, Sports Limousine and Taxi from a synthetic band. In t902 the pane runs the **whole rake**
   (`ws_glass_end = roof_front`, was 80 %), so the band's widest rows are glass (46 models). Still open: the same
   arc for the *rear* screen (`rear_band` has no profile; `rw_glass_start` stays 0.82) and the onebox/cabbox screens
   (`ws_t1 = 0.74` of the rake in build_onebox; the bubble keeps 0.80).
2. **P7 — the rest of the coplanar overlaps** (4 pairs listed above): 072 1, 073 1, 074 2 (the wrecks).
3. **P8 — Open items in STATUS-3D.md that touch cars**:
   - **item 6** — per-car details: bonnet vents/ornaments, the trains' inset side rails, the Box Car's two wagon
     bodies with the coupling gap, the 12 pontoon cars' wing shell (a shell on the flank instead of a shaping of
     the hull; they keep the wide bonnet because `hood_catwalk` rejects them — §9 in 04);
   - **item 25** — the `CarBuilder` refactor (module-level globals; today only `BODY` is per-build);
   - **item 26/27** — cut the old plan path (`REG2_3D_CARSHEET=0`) after the sheet is accepted.
4. **R1** — rounded loft end caps (needs the end details seated on the dome first — 04 §14).
5. **R2** — tub + greenhouse as one multi-zone loft (today two lofts with T-junctions at the A/C pillars).
6. **R3** — glass and door seams inset (1.5 mm inward instead of +2.2 mm / +3.0 mm out), box bevels, fins as a
   section swelling instead of `tri/quad` — the big one from the external reviews, not started.
7. **R4 (second half)** — adaptive sampling by curvature instead of RDP (`simplify_profile`); the sub-pixel part is
   done (t860).
8. **R6** — `fit_sprite_bounds` without the post-deformation: seat the end details on the sprite's width at their
   rows (bumpers, lamps, plates, chrome), then `keep_z = 1.0`.
9. **R8** — `nose_warp_z` (fenders set back in z) — `loft(warp_z=…)` must stop disabling the arch cuts first.
10. Outside the car thread (other sessions): item 41 (Vulkan-only `shot`), 38 (particles), 35, 36, 40, 31 a/d, 11
    (ped skeleton bones), 15, 18, 22.

## 4. Do not touch without a new measurement

(from the plan's t827 note and later turns)

- more `parts.details` blobs beyond the current 1–2 a car — they are reflections (chrome cutting paint);
- mirrors straight from `parts.mirrors` 1:1 — the widths up to 1.0 are bands and `z` falls in the screen wedge;
- `hood_catwalk` thresholds on the 12 two-colour bonnets (t871);
- the `fit` compression / `keep_z` / soft zones (t833/t840/t867 — all measured and rolled back);
- bumper end shrinking depth (t874);
- rotating the `roof` uv role onto the bonnet of medicar/police (t831);
- the `DENSE_OUTLINE` kinds list without re-running `--intersect` and `--overlaps` on the affected cars.

## 5. The definition of done for a car turn

1. The change is in the measurement/spec or in `build_car.py` (not a one-off edit of a `.glb`).
2. The affected models are rebuilt; `git status` shows exactly the `.glb`s that changed (a rebuild of all 83 must
   leave 82 files byte-identical — compare `sha1sum` or git).
3. The gate is re-run whole (carcheck + audit_car_models all modes + `test_build_car.py`) and the numbers compared
   with the baseline: no new flag, `--intersect` must stay 0, `--overlaps` / `--slivers` / plan IoU may not get worse
   without a stated reason.
4. The fleet numbers (triangles, vertices) are recorded.
5. The turn is written to the journal ([STATUS-3D.md](../STATUS-3D.md), the compact header block) with the measured
   before/after numbers, the rejected alternatives, and what is left; the car plan in [CARS-PLAN.md](../CARS-PLAN.md)
   is updated when it changes; the change is committed and pushed.
6. A fresh look at the model(s): `modelsheet.py --plan --doors` (+ tex views), optionally a hidden run on the test
   stand (`REG2_3D_TESTMODEL=1 REG2_3D_TESTCAR=NN REG2_3D_TESTSKIN=…`, see [10](10-running-debugging.md)).
