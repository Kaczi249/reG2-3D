# 12 — Glossary and the history of the model thread

> **Reference / archival.** §1 is a glossary (safe to use); §2 is the turn history — an archive of what happened,
> not a specification. Current rules: [ai-car-manual/03-geometry-invariants.md](ai-car-manual/03-geometry-invariants.md).

## 1. Glossary

| term | meaning |
| --- | --- |
| **cell** | the game's world unit; 1 model unit = 1 cell = **64 sprite pixels** |
| **px** | one sprite pixel; `*_px` measurements are in it; conversions through `cells_per_px` (`[cell_x, cell_z]`) |
| **art row** | one row of the sprite's opaque art; **row 0 = the front** of the car; `row_half_widths_px` holds one half width per row |
| **station** | one of the 25 sampled points of the silhouette (`station_half_widths_px`): `[row, half_width]` — the median of the rows between its neighbours; the measure `carcheck.plan_iou` uses |
| **plan IoU** | overlap of the model's half width and the sprite's stations: `sum(min) / sum(max)`; fleet mean 0.9584 (t983), flag below 0.90 |
| **tub / hull** | the lower body loft (from the rocker to the belt line) |
| **greenhouse / cabin** | the loft above the belt line (windows, roof, pillars) |
| **belt line** | the bottom of the side glass / top of the cabin wall (`PROFILES.belt`) |
| **sill** | the top of the dark rocker band at the very bottom (`PROFILES.sill`) |
| **win_top** | top of the side glass = roof line (`PROFILES.win_top`) |
| **top_scale / tumblehome** | how wide the roof is against the belt (`PROFILES.top_scale`) |
| **rake / rear_rake** | where the cab's roof / the rear glass starts, as a fraction of the length (`PROFILES`) |
| **deck / lid** | the top surface of the hull (bonnet, boot); `BODY.deck_surface`, `deck_top_at`, `deck_surface_x`, `loft_lid_y` |
| **relief** | the high-pass brightness grid of the art (25 rows × 5 shares, `spec["relief"]`); lifts the lid/roof by `LID_RELIEF = 0.006` m |
| **canopy** | the glass bubble / teardrop roof of the Schmidt (36) and Stinger (46); `canopy_glass`, `CANOPY_GLASS_OFFSET = 0.0030`, `uv_role` 2 |
| **bow** | how far the windscreen's front edge bows back at its outer columns; measured (`windscreen_bow.px`), modelled as `screen_bow_warp` |
| **split screen / post** | two panes either side of a painted centre pillar; the pillar is **the gap** in the glass (t527) |
| **cabin band** | the glass rows of a car: `glass.windscreen`, `glass.roof`, `glass.rear_window`; a band not drawn in the art is **synthetic** (`…_measured: false`) |
| **door_art** | the measured doorways from the game's opening frames (fields in [02](02-cars-pipeline-and-spec.md) §5), trimmed into the spec |
| **hinge_rear / kind / slide_cells / swing_deg** | door motion read from the frames (`swing`, `lift`, `slide`, `rear-swing`, `ramp`, `hatch`) |
| **well_layer** | the face layer flag marking the wheel-well drum (`arch_liner`) — skipped by `check_wheels` |
| **arch lip** | the ring round the wheel arch on the flank (`add_arch_lips`) |
| **proud** | how far a detail stands outside the body's surface (e.g. "proud of the flank") |
| **standoff** | the distance a part is held off the plane behind it (e.g. a number plate) |
| **ground / skirt** | the mirror head's base height over the flank (`mirror_ground`); a skirt connects the head to the flank only where it stands on paint |
| **catwalk** | the valley between a narrow bonnet and the fenders on a 1940s/50s front; `hood_shape` in the spec, `hood_catwalk()` detector |
| **alligator hood / bullnose** | the high, rounded bonnet dome of the 1940s front; `wing_top_section()` |
| **wing_zone** | `BODY` record `(z0, z1, x_edge)` of the bonnet wings — `bake_plan_uv` paints the fender vs the bonnet |
| **forced_panel_uv / forced_plan_uv** | context managers that override the UV region for the faces built inside them |
| **uv_role** | per-face role written by `add_face` (2 = canopy glass takes the plan UV of its x/z; 0 = paint rules) |
| **plan / lacquer / livery** | the sprite's own pixels as texture; the flat averaged paint; the runtime segmentation into up to 4 paint segments + detail pixels (`car_livery.cpp`) |
| **car sheet** | the per-sprite atlas the renderer builds (`BuildCarSheet`): plan + flanks + ends + roof, regions `PLAN_UV_REGIONS` |
| **pickup spin / hover** | the game's own 8-frame pickup phase drives the spin; hover `0.025 + 0.03` cells on a sine |
| **SUPPORT / SUPPORT_POSED** | where the left palm holds a two-handed weapon (design space / after `SCALE` + `PED_LIFT`) |
| **rest pose** | the ped rig's pose (the spec frame); weapons are authored in it |
| **grip channel** | the hollow of the closed fist where the weapon grip sits (`|x| 0.0584..0.0656`, `y 0.154..0.170`, `z -0.002..0.014`) |
| **look / remap / block** | a ped's palette (`ped_remap_enum`, 0..52), and the sprite block 0/158/316 (civilian / character / cop) |
| **outfit bits** | `PedOutfitBits` (short sleeves, bare arms, vest, gloves, duty belt, boots, cargo pants, helmet, jacket, rolled sleeves, watch) — which garment layers the renderer draws |
| **slot** | a colour slot of the game's palette (car: paint, glass, trim, chrome …; ped: shirt, pants, skin, hair, shoes, sleeve, outerwear, gear) |
| **static prop / kPropPickup** | a map object drawn as a model instead of a sprite card; pickups spin and hover |
| **overhang** | a part reaching outside the painted body's box (`audit_car_models.py`) |
| **intersect / overlap / sliver / double** | crossing triangle pairs / coplanar overlapping pairs (0.3 mm) / needle triangles (area/longest² < 0.02) / coincident triangle sets |
| **non-manifold / boundary** | an edge shared by > 2 faces / by 1 face (glass panes are open sheets → boundary edges are normal) |
| **fit** | `fit_sprite_bounds(keep_x=0.95, keep_z=0.92)`: compresses the outer bands so the model stays inside the sprite footprint |
| **weld / sharp angle / unify normals** | `weld_body` (remove doubles per material) / `set_sharp_from_angle(40°)` / `unify_paint_normals(40°)` (one shading surface across paint + door paint) |
| **BodyState (BODY)** | the per-build record every builder sets and `reset()` clears (`build_car.py`) |
| **DENSE_OUTLINE** | wrecks + one-box/box kinds loft through `row_half_widths_px` (every art row) |
| **RDP** | Ramer–Douglas–Peucker simplification of a profile (`simplify_profile`, `PROFILE_TOLERANCE`) |
| **trace / delta slot** | a game sprite frame in the opening/damage deltas the doors are measured from |
| **`.rgba`** | the port's raw image format: `b"RGBA"`, u32 w, u32 h, rows top first |
| **`REG2_*` switches** | environment switches: `REG2_3D_*` runtime/debug, `REG2_BUILD_*` builder (`REFERENCE-3D.md` has the tables) |

## 2. The history of the model thread (key turns)

The full entries are in [STATUS-3D.md](../STATUS-3D.md) (the newest turns; [status/INDEX.md](../status/INDEX.md)
lists every turn) and [CARS-PLAN.md](../CARS-PLAN.md) (the car plan + the full car entries from t831);
[REFERENCE-3D.md](../REFERENCE-3D.md) has the switch/behaviour reference.

### Starting point (t43–t192)

| turn | what landed |
| --- | --- |
| t43 | the first car model generator from the game's data |
| t45 | sprite analysis and a model for every car (orientation: row 0 = front; k-means roles; wheels; windows from the car table; lamps; relief) |
| t81–t93 | body cross-section in period proportions, wheel arches cut in the hull, side-profile table, `--dump-spec` spec without geometry, the first Blender builder `build_car.py` |
| t120–t122 | side profile as one guessed table per kind; the art orientation fixed (front at the bottom) |
| t145 | doors measured from the game's own code and opening frames (`doors.py`) |
| t171–t172 | phone booth scale and orientation from its sprite |
| t183 | per-pixel car window/paint classification |
| t189–t192 | straight sides of vans/trucks, doors cut from the solid, door verification against the atlas |

### The measured pipeline (t247–t599)

| turn | what landed |
| --- | --- |
| t247 | traffic light without the road post |
| t249 | car damage and wreck on the model; ped car poses, electrocuted body |
| t268 | the props from sprites (crusher, barrier) |
| t305 | the car sprite as a baked **car sheet** and the model's own plan UVs (`PLAN_UV_REGIONS`, `bake_plan_uv`) |
| t308–t318 | wheels/arches/fender lips, split rear windows, screen taper, V apex, end panels |
| t419 | `cars.py` no longer writes `.glb` (spec only) |
| t425 | `REG2_BUILD_STATS=1` stage timings |
| t426 | ped cloth detail textures; t451 muzzle/aim fixes |
| t512 | `BodyState` (`BODY`) per-build record |
| t527 | split screen pillar = the gap in the glass |
| t568 | the 1940s/50s split: `pontoon_40s`, `finned_50s` in `vehicle_types.py` |
| t578 | phone booth 6 materials, traffic light 10-segment lenses, roadblock A-frame legs, crusher sill inset |
| t599 | car detail textures (`car_paint`, `car_tyre`, `car_trim`) |

### The parallel threads (t717–t832)

| turn | what landed |
| --- | --- |
| t717 | ped model welded (43 059 → 31 216 vertices) |
| t735 | dense row profile for the tractors (`outline_rail`) — 063 0.9492→0.9802, 064 0.9378→0.9806; the air-fall flail and the buckling collapse |
| t737 | dense outline for wrecks and the box bodies |
| t738 | weapons as closed solids (`BUDGET 900`), `wpn_6` grip seated |
| t740 | ped hair/face/hands/boots rework; eased frame poses |
| t742 | 3D pickups on the street (obj 200..210, 215..217, 228..240), pickup glow table |
| t743 | ped shoulder cap as a quarter turn |
| t745 | pickups green and smaller (`pickup_cells`) |
| t747 | `loft()` ring frame carried station to station |
| t753 | ped faces (brow, chin, nose), head up in a run, two-handed hold re-solved |
| t762 | ped soles on the pavement (`ground_lift`), lash line, ear fold |
| t764 | eight face shapes, the hero's receding hairline (hair 9) |
| t784 | hands: thumb, four fingers, knuckles; `ground_lift` in `ped_spec.json` |
| t793 | runtime **car livery** library (`car_livery.cpp`), `REG2_3D_CARLIVERY` |
| t796 | beards built per face (32 beard materials) |
| t803 | two-handed weapon lowered at rest, per-weapon walk/run motion |
| t805 | structural detail stays on the model in the livery pass |
| t808 | weapon models closed against the HUD icons (`wpn_0..10` + pickups) |
| t814 | car doors in 3D: measured `door_art` in 68 specs, 67 models rebuilt |
| t815 | `weld_body` + `set_sharp_from_angle(40°)` — one smooth mesh per material |
| t818 | `fit_sprite_bounds` (0/83 out) and `windscreen_arc` |
| t819 | flanks smoothed (1-2-1 over the width stations; t841 a second pass) |
| t823 | `modelsheet` shades with the model's own normals |
| t824 | Medicar (34) and Cop Car (12) bonnets/wings rebuilt in the body's own section |
| t831 | response to the external reviews: lid dome (`LID_STEP_FRACTIONS`), 1940s/50s front anatomy (`wing_top_section`), Cop Car without fins/chrome bars, Medicar `bonnet_top` 0.61, details on the dome |
| t832 | weapons as rounded meshes — `BUDGET 2400` |
| t833 | `unify_paint_normals`; rounded loft caps tried and reverted |

### The finishing passes (t836–t885)

| turn | what landed |
| --- | --- |
| t836 | empty interior shells (tractor 63/64, tank 54) |
| t840 | screen follows the warped cabin (`follow=True`), wipers on the same wall |
| t845 | Stretch Limousine 32: the cabin band read from the profile (`_band_from_profile`) |
| t848 | shared cabin bands for cars on one sprite (`shared_cabin_bands`) — hot dog dummies |
| t853 | relief from the art as geometry: `relief` 25×5 high-pass grid, `LID_RELIEF = 0.006` |
| t857 | relief on the three-box cabin roof; roof pad columns |
| t860 | sub-pixel silhouette from alpha coverage (R4 first half) |
| t861 | glass class veto (`isClassGlass`) — lacquer never on a window |
| t863 | details reflection filter (`DETAIL_DIFFUSE_GRADIENT`, `DETAIL_ORNAMENT_PEAK`) |
| t864 | headlights/shadows follow the lamp lens |
| t870 | bonnet wings' paint follows the sprite (`wing_zone`) |
| t868 | windscreen bow on table-placed bands (10 cars) |
| t869 | headlamp lens as a band at the nose; beams from the lens |
| t871 | rounded mirror heads (27 models); `hood_catwalk` measured & rejected on 12 cars |
| t872 | rounded number plates with a hand-made cap |
| t873 | three-box grille: chrome frame + upright slats (19 cars) |
| t874 | rounded bumper ends (75 models) |
| t876 | rounded mirror heads on the three-box cars (48 models) |
| t882 | the last `--intersect` pairs gone (cabin wall on the hull's chord; arch lip stations ahead of the axle) — **0** |
| t884 | coplanar `--overlaps` 373 → 131 (van tail steps, ice-cream roof lifts) |
| t885 | ped hair pass (crown hole closed, receded corner, mop fringe, ponytail) |
| t888 | coplanar `--overlaps` 131 → 45 (Transporter rail on the deck, Tank road wheels, door interior floor +1.2 mm) |
| t889 | the windscreen plan band for synthetic (table-placed) bands with glass share ≥ 0.18 (11 cars) + wipers follow the pane's width; `--slivers` 20 516 → 20 426 |
| t956 | the hypercar's dome floor 2 mm under the belt over the doorway envelope, its deck and dome skirt trim across the envelope: 036 trim 0.882 -> 0.972, see-through 17 -> 4; fleet `--insides` 0.9911 -> 0.9930, 43 -> 30 see-through, 129/165 doors |
| t951 | the hypercar's deck and dome skirt over a doorway are trim (`_belt_dark` excludes only the bubble; canopy branch skirt rule): 036 paint 3 -> 0, trim 0.861 -> 0.882, `--intersect` 0 (224 with the deck alone); fleet 0.9907 -> 0.9911, 21 -> 18 paint cells |
| t950 | the cabin interior shell's trim threshold `belt + 0.03` -> `belt + 0.02`: 040 0.944 -> 0.972 (4 -> 2 see-through), fleet `--insides` 0.9904 -> 0.9907, 45 -> 43 see-through, 155 -> 157/165 doors with share >= 0.95, 4 models (+96 tri) |
| t948 | the belt strip: the tub's deck inboard of the lid's edge and the cabin's skirt over a doorway are trim (the cabin's end caps too), the cabin's foot below the belt unwarped (`cabin_bow_warp`, y-aware warp in `loft`/`loft_dome`/`loft_sheet_warp`), `with_stations` moves a station within 0.1 mm onto the door edge; fleet `--insides` 0.9584 -> 0.9904 trim, 245 -> 21 paint cells, 127 -> 155/165 doors at >= 0.95, `--intersect` 0 |
| t937 | the Tank's and the Big Bug's shell ceilings reach the doorway's top edge (per-z `hull_top_y` ceiling on the Tank, the dome ring above the belt on the beetle): 054 0.833 -> 1.000 (16 -> 0 see-through), 038 0.870 -> 0.978 (10 -> 0), fleet `--insides` 0.955 -> 0.958, 67 -> 41 see-through, 95/165 doors at >= 0.95 |
| t933 | `--insides` samples the door panel's own outline (not its bounding rectangle) and the Land Roamers' cabin shell is no longer skipped (`SHELL_MIN_SPAN` 0.02, `door_interior` guard 1 cm): fleet trim 0.848 -> 0.955, paint cells 1 077 -> 245, see-through 99 -> 67, 022/030 0.727 -> 0.970, 93/165 doors at >= 0.95 |
| t932 | the Truck Cab's fuel tank swings with the door: new `car_chrome_door_N` family, `add_flank_drum` takes a material callable of z, the tank's quads over a doorway are the door's; 063 0.67 -> 1.00, 064 0.85 -> 1.00, fleet `--insides` 0.842 -> 0.848, 1 123 -> 1 077 paint cells |
| t931 | the door carries its window band in the one-box, cab-box and tractor bodies (y <= win_top in the flank material functions) and their shell ceilings follow the lid per z; 017 0.55 -> 0.84, 058 0.67 -> 0.79, 063 0.17 -> 0.67, 064 0.35 -> 0.85; fleet `--insides` 0.828 -> 0.842 trim, 1 241 -> 1 123 paint, fleet 546 080 tri |
| t927 | the Schmidt 036 (`hypercar`) interior box -> tub-following shell with a per-z deck ceiling: `--insides` 0.50/0.21 -> 0.83/0.58, fleet 0.820 -> 0.828 / 157 -> 97 see-through, fleet 546 510 tri |
| t909 | the one-box interior shell's floor 2 mm higher over the wheel arch (`bottom_at + 0.002`): `--overlaps` 7 -> 4 (026 3 gone, only the wrecks 072-074 left) |
| t914 | the AI car manual (`docs-3d/models-kb/ai-car-manual/`, 5 files), `audit_car_models.py --where` (hit positions), the spec-dependent `straight_side` helper check isolated in `test_build_car.py` |
| t907 | geometry budget: screen panes take their columns from the lid's own vertices at the widest row (14-20 -> 4-6 per half), `CABIN_ARC` 8 -> 6; fleet 592 526 -> 545 902 tri / 490 876 -> 465 446 vert, `--slivers` 21 859 -> 18 501, plan 0.9574 unchanged |
| t995 | the flat roofs closed: the arch clip (`abs(n_mid.x) > 0.42 or outboard`) threw away every horizontal lid band outboard of 0.55 of the half width (a flat lid quad has zero area in the z/y clip plane) — `_near_arch` now gates the clip; 24 bodies got 3 730 up faces back, fleet 710 301 → 721 175 tri, slivers 21 532 → 22 664, gate unchanged |
| t998 | the chrome lamp rim (`lamp_bezel` / `lamp_bezel_flare`, `lamp_dome(..., bezel=)`, 12-sided lenses where the rim is on): 74 of 83 cars, +31 640 tri (fleet 721 175 → 752 815), slivers 22 664 → 22 700, gate unchanged (the rim must share the lens's side count or the lens's corners poke through it) |
| t996 | the per-model keep lists moved out of `build_car.py` into the spec JSON: `build: {tub_arc, bonnet_wings, arch_pinch}` (from `tools/cars/vehicle_types.py` `BUILD_OVERRIDES`), all 83 specs re-dumped, models byte-identical |
| t989 | the audit's D1-1.1 landed: the wheel arch no longer squeezes the section (`rounded_section(..., y_cut)`, `y_nom`/`y_cut` through `loft`/`loft_dome`, `sections_out`/`sections_by_station`, `_FLANK_OUTER`, the tangent underside strip dropped, `_lip_x`/`_lip_wall` shared with `arch_lip_width`, the one-box ceiling `cab_cap` = the first section row above `win_top`); `ARCH_SECTION_PINCH = (12, 17, 23, 24, 25, 27, 36, 37, 41, 60, 71, 76)` — 12 cars keep the old section. 75 models rebuilt: `--insides` 131/165 → **149/165** (14 → 4 paint, 28 → 16 see-through, 0.994 → 0.997 trim), slivers 20 745 → 20 699, fleet 678 915 → 660 955 tri, plan 0.9583, `--intersect`/`--overlaps`/`--doubles` 0 |
| t988 | the audit's D1-4 detail smoothing (the arch flare as a welded grid, the rocker strip / flank strip / flank drum sharing their vertices) and the D1-3.1 V-wedge split screen (`screen_bow_warp` wedge for the 29 `windscreen_split` cars, depth ≥ 0.022·width); 56 models rebuilt, faces 503 530 unchanged, exported vertices 563 667 → 563 659, plan 0.9584, `--intersect`/`--overlaps`/`--doubles` 0, slivers 20 745 → 20 736. **D1-1.1 (the arch `y_cut`) was built and reverted** — see 04 §14 |
| t983 | the two Gemini audit documents: the measurement rules that passed the gate — `row_half` single pixel + 0.25 shadow floor (S5), the disjoint/kind-aware canopy anatomy (S3), masked `relief_rows` (S6), `art_rect` + `measure_door_detail` at `ALPHA_SOLID` (S7), `glass.roof_livery` (D1-2.1); the builder rules — `bevel_cols=` (D1-3.2), the B-pillar `door_window_frame` (D1-3.3), the clipped-piece micro filter + `_fan_triangles` (D1-4), the `front_arch`/`rear_arch` split (S4), `CABIN_LID_RELIEF` 0.0025, `build_car_inscene.py` via `REG2_IN_SCENE` (D1-5.2); all 83 specs re-dumped and all 83 models rebuilt: plan 0.9575 → 0.9584, `--slivers` 21 321 → 20 745, `--insides` 129/165 → 131/165 (18 → 14 paint, 30 → 28 see-through, 0.993 → 0.994 trim), fleet 674 294 → 678 915 tri; rejected with numbers: D1-5.1's palette paint ref, S2, the S7 wheel consensus, S8 `windscreen_bow` |
| t972 | 1940s pontoon family (18 cars) rebuilt with hero-style curvature: `wing_cols()` PCHIP wing sections (13 pts instead of 5), tub arc 4→8, cabin arc 6→12, `cabin_crown` 0.14→0.20, roof arc `sin²` (pontoon only); tris 114 810→161 784 on those, fleet 596 908, `--slivers` 21 315, `--insides`/`--overlaps`/`--doubles` unchanged; Z-Type hero script in the repo + `tools/models/hero/glb/car_070_hero.glb` (184 604 tri) |
| t969 | the Gemini Taxi Xpress hero script in the repo (`tools/models/hero/taxi_xpress.py`) + `export_hero.py` (studio dropped, modifiers applied, `TX_*` flattened, rotated to the game axes, scaled to the 051 footprint) → `tools/models/hero/glb/car_051_hero.glb` (43 748 tri, viewer Hero group) |
| t967 | 1940s pontoon wheels get the reference's whitewall ring + chrome hub cap (`wheel()`; 18 cars, +200 tri each, fleet 549 934 tri, `--slivers` unchanged, plan / doors / `--insides` unchanged) |
| t963 | `with_stations` snaps a requested station onto a loft ring within `STATION_SNAP = 0.003` (was 0.1 mm): 39 models, slivers 18 717 -> 17 665, fleet 546 334 tri, plan / doors / `--insides` unchanged |
| t961 | the one-box screens stop at the roof's lip: `ws_t1` from the loft's own rings (the ring before the first chord under `WS_ROOF_SLOPE = 1.0`), 13 models, top-pane n.y 003 1.00 -> 0.62, 067 0.88 -> 0.16, 085 0.90 -> 0.19, fleet 549 408 tri, `--slivers` 18 717 |
| t958 | the one-box and cab-box screens run the whole rake to the roof's edge (`ws_t1 = cab_rake` in build_onebox, was 0.74 of the rake): 12 models, glass top 067 0.581 -> 0.626, 085 0.618 -> 0.694, plan / `--insides` / `--intersect` unchanged, fleet 549 636 tri |
| t906 | bubble/teardrop canopy interior domes (`loft_dome` 12 mm inside the canopy, floor belt + 4 mm): 046 Stinger trim 0.50 -> 0.83, 036 Schmidt 0.17/0.00 -> 0.50/0.21, `--insides` 0.810 -> 0.820 / 237 -> 157 see-through, fleet 592 526 tri |
| t904 | doors carry their own frame and swing into dark trim: the cabin's flank band and the tub's shoulder over a doorway are door paint, a cabin interior shell above the belt and a tub shell that follows the arch (the old box was cut away at every arch, half the door see-through); `door_interior`'s `steps` bug fixed (all shells now span their doorway); new `--insides` audit (0.810 trim); `--overlaps` 4 → 7 (026 3), `--slivers` 20 207 → 21 821, fleet 590 502 tri |
| t902 | the windscreen pane fills the whole rake (`ws_glass_end = roof_front`, was 80 %); bubble 0.80 and rear 0.82 keep; `--slivers` 20 055 → 20 207, fleet 573 066 tri |
| t900 | the windscreen arch from the sprite's own measured pane profile (`arc`, 33 cars) and the `coherent` band gate (the Bank Van and Bulwark screens fall back to the 0.82 default); `--overlaps` 19 → 4, `--slivers` 20 426 → 20 055 |
| t897 | coplanar `--overlaps` 45 → 19 (arch lip `MIN_PROUD` 1.2 mm after the fit, pickup tailgate lip height, one `ROOF_SKIN_RAISE` for the van roof skin and everything standing on it) |

## 3. Where to go next

- the standing plan for cars: [CARS-PLAN.md](../CARS-PLAN.md) §Plan ("Co zostało (otwarte)") — summarised in
  [05](05-car-state-and-open-items.md) §3;
- the open items of the whole port: [STATUS-3D.md](../STATUS-3D.md) "Open items";
- the behaviour/switch reference: [REFERENCE-3D.md](../REFERENCE-3D.md);
- the policies of the session: commit `t<N>: <what changed>` + push every turn, journal entries in
  `docs-3d/STATUS-3D.md` and the car journal, `docs-3d/REFERENCE-3D.md` for every new switch or behaviour.
