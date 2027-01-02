# carsmith — the car builder

`tools/models/carsmith/` draws all 83 vehicles from their sprite measurements (`tools/specs/cars/car_spec_NNN.json`)
in plain Python + numpy, without Blender: some three to four minutes for the whole fleet on 16 cores (`--only` builds a few). It replaced
`tools/models/blender/build_car.py`, which is gone (git history has it).

```
python3 tools/models/carsmith/build.py                 # the fleet -> build/carsmith (the game does not read it)
python3 tools/models/carsmith/build.py --only 12,51    # a few
python3 tools/models/carsmith/build.py --install       # -> assets/models/cars, what the game's build copies
```

A normal game build (`tools/build.sh`) does the last step by itself: the CMake target
`reg2_cars` rebuilds `assets/models/cars` whenever a file of the generator, `lacquer.json`, `roof.json`, `sprite.json`, `lamps.json` or a car spec changed, then
`reg2_assets` copies the folder next to the binary. A `.glb` there that was edited by hand is overwritten by that;
`-DREG2_BUILD_CARS=OFF` leaves the folder alone. Without Python + numpy the build warns and copies what is there.

## The one hard rule: the sprite is the footprint

The collision box and the top-down mode belong to the sprite, so the model follows it and never the other way round.
`footprint.fit` is the last step of every build:

- length and width equal the sprite's (`size_px / 64` cells) — and then `drawn.py` stretches the finished model from
  that box to the picture as drawn, see "The size a car is drawn at" below;
- where the shell is narrower than the measured outline its sides are pulled out to it, station by station; where
  it is wider, what stands outside is pressed in (`footprint.press`): the sheet metal within three times the excess
  gives way, its slope unbroken, and everything further in stays. One factor for the outer half of a station, as it
  was, dented the whole flank beside a fender; the excess is evened out along the car over 2.5 px first
  (`footprint.within`), or a round nose is crumpled onto the steps of its picture's corner. Long triangles under the
  shell (an arch's liner, a door's frame) are split before the move (`footprint.finer`), or their corners stay where
  the skin between them went in and they show through it as dark slivers; the shell itself is never split;
- a truck's load, the trailers and the rail stock are flat boxes that would buckle, so they carry a skirt drawn along
  the outline (`trucks.apron`) and only the cab in front of `load_z` is pulled.

**Smooth sheet metal comes before the pixel** (the owner's rule, 2026-12-29). Every vehicle gets
`Outline2D(slack=1.2)` (`calm` in `styles.py`): the side may stand a quarter of that, 0.3 px, to either side of the
drawn edge to run straight. Followed to the pixel, the one-pixel steps of the art turn a wall into corrugated iron
and a pickup's side into waves, which only show in light. (Cars followed the drawn edge for a day, `calm` 0, for
`pixelcheck.py`'s count: it cost the smooth flanks.) The hull is drawn on that same line (`flank_smooth` .008; a
family that smoothed its plan more - .05, .10 - stood a pixel off the outline and was bent back by the fit, which
showed as a dent in the door).

The axles stay where the game's table puts them. If one is too close to the end of the car, the nose gets shorter, then
the wheel smaller (to 86 %), and only then does the axle move: car 45 by 0.094 cell, car 7 by 0.080, car 26 by 0.040.

## The glass house is traced, not guessed (`trace.py`, `roof.json`)

Seen from above a sprite's roof is a lit dome inside a dark band: the side glass, its inner edge the roof rail, its
outer edge the cabin's foot. `trace.py` reads both at every art row between the two screens and stores them in
`roof.json`; `styles.resolve` hands them to the hull as `st["plan"]`, and `hull.py` runs the cabin's foot (`G`) and the
roof rail (`roofw`) through them. Before that `cab` and `roof` were one number a car, read at the middle of the band and
at half the roof's brightness: every roof was a rectangle and one to three columns too narrow. Now a roof that is an
oval in the sprite is one in the model. Since 2026-12-29 the band is read on the sprite's own pixels (`trace._exact`): the
glass is the run of dark pixels beside the roof and its two borders are pixel borders, so a pane that is a straight
strip two pixels wide in the sprite (the Taxi's, columns 20 to 26) is one in the model. Read on the filtered atlas the
same strip came out as an arc (16.9, 20.5, 16.9) and the Taxi's rear side windows leaned. The rows a screen's corners
reach into (`ws[2]`, `rs[2]` and the last 8 % of the roof) are not side glass and take the nearest row's value; where
no lit shoulder shows beside the glass, the band is as wide as `cab - roof` of the car's row. Roofs are 0.9 art column
(half a pixel) wider on average than the filtered reading had them. `cab` and `roof` in `styles.py` only say where to look; a row that lies far from
them (a light bar, a taxi sign) takes its neighbours' values. Not traced, hence still on their numbers: the Cop Car
(12), GT-A1 (19), the U-Jerk Truck (69), the Schmidt (cone), vans, jeeps, trucks and wrecks.

```
python3 tools/models/carsmith/trace.py                             # after changing ws, rs, cab or roof of a car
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

`level_bonnet` (turn 1222) runs last in `resolve()`: a passenger car's nose stands at least `BONNET_FALL` (.045) under the foot of
the windscreen, a shell grille at most `SHELL_OVER` (.030) over the nose, and the mouth goes down with the metal. So no bonnet climbs
towards the grille, whatever `LOOK` and the row add. Wrecks are left alone.

`ROOF_ARCH` (.70, turn 1221) takes that share of a passenger car's roof arch: of `roof_crown` across, and of the fall to the
screens' heads (`head_h`, `rear_h`) lengthwise. The beetles (`BEETLES`: 8, 38) and the vans keep their own numbers.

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

A boat tail (Romero 0, Stinger 46) is a `cone`: the cabin runs out to a point at the foot of the rear screen, with the decks
on either side of it. `rs_vee` lets the two panes follow the cone, a number below 1 takes that share of its width and leaves
a pillar at each side; `rs_bulge` near 1 or more makes the slope an arch that leaves the roof level (Romero, Stinger); `rs_end` is the row where the glass ends when the slope
runs on behind it as sheet metal. `boot_h` stays at `valley_r` and `boot_crown` at 0, or a groove or a keel shows behind the
point. Such a car has no row in `roof.json`: `trace.py` skips it, and its `cab` and `roof` columns count.
Where one curve does not follow the sprite, `cone_rows` gives the cone's foot point by point; `side_windows` then places the
panes, `roof_wf` with `roof_from` widens the roof over the windscreen only, and `head_bow` straightens the windscreen's head.
`dome` (two rows, turn 1209) turns the cabin's section between them into one half ellipse from foot to foot, from there to the point:
without it the wall and the roof are two curves that turn against each other on a cone, and bare sheet metal there shows waves.
`rs_wrap` makes the rear pane and the last of `side_windows` one piece of glass on each side, bent over the edge of the roof.
Its foot is the sill of the side windows, its inner edge `split_rear`, its end `rs_end`. Only the Stinger has it.

The third number of `rs`, the bow of the rear screen, also bends the sheet metal behind it. With a large bow and a short boot
(Bulwark 10 had 8) the whole tail curved away from the bumper, and `belly.fill` closed the gap with a flat dark plate.
See such a plate above a bumper: straighten the tail, the plate is only the symptom.

## Doors

Spans, hinges and slides come from the spec (`door_art`). Two things in `styles.py` override it where the opening frames
(`atlas_car_open`, `open_<car>_d<door>_f1..4`) show something the spec has no word for:

- `gull=dict(x=, angle=, taper=, whole=)` (`whole`: side window and roof pane are one piece of glass, as the sprite draws it): the leaf takes its piece of the roof along and turns about a line `x` cells from the
  centre line (extras `hinge_x`, read in `port/3D/models3d.cpp`). Schmidt (36), whose rear pair tapers, and Benson (35).
  The front edge of a `whole` leaf is one line: up the windscreen's pillar, then straight across the roof beside the head of
  the screen (`shell()` in `car.py`, `pillar`; turn 1129). The end of a `taper` leaf is a curve and gets no station of its own.
- `ws_dome=True` (turn 1129, the Schmidt): the head of the windscreen follows the dome of the roof instead of being cut off
  level, so that the dark band of the sprite is glass over its full width. The Schmidt also has `glass_lean=0` (one smooth
  wall from the belt to the roof: with the bend at the sill and the rail its window frames and shut lines had kinks) and a finer
  lattice (`rows`, `step`), 50 207 triangles instead of 40 323.
- `true_cut=True` (turn 1129, the Schmidt): every point of a cut lies exactly on its line. Without it a point of the lattice within a tenth
  of a cell counts as one of the line, which leaves small teeth where a shut line runs nearly along the lattice (`Surface.trim`, `_fair`).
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

Turn 1208: the Van and the TV Van take their roof from the sprite (`VAN` in `styles.py`): 26.5 of 42 art columns wide, the cabin's foot 33,
a shoulder of the body outside it; it was 36.5, nearly the whole body. `long_ribs` are pressings along a roof. `roof_even` keeps a roof one width
from screen to screen: the limousines use it, and a box needs it when its roof is much narrower than its cabin (without it the rail
widens towards the tail). Turn 1212: the limousines
(28, 32, 33) have a `shell` radiator that stands from the bumper to the edge of the bonnet; the `TALL` grille of turn 1208 folded over that edge and
lay on the bonnet. `nose_rake` lays the nose back (cells per cell of height), and the front of the bonnet with it, so that the radiator ends at the
art row where the sprite's ends: 16 on the Stretch, 13 on the Sports. `hood_rows` gives the bonnet's width at single rows, where it does not widen
evenly: the Sports Limousine's is a narrow prow that flares behind the headlamps. The sixth value of `shell` thins the blades, or the dark between them
does not show from above.
Turn 1213: the trucks and vans take their face from `FACE` in `trucks.py`: a raised crown on the bonnet, wings lower than it, and a chrome bumper that stands
`bumper_gap` ahead of the nose, so that it throws a line of shadow. 7 (Box Truck), 21 and 63 have a `shell` radiator of their own, 7 with a bonnet that narrows
to it (`hood_rows`); the others have a larger `MOUTH`. Both read flat when the grille lay in the plane of the nose.

**A nose that is not flat (turn 1214).** `nose_cleft` draws the metal between the radiator and the wings back by so many cells (`nose_cleft_x`: where
across the half width it is deepest), so the radiator stands on a prow and the wings on noses of their own. The families have values for it and for
`nose_rake` (fifties .024/.18, forties .028/.18, sport .016/.16, bubble .024/.20). 0 for both where the sprite's front is flat or the windscreen is
part of the nose (69, 75). **A boot** wants its lid above its wings: `boot_h` over `fend_tail`, `tail_h` a little under it; below the wings it looks sagged (33).

The pressings of their roofs come from the sprites too (`roof_fields`, `long_ribs`): a ridge down the middle of 28, three square fields on 32, and on 33 a
field between two ribs over the driver with a long, wider one behind it. They stand 0.0085 to 0.0115 cells high: at 0.0075 they hardly showed in the game.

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
| `tubes.py` | the picture tubes on the dashboards: which car has which |
| `turret.py` | the tank's room, seen only from its driver's eyes: he sits left of the gun behind a window of his own, a rack of shells on the gun's other side, and all of it turns with the turret; built on the finished body, with the hole for it cut out |
| `parts.py`, `extras.py` | lamps, bumpers, wheels, mirrors, grilles / light bars, beacons, taxi signs, wings, guns |
| `footprint.py` | the rule above |
| `lacquer.py`, `lacquer.json` | the paint: which colours a car has and where in its sprite each is read |
| `sprite.py`, `sprite.json` | the sprite read into panels, screens, lit colours, split windscreen |
| `art.py` | the sprites' own pixels, palettes and patches from the style file: what every reader measures |
| `lamps.py`, `lamps.json` | headlights, brake lights and roof lights where the game's own patches light them |
| `drawn.py` | stretches the finished model from the table's box to the picture as drawn; the checkers' spec |
| `belly.py`, `belly.json` | the dark floor a sprite draws where the model is open (truck frames) |
| `pixelcheck.py` | the model from above against its sprite, pixel for pixel |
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
`car_paint_turret`. A uv of (-1, -1) means "the material's colour". The node's
`extras.plan` is the drawn car's width and length in cells (`drawn.py`): `ReadCarPlan` (frame3d.cpp) hands it to the
shaders as `uPlanSize` in place of the car table's box, so the sprite's paint lands on the stretched model; a file
without it is projected with the table's box as before.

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
run `python3 tools/models/carsmith/lacquer.py` to renew `lacquer.json`
(`--sheets DIR` writes the colours for `modelviewer.py --livery DIR` and `preview.py --livery DIR`).

A plain car has one colour all over, the dominant one of its bonnet: of the bonnet's 48 places the third nearest to the
median in all variants together (`_panel`). Roof and bonnet are different shades of the palette, up to 70 degrees of hue
apart, so a mixture is a colour the picture has nowhere. The Meteor with the bared engine (48) reads the plain Meteor's (47)
bonnet where both sprites show the same metal; the agents' car (84) reads the Eddy's (14), whose sprite it shares.

Colour variant 2 is the black car, drawn in near blacks that lean to green. `CarLacquerTexture` turns that paint, and only
that one, into a neutral black. The strips of `lacquer.py --sheets` do not know this rule.

Models that share a sprite (23-26 and 85, 14 and 84, 67 and 68) must have the same colour list: the game keeps one
paint strip per sprite variant. These models need a binary with `CarLacquerTexture`; an older one paints them wrongly.

### The pixels are the style file's (`art.py`)

`sprite.py`, `trace.py`, `lacquer.py` and `lamps.py` read `ste.sty` itself (`--sty FILE`, default the game data folder's):
the sprite's palette indices, each pixel taken twice as wide and long so that rows and columns stay those of `styles.py`.
Until 2026-12-29 they read `build/atlases`, which holds the same pictures enlarged twice with a Lanczos filter: 179
colours became 7245 and the outline half a pixel soft. `--atlases DIR` still does that (not `lamps.py`). What moved with the
change: the picked colours by 1.4 of 255
(the Medicar's belt, two pixels wide, from olive to its orange), and two limits that had been set on the soft pictures
(`trusted`: 4 rows instead of 3; the split windscreen: a rise of .75 instead of .9). The same 28 cars are trusted.

The 47 cars sold in colours share one palette, and its indices are materials (`art.RAMPS`): 1-18 the metal of bumpers,
20-35 glass, 36-155 lacquer from light to dark, 194-213 lit red, 214-224 lit cream, 234-254 chrome. A windscreen is often
drawn with the dark end of the lacquer, so an index alone does not tell glass from deep shade. The 36 vehicles of one
colour have palettes of their own without that order. No reader uses the ramps yet.

Looked for and not there: the art is lit evenly from both sides (left minus right brightness of the lacquer is 0.1 of
255), so the sides' slope cannot be read from it; what an open door shows of the cabin is near black.

### The size a car is drawn at (`drawn.py`)

The car table's `w`/`h` (`size_px`) is the collision box, not the picture. The opaque box of 20 sprites differs from
it: the A-Type is drawn 34 px wide on a 28 px box; the Romero, Wellard, Aniston, Beamer, Box Truck, Fire Truck,
Spritzer, T-Rex and Trance-Am 2 px wider; the Schmidt and Miara 2 px longer; Wreck 9 is drawn 46 wide on a 56 box. The
original game drew the picture over the box. The hull is laid out in the box (every measure in `styles.py` is a share
of it), so `drawn.apply` stretches the finished mesh once, in `build.py`: x by `art_px[0]/2 / size_px[0]`, z likewise.
Tyres and rims move with their axle and stay round, the steering wheel too; `hinge_x`, `slide` and `fold` follow.
Car 26 (the small hot dog dummy) is left in its box: it is its sister's sprite drawn at two thirds.
`drawn.of_glb(spec, path)` gives the checkers (`carcheck.py`, `compare.py`, `pixelcheck.py`) the spec to match: as
drawn when the file states its plan, the box for an older file. The A-Type went from 340 missing pixels of 2000 to 8.

### Onto the outline, and the floor under open frames (`belly.py`, `belly.json`)

Steps of `build.py` after the stretch, all against the sprite's opaque pixels. The masks are in `belly.json`
(`python3 tools/models/carsmith/belly.py` rewrites it from the style file) so the build needs no game data.

`belly.ease` is for sheet metal - cars and trucks: the body is pressed in onto the picture without a cut. The
outline is the smooth line the pixel steps stand for (`_soft`: within 0.3 px of the steps and 0.1 px outside them; a
pixel is the model's above half, so the picture stays the same), with room for a slope where the picture steps in by
more than a pixel from one row to the next (the end of a pontoon fender: sheet metal cannot follow, and pressed onto
the step it creased). Along the car first - the corners of a nose are set back over the last 0.16 cell, by a pixel at
most (`SETBACK` .88: more opened the seams of a round nose) - then across with `footprint.press`, the body together
with what lies on it for four pixels or more (a moulding, a running board; a mirror would press a dimple and is left
standing out).

`belly.trim` is the hard cut, for rail stock, trailers, the tank and the wrecks only: on sheet metal it left creases
behind the arches, at the corners and along the sills (it moved the points outside onto the pixels' steps and left
their neighbours where they were). A vehicle of boxes is as
wide as its widest row while its picture steps a pixel in and out along the side (ribs, brackets, steps) and rounds
its corners. The outline is each side's outermost
drawn pixel a row, joined straight from row to row; triangles that reach more than a quarter of a pixel (`SLIVER`)
outside it are cut at the rows where the outline bends and their points moved in across, the rest have their points
moved only. Then the same along the car, column by column, for the two ends. Tyres and rims are left round.

`belly.fill` lays a flat `car_trim` plate under every drawn pixel the model leaves open. A sprite is solid: it draws
dark metal between a tractor's chassis rails and under a transporter's runways, where a model of rails and decks shows
the road. Each hole's plate lies 0.012 under the low metal round it (the lower quarter of the heights of its
neighbours, never under y 0.078), so it closes the frame it lies in — one height for all showed from the side as a
line hanging under the transporter. For a car only inner pixels count (all eight neighbours drawn) and holes of 3
pixels or more, and the apron: the gap a pixel deep between a bumper's bar and the body, in the three rows at either
end, which the picture draws through; with `edge=True` — everything in `trucks.WHOLE` and `trucks.ROWS`, and the wrecks, whose panels are
bent in after the fit — the plates go out to the outline: buffers, brackets, a wreck's burnt floor.

### Lamps (`lamps.py`, `lamps.json`)

The game lights a car by patching its sprite: delta 6 is the left headlight, 5 the left brake light (the right ones are
the same patches mirrored), 15 and 16 what stands on the roof. `python3 tools/models/carsmith/lamps.py` stores each
patch's centre, size and pixel count, and `styles.resolve` turns them into `lamp_x`, `tail_x` (cells from the centre
line) and `roof_light` (z, half width). `Car.lamps_front` / `lamps_rear` put the lamp there instead of at the family's
share of the body's width (a pair stands about the point; a fin keeps its lamp), `extras.lightbar` and `extras.taxi`
stand where the patch is. 65 vehicles have a headlight patch, 68 a brake light, 19 a roof light. `lamp_x=` / `tail_x=`
in a car's row (art columns) overrule the patch, 0 gives the family's place back. Height, size and kind of a lamp are
still the family's: a patch is the lamp seen from above with its glow, which says little about either.

**The row counts too** (turn 1197). The patch's row is where the lamp's glass is (`st["lamp_z"]`; `lamp_row=` overrules
it). A ray cast at the lamp's height can pass over the nose between bonnet and wing and land far up the bonnet: the Big
Bug's, the Morton's and the Sports Limousine's lamps stood there, a fifth of the car behind their picture. Such a lamp
moves down the nose until the sheet is at its row, and a painted nacelle (`parts.lamp(tail=)`) bridges what is left. The
GT-A1's, the Z-Type's and the Furore's do sit back: their patches say so.

### The sprite reader (`sprite.py`, `sprite.json`)

`python3 tools/models/carsmith/sprite.py [--only ids --show] [--sheet out.png]` reads every car's sprite into `sprite.json`
(a vehicle of one colour has no variants to compare, so nothing is read for it; none of them was trusted before):

- **Lacquer** is a pixel whose chroma (rgb minus its luminance) changes over the 38 colour variants (deviation above 20).
  Plain deviation marks everything: a remap also tints glass and chrome.
- **Screens** are runs of rows without lacquer in a band 2 to 7 pixels off the centre line; they split the lacquer into the
  panels `roof`, `hood`, `boot`, `flank`. Each panel gets 48 sample points from its lit pixels (50th to 92nd percentile of
  luminance) and a `tone` (its brightness relative to the roof).
- **Split windscreen**: `split.rise` is how far the windscreen's centre column rises towards the frame's brightness. From .75
  `styles.resolve` gives the car `split_front` (a post down the middle), unless its row sets one.
- `ok` (`trusted`) holds only for the plain car families whose read windscreen lies within 4 rows of the style's and whose
  tones are sane. Only those use the reading.

A car without a `PAINT` entry and with an `ok` reading takes its one colour from the bonnet (`("panel", "hood")`, see Paint).
Other cars without an entry read the lit half of all their lacquer.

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
- `driver=(seat, wheel, size)` (turn 1094, the Schmidt): the driver's seat and the wheel in cells from the middle, and the wheel's
  size, for a cabin whose door leaves his arm no room. Eye, dashboard and pedals follow; the chairs stay.
- **Room beside the head** (turn 1155): a row's seats move inwards until the eyes are `HEAD` (.066) from the wall at the height of the head, .054 from its
  lining, but no nearer the middle than .060. In the Cop Car they were .035 from it. `HIGHER` raises the wheel of the cabs whose driver sits high over the dashboard.
- **The back of a truck's cab** (`interior.back_wall`) is one wall from side to side and floor to roof, round the rear window if there is one:
  the linings of the sides and of the tail do not meet, and a wall that ends short of them leaves a black slit. A cab with its load
  right behind it takes `BLIND` (`trucks.py`): no rear window. What stands on the load must not reach through the cab's roof (`hotdog`'s `bun`).
- **Under the rear window** `interior.upstand` closes the space between the shelf and the pane; a car with a bed or a soft top gets it from the floor
  up. The lining of the slope stops short there, and the bare inside of the boot stood black under the glass.
- **The floor ends at the bumpers**: the body's end walls stop about .05 over the pan, `Car._apron` carries them down to it, and the pan ends
  along the apron's foot. `arch_liner` reaches out to the body all round the arch, or one looks past the wheel into the cabin.
- `cabincheck.py` flags a gap in the rim (`GAP`, degrees), an oval one (`OVAL`) and one too near the body (`ROOM`).
- **The cabin is rebuilt with the body, every time**: `furnish` places everything from the hull the car was just drawn
  with (`Room`: floor, belt, `half(z, y)` from `G` and `R`), so a wall that leans differently or a wider roof moves lining,
  seats and door panels with it, and the later presses (`drawn.apply`, `footprint.fit`, `belly.ease`) move cabin and shell as
  one. `cabincheck.py`'s `leak` proves it on the built file: the cabin seen from above, both sides and the front must not
  stand outside the body (`LEAK_MAX` 25 half pixels; cars read 0, trucks up to 20), and from behind `LEAK_BACK` 150 (a
  truck's carpet shows under the cab's back wall, 26-128). Run it after any change to the hull, the outline or the presses.
- The window sill is one straight line fitted to the deck under the glass (`Car._glass_band`). Its slope is clipped, and the
  intercept is fitted again after the clip: with the steep fit's intercept the tow truck's and the hot dog vans' sill stood
  above the roof (a front wheel under the cab dips the deck line there) and their doors had no glass at all.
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

**The handbrake moves** (turn 1112). `interior.handbrake` builds the lever as `car_trim_cabin_brake` and `_brake_metal`: nothing else may use those
materials. Its plate, cheeks and ratchet stand still and are ordinary cabin metal. The model says where it is: `cockpit.brake` = the pin and the middle
of the grip as it lies let go, `cockpit.brake_turn` = its whole way in radians about the car's cross axis (.45; the tank .27).

The tank has a second one, `car_trim_cabin_firelever` (and `_metal`), which fires its gun: `cockpit.fire` and `fire_turn`, told the same way. `_loaded` in a cabin
material's name = the foot of the round in the gun, drawn only while it is loaded. `cockpit.gun` is the middle of the breech's mouth, `shells` the two ends of the rack
at the shells' middle height, `turret` the axis the room turns about.

- Two seats: it lies between them, the grip .010 over the cushions. A wide cab: beside the driver's own seat, on a box as high as he sits.
- A bench, and the tank: it stands on the floor in front of the seat (`upright`), leaning ahead so that a fist has room when it is pulled.
- `BrakeMatrix` (`models3d_draw.cpp`) turns it by `Instance::mBrake`, 0..1. `CarBrakeLever` (`frame3d.cpp`) sets that from
  `CarPhysics::mIsHandBrakeOn` for every car; in a headset the hand that holds it does (`PullLever`).

**The needles move** (turn 1166). `interior.dial(live=)` builds the speedometer's needle and the one beside it as
`car_trim_cabin_needle_speed` and `_needle_state`, at the start of their travel; `cockpit.dials`, `dial_axis` and `dial_turn` say where
and how far they turn. `DialMatrix` (`models3d_draw.cpp`) turns them by `Instance::mSpeed` (0 to 140 km/h) and `mHealth`. A model
built before has neither and its needles stand still.

**Picture tubes** (turns 1166 and 1169). Every car with a cabin has its own set. `SETS` in `tubes.py` says which: a line per car, the
case (`CASES`: bakelite, steel, cream, brass, slim, chrome) and up to three tubes as `place.picture.tone`. The head of the file lists
the places; `SIZE` lists the pictures and `TONES` the colours. The tank's three are in `turret.py`; its `aim` shows the gun over the hull.

- Everything of a set is in materials that end in `_set` (`car_trim_cabin_crt_<picture>_<tone>_set`). The renderer neither draws nor
  uploads them but for the car the player sits in, so the board has to look finished without them.
- `monitor` builds a set on the dashboard or under the roof, `built_in` the one over the glove box. `in_sight` sends sight lines from
  the driver's eyes to the rim of the glass: the set comes nearer, then gets smaller, until the windscreen's frame stops none of
  them. The build prints a line for a set that had to shrink or is still partly hidden.
- The cabin is mirrored after it is built, so u of the glass grows with +x there.
- But for the navigation's streets nothing is stored in a texture: `Crt` in `models.frag.glsl` draws the picture (REFERENCE-3D.md, "Picture tubes and live needles").
- A new picture needs a size in `SIZE`, a name in `kTubePictures` (`models3d_draw.cpp`) and a page in `Crt` with the width it is drawn
  for (`ref`), all in the same order.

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
- The facelift of turn 1120, retro-futuristic after the renders: `mouth_size`, `bars`, `bumper_size`, `tail_size` (how much
  heavier than drawn), `ram` (`post` with a rail for the forties, `bullet` for fifties and bubbles, `box`), `ridge` (the
  soft spine pressed into the bonnet), `fins`, `skirt` (spats), the wheel covers `moon` and `turbine`, the kits `ports`
  (three ringed portholes) and `pipes` (side exhausts). A lamp has a deep stepped barrel (`parts.lamp(deep=True)`), and a round
  one stands on the nose of its wing instead of half inside it.
- `LOOK` (turn 1153): how much higher and fuller than its own row a family's front stands, in shares of the height H, after the
  renders: `nose`, `cowl`, `wing`, `wing_nose`, `valley`, `belt`, `swell`, `crown`, and the factors `lamp` and `grille`.
  `raise_bonnet` adds it in `resolve()` and takes the mouth, the twin grilles, the lamps and the badge up with the sheet metal.
  A car says otherwise with `look=dict(...)` in its row (`look=dict(cowl=.020)` keeps the driver's view open). A car whose
  picture shows nothing on its bonnet gets what the renders press into it: an intake (fifties, Benson), slots (sport,
  GT-A1 and Michelli), twin bulges (forties with a mouth grille, Cop Car). Vans and jeeps get the height only, wrecks nothing.
- Two more kits of the same turn: `rocker` (a chrome beam along the sill, where there is no `board`) and `fogs` (dark lamp pods
  on the bumper, Taxi Xpress).
- A forties or fifties bumper deeper than about .015 pushes the plan overlap of some cars under carcheck's .90. Make
  it taller, not deeper.
- Every car but the wrecks, the tank and the rail stock has a grille and a bumper (turn 1199), also where the sprite draws none: the
  Bug, Big Bug, Dementia, Stinger, Miara, both Meteors and the U-Jerk Truck have a `MOUTH`; the GT-A1, Miara and Meteors a thin low
  bumper (height .020, depth .012), so the outline hardly moves. `rear_split` opens the rear bumper in the middle (half width in cells):
  the jeeps' spare wheel hangs there.
- Grille kind `shell` (turn 1207, `parts.shell_grille`): a radiator of its own that stands just ahead of the nose, as in the official
  render of the Z-Type: a broad chrome shell with a round head and a groove round its edge, upright blades set back in it, and a painted
  casing of the same outline that runs back into the bonnet. Its dark back must stay ahead of the nose everywhere inside the outline
  (`lift` and `drop`), or paint shows between the blades. The version of turn 1201 climbed over the lip of the nose onto the bonnet.
- Gilt parts (`car_chrome_gold`, the Z-Type's mascot) keep the model's own colour: a car's material with `gold` in its name has no
  colour slot of the sprite (`models3d_draw.cpp`). The colour itself goes into `mesh.tints`.
- `pixelcheck.py` reads `build/carsmith` unless told otherwise; give it `--cars assets/models/cars` to check what is installed.
- What lies on a panel needs .002 cell of air: slim.py may move either surface by .00045.

## Checks after a change

```
python3 tools/audit/carcheck.py --cars build/carsmith     # plan, doors, windows, posts, tyres: 0 flagged
```

```
python3 tools/models/carsmith/pixelcheck.py --cars build/carsmith [--only 42,56] [--sheet out.png] [--json out.json]
```

`pixelcheck.py` counts, per car, the sprite's pixels the model does not cover from above (missing: red on the sheet)
and the pixels it covers outside the picture (extra: blue), a pixel counting as covered above 50 %; for traced cars
also the side glass against the traced band: 4462 pixels, 1874 without a pane (3221 before `glass_lean`: the cabin's
wall leant evenly from its foot to the roof, so the panes were two thirds of the band; now it leans where the glass is
(`glass_lean = .95` of the lean between `win_sill` and `win_top`, two lattice rows on those two lines) and stands
nearly upright under the sill and at the rail. What is left is the band rounded out to whole pixels and the frames).
It is a measure, not a gate, and second to smooth sheet metal. After the facelift of 2026-12-30: 1228 missing (0.57 %), 1248 extra (0.58 %), 3,191,555 triangles. Fleet on 2026-12-29: 216,463 sprite pixels, 1106
missing (0.51 %) and 1264 extra (0.58 %) (772 and 1213 before the trucks' loads were straightened, below); with the hard cut on every vehicle 608 and 416, creased; before the drawn
size, the trim and the plates 6500 (3.00 %) and 5099 (2.36 %). What is left: transparent pixels inside a picture that
the model covers (the flat wagon's and the transporter's slots, 101 and 70; notches in a tail), car 26, corners a
hull rounds less than its picture, the ends of pontoon fenders, and a mirror's pixel.

A truck's load is a box, and its side is the outline's broad line (`trucks.apron`: the outline smoothed over five
pixels and capped at its 85th percentile; `belly.ease` gives the rows behind `mesh.load_z` a whole pixel of room instead
of a third). Following the pixels - the bank van's bolts are a pixel each - the skirt waved and the handles on it hung
over the hollows. The dark plates that close the picture (`belly.fill(edge=True, least=3)`) are laid under such a load
only where the hole is three pixels wide across the car or reaches inside the outline: the gap between cab and load,
the tail; a plate under every single step of the outline stood beside the straight skirt as a row of dark blocks.
Cost: 330 pixels more missing on fourteen trucks (the fire truck 74, the SWAT van 60, the bank van 54, a tractor 52).
Rail stock, trailers, the tank and wrecks keep `least=1`: their outline is brackets, buffers and torn metal.

Normals stay the unpressed sheet's (`Mesh.map_points`): turned with the presses (n' = cof(J) n, tried 2026-12-29) the
light showed every shallow hollow beside a door that the old normals smooth over.

Creases have an alarm and a judge. The alarm is `carcheck.py`'s `wave`: the body's outline in plan, sliced every half
pixel, against its own smoothed line (90th percentile, in sprite pixels, outside the sprite's own corners); the fleet
reads 0.003-0.158, the shell cut to the pixel steps 0.17-0.45 (33 of 83 flagged), the gate is `WAVE_MAX = 0.18`. It
sees the side only, so the judge stays the eye: `preview.py out.png build/carsmith/car_*.glb --clay --views f,l` (grey
lacquer shows every dent the livery hides), a sheet of the fleet after any change to `footprint.py`, `belly.py` or
the outline.

`audit_car_models.py` (`--doubles`, `--overlaps`) reads `assets/models/cars`; its `CARS` constant names the folder.
Look at the result in the game as well (`REG2_3D_TESTMODEL=1 REG2_3D_TESTCAR=<id> REG2_3D_TESTSKIN=<sprite>`): the
wavy walls passed every audit and were only visible there.

State on 2026-12-29 (83 cars): 3,097,408 triangles (2,830,057 before the plates and the split liners, 2,041,569 before the cabins were furnished); length and width equal the sprite's (the wrecks up to
0.004 cell narrower, their panels are bent after the fit); outline overlap (IoU) 0.959 on average, 0.901 at worst (the
flat wagon, 61), against 0.958 and 0.904 for the Blender fleet; carcheck 0 flagged; 0 doubled triangles. Eight vehicles
"overhang" in `audit_car_models.py`: buffers, landing legs, smokestacks and the tow frame, all meant.

## Straight roofs and frames

- **Crumples have three sources; look for them in this order.** (1) The drawing: the knots of the side elevation are joined
  by cubics whose curvature jumps. `ease` (cells) smooths bonnet, wings, boot and valley along the car (`hull._ease`), and
  `fair` bends the roof as one sheet (`hull._faired`). The same sheet over bonnet and boot made kinks where its held
  edges met the wing: do not go back to it. (2) The presses: `belly.ease` changed its factor within a third of a
  pixel and folded bumpers and lamps onto themselves. It changes over a pixel and a half now, the ends of the outline are
  nowhere narrower than the row drawn, and lamps move whole (`Mesh.whole`, `press_points`). (3) `slim.py`: polished metal
  has a stricter class of its own.
- Judge it with stripes: a material that shows `sin(30 * reflection.z)` makes every dent a kink in a line.
- Markings take the hull's own normals (`decals.Layer._put`); with flat ones the checkers and stripes shone in blocks.

- The traced roof rail is one arc over the roof's core rows (`hull._curves`), not a knot per row: knots pinched the roof at
  both screens. The centre line's corners (roof front, roof rear, tail) are each rounded by their own blend.
- The side windows' top is one concave arc under the roof rail and their sill one straight line (`car._glass_band`).
- The gutter follows the lattice (`car.wall_line`) between the first and last window, inside the roof zone.
- Bonnets (turn 1226): `hood_fair` (`styles.py`, .016) is how far the bonnet and the valleys beside it may be moved to lie smooth from
  wing crest to wing crest (`hull.hood_fair`, by `_sheet`).
- Black lines: the bonnet's front line is always drawn and moves back where the nose rolls down; `_join` bridges the loose ends of the
  door gap at the windscreen's post (.012 to .10 apart); `_thin` makes a gap of .0030; `win_r` .012 rounds the windows' corners.
- `core._square` recomputes an outline's outward direction from normal and tangent, so a swept frame does not twist.

## The lattice under the windows

The wall of the cabin has 8 rows (`rows` in `styles.py`, third number; 4 until 2026-12-28). With 4, the window's upper
edge, the door's shut line above it and the roof rail fell into one cell: frames came out wavy and the shut line broken.
The door's top runs half way up the rail (`door` in `car.py`). `rs_side` below .66 widens a rear pane on a strongly
arched roof (12, 46, 62). Wheels are lathed with 24 sides.

## The dashboard's top under the windscreen

`settle_under` (`interior.py`, turn 1193) lowers the dashboard's points that stand out of the shell. Before it,
`trim_outside` dropped the whole faces they belonged to, which left black holes at the foot of the windscreen. The lining
has a lip behind the panes' reveal for the same reason. Test: rays from the driver's eye through the cabin must meet something
before they leave the car. Cars 22 and 30 are open and fail it by design.

## The windscreen from ahead

A pane that follows the cabin's foot is a trapezoid with drooping lower corners. `screen()` in `car.py` cuts it as a
rectangle instead (turn 1197): a level head, a level sill (`ws_level`), and sides that widen by `ws_taper` (1.12) from
the head to the sill. What is left at the sides is the windscreen post. The roof at the head of the screen is nearly as
wide as the roof behind it (`straight[0]`), or the pane would be narrow. Seen from above the bow is still the sprite's.

The bow pushes the bonnet's edges back ahead of the screen, over twice its own depth. That reach ends at the nose now:
the Meteor's 22 rows of bow went past it and left two deep clefts in its face.

## Wheels outside the body (the Big Bug)

The Big Bug's picture is a small round body between four huge tyres. Its outline is the tyres', so the body has one of
its own, `body_rows`, and the tyres stand at `tyre_x`. `footprint.fit` does not stretch such a body to the picture's
width, the drums over the wheels end at the sheet metal, and `belly.fill` lays no plate past the body. That leaves about
80 pixels of the picture open at the corners of its square tyres, which `pixelcheck.py` counts as missing: intended.

## Known limits

- Trailers 55, 65 and 66 stand on their rear axle and landing legs; the table's front axle has no wheels.
- `--overlaps` still counts coplanar pairs inside `car_paint`, mostly on the food vans' boxes: same colour, not visible.
  Splitting the faces for the damage multiplies the count (4,390 on 2026-12-27) without adding a new overlap; the audit takes minutes, run it per car in parallel.
