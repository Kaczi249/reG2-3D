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
`reg2_cars` rebuilds `assets/models/cars` whenever a file of the generator, `lacquer.json`, `roof.json`, `sprite.json` or a car spec changed, then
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

## The glass house is traced, not guessed (`trace.py`, `roof.json`)

Seen from above a sprite's roof is a lit dome inside a dark band: the side glass, its inner edge the roof rail, its
outer edge the cabin's foot. `trace.py` reads both at every art row between the two screens and stores them in
`roof.json`; `styles.resolve` hands them to the hull as `st["plan"]`, and `hull.py` runs the cabin's foot (`G`) and the
roof rail (`roofw`) through them. Before that `cab` and `roof` were one number a car, read at the middle of the band and
at half the roof's brightness: every roof was a rectangle and one to three columns too narrow. Now a roof that is an
oval in the sprite is one in the model. `cab` and `roof` in `styles.py` only say where to look; a row that lies far from
them (a light bar, a taxi sign) takes its neighbours' values. Not traced, hence still on their numbers: the Cop Car
(12), GT-A1 (19), the U-Jerk Truck (69), the Schmidt (cone), vans, jeeps, trucks and wrecks.

```
python3 tools/models/carsmith/trace.py --atlases build/atlases     # after changing ws, rs, cab or roof of a car
python3 tools/models/carsmith/compare.py out.png 8,42,70 --cars build/carsmith
```

`compare.py` is the check for "does the model lie about the sprite": the sprite, the model from straight above at the
same scale, and the model's edges drawn over the sprite (cyan glass, yellow outline, magenta rails and valleys).

The Bug (8) and the Big Bug (38) are beetles: one arch from the windscreen's head to the rear bumper (`roof_peak`,
`rear_h`, `boot_h`, `boot_arch`, `base_round`), a domed roof (`roof_exp` 2.3) and a nose that falls away between the wings.

## Height

`H` in `styles.py` is true to scale, which looks squat from the game's camera. `styles.GROW` (1.20) makes every passenger
car taller than its `H`, `GROW_WHEEL` (1.08) enlarges the wheels with it. Vans, trucks and rail stock are stretched above
the axles instead (`vehicles.taller`, 1.15) and never pass `TALLEST` = 0.95: one block of the map is 1.0. The tallest is
the bank van with 0.87.

Nothing thin may stand far over the roof: on a ramp the car leans with the road, and under a low deck a stack that is
.18 over the cab goes through the ceiling the cab clears. The truck cabs' stacks (63, 64, 73; `trucks.tractor`) end .02
over the roof and stand clear of the .422 a trailer's corner can sweep round the hitch.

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
| `car.py` | cuts windows, doors, arches out of the hull; frames, gaps; hangs the parts on |
| `interior.py` | everything behind the glass |
| `parts.py`, `extras.py` | lamps, bumpers, wheels, mirrors, grilles / light bars, beacons, taxi signs, wings, guns |
| `footprint.py` | the rule above |
| `lacquer.py`, `lacquer.json` | the paint: which colours a car has and where in its sprite each is read |
| `sprite.py`, `sprite.json` | the sprite read into panels, screens, lit colours, split windscreen |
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
   The roofline is the real one: `SetCarSurroundings` (`frame3d.cpp`) reads the height of the houses in eight
   directions and the deck overhead from the map, and the same numbers say how much sky lights the car. Lamps show as
   glints (`gCoatLamps`). With MODERN LIGHTING off there is no coat, no chrome and no mirror in the glass.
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

### The sprite reader (`sprite.py`, `sprite.json`)

`python3 tools/models/carsmith/sprite.py [--only ids --show] [--sheet out.png]` reads every car's sprite into `sprite.json`:

- **Lacquer** is a pixel whose chroma (rgb minus its luminance) changes over the 38 colour variants (deviation above 20).
  Plain deviation marks everything: a remap also tints glass and chrome.
- **Screens** are runs of rows without lacquer in a band 2 to 7 pixels off the centre line; they split the lacquer into the
  panels `roof`, `hood`, `boot`, `flank`. Each panel gets 48 sample points from its lit pixels (50th to 92nd percentile of
  luminance) and a `tone` (its brightness relative to the roof).
- **Split windscreen**: `split.rise` is how far the windscreen's centre column rises towards the frame's brightness. From .9
  `styles.resolve` gives the car `split_front` (a post down the middle), unless its row sets one.
- `ok` (`trusted`) holds only for the plain car families whose read windscreen lies within 3 rows of the style's and whose
  tones are sane. Only those use the reading.

A car without a `PAINT` entry and with an `ok` reading takes its colours per panel (`("panel", name)`): the roof its own, the
bonnet, boot and body theirs mixed half and half with the roof's points (`TOWARDS_ROOF`). Other cars without an entry read
the lit half of all their lacquer.

Heights are not read from the sprite: a roof is drawn as a flat bright plateau with a dark rim, and the art is lit from one
end, so brightness does not order the panels by height. Heights stay in `styles.py`.

**Lacquer lift.** The sprite is drawn already lit, and the scene lights the model again: a roof came out at about 0.3 of its
sprite's colour, olive where the sprite is yellow. `models.frag.glsl` therefore multiplies the lacquer's albedo by 1.75 and
moves it 1.28 away from its own grey (the reflections lay a pale veil over it). Measure with the test stand from above
(`REG2_3D_TESTCAR`, `REG2_3D_TESTSKIN`, `REG2_3D_TESTSKINREMAP`, `topdown on`) beside `view 2d`, at hour 13.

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
and colour borders stay. The limits are per material (`CLASSES`, `limits(name)`): lacquer, glass, cloth, emblems and lamps
keep the tight ones; the cabin's seats, lining, carpet, roof, panels and rubber take four times the distance and 15 degrees,
the rest of the cabin and the hardware lie between. The seat pads and the swept outlines are also built coarser at the
source (`interior.pad`, `core._thin`). The fleet is about 2.82 million triangles (3.28 million before). `damage.refine` then splits an edge only where the damage map leaves the straight line along it.
Relief shallower than that disappears: raise it, or change `TOL`.

## Cabin and clear windows

`interior.py` furnishes every car with a cabin (`Car.cabin` calls `furnish`): lining, seats, dashboard with gauges and radio,
steering wheel and column, pedals, gear and hand brake levers, mirror, visors, door panels. Special ones: the police cage and
the taxi's partition and meter, the limousines' lounge, the ambulance's ward, the troop carrier, the buses' saloon.

- Colours are the material's own, not the sprite's: `SETS` (seat, second, dash, panel, roof, carpet), `FAMILY` and `CAR` pick one.
- Materials all start with `car_trim_cabin`. `_wheel*` is the steering wheel alone (rim, spokes, hub) and turns in the
  game about `cockpit.wheel`: nothing else may use that material. Meant to move: `_needle`; `_door_<n>` goes with the door.
- `trim_outside` drops what would stick out of the body. `damage.refine` splits the lining and the roof as finely as the metal
  over them: with their own coarse vertices they came through a crushed roof.
- **The steering wheel** (turn 1025): `trim_outside` skips it, or a low windscreen cuts a piece out of the rim. `wheel_place`
  moves it back, down and sideways until the whole rim is inside the body, at most `ARM` (.092) ahead of the seat so the hands
  reach it; the dashboard is built afterwards, where the wheel ended. `wheel_of` / `round_wheel` keep it round and rigid when
  `fit` or `taller` stretches the car: use them around any new stretch.
- `cabincheck.py` flags a gap in the rim (`GAP`, degrees), an oval one (`OVAL`) and one too near the body (`ROOM`).
- node `extras.cockpit`, in cells, model axes (+y up, nose at -z): `seats` (where people sit, the driver's first), `eye` (the
  driver's), `wheel` (its centre), `wheel_axis` (towards the driver), `wheel_r`. The game reads `seats` and `wheel`.
- **The driver sits at +x.** The level is left-handed, so model +x is the car's left on the screen, the side of door 0 where the
  game's driver gets in. A Blender view shows it mirrored. `places` builds the driver's station (dash, dials, wheel, levers,
  pedals, visors) at -x as in a drawing and mirrors it as one piece at the end.
- `pane_foot` + `perch`: in vans and trucks the front seats rise until the eyes are in the side window. `taller` stretches those
  cabins by 1.15 and the people not, hence `EYE / 1.15`. `settle` moves rear seats forward and down until a head fits under the
  roof and drops a seat where none does, so some coupes have a rear bench but only two `seats`.
  65 vehicles have it; not 6, 54, 55, 59-61, 65, 66 and the wrecks.
- The points go through `Mesh.map_points` with the metal. Code that moves `mesh.parts` by itself must move
  `mesh.anchors` too, as `vehicles.taller` does.

**In the game** (`models3d_draw.cpp`): a car with a cabin is drawn without its panes, the panes follow after everything solid,
farthest car first. `uGlass` = 1 + how clear; `models.frag.glsl` turns film, reflection and cracks into one colour and alpha.
Reach 15 cells, clearing over the last third; beyond it the old dark glass and no cabin (`extras.enclosed`). Android: off.
`REG2_3D_CLEARGLASS=<cells>` sets it, 0 = never. Cabin colours are lifted (`pow .72`): only ambient light is left in there.

**People** (`frame3d.cpp` `AddRiders`): `Car::mDriver` and `mPassengersList` are only read. A body goes on its seat at scale .95
(`kRiderScale`, `kSeatHeight` = `RIDER`, `SEAT` in `pedclips.py`), leans with the car and wears no helmet. A taxi's fare sits in the
back. All ambient traffic shares one Ped, so its look is picked by the car's id. `Instance::mHost` ties a body to its car: colour
pass only, no reflections, and only within the reach of the clear glass. Nobody in a wreck or in the top-down view.
`REG2_3D_TESTRIDERS=<n>` fills n seats of the test car.

**The steering wheel turns** (turn 1025, `frame3d.cpp` `CarSteering`): the angle comes from `CarPhysics::mPointingAngRad`, eased,
up to 1.5 rad. `models.vert.glsl` turns the wheel's vertices (`uAttach` 2) after the dents. The driver's hands go to the rim by
two-bone IK (`HoldWheel` in `models3d_draw.cpp`) and follow it for .62 of its angle.

To do: moving needles.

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

State on 2026-12-28 (83 cars): 3,267,465 triangles (2,041,569 before the cabins were furnished); length and width equal the sprite's (the wrecks up to
0.004 cell narrower, their panels are bent after the fit); outline overlap (IoU) 0.959 on average, 0.901 at worst (the
flat wagon, 61), against 0.958 and 0.904 for the Blender fleet; carcheck 0 flagged; 0 doubled triangles. Eight vehicles
"overhang" in `audit_car_models.py`: buffers, landing legs, smokestacks and the tow frame, all meant.

## Straight roofs and frames

- The traced roof rail is one arc over the roof's core rows (`hull._curves`), not a knot per row: knots pinched the roof at
  both screens. The centre line's corners (roof front, roof rear, tail) are each rounded by their own blend.
- The side windows' top is one concave arc under the roof rail and their sill one straight line (`car._glass_band`).
- The gutter follows the lattice (`car.wall_line`) between the first and last window, inside the roof zone.
- `core._square` recomputes an outline's outward direction from normal and tangent, so a swept frame does not twist.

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
