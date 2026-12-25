# 08 — Street props, objects and vegetation

These have **no spec**: each Blender script carries its own measurements from the game's sprite art (or the map
layout) and writes its `.glb` straight into `assets/models/objects/` or `assets/models/vegetation/`.

## 1. Object numbering and the authoring contract

- **`obj_<N>.glb` — `N` is the game's object-definition index** (`Source/ObjectDefinitions.cpp`, the same numbering
  the original game uses: `obj_0` phone booth, `obj_2` bollard, `obj_21` road block, `obj_137` crane mast,
  `obj_142`/`obj_150` crusher ram/base, `obj_170`/`obj_255` traffic light, `obj_175` briefcase, `obj_200..210` + `218`
  weapon pickups, `obj_215..217` car weapons, `obj_228..240` powerup medals). The renderer asks for a model with
  `FindObject(objectIdx)`; a missing `.glb` falls back to the original sprite card/billboard.
- The loader tags by file-name prefix: `car_` car, `ped_` pedestrian, `obj_` object, `wpn_` hand weapon (kind 6),
  `tree_`/`bush_` vegetation.
- **Authoring space** for props and vegetation: glTF **x lateral, y up, z depth, front on −z**; origin at the bottom
  centre (the model stands where the sprite is: the lowest point on y = 0, the pivot = the ground contact point).
  Blender is Z-up and the exporter converts (`export_yup=True`): the scripts work in Blender space and use
  `to_blender(p) = Vector((p[0], -p[2], p[1]))` where they author in model space.
- **The shader turns glTF `(x, y, z)` into level `(x, −z, y)`** and rotates by the sprite's own angle; the game
  turns the model's front toward the road with the object's rotation.
- Sizes are in cells, read from the sprite's **opaque art** (25 × 29 px of a 32 × 30 canvas etc.): 64 px = 1 cell.
- Export: GLB, `use_selection=True`, `export_yup=True`, `export_apply=True`, `export_animations=False`,
  `export_extras=True` (only the materials the object really uses).
- Run them by hand (`build_models.py` also runs the last four; see [01](01-pipeline-overview.md) §6):

```sh
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_phone.py -- \
    assets/models/objects/obj_0.glb
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_traffic_light.py -- \
    assets/models/objects
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_crane_mast.py -- \
    assets/models/objects
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_props.py -- \
    assets/models/objects
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_tree.py -- \
    tree_0 assets/models/vegetation/tree_0.glb      # tree_0..2, bush_0..1
```

## 2. The objects (current files, measured from the GLB)

| file | builder | tris | materials | what |
| --- | --- | ---: | --- | --- |
| `obj_0.glb` | `build_phone.py` | 1 276 | `booth_cream, booth_dark, booth_display, booth_frame, booth_handset, booth_steel` | phone booth, a U-shaped alcove |
| `obj_2.glb` | `build_props.py` | 72 | `prop_concrete, prop_concrete_dark, prop_concrete_light` | concrete wall block (bollard) at the stairs |
| `obj_21.glb` | `build_props.py` | 144 | `prop_grey, prop_red, prop_white` | road barrier (striped bar on two A-frame legs) |
| `obj_137.glb` | `build_crane_mast.py` | 744 | `crane_base, crane_dark, crane_yellow, crane_yellow_dark` | the crane's tower, one cell tall |
| `obj_142.glb` | `build_props.py` | 252 | `prop_hazard, prop_rail, prop_steel, prop_steel_dark` | crusher ram (press piston) |
| `obj_150.glb` | `build_props.py` | 132 | `prop_grey, prop_hazard, prop_steel, prop_steel_dark` | crusher piston base/housing |
| `obj_170.glb` | `build_traffic_light.py` | 180 | `traffic_body, traffic_dark, traffic_lens_amber/green/red, traffic_panel, traffic_steel_dark` | signal housing with three unlit lenses |
| `obj_255.glb` | `build_traffic_light.py` | 56 | `traffic_lamp` | the one lit lens (colour from the instance) |
| `obj_175.glb` | `build_pickup.py` | 148 | `pck_brass, pck_brief, pck_brief_light, pck_dark` | mission briefcase |
| `obj_200..210, 215..218, 228..240` | `build_weapon.py` / `build_pickup.py` | 116–1 860 | `pck_*`, `pwr_*`, `wpn_*` | pickups, car weapons, medals — [07](07-weapons-and-pickups.md) |

### Phone booth (`obj_0`)

- The sprite (`code_obj1` 510..512, 32 × 30 px, opaque art 25 × 29 px) read at rotation 90 is a **U open to the
  south**: two side walls, a back wall with the handset, a wide cream payphone console (keypad, display, chrome
  coin plate/slot, return scoop, instruction plate, shelf), a ribbed dark floor. No roof and no floor plate.
- **Size**: **0.453 wide × 0.39 deep × 0.446 cells high** (~1.25 of a pedestrian), matching the sprite's opaque art
  as the map draws it (rotation 360 = 90°). The boxes are authored at an old size (0.484 wide × 0.457 deep × 0.62
  tall) and scaled by `DEPTH_SCALE, HEIGHT_SCALE, WIDTH_SCALE` + shifted in `add_box` — the model sits **off the
  object's centre** exactly as the art is off its canvas centre (glTF x (depth) −0.140625..+0.25, glTF z (width)
  −0.234375..+0.21875).
- **Orientation**: authored in the glTF space as the exporter writes it — **x is depth (front at −x, back wall at
  +x)**, y up, z width. The game's model shader turns glTF `(x, y, z)` into level `(x, −z, y)` and rotates by the
  sprite angle: the phone objects carry rotation 360 (90°), which maps local −x onto level +y (south). Building
  the open front on −x keeps the model turned like the sprite at every angle the map gives a phone.
- **Colours**: the frame and handset take their colours from the sprite at runtime (`ReadPhoneLook`): frame = the
  sprite's blue (66, 132, 206), handset = beige idle (206, 189, 173), orange on the ringing frames (the handset
  colour is sampled from the receiver's grip column, `kHandsetGrip`, 0.88..0.89 × 0.40..0.60 of the sprite box, so
  the gang remaps keep the art's colours). **Only the handset glows, and only when the phone rings**
  (states 164/177/179/181 → `mGlow` pulse 0.72–1.0; shader `uGlow` set only for `booth_handset`).
- Six materials since t578 (was 15), 1 276 tris (was 1 876): one ink band for the lettering, one key plaque, a
  5-point cord arc instead of a 30-ring helix.

### Traffic lights (`obj_170`, `obj_255`)

- Two game sprites (`code_obj1` 548 = 22 × 20 px, 549..551 = 18 × 4 px); `TrafficLight::Init` puts both objects at
  `zpos + 2`, so the head's base is the sprite's base: **origin = base (glTF y = 0)**, head rises 0.31 cells.
- **`obj_170`** — housing **0.344 × 0.312 × 0.14**, a lighter inset face panel, a bottom lip, a back mounting plate;
  three lenses at **y = 0.0625**, slots **x = −0.09375 / 0 / +0.09375** (red / amber / green from the driver's
  left) with **radius 0.042** (the sprite's 4-px bars = 0.030 read as bare dots from two cells up); 10-segment
  lenses with no hidden back caps.
- **No post** (t247): the signal hangs on the overhead gantry; the old pole stood in the middle of the road under
  every gantry signal. (An unused `traffic_steel` material was dropped in t578.)
- **`obj_255`** — the **lit lens**: single disc, material `traffic_lamp`, colour from the most saturated pixel of the
  sprite (`ReadTrafficLampLook`), glow via `uGlow`/`uGlowColour`; it sits **0.09375 cells in front** of the housing
  (`kFpThreeThirtySeconds`), and the hook (`frame3d.cpp` `PlaceTrafficLamp`) shifts it sideways to the lens the
  sprite offset names (0 red, 1 green, 2 amber). Two discs 0.86 R and 1.02 R (the outer slightly larger than the
  bezel so the lit lamp reads across the street), both backs omitted.
- The front (−z in glTF) is the side the approaching traffic looks at: the game's rotation turns −z to west at 270°,
  east at 90°, north at 180°, south at 0°.

### Crane mast (`obj_137`)

- The mast that holds the dock crane's raised arm (`Source/Cranes.cpp`, `crane_base_137`): lattice legs, frames,
  bracing, footing and the platform for the turntable. **One cell tall** (`MAST_HEIGHT = 1.0`; the quay up to the jib
  plane the arm is drawn at); tower half-section `TOWER_HALF = 0.34` (legs on a 0.68-cell square). The rest of the
  crane is the game's sprite art laid flat by `AddCraneArt`. It was a 5-cell tower before — too tall.

### `build_props.py` — crusher and road barrier

- `obj_142` crusher ram (1.00 × 0.875 footprint, 0.55 tall; the hazard chevron on the +z face the street sees — the
  game creates the four rams at 0/270/180/90 about the crusher's centre, each ram's −z presses in), `obj_150`
  piston base (0.66 × 0.72, 0.42 tall), `obj_21` road block (0.50 × 0.28, 0.32 tall), `obj_2` concrete block
  (0.5625 × 0.1875, 0.30 tall).
- t578: the road block's legs are slanted A-frames (`add_slanted_leg`) that meet the striped bar (the old vertical
  posts left a 2.7 cm gap — the bar floated); the crusher sill is inset 4 mm from the plinth/rail planes (no
  z-fighting); `export()` writes only the materials a prop uses; the unused `add_cyl()` is gone.

## 3. Vegetation (`build_tree.py`)

| file | what | tris | materials |
| --- | --- | ---: | --- |
| `tree_0.glb` | broadleaf — tile 219: radial fan of branches, trunk with seven limbs, leaf cards | 1 181 | `veg_bark`, `veg_leaf`, `veg_leaf_dark` |
| `tree_1.glb` | conifer — tile 220: stepped triangle of drooping boughs, whorls of sprays | 1 852 | same |
| `tree_2.glb` | palm — V-folded frond ribbons mapped across the palm-frond tile | 886 | same |
| `bush_0.glb` | low bush the player pushes through (`bush_11`) | 281 | same |
| `bush_1.glb` | taller moving bush (`moving_bush_123`) with a clear stem and a crown | 298 | same |

- Shapes and palette follow the game's own tree sprites (`REG2_3D_TILESHOT`, `bil` style): leaf ≈(64, 77, 38),
  shadow ≈(38, 48, 23), bark ≈(79, 64, 48).
- Leaf cards are cut out of `assets/atlases/veg.rgba` (`tools/atlas/veg_atlas.py`): tiles 0/1 broadleaf clusters,
  2 conifer spray, 3 palm frond; the palm frond tile maps bottom (leaflet base) to tip so the alpha test cuts the
  leaflet edges.
- Materials the renderer knows: `veg_bark`, `veg_leaf`, `veg_leaf_dark` (sRGB colours).
- Only a few small dark clumps inside the crown for mass; the cards do the silhouette. (Review 8's note that
  `double_card()` wrote two opposite walls in the same plane is a z-fight risk on two-sided passes — check before
  adding a card.)

## 4. Checking a prop

```sh
python3 tools/models/modelsheet.py --models assets/models --out /tmp/sheet --only obj_137 --size 420
python3 tools/models/render_model.py assets/models/objects/obj_0.glb --out /tmp/phone --views 4
python3 tools/models/modelsheet.py --models assets/models --out /tmp/sheet --only tree_0
```

In the game: `REG2_3D_TESTMODEL=<addons index>` shows a single model in front of the camera (the README example:
`REG2_3D_TESTMODEL=83` shows `obj_0.glb` — the index is `readdir` order, not the object number);
`REG2_3D_STATICDBG` prints the static-prop/pickup counts; `REG2_3D_PHONEDBG` logs the phone position.
