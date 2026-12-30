# 09 — Textures, materials, plan UVs and the runtime livery

A `.glb` in this project carries **no images**. The art comes from the game's own sprites at runtime, addressed by
UVs, or from the small tiling detail textures the repo generates itself. The **material names are the API**: the
renderer decides shader state, colour slot, door behaviour and glow from the name.

**Car UV contract in one screen** (details in §2–§4; the builder side in
[ai-car-manual/02-builder-api-and-bodystate.md](ai-car-manual/02-builder-api-and-bodystate.md) §5):

- the **only** writer of the car UVs is `bake_plan_uv()` in `build_car.py`; each face carries an int layer `uv_role`:
  0 = rule, 1 = panel (forced via `with forced_panel_uv():`), 2 = canopy glass reads the plan, 3 = plan (forced via
  `with forced_plan_uv():`);
- the UV square is split into six regions (`PLAN_UV_REGIONS`, inset `PLAN_UV_PAD = 0.008`): `plan` (0,0,.75,.75),
  `flank_l` (.75,0,.875,.75), `flank_r` (.875,0,1,.75), `rear` (0,.75,.45,1), `front` (.45,.75,.90,1), `roof`
  (.90,.75,1,1); the runtime draws each region from the car's own sprite sheet (the **car sheet**);
- `plan` UV = `(x/width + 0.5, 0.5 − z/length)`, flank/panel = `(y/top, 0.5 − z/length)`, roof = `(0.5, 0.5)`,
  front/rear = `(x/width + 0.5, y/top)`; `t = y/top` with `top = min(mesh top, width)`;
- the **top-down** faces wear the plan art, the **flank** faces the flank strip, the **roof** a flat colour (except
  `PLAN_ROOF_STYLES = ("fire", "taxi")` and the medicar/police rule), the **ends** the front/rear strips;
- `(-1, -1)` UV = "no sheet, take the material colour" (glass tint, chrome, trim, lamps, tyres on weapons);
- material names (`MATERIALS` order): `car_paint*`, `car_glass*`, `car_trim`, `car_chrome`, `car_lamp`,
  `car_lamp_rear`, `car_underbody`, `car_tyre`, `car_rim`, `car_bumper`, `car_beacon_*`, `car_paint_door_<n>`,
  `car_glass_door_<n>` …; the renderer keys shader state / colour slot / door behaviour off these names (this file
  §2 and [ai-car-manual/00-contracts-and-axes.md](ai-car-manual/00-contracts-and-axes.md)).

## 1. Where a colour comes from

| surface | colour source |
| --- | --- |
| car paint surfaces | the **runtime car sheet** of the car's sprite (per sprite, built at load; see §3) — plan, flanks, ends, roof sampled through the model's plan UVs |
| car glass (side/door panes) | flat glass tint from the car's colour slots (`(-1, -1)` UV) |
| canopy glass (`uv_role` 2) | the sprite's own glass band from the plan region |
| car trim / chrome / lamps / rim | the car's sprite palette slots (`CarSlot` in `models3d_draw.cpp`) |
| car bumper | UV island into our own `assets/atlases/details.rgba` (a moulded rubber bumper bar) |
| car tyre | cylindrical tread UV into `car_tyre.rgba` (tiling) + `uMatKind` 1 procedural sidewall/tread |
| car paint / trim grain | `car_paint.rgba`, `car_trim.rgba` tiling tiles bound per draw range (`uDetail` unit 11; `uCloth` carries the swing) + `uMatKind` 5 paint / 4 trim |
| ped materials | the ped sprite's palette (the 8 `PedSlot` slots: shirt, pants, skin, hair, shoes, sleeve, vest/outerwear, gear) + tiling `ped_skin/cloth/hair/leather.rgba` through `uCloth` |
| weapons / pickups | the `BASE_COLOUR` in the builder + glow via `uSelfLit`/`uGlow` |
| props | the `BASE_COLOUR` in each builder (booth frame/handset from the phone sprite by `ReadPhoneLook`; traffic `traffic_lamp` from the most saturated sprite pixel) |
| vegetation | `veg_bark`, `veg_leaf`, `veg_leaf_dark` + alpha-tested cards from `veg.rgba` |

Everything else (glass, chrome, trim, lamps, tyres on weapons, etc.) uses `(-1, -1)` UVs meaning "no sheet, take the
material colour".

## 2. Car material names (`build_car.py` `MATERIALS` order)

```
car_paint, car_glass, car_trim, car_chrome, car_lamp, car_lamp_rear, car_underbody, car_tyre, car_rim, car_bumper,
car_beacon_red, car_beacon_blue, car_beacon_amber,
car_paint_door_0..3, car_glass_door_0..3,
car_paint_door_0..3L, car_paint_door_0..3R, car_glass_door_0..3L, car_glass_door_0..3R,
car_chrome_door_0..3,
car_paint_turret, car_trim_turret, car_chrome_turret,
car_roofsign
```

- `car_underbody` is merged into `car_trim` before export (same state; fewer draw calls). `car_tyre` and `car_rim`
  stay separate on purpose (rubber vs the steel slot read from the sprite).
- A name containing `paint` wears the sprite sheet; `door_<n>` is parsed with `atoi`; `glass` + `door_<n>` is the
  door glass; `chrome` + `door_<n>` (t932) is bright metal that swings with that door (the Truck Cab's fuel tank); `turret` marks the rotating group (pivot = the `car_paint_turret` mesh's bounds); `car_roofsign` is
  lit on the taxi-light bit; `car_beacon_*` flash and light; a broken lamp dims because lamps have their own
  materials.
- **Ped names**: `ped_*` (the list and the outfit bits are in [06-peds.md](06-peds.md)); `ped_hair_*`, `ped_skin_f*`,
  `ped_lip_f*`, `ped_beard_*_f*`, `ped_sleeve_*` etc. are matched by prefix in `PedPartOf` / `PedWears`.
- **Weapon / pickup names**: `wpn_*`, `pck_*`, `pwr_*` (prefixes `PickupMaterials`), glow names `flame`, `coil`,
  `pwr_glow*`.
- **Prop / vegetation names**: `booth_*`, `traffic_*`, `prop_*`, `crane_*`, `veg_*`.

## 3. Car plan UVs and the runtime car sheet

### The model's UVs (`bake_plan_uv` in `build_car.py`)

Fixed atlas layout, each region inset by `PLAN_UV_PAD = 0.008`:

| region | u | v | what it samples |
| --- | --- | --- | --- |
| `plan` | 0 .. 0.75 | 0 .. 0.75 | the sprite from above (`x / width + .5`, `along = .5 − z / length`) |
| `flank_l` | 0.75 .. 0.875 | 0 .. 0.75 | the left side: height fraction (sill 0 → roof 1), along |
| `flank_r` | 0.875 .. 1.0 | 0 .. 0.75 | the right side |
| `rear` | 0 .. 0.45 | 0.75 .. 1.0 | the tail: across the width, height fraction |
| `front` | 0.45 .. 0.90 | 0.75 .. 1.0 | the nose: the same |
| `roof` | 0.90 .. 1.0 | 0.75 .. 1.0 | one flat colour: the middle of the sprite's roof band |

- The region is chosen per **face** from its rest-pose position and normal (the old shader rule, evaluated once):
  top faces and faces well inside the outline → `plan`; a flank face inside the rim band → its side's `flank`; a
  nose/tail face inside the end band → `front`/`rear`; everything else → `plan`.
- `forced_panel_uv(...)` tags the faces over the sprite's tyres (arch lips, `rounded_rail` mudguards, Beetle
  fenders) so they take the flank panel colour, not the plan's wheel pixels. `forced_plan_uv(...)` forces the plan
  (the Fire Truck's deck art, taxi checker, the bonnet of the wings); `BODY.wing_zone` paints the 1940s fender in
  the side lacquer and the bonnet in the roof colour.
- `PLAN_ROOF_STYLES = ("fire", "taxi")` — only these wear the sprite's plan art on the roof; every other car's roof
  samples the one flat roof colour (the sprite's roof shading stretched over 3D reads as patches).
- Canopy glass (`add_glass_panel(plan_art=True)` → `BODY.glass_plan_uv`) sets `uv_role` 2 and gets the plan UV of
  its (x, z) so the Schmidt/Stinger canopy reads the sprite's own glass band.
- The roof height used for the height fraction is `min(model top, model width)` — a roof aerial does not count
  (same cap in `CarSheetTexture`).

### The sheet the renderer builds (`port/3D/models3d_draw.cpp`)

- `BuildCarSheet()` / `UploadCarSheet()` / `CarSheetTexture()` build one sheet per sprite from the game's own
  recoloured sprite: plan = the analysed sprite at its art rect; flanks = the rim band by height + one panel colour
  per side; ends = the end band by height + one panel colour per end; the sprite's own outline ring is cleaned
  (`SpriteWithoutOutline`), wheel rows mapped away, the plan's glints pulled back (`SheetSmooth`), the lacquer
  blurred with a paint-weight normalised convolution while details stay sharp (t585).
- The sheet is built at the size of the first car that wears the sprite; cars sharing a sprite share the sheet.
- `REG2_3D_CARSHEET=0` — old shader plan path (`PlanUv`/`PlanRimUv`, rim/end/class textures) for an A/B;
  `REG2_3D_CARSHEETDBG=1` writes each sheet to `/tmp/carsheet_NNN_WxH.rgba` (format: "RGBA", u32 w, u32 h, then
  w*h u32 0xAABBGGRR). (Its reader, `car_sheet_dump.py`, was removed on 2026-12-27; the viewer's livery sheets come from `tools/models/carsmith/lacquer.py --sheets`.)
- The shader's glass faces with a UV (`uGlass > 0.5`, `vUv.x >= 0`, `uPlanTex < 0.5`, `uHasTexture > 0.5`) take the
  sheet's texel instead of `uColour`.
- `uMatKind`: 1 tyre, 2 headlamp lens, 3 tail lens, 4 trim, 5 paint (procedural flake grain ±2.75 % on paint);
  damage/soot (t566+) use `vPaintLocal * uScale` with the per-instance `uSeed`.

### The runtime livery library (`port/3D/car_livery.{hpp,cpp}`, t793/t805)

The paint and detail layers of the sheet come from a standalone library:

- `PortCarLivery::Analyze` scans one sprite: paint candidates (colour filter + class-map glass/chrome/trim/lens
  vetoes), deterministic k-means in chroma + log2-luminance, merging of same-colour shade clusters, **up to 4
  livery segments** with median colours, a per-pixel label map (paint segment or detail), paint/detail maps, a BFS
  fill of the nearest segment, region colours for the sides (rim band), the top/plan, the front and the rear.
  Details = every opaque pixel that is not livery paint.
- `ColourAt` (bilinear labels), `IsLiveryColour`, `PaintWeightAt` / `DetailWeightAt`, `SharpenDetail` (5-tap unsharp
  on detail pixels of the Lanczos-upscaled sprite, reach `scale/2`).
- In livery mode the sheet's plan texels take their own pixel's segment colour, flanks take the row's side segment
  colour, nose/tail bands flatten livery pixels to the front/rear segment, the flat roof is the top segment.
- Switches: `REG2_3D_CARLIVERY=0` (old single-colour sheet), `REG2_3D_CARSHARP=0` / `REG2_3D_CARSHARPAMT=<0..2.5>`
  (detail unsharp), `REG2_3D_CARSEGDBG=1` (`[carseg]` lines). `REG2_3D_CARLIVDUMP=<folder>` writes one analysis dump
  per sprite (`LIV1` format; its fleet report script was removed on 2026-12-27).
- Example: Medicar (sprite 29) splits into cream (top/front/rear) and red (sides); other sprites get 1–3 segments.

### Seeing the sheet offline

```sh
python3 tools/audit/car_sheet_dump.py --out /tmp/reg2-livery              # all 83 cars (runs the game per car)
python3 tools/audit/car_sheet_dump.py --out /tmp/reg2-livery --cars 0,56 --skip-existing
python3 tools/models/modelviewer.py --livery /tmp/reg2-livery             # viewer: L / Livery toggle
python3 tools/audit/car_livery_fleet.py <REG2_3D_CARLIVDUMP folder> [--sheet fleet.png]
```

`car_sheet_dump.py` starts the game on the model test stand (`REG2_3D_TESTMODEL=1`, `TESTCAR`, `TESTSKIN`), one car
per run, at `--scale 16`, and stores `livery_<sprite>.rgba` (named by the spec's `sprite`) — the viewer looks it up
by the car's sprite index.

## 4. Detail textures (`assets/atlases/`)

| file | size | source | used by |
| --- | --- | --- | --- |
| `details.rgba` | 128 × 64 | `tools/atlas/detail_textures.py` | `car_bumper` (whole sheet: u across the bar, v underside→top) |
| `ped_skin.rgba`, `ped_cloth.rgba`, `ped_denim.rgba`, `ped_knit.rgba`, `ped_hair.rgba`, `ped_leather.rgba` | 256 × 256 | `detail_textures.py` | ped tiling detail (`uCloth`; one tile = 1/UV_DENSITY of the model's metres, 6.25 cm; `UV_DENSITY = 16`) |
| `car_paint.rgba`, `car_tyre.rgba`, `car_trim.rgba` | tiles | `detail_textures.py` (t599) | car tiling detail (`uMatKind` 5/1/4) |
| `veg.rgba` | 2 × 2 tiles | `tools/atlas/veg_atlas.py` | vegetation leaf cards (tiles 0/1 broadleaf, 2 conifer spray, 3 palm frond) — alpha test `texel.a < 0.4` |

`.rgba` format (the model shader's sheet loader `PortMipTexture::Load`): magic `b"RGBA"`, u32 width, u32 height,
then rows top first, each pixel R,G,B,A (`tools/atlas/atlas_to_rgba.py` converts PNGs to it). The port has no PNG
decoder on purpose.

## 5. Authoring atlas pages (measurement only)

Needed only to re-measure sprites (`cars.py`, `spritescan.py`, `modelsheet.py --cars`, `weapon_sheet.py --atlas`,
`car_sheet_dump` etc.):

```sh
REG2_3D_DUMPATLAS=/tmp/gta2-atlas ./reG23D                       # from the running game
python3 tools/atlas/build_atlases.py --dump /tmp/gta2-atlas --out "$GTA2_DIR/addons/atlases"
```

`build_atlases.py` writes the per-run pages (`car_body`, `car_door`, `car_damage`, `ped_stand`, `ped_lie`, …) as
`.png`/`.rgba`/`.json`; the two sheets the 3D pass loads by name (`ped`, `car`) are the base palette only at scale 1.
Other atlas tools: `ped_atlas.py` (all 3 blocks × 53 palettes × 158 frames), `player_atlas.py` (the hero), 
`weapon_atlas.py` (HUD icons `user_085..` against the `code_obj1` pickups), `tile_atlas.py`, `tile_relief_sheet.py`,
`atlas.py` (the shared car-atlas reader, `PIXELS_PER_CELL = 64`, alpha ≥ 0x80 solid).

## 6. Rules and traps

- **A face that is not painted carries `(-1, -1)` UV.** Any other value sends the shader hunting in the sheet.
- **Do not sample the plan on shoulders or end walls**: the sprite's top-down windows would show there —
  `bake_plan_uv` sends steep shoulders to the flank and the rim/end bands to their panels.
- **The roof is flat colour** unless `PLAN_ROOF_STYLES` names the style.
- **`PLAN_UV_PAD` keeps bilinear taps inside their region**; the sheet's own `kSheetPad` margin edge-extrudes each
  island (the `.glb` UVs do not change when the pad does).
- **A sprite is recoloured per remap** (gang cars, police): the sheet is keyed per sprite (the same sprite shared by
  burnt cars at different sizes shares its sheet) — don't cache per car model.
- **`isClassGlass`** in `carparts.py` prevents lacquer on windows; `PortCarLivery::Analyze` has its own glass veto.
- **Glow is decided by name** (`flame`, `coil`, `pwr_glow*`) and per material in `PickupGlow`/`PickupSelfLit`;
  `uGrime` is off for pickups.
- When a material name changes, update the renderer's name parsing **and** the builder **and** (if it is a car
  material) the audit's `REQUIRED`/`OPTIONAL` lists.
