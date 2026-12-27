# 13 — Hero (render) car models — the Gemini Taxi Xpress reference and the plan for all 83 cars

> **This is not the in-game car pipeline.** The game draws `assets/models/cars/car_NNN.glb` built procedurally by
> `tools/models/blender/build_car.py` from the sprite (measured plan, plan UVs, `car_*` materials — see
> [03-car-builder.md](03-car-builder.md)). This file covers the **hero models**: per-car, hand-authored Blender
> assets at real-world scale, built for studio renders, taken as the **quality and style reference** for the
> remaining vehicles.

## 1. Where everything lives

| what | path |
| --- | --- |
| the reference script (Gemini) | `/mnt/Storage/Games/GTA 2/tmp/atlas-pojazdy/referencje/gemini/TaxiXpress.py` (1 406 lines) |
| its 7-view sheet (the look it copies) | `…/referencje/gemini/TaxiXpress.webp` (front 3/4, front, side, rear 3/4, rear, top) |
| concept art / promo renders | `…/atlas-pojazdy/referencje/`: `ConceptArt-GTA2-Render-Benson.webp` (035), `…-Race.webp` (019 GT-A1), `…-CopCar.webp` + `COPCAR-GTA2-RENDERWIREFRAME.webp` (012), `…-Wellard.webp` (001), `…-ZType.webp` (070) |
| the port's own hero scripts (a second session's working copy) | `…/atlas-pojazdy/narzedzia/`: `build_taxi.py` + `taxi_geo.py` + `taxi_util.py` (051), `build_ztype.py` + `ztype_geo.py` (070), shared `auto_utils.py`; renders in `…/tmp_ref/` (`gem_*.png` = the Gemini script, `c_*.png` = the port's build) |
| the in-game car (for proportions, wheels, doors) | `assets/specs/cars/car_spec_NNN.json` — `size_px` (cells), `wheels`, `glass`, `door_art`, `profile` |

The reference was measured by running it headless (`blender -b --factory-startup --python TaxiXpress.py`, Blender
5.3.1): **33 mesh objects, 44 068 triangles**, bbox **1.95 × 4.80 × 1.66 m** (mirror included), materials `TX_*`.
It builds the scene and the studio but does not render — the render settings are set at the end.

## 2. What the reference does (section map)

| § | lines | builds | how |
| --- | --- | --- | --- |
| 1 | 7–87 | helpers | `add_mirror` (X, clip, merge 1 mm), `add_subsurf` (2/3), `add_edge_split` (42°) |
| 2 | 93–240 | 10 procedural PBR materials | noise → colour ramp on the paint, checker on UV, chrome / dark steel / rubber / glass / 3 emissives |
| 3 | 246–412 | `Karoseria_Glowna` (9 888 tri) | **15 stations × 7-point profile** loft, 4 cap quads per end on the X=0 plane, mirror, **subsurf 2**, four **3-step inset windows** |
| 4 | 417–632 | `Blotniki_Przednie/Tylne` (3 376 + 2 928), `Nadkole_*_Rant/_Wneka`, cutters, `Plyta_Podwozia` | closed **lofted solids** (8-point `make_fender_section`, 7 sections front), **Boolean EXACT `build_wheel_cutter`** (24-step semicircle), arch flare ring (5-point profile × 26 steps), dark liner, subsurf 2, EdgeSplit 42° |
| 5 | 637–749 | `Szachownica_Boczna/Dachowa` (2 264 + 576) | checker band laid on the body's own surface (offset), roof strip |
| 6 | 754–885 | `Atrapa_Chlodnicy_Rama` (412), `Atrapa_Zeberka` (120), `Listwa_Centralna_Maski` (416), `Listwy_Progowe`, handles, boot emblem | frame ring + rounded-rect fan, vertical slats, centre strip |
| 7 | 890–1107 | `Zderzak_Przedni/Tylny` (2 016 each), `Kly_Zderzaka_*` (896), `Halogeny_Zderzaka` (672), `Reflektory_Przednie` (768), `Lampy_Tylne` (768), `Rury_Wydechowe` (248) | `sweep_bumper` (round profile swept along a path), guard "fangs" prisms, lamp = chrome bezel tube + emissive dome |
| 8 | 1112–1192 | `Kogut_Obudowa` (252) + `Kogut_Mocowania` (56) + text | housing over a glowing face, text as a curve |
| 9 | 1197–1293 | 4 wheels (2 400 each) | one `create_wheel_mesh`: tread ring, sidewalls, whitewall band, hub cap + centre |
| 10 | 1298–1406 | studio + entry | dark satin floor grid, 3 area lights (4 200 / 1 600 / 2 000 W) tracked to (0, −0.05, 0.72), 58 mm camera at (−3.85, −4.75, 1.52), Cycles 128 samples + denoise, 1920 × 1080 |

### The four techniques worth copying

1. **Body = 15 stations × 7 points, then subsurf 2.** The 7 levels are fixed: 0 bottom centre, 1 sill, 2 lower
   flank, 3 beltline, 4 pillar / roof edge, 5 roof arc or rear screen, 6 top centre. The stations are the car's own
   features in order (nose, bonnet loops, cowl, screen foot, screen top, door middle, B-pillar front/back, rear door,
   C-pillar, boot, tail). Close the ends with **4 quads on the centre plane**, not one flat fan — the subsurf then
   keeps a domed nose/tail. Mirror on X with clip.
2. **Windows are inset into the body** (`inset_window`, lines 328–363): three `bmesh.ops.inset_region` passes —
   (a) 15 mm plain inset = the paint rim, (b) 16 mm inset and **depth −20 mm** = the recessed rubber seal
   (material 2), (c) 10 mm inset at depth 0 = the glass rim (material 1), the window faces themselves become glass.
   `split_at_center=True` on a windscreen pair leaves a body-colour **centre pillar** (the V split) without a bar
   laid over the glass. This is the opposite of the in-game pipeline's pane laid 2.2 mm *over* the wall
   (`add_screen_glass_panel`); the recessed seal is what reads as glass in a painted frame on the renders.
3. **Fenders are their own closed solids** lofted from 8-point sections across the wheel (not a swelling of the
   hull): `make_fender_section(x_in, x_out, y, z_bot, z_top)` gives the rounded crown and the inboard wall, the
   wheel arch is a **Boolean EXACT difference** with a 24-step semicircle cutter, plus a separate **flare ring**
   (5-point profile swept around the arch, 26 steps, subsurf 1) and a dark **liner** inside the well.
   In the in-game builder the 1940s wings are a `wing_top_section` shaping of the hull (see
   [04-car-rules-and-pitfalls.md](04-car-rules-and-pitfalls.md), item 6) — the hero model is where the separate
   fender solid wins.
4. **Chrome that follows a path**: `sweep_bumper` takes a path of points and a round section, so the bumper is one
   swept tube whose ends wrap into the body, instead of a box pair. Guards, lamps and exhausts reuse the same
   primitives (tube along a short segment, dome, ring).

### Materials (the reference's values)

| material | base | metallic | roughness | extras |
| --- | --- | --- | --- | --- |
| `TX_Taxi_Yellow` (paint) | noise → ramp (0.70, 0.33, 0.02) … (0.85, 0.46, 0.045) | 0.05 | 0.18–0.30 (ramp) | coat 0.65, coat rough 0.08 |
| `TX_Checker_Stripe` | checker 0.025 / (0.86, 0.84, 0.78) | 0.0 | 0.24 | coat 0.5, UV mapping with Z +0.5 |
| `TX_Chrome` | light steel | 1.0 | 0.07 | — |
| `TX_Dark_Steel` | dark | 1.0 | 0.35 | — |
| `TX_Rubber` | (0.02, 0.02, 0.022) | 0.0 | 0.85 | — |
| `TX_Cabin_Glass` | dark teal | 0.0 | 0.05 | coat 1.0, transmission small |
| `TX_Headlight_Glow` / `TX_Taillight_Glow` / `TX_Sign_Glow` | warm / red / amber | 0.0 | 0.1 | emission strength 2.6 / 2.2 / 4.0 |

## 3. Diff against the in-game pipeline (why the two are kept apart)

| | in-game `build_car.py` | hero (Gemini reference) |
| --- | --- | --- |
| shape comes from | the top-down sprite, measured (stations, rows, wheels, doors, glass bands, door opening frames) | hand-authored tables per car (concept art + sprite) |
| scale | 1 unit = 1 GTA2 cell (a car ≈ 0.5 × 1.0) | real metres (a 1.00-cell car = 4.80 m) |
| smoothing | `weld_body` + sharp edges at 40° + unified paint normals | Mirror + Subsurf 2 (render 3) + EdgeSplit 42° |
| glass | pane layed +2.2 mm over the wall, plan UV | inset 3-step with a recessed rubber seal |
| wings / arches | `wing_top_section` + arch cut on the hull | separate lofted fender solid, Boolean arch, flare ring, liner |
| materials | `car_paint`, `car_glass`, `car_chrome`, `car_lamp`, … + plan UV onto the sprite atlas (livery in the runtime) | procedural PBR `TX_*` |
| triangles | 6 000–11 000 per car | 44 068 for the taxi |
| doors | cut out of the hull, hinged by `hinge`/`swing` extras, opened by the runtime | doors closed, geometry only (hero is a still) |
| audit | `carcheck.py`, `audit_car_models.py`, `test_build_car.py` (see [05](05-car-state-and-open-items.md)) | none yet: the acceptance check is the 6-view sheet + the sprite/art proportions (below) |

**Do not** copy hero techniques into `build_car.py` (measured rules there: a flat fan cap, the +2.2 mm pane, the
40° sharp angle are each the result of an audit — see [04](04-car-rules-and-pitfalls.md)).

## 4. The plan for all 83 cars

Order: the families the Gemini reference fits (1940s pontoon) first, because the reference script is a pontoon
1940s taxi and its proportions transfer directly; then the 1950s finned; then the fastback/tapered one-offs; then
the commercial families (vans, buses, trucks, train, tank), where the body language differs but the details
(inset windows, swept bumpers, lamps, wheels, recessed grille) are the same.

| family (`shape.body`) | cars | reference |
| --- | --- | --- |
| `pontoon_40s` — 15 | 001 Wellard, 010 Bulwark, 014 Eddy, 018 Shark, 028 Dementia Limousine, 029 Dementia, 031 Jefferson, 035 Benson, 039 Morton, 050 B-Type, **051 Taxi Xpress**, 056 Taxi, 074/075/077 wrecks | Gemini `TaxiXpress.py` + `TaxiXpress.webp`; concept art Benson, Wellard |
| `finned_50s` — 4 | 012 Cop Car, 032 Stretch Limousine, 062 Trance-Am, 084 Special Agent Car | CopCar promo + wireframe (referencje) |
| `fastback` — 2 | 042 A-Type, **070 Z-Type** | ZType promo; `narzedzia/build_ztype.py` started |
| `tapered` — 1 | 000 Romero | — |
| `hypercar` — 1 | 036 Schmidt | — |
| `bubble` — 1 | 046 Stinger | — |
| the rest — 59 | sports coupes (22), saloons (14), vans (12), compacts (8), trucks (5), train (4), limo (3), trailer (3), beetle (2), bus (2), pickup (2), tractor (2), apc / tank / tow / wreck (4) | sprite only; one hero per body type first (a saloon, a van, a truck cab, a bus), then the variants by re-using its script |

First four to build next (one per type, they unlock the templates): a saloon (**001 Wellard** — concept art
exists), a coupe (**035 Benson** — concept art exists), a van (**068 Van**), a truck (**007 Box Truck**), plus
**051 / 070** already in `narzedzia/`.

### Per-car checklist (what "done" means)

1. **Proportions**: length = `size_px[1] / 64` cells **× 4.8 m** (a 1.00-cell car = 4.80 m), width from the
   sprite's widest row × 4.8 m, height from `profile.height` (the hero may be a touch taller for looks);
   front axle and rear axle at the spec's `wheels` rows / `art_px[1]` × length; wheels radius as in the sprite.
2. **Parts**: body loft (stations × 7 points) + roof, fenders + arches + flares + liners, doors (panel, belt
   strip, window frame, glass, handle, seam lines), windscreen + rear screen with chrome surrounds, side glass,
   grille + slats + centre strip, bumper + guards + plates + lamps (front, rear) + indicators, mirrors, exhaust,
   boot emblem, roof sign when the sprite has one (`beacon`, `roof_sign` in the spec), wheels with whitewalls.
3. **Renders** (the acceptance sheet): 6 views at 1920 × 1080 like the reference sheet — front 3/4, front, side,
   rear 3/4, rear, top — plus one wireframe pass (Cycles, 128 samples, denoise).
4. **Checks**: no open edges on outer panels (solid shell), no z-fighting in the wireframe pass, the silhouette
   against the sprite's row widths within a couple of art pixels, tri budget ≤ 60 000 per car.
5. **Record**: the script path, the object list with tri counts, the render folder in the turn entry of
   [STATUS-3D.md](../STATUS-3D.md) (area: cars) and the row in the state table below.

### State table

| car | hero script | state |
| --- | --- | --- |
| 051 Taxi Xpress | **`tools/models/hero/taxi_xpress.py`** (the Gemini reference) → `assets/models/hero/car_051_hero.glb` via `tools/models/hero/export_hero.py`; also `narzedzia/build_taxi.py` + `taxi_geo.py` + `taxi_util.py` | in the repo and in the model viewer (Hero group, 43 748 tri, 0.5625 × 0.53 × 1.0 cells, `TX_*` flat colours); the port's own build: body shell, roof, fenders, 4 doors, windscreen, rear window, renders `tmp_ref/c_*.png` |
| 070 Z-Type | **`tools/models/hero/z_type.py`** (the second Gemini reference) → `assets/models/hero/car_070_hero.glb` via `export_hero.py --size 0.5312 0.3126 1.0` (184 604 tri, `ZT_*` flat colours); also `narzedzia/build_ztype.py` + `ztype_geo.py` | in the repo and in the model viewer (Hero group, t972); the port's own build: hull, fender, band, roof, windscreen, fixed glass, doors |
| the other 81 | — | to do (one template per body type first) |

## 5. Geometry refinements the reference suggests

- **Windows**: move from an overlay pane to the 3-step inset (paint rim → recessed seal → glass); on the hero
  models this is the first visible upgrade of the current `narzedzia` builds (their glass is a slab).
- **Nose/tail caps**: 4 quads on the centre plane rather than one fan, so the subsurf rounds the nose.
- **Fenders**: keep the fender as a closed solid with its own flare ring and liner; the Boolean arch needs the
  EXACT solver and a solid (not a shell) cutter.
- **Edge smoothing**: subsurf 2 + EdgeSplit 42° (the reference) reads softer than plain 40° sharp; keep sharp
  edges at panel gaps only.
- **Details that read**: whitewall tyres with hub caps (landed in the in-game pontoon wheels in t967: `wheel()` whitewall 0.54..0.76 + chrome cap `radius * 0.30`), chrome spear / rocker strip, the checker band on the
  body's own surface, bumper guards, indicator bullets, roof sign with a glowing face.

## 6. What is NOT in the reference (gaps to fill ourselves)

- No doors on hinges in the hero (a still); the port's `narzedzia/build_taxi.py` adds doors (panel, belt strip,
  window frame, glass, handle, front-edge hinge) — keep that structure, it is what the game's `doors.json` knows.
- No interior beyond a dark box; a cabin (seats, dash, wheel) is only needed if a render looks through glass.
- No mirrors, licence plates, wipers, boot/hood shut lines, underbody — add per car as the sprite shows them.
- The checker band material is a UV checker, not the sprite's livery; hero renders must not be used as game
  textures (the runtime livery is in [09](09-textures-materials-livery.md)).

## 7. The two references side by side (t972)

| | `taxi_xpress.py` (§2) | `z_type.py` | `build_car.py` (in-game) |
| --- | --- | --- | --- |
| lines | 1 406 | 1 471 | ~12 200 |
| hull | 15 stations × **7** half-profile points, (x, y, z) written per point | 11 stations × **14**-point closed ring from `build_body_ring(w_bot, w_flank, w_belt, w_upper, w_roof)` + per-station `dy_top / dy_bot / dy_pillar` | stations from the spec, two lofts (tub + cabin), arcs 4..16 |
| smoothing | Mirror + **Subsurf 2/3** + EdgeSplit 42° | `loft_closed_rings(subsurf=3)` on body, both fenders, roof | none — chord counts only (`TUB_ARC`, `CABIN_ARC`, `rounded_section`, t972 raised the pontoon to 8/12) |
| nose / tail | 4 cap quads on the centre plane | same (`loft_closed_rings` closes the ring) | end caps / fans |
| interior | dark box | **hollow body**: 5 inner stations + Boolean DIFF (`Helper_Cabin_Hollow_Cutter`) — see-through | separate cabin shell + tub shell behind doorways |
| fenders | `make_fender_section` 8 pts × 7 sections, closed solid; `build_wheel_cutter` 24-step arc, Boolean EXACT; flare ring 5 pts × 26 + liner | `build_fender_ring` **10 pts** × 8 front / 7 rear stations, subsurf 3; 48-step cylinder cutter, Boolean DIFF; liner + flare | `pontoon_fender`: welded grid rows × 9 arch angles, **no Boolean**; wing cols now a PCHIP cubic (t972) |
| glass | 3-step inset (paint rim → recessed seal → glass rim) | separate patches projected on a hidden `body_ref` (Shrinkwrap) + Boolean cutters + `create_surface_ribbon` shut lines | panes from the sprite's `glass` bands / `glass_rows` / `arc` |
| small parts | `sweep_bumper(path)`, revolve grille, roof sign, wheels from a profile | `extrude_2d_prism` (seats, plates), `revolve_profile_x`, `revolve_profile_local`, `rounded_rect_2d` (waterfall grille), `create_surface_sheet` | spec `parts`: lamp/grille/mirror profiles extruded, bumpers, trim |
| exported tris | 43 748 (0.5625 × 0.53 × 1.0) | **184 604** (0.5312 × 0.3126 × 1.0) — subsurf 3 on everything | 6–9 k per car |

What both scripts do the same way, and is portable to the in-game builder one piece at a time:

1. **One lofted hull, a few stations, many profile points, and the y offsets inside the ring.** `Z-Type`'s
   `dy_top / dy_bot / dy_pillar` shift the top/bottom/pillar points fore or aft *within* a station: that is how a
   sloped bonnet, a raked screen and a tapering tail line come out of 11 stations. `build_car.py` keeps the same
   number of stations but every ring point shares one z (the rake map bends the whole ring).
2. **Smooth by subdivision, not by chords.** Both references buy curvature with Subsurf 2–3 and a handful of
   sections. The trade-off for us: subsurf cannot survive 6 k-tri budget per game car — the pontoon family went
   to 9–10 k with the 8/12-chord arcs instead (t972). If the goal is hero smoothness inside the game, the next
   step is a *subsurf-1* apply on the paint hull only (≈ ×4 tris) with the sharp edges pinned.
3. **Hollow body for see-through**, not a separate inner shell: a Boolean DIFF with an inset copy of the hull.
4. **Separate closed solids for the fenders** and a Boolean arch cut (EXACT solver, solid cutter).
5. **Glass as an inset, not an overlay**: paint rim → recessed seal → glass.
6. **Shut lines as thin ribbons** on the body surface.

## 8. From the spec JSON to a hero-style station table

The hero tables are hand-written; our 83 cars each have the data to generate one. Fields already in
`assets/specs/cars/car_spec_NNN.json` (checked on 070):

| hero column | spec source | notes |
| --- | --- | --- |
| station y (length) | `art_px[1]` rows, `row_half_widths_px[row]` | 128 art rows → `z = -L/2 + row/art_h * L`, `L = size_px[1]/64` |
| `w_belt` | `row_half_widths_px[row]` (max 0.2656 on 070 = the model's own half width) | the top-view silhouette = the sprite's `station_half_widths_px` medians |
| `z_bot` (sill) | `profile.sill` (0.10) + `passenger_car_height()` | `car_height = clamp(passenger_car_height(width, profile.height), 0.20, 0.42)`; profile heights are fractions, not cells |
| `z_belt` | `profile.belt` (0.62) | fraction of the same height |
| `z_upper` / `z_roof` | `profile.win_top` (0.93), `profile.height` (0.68) | plus `parts.panels.roof.z0/z1` for the roof's own extent |
| `w_roof` / `w_upper` | `profile.top_scale` (0.78) × `w_belt`, refined by `glass.roof` band half widths (`glass.windscreen_band.half`, `rear_band.half`) | the sprite's glass band is the widest point of the greenhouse |
| `dy_top` (the hero's rake per station) | `glass.windscreen_band.arc` / `rear_band.arc` (per-row width fractions) and `windscreen_bow` | this is exactly the "curved front of the cabin" the user asked for: the arc lists are the plan-view curve of the screen |
| `dy_pillar` | `profile.rake` / `rear_rake` | where the roof starts |
| fender stations | `parts` (body/hood classes per row) + `wheels` (axle z, radius) | the arch radius in the hero is the wheel radius (`Z-Type` 0.425 m ≈ the 0.36 wheel in the spec's cells) |

So a generator `hero_stations(spec)` can emit the same 11–15 × 7..14 table the references hand-write, driven by
the sprite measurements we already trust (plan IoU, glass bands, profile fractions). That table would be a new
`build_car_hero` path (subsurf 1, see-through hull, inset glass), fed by the same spec — not a change to the
existing `build_car.py` loft, whose 83 models and audits are calibrated to the current arcs.
