# 05 — Cars: the gate, the state, the open items

> Command sequence + diagnostics: [ai-car-manual/04-build-audit-playbook.md](ai-car-manual/04-build-audit-playbook.md).

## 1. The gate

Run after **every** change to a car's spec or to `build_car.py`; all of it must stay at least as good as the
baseline below.

```sh
# build (one car; the whole set: see 01-pipeline-overview.md §6)
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- \
    tools/specs/cars/car_spec_NNN.json assets/models/cars/car_NNN.glb

# the model checks
python3 tools/audit/carcheck.py --all                # whole fleet, all columns; 83 cars 0 flagged, plan mean 0.9584
python3 tools/audit/audit_car_models.py              # overhangs outside the painted shell
python3 tools/audit/audit_car_models.py --doors      # door glass against its panel (DOOR_TOP_TOL 0.006)
python3 tools/audit/audit_car_models.py --insides    # doorway probe: trim / paint / see-through cells (INSIDE_TRIM_MIN 0.95)
python3 tools/audit/audit_car_models.py --intersect  # crossing triangle pairs (must be 0)
python3 tools/audit/audit_car_models.py --overlaps   # coplanar overlapping pairs (count must not grow)
python3 tools/audit/audit_car_models.py --slivers    # needle triangles (count must not grow)
python3 tools/audit/audit_car_models.py --doubles    # coincident triangle sets (must be 0)
python3 tools/audit/audit_car_models.py --overlaps --where --only car_072   # + up to 12 hit positions per model

# the builder's own checks (one car, inside Blender; 40 ok + the one expected FAIL mesh: non-manifold N)
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py -- \
    tools/specs/cars/car_spec_013.json /tmp/t013.glb

# determinism: after a rebuilt-for-rebuilt fleet, git must show exactly the .glb files the change touched
git status --short assets/models/cars tools/specs/cars

# a look at the result (no game needed)
python3 tools/models/modelsheet.py --models assets/models/cars --out /tmp/modelsheet --only 57 --plan --doors --size 420
```

What each check is looking at (thresholds in [04](04-car-rules-and-pitfalls.md) §12):

| check | "what the model *is*" |
| --- | --- |
| `carcheck.py` | the materials the model carries (paint/trim/tyre, glass where a kind needs it), the windscreen the sprite drew (bow, split post), the plan silhouette against the sprite's own 25 stations (`plan`), the tyres against the flank (`tyre`), the door panel against the measured doorway (`door`) and the doorway against the cabin band (`door off band`) |
| `audit_car_models.py` | overhangs: parts reaching outside the painted body's own box; `--doors`: door glass outside its panel / body-glass faces in the doorway; `--insides`: rays through each open doorway (back-face culled) must hit trim; `--intersect`: triangle pairs that cross; `--overlaps`: coplanar overlapping faces; `--slivers`: needle triangles; `--doubles`: triangles built twice; `--symmetry`: mirror symmetry; `--seams`: open/overlapped edges per material; `--where`: the centroid of up to 12 hits per model |
| `test_build_car.py` | the pure helpers (`lerp`, contour mirroring, every `PLAN_UV_REGIONS` rect, sections, glass corner, band, wheel radius), the built mesh (faces, zero-area, non-manifold) and the model's mirror symmetry |

**Expected noise on `test_build_car.py`**: the `mesh: non-manifold edges N` check fails on **every** car (N = 12 on
the Wellard 001 and the Minx 013, 20 on the Sports Limousine 033, 32 on the Box Car 006 — edges shared by more than
two faces; `check_mesh` reports it without failing the build). It is the only allowed FAILED line: the verdict is
**40 ok** (the script gained `straight_side: a plain car's lift is capped` in t914, when the spec-dependent helper
checks were isolated from the loaded spec — they used to fail on any spec without the uncapped 1940s/limo rule).
The gate command, the `--where` diagnostics and the per-failure trees are in
[ai-car-manual/04-build-audit-playbook.md](ai-car-manual/04-build-audit-playbook.md).

## 2. The baseline (turn 909; all numbers re-verified unchanged at t914)

| metric | value |
| --- | --- |
| models / specs | 83 / 83 (77 unique sprites) |
| `carcheck.py` | **83 cars, 0 flagged** — plan mean **0.9582** (t994; 0.9583 at t989/990/991, 0.9584 at t983/988, 0.9575 at t980), min 0.904 (SWAT Van 52), max 0.989 (Eddy 14) |
| `audit_car_models.py` overhangs | **0/83** |
| `--doors` | clean (since t904 the panel carries its window frame, so the check compares the pane with the panel's own top/bottom line) |
| `--insides` | **0.997 trim** average over 165 doors, **4** cells body paint, **16** see-through, **149/165** doors backed by trim over 0.95 (t989; 0.994 / 14 / 28 / 131 at t983) |
| `--intersect` | **0 pairs** |
| `--overlaps` | **0** (t930 closed the last 4 on the wrecks 072-074; 7 at t927 with 026 3, 4 at t909) |
| `--slivers` | **22 700** (t998, lamp bezels; 22 664 at t995, flat roofs closed; 21 532 at t994, 8-chord tub on 78 cars; 20 613 at t991, 20 699 at t989/990, 20 736 at t988, 20 745 at t983, 21 321 at t975/t980) |
| `--doubles` | **0** |
| `test_build_car.py` | **40 ok** + the one expected `mesh: non-manifold edges N` (12 on 001 and 013, 20 on 033, 32 on 006) |
| fleet triangles / vertices | **752 815** triangles / **614 106** vertices (t998, the chrome lamp rims; 721 175 / 588 678 at t995, the closed flat roofs; 710 301 / 581 749 at t994, 8-chord tub on 78 cars; 667 109 / 552 470 at t991; 660 955 / 545 367 at t989; 678 915 / 563 659 at t988) |
| windscreen plan band | measured for synthetic (table-placed) bands too when the band's glass share ≥ 0.18 (t889): 11 cars |
| models in the sprite footprint (`fit_sprite_bounds`) | **0/83** outside (t818) |
| smoothing | `weld_body` + `set_sharp_from_angle(40°)` (t815) + `unify_paint_normals` (t833) |
| doors in 3D | `door_art` in 68 specs; 67 of 83 models rebuilt for the measured doorways (t814) |
| lid relief | three-box tub lid, one-box box, three-box roof (t853/t857) |
| 1940s front | `wing_top_section` anatomy on the pontoon/finned cars + Medicar (t831), Cop Car without fins (t831); **the whole non-pontoon three-box fleet since t991** (`build.bonnet_wings` false on 16, 45 — the two cars whose chrome lip ornament crosses the sculpted dome; the list moved into the spec in t996) |
| interior shells | tractor 63/64, tank 54 (t836); three-box cabin + tub shell behind every doorway (t904); bubble/teardrop canopy inner domes (t906); every `door_interior` shell now spans its whole doorway (the `steps` bug fixed, t904) |

Closed in t930: 072 1, 073 1, 074 2 (`car_paint`, the wrecks) — an arch-clipped twisted loft quad is cut as the
two triangles `loft_quad` draws, each clipped and mapped inside its own plane (`loft()`, `_clip_poly_to_arches`), so
the fan of one piece can no longer cross the next; the fleet `--overlaps` is 0 for the first time. Closed in t900: 047 13 and 040 2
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
   (`ws_glass_end = roof_front`, was 80 %), so the band's widest rows are glass (46 models). In t944 the *rear*
   screen got the same profile: 20 cars carry `rear_band.arc`, 12 build with the arched rear screen (7 stations,
   `plan = rear_arc(1 - t)`, `rw_taper_plan`), the pane runs the whole rake (39 models) except the bubble canopy
   and the 7 V-tail wedge cars (82 % stop — the wedge pane folds at its top on the roof edge, Benson 035), the
   `--slivers` price is +72 (18 779 → 18 851). In t958 the one-box screens run the whole rake too
   (`ws_t1 = cab_rake` in build_onebox, was 0.74; 12 models, glass top 067 0.581 -> 0.626, 085 0.618 -> 0.694);
   t961 pulled them back off the roof's lip (the ring before the first chord under `WS_ROOF_SLOPE = 1.0`, 13
   models, top-pane n.y 003 1.00 -> 0.62, 067 0.88 -> 0.16, 085 0.90 -> 0.19).
   Still open: the bubble's 0.80 and the one-box rear screen (`rw_t0` — no model changes with it; the rear panes
   come from the glass-panel builder).
2. **P7 — done in t930**: `--overlaps` 0 — the wrecks' 072 1, 073 1, 074 2 closed (the twisted arch clip, t930); the
   12 pontoon cars' wing shell (P7 c) is still open (under item 6 below).
3. **P8 — Open items in STATUS-3D.md that touch cars**:
   - **item 6** — per-car details: bonnet vents/ornaments, the trains' inset side rails, the Box Car's two wagon
     bodies with the coupling gap, the 12 pontoon cars' wing shell (a shell on the flank instead of a shaping of
     the hull; they keep the wide bonnet because `hood_catwalk` rejects them — §9 in 04);
   - **item 25** — the `CarBuilder` refactor (module-level globals; today only `BODY` is per-build);
   - **item 26/27** — cut the old plan path (`REG2_3D_CARSHEET=0`) after the sheet is accepted.
3b. **P9 / H83 — hero-grade rework of all 83 cars (planned in t974; closed 2026-12-29, not to be done)**: the five hero references (051, 070, 004,
   063, 068) are measured in [13-hero-car-pipeline.md](13-hero-car-pipeline.md): generator steps G1–G9 (curvature
   by cage, inset glass, fender solids + arch cut, interior kit, wheels v2, front-end vocabulary, trim/seams,
   emblems without 3D text, per-sprite details), then family batches B1–B5, with the per-type triangle budget
   (§5.2 there). This is the umbrella over items 6, R1, R2, R3 and G-steps in CARS-PLAN.md P9. **G5 wheels v2 done
   in t980** (all 83 rebuilt, 054 Tank unchanged; 14/16 sides, rounded shoulder, rim hole, lip, dish, 5 spokes,
   chrome centre cap, trim backing; fleet 596 814 → 674 294 tri; audits clean); **t983** rebuilt all 83 again with
   the audit rules (fleet 660 955 tri, plan 0.9583 at t989); next: G4 interior kit, G2 inset glass, G1 curvature by
   cage.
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
11. **The two Gemini audits of t983 — what stayed open** (the adopted rules are in
    [04](04-car-rules-and-pitfalls.md) §15, the rejected ones in §14): the loft's `y_bottom` raise before the arch
    cut (D1-1.1), the DENSE_OUTLINE envelope (D1-1.2) and a PCHIP profile (D1-1.3), the pontoon fenders/skirts, the
    V-waterfall grille, bullet headlamps, the fastback tail height (D1-2.2–2.5), the V windscreen (D1-3.1), the
    glass offset 2.2 mm + trim ring (D1-3.4), the welded grid for the faceted details and loft cap quad strips
    (D1-4 remainder, the 17 glass shares are a measured rule), the livery multi-remap (S1), `MAX_SCREEN_SLOPE` (S9)
    and the Z-Type checks (S10).

## 4. Do not touch without a new measurement

(from the plan's t827 note and later turns)

- more `parts.details` blobs beyond the current 1–2 a car — they are reflections (chrome cutting paint);
- mirrors straight from `parts.mirrors` 1:1 — the widths up to 1.0 are bands and `z` falls in the screen wedge;
- `hood_catwalk` thresholds on the 12 two-colour bonnets (t871);
- the `fit` compression / `keep_z` / soft zones (t833/t840/t867 — all measured and rolled back);
- bumper end shrinking depth (t874);
- rotating the `roof` uv role onto the bonnet of medicar/police (t831);
- the `DENSE_OUTLINE` kinds list without re-running `--intersect` and `--overlaps` on the affected cars.
- the audit's S2 lamp/detail rules, the S7 wheel pair consensus and the S8 `windscreen_bow` rewrite (all measured
  and reverted in t983, see [04](04-car-rules-and-pitfalls.md) §14).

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
