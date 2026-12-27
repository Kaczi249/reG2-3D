# 11 — The external reviews (10 PDF documents)

> **Background only — not instructions.** These are external AI review documents of older snapshots of the
> scripts. Read them for context on *why* a rule exists; the operative rules are in
> [04-car-rules-and-pitfalls.md](04-car-rules-and-pitfalls.md) and [ai-car-manual/](ai-car-manual/00-contracts-and-axes.md).

`/mnt/Storage/Downloads/model-docs/1.pdf … 10.pdf` are Firefox "print to PDF" exports of Gemini conversations from
25 Dec 2026 (the user asked for reviews of the model scripts and pasted the answers into sessions). They are the
"recenzje" mentioned in the turn journal. This file is the distilled index: what each document is, its top findings
and **what became of them** in today's code.

How to get the text again:

```sh
pdftotext -layout /mnt/Storage/Downloads/model-docs/8.pdf /tmp/8.txt     # the PDFs are text, no OCR needed
```

**Caveat**: every PDF reviews an **older snapshot** of the scripts; names and line numbers in them are stale
(e.g. `04_build_weapon.py` is today's `tools/models/blender/build_weapon.py`; `01_build_car_1_geometry.py` etc. are
the four-way split of `build_car.py` made for the review; `doors.py` is now `spritescan.py doors`). Where a PDF
proposes a code patch, treat it as a proposal: the current code is what the gate measures.

## Summary

| # | title (chat link slug) | reviewed | verdict in one line |
| --- | --- | --- | --- |
| 1 | Ulepszenie grafiki auta | a car render → "make a Blender script with all these details" | an early hand-authored look script; superseded by the measured pipeline, ideas on curved surfaces and PBR values |
| 2 | Projekt pojazdu GTA 2 | blockout of a car from sections, dimensions relative to the sprite | blockout language superseded; the key lesson (stay with the sprite's style, not a "new render") is a rule of the project |
| 3 | Recenzja skryptów Pythona | 9 measurement scripts + `build_car.py` | conventions/contracts adopted, bugs long fixed, some cleanup still worth it |
| 4 | Optymalizacja modeli aut | intersecting polygons, wavy sides, glass generation | partly adopted; glass-from-contour and spline profiles not (yet) |
| 5 | Optymalizacja modeli 3D (peds) | `pedpose.py`, `peds.py`, `build_ped.py` | many ped improvements landed in t740–t885; morph targets / shared atlas not |
| 6 | Optymalizacja modeli aut (2) | mesh budget, glass, roof profile, 40s details from the poster | budget ideas partly; 3-solid front not, the `wing_top_section` route was |
| 7 | …jakość modeli i animacji (peds) | ped pipeline deep review + a 2D→3D animation converter | the **geometry/face/hair/PBR** points landed; the animation-clip approach did **not** (renderer keeps procedural poses) |
| 8 | Optymalizacja geometrii pojazdów | 5 answers: 40s-50s geometry, BMesh audit, analyzer, ped/weapons/props, Cop Car screen | the R1–R10 list; most landed in t831–t884 |
| 9 | Broń i pickupy | weapons in hand vs street pickups, per-weapon bugs, powerups, C++ hooks | largely implemented in t738–t832 |
| 10 | Analiza skryptów GTA 2 | holistic car review, `pontoon_front_section`, Cop Car / Medicar | anatomy adopted in t831; several proposals still open (R1–R3, R8) |
| 11 | the pasted "full architectural & geometric audit" (t983) | `build_car.py`, `spritescan.py`, `carparts.py`, `cars.py`, `spriteanalysis.py`, `vehicle_types.py` | defects D1-1.1…6 and optimisations §4: the glass bevels, the B-pillar margin, the clipped-piece fans, the roof livery and the in-scene wrapper landed; the loft/`fit`/pontoon/grille/lamp geometry items stayed open |
| 12 | the pasted "10 systemic measurement rules" S1–S10 (t983) | the measurement scripts | S3 (anatomy), S5 (shadow floor), S6 (masked relief), S7 (`art_rect`/door detail at `ALPHA_SOLID`) and S4 (arch split) landed; S1, S9, S10 open; S2, S7-wheels and S8 measured and reverted |

## 1.pdf — "Ulepszenie grafiki auta"

**What it is.** The earliest attempt (before the measured pipeline): renders of a green hypercar-like GTA2 car →
the user asks for a bpy script that models it, then "rozwiń" (more parts: vents, lights, diffuser, wheels), then
"podrasuj pod krzywe i wypukłości". Three long procedural `bpy`/`bmesh` scripts:

- a blockout of body parts as separate objects/materials with PBR values (`create_retro_mat`: metallic/roughness per
  material), then versions with `body_surface_z(x, y)` so stripes/canopy/stripes **conform to the body surface**
  instead of floating, `build_sculpted_body` (arch boost, waist, hood bulge, BEVEL modifier), curved fins,
  wheels with brake calipers;
- principled BSDF colour values (green lacquer, stripe, carbon, LED, exhaust, tire rubber, rim metal).

**Status.** Superseded by the measured pipeline (t43+: sprites → spec → builder). The reusable ideas that did land in
spirit: **parts as named materials**, **details conform to the body surface** (`BODY.deck_top_at`, `roof_surface`,
`deck_surface_x`), and **material-specific roughness/metallic** (ped `MATERIAL_PBR`, weapon `ROUGHNESS`/`METALLIC`,
pickup tables). The hand-authored car itself is not in the repo.

## 2.pdf — "Projekt pojazdu GTA 2"

**What it is.** A "visualise the GTA2 car in 2D and 3D keeping the original style + a section diagram" ask and a
script from cubes scaled to the sprite's proportions (chassis, hood, cabin, wheels…), then a complaint: "nie podoba mi
się nowy render, za bardzo odeszliśmy od oryginalnego stylu sprite".

**Status.** The cube blockout is gone. The lesson is in every rule of [04](04-car-rules-and-pitfalls.md): **the
sprite is the reference**; a visually "better" model that leaves the sprite's silhouette/style is a regression
(`plan_iou`, `fit_sprite_bounds`).

## 3.pdf — "Recenzja skryptów Pythona"

**What it is.** A review of the 9 measurement scripts (`atlas_sheet`, `car_anatomy`, `carparts`, `cars`, `doors`,
`sprite_study`, `spritemap`, `spriterim`, `spritescan`, `spritesections`) and `build_car.py` (~1400 lines then).

**Findings and status.**

| finding | status |
| --- | --- |
| **one coordinate convention** (row 0 = front everywhere; `doors.py` assumed row 0 = rear; units of `lamp["x"]` px vs cells) | adopted as a contract; `spritescan` flips once, row 0 = front (see [02](02-cars-pipeline-and-spec.md) §1) |
| `cars.py` shadowed `name`; dead `return None`/`return radius`; `doors.py` length log bug; `spritesections` `measured is None` | long fixed / superseded (cars.py has `validate_spec`-style guards, the build validates the spec; `doors.py` became `spritescan.py doors`) |
| `spritescan` dead `body_mask` double assignment; double k-means (random then deterministic) | superseded — body mask / palette logic was rewritten; the deterministic `_kmeans_quantile` is what is used |
| `with open(...)` everywhere; duplicate helpers (`_kmeans_quantile`, `paint_base`) | still a general hygiene rule; some duplication remains |
| split `build_car.py` (monolith) | four-way split was made **for the review only**; the committed builder is still one file (12 502 lines as of t914; item 25 `CarBuilder` refactor open) |
| variable shadowing (`rise`, `tail_z`, `width`, `cargo_arches` dead branch), `ZeroDivision` guards, ordering of `add_contour_part` before `_sym` | fixed / rebuilt many times since |
| golden tests for `car_spec` / `manifest` / `plan_iou` | `test_build_car.py` is the committed test (helpers + one built model) |

## 4.pdf — "Optymalizacja modeli aut"

**What it is.** A performance/quality pass: intersecting and redundant polygons (glass panes as stickers with offsets,
wheels as double closed cylinders, box details pushed into walls), wavy sides (station quantisation, `straight_side`,
`barrel`+`bulge`+`TUB_CROWN`), glass generation, plus "od siebie" (caching the analysis, faster components, degenerate
triangles, validation).

**Status.**

- Adopted: the deterministic analysis, the glass corner logic, the "glass/channel separate from paint" idea (the
  plan UVs / sheet); the note that `PROFILE_TOLERANCE` should scale with `cell_x` did not (still 0.0025; the dense
  profile by rows and the alpha sub-pixel replaced it).
- Not adopted: `scipy.ndimage` (stdlib/numpy only), Catmull-Rom/spline profile replacing RDP (R4 second half still
  open), "glass from the cabin contour" (the panes are still separate sheets, R3 open), separate wheel nodes
  (wheels stay in the one mesh, materials `car_tyre`/`car_rim`).
- Fixed in the meantime: `merge_tiny` loops, cache of analysis, winding normalised in the loft (the `outward`
  test is in every `add_face`), `validate_spec` on the builder side.

## 5.pdf — "Optymalizacja modeli 3D" (peds)

**What it is.** A review of `pedpose.py`, `peds.py`, `build_ped.py`: all variants in one mesh, rigid 1.0 weights,
flat PBR 0.75, box micro-details, no UVs, weak faces; and a plan for better faces/hair/weights.

**Status (see [06-peds.md](06-peds.md)).**

- Adopted in the following turns: blended weights across joints (`chain_weights`), 8 face shapes (`blend_face`,
  t764) — but not morph targets; per-face beards (t796); better hair (caps + `hair_flow` locks, 10 cuts, t740/t764/
  t885); boot loft + sole weights (t740); hands with four fingers and knuckles (t784); PBR parameters per material
  (`MATERIAL_PBR`); ear fold, lash line, eye depth (t762); welded mesh (t717); UV per vertex; hand-vs-game-space
  normals fix; 4-bone limit; watch position; armature scaling with `height_scale`.
- Not adopted / still open: variants as separate primitives (they stay one mesh filtered by material names — that is
  the renderer's design), a shared UV atlas or vertex `slot_id`, vectorised skinning in `pedpose.py`, morph
  targets, `cap=False` pruning (largely done in places).

## 6.pdf — "Optymalizacja modeli aut" (second)

**What it is.** Triangle budgets (glass rows 17 → fewer, door seam steps, arc counts, wheel sides), glass placement
(`kGlassCorner`, warp consistency, offsets), roof profiling for 1940s/50s (greenhouse radius, crown), details from
the poster (Medicar bullet lights, bus destination box, clearance lights, roof hatches, split windscreen, sun visor),
then a "3 solids" front recipe (hood core + two fenders + cabin) with a code sketch and Blender workflow pointers.

**Status.**

- Budget/qualities: many parameters were tuned later by measurement (WHEEL_SIDES 10, HEAVY 12; ARCH_HOLE_SIDES 18
  stays; `TUB_CROWN = 0.10`, cabin crown, `LID_STEP_FRACTIONS` dome t831; glass corner `allow_at` rounding). The
  "17 z-shares" of the screen pane stayed (they make the corner an arc; the cost was measured acceptable).
  Door seam `steps=6`; the poster's details are built (taxi sign, hot-dog/ice-cream roof extras, fire truck roof,
  beacons) or left to measured details; the split windscreen comes from `SPLIT_SCREENS` / measurement.
- The three-solid front was **not** adopted: the `pontoon_40s` / `wing_top_section` route (one hull section that
  shapes the bonnet + fenders, t831) won. The catwalk/split-screen/sun-visor guesses were superseded by measured
  detections (or rejected where the art has no signal — R7).

## 7.pdf — "…jakość modeli i animacji" (peds, deep)

**What it is.** A full review of the ped package (atlas spec 158 frames / 26 states / 53 palettes, `build_ped.py`,
`pedpose.py`, the C++ `ped_looks.hpp`, atlases) with concrete numbers and patches: head/face density (sides 28–32,
extra rings), stitched normals between face variants and cranium, anatomical nose/ear, eye depth and roughness,
hair caps 28 sides / 9 rows, hair locks as ribbons, soft weights for long hair, directional hair UVs, torso
asymmetry, cloth micro-folds, `beveled_box` instead of `box`, PBR numbers, watch fix, triple elbow loop, palm arch,
buttocks/leg anatomy, segmented sole, then a state-by-state 2D→3D animation table and a full Blender script
`convert_ped_2d_to_3d_anims.py` (NLA clips or a baked `ped_anims_158.json`, 47 bones).

**Status.**

- Geometry/face/hair/PBR: **mostly landed** across t740, t753, t762, t764, t784, t796, t885 — see the list in
  [06-peds.md](06-peds.md) §3 (watch x, sole weights, hair cap rows ease, per-face beards, brow/chin/nose,
  `MATERIAL_PBR`, shoulder quarter turn (t743) → etc.).
- Animation: **not adopted as written**. The renderer keeps procedural poses (`JointPose`/`JointAnim`/`ProneAnim`)
  and `pedpose.py` mirrors them; the missing states the review listet (fall, electrocution, carjack poses, collapse)
  were implemented as renderer maths/tables in t735, t753, t803, etc. — no animation clips in the `.glb`
  (`export_animations=False`).
- Not adopted: morph targets, a shared UV atlas, vectorised skinning.

## 8.pdf — "Optymalizacja geometrii pojazdów" (five answers)

1. **40s–50s geometry + BMesh audit** — why the bodies read as "brush blocks": flat `cap` fans, the ridge on x = 0,
   intersecting closed tubes, sticker details, RDP simplification, `fit_sprite_bounds` squeezing the ends; the
   40s-50s front analysis (`fendered_front` fail, hidden fenders, no bullnose, wrong `fins=True`, Cop Car's chrome
   bars as "reflections" not chrome, `hood_catwalk` failing on two-colour bonnets); proposal `pontoon_40s` /
   `pontoon_front_section`, welded grids, inset glass, `add_welded_grid`.
2. **Full refactoring spec (contracts)** — coordinates, material names, door material names, extras (`hinge`,
   `swing`), turret, UV roles (`(-1,-1)`, plan regions, `PLAN_UV_PAD`), validation (`check_wheels`, `check_mesh`).
3. **Analyzer improvements** — split-screen detector (column tracking, post test, stripe veto), shape-from-shading
   (`Leven`/`Lodd`) for the bonnet valley and fenders, center spine, rib arrays, recessed wells, livery/decals
   separated from 3D, waist (Coke-bottle) preservation, a `body_features` schema.
4. **ped / weapons / props / phone / tree / traffic light review** — see the items below.
5. **Cop Car windscreen + bonnet diagnosis** — `cabin_top_scale_at` step ("ears"), inverted trapezoid from
   `_glass_band` (theil-sen on the bow), `screen_bow_warp` making the A-pillar vertical, `ws_glass_end` 0.80 too
   thick; the bonnet cut (`nose_z` pulled back by `grec_f["z1"]`, `cowl_z` notch), the full-width tub swallowing the
   fenders, no vertical grille, `medicar`/`police` roof role killing the two-colour paint.

**Status.**

| proposal | status |
| --- | --- |
| crown dome instead of the ridge | **done t831** (`LID_STEP_FRACTIONS`) |
| 40s/50s front anatomy (crest below the bonnet, catwalk, cheek, hood taper, fade only at the cowl) | **done t831** (`wing_top_section`) |
| Cop Car without fins / chrome bars; Medicar `bonnet_top` 0.61 | **done t831** |
| roof role for medicar/police removed | **done t831** |
| relief from the art as geometry | **done t853/t857** (high-pass grid `relief`, not the old `height_field` dome) |
| sub-pixel alpha silhouette, details reflection filter, glass veto | **done t860, t863, t861** |
| hood_catwalk via shape-from-shading | **measured & rejected t871** (no signal on those 12 sprites) |
| analyzer split-screen / spine / ribs / wells / livery-separate | **partly**: the runtime livery scanner (t793/t805) separates livery from details; measured split screens from the art; the full `body_features` schema was not implemented |
| `add_welded_grid`, welded stripes | **done t815** (`weld_body`, `add_welded_grid` exists) + normals t833 |
| unified tub+greenhouse loft (R2) | **open** |
| inset glass / door seams, box bevels, fins as a section swelling (R3) | **open**; bevel measured & rejected (t831, +49 752 tris) |
| rounded loft end caps (R1) | **tried & reverted t833** (pairs) — needs end details first |
| `nose_warp_z` (R8) | **open** (needs `loft` arch-cut split) |
| Cop Car fingers/… windscreen fixes | superseded by the later cabin/glass rework (windscreen arc t818, bow t868) |
| ped: `hair_tuft` game-space normal, `p(name)` scaling, 4-bone limit, watch x, sole weights, sides/budget | **done** (see [06](06-peds.md)) |
| weapons: closed solids, caps, crease splits, per-weapon fixes, pickup frames | **done t738–t832** (see [07](07-weapons-and-pickups.md)) |
| props: roadblock A-frame legs, crusher sill inset, phone/traffic-light budget, tree double cards | **done t578** (tree cards: double walls remain a z-fight risk to keep in mind) |

## 9.pdf — "Broń i pickupy" (full spec)

**What it is.** A complete instruction spec for double-role weapons (hand `wpn_` vs street `obj_200..240`): pivot and
axis differences, sizes from the `code_obj1` sprites, a per-weapon bug list (`wpn_0` buried detail, `wpn_1` stock,
`wpn_2` scope holes, `wpn_3` flat body, `wpn_4` closed bottom, `wpn_5` fuse gap + pull ring, `wpn_6` levitating pump,
`wpn_7` grip/head, `wpn_8` +21 mm shift & foregrip, `wpn_9` open ring, `wpn_10` floating ports), the car weapons
`215..218` and the 13 powerup medals (the table of emblems and colours), the placeholder letters, and the C++ hooks
(`weaponModel`, glow materials, pickup spin/hover, sheets, closed-shell `edges_used_once == 0`).

**Status: largely implemented** — the architecture is exactly today's `export_pickup()` (pitch/roll, green remap
`pck_g_*`, `obj_218` brass), `build_pickup.py` (215–217, 228–240, 175), the per-weapon fixes landed in t738, the
rounded industrial quality in t831/t832 (`BUDGET 2400`), the C++ pickup table (`PickupMaterials/Spec/Glow/SelfLit`,
`IsModelledPickup`, car weapons empty-handed), the sheets (gamma + normals, `--pickups`).
Differences from the PDF's numbers: `pickup_cells` is the later, measured `0.30 + (px/64 − 0.42) × 0.55` (t745), not
the first `0.40 + … × 0.70`; the placeholder letters stay sprite cards (as the PDF suggested).

## 10.pdf — "Analiza skryptów GTA 2"

**What it is.** A holistic review for "meshy, slim, coherent geometry instead of brush blocks", with the main
target the 1940s/50s bonnets (Medicar, Cop Car): why the bodies look like CSG (flat caps, ridge on x = 0,
intersecting tubes, sticker details, RDP, `fit`), the inverted anatomy of `wing_top_section` (fenders over the
bonnet), missing cross-section vertices (TUB_ARC = 4), twisted `extra_levels` on the Medicar, `wing_k` dying at the
nose, the Cop Car misclassification (`finned_50s`) and chrome bars, `hood_catwalk` failing on two-colour bonnets;
then a concrete `pontoon_front_section()` sketch (10–12 points per side, no `right.sort(key=y)`, angled bonnet
alligator dome, catwalk below the bonnet, fender crest below the hood, bonnet tapering to the nose), `nose_warp_z`,
`rounded_cap` rings, fixes for Cop Car and Medicar, and a module→change table.

**Status.**

- Adopted in t831: the corrected anatomy (crest below the bonnet, catwalk, cheek, dome with horizontal tangent,
  taper), Cop Car without fins/bars, Medicar `bonnet_top` 0.61, fade only at the cowl. The "no sort by y" point was
  solved in the section builders.
- Still open: rounded loft end caps (R1), unified tub+greenhouse loft (R2), inset glass/seams + bevels (R3),
  `nose_warp_z` (R8), the full curve-aware profile (R4 second half), the "carve the wheel arch as a ring round the
  arc instead of clipping quads" idea (clipping with `_clip_quad_to_arches` stays).
- Its measure-first methodology is the project's rule: e.g. the catwalk on the two-colour bonnets was measured and
  rejected in t871 rather than tuned.

## What was never adopted (quick list)

- scipy / external libraries in the tools (numpy + PIL only in the audit/measurement scripts, Blender's Python is
  stdlib-only);
- spline/curvature-adaptive profile instead of RDP (R4 second half);
- glass windows cut into the cabin topology / inset panes (R3; the panes stay separate sheets);
- one continuous multi-zone tub+cabin loft (R2);
- rounded loft end caps (R1, reverted with numbers);
- morph targets, a shared ped UV atlas, baked animation clips in the `.glb`, vectorised ped skinning;
- the `body_features` measurement schema (only the `relief` grid and `wing_zone` were added);
- the three-solid front (hood core + separate fenders) — replaced by `wing_top_section`.


## 11–12 — the two pasted audits of turn 983

**What they are.** Two Gemini answers the user pasted into the session on 27 Dec 2026 (no PDFs; the texts are in the
session attachments):

- **A — "full architectural & geometric audit"**: defects **D1-1.1–1.4** (the loft raises `y_bottom` before
  `rounded_section`; DENSE_OUTLINE noise and `STRAIGHT_SIDE_MAX_LIFT`; RDP is C0, wants PCHIP; `fit_sprite_bounds`
  crushing the ends), **D1-2.1–2.5** (the roof logo erased by the flat `PLAN_ROOF_STYLES` roof and the lid-relief
  artefacts; the pontoon fender too low, cut too early, no skirt or well liner; the flat grille instead of a
  V-waterfall and the dead `if fastback and not pontoon_body:` branch; headlamps at the corners instead of bullets;
  the fastback tail too high), **D1-3.1–3.4** (V windscreen and centre pillar; the bevel of the split screen's inner
  glass corners; the B-pillar's double margin and the quarter windows; the 2.2 mm glass offset and trim ring),
  **D1-4** optimisations (glass shares 17 → 7 cosine, a micro-edge filter in `_clip_poly_to_arches`, a centroid fan,
  the faceted details welded to a grid, loft cap quad strips, hidden interiors, `WHEEL_SIDES` → 16, door seams
  5.5 → 1 mm), **D1-5.1** `_measured_windows`' paint colour from the roof emblem and **D1-5.2** the
  `build_car_inscene.py` `str.replace` hack.
- **B — "the 10 systemic measurement rules" S1–S10**: livery multi-remap (S1); corner reflections for details and
  lamps (S2); anatomy intervals (`art_rows`, disjoint canopy, kind awareness, validated bands) (S3); the
  `front_arch` vs `rear_arch` split (S4); the `row_half` shadow floor 0.25 (S5); `relief_rows` on a masked blur, the
  detail grid on clean paint, `cols` from the full mask, a lid-relief cap (S6); the wheel pair consensus and
  `ALPHA_SOLID` for the door detail (S7); the `windscreen_bow` sign fix (S8); `MAX_SCREEN_SLOPE` (S9); the Z-Type
  checks (S10).

**What became of them (t983).** Every rule was built, rebuilt over the fleet and gated. Adopted: S3, S4, S5, S6,
S7 (`art_rect` + door detail), D1-2.1 (as the narrower `glass.roof_livery`), D1-3.2, D1-3.3, D1-4 (the micro-edge
filter and `_fan_triangles`), D1-5.2. Measured and reverted: D1-5.1's palette paint reference, S2, the S7 wheel
consensus, S8. Not attempted (open in [05](05-car-state-and-open-items.md) §3): D1-1.1–1.4, D1-2.2–2.5, D1-3.1,
D1-3.4, the rest of D1-4, S1, S9, S10. The numbers for each decision are in the t983 turn of
[STATUS-3D.md](../STATUS-3D.md) and in [04](04-car-rules-and-pitfalls.md) §14–§15.

**Why the reverted ones failed (the standing lesson).** The audits reason from the code, not from the sprite: a
rule that reads "the lamps should exclude the centre axis" or "the wheel size should be a median of the pair" is a
guess about the artwork. On this fleet the guesses moved real geometry: the palette-based paint reference put
windscreens on roof signs, the lamp exclusions balanced the chrome/lamp material borders onto the paint, the wheel
consensus crossed the arch trim on 077, and the bow rewrite crossed the Stinger's glass. The gate decides.
