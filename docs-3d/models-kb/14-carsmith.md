# carsmith — the car builder

`tools/models/carsmith/` draws all 83 vehicles from their sprite measurements (`tools/specs/cars/car_spec_NNN.json`)
in plain Python + numpy, without Blender: about a second a car, some six seconds for the fleet. It replaced
`tools/models/blender/build_car.py`, which is gone (git history has it).

```
python3 tools/models/carsmith/build.py                 # the fleet -> build/carsmith (the game does not read it)
python3 tools/models/carsmith/build.py --only 12,51    # a few
python3 tools/models/carsmith/build.py --install       # -> assets/models/cars, what the game's build copies
```

A normal game build (`tools/build3d.sh`, `tools/build-release.sh`) does the last step by itself: the CMake target
`reg2_cars` rebuilds `assets/models/cars` whenever a file of the generator, `lacquer.json` or a car spec changed, then
`reg2_assets` copies the folder next to the binary. A `.glb` there that was edited by hand is overwritten by that;
`-DREG2_BUILD_CARS=OFF` leaves the folder alone. Without Python + numpy the build warns and copies what is there.

## The one hard rule: the sprite is the footprint

The collision box and the top-down mode belong to the sprite, so the model follows it and never the other way round.
`footprint.fit` is the last step of every build:

- length and width equal the sprite's (`size_px / 64` cells);
- the sides of the shell are pulled onto the measured outline station by station;
- a truck's load, the trailers and the rail stock are flat boxes that would buckle, so they carry a skirt drawn along
  the outline (`trucks.apron`) and only the cab in front of `load_z` is pulled.

Slab-sided vehicles (family `van`, everything in `trucks.py`) get `Outline2D(slack=1.2)`: the side may stand up to
1.2 px outside the drawn edge to run straight. Followed to the pixel, the one-pixel steps of the art turn a van's wall
into corrugated iron, which only shows in the game's light. Passenger cars get 1.0 px (`calm`).

The axles stay where the game's table puts them. If one is too close to the end of the car, the nose gets shorter, then
the wheel smaller (to 86 %), and only then does the axle move: car 45 by 0.094 cell, car 7 by 0.080, car 26 by 0.040.

## Height

`H` in `styles.py` is true to scale, which looks squat from the game's camera. `styles.GROW` (1.20) makes every passenger
car taller than its `H`, `GROW_WHEEL` (1.08) enlarges the wheels with it. Vans, trucks and rail stock are stretched above
the axles instead (`vehicles.taller`, 1.15) and never pass `TALLEST` = 0.95: one block of the map is 1.0. The tallest is
the bank van with 0.87.

## Side windows

- The side of the cabin is one shallow arc in plan (`Hull._glass_house`). It used to follow the waist of the outline, which bent the glass.
- `footprint.fit` gives everything above the belt only the smoothed part of its pull.
- All panes of a side share a straight sill and one eased upper line (`Car._glass_band`, `win_ease`); the door tops run parallel to it.
- Buses: `panes` is the wanted width of a pane; a door is one pane, the stretches between doors are divided evenly.
- `Hull._ends` reads the width of the flank where the lattice lands after bending round the ends. Without it tails have a hollow in front of the corner.

## Cloth tops (Land Roamer, 22 and 30)

`canvas=<bays>` makes roof, sides and back of the cabin the material `car_canvas`. Its name must not contain `paint`: the renderer
would give it the lacquer's gloss. `side_open` are the rows where the cloth is cut away over the half doors. The extra `spare` is the wheel on the tailgate.

## Rear windows

The roof arches over the rear panel, so a pane as wide as the panel is a half moon with two sharp horns. `_rear_light` in
`car.py` ends the pane where `rs_side` of its middle height is left and rounds the corners; `rear_flat` flattens the roof
towards the pane so that it can stay wide.

## Doors

Spans, hinges and slides come from the spec (`door_art`). Two things in `styles.py` override it where the opening frames
(`atlas_car_open`, `open_<car>_d<door>_f1..4`) show something the spec has no word for:

- `gull=dict(x=, angle=, taper=, whole=)` (`whole`: side window and roof pane are one piece of glass, as the sprite draws it): the leaf takes its piece of the roof along and turns about a line `x` cells from the
  centre line (extras `hinge_x`, read in `port/3D/models3d.cpp`). Schmidt (36), whose rear pair tapers, and Benson (35).
- `cone=(row, curve, tip)`: the cabin narrows to a point behind that row, seen from above (Schmidt).
- Never move a door by hand: the doorway is the sprite's, and windows, pillars and roof are fitted round it. If a door looks wrong,
  check its measurement first (`_doorway_rows` in `tools/cars/spritescan.py`); then `spritescan.py doors --dump build/atlas-dump --out
  tools/specs/cars/doors.json` and `cars.py --refresh-doors tools/specs/cars`.
- `fold=True`: doors that fold in two (Karma Bus, 86; the frames show a V). The leaf gets a pane in each half and the extras
  `motion = "fold"`, `fold` = half its length; `models.vert.glsl` turns the outer half back at the fold (`uDoorLift` < 0).
  A leaf with `hinge = "rear"` turns the other way about (`mTurn` in `models3d_draw.cpp`), or it would open into the body.
- `rail_line=`: height of the rail a sliding door runs on. On the vans (67, 68) the rear door runs forwards.
- The rear leaves of the Bank Van and the Box Truck open to 115 degrees, the others to 90 (`rear_doors` in `trucks.py`).
- `door_swing=`: the spec says "lift", the frames show an ordinary door on its front edge: Wellard (1), Furore GT (83).

## Vans and buses

A van is a box: both sides run parallel (`_glass_house` in `hull.py`), `straight` keeps the roof's width from end to end,
`roof_exp` flattens the roof and leaves a small radius at its edge. Total heights in cells: Van .49, SWAT .62, TV Van .65
with its dish, Bank Van and Pacifier .66, Karma Bus .68, Bus .71, Ice-Cream Van .79 with its cone. `H` in `styles.py` is
before `vehicles.taller`, which makes everything above the wheels 1.15 times as tall.

## Files

| file | what it does |
| --- | --- |
| `styles.py` | **start here**: `BASE` <- `FAMILIES[family]` <- `CARS[id]`; windscreen, roof, bonnet in the sprite's art rows |
| `trucks.py` | trucks: `ROWS` (cab + load); `WHOLE`: tanks, trailers, rail stock |
| `hull.py` | `Outline2D` (the silhouette), `Hull` (the body as one smooth grid: FLANK, DECK, WALL, TOP) |
| `car.py` | cuts windows, doors, arches out of the hull; frames, gaps, interior; hangs the parts on |
| `parts.py`, `extras.py` | lamps, bumpers, wheels, mirrors, grilles / light bars, beacons, taxi signs, wings, guns |
| `footprint.py` | the rule above |
| `lacquer.py`, `lacquer.json` | the paint: which colours a car has and where in its sprite each is read |
| `decals.py` | the markings: checkers, stars, belts, stripes, as geometry |
| `emblem.py` | the patch on the roof for a gang's emblem |
| `slim.py` | takes out the points a flat or evenly bent face does not need |
| `uv.py` | which cell of the paint strip a face uses |
| `core.py` | meshes, signed distance cuts, sweeps, lathes, the GLB writer |
| `preview.py` | a quick render without the game |

## What the renderer expects

One node, one mesh, a primitive per material. The material's name picks its colour slot (`car_paint`, `car_glass`,
`car_trim`, `car_chrome`, `car_lamp`, `car_lamp_rear`, `car_tyre`, `car_rim`, `car_bumper`, `roofsign`, `beacon_*`);
`*_door_<n>` parts move with the `extras` on the material; `*_turret` parts turn round the centre of
`car_paint_turret`. A uv of (-1, -1) means "the material's colour".

## Paint: lacquer and markings

The sprite is not projected on the body. Two layers instead:

1. **Lacquer.** `car_paint` carries `extras.lacquer`, a list of flat colours. An entry is either three numbers (a fixed
   rgb, 0..1) or a list of u, v points inside the sprite's opaque rectangle (v = 0 at the tail). The game averages the
   sprite at those points (`CarLacquerTexture` in `port/3D/models3d_draw.cpp`), in the variant the car wears, so a
   remapped car gets its remapped colour. Colour i of N sits at uv ((i + .5) / N, .5).
   The gloss is a clear coat in `port/3D/shader/models.frag.glsl` (sky, roofline and sun reflected over the lacquer).
   It takes light from the colour underneath instead of adding to it, so the colour stays the sprite's; a dent dulls it.
2. **Markings.** `decals.py` draws them as faces 0.0016 cell above the lacquer, each with a colour of its own. A piece
   that lies on a door belongs to the door and opens with it.

`PAINT` in `lacquer.py` names the colours: `body` is the default; `hood`, `roof`, `boot`, `nose`, `flank`, `wall`
recolour a zone of the shell; `cabin` is the pillars and window frames: with `roof` it makes a hardtop of its own colour.
The sprite draws that roof the same grey in every colour variant on six cars: Beamer (5), Minx (13), Morton (39),
Maurice (40), Arachnid (44), T-Rex (57). The other names are used by loads and markings. A colour is the plain
average of its paint, shade and highlight included; the body's is taken from every pixel that changes between the 38
colour variants of the sprite, which is exactly the lacquer. After changing where a colour is read,
run `python3 tools/models/carsmith/lacquer.py --atlases build/atlases` to renew `lacquer.json`
(`--sheets DIR` writes the colours for `modelviewer.py --livery DIR` and `preview.py --livery DIR`).

Models that share a sprite (23-26 and 85, 14 and 84, 67 and 68) must have the same colour list: the game keeps one
paint strip per sprite variant. These models need a binary with `CarLacquerTexture`; an older one paints them wrongly.

## Damage

The game marks damage with five bits (`mDamagedAreas` 0..4: rear right, rear left, front left, front right, windscreen)
and patches a delta over the car's sprite for each. `damage.py --sty ste.sty` compares every car's whole and patched
sprite and stores two maps per bit in `damage.npz`: `depth` (where the metal folds, dark lines deeper, light ones ridges)
and `tone` (how much darker or barer the paint gets). `build.py` reads them at the vertices and splits the long edges
where metal folds (`refine`). They travel in the skinning attributes, which a car does not use: `WEIGHTS_0` = depth of
bits 0..3, `JOINTS_0` = tone of bits 0..3 (128 = unchanged), its high bytes = depth and tone of the windscreen bit.

- `models.vert.glsl` moves the vertices, `crush` in `damage.py` is the same formula for the previews: change both.
- The sprite's outline stays the same when it is damaged, so the metal goes down and hardly sideways.
- No bit, no dent. 11 vehicles have no damage art in the game (the wrecks among them) and do not fold.
- The windscreen bit cracks only the panes that look ahead.
- Do not write `COLOR_0` into an installed car: `models3d.cpp` folds it into the normals (it is for previews only).
- Look at it: `build.py --only 18 --out DIR --damaged 0x1F` and `preview.py`, or in the game
  `REG2_3D_TESTMODEL=1 REG2_3D_TESTCAR=18 REG2_3D_TESTSKIN=16 REG2_3D_TESTLAMPS=0x1F` (the bits).

Wrecks carry `extras.burnt`: no clear coat, and rust in patches from `models.frag.glsl` (`uMetal` -1).

## Gang emblems

The game hangs an icon object (287..293) over a gang's car. The model has a patch for it, material `car_emblem`: a copy of
the finished roof's own triangles, 0.0026 cell above them, so it dents exactly as the roof does. A sheet with a mesh of its
own let the metal through on a dented roof. `Instance::mEmblemKey` and `CarEmblemTexture` (`models3d_draw.cpp`) lay the icon
into it, whole and in its own proportions, in the 3D view only; the top-down view keeps the game's sprite. Rows of its own:
`emblem=(row, row, half width)` in `styles.py`. No patch, hence still the floating card: 6, 23-27, 36, 54, 55, 59-61, 65,
66, 85 and the wrecks.

## Fewer triangles

`slim.py` collapses edges after the build (at most 0.00045 cell off the surface, 5 degrees of the shading); rims, creases
and colour borders stay. `damage.refine` then splits an edge only where the damage map leaves the straight line along it.
Relief shallower than that disappears: raise it, or change `TOL`.

## Cabin, and what is ready for interiors and VR

Nothing here is a cockpit view yet. What the models already carry for one:

- `car_trim_cabin`: seats, dashboard, wheel and lining, apart from the body. With `extras.enclosed` (all but the cars with
  cloth tops or open sides) the renderer leaves it out until a door opens or the eye is inside the car's radius. That holds
  as long as the glass is opaque: clear windows need the flag gone.
- node `extras.cockpit`, in cells, model axes (+x right, +y up, nose at -z): `seats` (cushion tops, the driver's first),
  `eye` (the driver's), `wheel` (its centre), `wheel_axis` (towards the driver), `wheel_r`. The game does not read it yet.
  65 vehicles have it; not 6, 54, 55, 59-61, 65, 66 and the wrecks.
- The points go through `Mesh.map_points` with the metal. Code that moves `mesh.parts` by itself must move
  `mesh.anchors` too, as `vehicles.taller` does.

To do, in this order: read `cockpit` in `models3d.cpp`; clear glass; a real interior in `car_trim_cabin`, with the wheel a
part of its own so that it can turn; a cockpit camera on `eye`; only then stereo (two eyes, head pose, a frame rate that
holds, menus on a plane in the world). Seats and eye are placed by rule: look at each car before relying on them.

## Glass and hardware

The official renders (Cop Car, Wellard, Z-Type, Benson, Michelli Roadster, Taxi Xpress) set the look: low, square cut
glass behind thick pillars and heavy, plain metal. In `styles.py`:

- `win_r` / `screen_r` / `rs_corner`: corner radius of side, front and rear panes. `ws_band` = the share of the
  windscreen panel left as metal under and over the pane (vans and trucks .24/.15); `side_sill` and `rail` do the same
  for the side windows. The head of a windscreen is level, whatever the crown of the roof does.
- `core.trim(sub=3)` and the corner test in `core._fair` keep a corner a corner; with coarser cells or plain smoothing
  every pane came out as an egg.
- `kit`: names from `details.py` (visor, cowl, hinges, cap, board, spear, side_louvres, bonnet_louvres, rib, hooks,
  grab, west, markers, blocks, rivets). Hinges stay with the body; a spear is cut at the doors and moves with them.
- `lamp_size`, `grille_size`: scale the front lamps and tall grilles of a whole family. Lamp kind `square` = Benson.
- A forties or fifties bumper deeper than about .015 pushes the plan overlap of some cars under carcheck's .90. Make
  it taller, not deeper.
- What lies on a panel needs .002 cell of air: slim.py may move either surface by .00045.

## Checks after a change

```
python3 tools/audit/carcheck.py --cars build/carsmith     # plan, doors, windows, posts, tyres: 0 flagged
```

`audit_car_models.py` (`--doubles`, `--overlaps`) reads `assets/models/cars`; its `CARS` constant names the folder.
Look at the result in the game as well (`REG2_3D_TESTMODEL=1 REG2_3D_TESTCAR=<id> REG2_3D_TESTSKIN=<sprite>`): the
wavy walls passed every audit and were only visible there.

State on 2026-12-28 (83 cars): 2,041,569 triangles (2,223,793 before `damage.refine` judged what the shader does and left the cabin alone), 64,000 of them in cabins that are not drawn while the doors are shut; length and width equal the sprite's (the wrecks up to
0.004 cell narrower, their panels are bent after the fit); outline overlap (IoU) 0.959 on average, 0.901 at worst (the
flat wagon, 61), against 0.958 and 0.904 for the Blender fleet; carcheck 0 flagged; 0 doubled triangles. Nine vehicles
"overhang" in `audit_car_models.py`: buffers, landing legs, smokestacks and the tow frame, all meant.

## The lattice under the windows

The wall of the cabin has 8 rows (`rows` in `styles.py`, third number; 4 until 2026-12-28). With 4, the window's upper
edge, the door's shut line above it and the roof rail fell into one cell: frames came out wavy and the shut line broken.
The door's top runs half way up the rail (`door` in `car.py`). `rs_side` below .66 widens a rear pane on a strongly
arched roof (12, 46, 62). Wheels are lathed with 24 sides.

## Known limits

- Miara (37): a round patch of paint shows over the rear louvre in the game, not in the previews. Cause not found.
- Trailers 55, 65 and 66 stand on their rear axle and landing legs; the table's front axle has no wheels.
- `--overlaps` still counts coplanar pairs inside `car_paint`, mostly on the food vans' boxes: same colour, not visible.
  Splitting the faces for the damage multiplies the count (4,390 on 2026-12-27) without adding a new overlap; the audit takes minutes, run it per car in parallel.
