# Builds a vehicle model in Blender from the spec `tools/cars.py --dump-spec` writes.
#
#   blender -b --factory-startup --python tools/blender/build_car.py -- <car_spec_NNN.json> <out.glb>
#
# The spec carries what was measured from the sprite and the game's car table (width stations, wheels, windows, lamp
# pixels) plus the vehicle's kind (`tools/vehicle_types.py`: sedan, sports, van, bus, truck, pickup, tank, trailer,
# train, ...). Every kind is built from the same bmesh primitives — lofts through the sprite's own width stations,
# boxes, wheels, tubes — so the model keeps the sprite's plan while a van reads as a van, a bus as a bus and a hot dog
# van gets its roof sign.
#
# Axes: built in the game's own model space (x right, y up, front towards -z, as cars.py writes it) and converted
# to Blender on the way in: Blender is up +Z and front +Y, and the exporter turns +Y back into glTF's -Z front.
import json
import math
import os
import sys
import time

import bmesh
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
if len(args) < 2:
    raise SystemExit("usage: build_car.py -- <car_spec.json> <out.glb>")
spec_path, glb_out = args[0], args[1]
with open(spec_path, "r", encoding="utf-8") as handle:
    spec = json.load(handle)

# The vehicle kinds the builders know: `build_tank`/`build_trailer`/`build_tractor`/`build_cabbox`/`build_onebox`/
# `build_beetle` and the three-box builders for the rest (`tools/cars/vehicle_types.py` VEHICLES).
KNOWN_KINDS = ("car", "sports", "compact", "limo", "beetle", "van", "bus", "apc", "buggy", "train", "wreck",
               "truck", "tow", "pickup", "tractor", "trailer", "tank")


def _finite(value, what):
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
        raise SystemExit("%s: %s must be a finite number, got %r" % (spec_path, what, value))
    return float(value)


def validate_spec(vehicle):
    """Checks the fields every builder reads before any geometry is made: a missing or malformed field is named in
    the error instead of surfacing as a KeyError or a division by zero deep inside a builder."""
    for key in ("size_px", "art_px", "cells_per_px", "station_half_widths_px"):
        if key not in vehicle:
            raise SystemExit("%s: missing spec field %r" % (spec_path, key))
    kind_name = vehicle.get("type", "car")
    if kind_name not in KNOWN_KINDS:
        raise SystemExit("%s: unknown vehicle type %r (known: %s)" % (spec_path, kind_name, ", ".join(KNOWN_KINDS)))
    for key in ("size_px", "art_px", "cells_per_px"):
        pair = vehicle[key]
        if not isinstance(pair, (list, tuple)) or len(pair) != 2:
            raise SystemExit("%s: %s must be a pair [a, b], got %r" % (spec_path, key, pair))
        for i in (0, 1):
            if _finite(pair[i], "%s[%d]" % (key, i)) <= 0.0:
                raise SystemExit("%s: %s[%d] must be positive, got %r" % (spec_path, key, i, pair[i]))
    stations = vehicle["station_half_widths_px"]
    if not isinstance(stations, (list, tuple)) or len(stations) < 2:
        raise SystemExit("%s: station_half_widths_px needs at least two stations, got %s" % (
            spec_path, len(stations) if isinstance(stations, (list, tuple)) else type(stations).__name__))
    last_row = None
    for i, station in enumerate(stations):
        if not isinstance(station, (list, tuple)) or len(station) != 2:
            raise SystemExit("%s: station %d must be [row, half_width], got %r" % (spec_path, i, station))
        row = _finite(station[0], "station %d row" % i)
        half = _finite(station[1], "station %d half width" % i)
        if half <= 0.0:
            raise SystemExit("%s: station %d half width must be positive, got %r" % (spec_path, i, station[1]))
        if last_row is not None and row <= last_row:
            raise SystemExit("%s: station rows must increase (station %d row %r after %r)" % (
                spec_path, i, row, last_row))
        last_row = row
    table = vehicle.get("table") or {}
    if not isinstance(table, dict):
        raise SystemExit("%s: table must be an object, got %s" % (spec_path, type(table).__name__))
    for key in ("front_window", "rear_window", "front_wheel", "rear_wheel"):
        if key in table:
            _finite(table[key], "table.%s" % key)


_BUILD_STATS = [] if os.environ.get("REG2_BUILD_STATS") else None
_stage_clock = time.perf_counter()


def stage_done(name):
    """Per-stage wall times of the generator, printed by the build when REG2_BUILD_STATS is set (turn 425): which
    stage the time goes to (the loft, the measured details, the uv bake, the export) is then in the build log."""
    global _stage_clock
    if _BUILD_STATS is not None:
        now = time.perf_counter()
        _BUILD_STATS.append((name, now - _stage_clock))
        _stage_clock = now


stage_done("spec")

# Turn 981 (review 2, D1-5.2): built into a caller's open scene (`tools/models/blender/build_car_inscene.py`)
# the generator keeps that scene and stubs its export, instead of the wrapper editing this source with
# str.replace — any reformat of the two calls below used to leave the user's open scene wiped.
_IN_SCENE = bool(globals().get("REG2_IN_SCENE"))
if not _IN_SCENE:
    bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'

PIXELS_PER_CELL = 64.0
MATERIALS = ["car_paint", "car_glass", "car_trim", "car_chrome", "car_lamp", "car_lamp_rear", "car_underbody",
             "car_tyre", "car_rim", "car_bumper"]
# car_bumper: a bumper bar's own material. The sprite only ever drew the bar from above, so its plan stretched over the
# bar's face was a smear of a few texels; this material reads our own generated texture instead
# (tools/detail_textures.py -> assets/atlases/details.rgba), through the uv the export writes for it below.
PAINT, GLASS, TRIM, CHROME, LAMP, LAMP_REAR, UNDERBODY, TYRE, RIM, BUMPER = range(len(MATERIALS))
# The roof beacons of the emergency vehicles (their own materials, so the renderer can flash and light them).
BEACON_RED = len(MATERIALS)
BEACON_BLUE = len(MATERIALS) + 1
BEACON_AMBER = len(MATERIALS) + 2
MATERIALS = MATERIALS + ["car_beacon_red", "car_beacon_blue", "car_beacon_amber"]
# Door panels, one material per door (the game's car table has at most four): the renderer swings a panel about its
# own hinge by the door's open state (Car_Door::mState), so each door has to be its own draw range. The names carry
# "paint" so the panel wears the sprite like the flank it sits on.
DOOR_FIRST = len(MATERIALS)
MATERIALS = MATERIALS + ["car_paint_door_%d" % i for i in range(4)]
# The door's window: the glass from the belt line up to the top of the side glass, hung on the same door so it swings
# with it. Its own four materials for the same reason (each door is its own draw range).
DOOR_GLASS_FIRST = len(MATERIALS)
MATERIALS = MATERIALS + ["car_glass_door_%d" % i for i in range(4)]
# The two leaves of a door in the rear face (a van's back doors): each leaf is its own material so the renderer gives
# it bounds of its own and swings it about its own outer edge — the same two-leaf rule its hinge code already has
# for a side door split by the car's centre line. The name still carries `door_<n>` (the renderer reads the door's
# number off the name with atoi), the letter only tells the leaves apart.
REAR_DOOR_L = len(MATERIALS)
MATERIALS = MATERIALS + ["car_paint_door_%dL" % i for i in range(4)]
REAR_DOOR_R = len(MATERIALS)
MATERIALS = MATERIALS + ["car_paint_door_%dR" % i for i in range(4)]
# The window in a rear door leaf: the glass of a van's back doors, hung on the same leaf (the name carries both
# `glass` and `door_<n>` with the leaf's letter, so the renderer gives it the glass state and the leaf's hinge).
REAR_GLASS_L = len(MATERIALS)
MATERIALS = MATERIALS + ["car_glass_door_%dL" % i for i in range(4)]
REAR_GLASS_R = len(MATERIALS)
MATERIALS = MATERIALS + ["car_glass_door_%dR" % i for i in range(4)]
# A door's own bright metal: the Truck Cab's fuel tank drum runs along the flank where the sprite draws the outline
# wide and stands over the doorway, so the quads that cross a door carry that door's number under this name — the
# renderer swings every mesh whose material says `door_<n>` with the panel (the name keeps `chrome` for the colour
# slot), instead of leaving a tank hanging in the open doorway. The rest of the drum stays `car_chrome`.
CHROME_DOOR_FIRST = len(MATERIALS)
MATERIALS = MATERIALS + ["car_chrome_door_%d" % i for i in range(4)]
# The rotating turret: the tank's cannon, the fire truck's water cannon, the gun jeep's machine gun. The renderer
# turns every mesh whose material names a turret about the pivot of the `car_paint_turret` mesh, by the game's own
# attached-sprite angle (Car::HandleRoofTurretRotation / PortTwinStick::AimTurret), so the names keep `paint`/`trim`
# first so the colour slots read them as paint, trim and chrome.
TURRET_PAINT = len(MATERIALS)
TURRET_TRIM = len(MATERIALS) + 1
TURRET_CHROME = len(MATERIALS) + 2
MATERIALS = MATERIALS + ["car_paint_turret", "car_trim_turret", "car_chrome_turret"]
# The taxi's roof sign: its own material so the renderer lights it on the game's own taxi-light bit (the sprite's
# BottomLeftRoofLight_15 delta, Car::UpdateTaxiLight: lit while the engine runs with no passenger aboard) and never
# with the headlamps, which it would share as `car_lamp` (turn 699).
ROOFSIGN = len(MATERIALS)
MATERIALS = MATERIALS + ["car_roofsign"]

# The shortest cabin interior shell worth lofting (m). A fixed share of the body length (0.05, ~5 cm on a car) is
# longer than the whole doorway of a short-door body: the Land Roamers' door is 6 cm of which the cabin's top
# clears the belt on 4 cm, so their shell was never built and the doorway showed through (turn 933).
SHELL_MIN_SPAN = 0.02
TUB_NARROW = 1.00
# How much the tub's lid sags towards its edges: the body loft is crowned with this, and the cabin's own base
# has to start from the lid edge that crown leaves, not from the station's flat top.
TUB_CROWN = 0.10
# The wing's own profile (`wing_top_section`) fades back into the plain body section over this share of the bonnet's
# length at the cowl end, with a station row every WING_FADE_PITCH (turn 861).
WING_FADE = 0.22
WING_FADE_PITCH = 0.022
# The Medicar's box section has further to unroll than the Cop Car's tub (its ring carries the wing's own points),
# so its profile fades over a longer share of the bonnet.
MEDICAR_WING_FADE = 0.36
# Turn 850 (plan P1): how far the art's own high-pass shading lifts or sinks the lid — the spec's `relief` grid
# (tools/cars/spritescan.py relief_rows: ±1.0 = a full highlight or a full groove against the paint's contrast) read
# as millimetres of geometry. 6 mm at 1.0: the median detail (0.1) moves the lid by half a millimetre, the hot dog
# on the van's roof or a bonnet scoop by several.
LID_RELIEF = 0.006
# The cabin roof's own cap on the same relief (review 2, S6): on a roof the high-pass shading is mostly the
# painted emblem or the roof rail's shading, and 6 mm of it read as a dented roof — 2.5 mm keeps the gentle
# crown without turning paint into metal.
CABIN_LID_RELIEF = 0.0025


def lid_relief_sampler(spec, z_first, z_last, limit=None):
    """Plan P1: the spec's `relief` grid (the art's high-pass shading, tools/cars/spritescan.py relief_rows) read as
    a function of the station's z and half width -> callable x -> the lift in metres, or None when the spec carries
    no grid. The grid's rows are evenly along the body (row 0 the front, the same rows `station_half_widths_px`
    samples), its columns are shares of the half width; both interpolated bilinearly."""
    rows = (spec.get("relief") or {}).get("values") or None
    if not rows or len(rows) < 2 or len(rows[0]) < 2:
        return None
    nr = len(rows)
    nc = len(rows[0])

    def at(z, half):
        t = clamp((z - z_first) / max(1e-5, z_last - z_first), 0.0, 1.0)
        # The relief fades out at both ends of the body: the nose (grille, lamps, bumper) and the very tip of the
        # boot are where the measured ornaments and grilles stand on the body's own level, and the art's shading
        # there is the lamps' and the bumper's own colour, not a feature of the panel (turn 850: the Beamer's
        # grille was cut by the relief at the nose, 21 car_paint/car_trim pairs).
        taper = clamp((t - 0.05) / 0.09, 0.0, 1.0) * clamp((0.95 - t) / 0.09, 0.0, 1.0)
        if taper <= 0.0:
            return lambda x: 0.0
        u = t * (nr - 1)
        i0 = min(nr - 2, int(u))
        fu = u - i0

        def sample(x):
            share = clamp(abs(x) / max(1e-5, half), 0.0, 1.0) * (nc - 1)
            j0 = min(nc - 2, int(share))
            fs = share - j0
            row_a = rows[i0]
            row_b = rows[i0 + 1]
            lo = row_a[j0] + (row_a[j0 + 1] - row_a[j0]) * fs
            hi = row_b[j0] + (row_b[j0 + 1] - row_b[j0]) * fs
            lift = LID_RELIEF * taper * (lo + (hi - lo) * fu)
            if limit is not None:
                lift = max(-limit, min(limit, lift))
            return lift

        return sample

    return at
# Arc steps of the body's own cross-section on each side (the lower wall and the shoulder above it). Turn 994 (the
# user: "Popraw bryłę wszystkich aut, ma być gładka i smukła, a nie ociosany kloc"): eight chords a side on the
# fleet — the 1940s pontoon bodies have run eight since turn 970. The per-model value lives in the spec JSON
# (`build.tub_arc`, tools/cars/vehicle_types.py BUILD_OVERRIDES), which keeps four on the five cars the finer ring
# hurt (019, 026, 072, 082, 085); TUB_ARC is the fallback for a spec without the field, and `_BUILD` is the car's
# own build switches read off the spec.
_BUILD = spec.get("build") or {}
TUB_ARC = 8


def tub_arc():
    return int(_BUILD.get("tub_arc", TUB_ARC))

# 8 -> 6 (turn 907): the cabin's tumblehome over ~8 cm of height — six chords are within a fraction of a
# millimetre of the curve, and the cabin's rings are the densest part of a three-box body.
CABIN_ARC = 6
# The rake's own slope (body_top's ease, rise per metre of z) under which the one-box screen's rake is the roof's
# front lip rather than a screen — the pane ends there (`ws_t1`, turn 961). 1.0 = 45 degrees.
WS_ROOF_SLOPE = 1.0
# The Romero's cone tail (turn 802) is the one place where the cabin's own section IS the visible surface — a slab's
# eight-step arc reads as a faceted dome there, so the tapered shape lofts its rings at twice the steps.
CONE_ARC = 16
# Two loft stations closer than this are one ring with a needle between them (see arch_stations, turn 509).
ARCH_STATION_GAP = 0.004
# The wheel opening is this many wheel radii about the axle — a real fender has the tyre's own clearance around it.
# 1.30 left a dark ring around every wheel wider than the tyre itself (and with the liner drum a dark disc nearly
# half the body's height); 1.10 keeps the lip just off the tyre, the way the sprite's own outline sits on it.
ARCH_RADIUS = 1.10
# Arc levels of the 1940s front's own volumes (build_threebox): the bonnet core's section and the front fenders'.
# Four keeps the silhoutte round at the scale a car is seen and costs 21 points a ring instead of 37.
CORE_ARC = 4
FENDER_ARC = 4
# The measured grille band's own limits (build_threebox): the tallest bead it may stand and the furthest row of
# the length it may reach (the rest of the dark band is the art's bonnet shading).
GR_MAX_H = 0.016
GR_MAX_ROW = 0.055
# Sides of a road wheel's rings (tyre, rim and the well drum): turn 978 raised them from ten to fourteen so the
# rounded shoulder of the new tyre profile reads as a circle at the game's scale; the heavy vehicles (lorries,
# pickups) take sixteen.
WHEEL_SIDES = 14
HEAVY_WHEEL_SIDES = 16

kind = spec.get("type", "car")
style = spec.get("style", "")
length = spec["size_px"][1] / PIXELS_PER_CELL
width = spec["size_px"][0] / PIXELS_PER_CELL
art_w, art_h = spec["art_px"]
cell_x, cell_z = spec["cells_per_px"]
table = spec.get("table", {})
PART_INFO = spec.get("parts") or {}

half_widths = [float(hw) for _row, hw in spec["station_half_widths_px"]]
stations_count = len(half_widths)
stations_z = [-length * 0.5 + length * i / (stations_count - 1) for i in range(stations_count)]
smoothed = [sum(half_widths[max(0, i - 1):min(len(half_widths), i + 2)]) /
            len(half_widths[max(0, i - 1):min(len(half_widths), i + 2)]) for i in range(stations_count)]

# The sprite's own outline at every art row (`row_half_widths_px`, tools/cars/cars.py). The 25 stations are a
# median over the ~5 art rows between them, so a notch two or three rows deep is averaged away; a wreck's art IS
# the outline of that kind — the shell the fire left, torn from row to row (the Wreck 9's tail tip reads 39 art px
# at its first row against the 42 of the station, its waist 39 against 40, its shoulder 44 against 45.4) — so its
# hull is lofted through the rows themselves. Everything downstream reads `stations_count` / `stations_z` /
# `half_widths` generically, and the 3-point average is kept as `smoothed` for the builders that ask for it.
row_half_widths = [float(hw) for hw in (spec.get("row_half_widths_px") or [])]
# The bodies that keep the 25 stations for now: their details are laid on the station flank and a denser hull cut
# them — 007 the tail's sill band, 041 the tailgate domes, 058 the cargo's sill band, 069 the rear side lamps, 086
# the door panel's sill edge (each an `--intersect` pair, measured turn 736). 058 and 069 also cross with only the
# `outline_breaks` rings in the loft. They keep the 25 stations until those details are re-seated on the rows.
# Turn 756 (the three-box kinds on the rows): 033 the Sports Limousine, 036 the Schmidt, 062 the Trance-Am, 046 the
# Stinger and 057 the T-Rex cross their own door panels (car_paint/car_paint_door_0/1 or the door's trim), 036's
# door glass its door panel (car_glass_door_0/car_paint_door_0 9 + 9) and 045 the Spritzer / 083 the Furore GT a
# trim detail of the nose (car_paint/car_trim 24 / 12): the door cut and those details are laid on the station
# flank. They keep the 25 stations; the plan gain the rows gave them (033 0.9649 -> 0.9776, 036 0.9662 -> 0.9717,
# 045 0.9689 -> 0.9739, 046 0.9790 -> 0.9863, 057 0.9770 -> 0.9814, 062 0.9821 -> 0.9856, 083 0.9677 -> 0.9724)
# waits until the door cut and the nose detail read the rows too.
# Turn 989 (the user: every model is fitted individually): the cars that keep the pre-D1-1.1 arch section — the
# arch lift goes into the section itself (`y_bottom` raised before `rounded_section`, so the flank pinches over the
# axle) instead of the continuous `y_cut` the rest of the fleet takes. The list is `build.arch_pinch` in the spec
# (tools/cars/vehicle_types.py BUILD_OVERRIDES: 037 the side marker, 060 the Train Cab's side glass, 076 the tyre
# and the nine cars that lost a door cell). Anything added there must be re-gated (`--intersect`).
_arch_pinch = bool(_BUILD.get("arch_pinch", False))
# The flank readers' default stance: the bilinear (outer) reading for the fleet (the paint beside an arch is the
# clipped piece of the bilinear quad), the diagonal one for the pinch cars (their walls are the pre-D1-1.1 ones).
_FLANK_OUTER = not _arch_pinch

STATION_ONLY = (7, 41, 58, 69, 86, 33, 36, 45, 46, 57, 62, 83)
STATION_ONLY_BREAKS = (58, 69)


def dense_outline_allowed():
    return int(spec.get("car", -1)) not in STATION_ONLY


DENSE_OUTLINE = (style == "wreck"
                 or kind in ("train", "truck", "tow", "pickup", "car", "sports", "compact", "limo")) \
    and len(row_half_widths) >= stations_count and dense_outline_allowed()
if DENSE_OUTLINE:
    half_widths = list(row_half_widths)
    stations_count = len(half_widths)
    stations_z = [-length * 0.5 + length * i / (stations_count - 1) for i in range(stations_count)]
    smoothed = [sum(half_widths[max(0, i - 1):min(len(half_widths), i + 2)]) /
                len(half_widths[max(0, i - 1):min(len(half_widths), i + 2)]) for i in range(stations_count)]

# The flank is a straight plane: the sprite's top-down silhouette is widest at the fenders and pinched over the
# cabin rows (the art draws the roof shading narrow), so the measured half widths run wide-narrow-wide along the
# length. Lofted, that hourglass reads as waves along the whole side of every passenger car (user, turn 387:
# "strasznie pofalowane po bokach"). Those cabin stations take the widest of the cabin, and the rest of the body —
# the nose, the bonnet and the tail — keeps the width the art draws. Turn 626: the flat used to span the middle 86 %
# of the length at the *global* width, so a sprite whose rear half is uniformly narrower than its front (the
# Rumbler 30 px against 32, the Tow Truck, the Box Car's wagon sides) got the front's width over the whole body.
# The two named bodies are shaped from the sprite's own luminance map (the Schmidt's teardrop, the Stinger's bubble)
# and keep their measured plan.
MEASURED_SHAPES = ("hypercar", "bubble")


# How far the straight-flank flattening below may lift one station above the art's own half width: 0.5 art px. The
# roof shading dips the measured stations by a pixel or two along the flank (the waves of turn 387, and lifting
# those to the span's widest station is what removes them); a deeper, longer dip is the body's own waist — the
# Sports Limousine 033 is 4 art px narrower over its whole cabin than at the fenders (rows 84..153 of its 64 x 218
# sprite), the Furore GT 083 4 px (rows 40..71) — and lifting that to the fender width built a brick 2 px too wide
# per side over a third of the car (turn 677: cap 1.5 px, 033 0.9374 -> 0.9537, 083 0.9371 -> 0.9523).
# The 3-point averaged stations are already a smooth curve, so the half pixel is all the flatten needs: at 1.5 px the
# cap still lifted the smooth 2 px dip of a coupe's cabin (the Coupe 037 rows 8..17: 32 -> 30 -> 32 art px), and
# every such waist reads as red along the flank in the plan. Measured over the fleet (turn 686): 1.5 -> 0.9662,
# 1.25 -> 0.9666, 1.0 -> 0.9669, 0.75 -> 0.9673, 0.5 -> 0.9677 with no crossing anywhere; 0.4 puts a crossing back
# (040) and 0.25 another (and 065/066 start to lose), so 0.5 it is. The 1940s bodies (pontoon_40s, fastback,
# tapered) keep the full flatten: their tub is already narrowed by the hull scale, which reads the flattened
# stations.
STRAIGHT_SIDE_MAX_LIFT = 0.5
# The nose and tail stations are the 3-point average of the measured ones, and that average reads wider than the
# sprite's own tip: over the fleet the outermost station stands a median +4.75 art px above the art's last row (98 %
# of the ends too wide), where the raw station the spec measured is +2.0. Pulling the end station back towards the
# measured one, by at most this many art px (`build_car` after `WHEEL_RADIUS`):
#   cap 1.5 -> 0.9686, 2.0 -> 0.9687, 2.5/3.0 -> 0.9688, 4.0/5.0 -> 0.9689 (5.0: 61 gains, 8 losses, no crossing),
#   6.0 -> 0.9690 but the Coupe 040 and the Pickup 069 gain crossings (17 + 11), and the uncapped pull-back to the raw
#   station (turn 694) -> 0.9685 with 5 crossing models (040, 045, 059, 060, 069).
# The cut is skipped at an end whose wheel arch is clipped by the end plane (the Roadster 045's front axle sits
# 16 mm behind the nose): the flank there is the arch's own flare, and moving the station tipped the arch lip's
# ring into the paint (car_paint/car_trim, 26 pairs).
END_TAPER_MAX_CUT = 5.0
# How much of the end station is taken off for the sprite's rounded, anti-aliased tip (art px, see the note in
# build_car.py after the end caps).
END_TIP_ROUND = 1.0


def straight_side(widths, lo=None, hi=None, outline=None):
    """The measured half widths with the cabin's pinch taken out: the stations `lo..hi` (the cabin, from the measured
    glass) all take the widest of them, which is the fenders beside it; every other station keeps the art's own
    width, eased into that span over the one station either side so the step is a chamfer rather than a crease.
    Without a measured cabin (no glass rows and no table window offsets) the widths stand as measured. Inside the
    cabin span a station may stand at most `STRAIGHT_SIDE_MAX_LIFT` above the art's own width, so a real waist the
    art draws stays (the shading dips are lifted to the flat width, a deep long waist is not).

    `outline` is the raw station list for a body whose sprite is its own outline rather than a car with a shaded
    cabin — a train (the ladders and plank bands of a wagon), a burnt wreck (the shell the fire left) or a box body
    (a van, a bus, an APC, a lorry: the art draws the body itself — the narrower cab of a hot-dog van, a SWAT van's
    armoured waist between its plates, the tapered nose of the APC — and the cabin span there is the whole body, so
    flattening it to the widest station built the vehicle as a brick 4 art px too wide per side; turn 667) — and then
    the measured flank (the 3-point averaged stations) stays; a wreck takes the raw stations and a train has its
    coupling gap sharpened from them (see below)."""
    n = len(widths)
    if lo is None or hi is None or hi - lo < 1:
        return list(widths)
    # The nose and the tail keep their own taper whatever the measured glass says: a sprite whose cabin rows run to
    # the end of the art (the Wreck 6, the Train Cab) still narrows at the cap, and a cabin that reaches past the
    # last 14 % of the length would flatten the tail to the widest body station (turn 626).
    lo, hi = max(lo, max(1, int(round(n * 0.14)))), min(hi, min(n - 2, int(round(n * 0.86))))
    if hi - lo < 1:
        return list(widths)
    out = list(widths)
    if outline is not None:
        # A train's sprite is the art's own outline — the ladders, the plank bands, the coupling between the wagons —
        # not a passenger car's cabin shaded into an hourglass: flattening it to the widest single station (the one
        # ladder row at 84 art px) put the Box Car's whole box out at the ladder width, 4 art px wider than its
        # wagons over nine tenths of the length (turn 645). The measured flank stays, with only the coupling gap
        # sharpened: the station that is well inside the flank while both its neighbours stand at it is the coupling
        # between the two wagons (the Box Car 006 draws the gap at 0.81 of the wagons' width, rows 116..137), read
        # off the raw stations because the 3-point average above fills a one-station gap.
        # A wreck is the same case without a coupling: the art draws the shell the fire left, and its waist — the
        # Wreck 9 is 80 art px wide over the middle rows against 92 at the ends, the Wreck 6 42 against 48 — is
        # that shell, not a roof's shading, which is what the flattening is there to remove (turn 646).
        # The art's own per-station width, not the 3-point average: the average lifts every station towards its
        # neighbours, which on these bodies read 0.3 art px per side wider than the sprite over the middle of the
        # vehicle (turn 725: G4 Bank Van 0.9763 -> 0.9837, SWAT Van 0.9800 -> 0.9857, Train 0.9676 -> 0.9777,
        # fleet mean 0.9697 -> 0.9706).
        if kind in ("train", "pickup"):
            # The trains' and pickups' end stations stay the averaged ones: the coupling stub and the pickup's tail
            # fittings are placed off them (raw end stations on the Train 059 and the U-Jerk 069 crossed their own
            # lamps, lamp/trim 40 + 40 and paint/trim 14 + lamp/trim 11).
            for i in range(2, n - 2):
                out[i] = outline[i]
        else:
            out = list(outline)
        if kind == "train":
            flat_raw = max(outline[lo:hi + 1])
            for i in range(lo + 1, hi):
                if (outline[i] <= 0.85 * flat_raw and outline[i - 1] >= 0.90 * flat_raw
                        and outline[i + 1] >= 0.90 * flat_raw):
                    out[i] = outline[i]
        return out
    flat = max(widths[lo:hi + 1])
    named_body = ((spec.get("shape") or {}).get("body") or "") in ("pontoon_40s", "fastback", "tapered")
    # Turn 803: the limousines' flanks are straight (the user: "popraw limuzyny, wygładź i wyprostuj boki, obecnie
    # wyglądają na zbyt wgniecione"). The Sports Limousine's sprite narrows 4 art px per side over the middle third
    # of its length (rows 64..133 and 178..191 of 218), which the `STRAIGHT_SIDE_MAX_LIFT` cap kept as a real waist:
    # lofted, it read as a body pinched in the middle. A limousine's cabin runs the length of the body, so the
    # measured cabin span takes the full width (the named 1940s bodies' own rule).
    lift = None if (named_body or kind == "limo") else STRAIGHT_SIDE_MAX_LIFT * cell_x
    for i in range(lo, hi + 1):
        out[i] = flat if lift is None else min(flat, widths[i] + lift)
    for i in (lo - 1, hi + 1):
        if 0 <= i < n:
            out[i] = max(widths[i], widths[i] + (flat - widths[i]) * 0.5)
    return out


def cabin_stations(z0, z1):
    """The station indices the cabin covers (`z0..z1` in model units), widened by the stations either side of it: the
    fenders sit beside the cabin and the flat width is theirs."""
    inside = [i for i in range(stations_count) if z0 <= stations_z[i] <= z1]
    if len(inside) < 2:
        return None, None
    return max(0, inside[0]), min(stations_count - 1, inside[-1])


def measured_cabin_z():
    """The cabin's z span from the measured glass rows (row 0 of the reversed art is the front, so the model's front
    is -z), falling back to the table's window offsets."""
    glass = spec.get("glass") or {}
    rows = glass.get("windscreen") or glass.get("roof")
    if not rows:
        front, rear = table.get("front_window"), table.get("rear_window")
        if front is None or rear is None:
            return None
        a, b = -front / PIXELS_PER_CELL, -rear / PIXELS_PER_CELL
        return min(a, b), max(a, b)
    height = max(1, int(spec["art_px"][1]))
    back = glass.get("rear_window") or glass.get("roof") or rows
    z0 = -length * 0.5 + float(rows[0]) / height * length
    z1 = -length * 0.5 + (float(back[1]) + 1.0) / height * length
    return min(z0, z1), max(z0, z1)


smoothed_measured = list(smoothed)
_cabin_z = measured_cabin_z()
_cabin_lo, _cabin_hi = cabin_stations(*_cabin_z) if _cabin_z else (None, None)
if kind not in ("beetle",) and ((spec.get("shape") or {}).get("body") or "") not in MEASURED_SHAPES:
    smoothed = straight_side(smoothed, _cabin_lo, _cabin_hi,
                             outline=half_widths if (kind in ("train", "van", "bus", "apc", "truck", "tow", "pickup")
                                                     or style == "wreck") else None)

z_front_window = -table.get("front_window", 0.0) / PIXELS_PER_CELL
z_rear_window = -table.get("rear_window", 0.0) / PIXELS_PER_CELL
z_front_wheel = -table.get("front_wheel", 0.0) / PIXELS_PER_CELL
if style == "fire":
    # Turn 795: the fire engine's front axle stands under the rear of its bonnet (the user: "koła bliżej maski").
    # The game's table puts it 0.48 m behind the nose, under the cab door; a 1950s engine's front wheels sit under
    # the bonnet's cowl, so the model's arch (and the wheel that fills it) moves 12 cm forward — at 8.5 cm the
    # arch's rear edge still crossed the cab/cargo seam (12 car_paint/car_trim crossings); here it ends 16 mm
    # before the cargo box's front station.
    z_front_wheel -= 0.120
z_rear_wheel = -table.get("rear_wheel", 0.0) / PIXELS_PER_CELL

# The lorries' sprites draw wheels far bigger than the formula: the tyre blob measures 1.4-1.8 of `0.066 * length`
# (the Garbage Truck 1.80), and the turn-308 +/-15 % clamp left every lorry at 70-86 % of the art (turn 418: "czy
# truck ma większe koła?"). The cab-over bodies (truck, tow, pickup) are trusted up to 1.55 — the wheel check passes
# and the fleet's crossings stay where they were. The other sprites are not: a train's, a trailer's, a limousine's
# and Wreck 0's blob is 14.5-17.5 art px, 40-80 % of the vehicle's height (a shadow pasted under the body, not a
# wheel) — trusting those grew the fleet's crossings by 1 058 (paint/trim 1 819 -> 2 486) and threw the Sports
# Limousine's tyre 24 mm into its greenhouse and the Tanker's 16 mm into the tank.
HEAVY_WHEEL_KINDS = ("truck", "tow", "pickup")


def car_wheel_radius(radius_scale=1.0, sprite_adjust=True):
    """The tyre radius the whole model agrees on (arches, liners, stance): the sprite's own wheel size when it
    measured one (`wheels[].ry` is the tyre blob's half height, i.e. its radius in sprite pixels), trimmed towards
    the formula so a blob the art hides under the body (a sliver, 0.3 of the formula) cannot make the wheel vanish
    and a full-width blob cannot turn a car into a monster truck. Builders used to compute this three different
    ways, so an arch could open larger than the wheel it held. `radius_scale` is applied before the trim: the
    builder's own style multiplier must not lift a wheel the sprite already measured past the art."""
    wheel_radius = max(0.042, min(0.066 * length, 0.135 * width)) * radius_scale
    if sprite_adjust:
        sprite_radius = max((w.get("ry", 0.0) for w in spec.get("wheels", [])), default=0.0) * cell_z
        if sprite_radius > 0.0:
            hi = 1.55 if kind in HEAVY_WHEEL_KINDS else 1.15
            wheel_radius *= max(0.85, min(hi, sprite_radius / wheel_radius))
    return wheel_radius


WHEEL_RADIUS = car_wheel_radius()
# The end stations the 3-point average reads wider than the art: pulled back towards the measured station by at
# most `END_TAPER_MAX_CUT` art px. An end whose wheel arch reaches past it (a cab-over axle right at the nose, the
# Roadster 045's front arch clipped by the nose plane) keeps its station: the flank there is the arch's own flare.
_arch_reach = WHEEL_RADIUS * ARCH_RADIUS + max(0.007, width * 0.022)
for _end, _axle in ((0, z_front_wheel), (len(smoothed) - 1, z_rear_wheel)):
    if DENSE_OUTLINE or abs(stations_z[_end] - _axle) < _arch_reach:
        continue
    _cut = smoothed[_end] - half_widths[_end]
    if _cut > 0.0:
        smoothed[_end] -= min(_cut, END_TAPER_MAX_CUT * cell_x)
# The measured end section's own width (`sections`: the nose's half_start, the tail's half_end — the mean of the
# outer fifth of that section's rows) against the band-averaged end station. A sprite whose tip is a narrow bumper
# or a stub the art draws for two rows (Wreck 2's 15 px tail against its 28 px station, the Pacifier's 28 against
# 46) reads its outermost station two rows inboard: the cap then covered twice the art's tip. The trains and the
# trailers keep their measured end station: their tips are the coupling stubs (the Train Cab 060's 8 px tail horn
# pulled to it crossed its own tail lamp, 40 car_lamp_rear/car_trim pairs).
_secs = (spec.get("sections") or {}).get("sections") or []
if len(_secs) >= 2 and kind not in ("train", "trailer") and not DENSE_OUTLINE:
    for _end, _axle, _end_half in ((0, z_front_wheel, float(_secs[0].get("half_start") or 0.0)),
                                   (len(smoothed) - 1, z_rear_wheel, float(_secs[-1].get("half_end") or 0.0))):
        if _end_half <= 0.02 or abs(stations_z[_end] - _axle) < _arch_reach:
            continue
        smoothed[_end] = min(smoothed[_end], _end_half)
# The last art row of a sprite is its anti-aliased, rounded tip: the station there (a band median) reads about
# one art px per side wider than the row the art paints, and the end ring of the loft — a square cap at the
# station — then stood proud of the nose and the tail over its last two rows (the fleet's 25 station check: the
# end stations were the only ones reading +2 px on average). One art px is taken off each end of a body whose
# stations follow the art's own outline: swept over the fleet, 0.5 px -> 0.9710, 1.0 px -> 0.9711 (32 gains,
# 8 losses, no crossing), 1.5/2.0 px -> 0.9712 but the Pickup 040 (and 016 at 2 px) cross their front lamp on
# the nose grille slab. The vans, buses, lorries, pickups, trains and wrecks keep their ends: they take the raw
# stations since turn 725 and lost IoU with the cut.
for _end, _axle in ((0, z_front_wheel), (len(smoothed) - 1, z_rear_wheel)):
    if kind in ("train", "van", "bus", "apc", "truck", "tow", "pickup") or style == "wreck" or DENSE_OUTLINE:
        continue
    if abs(stations_z[_end] - _axle) < _arch_reach:
        continue
    smoothed[_end] = max(0.02, smoothed[_end] - END_TIP_ROUND * cell_x)
# A box body's flank is a flat wall, and the art's per-row silhouette is dithered: the 25 stations of the Van 068
# read 20, 21, 19, 21, 20 art px along its side (rows 40..120 of its 84 x 144 sprite), and a station one art px
# wider than its neighbour over the ~5 cm to the next is a 15-degree fold down the whole flank — the "wavy sides"
# the user still saw after the dense rows were taken back out (turn 744). The interior stations of a one-box body
# take a running average over five of them (the nose and tail keep their own taper: the first and last three
# stations stay raw); the mean width is kept and only the ~1 px dither goes (a row-mask overlap proxy over the 14
# box bodies 0.9917 -> 0.9853; the sheet's own plan IoU 0.9754 -> 0.9745 over the fleet, the Van 068 0.979 ->
# 0.969, the SWAT van 0.986 -> 0.976), the fold being worth more than the pixel.
BOX_SMOOTH_KINDS = ("van", "bus", "apc")
if kind in BOX_SMOOTH_KINDS and style != "wreck":
    _box_raw = list(smoothed)
    for _i in range(3, len(smoothed) - 3):
        _seg = _box_raw[_i - 2:_i + 3]
        smoothed[_i] = sum(_seg) / float(len(_seg))
# Turn 772: the pickups' flanks read as a wave (user: "pofałowane boki karoserii ... bardziej smukłe"). Their 25
# stations measure the bed over the rows the tyres hide, so the Pickup 041 zigzags 0.266 / 0.250 along the bed and
# the U-Jerk 069 dips to 0.219 twice — 1-2 art px steps every ~5 cm, a fold down the whole side. A pickup's bed is
# one straight wall in the art: its interior stations take the widest of them and keep one flat flank; the nose
# and the tail (first and last three stations) keep their own taper.
if kind == "pickup" and style != "wreck":
    _flat = max(smoothed[3:len(smoothed) - 3])
    for _i in range(3, len(smoothed) - 3):
        smoothed[_i] = _flat
# Turn 819: the same fold the box bodies and the pickups had is on every saloon's flank too — a station one art px
# wider than its neighbour over the ~5 cm to the next ring is a 15-degree fold down the whole side (user: "wygładź
# karoserie tam gdzie jest zbyt pofalowane"). Every other kind's interior stations take one gentle 1-2-1 pass (the
# nose and tail keep their measured taper, the wrecks stay torn, the rail cars keep their measured flank); the
# dither is halved and a real taper over twenty centimetres barely moves.
if kind not in BOX_SMOOTH_KINDS and kind != "pickup" and kind not in ("train", "trailer", "tank") and style != "wreck":
    for _pass in range(2):
        _pass_raw = list(smoothed)
        for _i in range(3, len(smoothed) - 3):
            smoothed[_i] = (0.25 * _pass_raw[_i - 1] + 0.5 * _pass_raw[_i] + 0.25 * _pass_raw[_i + 1])
# The sill sits at ~0.68 of the wheel radius: the tyres clearly carry the body and the floor pan no longer hangs
# at their level. It scales with the car instead of being the old constant that swallowed small cars' wheels.
BASE_CLEARANCE = max(0.026, min(WHEEL_RADIUS * 0.68, 0.060))
base = BASE_CLEARANCE
tyre_width = max(0.032, min(width * 0.085, WHEEL_RADIUS * 0.72))
# Turn 329: the sprite's own tyre width (wheels[].rx is the wheel blob's half width in art pixels) — the formula
# above drew a 0.30 width/diameter tyre where the art's blob is ~0.44 (the Beamer: 0.042 against 0.059 cells).
# A blob wider than 1.1 of the radius is not one tyre: the tanker's dual wheel pair (rx 9.5 px, 0.15 cell) and the
# Spritzer's arch smear (rx 7 px on a 0.06 radius wheel) both pushed a wider tyre into the bodywork (the wheel
# check stopped them at 30 mm and 3 mm), so those keep the formula's width.
sprite_tyre_width = max((2.0 * w.get("rx", 0.0) for w in spec.get("wheels", [])), default=0.0) * cell_x
if sprite_tyre_width > WHEEL_RADIUS * 1.10:
    sprite_tyre_width = 0.0
if sprite_tyre_width > 0.0:
    tyre_width = max(tyre_width, min(sprite_tyre_width, tyre_width * 1.35, WHEEL_RADIUS * 0.95))


def _flank_at(fn, z, y, outer=True):
    """A builder's flank reader at (z, y): `outer` selects the bilinear reading (details stand on it) or the
    diagonal one the paint is drawn on (`loft_quad` splits a twisted quad along its inner diagonal). Readers
    without the argument take (z, y) only."""
    code = getattr(fn, "__code__", None)
    if code is not None and code.co_argcount >= 3:
        return fn(z, y, outer)
    return fn(z, y)


def wheel_seat(axle_z, half):
    """Where the tyre sits at this axle: (outer face x, well drum's outer face x). Against the plan's half width
    when the builder left no flank to read (a plain box body).

    The flank is read at the tyre's own height, not at the wheel centre: a barrel section tucks the sill in, and a
    seat taken down there pulled the wheels 30 mm inboard of the fender (the bumper bar then ran through the tyre —
    car 45's wheel check). The widest flank the tyre spans is its fender line."""
    if BODY.wheel_flank is not None:
        radius = car_wheel_radius(BODY.wheel_radius_scale)
        # Turn 988: the seat reads the loft's *diagonal* flank (`outer=False`): the paint is drawn on the inner
        # diagonal of each twisted quad, so seating on the bilinear reading (details stand on that) pushed the
        # tyre a few millimetres through the arch top (car_tyre/car_paint, Wreck 4 076).
        flank_x = max(_flank_at(BODY.wheel_flank, axle_z, radius * (1.0 + 0.25 * k), False) for k in range(5))
        flank_x = max(0.02, min(half, flank_x))
        outer = flank_x + min(0.003, tyre_width * 0.08)
        if BODY.liner_flank is not None:
            lx = max(_flank_at(BODY.liner_flank, axle_z, radius * (1.0 + 0.25 * k), False) for k in range(5))
            lx = max(0.02, min(half, lx))
            return outer, lx - 0.006
        return outer, flank_x - 0.006
    outer = min(half / TUB_NARROW, half + tyre_width * 0.12)
    return outer, outer - tyre_width * 0.04


# Turn 640: turn 187's pedestrian-height cap left the passenger cars looking low against the vans and buses (which
# never took the cap: a van is 0.60-0.92 model units). Every passenger car is raised by this share of its own
# height: the cap and the narrow-car "raw" roofline both scale, so the proportions stay as they were.
PASSENGER_CAR_HEIGHT_SCALE = 1.09


def passenger_car_height(width_, profile_height):
    """Roof height of a passenger car: its sprite-width profile height, capped around the height of a pedestrian,
    then raised by PASSENGER_CAR_HEIGHT_SCALE.

    A pedestrian stands ~0.36 of a cell in the street (0.422 model height x the 0.85 look scale), so a sedan's roof
    belongs just below that, not at the old 0.45-0.7 the width-scaled guess produced on wide sprites. Small/low
    cars keep their own lower roofline (the min only caps the tall ones); wide bodies get a few centimetres more
    shoulder, up to 0.38. Commercial vehicles (vans, buses, trucks, tractors, trailers, tanks) do not use this and
    stay as tall as their own kind needs."""
    base = min(0.38, 0.33 + max(0.0, width_ - 0.56) * 0.16)
    factor = max(0.85, min(1.02, profile_height / 0.80))
    cap = base * factor
    raw = profile_height * width_
    return max(0.20, min(raw, cap)) * PASSENGER_CAR_HEIGHT_SCALE


door_swing = (spec.get("shape") or {}).get("doors") or ""


def _measured_swing_deg(measured):
    """The final swing angle (degrees from the closed panel) the sprite's last opening frame draws: the long axis
    of the leaf pixels outside the closed silhouette. None when the art has no leaf (slide, lift, hatch)."""
    leaf = measured.get("leaf_deg") or []
    values = [float(v) for v in leaf if v is not None]
    return values[-1] if values else None


def door_spans():
    """Where this car's doors are: the game's own door table (`door_px` = `door_info {rx, ry}` in sprite pixels from
    the car's centre) says how many there are and where a pedestrian stands to enter; the sprite's own opening
    frames — `door_art`, measured by `tools/cars/spritescan.py doors` from the game's door deltas — say where the doorway begins and
    ends along the body and which end the door hangs on.

    `side` is +1 (the car's right), -1 (its left) or 0 for a door in the rear face (a van's or a truck's back doors:
    `rx` wraps by one cell in `Car::GetDoorWorldPosition`, so `rx` after wrapping is 0 for those). `hinge_z` is the
    end of the span the panel swings about; without a measurement it is the front edge, which is what the renderer
    has always assumed."""
    entries = spec.get("door_px") or []
    art = {int(entry.get("door", -1)): entry for entry in (spec.get("door_art") or [])}
    if not entries:
        return []
    table_w, table_h = spec["size_px"]
    per_side = {1.0: [], -1.0: []}
    spans = []
    for index, entry in enumerate(entries[:4]):
        rx, ry = float(entry[0]), float(entry[1])
        # The table wraps the side coordinate by one cell: rx = 64 is a door in the rear face, rx = 84 the side of a
        # 40-pixel bus (Car::GetDoorWorldPosition subtracts a cell when |rx| >= 64).
        wrapped = rx
        while wrapped >= 64.0:
            wrapped -= 64.0
        while wrapped <= -64.0:
            wrapped += 64.0
        if abs(ry) > table_h * 0.5 + 3.0 or abs(wrapped) > table_w * 0.5 + 3.0:
            continue
        if wrapped == 0.0:
            # A door in the rear face: its hinge is on the body's rear cross-member and the panel swings out of the
            # back. The art measures how tall the opening is along z only as far as the art reaches, so the panel is
            # taken from the sill to the roof line here (the builders put it there). The sprite's frame says which
            # kind: two leaves (`rear-swing`) or one full-width plate folding down (`ramp` — the APC's back).
            rear_measured = art.get(index, {})
            rear_kind = rear_measured.get("kind") or "rear-swing"
            spans.append({"index": index, "side": 0.0, "z0": 0.0, "z1": 0.0, "rear": True,
                          "ry": ry, "measured": rear_measured, "kind": rear_kind,
                          "ramp": rear_kind == "ramp",
                          "swing_deg": _measured_swing_deg(rear_measured)})
            continue
        per_side[1.0 if wrapped > 0.0 else -1.0].append((ry, index))
    for side, items in per_side.items():
        if not items:
            continue
        items.sort(key=lambda item: -item[0])  # the front of the car first (ry is positive towards the front)
        spacing = abs(items[1][0] - items[0][0]) if len(items) > 1 else table_h * 0.22
        spacing = max(spacing, table_h * 0.12)
        for k, (ry, index) in enumerate(items):
            measured = art.get(index, {})
            hinge = None
            # The measured `kind` (tools/cars/spritescan.py doors) says how the door opens: `swing`, `lift` (the panel
            # rises about the roof line), `slide` (the panel travels along the flank), `hatch` (the Tank's
            # inside-only opening), `none` (in the table, no delta art). A door without a kind (an older spec) falls
            # back on the reviewed DOOR_SWINGS table (vehicle_types.py).
            door_kind = measured.get("kind") or ""
            if door_kind == "none":
                # In the game's door table but the sprite has no opening frames for it (the A-Type's door 2/3: a
                # two-door coupe's table splits one door per side into two entry points, and the art only draws
                # the front pair). The game sets its mask bits and the 2D art shows nothing, so the model keeps
                # no separate panel for it (turn 808) — the sliver it used to cut sat behind door 0.
                continue
            lifting = door_kind == "lift" or (not door_kind and door_swing == "up")
            art_span = "z0" in measured and "z1" in measured
            hinge_rear = None
            if art_span:
                # The sprite measured the doorway itself: the span is the art's own rows, not a spacing guess. The
                # lift door's inside-changed rows are the doorway it uncovers, the same measurement as a swing
                # door's (turn 807: the landing place is the outside part).
                z0, z1 = float(measured["z0"]), float(measured["z1"])
                hinge = float(measured.get("hinge_z", z0))
                if measured.get("hinge_end"):
                    hinge_rear = measured["hinge_end"] == "rear"
            else:
                z = -ry / PIXELS_PER_CELL
                front = items[k - 1][0] if k > 0 else None
                back = items[k + 1][0] if k + 1 < len(items) else None
                z_front = (-(front + ry) * 0.5 / PIXELS_PER_CELL if front is not None
                           else z - spacing * 0.5 / PIXELS_PER_CELL)
                z_back = (-(back + ry) * 0.5 / PIXELS_PER_CELL if back is not None
                          else z + spacing * 0.5 / PIXELS_PER_CELL)
                z0, z1 = min(z_front, z_back), max(z_front, z_back)
                hinge = z0
            # A hair inside the doorway: the cut has to sit inside the faces the art measured, not past them.
            z0, z1 = z0 + 0.004, z1 - 0.004
            if z1 - z0 >= 0.04:
                if hinge_rear is None:
                    hinge_rear = abs(hinge - z1) < abs(hinge - z0)
                span = {"index": index, "side": side, "z0": z0, "z1": z1, "hinge_z": hinge,
                        "hinge_rear": hinge_rear, "measured": bool(measured),
                        "art_span": art_span, "lift": lifting,
                        "kind": door_kind or ("lift" if lifting else "swing"),
                        "swing_deg": _measured_swing_deg(measured), "slide_cells": 0.0}
                if door_kind == "slide":
                    # How far the panel travels along the body, in cells (+ towards the rear) from the sprite's
                    # frames: the centroid shift of the outside leaf art, or the full doorway length when the panel
                    # slides flush (the vans' sliding door, turn 807).
                    span["slide_cells"] = float(measured.get("slide_cells") or 0.0)
                spans.append(span)
    # The game's own door frames overlap by a few centimetres on some bodies (the delta art of one door bleeds
    # across the shared pillar into the next). `door_at` takes the first span that covers a face, which gave the
    # whole overlap to the door earlier in the table: a doorway the art measured keeps its own span against one
    # that was only estimated from the table, and two measured (or two estimated) ones split the overlap at its
    # middle — the edge the flank windows already split at (build_threebox `door_window_bounds`).
    for side in (1.0, -1.0):
        side_spans = sorted([span for span in spans if span.get("side") == side and not span.get("rear")],
                            key=lambda span: span["z0"])
        for a, b in zip(side_spans, side_spans[1:]):
            if b["z0"] < a["z1"]:
                if a.get("art_span") and not b.get("art_span"):
                    b["z0"] = a["z1"]
                elif b.get("art_span") and not a.get("art_span"):
                    a["z1"] = b["z0"]
                else:
                    edge = (b["z0"] + min(a["z1"], b["z1"])) * 0.5
                    a["z1"] = edge
                    b["z0"] = edge
    # The game's opening frames are drawn for one side and mirrored for the other (DamageAreaFlags applies the same
    # delta mirrored for doors 1 and 3), so the two sides' measured spans differ only by a texel of the measurement
    # (one pixel, 15 mm, on the Wellard and the Cop Car). A doorway is the same on both sides of a body: a left and
    # a right span measured within 3 cm of each other take the same edges (their mean), so the doors, their gap
    # lines and their handles stay mirror-symmetric (turn 507).
    _right = sorted([span for span in spans if span["side"] > 0.0 and not span.get("rear")], key=lambda sp: sp["z0"])
    _left = sorted([span for span in spans if span["side"] < 0.0 and not span.get("rear")], key=lambda sp: sp["z0"])
    if len(_right) == len(_left):
        for sa, sb in zip(_right, _left):
            if abs(sa["z0"] - sb["z0"]) <= 0.03 and abs(sa["z1"] - sb["z1"]) <= 0.03:
                sa["z0"] = sb["z0"] = (sa["z0"] + sb["z0"]) * 0.5
                sa["z1"] = sb["z1"] = (sa["z1"] + sb["z1"]) * 0.5
    return spans


DOORS = door_spans()


def door_at(side, z):
    """The flank door whose span covers this z on this side of the body, or None."""
    for span in DOORS:
        if span["side"] * side > 0.0 and span["z0"] <= z <= span["z1"]:
            return span
    return None


REAR_DOORS = [span for span in DOORS if span.get("rear")]


def rear_door_material(x, index):
    """The material of the rear-facing leaf on this side of the centre line. A rear door the sprite draws as one
    full-width plate (kind `ramp`, the APC's back) is a single piece across the whole width."""
    if REAR_DOORS and REAR_DOORS[0].get("ramp"):
        return REAR_DOOR_L + (index & 3)
    return (REAR_DOOR_R if x > 0.0 else REAR_DOOR_L) + (index & 3)


def rear_door_span():
    """How tall the rear doors are in the model: from the sill to the belt/roof rail, or the cargo box's own span for
    a truck, returned as (y0, y1) or None when the car has no rear doors."""
    if not REAR_DOORS:
        return None
    if BODY.rear_door_ys is not None:
        return BODY.rear_door_ys
    if BODY.belt_line is None:
        return None
    top = BODY.belt_line
    if BODY.window_top is not None and BODY.window_top > BODY.belt_line + 0.02:
        top = BODY.window_top - 0.01
    y0 = base + 0.02
    return (y0, top) if top - y0 >= 0.05 else None


def rear_cap_material(rear, z, x, y):
    """cap_material_of for a loft whose rear face carries the car's rear doors: the cap faces themselves are the door
    leaves (left and right of the centre line), cut out of the body's own wall instead of panels hung behind it."""
    if not rear:
        return PAINT
    span = rear_door_span()
    if span is None or abs(x) < 1e-4:
        return PAINT
    if span[0] <= y <= span[1]:
        return rear_door_material(x, REAR_DOORS[0]["index"])
    return PAINT


def rear_door_cap(z, half_width, y_bottom, y_top, top_scale, extra_levels=(), barrel=False):
    """The rear face of a body whose back doors are cut out of it: each half of the rear station's own section is a
    door leaf (rows between the leaf's bottom and top edges carry `car_paint_door_<n>L` / `...R`, the strips above
    and below stay paint — a door sill and a header), so the opening is the wall's own and not a panel hung behind
    it. Returns False when the car has no rear doors (the caller then keeps the loft's own cap)."""
    span = rear_door_span()
    if span is None:
        return False
    radius = min(half_width * 0.45, (y_top - y_bottom) * 0.45)
    section = rounded_section(half_width, y_bottom, y_top, radius, top_scale, extra_levels=extra_levels,
                              barrel=barrel)
    outline = sorted([(p[0], p[1]) for p, _n, _t in section if p[0] > 1e-6], key=lambda q: q[1])
    outline.append((0.0, y_top))

    def x_at(y):
        if y <= outline[0][1]:
            return outline[0][0]
        if y >= outline[-1][1]:
            return outline[-1][0]
        for (x0, y0), (x1, y1) in zip(outline, outline[1:]):
            if y0 <= y <= y1:
                return x0 + (x1 - x0) * (y - y0) / max(1e-6, y1 - y0)
        return outline[-1][0]

    ys = sorted(set([round(q[1], 5) for q in outline] +
                    [round(min(max(span[0], y_bottom), y_top), 5),
                     round(min(max(span[1], y_bottom), y_top), 5)]))
    rows = [(y, x_at(y)) for y in ys]
    index = REAR_DOORS[0]["index"]
    for side in (1.0, -1.0):
        for (y0, x0), (y1, x1) in zip(rows, rows[1:]):
            if y1 - y0 < 1e-6:
                continue
            mid = (y0 + y1) * 0.5
            mat = rear_door_material(side, index) if span[0] <= mid <= span[1] else PAINT
            quad((0.0, y0, z), (side * x0, y0, z), (side * x1, y1, z), (0.0, y1, z), mat, (0.0, 0.0, 1.0))
    # The window in the leaves: a van's rear window sits in the back doors, not on the flank at the corner. It is
    # the glass band of the flank (the belt line up to the top of the side glass) let into each leaf, with a
    # frame's margin all round, and it rides on the leaf's own hinge.
    glass_lo = BODY.belt_line if BODY.belt_line is not None else span[0]
    glass_hi = min(span[1], BODY.window_top) if BODY.window_top is not None else span[1]
    margin = max(0.012, (glass_hi - glass_lo) * 0.20)
    win_bottom = max(glass_lo + margin, span[0] + 0.010)
    win_top = max(glass_hi - margin, win_bottom)
    if kind == "van" and win_top - win_bottom >= 0.02:
        win_x0 = half_width * 0.16
        win_x1 = half_width * 0.82
        for side in (1.0, -1.0):
            mat = (REAR_GLASS_R if side > 0.0 else REAR_GLASS_L) + (index & 3)
            quad((side * win_x0, win_bottom, z + 0.002), (side * win_x1, win_bottom, z + 0.002),
                 (side * win_x1, win_top, z + 0.002), (side * win_x0, win_top, z + 0.002), mat, (0.0, 0.0, 1.0))
    return True


def tyre_inner_x(az):
    """The x of the inner face of the tyre at this axle: anything that reaches further out sits inside the wheel.
    Read off the wheel seat (wheel_seat, against the builder's flank when it has set one) so an interior built
    before the wheels knows where the tyre will be; the wheels already built override it."""
    half = max(0.02, half_width_at(az) * TUB_NARROW)
    outer, _liner = wheel_seat(az, half)
    inner = min(half - tyre_width, outer - tyre_width)
    for wx, _wy, wz, _wr, ww in BODY.wheels:
        if abs(wz - az) < 0.02:
            inner = min(inner, abs(wx) - ww)
    return max(0.02, inner)


def interior_half(half, z0, z1):
    """The widest a box behind an open door may be: inboard of every tyre whose arch it spans. The dark inside of a
    van ran out to the flank and its end walls cut through the wheels."""
    for az, _ay, ar in BODY.arch_circles:
        if z1 > az - ar and z0 < az + ar:
            half = min(half, tyre_inner_x(az) - 0.004)
    return max(0.02, half)


def door_interior(z0, z1, half, y0, y1, material=TRIM, half_at=None, width_at=None, bottom_at=None, breaks=(),
                  top_at=None, wall_rows=1, warp=None):
    """The dark cargo/cabin interior behind cut-out doors. The hull is closed and its backfaces are culled, so an
    open door would otherwise look straight through the vehicle; this shell sits inside the body and its outer walls
    are what is seen through the opening. `half_at(z)` is the body's own half width there (its plan with the
    builder's own taper); the shell follows it, never wider than `half`."""
    # The measured door span of a bus/tram runs past the body's ends; the box's end wall then cut the bumper bar
    # (bumper/trim on the tram, turn 416).
    z0 = max(z0 + 0.002, stations_z[0] + 0.004)
    z1 = min(z1 - 0.002, stations_z[-1] - 0.004)
    if z1 - z0 < 0.01:
        return
    y_len = max(0.03, y1 - y0)
    half = interior_half(half, z0, z1)
    # The shell follows the body's half width along z instead of standing at one box width: on a body that tapers to
    # a point (the Train's nose station is 0.047 against 0.328 at the middle) the box's end walls stood out through
    # the tapered paint (paint/trim, turn 429). Inset a hair so the walls stay inside the skin.
    profile = half_at if half_at is not None else (lambda z: half_width_at(z) * TUB_NARROW)
    # With `bottom_at` the floor follows the lifted body floor: across a wheel arch that rises along a circle, and a
    # 7 cm step's chord dipped below it by several millimetres and crossed the arch's own cut faces (car_paint/
    # car_trim on the Karma Bus and the Train, turn 457).
    steps = max(2, int(round((z1 - z0) / (0.025 if bottom_at is not None else 0.08))) + 1)
    zs = [z0 + (z1 - z0) * k / float(steps) for k in range(steps + 1)]
    # The body's own ring lines: its floor is flat between them, so a floor that straddles one leaves the body's
    # floor line with its chord (car_paint/car_trim, turn 457).
    for zb in sorted(set(round(float(v), 6) for v in breaks)):
        # A ring line 1 mm from a grid row adds a strip of needle cells across the shell's whole width (590 sliver
        # triangles of car_trim on the Train) and moves the floor by a fraction of a millimetre, so it is dropped.
        if z0 + 1e-4 < zb < z1 - 1e-4 and all(abs(zb - z) > 0.001 for z in zs):
            zs.append(zb)
    zs.sort()
    # The breaks are rows too: the loop below walks `zs`, not the evenly spaced `steps` (which only counted the rows
    # before the breaks — every shell with `breaks` stopped a third of the way along its doorway, turn 903).
    steps = len(zs) - 1
    hs = [max(0.02, min(half, profile(z) * 0.97)) for z in zs]
    # `width_at(z, y)`: the body's own wall at that height (the loft's surface). A vertical shell wall stands out
    # of a rounded flank near the sill, where the section is narrower than its plan width — the Train's door
    # interior cut its own door paint just above the floor (paint_door/trim, turn 447). With it the walls lean in
    # with the flank: `hb` is the bottom width and `ht` the top, and the floor and ceiling take their own.
    # `bottom_at(z)`: the body's own underside at z. The interior's floor stands on the body's floor, not below it:
    # a cab-box door whose span lies over the front wheel arch has the loft's floor lifted to the arch circle
    # there, and a shell run down to the sill cut that lifted floor (paint/trim on the Tow Truck and the pickup,
    # turn 452).
    # The interior's floor stands 0.6 mm over the body's own floor: on it, the two faces were coplanar and their
    # triangles cut each other (car_paint/car_trim, turn 457).
    # The interior's floor stands 1.2 mm over the body's own floor (0.6 mm until turn 886: at 0.6 the floor strip
    # was coplanar with the arch lip's own end band across the van's front arch — 7 pairs each on 067/068).
    yb_list = [max(y0, bottom_at(z) + 0.0018) for z in zs] if bottom_at is not None else [y0] * len(zs)
    # `top_at(z)`: a ceiling that follows the body's own top line instead of standing at one height. A flat ceiling
    # high enough to reach the roof rail cut through the raked screens of the cabin (turn 903).
    yt_list = [max(yb_list[k] + 0.006, top_at(z)) for k, z in enumerate(zs)] if top_at is not None else [y1] * len(zs)
    if width_at is not None:
        hb_list = [max(0.02, min(half, width_at(z, yb_list[k]) * 0.97)) for k, z in enumerate(zs)]
        ht_list = [max(0.02, min(half, width_at(z, yt_list[k]) * 0.97)) for k, z in enumerate(zs)]
    else:
        hb_list, ht_list = hs, hs
    # `warp(x, z)`: the loft's own warp of the ring vertices (the bowed windscreen's front edge, `screen_bow_warp`).
    # The cabin's surface at z is built from the station at z - warp, so a shell built at the unwarped z stood up to
    # 15 mm outside the warped screen and cut its paint (turn 903).
    def P(x, y, z):
        return (x, y, z + warp(x, z)) if warp is not None else (x, y, z)

    for k in range(steps):
        za, zb = zs[k], zs[k + 1]
        ba, bb = hb_list[k], hb_list[k + 1]
        ta, tb = ht_list[k], ht_list[k + 1]
        ya, yb = yb_list[k], yb_list[k + 1]
        yta, ytb = yt_list[k], yt_list[k + 1]
        # `wall_rows`: a wall cell is one quad from the floor's width to the ceiling's, i.e. a straight chord of the
        # body's own section — on a strongly twisted ring (the foot of the cabin's screen) that chord came out up to
        # a centimetre outside the loft's own triangles and cut the paint (turn 903).
        if width_at is not None and wall_rows > 1:
            ya_r = [ya + (yta - ya) * r / float(wall_rows) for r in range(wall_rows + 1)]
            yb_r = [yb + (ytb - yb) * r / float(wall_rows) for r in range(wall_rows + 1)]
            wa = [max(0.02, min(half, width_at(za, yy) * 0.97)) for yy in ya_r]
            wb = [max(0.02, min(half, width_at(zb, yy) * 0.97)) for yy in yb_r]
            wa[0], wb[0] = ba, bb
            wa[-1], wb[-1] = ta, tb
        else:
            ya_r, yb_r = [ya, yta], [yb, ytb]
            wa, wb = [ba, ta], [bb, tb]
        for side in (-1.0, 1.0):
            for r in range(len(wa) - 1):
                quad(P(side * wa[r], ya_r[r], za), P(side * wb[r], yb_r[r], zb),
                     P(side * wb[r + 1], yb_r[r + 1], zb), P(side * wa[r + 1], ya_r[r + 1], za),
                     material, (side, 0.0, 0.0))
        quad(P(-ta, yta, za), P(ta, yta, za), P(tb, ytb, zb), P(-tb, ytb, zb), material, (0.0, 1.0, 0.0))
        quad(P(-ba, ya, za), P(ba, ya, za), P(bb, yb, zb), P(-bb, yb, zb), material, (0.0, -1.0, 0.0))
    def end_wall(z, y_lo, y_hi, outward):
        # With `width_at` the wall's edge follows the body's own section instead of a straight line from the floor's
        # width to the ceiling's: on a rounded nose it stood out of the paint between the two (car_paint/car_trim on
        # the vans, turn 457).
        if width_at is None:
            lo_h = max(0.02, min(half, profile(z) * 0.97))
            quad(P(-lo_h, y_lo, z), P(lo_h, y_lo, z), P(lo_h, y_hi, z), P(-lo_h, y_hi, z), material, outward)
            return
        rows = [y_lo + (y_hi - y_lo) * k / 3.0 for k in range(4)]
        ws = [max(0.02, min(half, width_at(z, yy) * 0.97)) for yy in rows]
        for k in range(3):
            quad(P(-ws[k], rows[k], z), P(ws[k], rows[k], z), P(ws[k + 1], rows[k + 1], z),
                 P(-ws[k + 1], rows[k + 1], z), material, outward)

    end_wall(z0, yb_list[0], yt_list[0], (0.0, 0.0, -1.0))
    end_wall(z1, yb_list[-1], yt_list[-1], (0.0, 0.0, 1.0))


# A requested station z (a door edge, a pane edge) closer than this to a station the loft already has moves
# that station onto it instead of adding a second ring beside it (turn 963; was 0.1 mm).
STATION_SNAP = 0.003


def with_stations(stations, extra_z):
    """`stations` with extra stations inserted at the given z values, interpolating their neighbours' numbers
    (half width, floor, top): a door has to be cut on the station lines or its faces would carry the body past it."""
    out = list(stations)
    for z in sorted(set(round(float(v), 6) for v in extra_z)):
        near = next((i for i, s in enumerate(out) if abs(z - s[0]) < STATION_SNAP), None)
        if near is not None:
            # A station already standing within `STATION_SNAP` of the requested z is moved onto it: the tub and the
            # cabin are both given the door edges, and one loft skipping a ring the other inserted left their door
            # rings 0.07 mm apart — the deck's paint quad ended on the tub's ring and the skirt's trim quad began on
            # the cabin's, cutting each other there (the T-Rex's front door, turn 947). The snap was 0.1 mm until
            # turn 963: a requested edge a millimetre or two beside a loft's own ring left a needle band of quads
            # round the screen or the doorway (Schmidt 0.1-0.4 mm ring pairs, 207 paint slivers).
            out[near] = (z, out[near][1], out[near][2], out[near][3])
            continue
        lo = max((s for s in out if s[0] < z), key=lambda s: s[0], default=None)
        hi = min((s for s in out if s[0] > z), key=lambda s: s[0], default=None)
        if lo is None or hi is None:
            continue
        t = (z - lo[0]) / (hi[0] - lo[0])
        out.append((z, lerp(lo[1], hi[1], t), lerp(lo[2], hi[2], t), lerp(lo[3], hi[3], t)))
    out.sort(key=lambda s: s[0])
    return out
def wing_fade_rows(stations, wing_z0, wing_z1, fade=WING_FADE, pitch=WING_FADE_PITCH, clear=0.010):
    """The station z's where a `wing_top_section` wing fades back into the plain body section (the cowl end of the
    bonnet): the profile unrolls ring by ring over that stretch, so the rows there have to be short — with a single
    row the folded profile springs open in one quad, a fan of long triangles into the shoulder (turn 861). The rows
    sit `pitch` apart and `clear` away from the stations the body already has: a row a hair beside one of them is a
    needle triangle (`audit --slivers`)."""
    z_first = wing_z1 - (wing_z1 - wing_z0) * fade
    count = max(1, int(math.ceil((wing_z1 - z_first) / pitch)))
    return [z for z in (lerp(z_first, wing_z1, i / float(count)) for i in range(count + 1))
            if all(abs(z - s[0]) > clear for s in stations)]
class BodyState(object):
    """What the builder of a body records about it for the stages that come after it — the measured details, the
    doors, the lamps and the uv bake all read it. Every field is set by the kind's own builder and reset by
    `reset()`, so one build leaves nothing behind in module state: a builder never reads a value an earlier one
    happened to leave set, and a second build in the same process starts from the same defaults as the first
    (open item 25, turn 512). Constants (width, length, stations, the doors) stay module level: they are the spec's
    numbers, the same for the whole build."""

    def __init__(self):
        self.reset()

    def reset(self):
        # The flank of the body being built as (z, y) -> half width (each builder's `flank`, set as soon as it is
        # known) and the wheel radius scale that builder uses. The wheels are seated against the flank rather than the
        # plan's widest point (add_wheels), and `tyre_inner_x` (what an interior box behind an open door may reach out
        # to) has to agree with the seat: a tyre tucked into the body narrows the space an interior can take.
        self.wheel_flank = None
        self.wheel_radius_scale = 1.0
        # The same flank read off the unlifted stations: around a wheel arch the body's paint comes from the rings
        # the loft built before the arch lifted their bottoms, and a liner ring clamped to the lifted flank stood
        # outside that paint (car_paint/car_trim on the Box Truck and the Garbage Truck, turn 461).
        self.wheel_flank_plain = None
        # The narrowest of the body's own shells at (z, y) where a builder lays two of them (a pickup's cargo loft
        # under its bed sides): the well drum sits inside every shell, so it clamps to the narrowest
        # (car_paint/car_trim on the Pickup and the U-Jerk, turn 461).
        self.wheel_flank_min = None
        self.wheel_flank_min_plain = None
        # How tall the rear doors are in the model, the cab-box builder's own record (None until it builds a cab).
        self.rear_door_ys = None
        # The arch circles of the body just built, as (axle z, axle y, radius): the builders set them and the doors,
        # the floor pan, the arch lips and the interior read them.
        self.arch_circles = []
        # The z spans the last loft's arch cut actually removed (turn 398): details laid near a wheel opening (the
        # floor pan) are cut by these, not by the nominal arch circle.
        self.last_arch_cuts = []
        # The belt line (bottom of the side glass) of the body that was just built: the door panels run up to it.
        # Each builder records the height it used; a body without a cabin (a trailer, a tank) leaves it None and gets
        # no doors.
        self.belt_line = None
        # The Beetle's dome as a function z -> top y (build_beetle stores it here): a hood ornament or a vent on a
        # dome has to sit on the dome itself, not on the belt line a three-box body would put it at.
        self.dome_surface = None
        self.dome_half_at_height = None
        # The tub top of the body that was just built as a function z -> y (build_threebox and the one-box bodies
        # store it): a bonnet vent or ornament has to rest on the panel the plan measured, not on the belt line,
        # which is a tenth of the body above the crowned bonnet and left those details floating (or sunk) on every
        # car that had them.
        self.deck_surface = None
        # The lid's own mesh height at (x, z) on the three-box tub (build_threebox stores it) and the z the bonnet
        # ends at (the windscreen's foot): the bonnet is one straight chord across its crown, so a wide measured part
        # (the Meteor's chrome engine cover, turn 511) is laid on the lid by sampling it across its width and is
        # kept clear of the cabin.
        self.deck_top_at = None
        self.deck_bonnet_end = None
        # The same lid as a function (x, z) for the panels that are not one crowned sheet: the narrow bonnet core of
        # the 1940s front stands over the tub's lid along the centre line, so a measured hood part (the grille band,
        # a bonnet ornament) has to follow the body across x and not just along z.
        self.deck_surface_x = None
        # The half width of that narrow bonnet core as a function of z (None on a body without one): a measured hood
        # badge wider than the core is drawn in to it, or its outline would step down off the core and cut it.
        self.bonnet_core_half = None
        self.bonnet_core_z0 = None
        # Where the rear glass pane ends behind the cabin when it runs on to the sprite's apex row (`rear_wedge` of
        # the three-box builder): a measured boot ornament that starts under that pane is the bright reflection band
        # the art draws on the glass, not a boot ornament (the Meteor, turn 441).
        self.deck_glass_edge = None
        # The forward edge of a split screen's pillar zone when the three-box body builds one (None without a split
        # screen): the gap between the two panes starts a few centimetres ahead of the screen's foot (it was the
        # foot of the post tube, which stood a centimetre and a half ahead of the cowl, and a measured hood ornament
        # whose rear rows ran under it touched it — car_chrome/car_paint on the GT-A1, turn 461). The ornament is
        # truncated clear of it (turn 527: the pillar is the gap in the glass now, the barrier stays the same).
        self.windscreen_post_z = None
        # Top of the side glass and the half width the cabin's flank stands at (None: the glass sits on the body's
        # own flank, as it does on a van or a truck cab). The door panels read both for their windows.
        self.window_top = None
        self.cabin_half = None
        # Per-build generator state (turn 568): the uv-role overrides the forced_*_uv context managers set, the
        # glass-plan flag, the loft rings read by the wheel-well drum and the tyres recorded for check_wheels. These
        # were module globals that survived BODY.reset(); reset now clears them with the rest of the build state.
        self.uv_force_panel = False
        self.uv_force_plan = False
        self.glass_plan_uv = False
        self.loft_rings = []
        self.wheels = []
        # The flank that bounds the wheel-well drum when it differs from `wheel_flank` (a pontoon body seats its
        # tyres under the fender's outer wall while the drum stays inside the narrow hull) and the deck's own half
        # width where measured ornaments have to clamp to it (the narrow 1940s bonnet/tail).
        self.liner_flank = None
        self.deck_half_at = None
        self.deck_zs = None
        # The cabin's own station z values (build_threebox stores them): a wide pad on the crowned roof has to be
        # sampled at those rings, or its flat underside cuts the roof's own arc between them (turn 803).
        self.roof_zs = None
        # The roof's own surface as (x, z) -> y on a body whose cabin is crowned (build_threebox stores its
        # cabin wall): a measured roof ornament laid on it follows the crown instead of a flat slab at the roof's
        # top height, which hovered over the crown's edges (the Rumbler's two roof strips, turn 704).
        self.roof_surface = None
        # The roofs the body carries as (top y, z0, z1): the cabin's flat top and a box body's, recorded by
        # add_roof_extras (and by build_beetle for its dome) so bake_plan_uv can give the roof faces their own
        # flat-colour uv region.
        self.roof_plates = []
        # Which builder made the body: "onebox" (van, bus, APC, buggy, train), "cabbox", "threebox", "beetle",
        # "tractor", "trailer", "tank". bake_plan_uv reads it: a one-box body's roof is flat all the way to its ends,
        # so a top face there wears the roof colour instead of sampling the sprite's end-wall rows (below, and
        # item 26b).
        self.body_layout = "threebox"
        # The bonnet wings' zone as (wing_z0, wing_z1, x_edge fraction of the half width at z): the Medicar and the
        # 1950s Cop Car record it where they build their `wing_top_section` rings. bake_plan_uv paints the fender
        # (outboard of the valley) in the side's lacquer and the bonnet with its valley wall in the roof's —
        # the sprites draw the bonnet's outer band in the body's second colour (turn 866).
        self.wing_zone = None


# The one body being built by this run of the script.
BODY = BodyState()


def lerp(a, b, t):
    return a + (b - a) * t


def clip_profile_at(profile, zf):
    """`profile` with every row before `zf` dropped and a row interpolated at `zf`: the part of a measured contour
    that lies inside another slab is dropped so the contour starts where that slab ends."""
    rows = sorted([r for r in profile if len(r) >= 3], key=lambda r: float(r[0]))
    before = [r for r in rows if float(r[0]) < zf - 1e-9]
    after = [r for r in rows if float(r[0]) >= zf - 1e-9]
    if not before or not after:
        return rows
    a, b = before[-1], after[0]
    t = (zf - float(a[0])) / max(1e-9, float(b[0]) - float(a[0]))
    return [[zf, lerp(float(a[1]), float(b[1]), t), lerp(float(a[2]), float(b[2]), t)]] + after


def truncate_profile_at(profile, zf):
    """`profile` with every row after `zf` dropped and a row interpolated at `zf` (the mirror of `clip_profile_at`):
    a part whose rows run past a barrier keeps only the stretch in front of it."""
    rows = sorted([r for r in profile if len(r) >= 3], key=lambda r: float(r[0]))
    before = [r for r in rows if float(r[0]) < zf - 1e-9]
    after = [r for r in rows if float(r[0]) >= zf - 1e-9]
    if not before or not after:
        return rows
    a, b = before[-1], after[0]
    t = (zf - float(a[0])) / max(1e-9, float(b[0]) - float(a[0]))
    return before + [[zf, lerp(float(a[1]), float(b[1]), t), lerp(float(a[2]), float(b[2]), t)]]


def clamp(v, lo, hi):
    return lo if v < lo else hi if v > hi else v


# ---- the body's widths: the sprite's own outline, measured row by row (tools/cars.py) ---------------------
# The stations are the sprite's half widths, each the median of the art rows between its two neighbours (see
# tools/cars.py sample_rows), so the body keeps the outline the artist drew — the waist of a coupe, the taper of a
# nose — while a one-row dither or a notch (a wheel arch, a door handle) cannot dent it. The fitted sections the
# spec also carries (tools/cars/spritescan.py sections) are for reading the art, not for the body: they flattened a third of
# the sprite's width changes away (a coupe's waist turned into the roof's straight taper, Jefferson 31 lost 4 % IoU,
# the tow truck's bed 3 %).
# The measured outline is one station per measured row — 25 for a coupe — and every station is a ring of the loft
# (20 quads). The sprite's own outline is a straight line to within half a pixel over most of that length, so
# Ramer-Douglas-Peucker on the (z, half width) polyline keeps the stations the shape needs and drops the rest: on the
# 83 cars it leaves 44% of them, and after the wheel openings are refined again the body loses about half its
# triangles (tools/build_models.py prints the total). Half a pixel of the sprite is 0.004 cells.
# Turn 360: the tolerance came down to a third of a sprite pixel — the 0.0055 left six or seven stations along a
# coupe's body, and between two stations a straight chord the length of the door showed as a crease in the flank.
PROFILE_TOLERANCE = 0.0025


def simplify_profile(points, tolerance):
    """The (z, half width) polyline with only the stations it cannot be drawn without (Ramer-Douglas-Peucker)."""
    if len(points) < 3:
        return list(points)
    (x0, y0), (x1, y1) = points[0], points[-1]
    span = math.hypot(x1 - x0, y1 - y0) or 1e-9
    worst, index = -1.0, -1
    for i in range(1, len(points) - 1):
        x, y = points[i]
        distance = abs((y1 - y0) * x - (x1 - x0) * y + x1 * y0 - y1 * x0) / span
        if distance > worst:
            worst, index = distance, i
    if worst <= tolerance:
        return [points[0], points[-1]]
    return simplify_profile(points[:index + 1], tolerance)[:-1] + simplify_profile(points[index:], tolerance)


# The profile tolerance for a body lofted through the art's own rows (`DENSE_OUTLINE`): the rows are a real curve
# (a train's coupling, a van's cab), so the 0.0025 cell the 25 stations are thinned with keeps a ring at nearly every
# row — 15 % more triangles over the fleet for no visible gain (0.0025 -> 468k tris, 0.006 -> ~430k, the plan score
# the same to 0.0005 on the models measured: 006 0.9929 / 0.9927, 081 0.9427 / 0.9430, 003 0.9806 / 0.9806).
DENSE_PROFILE_TOLERANCE = 0.006


def dense_z(sub=2, top_of=None, reach_scale=1.0):
    """The body's z stations: the measured outline thinned to what it needs, then subdivided where a wheel arch is
    cut out of the flank — a wheel arch is a circle tested per face midpoint, and on the measured stations the sprite
    was measured along a circle is two quads and a corner. The widths are interpolated between the measured ones
    (`half_width_at`), so nothing about the sprite's shape changes — only how finely it is cut.

    `top_of(z)` is the height of the body's top at that station, for a builder whose top is a curve of z (a one-box
    van's cab, the tub's crown): that curve needs its own stations, or the windscreen ramp comes out as one long
    wedge (Ambulance 34 lost its rounded screen that way). Both profiles are thinned separately and kept together.
    `reach_scale` is the builder's wheel radius scale (a van's arch is 1.3x a car's, so the finer stations have to
    cover a wider stretch of the flank there)."""
    tol = DENSE_PROFILE_TOLERANCE if DENSE_OUTLINE else PROFILE_TOLERANCE
    kept = [z for z, _half in simplify_profile([(stations_z[i], smoothed[i]) for i in range(stations_count)], tol)]
    if top_of is not None:
        kept = sorted(set(kept) | {z for z, _top in
                                   simplify_profile([(z, top_of(z)) for z in stations_z], tol)})
    reach = WHEEL_RADIUS * ARCH_RADIUS * max(1.0, reach_scale)
    for arch_z in (z_front_wheel, z_rear_wheel):
        extra = []
        for i in range(len(kept) - 1):
            if kept[i + 1] <= arch_z - reach or kept[i] >= arch_z + reach:
                continue
            for k in range(1, sub):
                extra.append(kept[i] + (kept[i + 1] - kept[i]) * k / float(sub))
        kept = sorted(set(kept + extra))
    return kept


def outline_breaks(z0, z1, tolerance=None):
    """The stations between z0 and z1 where the measured outline turns: the stations inside the span thinned by
    `simplify_profile` (the same 0.5 art px the body lofts use through `dense_z`). A builder whose loft rings come
    from a fixed layout (build_cabbox's cab: bonnet, screen, cab's back and nine even steps) draws a chord between
    them, so a notch the art draws in the middle of the cab was a straight flank — the wrecked truck 076 reads 28-30
    art px over its rear cab rows against the 32 its rings chorded across (turn 736)."""
    if int(spec.get("car", -1)) in STATION_ONLY_BREAKS:
        return []
    tol = PROFILE_TOLERANCE if tolerance is None else tolerance
    pts = [(z, half_width_at(z)) for z in stations_z if z0 - 1e-9 <= z <= z1 + 1e-9]
    if len(pts) < 3:
        return []
    return [z for z, _half in simplify_profile(pts, tol)]


def half_width_at(z):
    """The sprite's half width at a z station, linearly interpolated between the measured ones."""
    if z <= stations_z[0]:
        return smoothed[0]
    if z >= stations_z[-1]:
        return smoothed[-1]
    t = (z - stations_z[0]) / (stations_z[-1] - stations_z[0]) * (stations_count - 1)
    i = int(t)
    return lerp(smoothed[i], smoothed[min(stations_count - 1, i + 1)], t - i)


def outline_half_at(z):
    """The sprite's own half width at z, row by row (`row_half_widths_px`: one measurement per art row, row 0 of
    the spec is the front, the same index the stations carry). The 25 stations are a median over six rows and a
    wavy outline — a tractor's bumper, waist and fender — steps between them; the rows are the silhouette itself.
    Falls back to `half_width_at` when the spec has no rows."""
    count = len(row_half_widths)
    if count < 2:
        return half_width_at(z)
    t = (z + length * 0.5) / length * (count - 1)
    if t <= 0.0:
        return row_half_widths[0]
    if t >= count - 1:
        return row_half_widths[-1]
    i = int(t)
    return lerp(row_half_widths[i], row_half_widths[i + 1], t - i)


def measured_half_at(z):
    """The sprite's own half width at z (the smoothed stations, before `straight_side` flattened the middle): the
    1940s bodies draw the waist between the wings there."""
    if z <= stations_z[0]:
        return smoothed_measured[0]
    if z >= stations_z[-1]:
        return smoothed_measured[-1]
    t = (z - stations_z[0]) / (stations_z[-1] - stations_z[0]) * (stations_count - 1)
    i = int(t)
    return lerp(smoothed_measured[i], smoothed_measured[min(stations_count - 1, i + 1)], t - i)


def raw_half_width_at(z):
    """The sprite's measured half width at z before `straight_side` widens the middle (the raw stations): the
    outline the art actually draws at the narrowing nose and tail, which the plan-uv edge test follows."""
    if z <= stations_z[0]:
        return half_widths[0]
    if z >= stations_z[-1]:
        return half_widths[-1]
    t = (z - stations_z[0]) / (stations_z[-1] - stations_z[0]) * (stations_count - 1)
    i = int(t)
    return lerp(half_widths[i], half_widths[min(stations_count - 1, i + 1)], t - i)


def station_half_width(index, z):
    # No waist at the axles: the arches cut the flank faces out of the loft already, and narrowing the body there
    # left the tyre standing out of the paint beside a dented flank — the wheel that stuck out sideways.
    half = smoothed[index] * TUB_NARROW
    return max(0.02, half)


# The same material colours cars.py writes: the game tints a car from its sprite (CarSlot), but the file's own
# colours are what a model seen outside the game (the contact sheet) and any un-tinted fallback show.
MATERIAL_COLOURS = {
    "car_paint": (0.72, 0.72, 0.72),
    "car_glass": (0.10, 0.13, 0.18),
    "car_trim": (0.16, 0.16, 0.17),
    "car_chrome": (0.78, 0.80, 0.84),
    "car_lamp": (1.00, 0.94, 0.68),
    "car_lamp_rear": (0.80, 0.10, 0.10),
    "car_underbody": (0.10, 0.10, 0.10),
    "car_bumper": (0.17, 0.17, 0.18),
    "car_tyre": (0.07, 0.07, 0.08),
    "car_rim": (0.72, 0.72, 0.76),
    "car_beacon_red": (0.92, 0.06, 0.05),
    "car_beacon_blue": (0.08, 0.28, 0.95),
    "car_beacon_amber": (1.00, 0.48, 0.04),
    "car_paint_door_0": (0.72, 0.72, 0.72),
    "car_paint_door_1": (0.72, 0.72, 0.72),
    "car_paint_door_2": (0.72, 0.72, 0.72),
    "car_paint_door_3": (0.72, 0.72, 0.72),
    "car_glass_door_0": (0.10, 0.13, 0.18),
    "car_glass_door_1": (0.10, 0.13, 0.18),
    "car_glass_door_2": (0.10, 0.13, 0.18),
    "car_glass_door_3": (0.10, 0.13, 0.18),
    "car_chrome_door_0": (0.78, 0.80, 0.84),
    "car_chrome_door_1": (0.78, 0.80, 0.84),
    "car_chrome_door_2": (0.78, 0.80, 0.84),
    "car_chrome_door_3": (0.78, 0.80, 0.84),
    **{"car_paint_door_%d%s" % (i, side): (0.72, 0.72, 0.72) for i in range(4) for side in ("L", "R")},
    **{"car_glass_door_%d%s" % (i, side): (0.10, 0.13, 0.18) for i in range(4) for side in ("L", "R")},
    "car_paint_turret": (0.72, 0.72, 0.72),
    "car_trim_turret": (0.16, 0.16, 0.17),
    "car_chrome_turret": (0.78, 0.80, 0.84),
    "car_roofsign": (1.00, 0.88, 0.42),
}
bm = bmesh.new()
# Faces of the parts that stand over the sprite's own tyres (mudguards, arch lips): they take the flank panel's
# paint instead of the plan or the rim band (see bake_plan_uv / forced_panel_uv).
uv_role_layer = bm.faces.layers.int.new("uv_role")
# Faces of the wheel-well drums: `check_wheels` lets them (and the tyre and its hub) inside a tyre's volume, and
# nothing else. Every tyre the builders made is recorded in `BODY.wheels` for the same check.
well_layer = bm.faces.layers.int.new("wheel_well")


class forced_panel_uv(object):
    """With this, every face added takes the flank panel's own paint: mudguards and arch lips sit over the sprite's
    tyres, so a plan or a band sample there was the rubber's colour, not the body's."""

    def __enter__(self):
        self.previous = BODY.uv_force_panel
        BODY.uv_force_panel = True

    def __exit__(self, *exc):
        BODY.uv_force_panel = self.previous


class forced_plan_uv(object):
    """With this, every face added reads the sprite's plan art (uv_role 3) whatever its distance to the outline."""

    def __enter__(self):
        self.previous = BODY.uv_force_plan
        BODY.uv_force_plan = True

    def __exit__(self, *exc):
        BODY.uv_force_plan = self.previous


for i, name in enumerate(MATERIALS):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    colour = MATERIAL_COLOURS.get(name, (0.8, 0.8, 0.8))
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (colour[0], colour[1], colour[2], 1.0)
        bsdf.inputs["Metallic"].default_value = 0.6 if name == "car_chrome" else 0.0
        bsdf.inputs["Roughness"].default_value = 0.35 if name in ("car_chrome", "car_glass") else 0.7
    mat.diffuse_color = (colour[0], colour[1], colour[2], 1.0)


def to_blender(p):
    return Vector((p[0], -p[2], p[1]))


def V(p):
    return bm.verts.new(to_blender(p))


def add_face(verts, material, outward, smooth=True):
    """One face, wound so its normal points along `outward` (model axes: x right, y up, front -z)."""
    # A rounded section can hand the loft two coincident corners (an extra band level landing on a curve sample),
    # and a quad with a repeated corner triangulates into a zero-area triangle. Drop the duplicate corners, and a
    # face with no area left, here instead of shipping degenerate triangles in every model.
    clean = []
    for v in verts:
        if any((v.co - c.co).length_squared < 1e-12 for c in clean):
            continue
        clean.append(v)
    if len(clean) < 3:
        return None
    normal = Vector((0.0, 0.0, 0.0))
    for i in range(len(clean)):
        a = clean[i].co
        b = clean[(i + 1) % len(clean)].co
        normal.x += (a.y - b.y) * (a.z + b.z)
        normal.y += (a.z - b.z) * (a.x + b.x)
        normal.z += (a.x - b.x) * (a.y + b.y)
    if normal.length_squared < 1e-14:
        return None
    f = bm.faces.new(clean)
    f.material_index = material
    f.smooth = smooth
    f[uv_role_layer] = 3 if BODY.uv_force_plan else (1 if BODY.uv_force_panel else (2 if BODY.glass_plan_uv else 0))
    f.normal_update()
    if f.normal.dot(to_blender(outward)) < 0.0:
        f.normal_flip()
    return f


def box(centre, size, material):
    cx, cy, cz = centre
    hx, hy, hz = size[0] / 2.0, size[1] / 2.0, size[2] / 2.0
    corners = [
        Vector((cx - hx, cy - hy, cz - hz)), Vector((cx + hx, cy - hy, cz - hz)),
        Vector((cx + hx, cy + hy, cz - hz)), Vector((cx - hx, cy + hy, cz - hz)),
        Vector((cx - hx, cy - hy, cz + hz)), Vector((cx + hx, cy - hy, cz + hz)),
        Vector((cx + hx, cy + hy, cz + hz)), Vector((cx - hx, cy + hy, cz + hz)),
    ]
    vs = [V(c) for c in corners]
    for quad_idx, normal in (
            ((0, 1, 2, 3), (0, 0, -1)), ((5, 4, 7, 6), (0, 0, 1)),
            ((4, 0, 3, 7), (-1, 0, 0)), ((1, 5, 6, 2), (1, 0, 0)),
            ((3, 2, 6, 7), (0, 1, 0)), ((4, 5, 1, 0), (0, -1, 0))):
        add_face([vs[i] for i in quad_idx], material, Vector(normal), smooth=False)


def tri(p0, p1, p2, material, normal):
    add_face([V(p0), V(p1), V(p2)], material, Vector(normal), smooth=False)


def quad(p0, p1, p2, p3, material, normal):
    add_face([V(p0), V(p1), V(p2), V(p3)], material, Vector(normal), smooth=False)


def add_welded_grid(grid_pts, mat_of, outward_of=None, smooth=True, sharp_perimeter=False):
    """A grid of points grid_pts[r][c] = (x, y, z) built as one welded quad sheet: neighbouring faces share their
    BMVert references (V(p) is called once per grid point), so the surface shades continuously and has no internal
    boundary edges. Rows run along z decreasing and columns along x increasing so each face's cross product points
    up/outward; `outward_of(r, c, mid)` can override the orientation. `mat_of` is a material index or a callable
    (r, c, mid) -> index."""
    if not grid_pts or len(grid_pts) < 2 or len(grid_pts[0]) < 2:
        return []
    rn, cn = len(grid_pts), len(grid_pts[0])
    verts = [[V(p) for p in row] for row in grid_pts]
    mat_fn = mat_of if callable(mat_of) else (lambda _r, _c, _m: mat_of)
    faces = []
    for r in range(rn - 1):
        for c in range(cn - 1):
            p00, p01 = grid_pts[r][c], grid_pts[r][c + 1]
            p11, p10 = grid_pts[r + 1][c + 1], grid_pts[r + 1][c]
            mid = ((p00[0] + p11[0]) * 0.5, (p00[1] + p11[1]) * 0.5, (p00[2] + p11[2]) * 0.5)
            if outward_of is not None:
                out = Vector(outward_of(r, c, mid))
            else:
                out = (Vector(p01) - Vector(p00)).cross(Vector(p10) - Vector(p00))
            f = add_face([verts[r][c], verts[r][c + 1], verts[r + 1][c + 1], verts[r + 1][c]],
                         mat_fn(r, c, mid), out, smooth=smooth)
            if f is not None:
                faces.append(f)
    if sharp_perimeter and faces:
        border_verts = set(verts[0] + verts[-1] + [row[0] for row in verts] + [row[-1] for row in verts])
        for v in border_verts:
            for e in v.link_edges:
                if e.is_boundary or (e.verts[0] in border_verts and e.verts[1] in border_verts):
                    e.smooth = False
    return faces


def tube(p0, p1, radius, material, sides=10, radius_end=None, cap=True):
    """A round tube (or cone when radius_end differs) between two model-space points."""
    a, b = Vector(p0), Vector(p1)
    d = b - a
    ln = d.length
    if ln < 1e-6:
        return
    d = d / ln
    up = Vector((0.0, 0.0, 1.0)) if abs(d.z) < 0.9 else Vector((0.0, 1.0, 0.0))
    u = d.cross(up)
    u = u / u.length if u.length else Vector((1.0, 0.0, 0.0))
    v = d.cross(u)
    r_end = radius if radius_end is None else radius_end
    ring_a, ring_b = [], []
    for s in range(sides):
        ang = 2.0 * math.pi * s / sides
        off = u * math.cos(ang) + v * math.sin(ang)
        ring_a.append(V(a + off * radius))
        ring_b.append(V(b + off * r_end))
    for s in range(sides):
        j = (s + 1) % sides
        mid = 2.0 * math.pi * (s + 0.5) / sides
        outward = u * math.cos(mid) + v * math.sin(mid)
        add_face([ring_a[s], ring_a[j], ring_b[j], ring_b[s]], material, outward)
    if cap:
        ca, cb = V(a), V(b)
        for s in range(sides):
            j = (s + 1) % sides
            add_face([ca, ring_a[j], ring_a[s]], material, -d, smooth=False)
            add_face([cb, ring_b[s], ring_b[j]], material, d, smooth=False)


def poly_tube(points, radius, material, sides=8, radius_end=None, cap=True, side=None):
    """A tube bent through a chain of points (a bar following a curved face): `tube()` is straight, and a chain of
    straight tubes left a step and an open ring at every joint. `side` is the ring's first axis (not parallel to the
    chain); the second is the chain's tangent crossed with it, so the rings stay untwisted along the chain."""
    pts = [Vector(p) for p in points]
    n = len(pts)
    if n < 2:
        return
    r_end = radius if radius_end is None else radius_end
    axis = Vector(side) if side is not None else None
    rings, dirs, bases = [], [], []
    for i, p in enumerate(pts):
        a = pts[max(0, i - 1)]
        b = pts[min(n - 1, i + 1)]
        d = b - a
        if d.length < 1e-9:
            d = Vector((0.0, 1.0, 0.0))
        d = d.normalized()
        if axis is None:
            up = Vector((0.0, 0.0, 1.0)) if abs(d.z) < 0.9 else Vector((0.0, 1.0, 0.0))
            u = d.cross(up)
            u = u.normalized() if u.length > 1e-9 else Vector((1.0, 0.0, 0.0))
        else:
            u = axis - d * axis.dot(d)
            u = u.normalized() if u.length > 1e-9 else Vector((1.0, 0.0, 0.0))
        v = d.cross(u)
        r = lerp(radius, r_end, i / float(n - 1))
        dirs.append(d)
        bases.append((u, v))
        rings.append([V(p + (u * math.cos(2.0 * math.pi * s / sides) +
                              v * math.sin(2.0 * math.pi * s / sides)) * r) for s in range(sides)])
    for i in range(n - 1):
        (u, v) = bases[i]
        for s in range(sides):
            j = (s + 1) % sides
            mid = 2.0 * math.pi * (s + 0.5) / sides
            outward = u * math.cos(mid) + v * math.sin(mid)
            add_face([rings[i][s], rings[i][j], rings[i + 1][j], rings[i + 1][s]], material, outward)
    if cap:
        for end, ring, d in ((pts[0], rings[0], -dirs[0]), (pts[-1], rings[-1], dirs[-1])):
            c = V(end)
            for s in range(sides):
                j = (s + 1) % sides
                add_face([c, ring[j], ring[s]], material, d, smooth=False)


def glass_round_allow(half, radius, edge, span):
    """Half width a glass pane still has at `edge` from its own end, with rounded corners of `radius`.

    `edge` is the distance along the car from the pane's nearer end and `span` the pane's own length along the car.
    A corner is a quarter of a circle: at the end of the pane the glass is `radius` narrower, and it reaches its full
    `half` once it is `radius` inside. `radius` is clamped to the pane's length and to most of its width so a bad
    measurement cannot eat the screen."""
    if span <= 1e-6 or radius <= 1e-6:
        return half
    r = max(1e-6, min(radius, span * 0.5))
    k = min(1.0, max(0.0, edge / r))
    shrink = r * (1.0 - math.sqrt(max(0.0, 1.0 - (1.0 - k) * (1.0 - k))))
    return max(0.0, half - min(shrink, half * 0.9))


def panel_window_ok(z, y, z0, z1, y0, y1, margin, radius, margin_rear=None):
    """Is (z, y) inside the glass let into a panel that spans z0..z1 along the car and y0..y1 up it: a frame strip
    `margin` wide at both ends of the panel and corners rounded with `radius` (a quarter circle). A door's window is
    a rounded rectangle inside the door, not the whole panel. `margin_rear` (turn 981, review 2, D1-3.3) sets the
    frame at the z1 end on its own: a pane that faces a neighbouring door's pane across the B pillar keeps only
    its own narrow share of the post there."""
    m = min(margin, max(1e-4, (z1 - z0) * 0.5) * 0.35)
    m2 = m if margin_rear is None else min(margin_rear, max(1e-4, (z1 - z0) * 0.5) * 0.35)
    lo, hi = z0 + m, z1 - m2
    zc, yc = (lo + hi) * 0.5, (y0 + y1) * 0.5
    hz, hy = max(1e-4, (hi - lo) * 0.5), max(1e-4, (y1 - y0) * 0.5)
    r = max(1e-4, min(radius, hz, hy * 0.95))
    ax = max(abs(z - zc) - (hz - r), 0.0)
    ay = max(abs(y - yc) - (hy - r), 0.0)
    return ax * ax + ay * ay <= r * r


# A rounded screen corner is at most this share of the band's length (the clamp every builder applies, so the loft's
# own stations cannot cut a long staircase out of the pane). A band the sprite drew square — or one the sprite scan
# could not read at all, which is most vans and buses — still gets the rounded corner the art draws on the cars it
# could read, so every screen is a rounded rectangle in plan and not a sheet cut off square.
GLASS_CORNER_DEFAULT = 0.22


def glass_band_params(glass, key):
    """The measured width, taper and corner rounding of one screen band (spritescan.SpriteParts._glass_band): the
    fraction of the body's half width the glass reaches, the share of the band's length its corners round over, and
    the half widths the band starts and ends at (`half_front` .. `half_rear`, the taper of the pane in plan — a
    split rear window's V narrows to the tail, a windscreen widens to the roof; equal to `half` when the art draws no
    taper). A band the sprite did not measure keeps `half` at 0 (the caller then takes the band's own width from the
    body) but its corners still default to a rounded one."""
    rec = (glass or {}).get(key) or {}
    half = float(rec.get("half") or 0.0)
    # A band measured wider than the body itself (over 1.0, or close enough to stretch the pane over the whole
    # roof edge) is pulled back so a painted pillar stays standing at both sides of the screen.
    if half > 0.90:
        half = 0.90
    corner_front = float(rec.get("corner_front") or 0.0)
    corner_rear = float(rec.get("corner_rear") or 0.0)
    if corner_front <= 0.0:
        corner_front = GLASS_CORNER_DEFAULT
    if corner_rear <= 0.0:
        corner_rear = GLASS_CORNER_DEFAULT
    half_front = min(half, float(rec.get("half_front") or 0.0)) if half > 0.0 else 0.0
    half_rear = min(half, float(rec.get("half_rear") or 0.0)) if half > 0.0 else 0.0
    if half_front <= 0.0 or half_rear <= 0.0:
        half_front = half_rear = half
    # A top-down sprite draws the windscreen's front edge as an arch (its middle reaches further forward than its
    # corners), so the band's first rows hold only the tip of the arc and the Theil-Sen fit reads the band as
    # widening towards the roof. No glasshouse has such a screen — the A pillars lean in — so a band measured wider
    # at its roof end than at its cowl takes the band's own width at both ends: 17 of the 39 measured windscreens
    # came out an inverted trapezoid (the Cop Car's base was 0.289 of the half width against 0.656 at the roof)
    # and their panes narrowed to a 13 cm slot at the cowl (turn 583).
    if key == "windscreen_band" and half_front < half_rear:
        half_front = max(half_rear, half * 0.92)
    return half, corner_front, corner_rear, half_front, half_rear


def band_half_at(half, half_front, half_rear, t):
    """The half width of a screen band at the share `t` of its length: the straight taper the sprite draws, or the
    band's own `half` where the art gave none (or `half` is 0 — the band was never measured)."""
    if half_front <= 0.0 or half_rear <= 0.0:
        return half
    return clamp(lerp(half_front, half_rear, clamp(t, 0.0, 1.0)), 0.0, half if half > 0.0 else 1.0)


# Intermediate points across the lid between its edge and the centre line (turn 831). With only the centre vertex
# the lid was two flat planes meeting at a ridge along the axis — the "tent" the review saw on every bonnet, roof
# and boot. Three points on the crown's parabola either side of the axis give the lid a dome instead.
LID_STEP_FRACTIONS = (0.75, 0.50, 0.25)


class Section(list):
    """A ring's section: ((x, y), (nx, ny), band tag) points in perimeter order, plus `lid_edge` — the index of the
    point where the flank's wall turns over into the lid (the point the screens clamp their width to). Carried so a
    polyline re-sampled from the section (`wall_polyline`) still knows which point is the lid's own edge."""
    lid_edge = None


def sections_by_station(used, sections):
    """A lookup (round(z, 9), round(y_bottom, 9)) -> the section the loft built for that ring (turn 985).

    A ring the wheel arch lifted carries the cut height as its bottom; the builder's own `*_section_of(station)`
    rebuilt the section from that tuple and so squeezed it (the `rounded_section` y_cut fix). Looking the ring's
    own section up keeps glass panes and wall readers on the very surface the loft drew. A station whose bottom is
    the nominal one (the `*_plain_sections`) misses the lookup and is built as before."""
    out = {}
    for r, sec in zip(used or (), sections or ()):
        out.setdefault((round(float(r[0]), 9), round(float(r[2]), 9)), sec)
    return out


def clamp_band_levels(y_bottom, y_top, extra_levels):
    """The flank's extra band levels clamped inside the section, and kept apart: at a station a wheel arch lifted the
    sill over the lower levels they all clamped to the same floor (y_bottom + 2 % of the height), stacking coincident
    section points, and the next level a fraction of a millimetre above made a needle triangle between the rings
    (turn 509). Consecutive levels are pushed up by at least 2 % of the section's height; the callers pass them
    ascending (a sill, a belt, ...), which is the order the section tags keep."""
    h = max(1e-5, y_top - y_bottom)
    lo, hi = y_bottom + h * 0.02, y_top - h * 0.02
    gap = h * 0.02
    out = []
    for raw in extra_levels:
        y = max(lo, min(hi, raw))
        if out and y - out[-1] < gap:
            y = min(hi, out[-1] + gap)
        out.append(y)
    return out


def rounded_section(half_width, y_bottom, y_top, radius, top_scale, arc=4, extra_levels=(), barrel=True, crown=0.0,
                    bulge=0.0, lid_relief=None, y_cut=None):
    """A closed cross-section in the x/y plane. Passenger cars use `barrel=True`: a rocker fillet out of the floor,
    the widest point at mid-height (the shoulder) and tumblehome into the crown. Boxy bodies (vans, trucks, buses,
    containers) pass `barrel=False`: the flank stays a straight vertical plane from a short rocker fillet to the
    rounded top edge, so the side panel reads flat instead of bulging. `radius` is kept for the old callers.
    `crown` lifts the middle of the lid over its edges (a share of the section's height) and `bulge` swells a flat
    flank a little at mid height (a share of the half width): both are subtle, just enough that the surface catches
    the light in a gradient instead of reading as a sheet of plywood.
    Each point carries its outward normal and a flank-band tag (-1 when it is not one of the extra flank levels;
    the band between two consecutive extra levels gets the lower tag)."""
    half_width = max(half_width, 0.002)
    y_top = max(y_top, y_bottom + 0.004)
    h = y_top - y_bottom
    # Turn 988 (review 1, D1-1.1): the wheel arch cuts the floor at `y_cut`, not the section. The flank curve, the
    # shoulder and the crown stay measured from the nominal `y_bottom`, and the ring starts at `y_cut` on that same
    # curve (at `flank_x(y_cut)`, not at 0.84 of the half width). The old code lifted `y_bottom` before building the
    # section: over an axle the height shrank by 60-80 %, the shoulder slid up under the lid edge and the flank
    # folded in to 84 % of its width — a dent in the side of every car right over each wheel.
    y_cut = y_bottom if y_cut is None else max(y_bottom, min(float(y_cut), y_top - 0.004))
    y_span = max(y_top - y_cut, 1e-5) / max(y_top - y_bottom, 1e-9)
    top_w = half_width * max(0.15, min(0.98, top_scale))
    if barrel:
        bottom_w = half_width * 0.84
        shoulder = y_bottom + h * 0.46
        arc = max(3, int(arc))
    else:
        bottom_w = half_width * 0.94
        shoulder = y_top - h * 0.14
        arc = max(2, int(arc) - 2)

    def flank_x(y):
        if barrel:
            if y <= shoulder:
                t = max(0.0, min(1.0, (y - y_bottom) / max(1e-5, shoulder - y_bottom)))
                return half_width * (0.84 + 0.16 * math.sin(t * math.pi * 0.5))
            t = max(0.0, min(1.0, (y - shoulder) / max(1e-5, y_top - shoulder)))
            return top_w + (half_width - top_w) * (math.cos(t * math.pi * 0.5) ** 0.85)
        rocker = y_bottom + h * 0.10
        if y <= rocker:
            t = max(0.0, min(1.0, (y - y_bottom) / max(1e-5, rocker - y_bottom)))
            return half_width * (0.94 + 0.06 * math.sin(t * math.pi * 0.5))
        if y <= shoulder:
            if bulge > 0.0:
                t = max(0.0, min(1.0, (y - rocker) / max(1e-5, shoulder - rocker)))
                return half_width * (1.0 - bulge * (1.0 - math.sin(t * math.pi)))
            return half_width
        t = max(0.0, min(1.0, (y - shoulder) / max(1e-5, y_top - shoulder)))
        return top_w + (half_width - top_w) * (math.cos(t * math.pi * 0.5) ** 0.85)

    level_ys = clamp_band_levels(y_cut, y_top, extra_levels)

    def safe_y(y, step):
        # Every station must keep the same number of section points (the loft stitches rings point-for-point).
        # A curve sample that lands on an extra band level is moved to the middle of the gap beside it instead of
        # dropped. The old nudge (`y += h * 0.006`) left a 1 mm band between the sample and the level, and a 1 mm
        # wide cell between two stations 8 cm apart is a needle triangle in every station pair of the loft (284 of
        # the 363 `--slivers` needles of car_000 were these, turn 474).
        for lv in level_ys:
            if abs(y - lv) < step * 0.42:
                y = lv + (step * 0.5 if y >= lv else -step * 0.5)
        return max(y_cut + h * 0.002, min(y_top - h * 0.002, y))

    def cut_y(y):
        # The sample heights keep their share of the nominal curve, squeezed into what the arch left (an affine
        # map of [y_bottom, y_top] onto [y_cut, y_top]) — the same point count on every ring, so the loft still
        # stitches them, and every point on the same unchanged `flank_x`.
        return y_cut + (y - y_bottom) * y_span

    bot_x = flank_x(y_cut)
    right = [(bot_x, y_cut, -1)]
    arc_step = (shoulder - y_bottom) / arc
    for i in range(1, arc + 1):
        y = safe_y(cut_y(y_bottom + arc_step * i), arc_step * y_span)
        right.append((flank_x(y), y, -1))
    upper_steps = max(3, arc if barrel else 4)
    upper_step = (y_top - shoulder) / upper_steps
    for i in range(1, upper_steps + 1):
        y = safe_y(cut_y(shoulder + upper_step * i), upper_step * y_span)
        right.append((flank_x(y), y, -1))
    for j, y in enumerate(level_ys):
        right.append((flank_x(y), y, j))
    if crown > 0.0:
        # The lid sags towards its edges: the middle of the roof, the bonnet or the boot stands `crown` above the
        # edge where it meets the flank. The lid itself (x <= top_w) drops as the square of x; the shoulder arc
        # above `y_mid` drops by the same amount faded in over height, the extra band levels included. The old
        # `crown * h * (x / top_w) ** 2` on every point above the shoulder dropped the shoulder (x up to half the
        # width, so up to 5x the crown) below the flank point beside it and folded the section over itself — the
        # wall polyline the glass panels read their rows off came out as a zigzag (turn 404).
        y_mid = min(shoulder, y_top - max(2.5 * crown * h, 1e-6))

        def crown_y(x, y):
            if y <= y_mid:
                return y
            if x <= top_w + 1e-9:
                return y - crown * h * (x / max(top_w, 1e-5)) ** 2
            t = max(0.0, min(1.0, (y - y_mid) / max(y_top - y_mid, 1e-5)))
            return y - crown * h * (t * t * (3.0 - 2.0 * t))

        right = [(x, crown_y(x, y), tag) for x, y, tag in right]
    right.sort(key=lambda p: p[1])
    # The lid's own points: the edge the wall turns over at, then LID_STEP_FRACTIONS of it on the crown's own
    # parabola (turn 831) — without them the lid was one chord to the centre vertex and read as a tent.
    edge_i = len(right) - 1
    ex, ey = right[edge_i][0], right[edge_i][1]
    # Turn 850 (plan P1): `lid_relief(x)` lifts the lid's own points by the art's high-pass shading (a bonnet scoop,
    # a rib, a shut line) — a few millimetres, kept monotone (a dipped point may not fall below the one outboard of
    # it, or the ring would fold over itself and the loft's normals turn inside out).
    top_y = y_top
    if lid_relief is None:
        for f in LID_STEP_FRACTIONS:
            right.append((ex * f, y_top - (y_top - ey) * f * f, -1))
    else:
        prev_y = ey
        for f in LID_STEP_FRACTIONS:
            x = ex * f
            y = y_top - (y_top - ey) * f * f + lid_relief(x)
            y = max(y, prev_y + 0.0004)
            prev_y = y
            right.append((x, y, -1))
        top_y = max(y_top + lid_relief(0.0), prev_y + 0.0004)
    # The floor is three faces across the car, not one slab: the outer pair are the faces that have to be cut
    # where the wheel arch is (the tub's underside ran straight through the tyres), and a single bottom quad could
    # only be kept or dropped whole.
    raw = (right + [(0.0, top_y, -1)] + [(-x, y, tag) for x, y, tag in reversed(right)] +
           [(-bot_x * 0.55, y_cut, -1), (bot_x * 0.55, y_cut, -1)])
    out = Section()
    n = len(raw)
    for i, (x, y, tag) in enumerate(raw):
        xp, yp, _ = raw[(i - 1) % n]
        xn, yn, _ = raw[(i + 1) % n]
        tx, ty = xn - xp, yn - yp
        ln = math.hypot(tx, ty) or 1.0
        out.append(((x, y), (ty / ln, -tx / ln, 0.0), tag))
    out.lid_edge = edge_i
    return out


def greenhouse_section(half_base, y_bottom, y_top, top_scale, arc=8, extra_levels=(), crown=0.0, round_frac=0.0,
                       lid_relief=None):
    """A cabin's cross-section: no flank of its own, only a glasshouse standing on the body — widest where it meets
    the body's shoulder, its wall tumbling in a few degrees to a rounded roof rail and a flat roof over
    `±top_w`. `rounded_section` builds a box with rounded top corners whose bottom is `0.84` of its half width:
    standing that on a body 14 % wider left the cabin sitting on the bonnet as a second block with a shelf round
    it. The caller passes the body's own top edge as `half_base`, so the cabin's wall continues the shoulder
    instead of stepping in off it.

    The wall is not the old quarter-ellipse over the whole height: that made every cabin a dome (user, turn 411:
    "a dome instead of a roof, the cars look like coffins") and its side glass lay at 40 degrees. The wall rises
    almost straight from the shoulder (an eased tumblehome, vertical at both ends) and the rail corner is a small
    radius, so the roof reads as a slab with a rail and the side glass stays on the wall.

    `round_frac` (0..1, turn 798) turns that slab into an arch: the rail's radius grows over the section's height,
    the arc reaches out to the whole remaining half width and the samples move from the wall onto the arc. A cone
    needs it — the tail of the Romero's cabin carried the roof's flat lid and its two sharp corners down to the boot,
    which is what read as a faceted tent rather than a cone. The point count is the same at every value (the loft
    matches the rings vertex for vertex), so the tail can blend into it station by station."""
    half_base = max(half_base, 0.002)
    y_top = max(y_top, y_bottom + 0.004)
    h = y_top - y_bottom
    top_w = half_base * max(0.15, min(0.94, top_scale))
    radius = max(0.0012, min(h * lerp(0.18, 0.92, round_frac),
                             max(0.0, half_base - top_w) * lerp(0.45, 4.0, round_frac)))
    rail_w = max(1e-4, lerp(radius, max(1e-4, half_base - top_w), round_frac))
    y_rail = y_top - radius
    wall_top = top_w + rail_w

    def flank_x(y):
        if y <= y_rail:
            t = max(0.0, min(1.0, (y - y_bottom) / max(1e-5, y_rail - y_bottom)))
            return half_base + (wall_top - half_base) * (t * t * (3.0 - 2.0 * t))
        c = max(0.0, min(1.0, (y - y_rail) / max(radius, 1e-6)))
        return top_w + rail_w * math.sqrt(max(0.0, 1.0 - c * c))

    level_ys = clamp_band_levels(y_bottom, y_top, extra_levels)

    def safe_y(y, step):
        # As in rounded_section: a curve sample that lands on a band level is moved to the middle of the gap beside
        # it instead of being nudged h * 0.006 away, which left a 1 mm pair in every station (`--slivers`, turn 474).
        for lv in level_ys:
            if abs(y - lv) < step * 0.42:
                y = lv + (step * 0.5 if y >= lv else -step * 0.5)
        return max(y_bottom + h * 0.002, min(y_top - h * 0.002, y))

    right = [(half_base, y_bottom, -1)]
    steps = max(3, int(arc))
    wall_steps = max(1, int(round(steps * lerp(0.5, 0.14, round_frac))))
    wall_step = (y_rail - y_bottom) / float(wall_steps)
    for i in range(1, wall_steps + 1):
        y = safe_y(y_bottom + wall_step * i, wall_step)
        right.append((flank_x(y), y, -1))
    rail_steps = max(2, steps - wall_steps)
    rail_step = radius / float(rail_steps)
    for i in range(1, rail_steps + 1):
        y = safe_y(y_rail + rail_step * i, rail_step)
        right.append((flank_x(y), y, -1))
    for j, y in enumerate(level_ys):
        right.append((flank_x(y), y, j))
    if crown > 0.0:
        # The roof's middle stands `crown` of the section height over its edge. The lid edge drops by that much and
        # the rail's rise over the wall is scaled with the same factor, so the section stays monotonic in y (the
        # glass band levels included — the panels read their rows off this polyline, and a level left unfolded
        # beside a dropped sample made it a zigzag, turn 404).
        edge_drop = min(crown * h, radius * 0.8)

        def crown_y(x, y):
            if y <= y_rail:
                return y
            c = max(0.0, min(1.0, (y - y_rail) / max(radius, 1e-6)))
            return y_rail + radius * c * (1.0 - edge_drop / max(radius, 1e-6))

        right = [(x, crown_y(x, y), tag) for x, y, tag in right]
    right.sort(key=lambda p: p[1])
    # The roof's own points across the lid, on the crown's parabola (turn 831, as in rounded_section): the rail's
    # top edge, then LID_STEP_FRACTIONS of it in to the centre line.
    edge_i = len(right) - 1
    ex, ey = right[edge_i][0], right[edge_i][1]
    if lid_relief is None:
        for f in LID_STEP_FRACTIONS:
            right.append((ex * f, y_top - (y_top - ey) * f * f, -1))
        top_y = y_top
    else:
        # Plan P1 (turn 855): the art's high-pass shading lifts the roof's lid points (a rib, a roof seam) by
        # `lid_relief(x)`; kept monotone so a dip cannot fold the ring over itself.
        prev_y = ey
        for f in LID_STEP_FRACTIONS:
            x = ex * f
            y = y_top - (y_top - ey) * f * f + lid_relief(x)
            y = max(y, prev_y + 0.0004)
            prev_y = y
            right.append((x, y, -1))
        top_y = max(y_top + lid_relief(0.0), prev_y + 0.0004)
    raw = right + [(0.0, top_y, -1)] + [(-x, y, tag) for x, y, tag in reversed(right)]
    out = Section()
    n = len(raw)
    for i, (x, y, tag) in enumerate(raw):
        xp, yp, _ = raw[(i - 1) % n]
        xn, yn, _ = raw[(i + 1) % n]
        tx, ty = xn - xp, yn - yp
        ln = math.hypot(tx, ty) or 1.0
        out.append(((x, y), (ty / ln, -tx / ln, 0.0), tag))
    out.lid_edge = edge_i
    return out


def wall_polyline(stations, section_of, z):
    """The body's wall at z as the loft builds it: the two neighbouring rings' sections interpolated vertex for
    vertex (the right hand side of the section, from the bottom up the flank and out over the lid to the centre).
    Re-sampling a section from averaged station numbers differs from that by a few millimetres, and a few
    millimetres is enough for the body's own polyline to come through a flat glass panel as a pale stripe."""
    lo = hi = None
    for st in stations:
        if st[0] <= z + 1e-9:
            lo = st
        elif hi is None:
            hi = st
    if lo is None:
        lo = stations[0]
    if hi is None or hi is lo or hi[0] - lo[0] < 1e-9:
        hi, u = lo, 0.0
    else:
        u = (z - lo[0]) / (hi[0] - lo[0])
    a, b = section_of(lo), section_of(hi)
    pts = [(p[0] + (q[0] - p[0]) * u, p[1] + (q[1] - p[1]) * u)
           for (p, _na, _ta), (q, _nb, _tb) in zip(a, b)]
    # The ring closes across the floor with a spare positive-x point after the lid centre: stop at the centre, or
    # `pts[-2]` (the lid edge every screen caller reads) lands on the centre line and collapses the pane to a sliver.
    out = Section()
    for q in pts:
        if q[0] >= -1e-9:
            out.append(q)
            if q[0] <= 1e-9 and len(out) > 1:
                break
    # The section's own lid edge (index into the ring) survives the prefix: the crowned sections carry
    # LID_STEP_FRACTIONS points across the lid between it and the centre line (turn 831).
    li = getattr(a, "lid_edge", None)
    if li is not None and 0 <= li < len(out) - 1:
        out.lid_edge = li
    return out


def wall_x_at(pts, y):
    """The half width of a wall polyline at height y."""
    for i in range(len(pts) - 1):
        (x0, y0), (x1, y1) = pts[i], pts[i + 1]
        if abs(y1 - y0) < 1e-9:
            continue
        if (y0 - y) * (y1 - y) <= 0.0:
            return lerp(x0, x1, (y - y0) / (y1 - y0))
    return pts[0][0] if y <= pts[0][1] else pts[-1][0]


def wall_y_at(pts, x):
    """The height of a wall polyline at half width x, read from the centre line outwards over the lid."""
    # Past the wall's widest point there is no surface to read: the panel's own half width has to be clamped to the
    # wall's first, or a row that reaches past a tapered nose or tail falls to the bottom of the section and the glass
    # folds over itself. On a rounded section the widest point is the shoulder; the lid edge the screen callers clamp
    # to stays their own `pts[-2][0]`.
    ax = min(abs(x), max(q[0] for q in pts))
    prev = pts[-1]
    for k in range(len(pts) - 1, 0, -1):
        cur = pts[k - 1]
        if cur[0] >= ax - 1e-9:
            if cur[0] - prev[0] < 1e-9:
                return prev[1]
            return lerp(prev[1], cur[1], (ax - prev[0]) / (cur[0] - prev[0]))
        prev = cur
    return prev[1]


# How far each window pane's corner vertex moves in along its two edges: 0 is a square corner, 0.5 the middle of the
# first cell. A bevel of about a third of a cell reads as the rounded corner the sprite draws.
kGlassCorner = 0.34


def add_glass_panel(grid, material, out_hint, offset=0.0022, bevel=(True, True), plan_art=False,
                    bevel_cols=(True, True)):
    """One glass panel: a grid of rows of points (x, y, z) lying on the body's own wall, lifted `offset` off it along
    the surface's normal so the paint underneath never shows through. Every row keeps the wall's own vertices, so
    the panel's chords are the mesh's chords and the two surfaces stay a hair apart over their whole area."""
    if not grid or not grid[0]:
        return
    rows_n, cols_n = len(grid), len(grid[0])
    if any(len(row) != cols_n for row in grid):
        raise ValueError("glass panel grid is ragged: row lengths %s" % sorted({len(row) for row in grid}))
    hint_at = out_hint if callable(out_hint) else (lambda _x, _y, _z, h=Vector(out_hint): h)
    nrm = [[None] * cols_n for _ in range(rows_n)]
    for i in range(rows_n):
        for j in range(cols_n):
            i0, i1 = max(0, i - 1), min(rows_n - 1, i + 1)
            j0, j1 = max(0, j - 1), min(cols_n - 1, j + 1)
            du = Vector((grid[i1][j][0] - grid[i0][j][0], grid[i1][j][1] - grid[i0][j][1],
                         grid[i1][j][2] - grid[i0][j][2]))
            dv = Vector((grid[i][j1][0] - grid[i][j0][0], grid[i][j1][1] - grid[i][j0][1],
                         grid[i][j1][2] - grid[i][j0][2]))
            hints = hint_at(grid[i][j][0], grid[i][j][1], grid[i][j][2])
            nv = du.cross(dv)
            if nv.length < 1e-12:
                nv = Vector(hints)
            nv.normalize()
            if nv.dot(hints) < 0.0:
                nv = -nv
            nrm[i][j] = nv
    verts = [[V((grid[i][j][0] + nrm[i][j].x * offset, grid[i][j][1] + nrm[i][j].y * offset,
                 grid[i][j][2] + nrm[i][j].z * offset)) for j in range(cols_n)] for i in range(rows_n)]
    # Rounded corners: the four corner vertices move in along both edges of the pane, so the outline is a bevel and not
    # a square corner (the art draws its windows with rounded corners). The point stays inside the corner cell, so it
    # still lies on the surface the panel was laid on.
    if rows_n >= 3 and cols_n >= 3:
        for i, di, j, dj in ((0, 1, 0, 1), (0, 1, cols_n - 1, -1), (rows_n - 1, -1, 0, 1),
                             (rows_n - 1, -1, cols_n - 1, -1)):
            if (i == 0 and not bevel[0]) or (i == rows_n - 1 and not bevel[1]):
                continue
            # Turn 981 (review 2, D1-3.2): a split screen's pane is beveled only on its outer columns — the inner
            # column borders the centre pillar, and rounding it left a triangular notch beside the divider.
            if (j == 0 and not bevel_cols[0]) or (j == cols_n - 1 and not bevel_cols[1]):
                continue
            corner = verts[i][j].co.copy()
            along_row = verts[i][j + dj].co - corner
            along_col = verts[i + di][j].co - corner
            verts[i][j].co = corner + along_row * kGlassCorner + along_col * kGlassCorner
    previous_plan_uv = BODY.glass_plan_uv
    BODY.glass_plan_uv = plan_art
    for i in range(rows_n - 1):
        for j in range(cols_n - 1):
            mid = (nrm[i][j] + nrm[i][j + 1] + nrm[i + 1][j] + nrm[i + 1][j + 1]) * 0.25
            # Each half of the cell is wound to face out on its own instead of letting the exporter triangulate one
            # quad: on a warped cell (the Schmidt's canopy rows cresting, the Morton's bubble at its shoulder) the
            # second triangle of a quad inherits its parent's winding and can come out inside out, which
            # `modelsheet` counted as inverted winding (turn 639).
            add_face([verts[i][j], verts[i][j + 1], verts[i + 1][j + 1]], material, mid)
            add_face([verts[i][j], verts[i + 1][j + 1], verts[i + 1][j]], material, mid)
    BODY.glass_plan_uv = previous_plan_uv


def add_flat_glass_pane(x0, x1, y0, y1, z, radius, material, outward=1.0):
    """A rounded-rectangle glass pane on a flat wall at plane z (facing ±z): the outline follows a quarter-circle
    at each corner, the same rounded screen the raked panes get."""
    hx = max(1e-4, (x1 - x0) * 0.5)
    r = max(1e-4, min(radius, hx * 0.95, (y1 - y0) * 0.45))
    ds = [0.0, r * 0.30, r * 0.65, r]
    xs = [x0 + d for d in ds] + [(x0 + x1) * 0.5] + [x1 - d for d in reversed(ds)]
    cols = []
    for x in xs:
        dx = min(x - x0, x1 - x)
        arc = r - math.sqrt(max(0.0, r * r - max(0.0, r - dx) ** 2)) if dx < r else 0.0
        lo, hi = y0 + arc, y1 - arc
        if hi - lo < 0.002:
            continue
        cols.append([(x, lerp(lo, hi, t), z) for t in (0.0, 0.35, 0.65, 1.0)])
    if len(cols) < 2:
        return
    grid = [list(row) for row in zip(*cols)]
    add_glass_panel(grid, material, (0.0, 0.0, outward))


def thin_shares(shares, gap):
    """Drops near-duplicate columns of a pane: the wall's own vertices, the fixed shares and the clamped values can
    land 0.1 mm apart (two columns that close gave a zero-width cell across the whole pane — a needle in every row,
    half of the Stinger's 1000 `--slivers` needles, turn 474). The last value (the pane's outer edge) is kept."""
    out = []
    for f in shares:
        if not out or f - out[-1] >= gap:
            out.append(f)
        elif abs(f - 1.0) < 1e-9:
            out[-1] = f
    return out


def thin_z_rows(zs, gap, keep=()):
    """Drops rows of a pane that sit within `gap` of the previous kept row: the fixed edge shares and the body's own
    stations can land on each other (a 0.4 m screen with the share 0.985 and its last station 0.3 mm apart, or two
    stations of a door cut 0.9 mm apart). A row that thin is a needle in every column pair of the pane (`--slivers`).
    A value in `keep` (a station) wins over a share."""
    out = []
    for z in zs:
        if not out:
            out.append(z)
            continue
        if z - out[-1] >= gap:
            out.append(z)
        elif any(abs(z - k) < 1e-9 for k in keep) and not any(abs(out[-1] - k) < 1e-9 for k in keep):
            out[-1] = z
    return out


def add_side_glass_panel(stations, section_of, z0, z1, y0, y1, margin, radius, side, material, margin_rear=None):
    """A side window: a plain pane let into the body's own wall — a frame strip `margin` at both ends of the band
    (z0..z1) and the rows at the sill, the middle and the top of the band (y0..y1), following the wall's own
    curvature. No rounded corners and no corner-arc columns: the grid of a rounded rectangle read as a blobby
    cut-out on the car (the older `margin`/`radius` arguments are kept for the callers)."""
    span = z1 - z0
    m = min(margin, span * 0.25)
    m2 = min(margin if margin_rear is None else margin_rear, span * 0.25)
    za, zb = z0 + m, z1 - m2
    if zb - za < 0.01:
        return
    zs = sorted(set([za, zb] + [st[0] for st in stations if za + 1e-4 < st[0] < zb - 1e-4]))
    zs = thin_z_rows(zs, 0.0012, [st[0] for st in stations]) if len(zs) > 2 else zs
    # The rows sit on the wall's own vertices inside the band (plus the two edges), taken from the section at the
    # pane's middle so every column has the same row count: a straight chord across a curved wall dips inside the
    # body, so the pane has to follow the section it is let into.
    pts_c = wall_polyline(stations, section_of, (za + zb) * 0.5)
    ys = sorted(set([y0, y1] + [min(max(q[1], y0), y1) for q in pts_c if y0 < q[1] < y1]))
    ys = thin_z_rows(ys, 0.0008, ())
    # The top line of the body's own stations at z (the section's own `top`), and how far the band's top sits below
    # the tallest of them (the roof rail's painted margin). See the note at `top_here` below.
    tops = sorted((float(st[0]), float(st[3])) for st in stations)

    def top_at(z):
        if not tops:
            return y1
        if z <= tops[0][0]:
            return tops[0][1]
        if z >= tops[-1][0]:
            return tops[-1][1]
        for (za_, ta_), (zb_, tb_) in zip(tops, tops[1:]):
            if za_ - 1e-9 <= z <= zb_ + 1e-9:
                if zb_ - za_ < 1e-9:
                    return max(ta_, tb_)
                return ta_ + (tb_ - ta_) * (z - za_) / (zb_ - za_)
        return tops[-1][1]

    rail_gap = max(0.0, (max(t for _z, t in tops) if tops else y1) - y1)
    grid = []
    for z in zs:
        pts = wall_polyline(stations, section_of, z)
        # A nose that rakes down under the band (a neighbour's door right at the A pillar) has its roof line lower
        # than the mid section's: rows above it read the wall's width at a height the wall has not got, `wall_x_at`
        # falls back to the centre line and the pane folds across the roof as one triangle through x = 0 (the van's
        # door glass, car_glass_door/car_paint, turn 444). The band is scaled to the top line the body's own
        # stations carry at this z, so the pane's top edge follows the rake. That line is the station's own `top`:
        # the old test took the highest wall sample still within 15 % of the widest x, and on a cabin whose
        # tumblehome narrows the roof below that share (most saloons) the "rail" came out a few millimetres above
        # the belt — the door glass collapsed to a 15 mm sliver at the sill (user, turn 460).
        top_here = top_at(z)
        # A row in front of the windscreen's rake has its whole wall below the band: there is no glass to let into
        # the flank and the row would fold to the centre line.
        if top_here - rail_gap - y0 < 0.004:
            continue
        f = clamp((top_here - rail_gap - y0) / max(1e-4, y1 - y0), 0.0, 1.0)
        grid.append([(side * wall_x_at(pts, y0 + (y - y0) * f), y0 + (y - y0) * f, z) for y in ys])
    if len(grid) >= 2:
        add_glass_panel(grid, material, (side, 0.0, 0.0), bevel=(False, False))


def loft_sheet_warp(stations, section_of, warp, x, z):
    """How far `loft`'s own facets carry a point at (x, z) along z: the loft warps every section vertex by
    `warp(x, z)` and its faces interpolate between the section's columns, so anything laid on that surface (a glass
    pane, a wiper blade) has to move by the same share. The quartic `warp` itself moved the outer glass columns
    further back than the paint facet under them and the wider screens of turn 411 cut through their own lid."""
    if warp is None:
        return 0.0
    code = getattr(warp, "__code__", None)
    y_aware = code is not None and code.co_argcount >= 3

    def at(xx, yy):
        return warp(xx, z, yy) if y_aware else warp(xx, z)

    ax = abs(x)
    pts = wall_polyline(stations, section_of, z)
    prev = pts[-1]
    for cur in reversed(pts[:-1]):
        lo, hi = (prev[0], cur[0]) if cur[0] >= prev[0] else (cur[0], prev[0])
        if lo - 1e-9 <= ax <= hi + 1e-9:
            span = hi - lo
            t = (ax - lo) / span if span > 1e-9 else 0.0
            y_lo, y_hi = (prev[1], cur[1]) if cur[0] >= prev[0] else (cur[1], prev[1])
            return lerp(at(math.copysign(lo, x), lerp(y_lo, y_hi, t)),
                        at(math.copysign(hi, x), lerp(y_lo, y_hi, t)), t)
        prev = cur
    return at(x, wall_y_at(pts, x))


def add_screen_glass_panel(stations, section_of, z0, z1, allow_at, material, warp=None, follow=False, wide=False,
                           plan_art=False, wall_columns=False, split=0.0, col_step=0.2, offset=0.0022):
    """A windscreen or a rear screen: its plan outline (`allow_at(z)` is the half width the glass reaches at z) laid on
    the body's own raked top. The columns are the wall's own vertices across the lid, so no column misses a corner.
    `wide` reads the pane's edge as the section's widest point (an arch: the bubble canopy) instead of the lid edge
    `pts[-2][0]` (a rounded section with a flat crown).

    `warp(x, z)` sets a row back along z (the windscreen's bowed front edge). `follow` re-reads the body at the
    moved z for the vertex's height: a body whose loft was warped with the same function (build_threebox) arrives
    there with the screen, but a screen laid on an unwarped body would otherwise keep the height of the z it left
    and sink a centimetre under the raked paint near its corners.

    `split` (half width, metres, default 0) is a split screen: the sprite draws two panes with a pillar between
    them (`glass.windscreen_split` / `glass.rear_window_split`). The grid is built as two panes either side of
    the gap |x| < `split`, each with its own rounded corners, so the cabin wall stays painted in the gap and reads
    as the pillar — no bar laid over the glass (turn 527)."""
    span = max(1e-4, z1 - z0)
    # The rows stand on the loft's own stations inside the screen as well as on the fixed shares: the body's rake
    # bends at every station, and a row that straddles a bend is a chord under the body's own surface. The shares
    # crowd at the pane's two ends because that is where its rounded corners turn: the corner's arc runs over most
    # of a radius in the first few percent of the span, and with only a row at the end and one 5 % in the corner
    # came out as a step — a notch of body colour cut into the glass at each lower corner (the van's windscreen).
    zs = sorted(set([z0 + span * t for t in (0.0, 0.015, 0.04, 0.075, 0.12, 0.18, 0.26, 0.36, 0.47, 0.58,
                                             0.69, 0.78, 0.86, 0.92, 0.96, 0.985, 1.0)]
                    + [st[0] for st in stations if z0 + 1e-6 < st[0] < z1 - 1e-6]))
    zs = thin_z_rows(zs, 0.0012, [st[0] for st in stations])

    def edge_of(pts):
        if wide:
            return max(q[0] for q in pts)
        # The section's own lid edge when the polyline carries one (the crowned sections have intermediate points
        # across the lid since turn 831, so `pts[-2]` is no longer the edge); `pts[-2]` for the hand-made rings.
        li = getattr(pts, "lid_edge", None)
        if li is not None and 0 <= li < len(pts):
            return pts[li][0]
        return pts[-2][0]

    def split_inner(allow):
        # Where the corner rounding has narrowed the pane below the pillar's own half width (the pane's very ends)
        # the gap would swallow it whole: the pane keeps a fifth of what is there.
        return min(split, allow * 0.8)

    # The columns are the lid's own vertices, gathered over every row of the panel: a van's nose has its lid vertex
    # only out at the edge on one station and none near the middle on the next, so a panel that took its columns
    # from one mid row alone came out with the two edge columns and a straight chord between them. That chord lies
    # under the body's crowned lid and the paint showed through the middle of the screen as a wedge ("bow tie").
    # The columns are kept as shares of the pane's own half width, so every row has the same count and the middle
    # column follows the crown; the two thirds between are there because the body's own lid facet is a twisted quad
    # (its edge drops faster than its crown) and one bilinear span across it sits a hair under the facet's diagonal.
    if wide and not wall_columns:
        # An arched canopy (wide) keeps its fixed column shares: on the beetle's egg dome the wall's own vertices
        # include the lower flank that shares the same x, and a column taken from there sat the panel's edge quad
        # over the paint (the beetle's rear screen went from 267 to 512 crossings, turn 404). The Stinger's and the
        # Schmidt's canopy passes `wall_columns` instead: its half-cylinder arch turns fast enough that a fifth of
        # it as a chord dipped under the dome (183 -> 0 crossings there).
        n_col = max(2, int(round(1.0 / col_step)))
        shares = thin_shares([i / float(n_col) for i in range(n_col + 1)], 0.020)
    else:
        col_shares = {0.0, 0.2, 0.4, 0.6, 0.8, 1.0} if wide else ({0.0, 0.34, 0.67, 1.0} if split > 0.0
                                                                     else {0.34, 0.67, 1.0})
        # The columns are the lid's own vertices (its `LID_STEP_FRACTIONS` points and the edge) at the pane's widest
        # row, reused as shares of each row's own width: the wall's flank points sit below the lid and mapped onto
        # it only added clusters a few millimetres apart, and reading every row's own width mapped the same lid
        # point to a different share in every row — 14-20 columns per half where the lid has 4 (turn 907). Fewer
        # columns on a sheet this thin is also fewer needle triangles: `--slivers` 21 859 -> 18 501 over the fleet.
        # A ring without a lid edge (a hand-made section) keeps every point.
        ref = None
        for z in zs:
            pts_z = wall_polyline(stations, section_of, z)
            allow_z = max(1e-4, min(allow_at(z), edge_of(pts_z)))
            if ref is None or allow_z > ref[0]:
                ref = (allow_z, pts_z)
        allow, pts = ref
        li = getattr(pts, "lid_edge", None)
        lid_pts = pts[li:] if li is not None and 0 <= li < len(pts) - 1 else pts
        if split > 0.0:
            # A split screen's shares are fractions of the pane's own span, split..allow: the wall's vertices are
            # read between the pillar's edge and the glass's outer edge.
            inner = split_inner(allow)
            col_shares.update((x - inner) / max(1e-4, allow - inner)
                              for x, _y in lid_pts if inner + 1e-4 < x < allow - 1e-4)
        else:
            col_shares.update(x / allow for x, _y in lid_pts if 1e-4 < x < allow - 1e-4)
        shares = thin_shares(sorted(min(1.0, f) for f in col_shares), 0.020)

    def pane_grid(side):
        """One pane's rows: `side` 0 the whole screen, +1 its right half (split..allow), -1 the left half."""
        grid = []
        for z in zs:
            pts = wall_polyline(stations, section_of, z)
            allow = max(1e-4, min(allow_at(z), edge_of(pts)))
            if side != 0:
                inner = split_inner(allow)
                vals = [inner + f * (allow - inner) for f in shares]
                xs = vals if side > 0 else [-v for v in reversed(vals)]
            else:
                # The centre line is added below on its own: a 0.0 share (the wide canopy's own share list
                # carries one) would put it in twice and the cells either side of it would be the same quad twice
                # over (turn 521).
                vals = [f * allow for f in shares if f > 1e-9]
                xs = [-v for v in reversed(vals)] + [0.0] + vals
            row = []
            for x in xs:
                zz = z + loft_sheet_warp(stations, section_of, warp, x, z)
                here = wall_polyline(stations, section_of, zz) if follow and zz != z else pts
                y = wall_y_at(here, x)
                # A screen can be no wider at a row's own height than the cabin is there. The planned half width
                # is the *body's*, and the cabin tumbles in above the belt, so the top corners of a screen reached
                # past the roof rails and stood out of the roof as thin glass blades — the "sticking-out beams" on
                # the Aniston and every other saloon (turn 253). The point is pulled back onto the cabin's own
                # flank at that height.
                xmax = max(1e-4, wall_x_at(here, y))
                if abs(x) > xmax:
                    x = math.copysign(xmax, x)
                    y = wall_y_at(here, x)
                # The pane's outer column sits on the lid's top corner; laid 2.2 mm off the lid along its own
                # normal that edge lifts over the top of the shoulder's chamfer, and the chamfer cut it by half a
                # millimetre (the van's windscreen corner, car_glass_door/car_paint, turn 444). Keep it under the
                # wall's own width a touch above.
                row.append((x, y, zz))
            grid.append(row)
        return grid

    if split > 0.0:
        # The inner column of each pane (the one at the centre pillar) stays square (review 2, D1-3.2): bevel_cols
        # is indexed from the left column, so the +x pane (running from the pillar outwards) leaves column 0 and
        # the -x pane (running from the outer edge inwards) leaves its last column.
        add_glass_panel(pane_grid(1.0), material, (0.0, 1.0, 0.0), offset=offset, plan_art=plan_art,
                        bevel_cols=(False, True))
        add_glass_panel(pane_grid(-1.0), material, (0.0, 1.0, 0.0), offset=offset, plan_art=plan_art,
                        bevel_cols=(True, False))
    else:
        add_glass_panel(pane_grid(0.0), material, (0.0, 1.0, 0.0), offset=offset, plan_art=plan_art)


# How far the glass panes of the domed canopies (the Schmidt's teardrop, the Stinger's bubble) stand off the dome.
# 2.2 mm was enough over the barrel but not over the cone behind the rear window: its ring pairs twist by 30 mm of
# height and 15 mm of width over 37 mm of length, and the diagonal the loft splits such a cell along stands a
# fraction of a millimetre outside the bilinear wall the pane is laid on — the sheet cut the paint under it
# (car_glass/car_paint and car_glass_door_N/car_paint_door_N on the Schmidt, turn 466). Measured on that car:
# 2.5 mm still cut, 2.8 mm clear.
CANOPY_GLASS_OFFSET = 0.0030


def add_canopy_glass_panel(stations, section_of, z0, z1, inner_at, outer_at, material, corner=0.0, side=1.0,
                           round_inner=True, round_front=True, round_rear=True, out_hint=(0.0, 1.0, 0.0),
                           glass_offset=CANOPY_GLASS_OFFSET):
    """A glass pane laid on a domed greenhouse (the Schmidt's teardrop canopy, the Stinger's bubble): rows along z
    between z0..z1, columns across |x| between `inner_at(z)` and `outer_at(z)` (both clamped to the section's own
    widest point, where the dome turns down into its flank). The dome stays painted underneath, so the glass is its
    own layer and wears no sprite texture; `corner` rounds the pane's z ends in plan, `side` mirrors it.
    `round_inner=False` keeps the centre edge straight (one half of a full-width window split at the centre line, so
    the two halves make one pane with rounded outer corners instead of a notch down the middle). `round_front` /
    `round_rear` round only one end: strips that meet at a door edge or at the rear window's seam stay square there,
    so the panes read as one window split by a thin door seam instead of a row of oval panes with a painted bar
    between them."""
    span = max(1e-4, z1 - z0)
    zs = sorted(set([z0 + span * t for t in (0.0, 0.10, 0.22, 0.36, 0.52, 0.70, 0.86, 1.0)]
                    + [st[0] for st in stations if z0 + 1e-6 < st[0] < z1 - 1e-6]))
    if len(zs) > 14:
        step = (len(zs) - 1) / 13.0
        zs = sorted(set(zs[int(round(i * step))] for i in range(14)) | {z0, z1})
    # A fixed share and a dome station can land almost on top of each other (the Schmidt's canopy: the pane's 0.86
    # share 0.01 mm from a station). The cells of that sliver row came out inside out — 4 inverted-winding
    # triangles on the windscreen's side pane until the rows are thinned like a side window's (`thin_z_rows`,
    # turn 639). The pane's own two ends stay put.
    body_zs = [z for z in zs if z0 + 1e-6 < z < z1 - 1e-6]
    zs = thin_z_rows([z0] + body_zs, 0.0012, [st[0] for st in stations]) + [z1]
    rows = []
    for z in zs:
        pts = wall_polyline(stations, section_of, z)
        half = max(q[0] for q in pts)
        x_in = clamp(inner_at(z), 0.0, half)
        x_out = clamp(outer_at(z), 0.0, half)
        if x_out - x_in < 1e-4:
            continue
        if corner > 1e-6 and (round_front or round_rear):
            if round_front and round_rear:
                edge = min(z - z0, z1 - z)
            elif round_front:
                edge = z - z0
            else:
                edge = z1 - z
            if round_inner or x_in > 1e-6:
                mid, hw = (x_in + x_out) * 0.5, (x_out - x_in) * 0.5
                allow = glass_round_allow(hw, min(corner, span * 0.45), edge, span)
                x_in, x_out = max(0.0, mid - allow), mid + allow
            else:
                allow = glass_round_allow(x_out, min(corner, span * 0.45), edge, span)
                x_out = allow
        if x_out - x_in < 1e-4:
            continue
        rows.append((z, x_in, x_out))
    # Columns on the dome's own vertices (as well as the fixed shares): the arch turns fast, and a chord over a
    # fifth of it dips under the dome — the glass went into the paint of the Stinger and Schmidt canopy (turn 404).
    share_set = {0.0, 0.2, 0.4, 0.6, 0.8, 1.0}
    for z, x_in, x_out in rows:
        w = x_out - x_in
        if w > 1e-4:
            for q in wall_polyline(stations, section_of, z):
                if x_in + 1e-4 < q[0] < x_out - 1e-4:
                    share_set.add(clamp((q[0] - x_in) / w, 0.0, 1.0))
    # Columns every 5 % of the pane (was 2 %): the dome's own vertices were nearly column-for-column with the
    # fixed shares and the Schmidt's four canopy panes cost 3 100 triangles for a curvature four times finer than
    # the dome they lie on.
    share_list = thin_shares(sorted(share_set), 0.05)
    grid = []
    for z, x_in, x_out in rows:
        pts = wall_polyline(stations, section_of, z)
        row = []
        for share in share_list:
            x = x_in + (x_out - x_in) * share
            row.append((side * x, wall_y_at(pts, x), z))
        grid.append(row)
    if len(grid) >= 2:
        add_glass_panel(grid, material, out_hint, offset=glass_offset, bevel=(round_front, round_rear), plan_art=True)


def screen_bow_warp(z0, z1):
    """The bow of the windscreen's front edge (tools/spritescan.py: windscreen_bow), as a `warp(x, z)` that sets the
    glass back near its corners: the art draws a screen that sweeps round into the pillars, its corners further
    back than its middle. Measured on a top-down sprite it is 0.2-0.3 of the bow at 0.7 of the glass's half width
    and 0.6-0.9 at 0.9, which is a quartic rather than an arc; it fades out towards z1 so the roof stays square to
    the body. `None` when the art draws a flat screen. The bow is measured in the spec's own windscreen rows — the
    rows the builders place the screen from — so it is used whether those rows came from the art's own band or from
    the game's table (turn 868)."""
    glass = spec.get("glass") or {}
    bow = glass.get("windscreen_bow") or {}
    bow_px = float(bow.get("px") or 0.0)
    bow_half_px = float(bow.get("half_px") or 0.0)
    span = max(z1 - z0, 1e-4)
    if glass.get("windscreen_split"):
        # Turn 988 (review 1, D1-3.1; review 2, S8): a split screen of the 1940s is two panes set in a **V** — the
        # centre line stands forward of the corners, not a flat plate. The measured quartic bow (0.5^4 = 0.06 of
        # the bow at half width) is all but flat across the middle 70 % of the glass, so a split screen read as a
        # single flat sheet with a gap in it. Its warp is the wedge instead: linear in |x| from the centre ridge,
        # never flatter than `WEDGE_MIN` of the body's width (a four-row band in the sprite cannot measure a V, so
        # the floor is what makes the screen stand as one).
        WEDGE_MIN = 0.022
        edge_x = (bow_half_px / spec["size_px"][0] * width) if bow_half_px > 1.0 else 0.55 * width
        edge_x = max(0.02, min(edge_x, width * 0.5))
        depth = max(bow_px / spec["size_px"][1] * length, WEDGE_MIN * width)
        depth = min(depth, span * 0.5)

        def v_warp(x, z):
            t = clamp((z - z0) / span, 0.0, 1.0)
            if t >= 1.0:
                return 0.0
            u = min(abs(x), edge_x) / max(edge_x, 1e-9)
            return depth * (0.82 * u + 0.18 * u ** 3) * (1.0 - t)

        return v_warp
    if not (bow_px > 0.3 and bow_half_px > 1.0):
        return None
    edge_x = bow_half_px / spec["size_px"][0] * width
    edge_dz = min(bow_px / spec["size_px"][1] * length, span * 0.5)
    k = edge_dz / max(edge_x ** 4, 1e-12)

    def warp(x, z):
        t = clamp((z - z0) / span, 0.0, 1.0)
        if t >= 1.0:
            return 0.0
        ax = min(abs(x), edge_x)
        return k * ax ** 4 * (1.0 - t)

    return warp


def arch_section(half_width, y_bottom, y_top, belt):
    """A half cylinder over the belt line: an elliptical arch from the belt to the crown, closed by a flat floor. The
    plain rounded_section leaves a nearly flat lid with a ridge along the middle, which reads as a box with rounded
    corners; a bubble canopy needs the crown itself to be the arc."""
    half_width = max(half_width, 0.002)
    y_top = max(y_top, y_bottom + 0.004)
    sill = min(max(belt, y_bottom + 0.002), y_top - 0.002)
    right = [(half_width * 0.93, y_bottom, -1), (half_width, sill, -1)]
    steps = 9
    for i in range(1, steps + 1):
        a = (i / steps) * math.pi * 0.5
        right.append((half_width * math.cos(a), sill + (y_top - sill) * math.sin(a), -1))
    raw = [(0.0, y_bottom, -1)] + right[:-1] + [(-x, y, tag) for x, y, tag in reversed(right)]
    out = []
    n = len(raw)
    for i, (x, y, tag) in enumerate(raw):
        xp, yp, _ = raw[(i - 1) % n]
        xn, yn, _ = raw[(i + 1) % n]
        tx, ty = xn - xp, yn - yp
        ln = math.hypot(tx, ty) or 1.0
        out.append(((x, y), (ty / ln, -tx / ln, 0.0), tag))
    return out


def loft_quad(v0, v1, v2, v3, p0, p1, q1, q0, material, outward):
    """One quad between two rings of a loft, split where it is twisted.

    A ring's corners sit at different heights (a van's roof rising steeply from the cowl, a cabin's tumblehome), so
    the quad between two rings is twisted: the glTF exporter picks a diagonal of its own, and with the outer one the
    surface's middle stood up to 3 mm outside the smooth surface the pane follows — the van's windscreen glass (a
    sheet 2.2 mm off the wall) had the body's own paint through its top corner. Split the quad here along the
    diagonal whose middle lies the further inside (the lower dot with the outward normal), so the painted body stays
    inside the surface the glass panes are laid on; a flat quad stays one face. `p0..q1` are the section points of
    the same corners (model x, y)."""
    twist = ((p0[0] + q1[0] - p1[0] - q0[0]) * outward.x + (p0[1] + q1[1] - p1[1] - q0[1]) * outward.y) * 0.5
    if abs(twist) < 1e-6:
        add_face([v0, v1, v2, v3], material, outward)
    elif twist < 0.0:
        add_face([v0, v1, v2], material, outward)
        add_face([v0, v2, v3], material, outward)
    else:
        add_face([v0, v1, v3], material, outward)
        add_face([v1, v2, v3], material, outward)


def pierced_slab(stations, y_bottom, y_top, gaps, material):
    """A flat slab through (z, half_width) stations with see-through gaps cut in it — the deck a sprite draws open
    (the Transporter's slotted carrier deck, turn 657; the flat wagon's, turn 658). `gaps` is a list of
    (z0, z1, [(x0, x1), ...]): the hole is the listed x intervals inside the band z0..z1. The top and bottom faces
    are cut at every hole edge, each hole gets its own walls and the end caps are the solid part of the end
    cross-section, so the mesh stays closed without a boolean and a gap that reaches the end of the slab stays open.
    The slab is square: its top and bottom are the full measured half width, so a gap edge can never end up outside
    the surface it opens in (a chamfered rim put the flat wagon's underside inside its sprite's outer slot)."""
    def half_at(z):
        if z <= stations[0][0]:
            return stations[0][1]
        for i in range(len(stations) - 1):
            z0, h0 = stations[i]
            z1, h1 = stations[i + 1]
            if z0 <= z <= z1:
                return h0 + (h1 - h0) * (z - z0) / max(1e-9, z1 - z0)
        return stations[-1][1]

    # A gap outside the slab's own stations would stretch the slab out to its rows: the flat wagon's station list
    # ends at its deck (rows 14..243) while its gap table also carries the slot behind the buffer beam (rows 6..9),
    # and the slab the slab's z list built from it closed the art's join pattern into one solid plate (turn 669).
    z_lo, z_hi = min(z for z, _h in stations), max(z for z, _h in stations)
    gaps = [(max(z0, z_lo), min(z1, z_hi), spans) for z0, z1, spans in gaps if z1 > z_lo and z0 < z_hi]

    def spans_at(z):
        for z0, z1, spans in gaps:
            if z0 - 1e-9 <= z <= z1 + 1e-9:
                return sorted((min(a, b), max(a, b)) for a, b in spans)
        return []

    def minus(a, b):
        out = []
        for x0, x1 in a:
            pieces = [(x0, x1)]
            for c0, c1 in b:
                nxt = []
                for p0, p1 in pieces:
                    if c1 <= p0 or c0 >= p1:
                        nxt.append((p0, p1))
                        continue
                    if c0 > p0:
                        nxt.append((p0, c0))
                    if c1 < p1:
                        nxt.append((c1, p1))
                pieces = nxt
            out.extend(pieces)
        return out

    zs = sorted(set([z for z, _h in stations] + [z for g in gaps for z in g[:2]]))
    bands = []
    for i in range(len(zs) - 1):
        za, zb = zs[i], zs[i + 1]
        if zb - za > 1e-9:
            bands.append((za, zb, spans_at((za + zb) * 0.5)))
    for za, zb, spans in bands:
        ha, hb = half_at(za), half_at(zb)
        cells = []
        left = None
        for x0, x1 in spans:
            cells.append((left, x0))
            left = x1
        cells.append((left, None))
        for xl, xr in cells:
            quad((-ha if xl is None else xl, y_top, za), (ha if xr is None else xr, y_top, za),
                 (hb if xr is None else xr, y_top, zb), (-hb if xl is None else xl, y_top, zb),
                 material, (0.0, 1.0, 0.0))
            quad((-ha if xl is None else xl, y_bottom, za), (ha if xr is None else xr, y_bottom, za),
                 (hb if xr is None else xr, y_bottom, zb), (-hb if xl is None else xl, y_bottom, zb),
                 material, (0.0, -1.0, 0.0))
        for side in (-1.0, 1.0):
            quad((side * ha, y_bottom, za), (side * ha, y_top, za), (side * hb, y_top, zb),
                 (side * hb, y_bottom, zb), material, (side, 0.0, 0.0))
        for x0, x1 in spans:
            quad((x0, y_bottom, za), (x0, y_top, za), (x0, y_top, zb), (x0, y_bottom, zb), material, (1.0, 0.0, 0.0))
            quad((x1, y_bottom, za), (x1, y_top, za), (x1, y_top, zb), (x1, y_bottom, zb), material, (-1.0, 0.0, 0.0))
    for i in range(len(bands) + 1):
        z = zs[0] if i == 0 else (zs[-1] if i == len(bands) else bands[i][0])
        h = half_at(z)
        below = bands[i - 1][2] if i > 0 else []
        above = bands[i][2] if i < len(bands) else []
        if i == 0:
            pieces = [(s, (0.0, 0.0, -1.0)) for s in minus([(-h, h)], above)]
        elif i == len(bands):
            pieces = [(s, (0.0, 0.0, 1.0)) for s in minus([(-h, h)], below)]
        else:
            pieces = ([(s, (0.0, 0.0, 1.0)) for s in minus(above, below)] +
                      [(s, (0.0, 0.0, -1.0)) for s in minus(below, above)])
        for (x0, x1), normal in pieces:
            quad((x0, y_bottom, z), (x1, y_bottom, z), (x1, y_top, z), (x0, y_top, z), material, normal)


def loft(stations, material_of, top_scale, arches=(), extra_levels=(), cap=True, barrel=True, cap_material_of=None,
         cap_rear=True, warp_z=None, crown=0.0, bulge=0.0, section_of=None, sections_out=None):
    """A closed tube through (z, half_width, y_bottom, y_top) stations, capped at both ends. `cap_rear=False` leaves
    the rear end open for a caller that builds that face itself (the rear door leaves, rear_door_cap). `warp_z(x, z)`
    returns how far along the body a point is pushed when the sprite draws a curved edge instead of a straight one
    (the windscreen's bowed front edge): the sections stay closed, the loft just slopes in z."""
    def band_levels(y_bottom, y_top):
        return clamp_band_levels(y_bottom, y_top, extra_levels)

    def band_at(y, levels):
        # A face belongs to band j when its middle lies between extra level j and j+1 — the band the callers call
        # `glass_band`. The old test required the two level samples to sit next to each other in the section, so any
        # curve sample between them (every barrel flank, every raked cab) silently turned the band off and the
        # vehicle got no side glass at all.
        for j in range(len(levels) - 1):
            if levels[j] - 1e-6 <= y <= levels[j + 1] + 1e-6:
                return j
        return -1

    stations = arch_stations(stations, arches)
    # A warp that takes the vertex's own height (`warp_z(x, z, y)`) as well as the plain `warp_z(x, z)`: the cabin's
    # skirt below the belt follows the unwarped tub instead of being bowed with the windscreen (turn 947).
    _wcode = getattr(warp_z, "__code__", None) if warp_z else None
    _w3 = _wcode is not None and _wcode.co_argcount >= 3
    rings = []
    used = []

    BODY.last_arch_cuts = []
    for z, half_width, y_bottom, y_top in stations:
        # Where the station sits inside a wheel arch the floor starts at the arch's own curve, not at the sill:
        # the floor, the end caps and the underside of a cab-over nose (whose axle is right at the end of the body)
        # all used to pass through the tyre. Turn 985 (D1-1.1): that is `y_cut` — the section itself keeps the
        # station's nominal `y_bottom`, so the flank above the arch is the same curve as the flank beside it.
        y_nom = y_bottom
        if arches:
            low = arch_low_at(z, arches)
            if low is not None and low > y_bottom:
                y_bottom = min(low, y_top - 0.006)
        y_cut = y_bottom
        if _arch_pinch:
            # This car keeps the old squeeze: the section is built from the lifted bottom (see ARCH_SECTION_PINCH).
            y_nom = y_cut
        used.append((z, half_width, y_cut, y_top))
        radius = min(half_width * 0.45, (y_top - y_nom) * 0.45)
        if section_of is not None:
            code = getattr(section_of, "__code__", None)
            npos = code.co_argcount if code is not None else 0
            names = code.co_varnames[:npos + getattr(code, "co_kwonlyargcount", 0)] if code is not None else ()
            if "y_cut" in names:
                section = (section_of(half_width, y_nom, y_top, z, y_cut=y_cut) if npos >= 4
                           else section_of(half_width, y_nom, y_top, y_cut=y_cut))
            elif npos >= 4:
                section = section_of(half_width, y_cut, y_top, z)
            else:
                section = section_of(half_width, y_cut, y_top)
        else:
            section = rounded_section(half_width, y_nom, y_top, radius, top_scale,
                                      arc=(tub_arc() if barrel else 6),
                                      extra_levels=extra_levels, barrel=barrel, crown=crown, bulge=bulge,
                                      y_cut=y_cut)
        if sections_out is not None:
            sections_out.append(section)
        rings.append((z, y_top, section,
                      [V((p[0], p[1], z + (warp_z(p[0], z, p[1]) if _w3 else warp_z(p[0], z) if warp_z else 0.0)))
                       for p, _n, _t in section],
                      band_levels(y_bottom, y_top), y_cut > y_nom + 1e-9))
    for i in range(len(rings) - 1):
        z0, _top0, sec0, vs0, lv0, lift0 = rings[i]
        z1, _top1, sec1, vs1, _lv1, lift1 = rings[i + 1]
        lv_y0 = used[i][2]
        lv_y1 = used[i + 1][2]
        z_mid = (z0 + z1) * 0.5
        for k in range(len(sec0)):
            k2 = (k + 1) % len(sec0)
            (p0, n0, _t0), (p1, n1, _t1) = sec0[k], sec0[k2]
            (q0, _m0, _t2), (q1, _m1, _t3) = sec1[k], sec1[k2]
            y_mid = (p0[1] + p1[1] + q0[1] + q1[1]) * 0.25
            x_mid = (p0[0] + p1[0] + q0[0] + q1[0]) * 0.25
            n_mid = Vector(((n0[0] + n1[0]) * 0.5, (n0[1] + n1[1]) * 0.5, 0.0))
            hw_mid = max(abs(p[0]) for p, _n, _t in sec0 + sec1)
            band = band_at(y_mid, lv0)
            # The arch is a circle around the axle, not a box: a face of the flank belongs to the wheel opening only
            # when its own middle is inside that circle. A rectangular test cut a square notch out of the side, which
            # read as a dark box the wheel sat in rather than as a wheel arch.
            # The arch is cut on the face midpoint AND on the face's corners against the tyre's own radius (`ay` is
            # the axle height, which is the tyre's radius): a face that only partly overlaps the circle still hung
            # over the tyre — the wheels read as sunk into the body (check_wheels at the end of the build).
            # The tub's underside faces at the sill have a downward normal, so the flank test alone let them run
            # straight through the tyre; the outboard part of the section is cut as well.
            outboard = abs(x_mid) > hw_mid * 0.55
            # Turn 988: at a station the arch lifted (D1-1.1) the underside strip from the floor's inner point out
            # to the flank is tangent to the arch circle, so the clip keeps a sliver of it that pokes through the
            # wheel-well drum (car_paint/car_trim, 39 pairs on the Beamer). That strip is the inside of the arch
            # opening: drop it instead of leaving it across the top of the wheel.
            if arches and (lift0 or lift1) and n_mid.y < -0.25 and y_mid <= max(lv_y0, lv_y1) + 0.0015:
                continue
            mat_face = material_of(z_mid, y_mid, n_mid, band, x_mid)
            # The arch is a circle around the axle, not a box, and the face is clipped to it: a face of the flank
            # (or the outboard underside) belongs to the wheel opening only inside that circle. The tub's underside
            # faces at the sill have a downward normal, so the flank test alone let them run straight through the
            # tyre; the outboard part of the section is cut as well. Dropping a whole face by a midpoint test left
            # a staircase the liner drum had to reach past with its own radius, crossing every face beside it; the
            # clipped quad's edges are the circle's chords and the drum's facets (turn 405).
            # Turn 995 (the user: "dlaczego box truck ma dziury po bokach od góry"): a face whose (z, y) rectangle
            # lies wholly outside every arch circle is not cut at all. It used to go into the clip anyway and the
            # clip's cleanup, which keeps only polygons with an area in the (z, y) plane, threw away a horizontal
            # face (a flat lid quad is a zero-area line there) — so every flat roof lost every lid band outboard of
            # 0.55 of the half width: the Box Truck's cargo roof and cab roof were open either side of the centre
            # (up-facing faces only |x| <= 0.156 of 0.26), and the same for the vans, buses and trucks.
            _near_arch = False
            if arches and warp_z is None and (abs(n_mid.x) > 0.42 or outboard):
                _zlo, _zhi = min(z0, z1), max(z0, z1)
                _ylo = min(p0[1], p1[1], q0[1], q1[1])
                _yhi = max(p0[1], p1[1], q0[1], q1[1])
                for _az, _ay, _ar in arches:
                    _dz = 0.0 if _zlo <= _az <= _zhi else min(abs(_zlo - _az), abs(_zhi - _az))
                    _dy = 0.0 if _ylo <= _ay <= _yhi else min(abs(_ylo - _ay), abs(_yhi - _ay))
                    if _dz * _dz + _dy * _dy < _ar * _ar:
                        _near_arch = True
                        break
            if _near_arch:
                # Turn 930: a twisted quad is cut as the two triangles loft_quad would draw, each clipped against the
                # arch rings on its own, with every clipped piece mapped inside that triangle's own plane. The old
                # cut fanned the pieces of the quad's bilinear patch, and where the patch twists (the wrecks' arch
                # corners, 0.3 mm) a fan triangle went through the next piece of the same quad.
                twist = ((p0[0] + q1[0] - p1[0] - q0[0]) * n_mid.x +
                         (p0[1] + q1[1] - p1[1] - q0[1]) * n_mid.y) * 0.5
                if abs(twist) < 1e-6:
                    # the flat quad: one polygon, mapped by the bilinear `_quad_unmap`
                    faces = [([(z0, p0[1]), (z0, p1[1]), (z1, q1[1]), (z1, q0[1])], (p0, p1, q0, q1), False)]
                elif twist < 0.0:
                    # loft_quad: (v0, v1, v2) = (p0, p1, q1), (v0, v2, v3) = (p0, q1, q0)
                    faces = [([(z0, p0[1]), (z0, p1[1]), (z1, q1[1])], (p0, p1, q1, q1), True),
                             ([(z0, p0[1]), (z1, q1[1]), (z1, q0[1])], (p0, p0, q0, q1), True)]
                else:
                    # loft_quad: (v0, v1, v3) = (p0, p1, q0), (v1, v2, v3) = (p1, q1, q0)
                    faces = [([(z0, p0[1]), (z0, p1[1]), (z1, q0[1])], (p0, p1, q0, q0), True),
                             ([(z0, p1[1]), (z1, q1[1]), (z1, q0[1])], (p1, p1, q0, q1), True)]
                clipped = []
                removed = False
                for poly, corners, planar in faces:
                    kept, cut = _clip_poly_to_arches(poly, arches)
                    removed = removed or cut
                    if not kept:
                        continue
                    if planar:
                        # a triangle: its corners as the (a, b) sides of _quad_unmap (a folded edge), an affine map
                        # that keeps the piece in the triangle's plane
                        clipped.extend((piece, corners) for piece in kept)
                    else:
                        clipped.append((kept[0], corners))
                if not clipped:
                    BODY.last_arch_cuts.append((min(z0, z1) - 0.002, max(z0, z1) + 0.002))
                    continue
                if removed:
                    for poly, (ca, cb, cc, cd) in clipped:
                        pts = [_quad_unmap(pt, ca, cb, cc, cd, z0, z1) for pt in poly]
                        vert_of = {}
                        for tri in _fan_triangles(pts):
                            vs = []
                            for q in tri:
                                if q not in vert_of:
                                    vert_of[q] = V(q)
                                vs.append(vert_of[q])
                            add_face(vs, mat_face, n_mid)
                    continue
            loft_quad(vs0[k], vs0[k2], vs1[k2], vs1[k], p0, p1, q1, q0, mat_face, n_mid)
    if cap:
        for end in (0, len(rings) - 1):
            if end != 0 and not cap_rear:
                continue
            z, top, sec, vs, _lv, _lift = rings[end]
            outward = Vector((0.0, 0.0, -1.0 if end == 0 else 1.0))
            centre = V((0.0, sum(p[1] for p, _n, _t in sec) / len(sec), z))
            rear = end != 0
            for k in range(len(sec)):
                k2 = (k + 1) % len(sec)
                mat = PAINT
                if cap_material_of is not None:
                    p0, p1 = sec[k][0], sec[k2][0]
                    mat = cap_material_of(rear, z, (p0[0] + p1[0]) * 0.5, (p0[1] + p1[1]) * 0.5)
                add_face([centre, vs[k], vs[k2]], mat, outward, smooth=False)
    BODY.loft_rings.append(used)
    return used




def loft_bottom_at(used, z):
    """The body's underside height at z, from the loft's own rings (arch-clipped stations included), linearly
    interpolated the way the loft's bottom faces are."""
    n = len(used)
    if n == 0:
        return 0.0
    if z <= used[0][0]:
        return used[0][2]
    if z >= used[-1][0]:
        return used[-1][2]
    for i in range(n - 1):
        if used[i][0] <= z <= used[i + 1][0]:
            u = (z - used[i][0]) / max(1e-9, used[i + 1][0] - used[i][0])
            return used[i][2] + (used[i + 1][2] - used[i][2]) * u
    return used[-1][2]


def loft_wall_points(used, sections, z, bilinear=False):
    """The right-hand wall's own polyline at z, as the loft's triangles cut it: a twisted ring pair is split along
    one diagonal (`loft_quad`), so the section at z bends through the diagonal's point instead of the bilinear
    line — up to a millimetre off, which was enough for a detail's edge to sit inside the wall (the truck's fuel
    tank, turn 407). Returns [(x, y), ...] from the bottom rim up to the top of the wall. `bilinear=True` keeps
    the plain bilinear line instead: a quad cut by a wheel arch keeps its clipped faces on it (see
    `loft_surface_half`)."""
    n = len(used)
    if n == 0 or not sections:
        return []
    if z <= used[0][0]:
        i0 = i1 = 0
        u = 0.0
    elif z >= used[-1][0]:
        i0 = i1 = n - 1
        u = 0.0
    else:
        i0 = 0
        while i0 + 1 < n and used[i0 + 1][0] < z:
            i0 += 1
        i1 = i0 + 1
        u = (z - used[i0][0]) / max(1e-9, used[i1][0] - used[i0][0])
    s0, s1 = sections[i0], sections[i1]
    k_max = min(len(s0), len(s1))
    pts = []
    for k in range(k_max - 1):
        k2 = k + 1
        p0, n0 = s0[k][0], s0[k][1]
        p1, n1 = s0[k2][0], s0[k2][1]
        q0 = s1[k][0]
        q1 = s1[k2][0]
        # the right-hand wall only: the left side and the floor points close the ring back below
        if p0[0] < -1e-9 or p1[0] < -1e-9 or q0[0] < -1e-9 or q1[0] < -1e-9:
            continue
        a = (p0[0] + (q0[0] - p0[0]) * u, p0[1] + (q0[1] - p0[1]) * u)
        b = (p1[0] + (q1[0] - p1[0]) * u, p1[1] + (q1[1] - p1[1]) * u)
        # same twist rule and same diagonal as loft_quad
        n_mid = ((n0[0] + n1[0]) * 0.5, (n0[1] + n1[1]) * 0.5)
        twist = ((p0[0] + q1[0] - p1[0] - q0[0]) * n_mid[0] +
                 (p0[1] + q1[1] - p1[1] - q0[1]) * n_mid[1]) * 0.5
        if bilinear or abs(twist) < 1e-6:
            poly = [a, b]
        elif twist < 0.0:
            poly = [a, (p0[0] + (q1[0] - p0[0]) * u, p0[1] + (q1[1] - p0[1]) * u), b]
        else:
            poly = [a, (p1[0] + (q0[0] - p1[0]) * u, p1[1] + (q0[1] - p1[1]) * u), b]
        for q in poly:
            if not pts or abs(pts[-1][0] - q[0]) > 1e-12 or abs(pts[-1][1] - q[1]) > 1e-12:
                pts.append(q)
    return pts


def _wall_half(pts, y):
    if not pts:
        return 0.02
    for (xa, ya), (xb, yb) in zip(pts, pts[1:]):
        lo, hi = (ya, yb) if ya <= yb else (yb, ya)
        if lo - 1e-9 <= y <= hi + 1e-9:
            if abs(yb - ya) < 1e-9:
                return max(0.0, max(xa, xb))
            t = (y - ya) / (yb - ya)
            t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
            return max(0.0, xa + (xb - xa) * t)
    # above or below the wall's own extent: the nearest wall point (before, the topmost segment's end or, worse, the
    # ring's widest point — a query just over the crowned lid's edge was answered by a far wider x, turn 406)
    best = None
    for xx, yy in pts:
        d = abs(yy - y)
        if best is None or d < best[0]:
            best = (d, xx)
    return max(0.0, best[1]) if best is not None else 0.02


def loft_surface_half(used, sections, z, y, outer=False):
    """Half width of the surface a loft laid at (z, y) — the very triangles `loft_quad` drew between two
    neighbouring rings, vertex by vertex. `used` is the list of (z, half, y_bottom, y_top) stations loft()
    returned, `sections` the section list of each of them. Read from the mesh's own rings, details placed on the
    flank (strips, seams, arch lips, floor pans) agree with it instead of cutting into it (turn 398).

    `outer=True` takes the wider of the diagonal split and the plain bilinear quad: a quad that a wheel arch cut
    keeps its clipped pieces on the bilinear quad (`_quad_unmap`), which stands up to 3 mm outside the diagonal —
    a detail clamped to the diagonal flank was cut by the arch's own paint (the Fire Truck's door handle, the
    Container's front lamp, turn 466)."""
    pts = loft_wall_points(used, sections, z)
    if not outer:
        return _wall_half(pts, y)
    return max(_wall_half(pts, y), _wall_half(loft_wall_points(used, sections, z, bilinear=True), y))


def loft_wall_top(used, sections, top_scale, z):
    """Where a loft's flank stops being a wall and turns over into the lid, at z: the highest point of the section
    that stands outside the lid's own edge (the lid's width is `top_scale` of the section's half width). Read off
    the rings the loft built: `tub_h` and a crown formula miss it by a couple of millimetres because the section's
    topmost curve sample is clamped below the top, and a detail asking for the wall above the real one was answered
    by the lid's surface instead (turn 405)."""
    n = len(used)
    if n == 0 or not sections:
        return 0.0
    if z <= used[0][0]:
        i0 = i1 = 0
        u = 0.0
    elif z >= used[-1][0]:
        i0 = i1 = n - 1
        u = 0.0
    else:
        i0 = 0
        while i0 + 1 < n and used[i0 + 1][0] < z:
            i0 += 1
        i1 = i0 + 1
        u = (z - used[i0][0]) / max(1e-9, used[i1][0] - used[i0][0])

    def hi_of(sec):
        half = max(abs(p[0][0]) for p in sec)
        tw = half * top_scale
        cand = [p[0][1] for p in sec if p[0][0] > tw * 1.002]
        return max(cand) if cand else 0.0

    return lerp(hi_of(sections[i0]), hi_of(sections[i1]), u)


def lid_y_from_section(section, x):
    """Height of one ring's lid at half width x: the ring's own lid polyline — from its `lid_edge` point to the
    centre point — read linearly between the very vertices the loft's lid faces are built from. None when the
    section carries no lid edge (a hand-made ring)."""
    i0 = getattr(section, "lid_edge", None)
    if i0 is None or i0 >= len(section) - 1:
        return None
    pts = [section[i0][0]]
    i = i0 + 1
    while i < len(section):
        p = section[i][0]
        pts.append(p)
        if abs(p[0]) < 1e-9:
            break
        i += 1
    ax = abs(x)
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        a0, a1 = abs(x0), abs(x1)
        if (a0 - ax) * (a1 - ax) <= 0.0 and abs(a1 - a0) > 1e-12:
            return lerp(y0, y1, (ax - a0) / (a1 - a0))
    return pts[-1][1] if ax <= abs(pts[-1][0]) else pts[0][1]


def loft_lid_y(used, sections, z, x):
    """The lid face the loft actually built at (x, z): the rings' own lid polylines interpolated along z the way the
    lid quads are. The crowned lid is a dome since turn 831 (three points across it besides the edge and the
    centre), so the old chord the crown formula gave (`y_top - crown * h * x / top_w`) sits under the mesh and any
    detail laid on it cuts into the paint. None when the rings carry no lid edge."""
    if not used or not sections:
        return None
    if z <= used[0][0]:
        i0 = i1 = 0
        u = 0.0
    elif z >= used[-1][0]:
        i0 = i1 = len(used) - 1
        u = 0.0
    else:
        i0 = 0
        while i0 + 1 < len(used) and used[i0 + 1][0] < z:
            i0 += 1
        i1 = min(i0 + 1, len(used) - 1)
        u = (z - used[i0][0]) / max(1e-9, used[i1][0] - used[i0][0])
    y0 = lid_y_from_section(sections[i0], x)
    y1 = lid_y_from_section(sections[i1], x)
    if y0 is None or y1 is None:
        return None
    return lerp(y0, y1, u)


def wheel(x, z, radius, wheel_width, sides=10, hub=True, inner_cap=True):
    """A rounded tyre with a dished spoked rim, the axle along x. Turn 978: the references (the Gemini hero models
    and the atelier's `wheels.py`) draw the tyre as a rounded shoulder into the tread and the rim as a lip, a dish
    and spokes; the old three-ring profile plus one flat rim fan read as a chamfered disc with a grey saucer in it.
    The profile now runs sidewall -> shoulder -> tread crown -> shoulder -> sidewall, and the rim is a lip ring, a
    dished barrel, a dark backing disc behind five spokes and a hub cap."""
    sign = 1.0 if x > 0 else -1.0
    hw = wheel_width * 0.5
    BODY.wheels.append((x, radius, z, radius, hw))
    sides = max(8, int(sides))
    angles = [2.0 * math.pi * i / sides for i in range(sides)]
    # The tyre's own profile: a rounded shoulder into the tread crown on the visible outer side, and the old
    # sloped inner sidewall on the body's side (that side sits in the arch, where the fuller crown crossed the
    # hypercar's clipped tub corner and its trim band, 2 pairs on 036, turn 978).
    profile = [
        (hw, 0.86),
        (hw * 0.92, 0.95),
        (hw * 0.66, 0.99),
        (hw * 0.30, 1.0),
        (0.0, 1.0),
        (-hw, 0.88),
    ]
    rings = []
    for t, rf in profile:
        xx = x + sign * t
        rings.append((xx, [V((xx, radius + math.cos(a) * radius * rf, z + math.sin(a) * radius * rf))
                           for a in angles]))
    for idx in range(len(rings) - 1):
        x0, r0 = rings[idx]
        x1, r1 = rings[idx + 1]
        for i in range(sides):
            j = (i + 1) % sides
            mid = 2.0 * math.pi * (i + 0.5) / sides
            outward = Vector((0.0, math.cos(mid), math.sin(mid)))
            add_face([r0[i], r1[i], r1[j], r0[j]], TYRE, outward)
    out_x, out_ring = rings[0]
    in_x, in_ring = rings[-1]
    cen_in = V((in_x, radius, z))
    # The outer sidewall closes round the rim's opening: the rim sits in a real hole in the tyre's face, so the
    # dish and spokes behind it are seen instead of the old flat fan that buried them (turn 978).
    # The hole is cut in every outer face, with or without a rim: the inner dual tyres of the tractors (hub=False)
    # sit 2 mm behind the outer wheel, and their full fan ran through the outer wheel's rim dish (168 pairs on
    # 063/064, turn 978). Behind the outer wheel's sidewall and rim the hole is never seen.
    hole_r = radius * 0.56
    ring_hole = [V((out_x, radius + math.cos(a) * hole_r, z + math.sin(a) * hole_r)) for a in angles]
    for i in range(sides):
        j = (i + 1) % sides
        add_face([ring_hole[i], out_ring[i], out_ring[j], ring_hole[j]], TYRE, Vector((sign, 0.0, 0.0)))
        if inner_cap:
            add_face([cen_in, in_ring[j], in_ring[i]], TYRE, Vector((-sign, 0.0, 0.0)))
    if hub:
        hub_x = out_x + sign * 0.0015
        lip_r = radius * 0.58
        dish_r = radius * 0.52
        dish_x = hub_x - sign * radius * 0.22
        spoke_x = hub_x - sign * radius * 0.06
        # The rim's lip and the dished barrel dropping from it to the dark backing behind the spokes.
        ring_lip_o = [V((hub_x, radius + math.cos(a) * lip_r, z + math.sin(a) * lip_r)) for a in angles]
        ring_lip_i = [V((hub_x, radius + math.cos(a) * dish_r, z + math.sin(a) * dish_r)) for a in angles]
        ring_dish = [V((dish_x, radius + math.cos(a) * dish_r, z + math.sin(a) * dish_r)) for a in angles]
        for i in range(sides):
            j = (i + 1) % sides
            mid = 2.0 * math.pi * (i + 0.5) / sides
            add_face([ring_lip_o[i], ring_lip_o[j], ring_lip_i[j], ring_lip_i[i]], RIM,
                     Vector((sign, 0.0, 0.0)))
            add_face([ring_lip_i[i], ring_lip_i[j], ring_dish[j], ring_dish[i]], RIM,
                     Vector((0.0, math.cos(mid), math.sin(mid))))
        dish_cen = V((dish_x, radius, z))
        for i in range(sides):
            j = (i + 1) % sides
            # TYRE — the dark rubber slot, and a wheel material the overhang audit leaves alone like the rim: the
            # disc hangs at the wheel's bottom, below the painted shell of a train wagon's or a trailer's thin deck
            # (the audit counted it as a trim overhang: 2/83 models after turn 980's wheel v2; UNDERBODY is renamed
            # to TRIM before export, so it could not mark the disc).
            backing = add_face([dish_cen, ring_dish[i], ring_dish[j]], TYRE, Vector((sign, 0.0, 0.0)))
            if backing is not None:
                # The wheel's own face, not bodywork: `check_wheels` skips the well layer with the tyre and rim.
                backing[well_layer] = 1
        # Five spokes across the dish, just proud of the dark backing.
        for k in range(5):
            a = 2.0 * math.pi * (k + 0.5) / 5.0
            ca, sa = math.cos(a), math.sin(a)
            r0, r1 = radius * 0.17, dish_r + 0.004
            w0, w1 = radius * 0.085, radius * 0.065

            def spoke_pt(rr, ww, side):
                return V((spoke_x, radius + ca * rr - sa * ww * side, z + sa * rr + ca * ww * side))

            add_face([spoke_pt(r0, w0, 1.0), spoke_pt(r0, w0, -1.0),
                      spoke_pt(r1, w1, -1.0), spoke_pt(r1, w1, 1.0)], RIM, Vector((sign, 0.0, 0.0)))
        # The hub cap: a shallow dome, a hair proud of the lip, with a short barrel back to the rim plane. Its faces
        # sit proud of the tyre's outer face, so the wheel check leaves them to the wheel. The 1940s pontoon bodies
        # keep the wide cap the Taxi Xpress reference draws; every other wheel takes a smaller centre cap.
        _pontoon_wheel = (spec.get("shape") or {}).get("body") in ("pontoon_40s", "fastback", "tapered")
        cap_r = radius * (0.30 if _pontoon_wheel else 0.18)
        cap_x = hub_x + sign * 0.0009
        ring_cap = [V((cap_x, radius + math.cos(a) * cap_r, z + math.sin(a) * cap_r)) for a in angles]
        ring_cap_base = [V((hub_x, radius + math.cos(a) * cap_r, z + math.sin(a) * cap_r)) for a in angles]
        cap_cen = V((cap_x + sign * radius * 0.03, radius, z))
        # A wagon's or a trailer's thin painted deck leaves the wheel hanging below the shell, where the overhang
        # audit counts every non-exempt material: their caps wear the rim steel (the same slot as the rim, exempt
        # like the tyre) instead of chrome (2/83 overhangs on the Train FB and Transporter after turn 980).
        cap_mat = RIM if kind in ("train", "trailer") else CHROME
        for i in range(sides):
            j = (i + 1) % sides
            mid = 2.0 * math.pi * (i + 0.5) / sides
            add_face([cap_cen, ring_cap[i], ring_cap[j]], cap_mat, Vector((sign, 0.0, 0.0)))
            add_face([ring_cap_base[i], ring_cap[i], ring_cap[j], ring_cap_base[j]], cap_mat,
                     Vector((0.0, math.cos(mid), math.sin(mid))))
        # The whitewall band the concept sheet puts on the ambulance's tyres, and the 1940s pontoon bodies get the same
        # wheel a 1940s car is drawn with (the Gemini Taxi Xpress hero reference: a bright whitewall ring between the
        # rim's lip and the tread shoulder, with a chrome hub cap inside the grey rim, turn 967).
        _whitewall = style == "medicar" or _pontoon_wheel
        if _whitewall:
            ww_x = out_x + sign * 0.0018
            r_out, r_in = radius * 0.82, radius * 0.62
            ring_ww_o = [V((ww_x, radius + math.cos(a) * r_out, z + math.sin(a) * r_out)) for a in angles]
            ring_ww_i = [V((ww_x, radius + math.cos(a) * r_in, z + math.sin(a) * r_in)) for a in angles]
            for i in range(sides):
                j = (i + 1) % sides
                add_face([ring_ww_o[i], ring_ww_o[j], ring_ww_i[j], ring_ww_i[i]], CHROME, Vector((sign, 0.0, 0.0)))


# The wheel opening is cut to the liner drum's own circle: the body's hole outline and the drum's facets are the same
# chords, so the two only touch (a face dropped whole by a midpoint test left a staircase the drum had to reach past,
# and every drum facet crossed the flank faces beside the opening, turn 405).
ARCH_HOLE_SIDES = 18


def arch_hole_ring(az, ay, ar, sides=ARCH_HOLE_SIDES):
    """The wheel opening's outline in (z, y): the circle around the axle through the liner drum's own angles."""
    return [(az + math.sin(2.0 * math.pi * i / sides) * ar, ay + math.cos(2.0 * math.pi * i / sides) * ar)
            for i in range(sides)]


def _clip_halfplane(poly, nz, ny, d):
    """The part of convex `poly` [(z, y), ...] where nz*z + ny*y >= d."""
    out = []
    n = len(poly)
    for i in range(n):
        a, b = poly[i], poly[(i + 1) % n]
        da = nz * a[0] + ny * a[1] - d
        db = nz * b[0] + ny * b[1] - d
        if da >= 0.0:
            out.append(a)
            if db < 0.0:
                t = da / (da - db)
                out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
        elif db >= 0.0:
            t = da / (da - db)
            out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
    return out


def _poly_area(poly):
    s = 0.0
    for i in range(len(poly)):
        a, b = poly[i], poly[(i + 1) % len(poly)]
        s += a[0] * b[1] - b[0] * a[1]
    return abs(s) * 0.5


def _quad_point_dist(quad, pz, py):
    """Distance from (pz, py) to a convex 2D polygon (0 inside)."""
    area = 0.0
    n = len(quad)
    for i in range(n):
        a, b = quad[i], quad[(i + 1) % n]
        area += a[0] * b[1] - b[0] * a[1]
    sign = 1.0 if area >= 0.0 else -1.0
    best = 1e9
    inside = True
    for i in range(n):
        a, b = quad[i], quad[(i + 1) % n]
        ex, ey = b[0] - a[0], b[1] - a[1]
        ln2 = ex * ex + ey * ey
        t = 0.0 if ln2 < 1e-18 else max(0.0, min(1.0, ((pz - a[0]) * ex + (py - a[1]) * ey) / ln2))
        best = min(best, math.hypot(pz - (a[0] + ex * t), py - (a[1] + ey * t)))
        if sign * (ex * (py - a[1]) - ey * (pz - a[0])) < 0.0:
            inside = False
    return 0.0 if inside else best


def _quad_unmap(pt, p0, p1, q0, q1, z0, z1):
    """A (z, y) point on a loft quad in model space, through the quad's own bilinear patch (the rings' stations' z)."""
    zz, yy = pt
    v = 0.0 if abs(z1 - z0) < 1e-12 else max(0.0, min(1.0, (zz - z0) / (z1 - z0)))
    ya = p0[1] + (q0[1] - p0[1]) * v
    yb = p1[1] + (q1[1] - p1[1]) * v
    u = 0.0 if abs(yb - ya) < 1e-12 else max(0.0, min(1.0, (yy - ya) / (yb - ya)))
    xa = p0[0] + (q0[0] - p0[0]) * v
    xb = p1[0] + (q1[0] - p1[0]) * v
    return (xa + (xb - xa) * u, yy, zz)


def _clip_poly_to_arches(poly, arches):
    """A loft face's (z, y) polygon — the quad or one of its two triangles — with the wheel-arch circles' own
    18-gons cut out of it: the convex pieces that are left and whether anything was removed (each 18-gon clipped
    by its half planes, so the hole's edges are the circle's chords and the liner drum's facets)."""
    kept = [poly]
    removed = False
    for az, ay, ar in arches:
        if not kept or all(_quad_point_dist(p, az, ay) >= ar for p in kept):
            continue
        ring = arch_hole_ring(az, ay, ar)
        rest = []
        for p in kept:
            if _quad_point_dist(p, az, ay) >= ar:
                rest.append(p)
                continue
            pieces = [p]
            for i in range(len(ring)):
                a2, b2 = ring[i], ring[(i + 1) % len(ring)]
                mz, my = (a2[0] + b2[0]) * 0.5 - az, (a2[1] + b2[1]) * 0.5 - ay
                mlen = math.hypot(mz, my) or 1.0
                nz, ny = mz / mlen, my / mlen
                d = (nz * a2[0] + ny * a2[1] + nz * b2[0] + ny * b2[1]) * 0.5
                nxt = []
                for piece in pieces:
                    out_p = _clip_halfplane(piece, nz, ny, d)
                    if _poly_area(out_p) > 1e-12:
                        rest.append(out_p)
                    in_p = _clip_halfplane(piece, -nz, -ny, -d)
                    if _poly_area(in_p) > 1e-12:
                        nxt.append(in_p)
                        removed = True
                pieces = nxt
                if not pieces:
                    break
        kept = rest
    # Turn 981 (review 2, D1-4): a clip vertex a fraction of a millimetre from its neighbour made a needle across
    # the whole clipped piece; drop it before the fan.
    cleaned = []
    for poly in kept:
        out = []
        for pt in poly:
            if not out or math.hypot(pt[0] - out[-1][0], pt[1] - out[-1][1]) > 0.0008:
                out.append(pt)
        if len(out) >= 2 and math.hypot(out[0][0] - out[-1][0], out[0][1] - out[-1][1]) <= 0.0008:
            out.pop()
        if len(out) >= 3 and _poly_area(out) > 1e-12:
            cleaned.append(out)
    return cleaned, removed


def _fan_triangles(pts):
    """Triangles covering a convex polygon given as model-space (x, y, z) points (review 2, D1-4): the best-shaped
    fan from its own corners for three to five corners, a fan from its centroid for six or more — a fan from one
    corner of an 18-gon clipped off an arch drew needles right across the face. Each triangle is a triple of point
    tuples (the centroid, when used, is a new point the caller creates a vertex for)."""
    n = len(pts)
    if n < 3:
        return []

    def quality(tri):
        a, b, c = tri
        ab = math.dist(a, b)
        bc = math.dist(b, c)
        ca = math.dist(c, a)
        longest = max(ab, bc, ca, 1e-9)
        ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
        vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
        area = 0.5 * math.sqrt((uy * vz - uz * vy) ** 2 + (uz * vx - ux * vz) ** 2 + (ux * vy - uy * vx) ** 2)
        return area / (longest * longest)

    if n <= 5:
        best = None
        for s in range(n):
            tris = [(pts[s], pts[(s + i) % n], pts[(s + i + 1) % n]) for i in range(1, n - 1)]
            worst = min(quality(tri) for tri in tris)
            if best is None or worst > best[0]:
                best = (worst, tris)
        return best[1]
    cen = (sum(p[0] for p in pts) / n, sum(p[1] for p in pts) / n, sum(p[2] for p in pts) / n)
    return [(cen, pts[i], pts[(i + 1) % n]) for i in range(n)]


def _clip_quad_to_arches(p0, p1, q0, q1, z0, z1, arches):
    """The (z, y) polygons a loft quad leaves after the wheel-arch circles' own 18-gons are cut out of it, and
    whether anything was removed: the very cut `loft()` makes."""
    return _clip_poly_to_arches([(z0, p0[1]), (z0, p1[1]), (z1, q1[1]), (z1, q0[1])], arches)


def arch_liner(x, z, radius, width, sides=12, cap_inner=None, axle_y=None):
    """A dark wheel-well drum inside the arch: it fills the opening behind the tyre so the viewer sees a recessed
    dark well, never through the body. Deliberately much cheaper than a tyre (two rings and two caps).
    `cap_inner`: radius of the outer cap's open centre — the disc becomes a ring from `cap_inner` outwards, so it
    does not pass through the tyre that fills its middle (turn 398).
    `axle_y`: the height of the axle the drum is centred on (the arch circle in the body is centred there, not on
    the drum's own radius: a drum centred on its radius poked out of the body above the opening, turn 405)."""
    sign = 1.0 if x > 0 else -1.0
    hw = width * 0.5
    sides = max(8, int(sides))
    cy = radius if axle_y is None else axle_y
    # The drum is only the arc of the arch circle that is actually seen through the wheel opening. It stops at
    # the body's end planes (on a car with the axle right behind the nose the circle reached past the end plane
    # and its lips cut the bumper bar, bumper/trim on the GT-A1, turn 416) and at the body's own underside (a drum
    # that ran below it rose through the rounded nose bottom and stuck out of the shoulder above the arch,
    # paint/trim, turn 416). Both cuts are made in angle space, on the circle itself: a clamped z pulled the lip
    # inside the tyre's circle (trim/tyre).
    def bottom_at(zz):
        vals = [loft_bottom_at(r, zz) for r in BODY.loft_rings if r]
        return min(vals) if vals else None

    z_lo, z_hi = stations_z[0] + 0.002, stations_z[-1] - 0.002
    full_lo = math.asin(clamp((z_lo - z) / max(1e-4, radius), -1.0, 1.0)) if z - radius < z_lo else -math.pi
    full_hi = math.asin(clamp((z_hi - z) / max(1e-4, radius), -1.0, 1.0)) if z + radius > z_hi else math.pi

    def seen(a):
        b = bottom_at(z + math.sin(a) * radius)
        return True if b is None else cy + math.cos(a) * radius >= b + 0.0006

    step = 0.01
    a0, a1 = 0.0, 0.0
    while a0 - step > full_lo and seen(a0 - step * 0.5):
        a0 -= step
    while a1 + step < full_hi and seen(a1 + step * 0.5):
        a1 += step
    if a1 - a0 < 0.3:
        a0, a1 = full_lo, full_hi
    # The facets sit on the arch hole's own grid (arch_hole_ring): a drum sampled at its own angles crosses the
    # body's cut faces, whose edges are that grid's chords (paint/trim, turn 416).
    grid = [2.0 * math.pi * i / ARCH_HOLE_SIDES for i in range(ARCH_HOLE_SIDES)]
    if a1 - a0 < 2.0 * math.pi - 1e-6:
        angles = [a - 2.0 * math.pi for a in grid if a >= a0 + 2.0 * math.pi - 1e-9]
        angles += [a for a in grid if a <= a1 + 1e-9]
        if not angles or angles[0] > a0 + 1e-6:
            angles.insert(0, a0)
        if angles[-1] < a1 - 1e-6:
            angles.append(a1)
        pairs = [(i, i + 1) for i in range(len(angles) - 1)]
    else:
        angles = grid
        pairs = [(i, (i + 1) % len(angles)) for i in range(len(angles))]

    _step = 2.0 * math.pi / ARCH_HOLE_SIDES

    def poly_scale(a):
        # The arch opening in the body is the 18-gon, not the circle: a cut arc endpoint at its own angle lies on
        # the circle, outside the polygon's chord there, and its facet cut the body's faces beside the hole
        # (paint/trim on the pickups, turn 446). Pull it onto the chord the polygon actually drew.
        k = math.floor((a - _step * 0.5) / _step)
        mid = (k + 0.5) * _step
        return math.cos(_step * 0.5) / max(1e-6, math.cos(a - mid))

    def ring(xx, rad=None):
        rr = radius if rad is None else rad
        # The outboard ring follows the body's own half width: a straight cylinder kept the axle's flank width all
        # the way to the end, where the nose has already tapered, and its edge cut the rounded bottom there
        # (paint/trim, turn 416). No clamp at the road plane: lifting the bottom vertices to y=0.002 flattened the
        # drum under the tyre and put that flat inside the tyre's own circle (a trim/tyre crossing on every car,
        # turn 393). Below the road the drum is hidden anyway.
        out = []
        for a in angles:
            ra = rr * poly_scale(a)
            zz = z + math.sin(a) * ra
            yy = cy + math.cos(a) * ra
            hwz = half_width_at(zz) - 0.0015
            if BODY.wheel_flank is not None:
                # The flank's width at this vertex's own height: the plan half width is the section's widest
                # point, and at the arch's lower arc (where the rounded bottom narrows to the sill) the drum's
                # ring stood a millimetre or two outside the flank and its funnel facet cut the body's own
                # faces beside the opening (paint/trim on the pickups, turn 446).
                _flank_bound = BODY.liner_flank if BODY.liner_flank is not None else BODY.wheel_flank
                # The drum clamps to the *diagonal* flank (`outer=False`): the loft splits a twisted quad along
                # its inner diagonal (`loft_quad`), so `outer=True` (the bilinear reading details stand on) is up
                # to 3 mm outside the paint the drum must stay under.
                flank_x = _flank_at(_flank_bound, zz, yy, False)
                # The arch lifts the next ring's bottom, twisting the loft's flank cells beside the hole: the
                # cell's diagonal cuts inward of the smooth section by about the lift (a ring clamped to the
                # smooth section 3 mm inside it still crossed that diagonal: car_paint/car_trim on the Box
                # Truck's nose arch and the Garbage Truck, turn 461). The lift difference is the dip.
                twist = 0.0
                if BODY.wheel_flank_plain is not None:
                    twist = max(0.0, BODY.wheel_flank_plain(zz, yy) - flank_x)
                hwz = min(hwz, flank_x - 0.0030 - twist)
                if BODY.wheel_flank_min is not None:
                    shell = BODY.wheel_flank_min(zz, yy)
                    shell_twist = 0.0
                    if BODY.wheel_flank_min_plain is not None:
                        shell_twist = max(0.0, BODY.wheel_flank_min_plain(zz, yy) - shell)
                    hwz = min(hwz, shell - 0.0030 - shell_twist)
            xa = sign * max(0.015, min(abs(xx), hwz)) if hwz > 0.02 else xx
            out.append(V((xa, yy, zz)))
        return out

    xo, xi = x + sign * hw, x - sign * hw
    ro, ri = ring(xo), ring(xi)

    def well_face(verts, outward):
        face = add_face(verts, TRIM, outward)
        if face is not None:
            face[well_layer] = 1
        return face

    for i, j in pairs:
        mid = angles[i] + (angles[j] - angles[i]) * 0.5 if j > i else angles[i] + (2.0 * math.pi - angles[i]
                                                                                  + angles[j]) * 0.5
        well_face([ri[i], ro[i], ro[j], ri[j]], Vector((0.0, math.cos(mid), math.sin(mid))))
    co, ci = V((xo, cy, z)), V((xi, cy, z))
    if cap_inner is not None and 0.0 < cap_inner < radius:
        rci = ring(xo, cap_inner)
        for i, j in pairs:
            well_face([rci[i], ro[i], ro[j], rci[j]], Vector((sign, 0.0, 0.0)))
    else:
        for i, j in pairs:
            well_face([co, ro[i], ro[j]], Vector((sign, 0.0, 0.0)))
    for i, j in pairs:
        well_face([ci, ri[j], ri[i]], Vector((-sign, 0.0, 0.0)))


def arch_low_at(z, arches=None):
    """The lowest body that can still exist at z: where z crosses a wheel arch, the top of that arch's circle.
    A detail laid across the opening (a door seam, a trim strip) has to start above it — the arch is a hole."""
    low = None
    for az, ay, ar in (arches if arches is not None else BODY.arch_circles):
        dz = z - az
        if abs(dz) < ar:
            top = ay + math.sqrt(ar * ar - dz * dz)
            low = top if low is None else max(low, top)
    return low


def arch_stations(stations, arches, steps=8):
    """`stations` with the arch circle's own z values inserted: the loft clips the section to the arch curve at the
    stations that fall inside the arch, and with only the body's own (far apart) stations the straight chord
    between two of them still dipped into the tyre.

    An arch z that lands within `ARCH_STATION_GAP` of an existing station is not inserted: a ring 1 mm beside
    another adds nothing to the arch's cut and makes a needle strip across the wide lid between the two rings
    (a cell 0.2 m wide and 1 mm long is a sliver triangle on both halves — turn 509). The arch's own z values are
    about `ar * (1 - cos(pi/steps))` = 7.6 % of the arch radius apart (10 mm on a car), so the circle keeps its
    own spacing."""
    if not arches or len(stations) < 3:
        return stations
    base = sorted(stations, key=lambda s: s[0])
    ascending = stations[0][0] <= stations[-1][0]
    lo, hi = base[0][0], base[-1][0]
    zs = [s[0] for s in base]
    extra = []
    for az, _ay, ar in arches:
        for k in range(1, steps):
            z = az + ar * math.cos(math.pi * k / steps)
            if lo + 1e-4 < z < hi - 1e-4 and all(abs(z - q) > ARCH_STATION_GAP for q in zs + extra):
                extra.append(z)
    out = list(base)
    for z in sorted(set(extra)):
        i = 0
        for j in range(len(base) - 1):
            if base[j][0] <= z <= base[j + 1][0]:
                i = j
                break
        a, b = base[i], base[i + 1]
        t = (z - a[0]) / (b[0] - a[0]) if b[0] != a[0] else 0.0
        out.append(tuple([z] + [lerp(a[j], b[j], t) for j in range(1, len(a))]))
    out.sort(key=lambda s: s[0])
    return out if ascending else list(reversed(out))


def in_arch(z, y, arches=None, pad=0.0):
    return any((z - az) * (z - az) + (y - ay) * (y - ay) < (ar + pad) * (ar + pad)
               for az, ay, ar in (arches if arches is not None else BODY.arch_circles))


def add_floor_pan(half, length_frac=0.84, width_frac=0.76, arches=None, flank=None, arch_cuts=None,
                  bottom_at=None, breaks=None):
    """The floor pan tucked up inside the sill (never a skid hanging at the wheels' level). It closes the body
    when a door opens and is narrow enough that no black slab shows below the flanks. It is cut at the wheels:
    a pan run straight through the arch sits right at the axle height and pokes out through the tyre."""
    pan_h = max(0.012, base * 0.20)
    y = base + pan_h * 0.55
    wide = max(0.02, half) * width_frac * 2.0
    spans = [(-length * length_frac * 0.5, length * length_frac * 0.5)]
    cuts = list(arch_cuts or ())
    if not cuts:
        for az, _ay, ar in (arches or ()):
            # A hair more than the arch circle: the loft cuts a whole face once a corner touches the arch, so the
            # opening reaches past the nominal radius and the pan started inside the clipped wall (turn 395).
            cuts.append((az - ar - 0.022, az + ar + 0.022))
    for cut0, cut1 in cuts:
        nxt = []
        for a, b in spans:
            if cut0 > a:
                nxt.append((a, min(b, cut0)))
            if cut1 < b:
                nxt.append((max(a, cut1), b))
        spans = [(a, b) for a, b in nxt if b - a > 0.01]
    if bottom_at is not None:
        # The body's underside ramps down from the arch cut to the floor between two stations: the pan may only
        # run where that underside is at or below the pan's own bottom, or its side walls cross the ramp faces.
        pan_bottom = y - pan_h * 0.5
        trimmed = []
        for a, b in spans:
            zs = sorted(set([a, b] + [z for z in (breaks or ()) if a + 1e-4 < z < b - 1e-4]))
            run = None
            for za, zb in zip(zs, zs[1:]):
                if bottom_at((za + zb) * 0.5) <= pan_bottom + 0.001:
                    if run is None:
                        run = za
                elif run is not None:
                    trimmed.append((run, za))
                    run = None
            if run is not None:
                trimmed.append((run, zs[-1]))
        spans = [(a, b) for a, b in trimmed if b - a > 0.01]
    for a, b in spans:
        w = wide
        if flank is not None:
            # The pan is cut to the body's own flank at its height: a pan wider than the rocker fillet or the arch
            # opening cut through the lower wall of the tub (paint/trim crossings on every car, turn 395). Sampled
            # at its corners and middle, 1 cm inside.
            w = min(w, 2.0 * max(0.02, min(flank(lerp(a, b, k / 8.0), y) for k in range(9)) - 0.010))
        box((0.0, y, (a + b) * 0.5), (w, pan_h, b - a), UNDERBODY)


def bumper_finish(rec):
    """The bar's own material: chrome when the sprite draws a bright bar (that half of the car is a highlight in the
    art and reads right off the sprite's palette), otherwise our rubber bumper, which has a texture of its own.
    The ambulance carries the 1959 coach's bright chrome bars whatever the sprite's own bumper band reads as (its
    art draws the bar in the body's own pale shade, which the analyser calls trim), turn 789."""
    if style in ("medicar", "fire"):
        # The fire engine's bars are the reference sheet's heavy chrome step bumpers too (turn 793); its sprite
        # draws the front one in the same pale band the analyser calls trim.
        return CHROME
    if style == "police":
        # Turn 803: the Cop Car's official render carries heavy chrome bars with two upright chrome overriders
        # (which only a chrome bar gets); its sprite draws the pale band the analyser reads as trim.
        return CHROME
    return CHROME if rec.get("material") == "chrome" else BUMPER


def bumper_geometry(z_sign, half, y, bar_h, depth, sweep):
    """The bar's span and sweep, kept clear of the wheel arches. On a car whose axle sits right behind the bumper
    (the cab-over trucks, the Spritzer) the bar's ends and their swept corners ran straight through the tyre, so
    the span stops at the tyre's inner face and the sweep is shortened until the corner clears the arch circle."""
    span = max(0.025, half)
    sweep = max(0.0, sweep)
    # The D-section bar's back is on the body's end plane and its bulge reaches outwards (curved_bumper).
    z_bar = z_sign * length * 0.5
    bulge = depth * 0.72
    reach = bar_h * 0.5

    def clashes(sp, sw):
        for az, ay, ar in BODY.arch_circles:
            dy = y - ay
            if abs(dy) >= ar + reach:
                continue
            dz_lim = math.sqrt((ar + reach) ** 2 - dy * dy)
            for k in range(9):
                f = -1.0 + 2.0 * k / 8.0
                z = z_bar - z_sign * sw * (abs(f) ** 2.2)
                z0, z1 = sorted((z, z + z_sign * bulge))
                dz = 0.0 if z0 <= az <= z1 else min(abs(az - z0), abs(az - z1))
                if dz < dz_lim:
                    return az, ar
        return None

    for _ in range(3):
        hit = clashes(span, 0.0)
        if hit is None:
            break
        az, _ar = hit
        # The tyre's inner face, read from the wheel seat (the builder's own flank): the wheels may not be built yet
        # (the bumpers come first in the builders), and the plan's half width at the nose is wider than the
        # section the tyre actually stands against (turn 398).
        inner = tyre_inner_x(az) - 0.004
        limit = min(span, max(0.02, inner))
        if limit >= span:
            break
        span = limit
    if clashes(span, sweep) is not None:
        lo, hi = 0.0, sweep
        for _ in range(18):
            mid = (lo + hi) * 0.5
            if clashes(span, mid) is None:
                lo = mid
            else:
                hi = mid
        sweep = lo
    return span, sweep


# How much of a bumper bar's length its rounded end takes (turn 874): the last 12 % shrinks its section to 52 %.
BUMPER_END_SHARE = 0.12


def curved_bumper(z_sign, half, y, bar_h, depth, material, sweep=None, stations=7, sides=6):
    """A bumper bar wrapped around the body's corner: a rounded cross-section lofted along x, with the ends swept
    back towards the flank. Replaces the rectangular boxes that read as bricks bolted to the nose."""
    span = max(0.025, half)
    # No corner sweep by default: the sweep pulled the bar's ends back past the body's end plane into the nose/
    # tail flanks (the body widens behind the end station), so every bumper cut through the bodywork there — the
    # bumper/paint class of the turn 391 audit. A straight bar with a D-shaped section (flat back on the end plane)
    # touches the body instead.
    if sweep is None:
        sweep = 0.0
    bar_h = max(0.018, bar_h)
    depth = max(0.012, depth)
    span, sweep = bumper_geometry(z_sign, span, y, bar_h, depth, sweep)
    z_end = z_sign * (length * 0.5)
    bulge = depth * 0.62
    # Turn 874 (plan P2): the bar's two ends round off over the last BUMPER_END_SHARE of its length instead of
    # ending on a flat vertical cut (the end rings shrink in section; the details on the bar — the rubber strip to
    # 0.81 of the half length, the guards at 0.46, the indicators at 0.80 — all stand inside that share).
    s_list = [-1.0 + 2.0 * i / float(stations - 1) for i in range(stations)]
    for edge in (-1.0, 1.0):
        for frac in (1.0 - BUMPER_END_SHARE * 0.55, 1.0 - BUMPER_END_SHARE * 0.25, 1.0):
            s_list.append(edge * frac)
    s_list = sorted(set(round(v, 6) for v in s_list))

    def end_scale(s):
        t = clamp((abs(s) - (1.0 - BUMPER_END_SHARE)) / BUMPER_END_SHARE, 0.0, 1.0)
        return 1.0 - 0.48 * t * t

    rings = []
    for s in s_list:
        k_s = end_scale(s)
        x = s * span
        z = z_end - z_sign * sweep * (abs(s) ** 2.2)
        ring = []
        for k in range(sides):
            ang = 2.0 * math.pi * k / sides
            out = max(0.0, math.sin(ang))
            ring.append(V((x, y + math.cos(ang) * bar_h * 0.5 * k_s, z + z_sign * out * bulge)))
        rings.append((x, z, ring))
    for i in range(len(rings) - 1):
        _x0, _z0, r0 = rings[i]
        _x1, _z1, r1 = rings[i + 1]
        for k in range(sides):
            k2 = (k + 1) % sides
            mid = 2.0 * math.pi * (k + 0.5) / sides
            outward = Vector((0.0, math.cos(mid), math.sin(mid)))
            add_face([r0[k], r0[k2], r1[k2], r1[k]], material, outward)
    for end, normal in ((0, Vector((-1.0, 0.0, 0.0))), (len(rings) - 1, Vector((1.0, 0.0, 0.0)))):
        x, z, ring = rings[end]
        centre = V((x, y, z))
        for k in range(sides):
            k2 = (k + 1) % sides
            add_face([centre, ring[k], ring[k2]], material, normal, smooth=False)


def rounded_rail(offset_x, z0, z1, half_x, y_bottom, y_top, material, stations=5, top_scale=0.82):
    """A rounded beam along z (a fender over a truck wheel, a mudguard, a track housing): a loft through curved
    cross-sections instead of the rectangular boxes these pieces used to be."""
    rows = []
    for i in range(stations):
        t = i / float(stations - 1) if stations > 1 else 0.5
        end = min(t, 1.0 - t)
        taper = 0.86 + 0.14 * min(1.0, end / 0.25)
        rows.append((lerp(z0, z1, t), half_x * taper, y_bottom, y_top, top_scale))
    mat_fn = material if callable(material) else (lambda *_: material)
    with forced_panel_uv():
        loft_dome(rows, mat_fn, offset_x=offset_x,
                  cap_material=mat_fn(0.0, y_bottom, Vector((0.0, 0.0, 0.0)), -1, 0.0)
                  if callable(material) else material)


# How much of the sprite's outline (`outline_half_at`) the outer face of a rail or a drum reaches: the flank parts
# that ARE the silhouette in the top view (a truck's mudguards, a fuel tank) follow the art's own rows — a beam at
# one width stood 1-4 art px proud of the waist between the axles and short of the fender — right out to the rows
# themselves. A share below 1 (0.985, the value the tractor's rails were placed at by hand in turn 623) leaves the
# widest rows 0.6 art px short on each side: 064's plan 0.985 -> 0.9747 -> 1.0 -> 0.9824.
OUTLINE_FRAC = 1.0


def rail_inner(offset_x, half_x):
    """The face of a flank rail towards the car's centre line: where the beam's inner face already stood, or the
    bonnet's own flank, whichever is further out (the beam thickens towards the outline from here, and the chassis
    deck between the rails is laid exactly to this face, so no gap opens between them)."""
    return min(abs(offset_x) - half_x, width * 0.34)


def outline_rail(offset_x, z0, z1, half_x, y_bottom, y_top, material, top_scale=0.82, min_share=0.35):
    """`rounded_rail` whose outer face follows the sprite's outline instead of one fixed width: a ring every second
    art row, the outer face at `outline_half_at(z) * OUTLINE_FRAC` and the inner face fixed at `rail_inner` — so the
    beam gets thicker and thinner with the outline instead of pinching away from the chassis (a beam narrowed about
    its own centre line left a gap the art fills, 4 px wide over the tail). The thickness never drops below
    `min_share` of `half_x`. It is lofted here rather than through `loft_dome` because the beam's centre line moves
    row by row: loft_dome's cap fans from a single `offset_x`, so the fan ran across the bonnet and the chassis."""
    side = 1.0 if offset_x >= 0.0 else -1.0
    inner = rail_inner(offset_x, half_x)
    min_thick = 2.0 * half_x * min_share
    span = abs(z1 - z0)
    steps = max(5, int(round(span / max(length, 1e-9) * max(1, len(row_half_widths)) / 2.0)) + 1)
    mat_fn = material if callable(material) else (lambda *_: material)
    with forced_panel_uv():
        rings = []
        for i in range(steps):
            z = lerp(z0, z1, i / float(steps - 1))
            outer = outline_half_at(z) * OUTLINE_FRAC
            half = 0.5 * max(min_thick, min(2.0 * half_x * 2.0, outer - inner))
            centre = side * (inner + half)
            sec = rounded_section(half, y_bottom, y_top, min(half * 0.45, (y_top - y_bottom) * 0.45),
                                  top_scale, arc=8)
            rings.append((z, centre, sec, [V((centre + p[0], p[1], z)) for p, _n, _tag in sec]))
        for i in range(len(rings) - 1):
            z0_i, c0, sec0, vs0 = rings[i]
            z1_i, c1, sec1, vs1 = rings[i + 1]
            for k in range(len(sec0)):
                k2 = (k + 1) % len(sec0)
                (p0, n0, _t0), (p1, n1, _t1) = sec0[k], sec0[k2]
                (q0, _m0, _t2), (q1, _m1, _t3) = sec1[k], sec1[k2]
                y_mid = (p0[1] + p1[1] + q0[1] + q1[1]) * 0.25
                n_mid = Vector(((n0[0] + n1[0]) * 0.5, (n0[1] + n1[1]) * 0.5, 0.0))
                mat_face = mat_fn((z0_i + z1_i) * 0.5, y_mid, n_mid, 0, c0 + p0[0])
                loft_quad(vs0[k], vs0[k2], vs1[k2], vs1[k],
                          (c0 + p0[0], p0[1]), (c0 + p1[0], p1[1]), (c1 + q1[0], q1[1]), (c1 + q0[0], q0[1]),
                          mat_face, n_mid)
        for (z, centre, sec, vs), outward in ((rings[0], -1.0), (rings[-1], 1.0)):
            hub = V((centre, sum(p[1] for p, _n, _t in sec) / len(sec), z))
            for k in range(len(vs)):
                add_face([hub, vs[k], vs[(k + 1) % len(vs)]],
                         mat_fn(0.0, y_bottom, Vector((0.0, 0.0, 0.0)), -1, 0.0),
                         Vector((0.0, 0.0, outward)), smooth=False)


def lamp_bezel_flare(w, room_in, room_out):
    """How far the chrome rim (`lamp_bezel`, turn 997) may flare at this lamp before it reaches the grille slab
    (or the plate) inboard or the nose's edge outboard; 0 when there is no room for a rim at all."""
    room = min(room_in, room_out)
    flare = min(LAMP_BEZEL, 1.0 + 2.0 * room / max(1e-5, w))
    return flare if flare >= 1.10 else 0.0


def lamp_bezel(centre, width, height, material=CHROME, face=-1.0, sides=12, flare=1.22, rise=0.0042):
    """The chrome rim round a lamp lens (turn 997): the reference cars' headlamps sit in a bright bezel (Z-Type,
    Taxi Xpress), and at the game's scale a lens without one reads as a yellow blob pasted on the paint. The ring
    starts on the lens's own base circle on the face plane (`flare` times the radius), rises `rise` and drops
    back to the face — so it never crosses the lens, which only narrows in front of its base."""
    cx, cy, cz = centre
    sides = max(8, int(sides))
    prof = ((1.00, 0.0), (1.00, rise * 0.45), (1.04, rise * 0.85), (1.00 + (flare - 1.00) * 0.62, rise),
            (flare, rise * 0.80), (flare, 0.0))
    rings = []
    for scale, ahead in prof:
        z = cz + face * ahead
        ring = []
        for k in range(sides):
            ang = 2.0 * math.pi * k / sides
            ring.append(V((cx + math.cos(ang) * width * 0.5 * scale,
                           cy + math.sin(ang) * height * 0.5 * scale, z)))
        rings.append(ring)
    # Outward normal from the profile's own tangent in the (radius, ahead) plane: the profile runs clockwise,
    # so (-d ahead, +d radius) points away from the ring's axis and forward where the rim slopes out.
    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        dr = prof[i + 1][0] - prof[i][0]
        da = prof[i + 1][1] - prof[i][1]
        nr, na = -da, dr
        ln = math.hypot(nr, na) or 1.0
        for k in range(sides):
            k2 = (k + 1) % sides
            mid = 2.0 * math.pi * (k + 0.5) / sides
            outward = Vector((math.cos(mid) * nr / ln, math.sin(mid) * nr / ln, face * na / ln))
            add_face([r0[k], r0[k2], r1[k2], r1[k]], material, outward)


def lamp_dome(centre, width, height, depth, material, face=-1.0, sides=8, bezel=0.0):
    """A rounded lamp lens (half-dome) sitting on a flat face; fallback when the sprite gave no contour. `sides`:
    the polygon of the lens — a round headlamp wants more than the eight a corner lamp needs (turn 787).
    `bezel` > 0 draws the chrome rim (`lamp_bezel`) round the lens at that flare."""
    cx, cy, cz = centre
    if bezel > 1.0:
        # The rim shares the lens's own side count: a finer polygon inside an 8-gon lens has its chords inside the
        # lens's corners, and the lens's corners poked out through the rim (car_chrome/car_lamp, 40-112 pairs).
        lamp_bezel(centre, width, height, CHROME, face=face, sides=sides, flare=bezel,
                   rise=max(0.0032, min(0.0055, width * 0.085)))
    layers = ((0.0, 1.0), (0.55, 0.84), (1.0, 0.40))
    sides = max(6, int(sides))
    rings = []
    for t, scale in layers:
        z = cz + face * depth * t
        ring = []
        for k in range(sides):
            ang = 2.0 * math.pi * k / sides
            ring.append(V((cx + math.cos(ang) * width * 0.5 * scale,
                           cy + math.sin(ang) * height * 0.5 * scale, z)))
        rings.append((z, ring))
    for idx in range(len(rings) - 1):
        _z0, r0 = rings[idx]
        _z1, r1 = rings[idx + 1]
        for k in range(sides):
            k2 = (k + 1) % sides
            mid = 2.0 * math.pi * (k + 0.5) / sides
            outward = Vector((math.cos(mid), math.sin(mid), face))
            add_face([r0[k], r0[k2], r1[k2], r1[k]], material, outward)
    tip_x, tip_ring = rings[-1]
    tip = V((cx, cy, tip_x + face * depth * 0.12))
    for k in range(sides):
        k2 = (k + 1) % sides
        add_face([tip, tip_ring[k], tip_ring[k2]], material, Vector((0.0, 0.0, face)))


# ---- shared finish: lamps, bumpers, wheels, plan UV ----
end_half_front = max(0.02, smoothed[0] * TUB_NARROW)
end_half_rear = max(0.02, smoothed[stations_count - 1] * TUB_NARROW)


def mirror_profile(profile):
    """The same outline reflected across the car's centre line (x -> -x): the per-pixel part map finds a detail on
    whichever side the sprite art draws it, and a bonnet ornament, a vent or a lamp is a pair, not one off-centre
    piece."""
    out = []
    for entry in profile or []:
        if len(entry) < 3:
            continue
        out.append([entry[0], -float(entry[2]), -float(entry[1])])
    return out


def symmetrize_profile(profile):
    """The same outline pulled out to a symmetric width about the centre line, row by row."""
    out = []
    for entry in profile or []:
        if len(entry) < 3:
            continue
        m = max(abs(float(entry[1])), abs(float(entry[2])))
        out.append([entry[0], -m, m])
    return out


def add_contour_part_sym(profile, y_centre, height, material, half_override=None, half_scale=0.94, surface=None,
                         half_at_y=None, surface_x=None, half_fn=None):
    """add_contour_part with the decoration made symmetric: a one-sided outline is added together with its mirror
    image, and one that crosses the centre line is pulled out to a symmetric width row by row — the part map
    measures pixels on a sprite lit from one side, so even an outline that straddles the centre line comes out
    lopsided (the Box Car's roof walkway -0.0717..+0.0565, the Container's rear lamp at x -0.78 with |min| and
    |max| 0.036 apart) and built as measured it existed on one side only or wider on one side than the other
    (turn 424: the models must be mirror-symmetric from the bonnet to the bumper)."""
    xs = [float(v) for entry in (profile or []) if len(entry) >= 3 for v in (entry[1], entry[2])]
    if not xs:
        return
    if min(xs) >= 0.0 or max(xs) <= 0.0:
        add_contour_part(profile, y_centre, height, material, half_override=half_override, half_scale=half_scale,
                         surface=surface, half_at_y=half_at_y, surface_x=surface_x, half_fn=half_fn)
        add_contour_part(mirror_profile(profile), y_centre, height, material, half_override=half_override,
                         half_scale=half_scale, surface=surface, half_at_y=half_at_y, surface_x=surface_x,
                         half_fn=half_fn)
        return
    add_contour_part(symmetrize_profile(profile), y_centre, height, material, half_override=half_override,
                     half_scale=half_scale, surface=surface, half_at_y=half_at_y, surface_x=surface_x,
                     half_fn=half_fn)


# A measured "lamp" wider than this share of the body is not a lamp: the part map takes the sprite's brightest
# blob at an end, and on many cars that is the lit bumper bar or the glare the artist painted across the boot or
# the bonnet. Laid on the deck it read as a pale slab sticking out of the tail like a spoiler (the Minx's boot).
# Such an end falls back to the standard pair of corner lamps.
LAMP_MAX_WIDTH = 0.40
# The chrome rim round a lamp lens (turn 997, `lamp_bezel`): how far it flares past the lens's own radius. The
# callers cut it down where the grille slab or the nose's edge leaves less room.
LAMP_BEZEL = 1.24


def measured_lamp_like(rec):
    """Whether a measured lamp blob is lamp-shaped (small enough to be a lamp, not the sprite's bright band)."""
    return rec.get("w", 1.0) <= LAMP_MAX_WIDTH


def lamp_side_profile(rec):
    """Whether a measured lamp outline lies on one side of the car's centre line (its x column is all one sign):
    the art draws a lamp pair, so a one-sided blob is one lamp of the pair, a blob across the centre line is a band
    across the whole end."""
    xs = [float(v) for entry in (rec.get("profile") or []) if len(entry) >= 3 for v in (entry[1], entry[2])]
    return bool(xs) and (min(xs) >= 0.0 or max(xs) <= 0.0)


def measured_side_lamps(recs, limit=2):
    """The measured lamp blobs of one end, one per physical lamp: the art draws a pair symmetric about the centre
    line, and `add_contour_part_sym` mirrors a one-sided contour — so a blob whose mirror twin is also in the list
    is kept once, and up to `limit` lamps per side are built (the U-Jerk's two round lamps per side, not just the
    largest)."""
    out = []
    for rec in sorted(recs, key=lambda l: -l.get("area", 0)):
        x = float(rec.get("x", 0.0))
        if x > 0.06:
            continue
        z = float(rec.get("z", 0.0))
        if any(abs(x - float(k.get("x", 0.0))) <= 0.12 and abs(z - float(k.get("z", 0.0))) <= 0.08 for k in out):
            continue
        out.append(rec)
        if len(out) >= limit:
            break
    return out


def add_lamps(lamp_y, size_frac=0.16, rear_hook=None, front_hook=None, rear_plate_z=None,
              rear_plate_x_min=0.0, front_x_min=0.0, front_lamp_y=None, rear_lamp_y=None,
              grille_half=None, front_z=None, rear_z=None):
    """The lamps above the bumper bars: a headlamp pair on the nose plane and a tail pair on the tail plane, placed
    from the sprite's lamp pixels (`lamp_px`, `lamp_front`, `lamp_rear`) at `lamp_y` (the callers raise it above
    the bar's top edge).

    The sprite's measured lamp blobs (`parts.lamps`) are plan outlines — the top view draws a lens on the bonnet or
    the boot lid — and laid on the body's top they were pale slabs on the paint (the user, turn 506: "cars cannot
    have lights on the bonnet or boot, only above the bumpers"). A measured blob therefore only builds geometry
    where the end is an upright face: a one-box body's tail (`rear_plate_z`), a plate on the tail plane at the
    measured x span. Everywhere else the lamp is the dome pair below, on the end plane, never on the top."""
    if skipped("lamps"):
        return
    measured_lamps = [l for l in (PART_INFO.get("lamps") or []) if measured_lamp_like(l)]
    rear_parts = measured_side_lamps([l for l in measured_lamps if not l.get("front")], 2)
    if rear_plate_z is not None:
        # On a tail that is an upright face (a one-box body) the measured blobs are built as plates: a blob that
        # crosses the centre line is the sprite's lit band across the whole tail, while the lamps themselves are the
        # one-sided blobs. Where the art draws those, the band is the boiler's / the tail's own lit area and is left
        # out — built beside the lamps it was clamped to one side of the coupler and sat on the outer lamp
        # (duplicated face and a lopsided tail on the Train, turn 521).
        rear_side = [l for l in measured_lamps if not l.get("front") and lamp_side_profile(l)]
        if rear_side:
            rear_parts = measured_side_lamps(rear_side, 2)
    lamp_h = max(0.022, width * 0.05)

    def measured_lamp(rec, material, half_override):
        profile = rec.get("profile") or []
        if rear_plate_z is not None and material == LAMP_REAR:
            # A one-box tail is an upright face, not a deck: a contour laid in the sprite's plan is a flat slab
            # that runs from the middle of the body out past the tail, through the tail cap, the door pieces and
            # the interior's end wall (car_lamp_rear/car_trim on the vans, turn 444). Stand the lamp as a plate on
            # the tail plane at the measured x span instead.
            xs = [float(v) for entry in profile if len(entry) >= 3 for v in (entry[1], entry[2])]
            if not xs:
                return False
            spans = [(min(xs), max(xs))]
            if min(xs) >= 0.0 or max(xs) <= 0.0:
                spans.append((-max(xs), -min(xs)))
            else:
                # A blob across the centre line is symmetric about it (the models are mirror-symmetric from the
                # bumper to the bumper): its wider side is both sides'.
                m = max(abs(min(xs)), abs(max(xs)))
                spans = [(-m, m)]
            ph = max(0.030, lamp_h * 1.6)
            built = 0
            for a, b in spans:
                x0 = clamp(a, -1.0, 1.0) * half_override
                x1 = clamp(b, -1.0, 1.0) * half_override
                if x1 < x0:
                    x0, x1 = x1, x0
                if rear_plate_x_min > 0.0:
                    # The train's coupler stub stands on the tail's centre line: a lamp span that reaches the stub
                    # is cut clear of it, and one that fits nowhere beside it (a narrow band round the centre) is
                    # left out instead of being pushed onto one side.
                    if x0 < -rear_plate_x_min and x1 > rear_plate_x_min:
                        pieces = [(x0, -rear_plate_x_min), (rear_plate_x_min, x1)]
                    elif -rear_plate_x_min < x0 and x1 < rear_plate_x_min:
                        pieces = []
                    else:
                        pieces = [(x0, x1)]
                else:
                    pieces = [(x0, x1)]
                for sx0, sx1 in pieces:
                    bw = max(0.014, sx1 - sx0)
                    cx = (sx0 + sx1) * 0.5
                    if rear_plate_x_min > 0.0 and abs(cx) - bw * 0.5 < rear_plate_x_min:
                        cx = math.copysign(rear_plate_x_min + bw * 0.5, cx if cx != 0.0 else 1.0)
                    box((cx, lamp_y, rear_plate_z + 0.0005 + 0.005), (bw, ph, 0.010), LAMP_REAR)
                    built += 1
            return built > 0
        return False

    front_done = False
    if front_hook is not None:
        front_hook()
        front_done = True
    rear_done = False
    if rear_hook is not None:
        rear_hook()
        rear_done = True
    for rec in ([] if rear_hook is not None else rear_parts):
        if measured_lamp(rec, LAMP_REAR, end_half_rear * 0.95):
            rear_done = True
    lamp_px = spec.get("lamp_px", [])

    def lamp_pair(lamps):
        """[(x distance from the centre line, width)] for a fallback lamp pair: the sprite measures the two lamps
        of one end off the lit art, so their distances differ by a couple of columns (the SWAT Van's front pixels
        sit at +12 and -14, the Karma Bus's at 7 px apart) and the model's lamps were not a mirror pair — they are
        placed at the mean of their distances now; a single lamp is mirrored to its own pair (turn 424)."""
        pos = [l for l in lamps if l[0] >= 0.0]
        neg = [l for l in lamps if l[0] < 0.0]
        if len(pos) == 1 and len(neg) == 1:
            distance = (abs(pos[0][0]) + abs(neg[0][0])) * 0.5
            w = max(pos[0][1], neg[0][1])
            return [(-distance, w), (distance, w)]
        out = []
        for x, w in lamps:
            out.append((x, w))
            out.append((-x, w))
        return out

    if not front_done:
        fy = lamp_y if front_lamp_y is None else front_lamp_y
        fz = -(length * 0.5) if front_z is None else front_z
        front_lamps = [entry for entry in lamp_px if entry[0]]
        # The generic grille slab in front of the nose (add_front_grille: min(width*0.34, half_nose*1.30) wide, or
        # the three-box box at width*0.30): a fallback dome closer to the centre line than that ran through the
        # grille (car_lamp/car_trim on the Pacifier and the Fire Truck, turn 440). A builder whose nose carries
        # something wider or narrower passes its own half (`grille_half`): the three-box slab, the Zaton grille and
        # its bumper guards on a fastback, the tractor's tall chrome grille.
        if grille_half is None:
            grille_half = max(min(width * 0.34, end_half_front * 1.30) * 0.5, width * 0.15)

        def clear_of_grille(cx, w, limit):
            need = grille_half + w * 0.5 + 0.004
            if abs(cx) < need:
                cx = math.copysign(min(need, limit), cx if cx != 0.0 else 1.0)
            return cx


        # A lamp is a box on a rounded corner: what is on the sprite's corner pixel sits at the widest part of the
        # nose, where the body has already started to round off. The lamp is placed and sized so that its outer end
        # stays inside the flank it is bolted to, or it reads as a light floating beside the car.
        if front_lamps:
            # 0.86 of the half width: at 0.72 the front dome of a cab-over with a wide generic grille (the Fire
            # Truck: a 0.21 m slab) could not be pushed clear of the grille and was clamped straight back into it
            # (car_lamp/car_trim, turn 442).
            outer = max(0.02, end_half_front * 0.86)
            w = max(0.03, min(end_half_front * 0.40, width * size_frac))
            # A nose too narrow for the full dome beside the grille: the lens is cut to the room that is there
            # (grille_half + w/2 + the 4 mm margin has to stay inside `outer`, or the lens crossed the slab —
            # car_lamp/car_trim on the Panto and the Furore GT, turn 506).
            w = max(0.022, min(w, outer - grille_half - 0.005))
            span_x = max(0.02, outer - w * 0.5)
            for cx, _w in lamp_pair([(px / PIXELS_PER_CELL, w) for _found, px, _py in front_lamps]):
                # The dome's base ring sits on the end plane: 4 mm behind it the ring and its sides cut the cap.
                cx = clear_of_grille(cx, w, span_x)
                if front_x_min > 0.0 and abs(cx) - w * 0.5 < front_x_min:
                    # The train's coupler stub stands on the nose's centre line: the dome sits outboard of it, as
                    # the tail lamp does at the back (car_lamp/car_trim, turn 457).
                    cx = math.copysign(front_x_min + w * 0.5, cx if cx != 0.0 else 1.0)
                cx = clamp(cx, -span_x, span_x)
                if front_x_min > 0.0 and abs(cx) - w * 0.5 < front_x_min - 1e-6:
                    # No room between the coupler stub and the edge the dome is clamped inside (the dense outline
                    # of a train's nose is its narrow end row): skipped rather than laid through the stub.
                    continue
                _bz = lamp_bezel_flare(w, abs(cx) - w * 0.5 - grille_half - 0.0012,
                                       end_half_front * 0.94 - (abs(cx) + w * 0.5))
                lamp_dome((cx, fy, fz), w, lamp_h, 0.024, LAMP, face=-1.0, sides=12 if _bz else 8, bezel=_bz)
        else:
            lamps = [(-width * 0.5 + item["x"] * cell_x,
                      max(0.02, min(end_half_front * 0.60, item["w"] * cell_x)))
                     for item in [b for b in spec.get("lamp_front", []) if b["w"] * cell_x <= width * LAMP_MAX_WIDTH][:2]]
            for cx, w in lamp_pair(lamps):
                reach = end_half_front * 0.80 - w * 0.5
                if front_x_min > 0.0:
                    # The train's coupler stub stands on the nose's centre line and its nose is narrow (0.15 m of
                    # half width): the dome is cut to fit between the stub and the nose's edge.
                    w = min(w, max(0.02, end_half_front * 0.95 - front_x_min))
                    reach = max(0.02, end_half_front * 0.95 - w * 0.5)
                cx = clear_of_grille(cx, w, reach)
                if front_x_min > 0.0 and abs(cx) - w * 0.5 < front_x_min:
                    cx = math.copysign(front_x_min + w * 0.5, cx if cx != 0.0 else 1.0)
                cx = clamp(cx, -reach, reach)
                if front_x_min > 0.0 and abs(cx) - w * 0.5 < front_x_min - 1e-6:
                    continue
                _bz = lamp_bezel_flare(w, abs(cx) - w * 0.5 - grille_half - 0.0012,
                                       end_half_front * 0.94 - (abs(cx) + w * 0.5))
                lamp_dome((cx, fy, fz), w, lamp_h, 0.020, LAMP, face=-1.0, sides=12 if _bz else 8, bezel=_bz)
    if not rear_done:
        # A tall measured rear bar (the Wreck 4's stands 10 cm high) reaches the fallback dome's own height, so the
        # caller may set the dome's centre above the bar (build_cabbox passes `rear_lamp_y`).
        ry = lamp_y if rear_lamp_y is None else rear_lamp_y
        rz = length * 0.5 if rear_z is None else rear_z
        rear_lamps = [b for b in spec.get("lamp_rear", []) if b["w"] * cell_x <= width * LAMP_MAX_WIDTH][:2]
        plate_half = min(width * 0.24, 0.11) * 0.5 + 0.004
        pairs = []
        for cx, w in lamp_pair(
                [(-width * 0.5 + item["x"] * cell_x, max(0.02, min(end_half_rear * 0.70, item["w"] * cell_x)))
                 for item in rear_lamps]) if rear_lamps else []:
            pairs.append((clamp(cx, -(end_half_rear * 0.85 - w * 0.5), end_half_rear * 0.85 - w * 0.5), w))
        if rear_plate_x_min > 0.0:
            # The train's coupler stub stands on the tail's centre line: the fallback dome pair sits outboard of it
            # (a dome at the centre ran through the stub — car_lamp_rear/car_trim on the Train FB, turn 521).
            fixed = []
            for cx, w in pairs:
                w = min(w, max(0.02, end_half_rear * 0.85 - rear_plate_x_min))
                if abs(cx) - w * 0.5 < rear_plate_x_min:
                    cx = math.copysign(rear_plate_x_min + w * 0.5, cx if cx != 0.0 else 1.0)
                fixed.append((clamp(cx, -(end_half_rear * 0.85 - w * 0.5), end_half_rear * 0.85 - w * 0.5), w))
            pairs = fixed
        # The fallback domes stand at the tail centre where the sprite's blobs sit, but the number plate is there
        # too: a measured blob near the centre line (the Meteor's is at -0.005 of a 0.5 m body, mirrored to ±0.045
        # at 0.094 wide) put both domes over the plate and through each other (car_lamp/car_lamp_rear, turn 440).
        # In that case the ordinary corner pair is used instead.
        clear = all(abs(cx) - w * 0.5 > plate_half for cx, w in pairs) and \
            all(abs(cx - cx2) > (w + w2) * 0.5 + 0.002 for i, (cx, w) in enumerate(pairs)
                for cx2, w2 in pairs[i + 1:])
        if pairs and clear:
            for cx, w in pairs:
                if rear_plate_x_min > 0.0 and abs(cx) - w * 0.5 < rear_plate_x_min - 1e-6:
                    continue
                _bz = lamp_bezel_flare(w, abs(cx) - w * 0.5 - plate_half - 0.0012,
                                  end_half_rear * 0.94 - (abs(cx) + w * 0.5))
                lamp_dome((cx, ry, rz), w, lamp_h, 0.020, LAMP_REAR, face=1.0, sides=12 if _bz else 8, bezel=_bz)
        else:
            for side in (-1.0, 1.0):
                if (rear_plate_x_min > 0.0
                        and abs(side * end_half_rear * 0.62) - end_half_rear * 0.18 < rear_plate_x_min - 1e-6):
                    continue
                _w = end_half_rear * 0.36
                _bz = lamp_bezel_flare(_w,
                                  abs(side * end_half_rear * 0.62) - _w * 0.5 - plate_half - 0.0012,
                                  end_half_rear * 0.97 - (abs(side * end_half_rear * 0.62) + _w * 0.5))
                lamp_dome((side * end_half_rear * 0.62, ry, rz),
                          _w, lamp_h * 0.9, 0.018, LAMP_REAR, face=1.0, sides=12 if _bz else 8, bezel=_bz)


# Body kinds whose bumper bars never carry the chrome overriders (a van's, a truck's or a tank's bar stays plain).
PLAIN_BAR_KINDS = ("van", "bus", "truck", "train", "tank", "trailer", "tractor", "apc", "buggy", "wreck", "tow",
                   "pickup")


def bumper_guard_at(half, bar_h, material):
    """(x, radius) of the chrome overrider on a front bar, or None when that bar carries none: shared by the
    guard geometry and by the nose grille slab, which has to stay between the two guards."""
    if material != CHROME or kind in PLAIN_BAR_KINDS:
        return None
    return (half * 0.46, max(0.008, min(0.010, bar_h * 0.22)))


def add_front_bumper_details(half, y, bar_h, z_sign, material, extra_gaps=()):
    """What a front bumper bar carries that a top-down sprite never draws: a dark rub strip down its middle, two
    guards (overriders) standing on a classic car's chrome bar, and an indicator at each outer end. Everything sits
    inside the bar's own outer face (the bar's front is what the model's bounding box already reaches), so the
    sprite's plan projection is not squeezed onto a longer box."""
    # The bar is the D-section curved_bumper lays: its back on the body's end plane, its bulge outwards. Every piece
    # on it sits on the bulge's own face for its height (the old ellipse centre stood `0.34 * depth` behind the end).
    bulge = 0.028 * 0.62
    half, sweep = bumper_geometry(z_sign, max(0.025, half), y, bar_h, 0.028, 0.0)

    def z_at(x, proud=0.0, dy=0.0):
        out = math.sqrt(max(0.0, 1.0 - min(1.0, abs(dy) / max(1e-4, bar_h * 0.5)) ** 2))
        s = clamp(x / max(0.025, half), -1.0, 1.0)
        return (z_sign * (length * 0.5 + bulge * out + proud) - z_sign * sweep * (abs(s) ** 2.2))

    # The rubber strip: thin, dark, running most of the bar's length, following the sweep in segments. It lies on
    # the bar's face (4 mm proud at the most) and leaves a gap where an overrider stands.
    strip_w = max(0.03, half * 1.62)
    strip_h = max(0.008, bar_h * 0.26)
    segs = 6
    # Guards: two chrome overriders on a passenger car's chrome bar. A van's, a truck's or a tank's bar stays plain.
    guard = bumper_guard_at(half, bar_h, material)
    guarded = guard is not None
    guard_r = guard[1] if guarded else 0.0
    # A strip segment that reaches into an overrider's footprint is cut at the guard's edge instead of dropped
    # whole: the centre test kept the 6 cm segment whose inner end ran into the guard (bumper/chrome, turn 416).
    gaps = list(extra_gaps)
    if guarded:
        for side in (-1.0, 1.0):
            gc = side * guard[0]
            gaps.append((gc - guard_r - 0.004, gc + guard_r + 0.004))
    for k in range(segs):
        xa = -strip_w * 0.5 + strip_w * k / float(segs)
        xb = xa + strip_w / float(segs)
        pieces = [(xa, xb)]
        for g0, g1 in gaps:
            nxt = []
            for p0, p1 in pieces:
                if p1 <= g0 or p0 >= g1:
                    nxt.append((p0, p1))
                    continue
                if p0 < g0:
                    nxt.append((p0, g0))
                if p1 > g1:
                    nxt.append((g1, p1))
            pieces = nxt
        for p0, p1 in pieces:
            if p1 - p0 < 0.006:
                continue
            xm = (p0 + p1) * 0.5
            # Segments meet edge to edge: the old +0.6 mm made each pair overlap, the two fronts in one plane
            # (a 0.6 mm x 12 mm z-fighting sliver on every bumper, turn 522).
            box((xm, y, z_at(xm, 0.0034, 0.0)), (p1 - p0, strip_h, 0.006), BUMPER)
    if guarded:
        hb = max(1e-4, bar_h * 0.5)
        for side in (-1.0, 1.0):
            gx = side * guard[0]
            sx = clamp(gx / max(0.025, half), -1.0, 1.0)
            # The guard rests on the bar's own D-section face: its axis follows the ellipse at height dy (offset by
            # its radius + the pane clearance along the outward normal) and carries on upright on the bar's top
            # face above it. A straight tube from the bulge's bottom to the bar's top line at the end plane cut
            # through the bar and the rubber strip at every joint (bumper/chrome, turn 416).
            chain = []
            gout = guard_r + 0.0016
            for k in range(5):
                # The face part stops below the bar's top edge: past f = 1 the clamp threw the chain onto the
                # end plane and the ring cut the nose (chrome/trim on the Spritzer, turn 416).
                dy = lerp(-bar_h * 0.32, bar_h * 0.42, k / 4.0)
                f = clamp(dy / hb, -1.0, 1.0)
                out = math.sqrt(max(0.0, 1.0 - f * f))
                pz = z_sign * (length * 0.5 + bulge * out) - z_sign * sweep * (abs(sx) ** 2.2)
                nz, ny = z_sign * out / bulge, f / hb
                ln = math.hypot(nz, ny) or 1.0
                chain.append((gx, y + dy + (ny / ln) * gout, pz + (nz / ln) * gout))
            # The upright leg stands on the bar's top face; its axis is one guard radius plus the clearance in front
            # of the end plane, so the upper ring clears the nose instead of reaching guard_r into the bodywork
            # (a ring centred on the end plane cut the paint, turn 416).
            zu = z_sign * (length * 0.5 + gout) - z_sign * sweep * (abs(sx) ** 2.2)
            for k in range(3):
                chain.append((gx, y + bar_h * 0.5 + gout + bar_h * 0.45 * k / 2.0, zu))
            poly_tube(chain, guard_r, CHROME, sides=6, radius_end=guard_r * 0.55, side=(1.0, 0.0, 0.0))
    # Indicators at the outer ends of the bar. The dome's base ring stands in front of the rubber strip's own face
    # (z_at at dy=0 plus the strip's 6.4 mm) and its outline stays inside the bar's height: centred at 0.62 of the
    # bar's height its top stood through the bar's top face and the base ring cut the strip (bumper/lamp on the
    # Wreck 9, turn 457).
    ind_w = max(0.012, min(half * 0.15, 0.045))
    ind_h = min(ind_w * 0.60, max(0.010, bar_h * 0.86))
    for side in (-1.0, 1.0):
        ix = side * half * 0.80
        lamp_dome((ix, y + (bar_h - ind_h) * 0.22, z_at(ix, 0.0072, 0.0)), ind_w, ind_h, 0.006, LAMP, face=z_sign)


def bar_top(bars, z_sign):
    """The top edge of the bumper bar at one end from `add_simple_bumpers`' {z_sign: (bar_y, bar_h)} (0 if none)."""
    by, bh = (bars or {}).get(z_sign, (0.0, 0.0))
    return by + bh * 0.5


def add_simple_bumpers(car_height, bar_frac=0.14):
    """Returns {z_sign: (bar_y, bar_h)} so the plate, couplers, exhausts and other end pieces can clear the bar
    instead of standing through it."""
    measured = PART_INFO.get("bumpers") or {}
    bars = {}
    for station, z_sign, name in ((0, -1.0, "front"), (stations_count - 1, 1.0, "rear")):
        half = max(0.02, smoothed[station] * TUB_NARROW * 0.99)
        rec = measured.get(name) or {}
        if rec.get("present") and rec.get("width", 0.0) > 0.2:
            half = min(half, max(0.025, rec["width"] * width * 0.5))
        bar_h = max(0.03, (car_height - base) * 0.14)
        if rec.get("height"):
            bar_h = clamp(rec["height"] * length, 0.028, max(0.036, (car_height - base) * 0.24))
        material = bumper_finish(rec)
        bar_y = base + (car_height - base) * bar_frac
        curved_bumper(z_sign, half, bar_y, bar_h, 0.028, material)
        bars[z_sign] = (bar_y, bar_h)
        dagmar_gaps = []
        if style == "medicar" and z_sign < 0.0:
            dgr = max(0.010, min(0.018, bar_h * 0.30))
            for side in (-1.0, 1.0):
                dagmar_gaps.append((side * half * 0.34 - dgr - 0.004, side * half * 0.34 + dgr + 0.004))
        if z_sign < 0.0:
            add_front_bumper_details(half, bar_y, bar_h, z_sign, material, extra_gaps=dagmar_gaps)
        if style == "medicar":
            # The bumper guards ("dagmars") the concept sheet puts on the ambulance's front bar: two chrome
            # bullets sticking out of the bar's face, one per side of the plate. Standing upright on the bar's
            # shoulder their feet cut the cab front when the bar's top edge coincides with the end plane
            # (chrome/paint) and, on this van's tall measured bar, the fat post cut the bar's own top face
            # (bumper/chrome, turn 416) — a forward bullet on the bulge touches nothing.
            gr = max(0.010, min(0.018, bar_h * 0.30))
            for side in (-1.0, 1.0):
                gx = side * half * 0.34
                gz = z_sign * (length * 0.5 + 0.028 * 0.62 + 0.0008)
                gy = bar_y + bar_h * 0.10
                tube((gx, gy, gz), (gx, gy, gz + z_sign * gr * 1.7), gr, CHROME, sides=8,
                     radius_end=gr * 0.5)
    return bars


# Turn 564: how far (cells) a measured contour's row may sit off the straight line between the rows kept around it
# before it is kept itself — a quarter of a sprite pixel (0.0078 cells), so the outline is the one the art drew and
# the rows that only repeat a straight run are dropped (every row of a part costs four quads, 8 triangles).
CONTOUR_TOL = 0.0020


def simplify_contour_rows(rows):
    """Ramer-Douglas-Peucker over a contour's rows: a row goes when both its span edges lie within CONTOUR_TOL of the
    line between the rows kept either side of it (the shape — a rounded lamp, a vent, a badge — stays)."""
    if len(rows) <= 2:
        return list(rows)
    a, b = rows[0], rows[-1]
    dz = b[0] - a[0]
    worst, idx = -1.0, -1
    for i in range(1, len(rows) - 1):
        z, x0, x1 = rows[i]
        t = (z - a[0]) / dz if abs(dz) > 1e-12 else 0.0
        d = max(abs(x0 - (a[1] + (b[1] - a[1]) * t)), abs(x1 - (a[2] + (b[2] - a[2]) * t)))
        if d > worst:
            worst, idx = d, i
    if worst <= CONTOUR_TOL:
        return [a, b]
    return simplify_contour_rows(rows[:idx + 1])[:-1] + simplify_contour_rows(rows[idx:])


def contour_rows(profile, half_override=None, half_scale=0.94, half_fn=None):
    """The [z, x0, x1] rows a measured outline becomes in the model's own coordinates: a profile row's z fraction
    along the body and its two x spans scaled to the half width there. `half_fn(z)` replaces the plan half width
    on a body narrower than the sprite outline (the 1940s hull)."""
    rows_out = []
    for entry in profile or []:
        if len(entry) < 3:
            continue
        zf, xl, xr = float(entry[0]), float(entry[1]), float(entry[2])
        z = -length * 0.5 + clamp(zf, 0.0, 1.0) * length
        if half_override is not None:
            half = half_override
        elif half_fn is not None:
            half = max(0.018, half_fn(z) * half_scale)
        else:
            half = max(0.018, half_width_at(z) * TUB_NARROW * half_scale)
        x0 = clamp(xl, -1.0, 1.0) * half
        x1 = clamp(xr, -1.0, 1.0) * half
        if x1 < x0:
            x0, x1 = x1, x0
        if x1 - x0 < 0.004:
            mid = (x0 + x1) * 0.5
            x0, x1 = mid - 0.002, mid + 0.002
        rows_out.append((z, x0, x1))
    rows_out.sort(key=lambda row: row[0])
    return simplify_contour_rows(rows_out)


def densify_rows(rows, zs):
    """`rows` [(z, x0, x1), ...] with a row interpolated at each z in `zs` between the outline's own rows. A part
    resting on a surface that bends along z (the bullnose bonnet, a tail deck) needs its rows on the body's own
    loft stations, or the straight chord between two outline rows cuts through the lid."""
    rows = sorted(rows, key=lambda row: row[0])
    if len(rows) < 2:
        return rows
    lo, hi = rows[0][0], rows[-1][0]
    out = list(rows)
    for z in sorted(set(zs)):
        if not (lo + 1e-4 < z < hi - 1e-4) or any(abs(z - r[0]) < 1e-4 for r in rows):
            continue
        for a, b in zip(rows, rows[1:]):
            if a[0] < z < b[0]:
                t = (z - a[0]) / max(1e-9, b[0] - a[0])
                out.append((z, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t))
                break
    return sorted(out, key=lambda row: row[0])


def add_contour_part(profile, y_centre, height, material, half_override=None, half_scale=0.94, surface=None,
                     half_at_y=None, surface_x=None, half_fn=None):
    """A thin solid whose outline follows the sprite's own per-row pixel spans.

    `profile` holds [z_fraction, x_left, x_right] rows measured by tools/carparts.py (x is normalised to the body's
    half width on that row). Every row becomes a top and bottom corner pair, so a vent, lamp or ornament keeps the
    tapered / rounded / notched shape the art draws instead of becoming a rectangle.

    `surface`, when given, is a function z -> y of the body's own top at that z: every row then rests on it (a quarter
    of the part's height sunk in) instead of on one flat `y_centre`. A dome-shaped body curves away from any level the
    sprite's plan can name, so a bonnet ornament placed on a flat level hung over the bonnet it was meant to lie on.
    `half_at_y(z, y)` is the body's own half width at that height: a dome's crown is much narrower than its plan
    outline (top_scale of it), so a part measured in the plan — a rear louvre panel, a bonnet ornament — has its
    outline clamped to what the body is wide where it sits, instead of sticking out over the flanks like a wing.
    """
    rows_out = contour_rows(profile, half_override, half_scale, half_fn=half_fn)
    if len(rows_out) < 2:
        return
    rows_out.sort(key=lambda row: row[0])
    if surface_x is not None and BODY.deck_zs:
        rows_out = densify_rows(rows_out, BODY.deck_zs)
    y_bot = y_centre - height * 0.5
    y_top = y_centre + height * 0.5
    ring = []
    for z, x0, x1 in rows_out:
        if surface_x is not None:
            # A lid that is not one crowned sheet (the narrow bonnet core of the 1940s front): each corner of the
            # row rests on the body's own top at its own x.
            bot0 = surface_x(x0, z) + 0.0045
            bot1 = surface_x(x1, z) + 0.0045
            row_bot, row_top = bot0, bot1
        elif surface is not None:
            # Rest on the lid instead of sinking a quarter of the height into it: the sunk bottom put the part's
            # sides through the lid faces (the lamp/paint crossing class of the turn 391 audit, turn 397).
            row_bot = surface(z) + 0.0004
            row_top = row_bot + height
        else:
            row_bot, row_top = y_bot, y_top
        if half_at_y is not None:
            allowed = half_at_y(z, row_bot)
            x0 = max(-allowed, min(allowed, x0))
            x1 = max(-allowed, min(allowed, x1))
            if x1 - x0 < 0.004:
                mid = (x0 + x1) * 0.5
                x0, x1 = mid - 0.002, mid + 0.002
        if surface_x is not None:
            ring.append((V((x0, bot0 + height, z)), V((x1, bot1 + height, z)), V((x1, bot1, z)), V((x0, bot0, z))))
        else:
            ring.append((V((x0, row_top, z)), V((x1, row_top, z)), V((x1, row_bot, z)), V((x0, row_bot, z))))
    for i in range(len(ring) - 1):
        a, b = ring[i], ring[i + 1]
        add_face([a[0], a[1], b[1], b[0]], material, Vector((0, 1, 0)), smooth=False)
        add_face([a[3], b[3], b[2], a[2]], material, Vector((0, -1, 0)), smooth=False)
        add_face([a[0], b[0], b[3], a[3]], material, Vector((-1, 0, 0)), smooth=False)
        add_face([a[1], a[2], b[2], b[1]], material, Vector((1, 0, 0)), smooth=False)
    add_face([ring[0][0], ring[0][3], ring[0][2], ring[0][1]], material, Vector((0, 0, -1)), smooth=False)
    add_face([ring[-1][0], ring[-1][1], ring[-1][2], ring[-1][3]], material, Vector((0, 0, 1)), smooth=False)


def add_deck_plate(rows, top_at, material, raise_top=0.016, columns=4):
    """A measured outline lain on a crowned lid as a solid standing `raise_top` proud of it: every row of the
    outline is sampled across its own width and each sample rests on the lid's mesh height at (x, z). A flat row
    would hang over the crown's edges (the lid sags TUB_CROWN of the body height towards them), so a wide bonnet
    part — the Meteor's chrome engine cover — is a grid that follows the lid instead of a plate over it."""
    if skipped("deck"):
        return
    rows = [row for row in rows if len(row) >= 3]
    if len(rows) < 2:
        return
    rows.sort(key=lambda row: row[0])
    if BODY.deck_zs:
        rows = densify_rows(rows, BODY.deck_zs)
    lift = 0.0020
    top = raise_top + lift
    grid = []
    for z, x0, x1 in rows:
        line = []
        for i in range(columns + 1):
            x = x0 + (x1 - x0) * i / float(columns)
            line.append((x, top_at(x, z), z))
        grid.append(line)
    for i in range(len(grid) - 1):
        a, b = grid[i], grid[i + 1]
        for k in range(columns):
            quad((a[k][0], a[k][1] + top, a[k][2]), (a[k + 1][0], a[k + 1][1] + top, a[k + 1][2]),
                 (b[k + 1][0], b[k + 1][1] + top, b[k + 1][2]), (b[k][0], b[k][1] + top, b[k][2]),
                 material, (0.0, 1.0, 0.0))
        for k, outward in ((0, -1.0), (columns, 1.0)):
            quad((a[k][0], a[k][1] + lift, a[k][2]), (a[k][0], a[k][1] + top, a[k][2]),
                 (b[k][0], b[k][1] + top, b[k][2]), (b[k][0], b[k][1] + lift, b[k][2]),
                 material, (outward, 0.0, 0.0))
    for line, outward in ((grid[0], -1.0), (grid[-1], 1.0)):
        for k in range(columns):
            quad((line[k][0], line[k][1] + lift, line[k][2]),
                 (line[k + 1][0], line[k + 1][1] + lift, line[k + 1][2]),
                 (line[k + 1][0], line[k + 1][1] + top, line[k + 1][2]),
                 (line[k][0], line[k][1] + top, line[k][2]), material, (0.0, 0.0, outward))


def add_roof_pad(cx, cz, half_x, half_z, height, material, roof_y, columns=10, z_rows=None):
    """A small plinth standing flush on a crowned roof (the medicar's beacons, siren and rail feet): the underside
    is sampled across its own width on the roof's height, so a flat bottom neither dips into the paint at the
    inboard edge nor hangs over it at the outboard one (the crown folds at the centre line, so a pad over it needs
    a column there). The top is level — the highest point under the pad plus `height` — so a lamp set on it keeps a
    level foot; returns the top's height.

    `z_rows` are the roof's own station z values: a pad long enough to span a station (the Cop Car's lightbar) is
    sampled at them too, because a pad sampled at its two ends alone spans the roof's arc as one chord and the
    paint came up through its underside (car_paint/car_trim, turn 803)."""
    xs = [cx - half_x + 2.0 * half_x * k / float(columns) for k in range(columns + 1)]
    z0, z1 = cz - half_z, cz + half_z
    zs = [z0] + sorted(z for z in (z_rows or ()) if z0 + 1e-4 < z < z1 - 1e-4) + [z1]
    # The underside stands a hair under the roof as well as on it: a crowned roof is a dome of several chords
    # (turn 831) and the pad's own chords between the sampled columns are straight, so the roof rose through the
    # pad's underside between them (the Cop Car's lightbar: car_paint/car_trim).
    # The underside stands a hair *above* the roof: the crowned roof is a dome of several chords (turn 831) and the
    # pad's own chords between its sampled columns are straight, so a pad resting exactly on the sample heights let
    # the dome rise through its underside between them (and, sunk under the roof, let its side faces cut it) — the
    # Cop Car's lightbar and the APC's hatches were the first two.
    under = [[(x, roof_y(x, z) + 0.0008, z) for x in xs] for z in zs]
    ytop = max(p[1] for row in under for p in row) + height
    quad((xs[0], ytop, z0), (xs[-1], ytop, z0), (xs[-1], ytop, z1), (xs[0], ytop, z1), material, (0.0, 1.0, 0.0))
    for i in range(len(zs) - 1):
        a, b = under[i], under[i + 1]
        for k in range(columns):
            quad(a[k], a[k + 1], b[k + 1], b[k], material, (0.0, -1.0, 0.0))
            if i == 0:
                quad(a[k], a[k + 1], (xs[k + 1], ytop, zs[0]), (xs[k], ytop, zs[0]), material, (0.0, 0.0, -1.0))
            if i == len(zs) - 2:
                quad(b[k], b[k + 1], (xs[k + 1], ytop, zs[-1]), (xs[k], ytop, zs[-1]), material, (0.0, 0.0, 1.0))
    for i in range(len(zs) - 1):
        a, b = under[i], under[i + 1]
        quad(a[0], b[0], (xs[0], ytop, zs[i + 1]), (xs[0], ytop, zs[i]), material, (-1.0, 0.0, 0.0))
        quad(a[-1], b[-1], (xs[-1], ytop, zs[i + 1]), (xs[-1], ytop, zs[i]), material, (1.0, 0.0, 0.0))
    return ytop


def add_roof_pod(cx, cz, half_x, half_z, y_base, height, material):
    """An emergency lamp pod: four rings shrinking towards the top and a flat cap (the fire engine's cab pods, the
    Cop Car's lightbar lenses). A box with vertical sides read as a brick standing on the roof."""
    rings = []
    for t, k in ((0.0, 1.0), (0.46, 0.95), (0.78, 0.82), (1.0, 0.56)):
        y = y_base + height * t
        rings.append([(cx + sx * half_x * k, y, cz + sz * half_z * k)
                      for sx, sz in ((-1.0, -1.0), (1.0, -1.0), (1.0, 1.0), (-1.0, 1.0))])
    for a, b in zip(rings, rings[1:]):
        for i in range(4):
            j = (i + 1) % 4
            out = ((a[i][0] + a[j][0]) * 0.5 - cx, 0.6, (a[i][2] + a[j][2]) * 0.5 - cz)
            quad(a[i], a[j], b[j], b[i], material, out)
    quad(rings[-1][0], rings[-1][1], rings[-1][2], rings[-1][3], material, (0.0, 1.0, 0.0))


def add_roof_lobe(cx, half, height, z0, z1, y_base, material, rows=13, top_scale=0.72, floor=0.20):
    """A rounded ridge running along a flat lid (the refuse body's three lobes, turn 811): a loft of rounded
    sections standing on the lid at `y_base` — its bottom a hair inside the lid so no gap shows — whose ends round
    off in plan and in height (an ellipse: k = sqrt(1 - (2t-1)^2)), painted with the sprite's own plan art so the
    drawing's bright lane lands on the lobe."""
    st = []
    for i in range(rows):
        tq = i / float(rows - 1)
        k = math.sqrt(max(0.0, 1.0 - (2.0 * tq - 1.0) ** 2))
        k = max(floor, k)
        st.append((lerp(z0, z1, tq), half * k, y_base - 0.004, y_base + height * k, top_scale))

    def sec(h, y0, y1, ts):
        return rounded_section(h, y0, y1, min(h * 0.49, (y1 - y0) * 0.49), ts, arc=6, barrel=False)

    with forced_plan_uv():
        loft_dome(st, lambda *_: material, section_of=sec, offset_x=cx, cap_material=material)


def wing_edges(half, x_edge_frac):
    """A bonnet wing's two x landmarks of one ring: the catwalk valley (`x_edge` — the bonnet's own edge, the
    lid_edge `wing_top_section` sets) and the fender crest `x_crest`, both in the section's own x. The geometry
    (`wing_top_section`) and the paint (`bake_plan_uv`: outboard of the valley the section's top is the fender and
    wears the side's lacquer, inboard the bonnet and its valley wall the roof's) read them from here."""
    x_edge = clamp(half * float(x_edge_frac), 0.16 * half, 0.80 * half)
    return x_edge, lerp(x_edge, half * 0.96, 0.62)


def wing_top_section(base, half, y_bot, y_top, ts, k, x_edge_frac, crest, crown=TUB_CROWN):
    """`rounded_section`'s ring with its top sculpted into a 1940s/50s front: a domed bonnet, a catwalk valley either
    side and the front fenders' rounded crest *below* the bonnet (turn 821 made the wing, turn 831 turned the anatomy
    the right way up — the old profile put the crest `crest` above the bonnet's lid edge, so the bonnet read as a
    trough between two ridges instead of the tall alligator hood between lower fenders).

    `base` is the plain section; the points of its upper run (those above the barrel's shoulder) are re-spaced over
    the profile and blended in by `k` (0 leaves the ring untouched): the outer fender wall, the fender crest `crest`
    *below* the bonnet's centre line, the inner wall down to the valley at `x_edge_frac` of the half width (a
    fraction or a callable of z — the bonnet narrows towards the nose), then the hood's own cheek and dome back to
    the centre (`y_top`) with a level tangent there. Point count and order are the base's, so the loft stitches the
    rings together; `lid_edge` becomes the valley point (the bonnet's own edge); the normals are rebuilt from the
    ring's own neighbours.

    The profile is a fixed list of waypoints over `u` in [0, 1] (shoulder to bonnet centre) and every ring's j-th
    point above the shoulder takes `u = (j + 1) / (n + 1)` — the same feature on every ring, so the mesh lines run
    straight along the bonnet. Resampling the path by arc length (the first cut, turn 821-823) slid the points
    across the crest and the valley as the profile's proportions changed with z, which read as wrinkles and teeth
    along the bonnet (user, turn 860: "maska jest strasznie pofałdowana")."""
    if k <= 1e-6 or base is None:
        return base
    ci = next((i for i, p in enumerate(base) if abs(p[0][0]) < 1e-9), None)
    if ci is None or ci < 4:
        return base
    right = [p[0] for p in base[:ci]]
    h = max(1e-5, y_top - y_bot)
    shoulder_y = y_bot + h * 0.46
    up = [i for i, p in enumerate(right) if p[1] > shoulder_y + 1e-6]
    if len(up) < 2:
        return base
    x_edge, x_crest = wing_edges(half, x_edge_frac)
    y_fender = y_top - max(0.004, crest)
    y_valley = y_fender - h * 0.075
    y_hood = y_top - h * 0.07

    # (u, (x, y)): outer fender wall, fender crest, inner fender wall, catwalk valley, bonnet cheek, bonnet dome.
    # u = the valley is where the bonnet's own edge (lid_edge) is; blended profiles ignore `crown` (the crown is
    # the plain lid's own sag, and the dome here replaces it).
    way = [(0.00, (half * 0.985, lerp(shoulder_y, y_fender, 0.28))),
           (0.15, (half * 0.950, lerp(shoulder_y, y_fender, 0.84))),
           (0.31, (x_crest, y_fender)),
           (0.45, (lerp(x_edge, x_crest, 0.42), lerp(y_valley, y_fender, 0.58))),
           (0.57, (x_edge, y_valley)),
           (0.67, (x_edge * 0.92, y_hood)),
           (0.78, (x_edge * 0.68, y_top - (y_top - y_hood) * 0.34)),
           (0.89, (x_edge * 0.40, y_top - (y_top - y_hood) * 0.10)),
           (1.00, (0.0, y_top))]

    def at(u):
        for (ua, pa), (ub, pb) in zip(way, way[1:]):
            if u <= ub + 1e-12:
                t = 0.0 if ub - ua < 1e-9 else clamp((u - ua) / (ub - ua), 0.0, 1.0)
                return (pa[0] + (pb[0] - pa[0]) * t, pa[1] + (pb[1] - pa[1]) * t)
        return way[-1][1]

    n_up = len(up)
    targets = [at((j + 1.0) / (n_up + 1.0)) for j in range(n_up)]
    raw = [[p[0][0], p[0][1], p[2]] for p in base]
    n_right = len(right)
    for i, tgt in zip(up, targets):
        for idx, sign in ((i, 1.0), (ci + 1 + (n_right - 1 - i), -1.0)):
            raw[idx][0] = lerp(raw[idx][0], sign * tgt[0], k)
            raw[idx][1] = lerp(raw[idx][1], tgt[1], k)
    n = len(raw)
    out = Section()
    for i in range(n):
        xp, yp = raw[(i - 1) % n][0], raw[(i - 1) % n][1]
        xn, yn = raw[(i + 1) % n][0], raw[(i + 1) % n][1]
        tx, ty = xn - xp, yn - yp
        ln = math.hypot(tx, ty) or 1.0
        out.append(((raw[i][0], raw[i][1]), (ty / ln, -tx / ln, 0.0), raw[i][2]))
    # The bonnet's own edge is the valley (the hood's half width), not the old lid edge the profile replaced: the
    # vertex the profile put nearest `x_edge`.
    valley_j = min(range(n_up), key=lambda j: abs(targets[j][0] - x_edge))
    out.lid_edge = up[valley_j] if k > 0.5 else getattr(base, "lid_edge", None)
    return out


def add_flank_badge(flank, side, z, z_len, y, y_len, material, proud=0.0035, thick=0.008):
    """A slim plate standing a hair proud of the flank and following it: the flank narrows towards the nose, the tail
    and the roof line, so a straight box touches the paint at its centre and hangs in the air at both ends."""
    if skipped("badges"):
        return
    zs = (z - z_len * 0.5, z, z + z_len * 0.5)
    ys = (y - y_len * 0.5, y + y_len * 0.5)
    outer, inner = [], []
    for zi in zs:
        row_o, row_i = [], []
        for yi in ys:
            x = flank(zi, yi)
            row_o.append(V((side * (x + proud), yi, zi)))
            row_i.append(V((side * (x - thick), yi, zi)))
        outer.append(row_o)
        inner.append(row_i)
    for i in range(len(zs) - 1):
        add_face([outer[i][0], outer[i + 1][0], outer[i + 1][1], outer[i][1]], material, (side, 0.0, 0.0), False)
        add_face([inner[i][0], inner[i + 1][0], inner[i + 1][1], inner[i][1]], material, (-side, 0.0, 0.0), False)
        add_face([outer[i][0], outer[i + 1][0], inner[i + 1][0], inner[i][0]], material, (0.0, -1.0, 0.0), False)
        add_face([outer[i][1], outer[i + 1][1], inner[i + 1][1], inner[i][1]], material, (0.0, 1.0, 0.0), False)
    for j, outward in ((0, (0.0, 0.0, -1.0)), (len(zs) - 1, (0.0, 0.0, 1.0))):
        add_face([outer[j][0], outer[j][1], inner[j][1], inner[j][0]], material, outward, False)


def add_flank_details(flank, y_mid, material_default=None):
    """The small decorations the part map found on the flanks (an ornament or a vent the sprite draws on the fender):
    a slim badge standing a hair proud of the body at the place the art puts it. Dashes and trim lines are the plan
    texture's own job; a bright or dark blob in the middle of a painted panel is a badge or a vent, and on a car
    whose flank is otherwise one flat colour it is what the eye picks out."""
    if skipped("flank"):
        return
    details = PART_INFO.get("details") or []
    added = 0
    for rec in details:
        if added >= 4:
            break
        if rec.get("panel") != "body":
            continue
        zf = float(rec.get("z", 0.0))
        if zf < 0.14 or zf > 0.88:
            continue
        area = float(rec.get("area", 0))
        if area < 4.0:
            continue
        rw = float(rec.get("w", 0.03))  # across the body, as a share of its width
        rh = float(rec.get("h", 0.03))  # along the body, as a share of its length
        # A long strip of the art is a seam, a sill shadow or a pinstripe: the plan texture already paints it along
        # the whole flank, and as one plate it only hung off the nose (the 42%-wide "vent" of the Schmidt). A badge
        # is a compact blob, and it may not grow past a badge either.
        if max(rw / max(rh, 1e-4), rh / max(rw, 1e-4)) > 3.0:
            continue
        z_len = clamp(rh * length * 1.6, 0.016, length * 0.085)
        y_len = clamp(rw * width * 1.5, 0.010, width * 0.075)
        z = -length * 0.5 + zf * length
        # A badge the top-down art paints over a wheel arch has nowhere to stand: the flank there is the cut-out of
        # the arch, and the plate hangs into the tyre (the Furore GT's rear-wing detail over its rear wheel). Skip
        # details that fall inside an arch circle.
        if any(abs(z - az) < ar + z_len * 0.5 + 0.004 for az, _ay, ar in BODY.arch_circles):
            continue
        mat = CHROME if rec.get("material") == "chrome" else (material_default or TRIM)
        for side in (-1.0, 1.0):
            # The art may draw it on one side only; a car is symmetric, and a badge on one wing alone reads as a bug.
            add_flank_badge(flank, side, z, z_len, y_mid, y_len, mat)
        added += 1


def ornament_intervals(profile):
    """The rows of a measured outline as the [z, lo, hi] spans `add_contour_part_sym` will actually build: a
    one-sided outline gives its own rows and their mirror image, one that crosses the centre line is pulled out to
    a symmetric width row by row."""
    rows = []
    for entry in profile or ():
        if len(entry) < 3:
            continue
        z = -length * 0.5 + clamp(float(entry[0]), 0.0, 1.0) * length
        lo, hi = sorted((float(entry[1]), float(entry[2])))
        rows.append((z, lo, hi))
    xs = [v for _z, lo, hi in rows for v in (lo, hi)]
    if not xs:
        return []
    if min(xs) >= 0.0 or max(xs) <= 0.0:
        return rows + [(z, -hi, -lo) for z, lo, hi in rows]
    return [(z, -max(abs(lo), abs(hi)), max(abs(lo), abs(hi))) for z, lo, hi in rows]


def ornament_covered(rec, profile, area, details):
    """Whether a measured ornament lies inside another, larger one on the same panel: two blobs the part map reads
    on one deck (the boot's chrome band and the boot's corner pieces) both built out to the centre line sit on top
    of each other, their outer walls in the same plane (a duplicated face, turn 521). The smaller outline is
    dropped when every one of its rows falls inside the larger one's."""
    mine = ornament_intervals(profile)
    if not mine:
        return False
    panel = rec.get("panel")
    for other in details:
        if other is rec or other.get("kind") != "ornament" or other.get("panel") != panel:
            continue
        if float(other.get("area", 0)) <= area:
            continue
        theirs = ornament_intervals(other.get("profile") or [])
        if not theirs:
            continue
        if all(any(abs(z - tz) <= 0.002 and lo >= tlo - 0.002 and hi <= thi + 0.002 for tz, tlo, thi in theirs)
               for z, lo, hi in mine):
            return True
    return False


def roof_stripe_livery():
    """The sprite paints its roof livery as long narrow strips — the Rumbler's two white racing stripes down the
    roof, which the part map lists as two roof ornaments. They are paint on the roof skin, not trim standing off
    it: the roof wears the plan art (the sprite's own top-down drawing, the way the bonnet does) and no raised
    plate is built. A strip is narrower than 8 % of the body's width and longer than 15 % of its length; the
    other cars' long roof strips are signs and decks the styles already skip (taxi, fire engine, hot-dog van)."""
    for rec in ((spec.get("parts") or {}).get("details") or ()):
        if rec.get("kind") == "ornament" and rec.get("panel") == "roof":
            if float(rec.get("w") or 0.0) < 0.08 and float(rec.get("h") or 0.0) > 0.15:
                return True
    return False


def add_measured_details(roof_height):
    """Vents, bonnet ornaments, boot details and roof pieces the per-pixel part map found in this sprite."""
    if skipped("measured"):
        return
    if style == "transporter":
        # The car carrier's art is its own deck: the bright blobs the part map calls trunk and hood ornaments are the
        # rams, the chrome runners and the ramp, which build_trailer builds from those same rows. Laid at the old
        # deck height (a measured ornament rests on the belt line, not on a trailer's deck) they sat inside the ramp
        # and cut it (car_chrome/car_trim, turn 544).
        return
    if kind == "train" and style == "flatbed":
        # The flat wagon's bright blobs are its buffer pads and the rivets along the side sills, which build_onebox
        # builds as geometry from the same art rows (turn 643); a measured ornament rests on the belt line, which on
        # a deck 6 cm thick is under it, so they hung in the air below the deck.
        return
    if kind in ("beetle", "tractor", "tank"):
        grec = PART_INFO.get("grille") or {}
        if len(grec.get("profile") or []) >= 2:
            gh = clamp((grec.get("z1", 0.05) - grec.get("z0", 0.0)) * length, 0.020, 0.09)
            gm = CHROME if grec.get("material") == "chrome" else TRIM
            gy = base + (roof_height - base) * (0.34 if kind != "tank" else 0.46)
            add_contour_part(grec["profile"], gy, gh, gm, half_scale=0.94)
    details = PART_INFO.get("details") or []
    if not details:
        return
    decorated_roof = style in ("hotdog", "icecream", "taxi", "police", "medicar", "swat", "fire") \
        or roof_stripe_livery()
    roof_scale = 0.78 if kind in ("car", "sports", "compact", "limo", "wreck", "beetle") else 0.88
    deck_y = BODY.belt_line if BODY.belt_line is not None else base + (roof_height - base) * 0.60
    # On a dome body the hood and the boot are the dome itself: a detail on those panels rests on it, row by row,
    # instead of on the belt line (0.62 of the body's height), which is above the dome at the nose and beside it at
    # the tail — a bonnet ornament there hung in the air.
    panel_surface = BODY.dome_surface if kind == "beetle" else BODY.deck_surface
    panel_half = BODY.dome_half_at_height if kind == "beetle" else None

    def profile_bbox(prof, half_at):
        """The contour's own box in the model's coordinates (z0, z1, x0, x1): the rows mapped the way
        add_contour_part maps them — z along the body and x clamped to the half width that part is built at. A box
        in the sprite's normalised profile space is not the one the geometry occupies: the half width tapers along
        the body and the lamps use the end's own half width, so two outlines that overlap in the model could read as
        disjoint in the profile (the A-Type's boot ornament against its tail lamp, turn 452)."""
        zs = []
        xs = []
        for row in prof or ():
            if len(row) < 3:
                continue
            z = -length * 0.5 + clamp(float(row[0]), 0.0, 1.0) * length
            zs.append(z)
            hf = half_at(z)
            xs.append(clamp(float(row[1]), -1.0, 1.0) * hf)
            xs.append(clamp(float(row[2]), -1.0, 1.0) * hf)
        if not zs:
            return None
        return (min(zs), max(zs), min(xs), max(xs))

    def boxes_overlap(bb, lb, pad=0.002):
        return not (bb[1] + pad < lb[0] or lb[1] + pad < bb[0] or bb[3] + pad < lb[2] or lb[3] + pad < bb[2])

    def lamp_boxes(front):
        end_half = end_half_front if front else end_half_rear
        boxes = []
        for lamp in (PART_INFO.get("lamps") or []):
            if bool(lamp.get("front")) == front and len(lamp.get("profile") or []) >= 2:
                bb = profile_bbox(lamp["profile"], lambda _z: end_half * 0.95)
                if bb is not None:
                    # Each lamp box is listed on both sides: the part map reads a symmetric band's blobs off a
                    # sprite lit from one side, so the ornament and the lamp it overlaps are often on opposite
                    # sides of the centre line (the Romero's ornament at +0.143..+0.651 against the lamp at
                    # -0.651..-0.556).
                    boxes.append(bb)
                    boxes.append((bb[0], bb[1], -bb[3], -bb[2]))
        return boxes

    rear_lamp_boxes = lamp_boxes(False)
    front_lamp_boxes = lamp_boxes(True)
    _deck_half = BODY.deck_half_at
    ornament_half = ((lambda z: max(0.018, _deck_half(z) * 0.94)) if _deck_half is not None
                     else (lambda z: max(0.018, half_width_at(z) * TUB_NARROW * 0.94)))  # noqa: E731
    added = 0
    for rec in details:
        if added >= 6:
            break
        panel = rec.get("panel")
        if panel not in ("hood", "roof", "trunk"):
            continue
        profile_override = None
        if panel == "roof" and decorated_roof:
            continue
        if panel == "trunk" and style == "fire":
            # Turn 981: the fire engine's rear is the hose bed and the pump panel (build_onebox's own roof extras),
            # not a boot: the bright blobs the part map reads there are the bed's coamings and the rear lamps'
            # bezels — as boot ornaments they crossed the tail lamps (car_chrome/car_lamp_rear, 40 pairs).
            continue
        if panel == "trunk" and style == "police":
            # Turn 803: the Cop Car's boot is plain in the official render, and the two bright blobs the part map
            # reads on it are the sprite's reflections on the boot's corner bulges — built as chrome plates they
            # stood up as two wings over the tail (the user: "usuń te skrzydełka na bagażniku").
            continue
        if panel == "trunk" and style == "garbage":
            # Turn 811: the refuse truck's tail is its trough (the container's lid stops a hopper's length short of
            # the tail), so the part map's boot ornaments and vent rest on the belt line inside the bin walls —
            # buried under the floor the trough was lowered to, and never seen.
            continue
        if rec.get("kind") == "ornament":
            if panel in ("hood", "trunk") and len(rec.get("profile") or []) >= 2:
                # A hood ornament that lies over a measured front lamp (the art's bright headlamp band): the lamp
                # is built as its own contour and the chrome band around it cut it (car_chrome/car_lamp,
                # car_chrome/car_trim on the Beamer and the other cars with a headlamp band, turn 439). Both
                # sides: the band's blobs and its ornaments are measured lopsidedly (turn 452). The boot's
                # ornaments get the same test against the measured tail lamps, which are drawn on the same deck
                # (car_chrome/car_lamp_rear on the Wellard, the GT-A1, the Jefferson and the A-Type, turn 452).
                bb = profile_bbox(rec["profile"], ornament_half)
                boxes = front_lamp_boxes if panel == "hood" else rear_lamp_boxes
                if bb is not None and any(boxes_overlap(bb, lb) for lb in boxes):
                    # The blob wholly on the band is the lamp art and stays dropped, but a badge the band only
                    # touches or runs into keeps its rows clear of the band (the B-Type's bonnet strip starts at
                    # the headlamp band's last row, the GT-A1's boot badge runs two thirds of the boot, the Box
                    # Car's and the Hachura's tail badges sit ahead of the lamp band). The widest run of rows
                    # outside the lamp boxes is built, if it keeps half the blob's length.
                    rows_all = [q for q in rec["profile"] if len(q) >= 3]
                    lo = min(lb[0] for lb in boxes) - 0.0015
                    hi = max(lb[1] for lb in boxes) + 0.0015
                    below = [q for q in rows_all if -length * 0.5 + float(q[0]) * length < lo]
                    above = [q for q in rows_all if -length * 0.5 + float(q[0]) * length > hi]
                    runs = [run for run in (below, above) if len(run) >= 2]
                    rows_clear = max(runs, key=lambda run: float(run[-1][0]) - float(run[0][0])) if runs else []
                    span_all = max(float(q[0]) for q in rows_all) - min(float(q[0]) for q in rows_all)
                    span_clear = (float(rows_clear[-1][0]) - float(rows_clear[0][0])) if len(rows_clear) >= 2 else 0.0
                    if span_all <= 0.0 or span_clear < 0.5 * span_all:
                        continue
                    profile_override = rows_clear
            if rec.get("x", 0.0) > 0.0:
                # The part map lists both blobs of a symmetric ornament, and `add_contour_part_sym` mirrors a
                # one-sided outline itself: a mirror pair was built twice, the two slabs on top of each other
                # (z-fighting; 67 pairs in the fleet, turn 439).
                twin = any(other is not rec and other.get("kind") == "ornament" and other.get("panel") == panel
                           and other.get("x", 0.0) < 0.0
                           and abs(abs(other.get("x", 0.0)) - rec.get("x", 0.0)) < 0.12
                           and abs(other.get("z", 0.0) - rec.get("z", 0.0)) < 0.03
                           for other in details)
                if twin:
                    continue
        if panel == "hood" and rec.get("kind") == "ornament" \
                and ((spec.get("shape") or {}).get("body") or "") == "hypercar":
            # The Schmidt's measured hood ornaments are the bright headlamp blobs the art draws: the hypercar's own
            # `front_lamp` lens strips already cover them, and the two overlapped on the bonnet (car_chrome/car_lamp,
            # turn 431).
            continue
        if panel == "roof" and rec.get("kind") == "ornament" \
                and ((spec.get("shape") or {}).get("body") or "") in MEASURED_SHAPES:
            # The teardrop and bubble canopies are glass over the painted greenhouse: a roof ornament rests on
            # `roof_height`, which is under the glass panes there, so it cut through them (car_chrome/
            # car_glass_door_2/3 on the Schmidt, turn 431).
            continue
        if panel == "trunk" and kind in ("tractor", "pickup", "tow"):
            # A tractor has no boot: the area behind the cab is the bare frame, and a measured boot ornament hung
            # 14 cm above the fifth wheel in the air (turn 407). A pickup's or the tow truck's is an open bed, with
            # no boot lid either: the art's bright blobs at the tail are the tailgate's own hinges and handle (built
            # with the gate), and laid at the belt line as a trunk ornament they lay flat inside the bed and cut its
            # inner side wall (car_chrome/car_trim on the U-Jerk Truck, turn 452).
            continue
        if panel == "trunk" and rec.get("kind") == "ornament" and BODY.deck_glass_edge is not None \
                and len(rec.get("profile") or []) >= 2:
            rows = [float(q[0]) for q in rec["profile"] if len(q) >= 3]
            if rows and -length * 0.5 + min(rows) * length < BODY.deck_glass_edge:
                # The art's bright band on the rear glass (the pane runs on to its apex row): the panel's real
                # boot is behind the pane (the Meteor, turn 441).
                continue
        if panel == "trunk" and (spec.get("shape") or {}).get("body") == "hypercar":
            # The hypercar's tail is the sinking teardrop cone, not a flat boot: the measured boot ornament hung
            # in the air over the tail deck, which has already dropped several centimetres by those rows.
            continue
        if panel == "trunk" and (spec.get("shape") or {}).get("body") == "fastback":
            # The Zaton fastback's boot is the greenhouse shell itself, not the hull lid: a measured boot ornament
            # resting on the hull lid (below the glasshouse deck) cut the deck it should sit on.
            continue
        profile = profile_override if profile_override is not None else (rec.get("profile") or [])
        if len(profile) < 2:
            continue
        if panel == "hood" and style == "fire":
            # Turn 795: the fire engine's two "hood ornaments" are the sprite's bright front bumper band (rows
            # 0.008..0.016 of the body, x 0.12..0.84 of the half width) — the truck builds its own chrome bumper and
            # chrome-barred grille (`add_simple_bumpers`, `add_fire_nose`). They used to stand as two chrome slabs
            # on the bonnet; with the bonnet raised (hood_top 0.66) they sank inside it.
            continue
        if panel == "hood" and rec.get("kind") == "ornament" and BODY.windscreen_post_z is not None:
            # The split screen (windscreen_post_z is the forward edge of its pillar zone): a hood ornament whose
            # rear rows run under it reached onto the screen (car_chrome/car_paint on the GT-A1, turn 461).
            # Truncated clear.
            rows = [float(q[0]) for q in profile if len(q) >= 3]
            zf = (BODY.windscreen_post_z - 0.003 + length * 0.5) / max(1e-9, length)
            if rows and min(rows) < zf - 1e-6 and max(rows) > zf + 1e-6:
                profile = truncate_profile_at(profile, zf)
        area = float(rec.get("area", 0))
        body_px = max(1.0, float((PART_INFO.get("body_px") or 1)))
        if area < max(3.0, body_px * 0.0008):
            continue
        if rec.get("kind") == "ornament":
            if ornament_covered(rec, profile, area, details):
                continue
            if panel == "roof":
                y = roof_height
                scale = roof_scale
                height = 0.020 if rec.get("w", 0.0) < 0.12 else 0.032
            else:
                y = deck_y
                scale = 0.94
                height = 0.014
            material = CHROME if rec.get("material") == "chrome" else LAMP
            if panel == "roof":
                # A roof ornament is a rib of the roof skin, part of the paint: the sprite's own bright strip is
                # painted onto it from the plan (the Rumbler's two ribs read as white lines in chrome, turn 740).
                material = PAINT
            if panel in ("hood", "trunk") and BODY.deck_surface_x is not None and len(profile) >= 2:
                # The narrow 1940s hull: a measured badge is laid across the hull's crowned lid as a plate that
                # follows the lid across its width (add_deck_plate), not as a flat block whose end stood over the
                # step down to the fender shelf and whose underside cut the crown.
                rows = contour_rows(symmetrize_profile(profile), None, scale, half_fn=_deck_half)
                if panel == "hood" and BODY.deck_bonnet_end is not None:
                    rows = [row for row in rows if row[0] <= BODY.deck_bonnet_end - 0.004]
                core = BODY.bonnet_core_half if panel == "hood" else None
                if core is not None:
                    # The core is narrower than the tub's lid and starts behind the grille: a badge that reaches
                    # past the core's edge is drawn in to the core's own width and one that lies in front of the core
                    # is dropped (a plate across either step cut the core's side wall and its front cap).
                    z_core0 = BODY.bonnet_core_z0 if BODY.bonnet_core_z0 is not None else rows[0][0]
                    drawn = []
                    for z, x0, x1 in rows:
                        if z < z_core0 + 0.002:
                            continue
                        hw = max(0.02, core(z) * 0.90)
                        m = max(abs(x0), abs(x1), 1e-6)
                        if m > hw:
                            k = hw / m
                            x0, x1 = x0 * k, x1 * k
                        drawn.append((z, x0, x1))
                    rows = drawn
                if len(rows) >= 2:
                    add_deck_plate(rows, BODY.deck_top_at, material, raise_top=height)
                    added += 1
                continue
            if panel == "roof" and BODY.roof_surface is not None and len(profile) >= 2:
                # A cabin's roof is crowned: a flat slab at the roof's top height stood over the crown's edges (the
                # Rumbler's two roof strips 13 mm above the roof at their own x, turn 704). Laid like the taxi's
                # sign it follows the roof's own wall — the cabin's loft read at (x, z).
                xs = [float(v) for entry in profile if len(entry) >= 3 for v in (entry[1], entry[2])]
                halves = ([profile, mirror_profile(profile)] if (min(xs) >= 0.0 or max(xs) <= 0.0)
                          else [symmetrize_profile(profile)])
                for half_profile in halves:
                    rows = contour_rows(half_profile, None, scale)
                    if len(rows) >= 2:
                        # A narrow strip (the Rumbler's two roof ribs) is one column across: four columns over
                        # 9 mm sample the crown with quads a millimetre wide and only add slivers.
                        wide = max(abs(x1 - x0) for _z, x0, x1 in rows)
                        add_deck_plate(rows, BODY.roof_surface, material, raise_top=height,
                                       columns=1 if wide < 0.05 else 4)
                added += 1
                continue
            # A roof ornament rests on the roof's own top height: without a surface it sank a quarter of its height
            # into the roof and its sides cut the roof faces (car_chrome/car_paint on the truck, turn 407).
            surface = panel_surface if panel != "roof" else (lambda z, _t=roof_height: _t)
            # Turn 850 (plan P1): row by row the ornament rests on the lid's own mesh at its own x (`deck_top_at`,
            # which carries the relief) rather than on the centre-line deck surface across its whole width — the
            # relief lifts the lid a few millimetres beside the centre line and the flat bottom cut through it.
            _surface_x = (BODY.deck_surface_x or BODY.deck_top_at) if panel != "roof" else None
            add_contour_part_sym(profile, y + height * 0.25, height, material, half_scale=scale, surface=surface,
                                 half_at_y=panel_half if panel != "roof" else None,
                                 surface_x=_surface_x,
                                 half_fn=_deck_half)
            added += 1
        # A "vent" of the part map is a dark patch the top-down art draws on the bonnet or the roof. As geometry it
        # came out as an 8 mm black plate lying on the body, which in the 3D view read as a bar stuck to the paint
        # rather than a vent: the sprite's own pixels already carry the dark patch on the model's top faces, so the
        # measured vent adds nothing (turn 258). The one exception is the big, centred bright shape the art draws on
        # a muscle car's bonnet: the part map calls it a vent because the dark shadow pixels around the chrome
        # outweigh it, and it is the engine cover standing on the bonnet (the Meteor, turn 511). The other bonnet
        # "vents" of the fleet are the headlamp clusters the nose rows hold (Miara, GT-A1, Z-Type), which the lamps
        # already build — a measure of the bright part only, on the panel's own surface, with the outline followed
        # row by row across the crown.
        elif panel == "hood" and BODY.deck_top_at is not None and len(profile) >= 2:
            colour = rec.get("colour") or (0.0, 0.0, 0.0)
            lum = 0.299 * float(colour[0]) + 0.587 * float(colour[1]) + 0.114 * float(colour[2])
            if lum >= 0.35 and abs(float(rec.get("x", 0.0))) < 0.10 and area >= max(6.0, body_px * 0.03):
                rows = contour_rows(symmetrize_profile(profile), None, 0.94, half_fn=_deck_half)
                if BODY.deck_bonnet_end is not None:
                    rows = [row for row in rows if row[0] <= BODY.deck_bonnet_end - 0.004]
                if len(rows) >= 2:
                    add_deck_plate(rows, BODY.deck_top_at, PAINT, raise_top=0.014)
                    added += 1


def add_wheels(axles=None, radius_scale=1.0, with_liner=True, arch=None, half_fn=None):
    """The wheels sit inside the body's own flank (wheel_seat reads `WHEEL_FLANK`, the builder's flank function),
    not out at the plan's widest point: a section narrows towards the sill and a cab's walls stand in from the
    measured outline, so a tyre cut to the plan's half width stuck out of the body at its own height and the drum's
    outer cap (a full disc) hung outside the flank — the wheel read as a separate ball beside the chassis (the
    pickups)."""
    radius = car_wheel_radius(radius_scale)
    base_radius = car_wheel_radius()
    arch_radius = base_radius * ARCH_RADIUS if arch is None else arch
    # The wheel-well drum has to reach past the arch opening in the flank: the hole is cut per face midpoint, so its
    # jagged edge reaches up to half a face beyond the nominal circle — the old 0.96 * arch_radius drum left a ring
    # of see-through black between the tyre and the arch lip on every car. A thin margin now: the old +18..50 mm
    # made the liner itself the big dark disc around each wheel.
    # The drum IS the arch circle now (the body's opening is cut to it, turn 405): the margin it needed to cover
    # the staircase of a per-face cut was what made its facets cut the flank faces around the opening.
    liner_radius = arch_radius
    for axle_z in (axles or (z_front_wheel, z_rear_wheel)):
        # The flank at the axle itself, interpolated between the stations: the nearest station can be a wider one
        # (a short car has its axles between two stations), and a wheel cut to that stands out of the body.
        half = max(0.02, half_fn(axle_z) if half_fn else half_width_at(axle_z) * TUB_NARROW)
        outer, liner_out = wheel_seat(axle_z, half)
        for side in (-1.0, 1.0):
            _wsides = HEAVY_WHEEL_SIDES if kind in HEAVY_WHEEL_KINDS else WHEEL_SIDES
            wheel(side * (outer - tyre_width * 0.5), axle_z, radius, tyre_width, sides=_wsides,
                  inner_cap=with_liner)
            if with_liner:
                # The drum now spans the whole well: the tub's floor is open at the arch (it used to run through
                # the tyre), so the liner has to reach from the floor's inner edge out to the tyre's face or the
                # opening shows the inside of the body from below.
                liner_in = max(half * 0.42, half - width * 0.16)
                # The drum's inner cap stays inboard of the tyre's inner face and its outer cap on the tyre's own
                # outer face: a cap plane inside the tyre's x span cut the tyre, and a width forced past the outer
                # face hung the whole drum out beside the wheel. The old `max(tyre_width * 0.70, ...)` widened the
                # drum past `liner_out` and turned the caps into a disc through the tyre (turn 393).
                liner_in = min(liner_in, liner_out - tyre_width - 0.004)
                liner_w = max(0.02, liner_out - liner_in)
                arch_liner(side * (liner_in + liner_out) * 0.5, axle_z, liner_radius, liner_w,
                           sides=ARCH_HOLE_SIDES, cap_inner=radius * 1.03, axle_y=radius)
    return radius


def add_roof_extras(roof_top, roof_z0, roof_z1, roof_half, beacon_share=0.20, roof_at=None, roof_half_at=None):
    """Style details that sit on the roof: hot dogs, ice cream, taxi and emergency lights, the fire hose bed.

    `beacon_share` is where along the roof the emergency bar stands: a fifth of the way down a cab-over roof, and
    right behind the windscreen on a bonneted van, whose sprite draws it at the very front of the roof.
    `roof_at(z, x)` is the roof's own surface height on a crowned cabin (the three-box builder passes its cabin
    wall): a wide roof part — the taxi's sign — rests on it instead of hovering over the crown's edges."""
    BODY.roof_plates.append((roof_top, roof_z0, roof_z1))
    if skipped("roof"):
        return
    centre_z = (roof_z0 + roof_z1) * 0.5
    def art_z_of_row(row):
        """The z of a sprite row: the art's row 0 is the car's tail (the plan uv's own `along = 0.5 - z / length`
        lands row 0 on the rear end), and the last row the nose."""
        return length * 0.5 - float(row) / float(art_h) * length

    def roof_capsule(cx, half, height, z0, z1, material, top_scale=0.78, floor=0.20, rows=13):
        """A rounded prop running along the roof: a loft of rounded sections whose ends round off in plan and in
        height (an ellipse: k = sqrt(1-(2t-1)^2)), the way a bun or a sausage ends. It stands on the roof's panel
        and is painted with the sprite's own plan art (`forced_plan_uv`), so the drawing the top-down view shows
        is the colour of the prop: the art's row and column land on the geometry at `art_z_of_row` / the model's
        own x."""
        st = []
        for i in range(rows):
            tq = i / float(rows - 1)
            k = math.sqrt(max(0.0, 1.0 - (2.0 * tq - 1.0) ** 2))
            k = max(floor, k)
            st.append((lerp(z0, z1, tq), half * k, roof_top + 0.0004, roof_top + 0.0004 + height * k, top_scale))

        def sec(h, y0, y1, ts):
            return rounded_section(h, y0, y1, min(h * 0.49, (y1 - y0) * 0.49), ts, arc=6, barrel=False)

        with forced_plan_uv():
            loft_dome(st, lambda *_: material, section_of=sec, offset_x=cx, cap_material=material)

    if style == "hotdog":
        # The Hot Dog Van's roof carries the sprite's own hot dog (88 x 172 art, row 0 the tail): two buns (cols
        # 13..29 and 59..75, rows 22..118) with the sausage between them (cols 30..58, rows 4..134) and the mustard
        # squiggle on it (rows 20..121). The props are the drawing's relief, measured off those rows, and PAINT so
        # the plan art paints them — a chrome bun beside a steel rod read as metal, not a hot dog (turn 744).
        bun_half = 8.5 * cell_x
        bun_x = (21.0 - art_w * 0.5) * cell_x
        for side in (-1.0, 1.0):
            roof_capsule(side * bun_x, bun_half, bun_half * 1.05,
                         art_z_of_row(118), art_z_of_row(22), PAINT)
        saus_half = 14.5 * cell_x
        roof_capsule(0.0, saus_half, saus_half * 0.72,
                     art_z_of_row(134), art_z_of_row(4), PAINT, top_scale=0.90, floor=0.16)
        # The mustard: a squiggle of its own standing on the sausage's top, a sine in x along its length. Its
        # height follows the sausage's own tapering top (a flat line sank into it towards the ends).
        _sa, _sb = art_z_of_row(134), art_z_of_row(4)
        _must_r = max(0.006, saus_half * 0.13)
        _pts = []
        for i in range(17):
            tq = i / 16.0
            _z = lerp(art_z_of_row(121), art_z_of_row(20), tq)
            _ts = (_z - _sa) / max(1e-9, _sb - _sa)
            _ks = max(0.16, math.sqrt(max(0.0, 1.0 - (2.0 * _ts - 1.0) ** 2)))
            _top = roof_top + 0.0004 + saus_half * 0.72 * _ks
            _pts.append((math.sin(tq * math.pi * 4.0) * saus_half * 0.52, _top + _must_r * 1.02, _z))
        with forced_plan_uv():
            poly_tube(_pts, _must_r, PAINT, sides=6)
        return
    if style == "icecream":
        # The Ice-Cream Van's roof is the sprite's own ice cream (88 x 172 art, row 0 the tail): a cone lying along
        # it with its tip at the tail's end of the drawing (row 8) and its rim at row 78, then the scoops in front
        # of the mouth — a wide one over rows 76..96 (cols 16..71 at its widest) and a smaller one over 96..120,
        # with a drip to row 127. The cone's own half width per row (rows 10..78: 5, 6.5, 8.5, 10.5, 14.5, 16.5,
        # 21.5, 24.5 art px) and the scoops' radii are the art's; the props are PAINT so the plan art paints the
        # wafer orange and the cream white.
        cone_rows = ((78, 24.5), (74, 21.5), (66, 16.5), (56, 14.5), (46, 10.5), (34, 8.5), (22, 6.5), (8, 4.5))
        cone_squash = 0.42
        st = []
        # The cone and the three scoops overlap one another on the roof; their flat undersides all stood at the
        # same height over the roof and z-fought wherever two of the pieces cross (52 coplanar pairs, turn 884).
        # Each piece gets its own step off the roof (the last one 2.2 mm up — invisible under the rope of cream).
        for _row, _half_px in cone_rows:
            half = max(0.010, _half_px * cell_x)
            st.append((art_z_of_row(_row), half, roof_top + 0.0004, roof_top + 0.0004 + half * cone_squash, 0.86))

        def cone_sec(h, y0, y1, ts):
            return rounded_section(h, y0, y1, min(h * 0.49, (y1 - y0) * 0.49), 0.86, arc=6, barrel=False)

        with forced_plan_uv():
            loft_dome(st, lambda *_: PAINT, section_of=cone_sec, cap_material=PAINT)
        # The scoops and the drip: squashed balls centred on the art's rows, radii from its columns.
        for (row, rad_px, squash, lift) in ((86, 27.5, 0.34, 0.0010), (107, 18.5, 0.34, 0.0016),
                                            (123, 10.5, 0.40, 0.0022)):
            zc = art_z_of_row(row)
            rad = max(0.012, rad_px * cell_x)
            ring_h = rad * squash
            st = []
            for i in range(9):
                tq = i / 8.0
                k = math.sqrt(max(0.0, 1.0 - (2.0 * tq - 1.0) ** 2))
                k = max(0.18, k)
                half = rad * k
                hh = ring_h * (0.45 + 0.55 * k)
                z = zc + (tq - 0.5) * rad * 1.0
                st.append((z, half, roof_top + lift, roof_top + lift + hh, 0.80))

            def scoop_sec(h, y0, y1, ts):
                return rounded_section(h, y0, y1, min(h * 0.49, (y1 - y0) * 0.49), 0.80, arc=6, barrel=False)

            with forced_plan_uv():
                loft_dome(st, lambda *_: PAINT, section_of=scoop_sec, cap_material=PAINT)
        return
    if style in ("taxi",):
        # The roof sign stands where the sprite paints its dark sign box (spec "roof_sign", measured in
        # spritescan.SpriteParts.roof_sign) and is as wide and long as that box, not a small light at the middle
        # of the roof. On the three-box cabin the sign follows the roof's crown (`roof_at` is the cabin's own wall
        # at (x, z)): a flat box of the art's width hovered over the crown's edges.
        # The sprite paints the sign as a dark box a third of the roof long and 60 % of its width — the top-down
        # art exaggerates it, and the measured box copied into 3D covered half the roof (the Taxi: 0.24 m wide of a
        # 0.40 m roof, 0.19 m of its 0.52 m length). A roof light is a third of the roof's width and a fifth of its
        # length, so the measured box is capped there (turn 740).
        sign = spec.get("roof_sign") or {}
        share = sign.get("share")
        if roof_at is not None and share is not None:
            hw = min(clamp(float(sign.get("half") or 0.0) * width * 0.5, width * 0.04, width * 0.12),
                     roof_half * 0.36)
            sign_z = roof_z0 + (roof_z1 - roof_z0) * clamp(float(share), 0.06, 0.94)
            sign_len = clamp(float(sign.get("len") or 0.0) * length, length * 0.03, length * 0.10)
            # Turn 858 (P2): the sign is a lit roof light standing on a thin dark foot that follows the roof's own
            # curve (`add_roof_pad`), not a flat 20 mm plate laid on it — a plate read as a slab of wood on the roof
            # in the 3/4 views, where a taxi's roof light is a rounded lens.
            foot = add_roof_pad(0.0, sign_z, hw + 0.004, sign_len * 0.5 + 0.004, 0.0030, TRIM,
                                lambda x, z: roof_at(z, x), columns=6, z_rows=BODY.roof_zs)
            add_roof_pod(0.0, sign_z, hw, sign_len * 0.5, foot, 0.017 if hw < 0.07 else 0.021, ROOFSIGN)
        else:
            # A low roof light, not a crate: the old 6 cm box put the taxi above pedestrian height on its own.
            box((0.0, roof_top + 0.014, centre_z), (width * 0.20, 0.024, length * 0.05), ROOFSIGN)
        return
    if style == "medicar":
        # The coachbuilt ambulance's roof furniture (the user's reference sheet, turn 789): a pair of red beacons on
        # chrome bases at the front of the roof with the chrome siren between them, and a pair of small amber corner
        # lamps at the rear — instead of the police-style red/blue lightbar.
        def roof_y(z, x):
            return roof_at(z, x) if roof_at is not None else roof_top

        pad_y = lambda x, z: roof_y(z, x)

        front_z = roof_z0 + (roof_z1 - roof_z0) * max(beacon_share, 0.075)
        rear_z = roof_z1 - (roof_z1 - roof_z0) * 0.10
        # A coach body that draws in towards its tail puts the rear lamps on the narrower roof there.
        rear_half = roof_half_at(rear_z) if roof_half_at is not None else roof_half
        for side in (-1.0, 1.0):
            bx = side * roof_half * 0.58
            yb = add_roof_pad(bx, front_z, 0.020, 0.020, 0.014, CHROME, pad_y)
            tube((bx, yb, front_z), (bx, yb + 0.036, front_z), 0.0155, BEACON_RED, sides=10, radius_end=0.0105)
            rx = side * rear_half * 0.58
            yr = add_roof_pad(rx, rear_z, 0.015, 0.015, 0.012, CHROME, pad_y)
            tube((rx, yr, rear_z), (rx, yr + 0.022, rear_z), 0.011, BEACON_AMBER, sides=8)
        # The siren: a chrome trumpet on the roof's centre line, its mouth towards the windscreen.
        add_roof_pad(0.0, front_z + 0.002, 0.012, 0.024, 0.014, CHROME, pad_y)
        sy = roof_y(front_z + 0.002, 0.0) + 0.021
        tube((0.0, sy, front_z + 0.022), (0.0, sy, front_z - 0.038), 0.008, CHROME, sides=10, radius_end=0.018)
        return
    if style in ("police", "medicar", "swat"):
        # A real lightbar, not one grey block: a dark mounting bar across the roof with a red and a blue lens on
        # top. Each lens has its own material, so the renderer can flash them alternately and light them at night.
        # On the police car and the SWAT van the bar stands where the sprite paints its red/blue band (spec
        # "beacon", measured in spritescan.SpriteParts.roof_beacon); the ambulance keeps the default — its roof
        # carries a red cross, which the same colour test would take for a bar.
        if style in ("police", "swat"):
            measured = (spec.get("beacon") or {}).get("share")
            if measured is not None:
                beacon_share = clamp(float(measured), 0.06, 0.92)
        if style == "police":
            # Turn 803: the Cop Car's lightbar as its sprite draws it (and as the official render shows it) — two
            # rows of rounded lens pods either side of a dark siren unit: the art puts the blue pair at columns
            # 16..26 and the red pair at 38..46, in rows 30..40 and 42..52 of its 64 x 126 sprite. The old bar was
            # two flat boxes across a dark slab, mirrored (red on the sprite's blue side).
            def roof_y(z, x):
                return roof_at(z, x) if roof_at is not None else roof_top

            def col_x(col):
                return (float(col) - art_w * 0.5) * cell_x

            pod_x = abs(col_x(21.5))
            pod_hx = 5.0 * cell_x
            pod_hz = 5.5 * cell_z
            pod_zs = (art_z_of_row(35.0), art_z_of_row(47.0))
            bar_z = (pod_zs[0] + pod_zs[1]) * 0.5
            bar_hx = pod_x + pod_hx + 0.010
            bar_hz = abs(pod_zs[0] - pod_zs[1]) * 0.5 + pod_hz + 0.008
            yb = add_roof_pad(0.0, bar_z, bar_hx, bar_hz, 0.012, TRIM, lambda x, z: roof_y(z, x),
                              columns=24, z_rows=BODY.roof_zs)
            pod_h = max(0.022, width * 0.046)
            for side, material in ((-1.0, BEACON_BLUE), (1.0, BEACON_RED)):
                for pz in pod_zs:
                    add_roof_pod(side * pod_x, pz, pod_hx, pod_hz, yb + 0.0004, pod_h, material)
            # The siren housing between the pairs: a dark block with a chrome throat towards the windscreen.
            ys = add_roof_pad(0.0, bar_z, 0.022, bar_hz * 0.60, 0.020, TRIM, lambda x, z: yb)
            tube((0.0, ys + 0.008, bar_z - 0.012), (0.0, ys + 0.011, bar_z + 0.014), 0.008, CHROME, sides=8)
            return
        bar_z = roof_z0 + (roof_z1 - roof_z0) * beacon_share
        bar_half = max(0.03, roof_half * 0.92)
        bar_len = max(0.045, length * 0.055)
        # Turn 858 (P2): a rounded lightbar — the mounting bar is a pad following the roof's own crown, the two
        # lenses are rounded pods (`add_roof_pod`, the same lens the Cop Car and the fire engine wear) and the
        # divider a slim tube, instead of four boxes stacked on each other (the Medicar and the SWAT Van).
        flat = lambda x, z: roof_at(z, x) if roof_at is not None else roof_top
        yb = add_roof_pad(0.0, bar_z, bar_half, bar_len * 0.5, 0.010, TRIM, flat, columns=8)
        lens_half = max(0.012, bar_half * 0.46)
        lens_h = 0.028
        lens_len = bar_len * 0.84
        for side, material in ((-1.0, BEACON_RED), (1.0, BEACON_BLUE)):
            add_roof_pod(side * (lens_half + 0.004), bar_z, lens_half, lens_len * 0.5, yb + 0.0004, lens_h,
                         material)
        tube((0.0, yb + 0.006, bar_z - lens_len * 0.42), (0.0, yb + 0.006, bar_z + lens_len * 0.42), 0.006,
             CHROME, sides=6)
        return
    if style == "fire":
        # The hose bed (the user's reference sheet, turn 793): the sprite's own top-down drawing of the deck is a
        # corrugated silver hose bed over the rear half — five ridges along the length between two red coamings
        # (art rows 12..104, columns 24..59, ridges at 27/33.5/41.5/49.5/56) — with the turret in its round housing
        # ahead of it (build_cabbox) and the twin orange pods on the cab roof (`add_fire_cab_roof`). Built as relief
        # on the flat paint deck: the bed is a CHROME plate with the art's own ridge lines as raised ribs, the
        # coamings PAINT wearing the sprite's dark-red art (`forced_plan_uv`).
        bed_z0 = art_z_of_row(104)
        bed_z1 = art_z_of_row(12)
        bed_half = (0.5 - 24.0 / float(art_w)) * width
        coam_out = bed_half + max(0.040, width * 0.070)
        # The art's five ridges (columns 27/33.5/41.5/49.5/56) put symmetrically about the centre line, and their
        # edges kept clear of the plate's own side skirts (a rib's skirt on the plate's skirt was a coplanar overlap).
        ridge_x = 0.5 * ((0.5 - 27.0 / float(art_w)) + (56.0 / float(art_w) - 0.5)) * width
        ridge_half = (2.6 / float(art_w)) * width
        ridge_xs = (-ridge_x, -ridge_x * 0.5, 0.0, ridge_x * 0.5, ridge_x)
        if roof_z0 <= bed_z0 and bed_z1 <= roof_z1 and bed_z1 - bed_z0 > length * 0.10:
            flat = lambda x, z: roof_top
            rows = [(lerp(bed_z0, bed_z1, k / 8.0), -bed_half, bed_half) for k in range(9)]
            add_deck_plate(rows, flat, CHROME, raise_top=0.004, columns=2)
            for rx in ridge_xs:
                rr = [(lerp(bed_z0 + 0.014, bed_z1 - 0.014, k / 8.0), rx - ridge_half, rx + ridge_half)
                      for k in range(9)]
                add_deck_plate(rr, flat, CHROME, raise_top=0.016, columns=1)
            # The coamings: the art's dark-red rails either side of the bed, and a silver cross rail at each end.
            with forced_plan_uv():
                for side in (-1.0, 1.0):
                    x0, x1 = side * (bed_half + 0.004), side * coam_out
                    cr = [(lerp(bed_z0, bed_z1, k / 6.0), min(x0, x1), max(x0, x1)) for k in range(7)]
                    add_deck_plate(cr, flat, PAINT, raise_top=0.028, columns=1)
            for z0, z1 in ((bed_z0 - 0.014, bed_z0), (bed_z1, bed_z1 + 0.014)):
                add_deck_plate([(z0, -coam_out, coam_out), (z1, -coam_out, coam_out)], flat, CHROME,
                               raise_top=0.032, columns=2)
        return


def add_fire_cab_roof(roof_top, roof_z0, roof_z1):
    """The fire engine's cab roof (the user's reference sheet, turn 793): the sprite draws two big orange emergency
    pods either side of a round siren there (art rows 189..201, the amber band the `beacon` measurement reads at row
    50.5 from the nose, columns 14..31 and 50..68) with a vent behind them. The pods flash with the beacon material,
    so the deck's old single rotating beacon sat at the wrong end of the truck as well as being one lamp where the
    art has two. `roof_z0`/`roof_z1` is the cab's flat roof (screen end .. cab end); the rows are read off the art
    against the body's length so the pods land where the sprite draws them."""
    if skipped("roof"):
        return
    def art_z_of_row(row):
        return length * 0.5 - float(row) / float(art_h) * length

    flat = lambda x, z: roof_top
    pod_z0, pod_z1 = art_z_of_row(201), art_z_of_row(189)
    pod_z = clamp((pod_z0 + pod_z1) * 0.5, roof_z0 + length * 0.03, roof_z1 - length * 0.02)
    pod_x = (0.5 - 14.0 / float(art_w)) * width - (31.0 - 14.0) / float(art_w) * width * 0.5
    pod_hx = (31.0 - 14.0) * 0.5 / float(art_w) * width
    pod_hz = (pod_z1 - pod_z0) * 0.5
    for side in (-1.0, 1.0):
        y_base = add_roof_pad(side * pod_x, pod_z, pod_hx + 0.007, pod_hz + 0.006, 0.010, TRIM, flat)
        add_roof_pod(side * pod_x, pod_z, pod_hx, pod_hz, y_base + 0.0006, max(0.024, width * 0.042), BEACON_AMBER)
    # The siren between the pods: a chrome trumpet on a low pad, its mouth towards the windscreen.
    y_sir = add_roof_pad(0.0, pod_z, 0.022, 0.024, 0.010, CHROME, flat)
    tube((0.0, y_sir + 0.012, pod_z + 0.020), (0.0, y_sir + 0.016, pod_z - 0.030), 0.010, CHROME, sides=10,
         radius_end=0.019)
    # The cab vent behind the siren.
    vent_z = clamp(pod_z + length * 0.045, roof_z0, roof_z1 - length * 0.012)
    add_roof_pad(0.0, vent_z, max(0.030, width * 0.075), 0.014, 0.009, TRIM, flat)


def rest_on_surface(points, radius, clear=0.0022, normal_hint=None):
    """A chain's axis resting on the body's surface: each point (on the body) is lifted along the local outward
    normal (perpendicular to the chain in the vertical plane through it) by `clear` (the glass pane's own offset)
    plus the tube's `radius` plus a hair. A vertical lift clears a raked pane by cos(rake) only, and a tube centred
    on the points went into the glass; an upright screen has no such normal — pass `normal_hint` for it."""
    pts = [Vector(p) for p in points]
    hint = Vector(normal_hint) if normal_hint is not None else None
    axis = []
    for i, p in enumerate(pts):
        a = pts[max(0, i - 1)]
        b = pts[min(len(pts) - 1, i + 1)]
        n = Vector((0.0, 1.0, 0.0))
        t = b - a
        if t.length > 1e-9:
            t = t.normalized()
            n = Vector((0.0, 1.0, 0.0)) - t * t.y
        if n.length < 1e-3 and hint is not None:
            n = hint.copy()
        if n.length < 1e-3:
            n = Vector((0.0, 1.0, 0.0))
        axis.append(p + n.normalized() * (clear + radius + 0.0016))
    return axis


def split_pillar_half(glass, key="windscreen_post", lo=0.006, hi=0.016, frac=0.012):
    """Half width (metres) of the painted pillar a split screen shows between its two panes: from the sprite's
    measured post (`glass.windscreen_post` / `glass.rear_post`, `w` is the post's share of the body's width),
    clamped to a slim bar's range. The pillar is no geometry of its own any more: the glass panes are laid either
    side of this gap (`add_screen_glass_panel(split=…)`) and the cabin wall stays painted in between, which reads
    as the post — a slim tube standing on the glass was a bar glued over the screen (turn 527)."""
    if skipped("split"):
        return 0.0
    post = (glass or {}).get(key) or {}
    post_w = float(post.get("w") or 0.0)
    return clamp(post_w * width * 0.5 if post_w > 0.0 else length * frac, lo, hi)


# ---- shared body details: placed on the body's own surface, sized from its own numbers --------------------
# Each detail is computed from the section the loft actually built at that station and height, so a handle or a
# marker sits on the flank instead of floating beside it or sinking into it; every piece is a small box or a quad
# strip (12 or 2 triangles), so the details cost a few hundred triangles a car, not thousands.

def section_half_at(section, y):
    """The right-hand x of a loft cross-section at height y (interpolated along the section's own points)."""
    pts = sorted((p[1], p[0]) for p, _n, _t in section if p[0] >= -1e-6)
    if not pts:
        return 0.0
    if y <= pts[0][0]:
        return pts[0][1]
    if y >= pts[-1][0]:
        return pts[-1][1]
    for i in range(len(pts) - 1):
        y0, x0 = pts[i]
        y1, x1 = pts[i + 1]
        if y0 <= y <= y1 and y1 > y0 + 1e-9:
            return lerp(x0, x1, (y - y0) / (y1 - y0))
    return pts[-1][1]


def rounded_half_at(half_width, y_bottom, y_top, top_scale, y, barrel=True):
    radius = min(half_width * 0.45, (y_top - y_bottom) * 0.45)
    return section_half_at(rounded_section(half_width, y_bottom, y_top, radius, top_scale, barrel=barrel), y)


def dome_half_at(half_width, y_bottom, y_top, top_scale, y):
    return section_half_at(dome_section(half_width, y_bottom, y_top, top_scale), y)


# REG2_BUILD_SKIP=wipers,seams,...: leaves named detail parts out of the build, so a part a picture cannot name can be
# found (build one car without it and look) and a part that only spoils the silhouette can be dropped per body.
BUILD_SKIP = {v.strip() for v in os.environ.get("REG2_BUILD_SKIP", "").split(",") if v.strip()}


def skipped(name):
    return name in BUILD_SKIP


def add_rocker_strip(flank, z0, z1, y, height, material=TRIM, offset=0.003, steps=12, bottom=None, zs=None):
    """A thin trim strip laid along the lower flank (rocker / sill), following the body's taper in z.
    `bottom(z)` is the body's own underside height: near a wheel arch the loft's bottom rises over the arch's ramp
    and a strip at the sill's height hung in the air below the body (and cut the ramp face, turn 405). `zs` adds the
    body's own loft stations as extra columns: the wall bends at them (the arch ramp is a steep face between the
    arch-clipped station and the next one), and a strip column pair spanning the kink cut through the bend (turn
    429)."""
    if skipped("rocker"):
        return
    if z1 - z0 < 0.04:
        return
    rows = 4  # across the strip: the rocker fillet curves out under it, and a single chord cut through it
    cuts = [lerp(z0, z1, k / float(steps)) for k in range(steps + 1)]
    if zs:
        cuts = sorted(set(cuts + [float(z) for z in zs if z0 + 1e-4 < z < z1 - 1e-4]))
    for side in (-1.0, 1.0):
        # Turn 988 (review 1, section 4): the strip's quads share their vertices along the length and shade
        # smoothly (they used to be loose `smooth=False` quads, four vertices each, so the strip caught the light
        # as a chain of flat tiles).
        vmap = {}

        def vp(z, yy):
            key = (round(z, 7), round(yy, 7))
            v = vmap.get(key)
            if v is None:
                v = V((side * (flank(z, yy) + offset), yy, z))
                vmap[key] = v
            return v

        for za, zb in zip(cuts, cuts[1:]):
            if zb - za < 1e-4:
                continue
            if in_arch((za + zb) * 0.5, y + height * 0.5, pad=0.002):
                continue
            for j in range(rows):
                ya, yb = y + height * j / rows, y + height * (j + 1) / rows
                # The row belongs to the wall only when the body's underside is below the row's *lower* edge at both
                # ends: over the arch ramp the bottom rises through the strip, and a row whose lower edge sat under
                # that ramp got its x from the nearest wall point (the ramp's bottom corner) and cut through the
                # ramp face (paint/trim on the Beamer and the limousines, turn 429).
                if bottom is not None and (bottom(za) > ya + 1e-5 or bottom(zb) > ya + 1e-5):
                    continue
                add_face([vp(za, ya), vp(zb, ya), vp(zb, yb), vp(za, yb)], material,
                         Vector((side, 0.0, 0.0)), smooth=True)


ARCH_LIP_OFFSET = 0.004
# How far (radians) the lip's stand-off takes to come down onto the flank at either end of the ring.
ARCH_LIP_END_TAPER = 0.45


def arch_lip_ring(ang, a_s, a_e, flare, offset):
    """The lip's three (dr, off) pairs at this angle: how far the ring stands out from the arch and how far proud of
    the flank it sits. The stand-off comes down onto the flank at the ring's two ends: the old ring stopped at its
    end angle with the whole flare standing 13 mm in the air, and that open tab read as a fender fragment sticking
    out of the body (user, turn 778). The radii stay full so the bands stay quads — collapsing them made slivers —
    and the inner edge keeps a hair of stand-off so it never z-fights with the paint."""
    radii = (0.0005, flare * 0.46, flare)
    offs = (offset * 0.9, offset * 3.2, offset * 1.6)
    reach = min(ARCH_LIP_END_TAPER, max(1e-4, a_e - a_s) * 0.30)
    w = min(min(max((ang - a_s) / reach, 0.0), 1.0), min(max((a_e - ang) / reach, 0.0), 1.0))
    w = w * w * (3.0 - 2.0 * w)
    # only the crest of the flare comes down: the inner edge (3.6 mm) and the outer one (6.4 mm) keep their
    # stand-off — pulled any closer to the flank the ring's faces crossed the paint beside the arch on the vans
    # (car_paint/car_trim on 004/021/058/067/068/076)
    return tuple((dr, max(offset * 1.25, off * w) if i == 1 else off) for i, (dr, off) in enumerate(zip(radii, offs)))


def _lip_wall(flank, flank_plain, zz, yy):
    """The widest the wall is in a 6 mm stencil round (zz, yy). The paint beside an arch is the clipped piece of a
    twisted quad, which can stand a few millimetres outside the flank's own interpolation there; the fender lip has
    to clear the wall it is built against, not just the smooth section (turn 989)."""
    v = flank(zz, yy)
    if flank_plain is not None:
        v = max(v, flank_plain(zz, yy))
    for dz in (-0.006, 0.0, 0.006):
        for dy in (-0.006, 0.0, 0.006):
            if dz == 0.0 and dy == 0.0:
                continue
            w = flank(zz + dz, yy + dy)
            if flank_plain is not None:
                w = max(w, flank_plain(zz + dz, yy + dy))
            v = max(v, w)
    return v


def _lip_x(flank, flank_plain, az, ay, ar, ang, dr, off):
    """One point of the fender lip's ring: (x, y, z). The wall is the 6 mm stencil of the point's own wall
    (`_lip_wall`), with the flare `off` over it, clamped by the plan cap (`ARCH_LIP_PLAN_SCALE`) where the wall
    itself is still inside the plan. Where the wall stands at the cap the flare is kept whole: the cap was measured
    when the arch stations were squeezed to 84 % of the half width (turn 697), so with the section continuous over
    the axle it clamped the lip flush (turn 989). `arch_lip_faces` and `arch_lip_width` both call this, so a detail
    placed under the lip reads the lip the mesh actually has."""
    py = ay + math.sin(ang) * (ar + dr)
    pz = az + math.cos(ang) * (ar + dr)
    base_x = _lip_wall(flank, flank_plain, pz, py)
    plan_cap = max(0.02, half_width_at(pz)) * ARCH_LIP_PLAN_SCALE
    cap = base_x + off if base_x >= plan_cap - 1e-4 else max(base_x + ARCH_LIP_MIN_PROUD, plan_cap)
    return min(base_x + off, cap), py, pz


def arch_lip_width(z0, z1, y0, y1, width, flank, flank_plain=None, margin=0.0005, segments=12):
    """The widest the flared fender lip (add_arch_lips) stands over a rectangle of the flank, 0.0 where no lip quad
    reaches it. The lip is a coarse ring of quads (12 segments, up to ARCH_LIP_OFFSET * 3.2 proud of the flank) read
    off the flank at its own ring points: a detail placed on the flank's own width under a chord of that ring cut the
    paint where the ring crosses it (car_lamp/car_paint on the Miara, turn 640), and on a twisted arch cell the
    ring's flank reading is a centimetre wider than the width sampled inside the detail's own rectangle."""
    flare = max(0.007, width * 0.022)
    a_start, a_end = math.pi * 0.02, math.pi * 0.98
    z_lo, z_hi = stations_z[0], stations_z[-1]
    best = 0.0
    for az, ay, ar in BODY.arch_circles:
        if ar <= 0.02:
            continue
        r_out = ar + flare
        a_s = max(a_start, math.acos(clamp((z_hi - az) / r_out, -1.0, 1.0)))
        a_e = min(a_end, math.acos(clamp((z_lo - az) / r_out, -1.0, 1.0)))
        if a_e - a_s < 2e-3:
            continue
        angles = [lerp(a_s, a_e, k / segments) for k in range(segments + 1)]
        for ka in range(segments):
            a0, a1 = angles[ka], angles[ka + 1]
            r0, r1 = arch_lip_ring(a0, a_s, a_e, flare, ARCH_LIP_OFFSET), arch_lip_ring(a1, a_s, a_e, flare,
                                                                                        ARCH_LIP_OFFSET)
            for ring in range(2):
                corners = []
                for ang, dr, off in ((a0, r0[ring][0], r0[ring][1]), (a1, r1[ring][0], r1[ring][1]),
                                     (a1, r1[ring + 1][0], r1[ring + 1][1]), (a0, r0[ring + 1][0],
                                                                              r0[ring + 1][1])):
                    # Turn 989: the very point the lip builds (`_lip_x`) — the same stencil, the same inner-edge
                    # floor and the same plan cap. The detail under the lip (a side marker) is placed on this
                    # width, so it has to follow every rule the lip does (car_lamp/car_paint on the Miara 037).
                    corners.append(_lip_x(flank, flank_plain, az, ay, ar, ang, dr, off))
                for u in (0.0, 0.25, 0.5, 0.75, 1.0):
                    for v in (0.0, 0.25, 0.5, 0.75, 1.0):
                        w = ((1 - u) * (1 - v), u * (1 - v), (1 - u) * v, u * v)
                        px = sum(wi * ci[0] for wi, ci in zip(w, corners))
                        py = sum(wi * ci[1] for wi, ci in zip(w, corners))
                        pz = sum(wi * ci[2] for wi, ci in zip(w, corners))
                        if z0 - margin <= pz <= z1 + margin and y0 - margin <= py <= y1 + margin:
                            best = max(best, px)
    return best


def add_arch_lips(flank, arches, width, material=PAINT, segments=12, offset=ARCH_LIP_OFFSET, zs=None,
                  flank_plain=None):
    """A flared fender lip around each wheel opening: a dark inner edge and a body-coloured flare standing proud
    of the flank (a slim 2-D strip read as trim, not as the fender the wheels sit under). `zs` adds the body's own
    wall stations inside the arch to the lip's columns: a wall that bends at those (the pickup's bed side) and a
    lip sampled between them do not share an edge (turn 408). `flank_plain` is the same body read off the stations
    without the arch-lifted bottoms: around the hole the loft's faces come from the unlifted ring sections, and a
    lip laid on the lifted ones sat up to 6 mm inside the paint beside the arch (paint/trim, turn 452)."""
    if skipped("archlips"):
        return
    flare = max(0.007, width * 0.022)
    with forced_panel_uv():
        arch_lip_faces(arches, flare, material, segments, offset, flank, zs=zs, flank_plain=flank_plain)


# The lip's flare stands proud of the flank, but never far past the plan the sprite draws: the measured stations are
# the sprite's own outline, and the lip stood up to 12 mm beyond it on the Rumbler 071 and the wrecks (the paint
# row of the lip band read 33.4 art px half at the Coupe 037's row 37 against the art's 26). Bounded to the plan
# times this scale, and never closer than `ARCH_LIP_MIN_PROUD` to the flank it stands on: clipped without that
# guard the lip sank into the paint (car_paint/car_trim on 017, 021, 069, 076, 079, turn 697). Swept over the fleet
# (t697): scale 0.98 -> 0.9692 but 4 crossing models (007, 041, 058, 069), 1.0 -> 0.9693 (20 gains, 14 losses),
# 1.01 -> 0.9693 and a 021 crossing, 1.02 -> 0.9692 (23 gains, 5 losses, clean), 1.03 -> 0.9691, 1.05 -> 0.9690.
ARCH_LIP_PLAN_SCALE = 1.02
ARCH_LIP_MIN_PROUD = 0.0012


def arch_lip_faces(arches, flare, material, segments, offset, flank, zs=None, flank_plain=None):
    a_start, a_end = math.pi * 0.02, math.pi * 0.98
    z_lo, z_hi = stations_z[0], stations_z[-1]
    for az, ay, ar in arches:
        if ar <= 0.02:
            continue
        bands = (TRIM, material)
        # The lip may not stand past the body's ends: a cab-over front axle sits right at the nose, and the flare
        # ring's front arc then came out through the nose cap into the bumper (bumper/trim, turn 416).
        r_out = ar + flare
        a_s = max(a_start, math.acos(clamp((z_hi - az) / r_out, -1.0, 1.0)))
        a_e = min(a_end, math.acos(clamp((z_lo - az) / r_out, -1.0, 1.0)))
        if a_e - a_s < 2e-3:
            continue
        angles = [lerp(a_s, a_e, k / segments) for k in range(segments + 1)]
        if zs:
            for z in zs:
                dz = (z - az) / ar
                if -1.0 < dz < 1.0:
                    ang = math.acos(dz)
                    if a_s < ang < a_e:
                        angles.append(ang)
        angles = sorted(angles)

        # Turn 988 (review 1, section 4): the flare is one welded sheet per side — its two bands (the dark inner
        # edge and the painted flare) share their vertices along the arc and shade continuously, with only the
        # outline sharp. It used to be loose quads (`smooth=False`), so a 12-segment arc read as a chain of flat
        # facets and every quad held four vertices of its own.
        for side in (-1.0, 1.0):
            grid = []
            for dr_ring in range(3):
                row = []
                for ang in angles:
                    dr, off = arch_lip_ring(ang, a_s, a_e, flare, offset)[dr_ring]
                    out_x, py, pz = _lip_x(flank, flank_plain, az, ay, ar, ang, dr, off)
                    row.append((side * out_x, py, pz))
                grid.append(row)
            add_welded_grid(grid, lambda r, c, mid: bands[min(r, len(bands) - 1)],
                            outward_of=lambda r, c, mid: (side, 0.0, 0.0),
                            smooth=True, sharp_perimeter=True)

def add_flank_plate(flank, side, z, z_len, y, y_len, material, proud=0.003, ground=0.0012, zs=None, ys_extra=None):
    """A plaque on the flank that follows it: its outer face sits `proud` off the body at every grid point, its four
    skirts come down to `ground` above the body's own surface (no face inside the flank, so nothing cuts the paint;
    a box pushed into the wall cut it, turn 398).

    `zs` / `ys_extra` add intermediate grid columns and rows (the body's own ring stations and polyline vertices):
    on a strongly curved flank (the beetle's egg dome around its widest point) the two-row, three-column grid
    chords 6 mm into the bulge otherwise (turn 433)."""
    z_lo, z_hi = z - z_len * 0.5, z + z_len * 0.5
    y_lo, y_hi = y - y_len * 0.5, y + y_len * 0.5
    zs = sorted(set([z_lo, z, z_hi] + [q for q in (zs or ()) if z_lo + 1e-4 < q < z_hi - 1e-4]))
    ys = sorted(set([y_lo, y_hi] + [q for q in (ys_extra or ()) if y_lo + 1e-4 < q < y_hi - 1e-4]))

    def refine(vals, cross, along_z=True, depth=3, tol=0.00025):
        out = [vals[0]]

        def emit(a, b, d):
            if d < depth:
                mid = (a + b) * 0.5
                if along_z:
                    dev = max(abs(flank(mid, q) - (flank(a, q) + flank(b, q)) * 0.5) for q in cross)
                else:
                    # Rows: `flank` takes (z, y), the arguments were the other way round — a plate on a flank
                    # that curves in height (the handle skirt on the Jefferson's shoulder) kept its straight chord
                    # and cut the paint (car_paint_door/car_trim, turn 461).
                    dev = max(abs(flank(q, mid) - (flank(q, a) + flank(q, b)) * 0.5) for q in cross)
                if dev > tol:
                    emit(a, mid, d + 1)
                    emit(mid, b, d + 1)
                    return
            out.append(b)

        for ca, cb in zip(vals, vals[1:]):
            emit(ca, cb, 0)
        return out

    # The plaque's own grid is refined where the flank bends between its columns or rows (a station kink, the
    # arch's clipped rings, a taper): a single chord there dipped into the paint (door handles and seams on the
    # Stretch Limousine, turn 440).
    zs = refine(zs, ys)
    ys = refine(ys, zs, along_z=False)
    outer = [[V((side * (flank(zi, yi) + proud), yi, zi)) for yi in ys] for zi in zs]
    base = [[V((side * (flank(zi, yi) + ground), yi, zi)) for yi in ys] for zi in zs]
    for i in range(len(zs) - 1):
        for j in range(len(ys) - 1):
            add_face([outer[i][j], outer[i + 1][j], outer[i + 1][j + 1], outer[i][j + 1]], material,
                     (side, 0.0, 0.0), False)
        # the two long skirts (bottom and top edge) down to the body
        add_face([outer[i][0], outer[i + 1][0], base[i + 1][0], base[i][0]], material, (0.0, -1.0, 0.0), False)
        add_face([outer[i][-1], outer[i + 1][-1], base[i + 1][-1], base[i][-1]], material, (0.0, 1.0, 0.0), False)
    for j, outward in ((0, (0.0, 0.0, -1.0)), (len(zs) - 1, (0.0, 0.0, 1.0))):
        for k in range(len(ys) - 1):
            add_face([outer[j][k], outer[j][k + 1], base[j][k + 1], base[j][k]], material, outward, False)


def add_flank_drum(flank, side, z0, z1, y, radius, depth, material, steps=6, segs=8, zs=None, poly=None,
                   clear=0.0005):
    """A half-oval drum along the flank (a fuel tank, a step): its back is the body's own wall, its arc stands
    `depth` out at mid height and meets the wall at y ± radius. A tube centred on the flank cut the wall wherever
    its radius reached past it (the truck's fuel tanks, turn 407).

    `zs` adds the body's own ring stations inside the span and `poly(z)` the wall's own polyline at z (the right-hand
    side, bottom to top): both the wall's width and its section's vertices move along z, and a back edge that skips
    a vertex chords across the kink and dips a fraction of a millimetre into the wall. With `poly`, every vertex the
    wall has inside the drum's height range becomes a row of the drum, so each back edge follows the wall's own
    segments.

    `material` may be a callable of z: the drum's own quads then take the material at their mid z (the Truck Cab's
    tank is `car_chrome` on the flank but a door's material where it stands over a doorway, so the tank swings with
    the door). Put the switch-over z into `zs` to keep the split on a quad edge."""
    if z1 - z0 < 1e-4:
        return
    zs = sorted(set([lerp(z0, z1, k / float(steps)) for k in range(steps + 1)]
                    + [z for z in (zs or ()) if z0 + 1e-4 < z < z1 - 1e-4]))
    y_lo, y_hi = y - radius, y + radius
    arc_y = [y + math.sin(math.pi * (0.5 - k / float(segs))) * radius for k in range(segs + 1)]
    ys = set(arc_y)
    if poly is not None:
        for z in zs:
            ys.update(q[1] for q in poly(z) if y_lo + 1e-5 < q[1] < y_hi - 1e-5)
    ys = sorted(ys)

    def arc_out(yy, z):
        t = max(-1.0, min(1.0, (yy - y) / max(radius, 1e-9)))
        depth_z = depth(z) if callable(depth) else depth
        return depth_z * math.sqrt(max(0.0, 1.0 - t * t))

    def mat_at(z):
        return material(z) if callable(material) else material

    cols = []
    for z in zs:
        cols.append([(side * (flank(z, yy) + clear + arc_out(yy, z)), yy, z) for yy in ys])
    # Turn 988 (review 1, section 4): the drum's quads share their vertices, so its arc shades smoothly along the
    # tank instead of as a chain of flat facets (they were loose `smooth=False` quads).
    def _drum_out(r, c, mid):
        ym = (ys[c] + ys[c + 1]) * 0.5
        tm = max(-1.0, min(1.0, (ym - y) / max(radius, 1e-9)))
        ang_m = math.asin(tm)
        return (side * math.cos(ang_m), math.sin(ang_m), 0.0)

    add_welded_grid(cols, lambda r, c, mid: mat_at((zs[r] + zs[r + 1]) * 0.5),
                    outward_of=_drum_out, smooth=True)
    # End caps: one strip from the wall's own polyline (it follows the wall instead of a chord across it) out to the
    # arc. `clear`: the body's wall is triangulated while `flank` reads the loft's own sections, which differs from
    # those triangles by a fraction of a millimetre — a back edge laid exactly on the sections sat just inside them
    # at the ramp (turn 407) — and the inner edge stands `clear * 0.4` proud for the same reason at the drum's end
    # plane: laid exactly on the flank it landed on the paint's interpolated plane at that z and cut it by a
    # fraction of a millimetre (car_chrome/car_paint on the Truck Cab's fuel tank, turn 474). One strip and not a
    # cap plus a `clear`-wide skirt: the skirt was a 0.5 mm wide quad in every row pair, a needle each.
    for z, col, outward in ((zs[0], cols[0], -1.0), (zs[-1], cols[-1], 1.0)):
        foot = [(side * (flank(z, yy) + clear * 0.4), yy, z) for yy in ys]
        cap_material = mat_at(z)
        for k in range(len(ys) - 1):
            quad(foot[k], col[k], col[k + 1], foot[k + 1], cap_material, (0.0, 0.0, outward))


def add_door_handles(flank, y, material=TRIM, door_offset=0.0, wall_top=None):
    """One handle on the trailing edge of every side door the game's door table gives this car. `wall_top(z)` is
    the flank's own top at z: a body whose wall drops towards the tail (the limousine's lid) had the rear handle's
    top row above the wall, where the flank query falls off onto the lid and the plate cuts the paint."""
    if skipped("handles"):
        return
    # A car has no more doors than seats. The game's table splits a two-seater's one door per side into two entries
    # (the Schmidt is down with four), and a handle on each of them gave a two-door coupe four handles: the second
    # entry is the rest of the same door, so the handle belongs on the front leaf's trailing edge alone.
    one_per_side = int(spec.get("seats") or 99) <= 3
    per_side = {}
    for span in DOORS:
        if span.get("rear") or not span["side"]:
            continue
        per_side.setdefault(span["side"], []).append(span)
    for side, spans in per_side.items():
        spans.sort(key=lambda span: span["z0"])
        for span in (spans[:1] if one_per_side else spans):
            z0, z1 = span["z0"], span["z1"]
            door_len = z1 - z0
            if door_len < 0.05:
                continue
            handle_len = clamp(door_len * 0.36, 0.036, 0.072)
            margin = min(0.024, door_len * 0.16)
            if span.get("hinge_rear"):
                hz = z0 + margin + handle_len * 0.5
            else:
                hz = z1 - margin - handle_len * 0.5
            hz = clamp(hz, z0 + handle_len * 0.5 + 0.004, z1 - handle_len * 0.5 - 0.004)
            hy = y
            # The fender lip around a wheel arch stands 6-13 mm proud of the flank: a handle whose rectangle crosses
            # the lip's ring ran straight through the flare (car_paint/car_trim on the Fire Truck, turn 466). Lift
            # the handle just over the ring (its own height is 14 mm, the lip's proudest band is 12.8 mm).
            lip_r = max(0.007, width * 0.022) + 0.0025
            for az, ay, ar in BODY.arch_circles:
                for _ in range(3):
                    R = ar + lip_r
                    need = None
                    for pz in (hz - handle_len * 0.5, hz + handle_len * 0.5):
                        dz = pz - az
                        if abs(dz) >= R:
                            continue
                        top_y = ay + math.sqrt(R * R - dz * dz)
                        low_y = ay + math.sqrt(ar * ar - dz * dz) if abs(dz) < ar else top_y
                        if hy - 0.007 < top_y and hy + 0.007 > low_y:
                            need = top_y if need is None else max(need, top_y)
                    if need is None:
                        break
                    hy = need + 0.007 + 0.0005
            if wall_top is not None:
                top = min(wall_top(z) for z in (hz - handle_len * 0.5, hz, hz + handle_len * 0.5))
                hy = min(hy, top - 0.007 - 0.0015)
                if hy < 0.02:
                    continue
            add_flank_plate(flank, side, hz, handle_len, hy, 0.014, material, proud=0.004 + door_offset)


def add_side_markers(flank, y, nose_z, tail_z, offset=0.0025, top_of=None, skip_front=False):
    """Amber side markers behind the front wheel and red ones behind the rear wheel, flush on the flank.
    `top_of(z)` is the body's top height there: a body whose tail sinks (the hypercar) keeps its marker below the
    deck instead of hanging in the air above it. `skip_front` leaves the amber one out where a front fender stands
    over the wing and would bury the marker inside its own mudguard."""
    if skipped("markers"):
        return
    m_len = clamp(length * 0.034, 0.022, 0.044)
    m_h = max(0.010, width * 0.020)
    # Just behind each lamp cluster, far enough forward/back to stay clear of the wheel arches on every body.
    zf = nose_z + length * 0.085
    zr = tail_z - length * 0.085
    for side in (-1.0, 1.0):
        for z, mat in (() if skip_front else ((zf, LAMP),)) + ((zr, LAMP_REAR),):
            my = y if top_of is None else min(y, top_of(z) - max(0.012, m_h * 1.4))
            if my - base < 0.008:
                continue
            # A short car's marker lands on the wheel arch (the roadster's front one sat in the middle of the
            # tyre): skip it rather than hang a lamp inside the opening.
            if any(in_arch(z + dz, my + dy, pad=0.004)
                   for dz in (-m_len * 0.5, m_len * 0.5) for dy in (-m_h * 0.5, m_h * 0.5)):
                continue
            # The widest the wall is over the marker's own rectangle: read at its centre only, the box's lower or
            # upper edge sank into the flank wherever the section widens above/below (turn 406). Where a fender lip
            # crosses the rectangle the marker clears the lip's own ring as well (turn 640).
            # Five z samples: the wall is a chain of quads over the body's own rings, and a deeper outline
            # (the dense rows, turn 736) puts a corner between the three points the old read used.
            x = max(flank(z + dz, my + dy) for dz in [m_len * (k / 4.0 - 0.5) for k in range(5)]
                    for dy in (-m_h * 0.5, 0.0, m_h * 0.5))
            x = max(x, arch_lip_width(z - m_len * 0.5, z + m_len * 0.5, my - m_h * 0.5, my + m_h * 0.5,
                                      width, flank, flank_plain=BODY.wheel_flank_plain)) + offset
            box((side * (x + 0.003), my, z), (0.006, m_h, m_len), mat)


def add_mirror_head(flank, z, y, side, head_w, head_h, material, depth=0.009, ground=0.0006, skirt=False):
    """A rounded door-mirror housing resting on the flank (turn 871, plan P2). Four rounded-rectangle rings in the
    (z, y) plane stepping out along x, every ring point read off the flank's own width so the head follows the wall
    and its base sits a hair off it — the old head was a box whose inner face floated 1.5 mm off the body, a gap
    visible in a three-quarter view. The outer ring is pulled in to a flat cap: at this size (2 cm) the rounded
    outline is what the eye reads, not the facets."""
    # the base plane stands clear of the widest the flank gets over the head's own footprint (a ring point read
    # against the wall point by point cut the paint wherever the wall's chord runs outside the sampled width)
    # the widest the flank gets over the head's own footprint, read on a 7 x 5 grid: a 3 x 3 read left the wall's
    # bend between the samples standing outside the base plane (car_paint/car_trim on the Wreck 9, turn 875)
    base = max(flank(z + dz, y + dy)
               for dz in [head_w * (k / 6.0 - 0.5) for k in range(7)]
               for dy in [head_h * (k / 4.0 - 0.5) for k in range(5)]) + ground

    def ring(k, out):
        hw, hh = head_w * 0.5 * k, head_h * 0.5 * k
        cut = min(hw, hh) * 0.55
        shape = ((-hw + cut, -hh), (hw - cut, -hh), (hw, -hh + cut), (hw, hh - cut),
                 (hw - cut, hh), (-hw + cut, hh), (-hw, hh - cut), (-hw, -hh + cut))
        return [V((side * (base + out), y + py, z + pz)) for pz, py in shape]

    rings = [ring(k, out) for k, out in ((0.86, 0.0), (1.0, depth * 0.42), (0.93, depth * 0.80), (0.60, depth))]
    if skirt:
        # a wall foot from the widest point of the flank up to the head's rim: closes the gap under the rim where
        # the head stands `ground` off the body (over a glass pane, on the pontoon shoulder)
        rings.insert(0, ring(0.86, -ground + 0.0002))
    for a, b in zip(rings, rings[1:]):
        for i in range(len(a)):
            j = (i + 1) % len(a)
            out = Vector((side * 0.6, ((a[i].co.y + a[j].co.y) * 0.5) - y, ((a[i].co.z + a[j].co.z) * 0.5) - z))
            add_face([a[i], a[j], b[j], b[i]], material, out, smooth=False)
    add_face(list(rings[-1]), material, Vector((side, 0.0, 0.0)), smooth=False)


def add_mirrors(flank, z, y, material=TRIM):
    """A small door mirror head on each side, kept inside the silhouette the body's own width allows."""
    if skipped("mirrors"):
        return
    head_w = clamp(length * 0.020, 0.013, 0.022)
    head_h = max(0.010, width * 0.018)
    for side in (-1.0, 1.0):
        add_mirror_head(flank, z, y, side, head_w, head_h, material)


def mirror_base(flank, z, y):
    """Where a mirror sits: on the body flank, or 10 mm proud of it when the mirror stands on a door's glass slab
    (a pane lies 2.2 mm off the flank and the mirror's inner face 1.5 mm off its base, so a base at the flank's own
    depth cut the glass). The clearance is added to the flank that was read, not to the plan's half width: a
    tractor's cab is narrower than its hull plan and the plan width hung the mirror 4 cm out in the air (Truck Cab
    SX, turn 507)."""
    base_x = flank(z, y)
    if any(span.get("side") and span["z0"] - 0.012 <= z <= span["z1"] + 0.012 for span in DOORS):
        base_x = base_x + 0.010
    return base_x


def add_plate(z, y, material=LAMP, face=1.0, clear_above=None, standoff=0.0):
    """`clear_above`: the top of the bumper bar at this end. A plate at the bar's height stood a straight box through
    its D-section bulge (bumper/lamp on every three-box car, turn 416); raised to rest on the bar's top edge it
    touches nothing."""
    if skipped("plate"):
        return
    plate_w = min(width * 0.24, 0.11)
    plate_h = min(0.030, max(0.018, width * 0.050))
    if clear_above is not None and y - plate_h * 0.5 < clear_above:
        y = clear_above + plate_h * 0.5 + 0.003
    # Turn 872 (plan P2): a plate with rounded corners instead of a box — its outline is an 8-point rounded
    # rectangle (corner cut 0.5 of the short side) and the cap is built as a rectangle with four corner triangles
    # and four edge strips: one 8-gon face let the exporter's fan put a 97 x 5 mm needle on it (audit --slivers,
    # 2 a plate), and the corner strips of a 0.35 cut sat at the very threshold.
    z0 = z + face * (0.005 + standoff)
    hw, hh = plate_w * 0.5, plate_h * 0.5
    cut = min(hw, hh) * 0.5
    shape = ((-hw + cut, -hh), (hw - cut, -hh), (hw, -hh + cut), (hw, hh - cut),
             (hw - cut, hh), (-hw + cut, hh), (-hw, hh - cut), (-hw, -hh + cut))
    inner = ((-hw + cut, -hh + cut), (hw - cut, -hh + cut), (hw - cut, hh - cut), (-hw + cut, hh - cut))
    back = [V((px, y + py, z0)) for px, py in shape]
    front = [V((px, y + py, z0 + face * 0.008)) for px, py in shape]
    mid = [V((px, y + py, z0 + face * 0.008)) for px, py in inner]
    for i in range(8):
        j = (i + 1) % 8
        out = Vector(((back[i].co.x + back[j].co.x) * 0.5, ((back[i].co.y + back[j].co.y) * 0.5) - y, face * 0.5))
        add_face([back[i], back[j], front[j], front[i]], material, out, smooth=False)
    cap = Vector((0.0, 0.0, face))
    for a, b, c, d in ((front[0], front[1], mid[1], mid[0]), (front[2], front[3], mid[2], mid[1]),
                       (front[4], front[5], mid[3], mid[2]), (front[6], front[7], mid[0], mid[3])):
        add_face([a, b, c, d], material, cap, smooth=False)
    for a, b, m in ((front[1], front[2], mid[1]), (front[3], front[4], mid[2]),
                    (front[5], front[6], mid[3]), (front[7], front[0], mid[0])):
        add_face([a, b, m], material, cap, smooth=False)
    add_face([mid[0], mid[1], mid[2], mid[3]], material, cap, smooth=False)


def add_front_grille(flank, nose_z, y, material=TRIM, clear_above=None, top=None):
    """`top(z)`: the body's own top line at z (the cab-over bonnet): a measured grille band standing in the nose is
    lowered to stay under it — the band's height is the blob's z depth, which on a wreck's darkened sprite is the
    whole nose, and laid at the lamp height the band's top poked through the bonnet (car_paint/car_trim on Wreck 4,
    turn 507)."""
    if skipped("grille"):
        return
    half_nose = max(0.02, flank(nose_z + 0.01, y))
    rec = PART_INFO.get("grille") or {}
    gh = 0.0
    if len(rec.get("profile") or []) >= 2:
        gh = clamp((rec.get("z1", 0.05) - rec.get("z0", 0.0)) * length, 0.020, 0.10)
    else:
        gh = min(0.050, max(0.026, width * 0.050 * 1.8))
    if clear_above is not None and y - gh * 0.5 < clear_above + 0.003:
        y = clear_above + 0.003 + gh * 0.5
    if len(rec.get("profile") or []) >= 2:
        # The grille's own per-pixel outline: width and height from the mask, and a chrome finish when the
        # measured pixels are the bright slot rather than dark trim.
        gw = clamp(rec.get("width_max", rec.get("width", 0.2)) * width, 0.03, width * 0.55)
        gh = clamp((rec.get("z1", 0.05) - rec.get("z0", 0.0)) * length, 0.020, 0.10)
        gm = CHROME if rec.get("material") == "chrome" else material
        if top is not None:
            rows_ = [float(e[0]) for e in (rec.get("profile") or []) if len(e) >= 3]
            if rows_:
                tmin = min(top(-length * 0.5 + clamp(zf, 0.0, 1.0) * length) for zf in rows_)
                y = min(y, tmin - 0.0015 - gh * 0.5)
        # The grille's outline from the lit sprite is lopsided (the Wreck 4's ran -0.031..+0.038): pulled out to a
        # symmetric width row by row like every measured contour (turn 424).
        add_contour_part(symmetrize_profile(rec["profile"]), y, gh, gm, half_override=half_nose * 0.95)
        inner = clamp(gw / max(1e-4, (rec.get("width_max", 0.2) * width)), 0.6, 0.95)
        box((0.0, y, nose_z - 0.008), (gw * 0.72 * inner, max(0.007, gh * 0.18), 0.008), TRIM)
        return
    gw = min(width * 0.34, half_nose * 1.30)
    gh = min(0.050, max(0.026, width * 0.050 * 1.8))
    # The slab's back stands on the nose's end plane and the chrome strip stands proud of its face: centred at
    # nose_z - 0.002 the slab reached 4 mm into the body's nose cap and the strip lay inside the slab (turn 408).
    box((0.0, y, nose_z - 0.0005 - 0.006), (gw, gh, 0.012), material)
    box((0.0, y, nose_z - 0.0005 - 0.012 - 0.004), (gw * 0.80, max(0.008, gh * 0.20), 0.008), CHROME)


def rounded_rect_outline(half_w, y0, y1, radius, steps=3):
    """A rounded rectangle's outline in the (x, y) plane, anticlockwise from the bottom-right corner's arc: each
    corner is an arc of `steps` segments and the straight runs join the arcs."""
    r = max(0.0005, min(radius, half_w * 0.95, (y1 - y0) * 0.45))
    pts = []
    for cx, cy, a0 in ((half_w - r, y0 + r, -90.0), (half_w - r, y1 - r, 0.0),
                       (-(half_w - r), y1 - r, 90.0), (-(half_w - r), y0 + r, 180.0)):
        for k in range(steps + 1):
            a = math.radians(a0 + 90.0 * k / steps)
            pts.append((cx + math.cos(a) * r, cy + math.sin(a) * r))
    return pts


def add_front_ring(half_w, y0, y1, radius, thickness, z_face, proud, material=CHROME, steps=3):
    """A rounded-rectangular frame standing `proud` of a flat front face at z_face (the face turned towards -z):
    the chrome surround of a van's grille. Closed — front, back, inner and outer walls — so it is a solid."""
    outer = rounded_rect_outline(half_w, y0, y1, radius, steps)
    inner = rounded_rect_outline(max(0.002, half_w - thickness), y0 + thickness, y1 - thickness,
                                 max(0.0008, radius - thickness), steps)
    zf, zb = z_face - proud, z_face - 0.0004
    cy = (y0 + y1) * 0.5
    n = len(outer)
    for i in range(n):
        j = (i + 1) % n
        a0, a1, b0, b1 = outer[i], outer[j], inner[i], inner[j]
        quad((a0[0], a0[1], zf), (a1[0], a1[1], zf), (b1[0], b1[1], zf), (b0[0], b0[1], zf), material,
             (0.0, 0.0, -1.0))
        quad((a0[0], a0[1], zb), (a1[0], a1[1], zb), (b1[0], b1[1], zb), (b0[0], b0[1], zb), material,
             (0.0, 0.0, 1.0))
        quad((a0[0], a0[1], zb), (a1[0], a1[1], zb), (a1[0], a1[1], zf), (a0[0], a0[1], zf), material,
             ((a0[0] + a1[0]) * 0.5, (a0[1] + a1[1]) * 0.5 - cy, 0.0))
        quad((b0[0], b0[1], zb), (b1[0], b1[1], zb), (b1[0], b1[1], zf), (b0[0], b0[1], zf), material,
             (-(b0[0] + b1[0]) * 0.5, -((b0[1] + b1[1]) * 0.5 - cy), 0.0))


def rrect_face_fan(half_w, y0, y1, radius, z, material, outward=-1.0, steps=3):
    """A rounded-rectangle sheet at plane z, built as a fan from its centre: the dark backing of a grille. One sheet
    (no thickness) so it sits behind a frame without cutting into its wall."""
    pts = rounded_rect_outline(half_w, y0, y1, radius, steps)
    cy = (y0 + y1) * 0.5
    ring = [V((x, y, z)) for x, y in pts]
    centre = V((0.0, cy, z))
    n = len(ring)
    for i in range(n):
        add_face([centre, ring[i], ring[(i + 1) % n]], material, Vector((0.0, 0.0, outward)), smooth=False)


def add_van_nose(flank, nose_z, nose_top, bar_top_y, lamp_x=None, twin_lamp=False):
    """The nose of a bonneted delivery van (the Opel Blitz of the user's picture, turn 787): a tall grille in a
    chrome surround with horizontal bars, standing between two round headlamps, and a small indicator under each
    lamp. Everything rests on the body's own front face (`nose_z`, the loft's front cap) and stands only a few
    millimetres proud of it, so the plan the sprite draws is not stretched.

    The grille's parts are stacked in depth and never interpenetrate (the geometry audit counts two solids that
    pass through each other): the backing sheet sits in the middle of the frame's opening a hair inside its inner
    wall, the bars float just in front of it and are clipped to the opening's rounded corners."""
    if skipped("grille"):
        return
    y0 = bar_top_y + 0.009
    y1 = nose_top - 0.014
    gh = y1 - y0
    if gh < 0.045:
        return
    gy = (y0 + y1) * 0.5
    half_g = max(0.02, flank(nose_z, gy))
    gw = min(width * 0.20, half_g * 0.46)
    fr = clamp(gh * 0.080, 0.007, 0.012)
    radius = clamp(gh * 0.24, 0.010, 0.030)
    add_front_ring(gw, y0, y1, radius, fr, nose_z, 0.010, CHROME)
    in_hw = max(0.008, gw - fr)
    in_y0, in_y1 = y0 + fr, y1 - fr
    in_r = max(0.0008, radius - fr)
    rrect_face_fan(in_hw - 0.0003, in_y0 + 0.0003, in_y1 - 0.0003, in_r, nose_z - 0.0040, TRIM, outward=-1.0)
    bars = max(4, min(8, int(round((in_y1 - in_y0) / 0.022))))
    pitch = (in_y1 - in_y0) / float(bars)
    bar_t = pitch * 0.42
    for k in range(bars):
        by = in_y0 + pitch * (k + 0.5)
        lo, hi = by - bar_t * 0.5, by + bar_t * 0.5
        # The opening's half width over this bar: the rounded corners cut the top and bottom bars short.
        inset = 0.0
        for yy in (lo, hi):
            dy = min(yy - in_y0, in_y1 - yy)
            if dy < in_r:
                inset = max(inset, in_r - math.sqrt(max(0.0, in_r * in_r - (in_r - dy) ** 2)))
        half_b = in_hw - inset - 0.0006
        if half_b < 0.006:
            continue
        box((0.0, by, nose_z - 0.0064), (2.0 * half_b, bar_t, 0.0044), CHROME)
    d = clamp(gh * 0.52, 0.030, 0.086)
    r = d * 0.5
    ly = y0 + gh * 0.62
    ly_half = max(0.02, flank(nose_z, ly))
    # Twin round headlamps (`twin_lamp`, the 1959 coach the ambulance follows, turn 789): two smaller lamps side by
    # side where the single one stands, each with its own chrome socket; the pair is clamped inside the nose's own
    # half width and clear of the grille's frame.
    r_pair = r * 0.62
    step_pair = r_pair * 1.22
    reach_pair = step_pair + r_pair * 1.20
    if twin_lamp:
        lo_x = gw + fr * 0.5 + reach_pair + 0.004
        hi_x = max(0.02, ly_half - reach_pair - 0.002)
    else:
        lo_x = gw + fr * 0.5 + r * 0.92 + 0.006
        hi_x = max(0.02, ly_half - r * 1.25 - 0.002)
    lx = clamp(lamp_x if (lamp_x is not None and abs(lamp_x) > 0.0) else ly_half * 0.76, lo_x, hi_x)
    for side in (-1.0, 1.0):
        if twin_lamp:
            for k in (-1.0, 1.0):
                xx = side * (lx + k * step_pair)
                tube((xx, ly, nose_z - 0.0015), (xx, ly, nose_z - 0.0065), r_pair * 1.18, CHROME, sides=12,
                     cap=True)
                lamp_dome((xx, ly, nose_z - 0.0065), r_pair * 2.0, r_pair * 2.0, min(0.014, r_pair * 0.85), LAMP,
                          face=-1.0, sides=12)
        else:
            x = side * lx
            tube((x, ly, nose_z - 0.0015), (x, ly, nose_z - 0.0065), r * 1.22, CHROME, sides=14, cap=True)
            lamp_dome((x, ly, nose_z - 0.0065), d, d, min(0.016, r * 0.62), LAMP, face=-1.0, sides=14)
        # the indicator under the lamps stays where it was, below the pair's middle
        x_ind = side * (lx if not twin_lamp else lx)
        ir = max(0.008, d * 0.19)
        iy = y0 + gh * 0.17
        if iy - ir * 1.3 > bar_top_y + 0.003:
            tube((x_ind, iy, nose_z - 0.0015), (x_ind, iy, nose_z - 0.0045), ir * 1.35, TRIM, sides=10, cap=True)
            lamp_dome((x_ind, iy, nose_z - 0.0045), ir * 2.0, ir * 2.0, ir * 0.8, LAMP, face=-1.0, sides=10)


def add_fire_nose(nose_z, y0, y1, half_at, lamp_frac=0.28, lamp_cap=0.030, vertical_bars=False):
    """The fire engine's nose (the user's reference sheet, turn 793): a tall chrome-barred grille between two big
    round headlamps, above the chrome bumper. Built like the bonneted van's nose (add_front_ring + a dark backing
    sheet + chrome bars clipped to the opening's rounded corners, `lamp_dome` in a chrome socket) but sized from the
    room beside the grille: the truck's bonnet face is short and wide, so the lamps take the flanks and the grille
    the middle. The Cop Car (turn 803) uses the same nose with bigger lamps (`lamp_frac`/`lamp_cap`): its render
    draws two round headlamps that read as the car's face."""
    if skipped("grille"):
        return
    gh = y1 - y0
    if gh < 0.040:
        return
    gy = (y0 + y1) * 0.5
    half_nose = max(0.02, half_at(gy))
    lamp_r = clamp(gh * lamp_frac, 0.016, lamp_cap)
    lx = clamp(half_nose * 0.70, 0.03, max(0.03, half_nose - lamp_r * 1.30 - 0.004))
    gw = clamp(lx - lamp_r * 1.65 - 0.008, 0.05, half_nose * 0.55)
    fr = clamp(gh * 0.11, 0.007, 0.012)
    radius = clamp(gh * 0.28, 0.010, 0.028)
    add_front_ring(gw, y0, y1, radius, fr, nose_z, 0.010, CHROME)
    in_hw = max(0.008, gw - fr)
    in_y0, in_y1 = y0 + fr, y1 - fr
    in_r = max(0.0008, radius - fr)
    rrect_face_fan(in_hw - 0.0003, in_y0 + 0.0003, in_y1 - 0.0003, in_r, nose_z - 0.0040, TRIM, outward=-1.0)
    if vertical_bars:
        # Upright slats (the Cop Car's render): each one clipped to the opening's rounded corners top and bottom.
        nb = max(5, min(9, int(round(2.0 * in_hw / 0.018))))
        pitch = 2.0 * in_hw / float(nb)
        bar_t = pitch * 0.50
        for k in range(nb):
            bx = -in_hw + pitch * (k + 0.5)
            inset = 0.0
            for xx in (bx - bar_t * 0.5, bx + bar_t * 0.5):
                dx = in_hw - abs(xx)
                if dx < in_r:
                    inset = max(inset, in_r - math.sqrt(max(0.0, in_r * in_r - (in_r - dx) ** 2)))
            half_b = (in_y1 - in_y0) * 0.5 - inset - 0.0006
            if half_b < 0.006:
                continue
            box((bx, gy, nose_z - 0.0064), (bar_t, 2.0 * half_b, 0.0044), CHROME)
    else:
        bars = max(3, min(5, int(round((in_y1 - in_y0) / 0.020))))
        pitch = (in_y1 - in_y0) / float(bars)
        bar_t = pitch * 0.44
        for k in range(bars):
            by = in_y0 + pitch * (k + 0.5)
            lo, hi = by - bar_t * 0.5, by + bar_t * 0.5
            inset = 0.0
            for yy in (lo, hi):
                dy = min(yy - in_y0, in_y1 - yy)
                if dy < in_r:
                    inset = max(inset, in_r - math.sqrt(max(0.0, in_r * in_r - (in_r - dy) ** 2)))
            half_b = in_hw - inset - 0.0006
            if half_b < 0.006:
                continue
            box((0.0, by, nose_z - 0.0064), (2.0 * half_b, bar_t, 0.0044), CHROME)
    for side in (-1.0, 1.0):
        x = side * lx
        tube((x, gy, nose_z - 0.0015), (x, gy, nose_z - 0.0065), lamp_r * 1.20, CHROME, sides=14, cap=True)
        lamp_dome((x, gy, nose_z - 0.0065), lamp_r * 2.0, lamp_r * 2.0, min(0.014, lamp_r * 0.60), LAMP,
                  face=-1.0, sides=14)


def add_exhaust(flank, tail_z, side=1.0, material=CHROME, bumper=None):
    """Twin tailpipes, one per side: a single pipe on one side was the one decoration on the car that had no mirror.
    `bumper = (bar_y, bar_h, bulge)`: the rear bar's D-section. A pipe at the bar's height stood through its face
    (bumper/chrome on every three-box car, turn 416): it now starts on the bar's own face where it shows, and a pipe
    the bar hides altogether is skipped."""
    if skipped("exhaust"):
        return
    r = max(0.008, width * 0.019)
    y = base + r + 0.006
    x = max(0.02, flank(tail_z - 0.02, y) * 0.52)
    z0 = tail_z + 0.0004
    if bumper is not None:
        by, bh, bulge = bumper
        hb = max(1e-4, bh * 0.5)
        lo, hi = (y - r) - by, (y + r) - by
        if lo < hb and hi > -hb:
            # the bar's face at the height nearest its centre within the pipe's own span (the deepest point the
            # pipe's back disc has to clear)
            dy = 0.0 if lo <= 0.0 <= hi else (lo if lo > 0.0 else hi)
            face = bulge * math.sqrt(max(0.0, 1.0 - min(1.0, abs(dy) / hb) ** 2))
            z0 = max(z0, tail_z + face + 0.0004)
    tip = tail_z + 0.007
    if tip - z0 < 0.0012:
        return
    for s in (-1.0, 1.0):
        # The pipe starts just outside the tail plane: it used to run 34 mm inside the body, through the tail cap
        # face (car_chrome/car_paint, turn 405).
        tube((s * x, y, z0), (s * x, y, tip), r, material, sides=6)


def add_wipers(points, material=TRIM, surface=None, warp=None):
    """Two windscreen wipers resting on the screen's own rake: slim blades laid as tubes along the glass, one per
    side, angled a little off the screen's bottom edge. `points` are the screen's two ends (cowl to roof) so a blade
    follows the same curve the glass does instead of cutting through it. `surface(z, x)` is the glass's own wall: a
    blade laid as one tube across the curved screen sagged under it and cut the pane (glass/trim, turn 405), so it
    is sampled along the wall and lifted on the screen's normal (`rest_on_surface`)."""
    if skipped("wipers"):
        return
    if len(points) < 2:
        return
    (ax, ay, az), (bx, by, bz) = points[0], points[-1]
    half_x = max(0.02, abs(bx))
    r = max(0.0035, width * 0.006)
    for side in (-1.0, 1.0):
        x_in = side * half_x * 0.14
        x_out = side * half_x * 0.72
        t0, t1 = 0.10, 0.26
        if surface is None:
            p0 = (x_in, lerp(ay, by, t0) + 0.004, lerp(az, bz, t0))
            p1 = (x_out, lerp(ay, by, t1) + 0.004, lerp(az, bz, t1))
            tube(p0, p1, r, material, sides=4, cap=True)
            continue
        # The blade follows the screen the way the glass panel does: the row parameter z is the pane's own row, the
        # vertex stands at z + warp(x, z) and its height is the wall's at the *unwarped* row, so a bowed screen's
        # blade lands on the pane and not on the wall behind it.
        def screen_pt(xx, zz):
            # The blade reads the wall where the warped screen really is (the bow moves a corner's z, and the wall's
            # y at that z is the higher rake of the ring that lands there) — the same reading its glass pane takes
            # with `follow` (turn 838: without it the pane rose off the blades and the glass/trim audit caught them).
            zz_w = zz + (warp(xx, zz) if warp is not None else 0.0)
            yy = surface(zz_w, abs(xx))
            return Vector((xx, yy, zz_w))

        axis = []
        for k in range(5):
            s = k / 4.0
            x = lerp(x_in, x_out, s)
            z = lerp(lerp(az, bz, t0), lerp(az, bz, t1), s)
            ex = max(1e-4, abs(x_out - x_in) * 0.05)
            ez = 0.002
            n = (screen_pt(x + ex, z) - screen_pt(x - ex, z)).cross(screen_pt(x, z + ez) - screen_pt(x, z - ez))
            if n.length < 1e-12:
                n = Vector((0.0, 1.0, 0.0))
            n.normalize()
            if n.y < 0.0:
                n = -n
            lift = n * (0.0022 + r + 0.0006)
            if lift.y < 0.0022 + r + 0.0008:
                # The pane is lifted along its own normal, which over the crowned rail leans far from the vertical
                # (turn 831): a blade lifted along a tilted normal dipped into the glass (Hachura 49, Trance-Am 62).
                lift = Vector((lift.x, 0.0022 + r + 0.0008, lift.z))
            axis.append(screen_pt(x, z) + lift)
        # One tube through the chain, not a chain of capped tubes: every joint of two capped tubes put two caps face
        # to face in the same plane (duplicated triangles, turn 521).
        poly_tube(axis, r, material, sides=4, cap=True)


def side_door_seams():
    """(side, z, width) of every side door's gap line. The seam goes on the side the game's own table puts the door
    on: the Bus has two doors on its left and one on its right, the Medicar one per side at different points and a
    pair of back doors — mirroring every span would draw a gap where the sprite has a plain flank.

    A door that starts at the very nose (the Karma Bus's front door) puts its gap line past the end plane, standing
    in front of the body and through the bumper bar (car_bumper/car_trim, turn 457): the seam stays on the body's
    own flank. Two doors that share an edge (the front and the rear of a four-door body meet on their pillar — their
    spans are cut at the same z) would otherwise give the same gap line twice, face on face (duplicated triangles,
    turn 521)."""
    seam_w = max(0.003, length * 0.004)
    out = []
    seen = set()
    for span in DOORS:
        if span.get("rear") or not span.get("side"):
            continue
        side = span["side"]
        for z in (span["z0"], span["z1"]):
            z = clamp(z, -(length * 0.5) + 0.0008, length * 0.5 - seam_w - 0.0008)
            key = (side, round(z, 4))
            if key in seen:
                continue
            seen.add(key)
            out.append((side, z, seam_w))
    return out


def add_door_seams(flank, y0, y1, material=TRIM, offset=0.0030, steps=6, top=None, bottom=None):
    """The panel gaps at each side door's two ends: a slim dark line down the flank from the sill to the belt.
    The doors are faces of the body itself (there is no separate door panel to see), so the seam is what says where
    the door is — the art draws the same line.

    The offset is the clearance a detail needs from the wall's own surface, and on a twisted loft quad the wall's
    kink runs diagonally through the seam's 3.6 mm width: read at 0.6 mm the seam cut the paint on 13 of the 83 cars
    (240 pairs), at 1.8 mm on 2 (car_017 25, car_041 8) — so the 3 mm of turn 858 stands (measured, R3 rejected)."""
    if skipped("seams"):
        return
    for side, z, seam_w in side_door_seams():
        # The seam runs above the wheel arch when the door's edge sits over one: a gap line drawn down to the
        # sill inside the opening ended up in the middle of the tyre.
        low = max(arch_low_at(z) or y0, arch_low_at(z + seam_w) or y0) + 0.002
        high = y1
        if bottom is not None:
            low = max(low, bottom(z), bottom(z + seam_w))
        if top is not None:
            # The seam stops where the flank's wall ends (the lid edge): on a crowned section the wall's top is
            # below the un-crowned height, and a line running on over the lid looked up a width that is no
            # longer the wall's (turn 405).
            high = min(high, top(z), top(z + seam_w))
        if low >= high - 0.004:
            continue
        # Both columns follow the flank at their own z (the seam's far edge used the near column's x, which cut
        # into the panel wherever the body narrowed behind the seam) and the rows follow the curve (turn 398).
        steps = max(steps, 12)
        for k in range(steps):
            ya = lerp(low, high, k / steps)
            yb = lerp(low, high, (k + 1) / steps)
            quad((side * (flank(z, ya) + offset), ya, z), (side * (flank(z, yb) + offset), yb, z),
                 (side * (flank(z + seam_w, yb) + offset), yb, z + seam_w),
                 (side * (flank(z + seam_w, ya) + offset), ya, z + seam_w), material, (side, 0.0, 0.0))


def add_mud_flaps(flank, axle_z, radius, material=TRIM, flank_plain=None):
    """A rubber mud flap behind each rear wheel (vans, buses, trucks): a flat plate from the arch's trailing edge
    down towards the road, just behind the tyre."""
    if skipped("mudflaps"):
        return
    w = max(0.012, radius * 0.62)
    h = max(0.03, radius * 1.10)
    # Behind the arch, not at 1.02 x the tyre: the arch is ARCH_RADIUS x the wheel, so the flap hung inside the
    # opening and its plate crossed the tyre.
    z_front = axle_z + radius * ARCH_RADIUS + 0.006
    z = z_front + w * 0.5
    tail = length * 0.5 - 0.002
    if z + w * 0.5 > tail:
        # Behind the end plane is outside the body: a bus's or a van's rear wheel sits right at the tail and the
        # flap ran into the bumper bar (bumper/trim, turn 416). Cut the flap short of the tail.
        w = tail - z_front
        if w < 0.012:
            return
        z = z_front + w * 0.5
    # The plate's x is the flank's widest point over the flap's own height range, not the flank at its mid height:
    # the barrel flank bulges out above the mid height and the body's paint ran through the plate's top
    # (car_paint/car_trim on the vans, turn 434).
    y_mid = base + radius * 0.55
    ys_f = [y_mid - h * 0.5 + h * k / 12.0 for k in range(13)]
    zs_f = [z - w * 0.5, z, z + w * 0.5]
    xs_f = [flank(zz, y) for zz in zs_f for y in ys_f if y >= base + 0.002]
    if flank_plain is not None:
        # The arch lip stands 6.4 mm proud of the flank on its outer band: the flap sits outside the lip too, or the
        # lip's paint band ran through the flap's front face (paint/trim on the Bus, turn 457).
        xs_f += [flank_plain(zz, y) for zz in zs_f for y in ys_f if y >= base + 0.002]
        x_outer = (max(xs_f) if xs_f else flank(z, y_mid)) + 0.0072
    else:
        x_outer = (max(xs_f) if xs_f else flank(z, y_mid)) + 0.0040
    for side in (-1.0, 1.0):
        box((side * (x_outer + 0.0005 + 0.003), y_mid, z), (0.006, h, w), material)


def add_aerial(roof_z, roof_top, x, height=None, material=TRIM):
    """A whip aerial on the roof's rear edge (vans and wagons carry one; the art draws it as a hair line)."""
    if skipped("aerial"):
        return
    h = height if height is not None else max(0.10, width * 0.30)
    r = max(0.0035, width * 0.0055)
    tube((x, roof_top - 0.002, roof_z), (x - 0.012, roof_top + h, roof_z - 0.02), r, material, sides=5)


roof_half = max(0.02, max(smoothed) * TUB_NARROW)
roof_z0 = -length * 0.25
roof_z1 = length * 0.25


def dome_section(half, y_bottom, y_top, top_scale=0.45, sill=0.72, shoulder=0.42, arc=8):
    """A closed cross-section shaped like an egg: widest at `shoulder` of the height, a rounded crown `top_scale` x
    the half width, tucked under to `sill` at the bottom. rounded_section is a box with rounded top corners — its
    flank is vertical from the sill to the shoulder — which on a Beetle reads as a hatbox; the Beetle's widest point
    is around mid height, so its section has no vertical flank at all."""
    h = max(y_top - y_bottom, 1e-4)
    cy = y_bottom + h * shoulder
    crown_half = half * top_scale
    sill_half = half * sill
    raw = []
    for i in range(arc + 1):  # the right flank, from the sill up to the widest point
        ang = math.pi * 0.5 * i / arc
        raw.append((half * (sill + (1.0 - sill) * math.sin(ang)), y_bottom + (cy - y_bottom) * math.sin(ang)))
    for i in range(1, arc + 1):  # the shoulder up to the crown
        ang = math.pi * 0.5 * i / arc
        raw.append((crown_half + (half - crown_half) * math.cos(ang), cy + (y_top - cy) * math.sin(ang) ** 0.9))
    raw.append((0.0, y_top))
    raw += [(-x, y) for x, y in reversed(raw[:-1])]
    # The floor is three faces wide, like rounded_section's: only the outer pair are cut at the wheel arch.
    raw += [(-sill_half * 0.55, y_bottom), (sill_half * 0.55, y_bottom)]
    out = []
    for x, y in raw:
        dx, dy = x, y - cy
        d = math.hypot(dx, dy) or 1.0
        out.append(((x, y), (dx / d, dy / d, 0.0), -1))
    return out


def loft_dome(stations, material_of, arches=(), cap=True, offset_x=0.0, cap_material=PAINT, section_of=None,
              extra_levels=(), warp_z=None, centre_of=None, sections_out=None):
    """loft() for a body whose roof line and crown width change along it: each station is
    (z, half_width, y_bottom, y_top, top_scale). A Beetle's dome is one closed loft from the bonnet to the rear
    bumper — its crown is narrow at the ends and wide over the cabin — which a single top_scale cannot say.

    `extra_levels` and `warp_z` are loft()'s: the height bands whose faces the material function tells apart (the
    side glass of a bubble canopy sits between the belt and the roof rail), and the curved edge of a section.
    `centre_of(z)` is `offset_x` per station for a part whose own centre line moves along the body (a mudguard
    whose outer face follows the sprite's outline row by row, see build_beetle's fenders): the cap fans from each
    end ring's own centre and the arch clip carries the centre with the vertex's z."""
    def band_levels(y_bottom, y_top):
        return clamp_band_levels(y_bottom, y_top, extra_levels)

    def band_at(y, levels):
        for j in range(len(levels) - 1):
            if levels[j] - 1e-6 <= y <= levels[j + 1] + 1e-6:
                return j
        return -1

    stations = arch_stations(stations, arches)
    _wcode = getattr(warp_z, "__code__", None) if warp_z else None
    _w3 = _wcode is not None and _wcode.co_argcount >= 3
    rings = []
    for z, half, y_bottom, y_top, top_scale in stations:
        y_nom = y_bottom
        if arches:
            low = arch_low_at(z, arches)
            if low is not None and low > y_bottom:
                y_bottom = min(low, y_top - 0.006)
        y_cut = y_bottom
        if _arch_pinch:
            y_nom = y_cut
        if section_of is not None:
            code = getattr(section_of, "__code__", None)
            names = (code.co_varnames[:code.co_argcount + getattr(code, "co_kwonlyargcount", 0)]
                     if code is not None else ())
            if "y_cut" in names:
                section = section_of(half, y_nom, y_top, top_scale, y_cut=y_cut)
            else:
                section = section_of(half, y_cut, y_top, top_scale)
        else:
            radius = min(half * 0.45, (y_top - y_nom) * 0.45)
            section = rounded_section(half, y_nom, y_top, radius, top_scale, arc=8, y_cut=y_cut)
        if sections_out is not None:
            sections_out.append(section)
        cx = offset_x if centre_of is None else centre_of(z)
        rings.append((z, section,
                      [V((p[0] + cx, p[1],
                          z + (warp_z(p[0] + cx, z, p[1]) if _w3 else warp_z(p[0] + cx, z) if warp_z else 0.0)))
                       for p, _n, _t in section],
                      band_levels(y_bottom, y_top), cx))
    for i in range(len(rings) - 1):
        z0, sec0, vs0, lv0, c0 = rings[i]
        z1, sec1, vs1, _lv1, c1 = rings[i + 1]
        z_mid = (z0 + z1) * 0.5
        c_mid = (c0 + c1) * 0.5
        for k in range(len(sec0)):
            k2 = (k + 1) % len(sec0)
            (p0, n0, t0), (p1, n1, t1) = sec0[k], sec0[k2]
            (q0, _m0, _t2), (q1, _m1, _t3) = sec1[k], sec1[k2]
            y_mid = (p0[1] + p1[1] + q0[1] + q1[1]) * 0.25
            x_mid = (p0[0] + p1[0] + q0[0] + q1[0]) * 0.25 + c_mid
            n_mid = Vector(((n0[0] + n1[0]) * 0.5, (n0[1] + n1[1]) * 0.5, 0.0))
            hw_mid = max(abs(p[0]) for p, _n, _t in sec0 + sec1)
            outboard = abs(x_mid - c_mid) > hw_mid * 0.55
            mat_face = material_of(z_mid, y_mid, n_mid, band_at(y_mid, lv0), x_mid)
            # The arch is cut out of the quad by clipping it to the circle's own 18-gon, as `loft()` does: dropping
            # whole faces left a staircase whose edge stood inside the circle and crossed the liner drum's facets
            # (car_paint/car_trim on the Bug and the Big Bug's body dome, turn 444).
            if arches and warp_z is None and (abs(n_mid.x) > 0.42 or outboard):
                kept, removed = _clip_quad_to_arches(p0, p1, q0, q1, z0, z1, arches)
                if not kept:
                    BODY.last_arch_cuts.append((min(z0, z1) - 0.002, max(z0, z1) + 0.002))
                    continue
                if removed:
                    for poly in kept:
                        pv = []
                        for zz, yy in poly:
                            xx, _qy, _qz = _quad_unmap((zz, yy), p0, p1, q0, q1, z0, z1)
                            cx_zz = lerp(c0, c1, min(1.0, max(0.0, (zz - z0) / (z1 - z0)))) if z1 != z0 else c_mid
                            pv.append((xx + cx_zz, yy, zz))
                        vert_of = {}
                        for tri in _fan_triangles(pv):
                            vs = []
                            for q in tri:
                                if q not in vert_of:
                                    vert_of[q] = V(q)
                                vs.append(vert_of[q])
                            add_face(vs, mat_face, n_mid)
                    continue
            loft_quad(vs0[k], vs0[k2], vs1[k2], vs1[k], p0, p1, q1, q0, mat_face, n_mid)
    if cap:
        for end in (0, len(rings) - 1):
            z, sec, vs, _lv, c_end = rings[end]
            outward = Vector((0.0, 0.0, -1.0 if end == 0 else 1.0))
            centre = V((c_end, sum(p[1] for p, _n, _t in sec) / len(sec), z))
            for k in range(len(sec)):
                k2 = (k + 1) % len(sec)
                add_face([centre, vs[k], vs[k2]], cap_material, outward, smooth=False)


def smooth_profile(points, x):
    """The monotone cubic (Fritsch-Carlson) through (x, y) points: a rounded body's top line with no kinks and no
    overshoot between the control points."""
    xs = [p[0] for p in points]
    ys = [p[1] for p in points]
    n = len(points)
    if x <= xs[0]:
        return ys[0]
    if x >= xs[-1]:
        return ys[-1]
    d = [(ys[i + 1] - ys[i]) / (xs[i + 1] - xs[i]) for i in range(n - 1)]
    m = [d[0]] + [0.0] * (n - 2) + [d[-1]]
    for i in range(1, n - 1):
        if d[i - 1] * d[i] > 0.0:
            m[i] = 2.0 * d[i - 1] * d[i] / (d[i - 1] + d[i])
    i = max(k for k in range(n - 1) if xs[k] <= x)
    span = xs[i + 1] - xs[i]
    t = (x - xs[i]) / span
    t2, t3 = t * t, t * t * t
    return ((2.0 * t3 - 3.0 * t2 + 1.0) * ys[i] + (t3 - 2.0 * t2 + t) * span * m[i] +
            (-2.0 * t3 + 3.0 * t2) * ys[i + 1] + (t3 - t2) * span * m[i + 1])


FENDER_BUMP_POWER = 0.15


def build_beetle():
    """The one-volume Beetle: one dome from the bonnet over the cabin and down the fastback tail, with fenders
    standing proud over the wheels and a round headlight on each front fender.

    The sprite is the plan only. Its rows give the top line's own stations (bonnet, windscreen, roof, rear window,
    tail — tools/cars/spritescan.py sections), and the dome is what a Beetle's side elevation is: no separate boot, no flat
    roof slab, no upright greenhouse on a tube. The three-quarter view is where the old three-box body read as a
    van, so the roof and the tail are the whole point of that profile."""
    prof = spec.get("profile") or {}
    car_height = clamp(passenger_car_height(width, prof.get("height", 0.88)), 0.20, 0.42)
    body_h = car_height - base
    belt = base + body_h * prof.get("belt", 0.60)
    top_scale = prof.get("top_scale", 0.38)

    BODY.belt_line = belt

    glass = spec.get("glass") or {}
    art_rows = float(art_h)

    def row(r):
        return r / art_rows

    roof_rows = glass.get("roof") or [int(art_rows * 0.39), int(art_rows * 0.81)]
    ws_rows = glass.get("windscreen") or [roof_rows[0] - int(art_rows * 0.05), roof_rows[0]]
    rw_rows = glass.get("rear_window") or [roof_rows[1], roof_rows[1] + int(art_rows * 0.04)]
    ws_base, roof_front = row(ws_rows[0]), row(roof_rows[0])
    roof_back, rw_base = row(roof_rows[1]), row(rw_rows[1])
    # The top line, as fractions of the body's own height above the sill, from the nose (0) to the tail (1). Between
    # the measured bands a Beetle's dome is round: it comes up out of the bonnet, peaks a little behind the middle
    # (the cabin is forward of it) and runs down the long tail to the rear bumper.
    peak = clamp((roof_front + roof_back) * 0.5, roof_front + 0.05, roof_back - 0.05)
    top_line = [(0.00, 0.36), (ws_base * 0.34, 0.49), (ws_base * 0.72, 0.57), (ws_base, 0.63),
                (roof_front, 0.90), (peak, 1.00), (roof_back, 0.88), (rw_base, 0.72),
                (lerp(rw_base, 1.0, 0.50), 0.57), (1.00, 0.33)]

    def z_of_frac(f):
        return -length * 0.5 + length * f

    def z_frac(z):
        return (z + length * 0.5) / length

    def top_at(z):
        return base + body_h * clamp(smooth_profile(top_line, z_frac(z)), 0.20, 1.0)


    BODY.dome_surface = top_at

    def dome_half_at_height(z, y):
        """How wide the dome is at height y: the section's own width (dome_section: an egg widest at the shoulder,
        crown = top_scale of the half width), so a part placed on the dome can be clamped to the body there."""
        hw = half_at(z)
        yb = base + (abs(z) / (length * 0.5)) ** 3 * body_h * 0.10
        yt = max(top_at(z), yb + 1e-4)
        h = yt - yb
        cy = yb + h * 0.42
        crown = hw * top_scale
        if y <= cy:
            t = max(0.0, min(1.0, (y - yb) / max(cy - yb, 1e-6)))
            return hw * (0.72 + 0.28 * t)
        sfrac = max(0.0, min(1.0, (y - cy) / max(yt - cy, 1e-6))) ** (1.0 / 0.9)
        return crown + (hw - crown) * math.sqrt(max(0.0, 1.0 - sfrac * sfrac))

    BODY.dome_half_at_height = dome_half_at_height

    wheel_radius = car_wheel_radius()
    arch_radius = wheel_radius * ARCH_RADIUS
    arches = [(z_front_wheel, wheel_radius, arch_radius), (z_rear_wheel, wheel_radius, arch_radius)]
    BODY.arch_circles[:] = arches

    # The body is the sprite's plan a little inside it: the fenders are what reaches the silhouette over the wheels.
    body_scale = 0.97
    # The Beetle's body is one smooth hull: the plan's outline is wider over the axles only because the mudguards
    # stand there (the Bug's 7% wider, the Big Bug's 36%), and lofting the outline station by station made the flank
    # wave in and out between the wheel and the cabin — the "peanut" the sprite draws is fenders, not bodywork. So
    # the body is held to the cabin's own width (+8% for the shoulder) and the fenders below reach the outline.
    BODY.cabin_half = min(half_width_at(z_of_frac(r / art_rows)) for r in range(int(roof_rows[0]), int(roof_rows[1]) + 1))
    body_cap = BODY.cabin_half * 1.08
    # The dome's own plan: the sprite's rows at the nose and the tail, where the dome IS the silhouette (the
    # Big Bug's last six rows are 16, 16, 20, 20, 36, 36 art px against the 25 stations' 36 -> 16 in one station,
    # so the dome ran 2..4 px wide over its last four rows and the tail cap was a wedge, turn 748). Inside the
    # fender spans the rows are the mudguards' width and the cap holds the body to the cabin's own.
    def plan_half(z):
        return outline_half_at(z) if len(row_half_widths) >= 2 else half_width_at(z)

    def half_at(z):
        return max(0.02, min(plan_half(z), body_cap) * body_scale)

    door_edges = [edge for span in DOORS for edge in (span["z0"], span["z1"])]
    # A ring on the outline's own row boundaries at both ends (the six rows either side) so the taper steps with
    # the art instead of chording 4 rows of it.
    _end_rings = [stations_z[0] + length * k / float(art_h - 1) for k in range(1, 7)] \
        + [stations_z[-1] - length * k / float(art_h - 1) for k in range(1, 7)]
    zs = sorted(set(round(z, 5) for z in
                    ([stations_z[0] + (stations_z[-1] - stations_z[0]) * i / 26.0 for i in range(27)] + door_edges
                     + _end_rings + [-length * 0.5 + 0.004, length * 0.5 - 0.004])))
    stations = []
    for z in zs:
        # The sill lifts at both ends: the nose and the tail hang over the bumpers instead of dragging a flat pan.
        end_lift = (abs(z) / (length * 0.5)) ** 3 * body_h * 0.10
        stations.append((z, half_at(z), base + end_lift, top_at(z), top_scale))

    beetle_roof_rail = belt + (car_height - belt) * 0.72
    z_ws0, z_wf = z_of_frac(ws_base), z_of_frac(roof_front)
    z_rb, z_rw1 = z_of_frac(roof_back), z_of_frac(rw_base)
    # The dome's flat top (the roof between the two screens) is the roof plate bake_plan_uv gives the roof colour.
    BODY.roof_plates.append((car_height, z_wf, z_rb))
    # The dome's glass from the sprite's own measured plan (tools/spritescan.SpriteParts._glass_band): how wide each
    # screen is and how far its corners round, and the door windows framed inside the cabin.
    b_ws_half, b_ws_cf, b_ws_cr, b_ws_hf, b_ws_hr = glass_band_params(glass, "windscreen_band")
    b_rw_half, b_rw_cf, b_rw_cr, b_rw_hf, b_rw_hr = glass_band_params(glass, "rear_band")

    def body_material(z, y, n, band, x=0.0):
        # The dome is paint (the sprite's texture goes on it); the glass is its own layer of panels over it.
        if y <= base + body_h * 0.10:
            return TRIM
        if abs(n.x) > 0.5:
            span = door_at(n.x, z)
            if span is not None and y <= belt:
                return DOOR_FIRST + span["index"]
        return PAINT

    loft_dome(stations, body_material, arches, section_of=dome_section)
    # The rings the loft really built: loft_dome inserts its arch-circle stations and clamps the sill inside an
    # arch, so a part laid on the dome from `stations` alone can sit a millimetre or two inside the mesh.
    dome_rings = []
    for z_r, half_r, bot_r, top_r_, ts_r in arch_stations(stations, arches):
        if arches:
            low_r = arch_low_at(z_r, arches)
            if low_r is not None and low_r > bot_r:
                bot_r = min(low_r, top_r_ - 0.006)
        dome_rings.append((z_r, half_r, bot_r, top_r_, ts_r))

    def beetle_section_of(station):
        return dome_section(station[1], station[2], station[3], station[4])

    dome_sections = [beetle_section_of(r) for r in dome_rings]

    def flank(z, y):
        # The dome's own rings and sections (the loft's chords, twist included): the analytic `dome_half_at` sits up
        # to a millimetre inside the mesh's chord on the coarse dome stations, and the door handle's skirt cut the
        # paint there (car_paint_door/car_trim on the Big Bug, turn 461).
        return loft_surface_half(dome_rings, dome_sections, z, y)

    def beetle_allow(z, z0, z1, half_frac, cf, cr, half_front=0.0, half_rear=0.0):
        span = max(1e-4, z1 - z0)
        taper = band_half_at(half_frac, half_front, half_rear, (z - z0) / span)
        half_x = (taper * 0.92 * half_at(z) if half_frac > 0.0 else half_at(z))
        allow = half_x
        if cf > 0.001:
            allow = min(allow, glass_round_allow(half_x, min(cf * span, span * 0.22, half_x * 0.45), z - z0, span))
        if cr > 0.001:
            allow = min(allow, glass_round_allow(half_x, min(cr * span, span * 0.22, half_x * 0.45), z1 - z, span))
        return max(1e-4, allow)

    ws1 = lerp(z_ws0, z_wf, 0.78)
    rw0 = lerp(z_rw1, z_rb, 0.80)
    # A split windscreen (the Bug's, the Big Bug's) is two panes either side of the painted pillar, not one sheet
    # with a bar on it (turn 527).
    ws_split = split_pillar_half(glass) if glass.get("windscreen_split") else 0.0
    add_screen_glass_panel(dome_rings, beetle_section_of, z_ws0, ws1,
                           lambda z: beetle_allow(z, z_ws0, ws1, b_ws_half, b_ws_cf, b_ws_cr, b_ws_hf, b_ws_hr),
                           GLASS, split=ws_split)
    add_screen_glass_panel(dome_rings, beetle_section_of, rw0, z_rw1,
                           lambda z: beetle_allow(z, rw0, z_rw1, b_rw_half, b_rw_cf, b_rw_cr, b_rw_hf, b_rw_hr),
                           GLASS)
    pillar_z = max(0.014, length * 0.055)
    b_win_low = belt + (beetle_roof_rail - belt) * 0.06
    b_win_hi = beetle_roof_rail - (beetle_roof_rail - belt) * 0.08
    for span in DOORS:
        if not span.get("side") or span.get("rear"):
            continue
        z0 = max(span["z0"], z_wf + pillar_z)
        z1 = min(span["z1"], z_rb - pillar_z * 0.5)
        if z1 - z0 < length * 0.02:
            continue
        margin = min(max(0.008, length * 0.012), (z1 - z0) * 0.18)
        radius = min(max(0.010, (b_win_hi - b_win_low) * 0.30), (z1 - z0) * 0.18)
        add_side_glass_panel(dome_rings, beetle_section_of, z0, z1, b_win_low, b_win_hi, margin, radius,
                             span["side"], DOOR_GLASS_FIRST + span["index"])

    BODY.window_top = belt + (car_height - belt) * 0.55
    BODY.cabin_half = half_at(0.0) * 0.82

    # The dark inside of the body (an open door looks into the car, not through it) and the floor pan.
    if DOORS:
        door_z0 = min(span["z0"] for span in DOORS)
        door_z1 = max(span["z1"] for span in DOORS)
        int_y0 = base + body_h * 0.34 - body_h * 0.28
        int_y1 = max(int_y0 + 0.03, base + body_h * 0.34 + body_h * 0.28)
        # The door is cut on face midpoints (`body_material`: y <= belt), so the panel's own top band reaches one
        # dome ring higher than the belt — the first ring vertex over it. A ceiling at the belt left the doorway's
        # top row looking through the dome (the Big Bug, turn 936): the shell rises to that ring.
        _int_cap = int_y1
        for _r, _sec in zip(dome_rings, dome_sections):
            if door_z0 - 1e-4 <= _r[0] <= door_z1 + 1e-4:
                _above = [p[1] for p, _n, _t in _sec if p[1] > int_y1 + 1e-4]
                if _above:
                    _int_cap = max(_int_cap, min(_above) + 0.001)
        int_y1 = _int_cap

        def beetle_int_half(z):
            # The egg dome is narrower at the sill than at the shoulder: the box's lower corner stood out of the
            # flank (car_paint_door/car_trim on the Bug, turn 444), so the shell is cut to the narrowest wall over
            # its own height.
            vals = [flank(z, int_y0 + (int_y1 - int_y0) * k / 8.0) for k in range(9)]
            return max(0.02, min(vals) * 0.94)

        door_interior(door_z0, door_z1, half_at(0.0) * 0.8, int_y0, int_y1, half_at=beetle_int_half)
    add_floor_pan(max(smoothed) * body_scale, 0.80, 0.74, arches, flank=flank)

    # Fenders: a rounded mudguard over each wheel, standing out to the sprite's own silhouette. The front pair is
    # the longer one — a Beetle's front fender carries the headlight and runs to the bumper. 0.049 of the width
    # (was 0.052): the Bug's wing is only 6 mm wider than its dome at the axle, and 0.052 put its inner wall 1.5 mm
    # too deep — it grazed the dome's trim band (4 car_paint/car_trim crossing pairs, turn 639); 0.046 gives the
    # same plan silhouette and no crossing, 0.043 starts to lose the silhouette.
    fender_half = max(0.020, width * 0.049)

    def fender_bump(along):
        """The mudguard's own profile along its length: at the mudguard's width over almost all of it and rounded at
        the two tips. The old cos**0.35 curve tapered from the axle outwards, so a long mudguard was narrower than
        the sprite's outline over two thirds of the band the art draws wide (turn 635)."""
        return max(0.0, math.cos(min(abs(along), 1.0) * math.pi * 0.5)) ** FENDER_BUMP_POWER

    def outline_at(z):
        """The sprite's own half width at z, row by row (`outline_half_at`): the mudguards are the widest thing
        the art draws (the Big Bug's 76 px band over the wings against the 56 the cabin rows hold), and the 25
        stations — a median over six rows — read the band one or two art px narrow and the round nose two rows
        wide. `half_width_at` stays the body's own plan."""
        if len(row_half_widths) >= 2:
            return max(0.02, outline_half_at(z) * OUTLINE_FRAC)
        return max(0.02, half_width_at(z))

    def fender(axle_z, span_front, span_rear, top_frac, side):
        reach = outline_at(axle_z) * 0.995
        # The mudguard has to start inside the flank and stop at the sprite's outline. On the Bug the default width
        # already does (the body reaches nearly as far as the fender); on a sprite whose body is pinched at the cabin
        # the fender is as wide as the gap it has to bridge, or it hangs in the air beside the body.
        half_w = max(fender_half, (reach - half_at(axle_z)) * 0.5 + 0.012)

        def fender_at(z):
            """The mudguard's centre and half width at z: its outer face sits on the sprite's own outline row by
            row (`outline_at`), its inner face inside the dome (`half_at`). The old mudguard held one centre line
            at the axle's reach, so at the round nose — three rows of 16..20 art px — its tapering tip stood as a
            stub 9 px outside the art, and over the wings the stations' width left it 2 px short (turn 748)."""
            along = (z - axle_z) / (span_front if z > axle_z else span_rear)
            outer = outline_at(z) * 0.995
            half = max(0.006, half_w * fender_bump(along))
            body = half_at(z) - 0.004  # the dome's own flank at this row
            if outer - 2.0 * half > body:
                # The wing would hang beside the dome: bridge the gap to the outline.
                half = max(0.006, (outer - body) * 0.5)
            return side * (outer - half), half

        stations_f = []
        # Seven stations across the mudguard (was nine): the profile is a smooth arc and the trim is small at the
        # game's scale, so two rings only added triangles without changing the silhouette.
        for i in range(7):
            t = i / 6.0
            z = axle_z - span_rear + (span_front + span_rear) * t
            along = (z - axle_z) / (span_front if z > axle_z else span_rear)
            _centre, half = fender_at(z)
            y_top = base + body_h * (top_frac - 0.10 * abs(along) ** 2.5)
            # The mudguard stands on the dome's own flank, not on the sill: from the sill up to the shoulder the body
            # is narrower than the wing's inner wall, so the wing's lower ends hung beside the body as a free
            # wall — the skirt around each wheel (turn 700). 0.20 of the body height is where the dome's flank is
            # still wider than the wing's inner edge on both beetles.
            stations_f.append((z, half, base + body_h * 0.20, y_top, 0.70))
        with forced_panel_uv():
            # The mudguard's lower edge follows the wheel arch: a U-tunnel down to the sill ran its side walls
            # through the tyre on both sides.
            # The mudguard is a small round arch: a four-step section (21 points) is the same curve at the scale
            # the wing is seen, against the body loft's eight (37 points, three times the triangles of the dome
            # itself over the four wings of the Bug and the Big Bug).
            loft_dome(stations_f, lambda *_: PAINT,
                      [(axle_z, wheel_radius, wheel_radius * ARCH_RADIUS + max(0.005, width * 0.01))],
                      centre_of=lambda z: fender_at(z)[0],
                      section_of=lambda half, yb, yt, ts: rounded_section(
                          half, yb, yt, min(half * 0.45, (yt - yb) * 0.45), ts, arc=4))
        return stations_f, fender_at

    # The fenders stop short of the doors: they are bolted to the body, not to a panel that has to swing open.
    door_lo = min((span["z0"] for span in DOORS), default=0.0)
    door_hi = max((span["z1"] for span in DOORS), default=0.0)
    def outline_extent(axle_z, direction, limit_frac=0.90):
        """How far a mudguard runs from its axle: to where the sprite's own outline is still at the mudguard's
        width. The art draws the wide band over the whole mudguard and the body beside it (the Big Bug is 76 px
        wide from row 4 to row 45 and from row 72 to row 105 against a 16-row wheel), not over two wheel diameters
        around the axle; and where the outline narrows before the body's end (the Big Bug's round nose) the mudguard
        stops there instead of standing outside it (turn 635). Read off the rows (`outline_at`): the raw stations
        step from 36 to 16 in one station, so the walk ran to the very nose (turn 748)."""
        reach = outline_at(axle_z) * 0.995
        limit = reach * limit_frac
        end = (length * 0.5 - 0.01 - axle_z) if direction > 0 else (axle_z + length * 0.5 - 0.01)
        step = 0.004
        d = 0.0
        while d + step <= end:
            if outline_at(axle_z + direction * (d + step)) < limit:
                break
            d += step
        return d

    front_to_nose = max(0.04, outline_extent(z_front_wheel, -1.0))
    rear_to_tail = max(0.04, outline_extent(z_rear_wheel, 1.0))
    # Toward the doors the mudguard stops where the door's own panel starts; a beetle without doors (none in the
    # fleet) keeps the old two-wheel-diameter bound instead.
    front_to_cabin = min(max(0.04, outline_extent(z_front_wheel, 1.0)),
                         max(0.04, door_lo - z_front_wheel - 0.012) if DOORS else wheel_radius * 2.4)
    rear_to_cabin = min(max(0.04, outline_extent(z_rear_wheel, -1.0)),
                        max(0.04, z_rear_wheel - door_hi - 0.012) if DOORS else wheel_radius * 2.2)
    # The wing's own top: a Beetle's mudguard stands proud of the dome's shoulder beside the bonnet — at 0.46 of
    # the body height it sat just under the dome there and the wings were invisible from above (user, turn 538: the
    # Bug is closest to the 1940s bonnet-and-fenders look but has to be done better).
    front_fender_top, rear_fender_top = 0.58, 0.50
    front_wings = {}
    for side in (-1.0, 1.0):
        front_wings[side] = fender(z_front_wheel, front_to_cabin, front_to_nose, front_fender_top, side)
        fender(z_rear_wheel, rear_to_tail, rear_to_cabin, rear_fender_top, side)
    # Running boards between the fenders: a strip on the body's own flank (a box at one half width cut the
    # tapering dome — car_paint/car_trim on the Bug and the Big Bug, turn 441).
    for side in (-1.0, 1.0):
        z0 = z_front_wheel + front_to_cabin
        z1 = z_rear_wheel - rear_to_cabin
        if z1 > z0 + 0.02:
            zc = (z0 + z1) * 0.5
            rb_ys = [q[1] for zz in (zc,) for q in wall_polyline(dome_rings, beetle_section_of, zz)]
            add_flank_plate(lambda z, y: wall_x_at(wall_polyline(dome_rings, beetle_section_of, z), y),
                            side, zc, z1 - z0, base + body_h * 0.14, body_h * 0.04, TRIM,
                            proud=0.006, ground=0.0012, zs=[r[0] for r in (dome_rings or ())], ys_extra=rb_ys)

    # Round headlights on the nose of each front wing — a Beetle's lamp is bolted to the mudguard, not laid on
    # the bonnet. The lamp sits on the wing's own station chords (a tube riding the smooth curve above them
    # floated 13 mm over the wing's nose, whose top drops 3 cm over its last 4 cm, turn 700) and is no wider than
    # the wing's flat top (its section is 0.70 of the half width there). Its row is the game's own lamp pixel
    # (`lamp_px`, the delta it draws the headlight glow from), its column the wing's centre line.
    head_r = clamp(width * 0.036, 0.011, 0.019)
    lamp_px_front = [entry for entry in (spec.get("lamp_px") or []) if entry[0]]
    for side in (-1.0, 1.0):
        wing = sorted((s[0], s[1], s[3]) for s in front_wings[side][0])
        # The wing's own centre line at z: the mudguard follows the sprite's outline row by row now (fender_at),
        # so the lamp rides it instead of one fixed offset.
        wing_x = front_wings[side][1]

        def wing_at(z):
            """(half width, top y) of the wing's own loft at z — the chords between its stations, the mesh."""
            if z <= wing[0][0]:
                return wing[0][1], wing[0][2]
            if z >= wing[-1][0]:
                return wing[-1][1], wing[-1][2]
            k = max(i for i in range(len(wing) - 1) if wing[i][0] <= z)
            t = (z - wing[k][0]) / max(1e-9, wing[k + 1][0] - wing[k][0])
            return lerp(wing[k][1], wing[k + 1][1], t), lerp(wing[k][2], wing[k + 1][2], t)

        lz = z_front_wheel - front_to_nose * 0.62
        if lamp_px_front:
            lz = -length * 0.5 + (sum(e[2] for e in lamp_px_front) / len(lamp_px_front)) * cell_z
        lz = clamp(lz, z_front_wheel - front_to_nose + head_r * 2.0, z_front_wheel + front_to_cabin - head_r * 2.0)
        r = min(head_r, wing_at(lz)[0] * 0.68)
        z0_l, z1_l = lz - r * 1.0, lz + r * 0.9
        lamp_pts = []
        for zf in sorted(set([z0_l, lz, z1_l]
                             + [p[0] for p in wing if z0_l + 1e-4 < p[0] < z1_l - 1e-4])):
            top_z = wing_at(zf)[1]
            # The wing slopes to its nose: a tube lifted by its radius *vertically* sinks r·(1/cos θ − 1) into
            # it, so the lift is the radius times the slope's own length.
            slope = (wing_at(zf + 1e-3)[1] - wing_at(zf - 1e-3)[1]) / 2e-3
            lamp_pts.append((wing_x(zf)[0], top_z + r * math.sqrt(1.0 + slope * slope) + 0.0012, zf))
        poly_tube(lamp_pts, r, LAMP, sides=8)

    # The mudguard's own top line, the curve its seven rings are sampled from.
    def fender_mesh_top(z, axle_z, span_front, span_rear, top_frac):
        along = (z - axle_z) / (span_front if z > axle_z else span_rear)
        return base + body_h * (top_frac - 0.10 * abs(along) ** 2.5)

    # Tail lamps: a plaque on the body's own flank above the rear fender — the headlights above were a tube at the
    # fender's top and the tail a box there, and both sat inside a rounded body (car_lamp/car_paint and
    # car_lamp_rear/car_paint on the Bug and the Big Bug, turn 433).
    lamp_r = max(0.020, width * 0.052)
    for side in (-1.0, 1.0):
        # The tail lamp is a plaque on the body's own flank above the rear fender: a box on the fender's top sat
        # inside the egg dome's side, which is wider there than the fender (car_lamp_rear/car_paint, turn 433).
        # The flank is the dome's own loft polyline, not `dome_half_at_height`'s analytic arc — that runs up to
        # 2 mm inside the egg's mesh at the shoulder and the plaque's skirt cut it on the Big Bug.
        # The tail lamp stays at the axle's own shoulder whatever the mudguard's length: the mudguard now runs to
        # the sprite's wide band (turn 635) and a lamp at 0.55 of it slid off the fender's shoulder onto the dome's
        # narrowest flank, where the plaque's grid refined to 19 x 66 (5 344 triangles for one lamp).
        rz = z_rear_wheel + min(rear_to_tail * 0.55, wheel_radius * 1.22)
        top_r = max(fender_mesh_top(rz + dz, z_rear_wheel, rear_to_tail, rear_to_cabin, rear_fender_top)
                    for dz in (-0.012, 0.0, 0.012))
        lamp_y = lamp_r * 1.5
        z_cols = sorted(set([rz - 0.010, rz, rz + 0.010]
                            + [r[0] for r in dome_rings if rz - 0.010 + 1e-4 < r[0] < rz + 0.010 - 1e-4]))
        y_cols = [q[1] for zc in z_cols for q in wall_polyline(dome_rings, beetle_section_of, zc)]
        add_flank_plate(lambda z, y: wall_x_at(wall_polyline(dome_rings, beetle_section_of, z), y), side, rz, 0.020,
                        top_r + 0.0015 + lamp_y * 0.5, lamp_y, LAMP_REAR, proud=0.010, ground=0.0035,
                        zs=z_cols, ys_extra=y_cols)

    # Bumpers: a slim bar at each end, at the height the nose and the tail hang at. Width, thickness and finish
    # come from the per-pixel bumper mask when the sprite has one.
    beetle_bars = {}
    for z_sign, name in ((-1.0, "front"), (1.0, "rear")):
        end = 0.0 if z_sign < 0 else 1.0
        half_end = max(0.02, half_at(z_of_frac(lerp(0.01, 0.99, end))) * 1.02)
        rec = (PART_INFO.get("bumpers") or {}).get(name) or {}
        if rec.get("present") and rec.get("width", 0.0) > 0.2:
            half_end = min(half_end, max(0.025, rec["width"] * width * 0.5 * 1.04))
        bar_h = body_h * 0.06
        if rec.get("height"):
            bar_h = clamp(rec["height"] * length, 0.022, max(0.028, body_h * 0.14))
        material = bumper_finish(rec)
        curved_bumper(z_sign, half_end, base + body_h * 0.18, bar_h, 0.022, material)
        beetle_bars[z_sign] = (base + body_h * 0.18, bar_h)

    BODY.wheel_flank = flank
    BODY.wheel_radius_scale = 1.0

    add_door_handles(flank, belt - body_h * 0.16)
    # The panel gaps at each side door's two ends: the handle alone marked the door and the body read as a smooth
    # shell with a handle on it.
    add_door_seams(flank, base + body_h * 0.24, belt - body_h * 0.04)
    add_mirrors(flank, z_of_frac(ws_base) + length * 0.02, belt + (BODY.window_top - belt) * 0.08)
    add_plate(length * 0.5, base + body_h * 0.18, face=1.0, clear_above=bar_top(beetle_bars, 1.0))
    add_plate(-length * 0.5, base + body_h * 0.18, face=-1.0, clear_above=bar_top(beetle_bars, -1.0))
    add_exhaust(flank, length * 0.5, side=-1.0, bumper=(beetle_bars.get(1.0) or (0.0, 0.0)) + (0.022 * 0.62,))
    add_wheels(radius_scale=1.0, with_liner=True)
    return car_height


# Per-car body tweaks the user asked for by name (turn 982): the numbers a top-down sprite cannot show, where the
# kind's generic body is not what the car should look like. Keyed by model id; every entry is a design choice of
# this turn, not a measurement.
BODY_TWEAKS = {
    # The Rumbler: a wide, low sports coupe. The roof slab is wider than the measured highlight band (which sits at
    # the 0.62 clamp floor), so the side glass stands on the flank instead of leaning over the roof — the sprite
    # draws no side windows from above, and on the narrow roof the glass panes read as windows on the roof's own
    # top. The boot behind the steep rear screen rises into a ducktail instead of falling 3 cm to the tail edge.
    71: {"roof_share": 0.68, "ducktail": 0.030},
}


def body_tweak(key, default=None):
    return BODY_TWEAKS.get(int(spec.get("car", -1)), {}).get(key, default)


def build_threebox():
    """The 1950s three-box body: tub loft, greenhouse with pillars, fins, chrome spear, bumpers, mirrors."""
    params = {
        "car": dict(height=0.80, belt=0.65, cabin=(0.36, 0.40), overhang=(0.18, 0.19), fins=True, spear=True,
                    belt_strip=True),
        "wreck": dict(height=0.80, belt=0.65, cabin=(0.36, 0.40), overhang=(0.18, 0.19), fins=False, spear=False,
                      belt_strip=False),
        "sports": dict(height=0.68, belt=0.62, cabin=(0.34, 0.38), overhang=(0.19, 0.20), fins=False, spear=True,
                       belt_strip=True),
        "compact": dict(height=0.84, belt=0.64, cabin=(0.40, 0.46), overhang=(0.13, 0.15), fins=False, spear=False,
                        belt_strip=True),
        "limo": dict(height=0.78, belt=0.64, cabin=(0.48, 0.56), overhang=(0.13, 0.14), fins=True, spear=True,
                     belt_strip=True),
    }[kind if kind in ("sports", "compact", "limo", "wreck") else "car"]
    # The named body shape (tools/vehicle_types.py: BODY_SHAPES). A hypercar is a low wedge drawn as one glass
    # canopy, not a saloon: its numbers replace the kind's, and its canopy is glass all over above the belt (the
    # recipe is the plan's own: the sprite paints the roof stripe, the glass shows where the art draws glass).
    shape = (spec.get("shape") or {}).get("body") or ""
    if shape == "hypercar":
        # 0.58 was a prototype-low wedge and 0.66 was still too low: the roof height is `height_frac * width`, and
        # the Schmidt's sprite is only 24 pixels wide, so a fraction that keeps a saloon at its cap left the narrow
        # car 0.25 of a cell tall (two thirds of a pedestrian) — visibly squat next to every other compact. The
        # profile's own height is used now (the wedge is the canopy and the tail, not a chopped roof), while the
        # low belt and the glass all above it keep the hypercar silhouette.
        params = dict(params, height=spec.get("profile", {}).get("height", params["height"]), belt=0.60,
                      cabin=(0.40, 0.44), overhang=(0.20, 0.22), fins=False, spear=False, belt_strip=False)
    prof = spec.get("profile") or {}
    # A coupe whose tail draws in and falls away over its last quarter: the Romero's sprite is a full-width
    # rectangle right up to the bumper, and a body lofted straight from that outline ends as a slab (user, turn 538:
    # "Romero powinien mieć bardziej smukły tył"). It is the only place the body leaves the measured plan, so the
    # taper starts behind the rear arch and its height fall is the deck's own.
    tapered = shape == "tapered"
    # Turn 981 (review 2, S4): the front and the rear are two decisions. The rear is the shape's own (`fastback`,
    # the Romero's `tapered` cone, `finned_50s`, the teardrop, or the plain notchback); the front is a pontoon nose
    # when the named shape says so, or when the sprite itself measures the narrow bonnet widening to the cowl
    # (hood_shape: the Aniston BD4, the Minx, the Sports Limousine, the Maurice, the Meteors — those used to be
    # built with a full-width bonnet despite the measurement). The Romero's `tapered` tail is no longer a pontoon
    # front: its sprite measures no hood at all (hood_shape present: False), so its nose keeps the full width.
    _hood = spec.get("hood_shape") or {}
    _hood_narrow = bool(_hood.get("present")) and float(_hood.get("half_front") or 0.0) <= 0.50 \
        and float(_hood.get("half_cowl") or 0.0) > float(_hood.get("half_front") or 0.0) + 0.04
    front_arch = ("pontoon_40s" if (shape in ("pontoon_40s", "fastback") or _hood_narrow)
                  else ("winged_50s" if (style == "police" and shape == "finned_50s") else "flush"))
    rear_arch = ("fastback" if shape == "fastback" else "tapered_cone" if shape == "tapered"
                 else "finned_50s" if shape == "finned_50s" else "teardrop" if shape == "hypercar"
                 else "notchback")
    # The 1940s pontoon body (turn 568): a narrow central hull with a bullnose bonnet, separate lower fenders over
    # both axles, running boards under the doors and no tail fins.
    pontoon_body = front_arch == "pontoon_40s"
    if pontoon_body:
        params = dict(params, fins=False, spear=False)
    if style == "police":
        # Turn 831 (the review): the Cop Car is a 1950s cruiser, not a 1959 Cadillac — the three-box "car" kind
        # carries the big finned tail (fins=True) and the flat tri/quad fins read as blades on its rounded boot.
        # No fins on the police cruiser; the rounded tail stays the body's own.
        params = dict(params, fins=False)

    height_frac = prof.get("height", params["height"])
    belt_frac = 0.60 if shape == "hypercar" else prof.get("belt", params["belt"])
    car_height = clamp(passenger_car_height(width, height_frac), 0.20, 0.42)
    belt = base + (car_height - base) * belt_frac
    BODY.belt_line = belt
    roof = base + (car_height - base)
    tub_top_scale = 0.90
    # The roof's width is the sprite's own measured roof band (tools/cars/carparts.py: `parts.panels.roof.width` is
    # the roof's rows over the body's width — about half the body on every sprite, 0.49 on the Romero). That band
    # is the lit flat of the roof, not the whole roof: its highlight stops short of the rails, so taking it for
    # the roof's own width (turn 387) left the cabin a 45-50 % dome and clipped every windscreen to that same
    # width (user, turn 411: "a dome instead of a roof ... the glass does not fit, too narrow"). The geometric
    # roof is a wider slab (`roof_share` of the body's width) and the cabin a glasshouse with a real tumblehome.
    roof_panel = ((spec.get("parts") or {}).get("panels") or {}).get("roof") or {}
    roof_width = float(roof_panel.get("width") or 0.0)
    roof_share = clamp(roof_width * 1.40, 0.62, 0.76) if roof_width > 0.05 else 0.70
    roof_share = float(body_tweak("roof_share", roof_share))
    cabin_top_scale = clamp(roof_share / (TUB_NARROW * tub_top_scale), 0.60, 0.90)
    # The greenhouse reaches the body's own roof height: at 0.93 the roof sat 7 % below it and the cabin lost a
    # quarter of its height, which (with the frames below) left the side windows as thin slits.
    cabin_height_ratio = 0.99
    if shape == "hypercar":
        # Narrow crown: the canopy is a teardrop, not a box — and the body tucks in over its wheels.
        cabin_top_scale = 0.52
        tub_top_scale = 0.86

    def tub_top(t):
        return belt * (0.86 + 0.14 * math.sin(math.pi * clamp(t, 0.0, 1.0)))

    z_first, z_last = stations_z[0], stations_z[stations_count - 1]

    # The 1940s hull: a narrow central body that tapers to the bullnose bonnet, independent of the fenders that
    # reach the sprite's full outline (hull_scale is the hull's share of that outline at z). The measured catwalk
    # (`hood_shape` in the spec) sets how narrow the bonnet is at the front.
    pontoon_front_z = None
    pontoon_cowl_z = None
    pontoon_tail_z = None
    pontoon_bar_top = base + (belt - base) * 0.36
    pontoon_nose_top = base + (belt - base) * 0.62
    pontoon_fold_top = belt * 0.92

    def hood_top_of_base(z):
        """The bonnet's own top line (bullnose included) on the pontoon hull, or None behind the cowl."""
        if not pontoon_body or z > pontoon_cowl_z:
            return None
        if z < pontoon_front_z:
            v = clamp((z - z_first) / max(1e-5, pontoon_front_z - z_first), 0.0, 1.0)
            return lerp(pontoon_nose_top, pontoon_fold_top, math.sqrt(max(0.0, 1.0 - (1.0 - v) ** 2)))
        t = clamp((z - pontoon_front_z) / max(1e-5, pontoon_cowl_z - pontoon_front_z), 0.0, 1.0)
        return lerp(pontoon_fold_top, belt * 0.98, t ** 0.9)

    if pontoon_body:
        _gs = spec.get("glass") or {}
        _ws = _gs.get("windscreen")
        _rw = _gs.get("rear_window")
        pontoon_cowl_z = (z_first + float(_ws[0]) / float(art_h) * length) if _ws else z_front_window
        pontoon_tail_z = (z_first + float(_rw[1]) / float(art_h) * length) if _rw else z_rear_window
        pontoon_cowl_z = clamp(pontoon_cowl_z, z_first + length * 0.20, z_last - length * 0.28)
        pontoon_tail_z = clamp(pontoon_tail_z, pontoon_cowl_z + length * 0.18, z_last - length * 0.04)
        pontoon_front_z = z_first + length * 0.10
        _hood = spec.get("hood_shape") or {}
        _hf = float(_hood.get("half_front") or 0.0) if _hood.get("present") else 0.0
        _nose_f = clamp(_hf, 0.34, 0.46) if _hf > 0.0 else 0.38
        _cowl_f = 0.84
        _tail_f = 0.76
        # The bonnet's plan (turn 617): where the art draws its catwalk — the shut lines between the narrow bonnet and
        # the fenders, measured at `row_front` and `row_cowl` — the bonnet is the straight taper through those two
        # points, an isosceles trapezoid narrower than the body (B-Type 0.46 → 0.545 of the outline against the
        # body's 0.84). It used to swell from the measured front straight to the body's own width at the cowl, so the
        # wing band beside the bonnet vanished into the hull at the cowl. The scuttle then flares from the
        # trapezoid's wide end out to the body over the last few centimetres before the windscreen — the hull at
        # `pontoon_cowl_z` is the cabin's own base, so it has to be the body's width again there. Where the art
        # shows no catwalk the old taper stays.
        _bonnet = None
        if _hf > 0.0 and "row_front" in _hood and "row_cowl" in _hood:
            _hc = float(_hood.get("half_cowl") or 0.0)
            _zh0 = z_first + float(_hood["row_front"]) / float(art_h) * length
            _zh1 = z_first + float(_hood["row_cowl"]) / float(art_h) * length
            if _hc > _hf + 0.02 and _zh1 - _zh0 > length * 0.02:
                _bonnet = (_hf, _zh0, (_hc - _hf) / (_zh1 - _zh0),
                           max(z_first + length * 0.08, pontoon_cowl_z - length * 0.055))

        def hull_scale(z):
            if z <= pontoon_cowl_z:
                if _bonnet is not None:
                    hf, zh0, slope, flare_z = _bonnet
                    if z <= flare_z:
                        return clamp(hf + slope * (z - zh0), 0.30, _cowl_f)
                    t = clamp((z - flare_z) / max(1e-5, pontoon_cowl_z - flare_z), 0.0, 1.0)
                    start = clamp(hf + slope * (flare_z - zh0), 0.30, _cowl_f)
                    return start + (_cowl_f - start) * (t * t * (3.0 - 2.0 * t))
                t = clamp((z - z_first) / max(1e-5, pontoon_cowl_z - z_first), 0.0, 1.0)
                return _nose_f + (_cowl_f - _nose_f) * (t ** 0.85)
            if z >= pontoon_tail_z:
                t = clamp((z - pontoon_tail_z) / max(1e-5, z_last - pontoon_tail_z), 0.0, 1.0)
                return _cowl_f + (_tail_f - _cowl_f) * (t * t * (3.0 - 2.0 * t))
            return _cowl_f
    else:
        def hull_scale(z):
            return 1.0

    # The ducktail (turn 982, body_tweak "ducktail"): the boot lid behind the rear screen kicks up towards the
    # tail edge instead of falling away to it — it starts at the screen's base (the last row the rear glass band was
    # measured at) and rises over the boot as a quadratic, zero slope at the screen so the two meet without a step.
    _duck = float(body_tweak("ducktail", 0.0))
    _rw_rows = (spec.get("glass") or {}).get("rear_window") or ()
    _duck_z0 = (z_first + float(_rw_rows[1]) / float(art_h) * length) if len(_rw_rows) == 2 \
        else z_last - length * 0.06
    if _duck > 0.0:
        _duck_z0 = clamp(_duck_z0, z_first + length * 0.5, z_last - length * 0.02)

    def deck_rise(z):
        if _duck <= 0.0 or z <= _duck_z0:
            return 0.0
        t = clamp((z - _duck_z0) / max(1e-5, z_last - _duck_z0), 0.0, 1.0)
        return _duck * t * t

    def tub_base_height(z):
        return tub_top((z - z_first) / (z_last - z_first))

    def tub_height(z):
        return tub_base_height(z) + deck_rise(z)

    # Plan P1: the art's high-pass shading as geometry on the lid (`lid_relief_sampler`: the spec's `relief` grid
    # read at the station's z and half width).
    lid_relief_at = lid_relief_sampler(spec, z_first, z_last)
    cabin_relief_at = lid_relief_sampler(spec, z_first, z_last, limit=CABIN_LID_RELIEF)

    def lid_relief_centre(z):
        # The lift the lid's centre line takes from the relief: the deck surface a measured ornament (a bonnet badge,
        # a boot handle — `BODY.deck_surface`) rests on is the lid's own centre height, so it has to take the same
        # lift or the lid rises through the ornament (turn 850: 220 car_chrome/car_paint pairs).
        g = lid_relief_at(z, max(0.02, tub_half(z))) if lid_relief_at else None
        return g(0.0) if g else 0.0

    BODY.deck_surface = lambda z: tub_height(z) + lid_relief_centre(z)
    BODY.deck_glass_edge = None
    BODY.windscreen_post_z = None

    # The hypercar's teardrop does not stop at the rear screen: from the end of the canopy's barrel (sprite row 58)
    # to the end of the car the tail narrows and sinks — a cone instead of a flat deck with a spike on it. The plan
    # taper starts at the sprite's own tail section (row 87), so the rear wheels (row 92) keep the full width and
    # only the tail itself draws in; the height falls as a power curve from row 58. The last centimetres round into
    # the tip instead of ending on a flat chop, and the plan holds the rear-fender width (the sprite's last station
    # drops to a point in one coarse step) so the taper is one smooth curve.
    spine0 = -length * 0.5 + (58.0 / float(art_h)) * length
    spine_end = stations_z[stations_count - 1]
    tail_body0 = -length * 0.5 + (87.0 / float(art_h)) * length

    def tail_plan_base(z):
        return max(0.02, half_width_at(min(z, tail_body0) if shape == "hypercar" else z) * TUB_NARROW)

    def tail_sink(z):
        if shape != "hypercar" or z <= spine0:
            return 1.0, 1.0
        kh = clamp((z - spine0) / max(1e-5, spine_end - spine0), 0.0, 1.0)
        tip = clamp((z - (spine_end - length * 0.045)) / max(1e-5, length * 0.045), 0.0, 1.0)
        # The plan's tail keeps its width: the art draws the Schmidt's shell 22 px half wide to its last two rows
        # (only the two 4 px exhaust stubs stick out there), and the old cone (w = 1 - 0.86·kw^2.2) narrowed the
        # model's last ten rows to 11-17 px against the art's 20-22 (turn 727: plan IoU 0.9486 -> 0.9662). Only
        # the last 4.5 % of the length rounds in (0.75 of the half width at the tip). The height sink stays: the
        # side elevation is still the teardrop.
        w = 1.0 - 0.75 * tip * tip
        h = 1.0 - 0.52 * kh ** 1.5
        h *= 1.0 - 0.30 * tip * tip
        return w, h

    taper_z0 = stations_z[stations_count - 1] - length * 0.24

    def tail_taper(z):
        """(width, height) factors of the tapered tail: 1 up to the start of the taper behind the rear arch, then
        drawing in to 0.80 of the plan half width and falling to 0.86 of the body's height at the bumper."""
        if not tapered or z <= taper_z0:
            return 1.0, 1.0
        t = clamp((z - taper_z0) / max(1e-5, stations_z[stations_count - 1] - taper_z0), 0.0, 1.0)
        return 1.0 - 0.20 * t ** 1.8, 1.0 - 0.14 * t ** 2.0

    def outer_half(z):
        """The sprite's own half width at z (the pontoon fenders' outer wall reaches it)."""
        return max(0.012, tail_plan_base(z) * tail_sink(z)[0] * tail_taper(z)[0])

    def tub_half(z):
        return max(0.008, outer_half(z) * hull_scale(z))

    def tub_h(z):
        pt = hood_top_of_base(z)
        if pt is not None:
            return pt
        return tub_height(z) * tail_sink(z)[1] * tail_taper(z)[1]

    def tub_top_for_stations(z):
        # The station list stays the untweaked body's: a kink added to the top profile (the ducktail) is sampled by
        # the stations the outline already has, so the loft and the shells that read its rings are not re-cut.
        pt = hood_top_of_base(z)
        return pt if pt is not None else tub_base_height(z)

    tub_zs = list(dense_z(top_of=tub_top_for_stations))
    if shape == "hypercar":
        tub_zs = sorted(set(tub_zs) | {lerp(tail_body0, spine_end, i / 10.0) for i in range(1, 10)})
    if pontoon_body and _bonnet is not None:
        # The scuttle flare (turn 617) is a curve of z that the sprite's stations do not sample: between the last
        # station in front of it and the first behind, the flank was one straight quad, so the hull's paint ran a
        # few millimetres inside the flare the cabin's wall is built from and the two crossed at the door's front
        # corner (Shark 018, Taxi Xpress 051). Its own stations put the mesh on the curve.
        _fz = _bonnet[3]
        tub_zs = sorted(set(tub_zs) | {round(lerp(_fz, pontoon_cowl_z, k / 3.0), 5) for k in range(4)})
    tub = [(z, tub_half(z), base, tub_h(z)) for z in tub_zs]
    # Turn 821 (the user): the Cop Car's bonnet and front wings are modelled in the body's own section. The sprite
    # (64 x 126 art) draws the bonnet as the white strip down the middle (columns 13..50, 0.58 of the full width)
    # with the dark-blue wing tops either side, so over the bonnet's rows the tub's top carries a wing each side of
    # the narrow bonnet lid (`wing_top_section`): the hull keeps its plan, its wheel arches and its flank, and only
    # the top over the bonnet changes shape.
    # Turn 991 (the user): the 1940s "maska" — a domed narrow bonnet between two fender crests with a catwalk
    # valley either side — is what the sprite draws on most of the fleet, not only on the pontoon family. The
    # Cop Car's sculpt (`wing_top_section`, turn 821) now goes on every three-box body that has a bonnet: the hull
    # keeps its measured plan, arches and flank, only the top over the bonnet rows changes shape (the sprite's
    # own plan art still paints it). The hypercar's canopy dome and the Stinger's bubble have no bonnet; the list
    # is the per-model keep list for any art that draws a flat hood.
    # The keep list is `build.bonnet_wings` in the spec (tools/cars/vehicle_types.py BUILD_OVERRIDES): 016 Panto and
    # 045 Spritzer paint a chrome lip ornament that runs outboard across the fender ridge, which the sculpted dome
    # pierces (car_chrome/car_paint 30 + 24 pairs).
    police_wings = style == "police" and shape == "finned_50s"
    bonnet_wings = (not pontoon_body) and shape not in ("hypercar", "bubble") \
        and bool(_BUILD.get("bonnet_wings", True))
    wings_on = police_wings or bonnet_wings
    wing_x = 0.58
    # The fender crest stands below the bonnet's centre line: the Cop Car's own 26 mm on the police cruiser, a
    # share of the body's height (12-28 mm) on the rest, so a low coupe does not get the saloon's step.
    wing_crest = 0.026 if police_wings else clamp((tub_h(z_front_wheel) - base) * 0.16, 0.012, 0.028)
    wing_z0 = stations_z[0] + length * 0.010
    _ws_rows = (spec.get("glass") or {}).get("windscreen")
    wing_z1 = ((-length * 0.5 + float(_ws_rows[0]) / float(art_h) * length) if _ws_rows
               else stations_z[0] + length * 0.32) - length * 0.010

    def wing_k(z):
        # Full strength from the nose back (turn 831): the old fade at the bumper zeroed the wings exactly where the
        # 40s/50s front's separation of the narrow bonnet and the lower fenders has to be at its widest. Only the
        # cowl end blends the profile back into the plain body section.
        if not wings_on or z >= wing_z1:
            return 0.0
        t = clamp((z - wing_z0) / max(1e-5, wing_z1 - wing_z0), 0.0, 1.0)
        k = min(1.0, (1.0 - t) / WING_FADE)
        return k * k * (3.0 - 2.0 * k)

    def wing_x_at(z):
        # The bonnet narrows towards the grille (trapezoid in plan): 0.40 of the half width at the nose, 0.60 at the
        # cowl — the 1950s hood is widest where it meets the screen.
        t = clamp((z - wing_z0) / max(1e-5, wing_z1 - wing_z0), 0.0, 1.0)
        return lerp(0.40, 0.60, t ** 0.85)

    def wing_crest_at(z):
        span = (wing_z1 - z_front_wheel) if z > z_front_wheel else (z_front_wheel - wing_z0)
        peak = max(0.0, math.cos(clamp((z - z_front_wheel) / max(1e-4, span), -1.0, 1.0) * math.pi * 0.5)) ** 0.55
        return wing_crest * (0.50 + 0.50 * peak)

    if police_wings:
        BODY.wing_zone = (wing_z0, wing_z1, wing_x_at)

    def tub_lid_y(x, z):
        """Height of the tub's lid at (x, z) as the loft actually builds it. Over the sinking tail the loft's band
        levels clamp to the tail's top (they are not crowned), so the mesh lid there is flat at the top height; on
        the bonnet and body it is the crowned lid, sagging TUB_CROWN of the body height towards its edges."""
        lid_level = base + (belt - base) * 0.72 + 0.010
        if tub_h(z) <= lid_level:
            return tub_h(z)
        half = max(1e-4, tub_half(z))
        top_w = max(1e-4, half * tub_top_scale)
        ax = min(abs(x), top_w)
        return tub_h(z) - TUB_CROWN * max(1e-5, tub_h(z) - base) * (ax / top_w) ** 2

    def tub_dome_y(x, z):
        """Height of the tub's lid at x on its crowned dome (turn 831: the lid is three chords a side, not one chord
        from the edge to the centre): the lid's *edge* height is only its outer rim, and a part standing on the lid at
        its own half width has to read the dome at that x or the dome rises through it (the first cases: the cabin's
        base behind the arched windscreen of Hachura 49 and Trance-Am 62, the Maurice 40's screen, the bubble's tail on
        the Stinger 46)."""
        top = tub_h(z)
        top_w = max(1e-4, tub_half(z) * tub_top_scale)
        f = min(abs(x) / top_w, 1.0)
        return top - TUB_CROWN * max(1e-5, top - base) * f * f

    def tub_mesh_lid_y(x, z):
        """The lid face the loft actually built at (x, z): the rings' own lid points, read the way the loft's lid
        faces are (`loft_lid_y`). Since turn 831 the crowned lid is a dome of three chords a side, not the single
        chord the crown formula assumed — a lens skirt laid on that chord cut straight into the dome (the first
        case was car_lamp_rear/car_paint on the Schmidt, turn 431). Falls back to the chord where the rings carry
        no lid edge."""
        built = loft_lid_y(tub_used or (), tub_sections, z, x)
        if built is not None:
            return built
        rings = tub_used or ()
        if not rings:
            return tub_lid_y(x, z)
        if z <= rings[0][0]:
            r0 = r1 = rings[0]
            t = 0.0
        elif z >= rings[-1][0]:
            r0 = r1 = rings[-1]
            t = 0.0
        else:
            r0 = r1 = rings[0]
            t = 0.0
            for i in range(len(rings) - 1):
                if rings[i][0] <= z <= rings[i + 1][0]:
                    r0, r1 = rings[i], rings[i + 1]
                    span = max(1e-9, r1[0] - r0[0])
                    t = (z - r0[0]) / span
                    break

        def ring_lid(ring):
            _rz, half, y_bot, y_top = ring
            top_w = max(1e-4, half * tub_top_scale)
            ax = min(abs(x), top_w)
            return y_top - TUB_CROWN * max(1e-5, y_top - y_bot) * (ax / top_w)

        return lerp(ring_lid(r0), ring_lid(r1), t)

    def lid_patch(x0f, x1f, z0, z1, side, material, raise_top=0.006, depth=0.010, rows=6):
        """A small lens laid on the crowned lid between x fractions of the half width over z0..z1. It follows the
        lid's own mesh row by row (the loft's stations inside the patch included) and rests on it: its sides stand
        from just above the paint up to `raise_top`, never below it, so no skirt cuts the lid (turn 431)."""
        cols = (x0f, (x0f + x1f) * 0.5, x1f)
        zs = sorted(set([lerp(z0, z1, i / float(rows)) for i in range(rows + 1)] +
                        [r[0] for r in (tub_used or ()) if z0 + 1e-4 < r[0] < z1 - 1e-4]))
        lift = 0.0003
        rows_pts = []
        for z in zs:
            half_z = tub_half(z)
            row = []
            for xf in cols:
                x = side * xf * half_z
                row.append((x, tub_mesh_lid_y(x, z), z))
            rows_pts.append(row)
        top_at = raise_top + lift
        for i in range(len(rows_pts) - 1):
            a, b = rows_pts[i], rows_pts[i + 1]
            for k in range(len(cols) - 1):
                quad((a[k][0], a[k][1] + top_at, a[k][2]), (a[k + 1][0], a[k + 1][1] + top_at, a[k + 1][2]),
                     (b[k + 1][0], b[k + 1][1] + top_at, b[k + 1][2]),
                     (b[k][0], b[k][1] + top_at, b[k][2]), material, (0.0, 1.0, 0.0))
            for k, outward in ((0, -side), (len(cols) - 1, side)):
                quad((a[k][0], a[k][1] + lift, a[k][2]), (a[k][0], a[k][1] + top_at, a[k][2]),
                     (b[k][0], b[k][1] + top_at, b[k][2]), (b[k][0], b[k][1] + lift, b[k][2]),
                     material, (outward, 0.0, 0.0))
        for row, outward in ((rows_pts[0], -1.0), (rows_pts[-1], 1.0)):
            for k in range(len(cols) - 1):
                quad((row[k][0], row[k][1] + lift, row[k][2]),
                     (row[k + 1][0], row[k + 1][1] + lift, row[k + 1][2]),
                     (row[k + 1][0], row[k + 1][1] + top_at, row[k + 1][2]),
                     (row[k][0], row[k][1] + top_at, row[k][2]), material, (0.0, 0.0, outward))


    wheel_radius = car_wheel_radius()
    arch_radius = wheel_radius * ARCH_RADIUS
    arches = [(z_front_wheel, wheel_radius, arch_radius), (z_rear_wheel, wheel_radius, arch_radius)]
    BODY.arch_circles[:] = arches
    # No extra flank band levels (turn 576): the arch is clipped to its own ring polygon (ARCH_HOLE_SIDES), not
    # cut by face midpoints any more, so the four bands at 0.20/0.36/0.52/0.72 of the belt only added eight points
    # to every ring of the tub (37 -> 29).
    flank_levels = ()
    # Cut the doors out of the body: the flank faces inside a door's span are the door itself (material
    # car_paint_door_<n>), and the loft gets a station on every door edge so no face straddles the seam. Turning the
    # door then takes its own piece of the flank with it and leaves an opening — no slab hung on top of the body.
    door_edges = [edge for span in DOORS for edge in (span["z0"], span["z1"])]
    if wings_on:
        # The wing unrolls ring by ring where it melts into the cowl: station rows over that stretch keep the folded
        # profile from springing open in one quad (`wing_fade_rows`).
        door_edges = door_edges + wing_fade_rows(tub, wing_z0, wing_z1)
    tub = with_stations(tub, door_edges)

    # The z stretch the side doors stand in: a doorway's own top edge is where the tub's top skin turns over into
    # the deck (`tub_material`), and that shoulder band was left as body paint — it stayed behind, painted, when
    # the door swung open (turn 903).
    _side_spans = [sp for sp in DOORS if sp.get("side") and not sp.get("rear")]
    # The bubble canopy (the Stinger) keeps its deck paint: under its warped dome the darkening gave no trim cell
    # back and cut the dome's skirt with the deck's edge (4 pairs, turn 947). The hypercar's teardrop is not warped
    # and its deck inside a doorway is the cabin floor the doorway sees at the belt row — trim since turn 951,
    # together with the dome's own skirt below the belt (`cabin_material`, canopy branch), so the two lofts' trim
    # edges agree.
    _belt_dark = shape not in ("bubble",)
    _door_z = ((min(sp["z0"] for sp in _side_spans), max(sp["z1"] for sp in _side_spans))
               if _side_spans else None)
    # The hypercar's deck is trim across the whole doorway envelope (its two doors with the pillar between them
    # included): its dome floor runs just below the belt from one door to the other and a painted deck in the gap
    # crossed it (036, turn 956). The other three-box bodies keep the 4 mm margin of turn 948.
    _deck_margin = 0.0 if shape == "hypercar" else 0.004
    _deck_z = ((min(sp["z0"] for sp in _side_spans) - _deck_margin, max(sp["z1"] for sp in _side_spans) + _deck_margin)
               if (_side_spans and _belt_dark) else None)

    def tub_material(z, y, n, band, x=0.0):
        if y <= base + (belt - base) * 0.10:
            return TRIM
        if abs(n.x) > 0.42:
            span = door_at(n.x, z)
            if span is not None:
                return DOOR_FIRST + span["index"]
            return PAINT
        # The tub's top skin over a doorway: outboard of the lid's edge (where the cabin's wall starts) it is the
        # shoulder — the top of the door, which stayed behind as paint when the door opened (turn 903). Inboard of
        # the lid's edge it is the floor the cabin stands on: through the open door it is the cabin floor, so it is
        # trim there (turn 947). Painting it dark alone crossed the cabin's skirt, which dives through the deck at
        # the lid edge (130 pairs on the A-Type, turn 903) — the skirt is trim in a doorway too, and its foot below
        # the belt is no longer warped by the screen, so the two lofts' trim boundaries sit on the same ring.
        if _deck_z is not None and n.y > 0.5 and _deck_z[0] < z < _deck_z[1]:
            span = door_at(1.0 if x > 0.0 else -1.0, z)
            if span is not None:
                if abs(x) > tub_half(z) * tub_top_scale:
                    return DOOR_FIRST + span["index"]
                return TRIM
            if shape == "hypercar":
                # between the hypercar's two doors (its deck is trim across the whole envelope, turn 956)
                return TRIM
        return PAINT

    # A little crown over the bonnet and the boot (and the roof, below): the sprite draws the paint bright down the
    # middle of the panel and darker towards its edges, and a lid that is a sheet of plywood can only pick up a flat
    # colour from the light.
    def tub_section_of(half, y_bot, y_top, z, y_cut=None):
        radius = min(half * 0.45, (y_top - y_bot) * 0.45)
        # The 1940s pontoon bodies get twice the arc chords (turn 970): at four a barrel's flank, shoulder and
        # crown are one flat plate each and the hull reads as a folded box next to the rounded hero reference.
        base = rounded_section(half, y_bot, y_top, radius, tub_top_scale,
                               arc=(8 if pontoon_body else tub_arc()), extra_levels=flank_levels,
                               barrel=True, crown=TUB_CROWN,
                               lid_relief=lid_relief_at(z, half) if lid_relief_at else None, y_cut=y_cut)
        k = wing_k(z)
        if k <= 1e-6:
            return base
        return wing_top_section(base, half, y_bot, y_top, tub_top_scale, k, wing_x_at(z), wing_crest_at(z))

    tub_sections = []
    tub_used = loft(tub, tub_material, tub_top_scale, arches, extra_levels=flank_levels, crown=TUB_CROWN,
                    section_of=tub_section_of, sections_out=tub_sections)

    def tub_ring_section(ring):
        return tub_section_of(ring[1], ring[2], ring[3], ring[0])
    tub_sections = tub_sections or [tub_ring_section(r) for r in (tub_used or [])]

    def tub_flank(z, y, outer=None):
        # The body's own surface: the bilinear patches the tub loft built, between its own rings (arch-clipped
        # stations included). The old rounded_half_at re-sampled a 4-arc, uncrowned section and missed the mesh
        # by a few millimetres, so every strip and lip cut into the paint (turn 398). Turn 988: `outer` defaults to
        # `_FLANK_OUTER` — True for the fleet, where the paint beside an arch is the clipped piece of the *bilinear*
        # quad (up to 3 mm outside the diagonal split the old readers used), False for the `ARCH_SECTION_PINCH` cars.
        if outer is None:
            outer = _FLANK_OUTER
        top = tub_h(z)
        return loft_surface_half(tub_used, tub_sections, z, min(max(y, base + 0.002), top - 0.002), outer=outer)

    # The tub as the stations were given, before the wheel arches lifted their bottoms: the loft's faces around
    # an arch opening come from the unlifted ring sections, so the lip placed on the hole has to follow them or it
    # sits inside the paint (turn 457).
    tub_plain_sections = [tub_ring_section(r) for r in tub]

    def tub_flank_plain(z, y):
        top = tub_h(z)
        return loft_surface_half(tub, tub_plain_sections, z, min(max(y, base + 0.002), top - 0.002))

    def tub_wall_top(z):
        # Where the flank's wall ends and the crowned lid begins, read off the tub's own rings (turn 405).
        return loft_wall_top(tub_used, tub_sections, tub_top_scale, z)

    def tub_wall_bottom(z):
        return loft_bottom_at(tub_used, z)

    BODY.wheel_flank = tub_flank
    BODY.wheel_flank_plain = tub_flank_plain
    BODY.wheel_radius_scale = 1.0
    # The car's dark inside: with a door open the opening has to look into the car, not through it (the body is a
    # closed hull and its inner faces are culled).
    if DOORS:
        door_z0 = min(span["z0"] for span in DOORS)
        door_z1 = max(span["z1"] for span in DOORS)
        if shape == "hypercar":
            # The hypercar's tail sinks away under the cabin, so a box cut to the belt height stood out above the
            # tail as a grey slab around the cockpit, and the fit loop that trimmed it (turn 808) ended up carving
            # away the whole lower half of the front doorway as well (see-through on every row below the belt on the
            # Schmidt, turn 925). A shell that follows the tub's own flank, floor and deck like the saloons' does
            # instead, its ceiling read off the deck the loft really built at the shell's own width — the deck dives
            # to a couple of centimetres at the tail and the ceiling has to dive with it.
            pan_top = base + max(0.012, base * 0.20) * 1.05 + 0.0006

            def hc_int_half(z):
                return max(0.02, max(half_width_at(z), half_width_at(0.0)) * TUB_NARROW * 0.80)

            def hc_int_skin(z, y):
                return min(tub_flank(z, y), tub_half(z) * tub_top_scale) * 0.92

            def hc_int_ceil(z):
                t = min(belt - 0.012, tub_mesh_lid_y(0.0, z) - 0.012)
                for _ in range(2):
                    w = max(0.02, min(hc_int_half(z), hc_int_skin(z, min(t, belt))))
                    t = min(t, tub_mesh_lid_y(w, z) - 0.012)
                return max(pan_top + 0.02, t)

            door_interior(door_z0, door_z1, hc_int_half(0.0), pan_top, max(pan_top + 0.03, belt - 0.004), TRIM,
                          half_at=hc_int_half, width_at=hc_int_skin,
                          bottom_at=lambda z: loft_bottom_at(tub_used, z), top_at=hc_int_ceil,
                          breaks=[r[0] for r in (tub_used or ())], wall_rows=3)
        else:
            # The dark inside below the belt: a shell that follows the body's own flank, floor and deck, instead of
            # the box it was until turn 903. The box's flat floor ran through the arch-clipped rings, so the box
            # was cut away whole wherever a doorway crossed a wheel arch and the lower half of those doors came out
            # see-through (the Benson, Minx, Shark, Ice-Cream Van); `bottom_at` lifts the shell's floor with the
            # arch instead.
            pan_top = base + max(0.012, base * 0.20) * 1.05 + 0.0006

            def tub_int_half(z):
                return max(0.02, max(half_width_at(z), half_width_at(0.0)) * TUB_NARROW * 0.80)

            # The ceiling stands where the box's own top did: 2 cm under the lid's edge line (the dome's centre
            # less the crown, turn 394) — a ceiling that followed the dome per row rose above the deck's faces
            # between two loft rings (Shark's rear doors, 28 car_paint/car_trim pairs).
            lid_min = min(tub_h(lerp(door_z0, door_z1, k / 8.0)) -
                          TUB_CROWN * (tub_h(lerp(door_z0, door_z1, k / 8.0)) - base) for k in range(9)) - 0.020
            shell_top = max(pan_top + 0.03, min(lid_min, belt - 0.004))

            def tub_int_skin(z, y):
                # Inside both surfaces a doorway shows: the tub's own flank below its shoulder, and above it the
                # cabin's skirt, which starts at the lid's edge (`tub_half * tub_top_scale`) and leans in.
                return min(tub_flank(z, y), tub_half(z) * tub_top_scale) * 0.92

            door_interior(door_z0, door_z1, tub_int_half(0.0), pan_top, shell_top, TRIM,
                          half_at=tub_int_half, width_at=tub_int_skin,
                          bottom_at=lambda z: loft_bottom_at(tub_used, z),
                          breaks=[r[0] for r in (tub_used or ())], wall_rows=3)
    # The floor pan sits inside the sill, above the wheels' level and narrower than the body.
    add_floor_pan(max(smoothed) * TUB_NARROW, 0.82, 0.76, arches, flank=tub_flank, arch_cuts=list(BODY.last_arch_cuts),
                  bottom_at=lambda z: loft_bottom_at(tub_used, z), breaks=[r[0] for r in tub_used])

    # ---- the cabin ---------------------------------------------------------------------------
    # Where the art draws it: the roof is the bright stretch along the sprite's centre line, the windscreen and the
    # rear window the glass bands in front of and behind it (tools/spritescan.py measures the rows, the spec carries
    # them). The art foreshortens a windscreen to three or four rows on some cars and draws it wide on others, so the
    # bands put the gradients in the right place while the rake keeps a floor: a windscreen is never a wall.
    glass = spec.get("glass") or {}
    roof_rows = glass.get("roof")
    ws_rows = glass.get("windscreen")
    rw_rows = glass.get("rear_window")
    # The dark patch the classifier reads over the cabin is not a glass roof. In the art a saloon's, a coupe's or a
    # convertible's roof is a painted roof (or a soft top), and the model wears the sprite's own pixels there through
    # the plan uv; only the bubble-canopy bodies — the Schmidt's wedge — are glass all over up top, and they are the
    # one shape that keeps the glass cabin. Everything else takes the ordinary cabin: painted roof from the sprite
    # plus the panes built from the measured bands. Reading the patch as glass painted the whole roof (and on a
    # convertible the whole cockpit) as one pane.
    canopy = shape == "hypercar"
    # The body shape (tools/vehicle_types.py: BODY_SHAPES): the Zaton-era cars are fastbacks — no flat boot behind the
    # cabin, the roof runs back into a deck that falls to the tail with the rear window set into its top. Everything
    # else keeps the flat roof between the two screens.
    fastback = (spec.get("shape") or {}).get("body") == "fastback"

    def z_of_row(row):
        return -length * 0.5 + (row / float(art_h)) * length

    if roof_rows:
        roof_front = z_of_row(roof_rows[0])
        roof_back = z_of_row(roof_rows[1])
        windscreen_base = z_of_row(ws_rows[0]) if ws_rows else roof_front - length * 0.10
        rear_window_base = z_of_row(rw_rows[1]) if rw_rows else roof_back + length * 0.09
    else:
        cabin_front_raw, cabin_rear_raw = min(z_front_window, z_rear_window), max(z_front_window, z_rear_window)
        cabin_length = max(length * params["cabin"][0],
                           min(length * params["cabin"][1], cabin_rear_raw - cabin_front_raw))
        cabin_middle = (cabin_front_raw + cabin_rear_raw) * 0.5
        windscreen_base = cabin_middle - cabin_length * 0.5
        rear_window_base = windscreen_base + cabin_length
        roof_front = windscreen_base + cabin_length * 0.30
        roof_back = rear_window_base - cabin_length * 0.26
    # The sprite rows each screen band was measured over (tools/spritescan.SpriteParts._glass_band): the taper
    # `rear_band.half_front .. half_rear` runs from the band's own first row to its last, so it is read in the
    # band's own z span and not in the shorter span of the pane the builder lays inside it.
    ws_band_z = (z_of_row(ws_rows[0]), z_of_row(ws_rows[1])) if ws_rows else None
    rw_band_z = (z_of_row(rw_rows[0]), z_of_row(rw_rows[1])) if rw_rows else None

    cabin_top = base + (roof - base) * cabin_height_ratio
    rise = max(0.02, cabin_top - belt)
    # The screens run exactly as far along the body as the sprite draws them, and no further: the sprite is a picture
    # of the car from above, so its window bands ARE the plan footprint of the windscreen and the rear window, and
    # the plan uv the shader paints the model with maps them by z. The old floor (0.75 of the cabin's rise, at least
    # 3 % of the length) stretched the rake well past its band — the glass then sat over the sprite's bonnet rows and
    # the windscreen was painted with the bonnet's own pixels. A small floor only keeps a screen off the vertical.
    screen_floor = max(length * 0.012, rise * 0.22)
    windscreen_base = min(windscreen_base, roof_front - screen_floor)
    rear_window_base = max(rear_window_base, roof_back + screen_floor * 0.85)
    windscreen_base = max(windscreen_base, stations_z[0] + length * 0.03)
    rear_window_base = min(rear_window_base, stations_z[-1] - length * 0.03)

    BODY.deck_top_at = tub_mesh_lid_y
    BODY.deck_bonnet_end = windscreen_base
    roof_front = clamp(roof_front, windscreen_base + screen_floor, rear_window_base - length * 0.08)
    roof_back = clamp(roof_back, roof_front + length * 0.04, rear_window_base - screen_floor * 0.85)
    cabin_front, cabin_rear = windscreen_base, rear_window_base
    # The apex of a V-shaped rear window (spritescan.SpriteParts._glass_band `apex`): the sprite's panes narrow and
    # meet at the centre a few rows past the band, and the boot behind the tip is short. The glass pane stays where
    # the band is; the cabin's rear screen runs on to the apex and narrows to it, or the rear is a flat cut with a
    # wide boot behind it — the taper the sprite draws is lost.
    rw_apex_row = float((glass.get("rear_band") or {}).get("apex") or 0.0)
    rear_wedge = bool(rw_rows and rw_apex_row > rw_rows[1] + 1.0)
    rear_wedge_z = (clamp(z_of_row(rw_apex_row), roof_back + length * 0.06, stations_z[-1] - length * 0.02)
                    if rear_wedge else 0.0)
    # The tapered tail's cone runs from the roof's back edge down onto the boot and ends buried under its lid (turn
    # 797); everything about it — its plan, its section's roundness and the width of its lid — is read off the same
    # fraction of that span (turn 798).
    cone_tail_end = (min(stations_z[-1] - length * 0.02, rear_wedge_z + (rear_wedge_z - roof_back) * 0.30)
                     if (tapered and rear_wedge) else 0.0)

    def cone_t(z):
        """How far into the cone z is, 0 at the middle of the roof (where the plan, the lid's closing and the
        section's rounding all start) and 1 at the buried tip. Eased at both ends: the ring parameters change with
        zero slope there, so the roof's own surface runs into the dome without a curvature step"""
        if cone_tail_end <= roof_back + 1e-6:
            return 0.0
        z0 = lerp(roof_front, roof_back, 0.5)
        t = clamp((z - z0) / (cone_tail_end - z0), 0.0, 1.0)
        return t * t * (3.0 - 2.0 * t)

    rw_taper = glass.get("rear_band") or {}

    def rw_taper_frac(z):
        """The half width the sprite's rear panes reach at z, as a fraction of the body's half width: the band's own
        taper (half_front .. half_rear) and, past the band, the line those panes run on to the apex."""
        if not rear_wedge:
            return 0.0
        hf = float(rw_taper.get("half_front") or 0.0)
        hr = float(rw_taper.get("half_rear") or 0.0)
        if hf <= 0.0:
            return 0.0
        row = (z - z_of_row(0.0)) / max(1e-6, length) * art_h
        band_span = max(1e-4, float(rw_rows[1] - rw_rows[0]))
        apex_span = max(1e-4, rw_apex_row - float(rw_rows[1]))
        if row <= rw_rows[1]:
            return hf + (hr - hf) * clamp((row - rw_rows[0]) / band_span, 0.0, 1.0)
        return hr * clamp((rw_apex_row - row) / apex_span, 0.0, 1.0)
    ws_half_frac, ws_corner_f, ws_corner_r, ws_half_f, ws_half_r = glass_band_params(glass, "windscreen_band")
    rw_half_frac, rw_corner_f, rw_corner_r, rw_half_f, rw_half_r = glass_band_params(glass, "rear_band")

    def cabin_top_scale_at(z):
        """`greenhouse_section`'s top_scale at z — the cabin's lid width. The roof slab is `roof_share` wide the
        whole way; over a screen the lid follows the sprite's own glass taper, rescaled so its top edge is the
        roof's and its bottom the art's cowl (or boot) width. The loft's lid over the rake is the screen facet and
        its side quads are the A pillars: a lid clipped to the roof slab's width clipped every windscreen to the
        roof slab too (turn 411: the glass "too narrow" on the saloons whose art draws a wide screen)."""
        def share(frac):
            return clamp(frac / (TUB_NARROW * tub_top_scale), 0.25, 0.94)
        if z <= roof_front:
            ts = share(roof_share)
            if ws_half_frac > 0.0:
                b0, b1 = ws_band_z if ws_band_z else (windscreen_base, roof_front)
                ub = clamp((z - b0) / max(1e-4, b1 - b0), 0.0, 1.0)
                m = band_half_at(ws_half_frac, ws_half_f, ws_half_r, ub)
                if ws_half_f > ws_half_r + 0.03:
                    shape = clamp((m - ws_half_r) / max(1e-4, ws_half_f - ws_half_r), 0.0, 1.0)
                else:
                    # A band the sprite measures at one width (or after the arch clamp above) still cannot keep its
                    # cowl width right up to the head of the roof: the first roof station holds the roof slab's own
                    # width, so the lid stepped down there and the two corners it left stood up as pointed ears over
                    # the top of the windscreen (Morton +0.144 of the half width, U-Jerk +0.116, GT-A1 +0.104,
                    # A-Type +0.094, Benson +0.093). The widening fades out over the band the way the rake does, and
                    # ends exactly on the roof slab's width at roof_front.
                    shape = 1.0 - ub * ub * (3.0 - 2.0 * ub)
                ts = share(max(roof_share, roof_share + (max(ws_half_frac, roof_share) - roof_share) * shape))
        elif z >= roof_back:
            ts = share(roof_share)
            if rw_half_frac > 0.0:
                b0, b1 = rw_band_z if rw_band_z else (roof_back, rear_window_base)
                ub = clamp((z - b0) / max(1e-4, b1 - b0), 0.0, 1.0)
                m = band_half_at(rw_half_frac, rw_half_f, rw_half_r, ub)
                shape = (clamp((m - rw_half_f) / max(1e-4, rw_half_r - rw_half_f), 0.0, 1.0)
                         if rw_half_r > rw_half_f + 0.03 else 1.0)
                ts = share(max(roof_share, roof_share + (max(rw_half_frac, roof_share) - roof_share) * shape))
        else:
            ts = cabin_top_scale
        # A cone's lid closes to a point as the cone narrows: the roof's slab width carried down the tail kept a
        # flat top and two sharp lid corners the whole way to the boot (turn 798). From turn 802 the closing starts
        # at the roof's own middle, with the plan and the section, so the roof's rear half is part of the dome and
        # there is no station where the flat slab suddenly starts to round off.
        return lerp(ts, 0.16, cone_t(z)) if cone_tail_end > 0.0 else ts

    def cabin_section_at(station):
        ct = cone_t(station[0])
        # The pontoon cabin's roof rail takes 12 chords to the roof slab's (was CABIN_ARC 6 — a 30-degree rail
        # corner reads as a bevelled slab; turn 970).
        cab_arc = 12 if (pontoon_body and cone_tail_end <= 0.0) else CABIN_ARC
        return greenhouse_section(station[1], station[2], station[3], cabin_top_scale_at(station[0]),
                                  arc=(CONE_ARC if cone_tail_end > 0.0 else cab_arc),
                                  extra_levels=cabin_levels, crown=cabin_crown * (1.0 - ct), round_frac=ct,
                                  lid_relief=cabin_relief_at(station[0], station[1]) if cabin_relief_at else None)
    # The glasshouse stands on the body's own top edge: the tub's lid ends at `tub_top_scale` of its half width, and
    # a cabin narrower than that leaves a shelf of bare bonnet running round it — which read as a second block
    # bolted on top of the body. Its section (`greenhouse_section`) then tumbles in from that edge to the roof.
    def tub_edge_half(z):
        """The tub's own top edge (the lid's edge line) at z, as the loft built it: a chord between the two rings
        the tub really has. `tub_half(z)` is the measured curve, which bulges between two stations; the cabin's wall
        is built from that curve, so where the chord sat inside it the cabin's wall stood outside the tub's and the
        two crossed at the door's top edge (Land Roamers 022/030, turn 882)."""
        rings = tub_used or ()
        if not rings:
            return tub_half(z)
        if z <= rings[0][0]:
            return rings[0][1]
        if z >= rings[-1][0]:
            return rings[-1][1]
        for i in range(len(rings) - 1):
            a, b = rings[i], rings[i + 1]
            if a[0] <= z <= b[0]:
                return lerp(a[1], b[1], (z - a[0]) / max(1e-9, b[0] - a[0]))
        return tub_half(z)

    def cabin_base_half(z, plan=1.0):
        return max(0.02, min(tub_half(z), tub_edge_half(z)) * tub_top_scale * plan)

    cabin_width = max(0.02, max(cabin_base_half(z) for i, z in enumerate(stations_z)
                                if cabin_front <= z <= cabin_rear))

    # The side glass stops at the roof rail, not at the roof's top: the rounded shoulder above it is roof/pillar
    # paint, otherwise the side windows show from above as dark slabs lying on the roof. A glass canopy (Schmidt and
    # the other hypercars, a convertible) is the one case where the sides really do run up into a glass roof.
    roof_rail = cabin_top - (cabin_top - belt) * 0.14
    BODY.window_top = cabin_top if canopy else roof_rail
    BODY.cabin_half = cabin_width
    cabin_bottom = belt - (belt - base) * 0.10
    # The greenhouse's own roof is a dome, not a slab (user, turn 544: "popraw dachy samochodów, żeby nie były aż tak
    # płaskie"): the section's crown lifts the middle of the roof over its rail edge, and the roof stations ride an
    # arc along the car (`roof_arc` of the cabin's rise) with the plan drawing in towards the roof's two ends
    # (`roof_plan_taper`). Before this the roof stood 2.2 % of the rise over its ends and 6 % of the section height
    # across — 2 mm and 8 mm on a 0.5 m car, i.e. a flat plate with rounded edges.
    cabin_crown = 0.14
    roof_arc = 0.10
    roof_plan_taper = 0.07
    if pontoon_body:
        # The 1940s bodies are drawn as a rounded dome (the hero reference car's roof is an arc, not a slab): a
        # deeper crown across the roof and a higher arc along it (turn 970).
        cabin_crown = 0.20
        roof_arc = 0.10

    # Turn 801: the cone's plan is an oval, not a wedge cut off at the roof's back edge (the user: "boki tyłu kabiny
    # powinny być owalne a nie tak ścięte"). The cabin is widest at the middle of its roof and draws in on a quarter
    # ellipse from there to the tip, so the roof's own sides are part of the curve and there is no corner where the
    # roof ends: the old plan held the roof at its full width to `roof_back` and only then started to taper.
    cone_z0 = lerp(roof_front, roof_back, 0.5)
    cone_half0 = cabin_base_half(cone_z0, 1.0 - roof_plan_taper * math.sin(math.pi * 0.5))
    cone_span = max(1e-4, cone_tail_end - cone_z0)
    cone_tip = max(0.008, width * 0.020)

    def cone_half(z):
        # A superellipse rather than a plain quarter ellipse: the plain one left the tail as wide as the roof half
        # way down and the sprite's C pillars vanished into it (0.119 at the rear band's end against the sprite's
        # 0.082), the 0.85 power keeps the oval's flat-then-round outline at a slimmer tail.
        t = clamp((z - cone_z0) / cone_span, 0.0, 1.0)
        return math.hypot(cone_half0 * max(0.0, 1.0 - t * t) ** 0.85, cone_tip)

    # The windscreen's front edge, as the sprite draws it. A top-down sprite is a picture of the car from above, so a
    # screen that sweeps round into the pillars has a bowed front edge: its corners start further back than its
    # middle does (tools/spritescan.py: windscreen_bow). The sprite's edge is flat across most of the screen and only
    # rises at the corners — measured on the Meteor, Hachura, Miara and Z-Type it runs 0.2-0.3 of the bow at 0.7 of
    # the half width and 0.6-0.9 at 0.9 — which is a quartic rather than an arc. The bow is measured at the glass's own
    # half width and held from there out to the greenhouse's flanks (the greenhouse is wider than the glass, and a
    # quartic carried on past its measurement would eat the whole windscreen). It fades out towards the head of the
    # roof so the roof stays perpendicular to the body.
    windscreen_warp = screen_bow_warp(windscreen_base, roof_front)

    def cabin_bow_warp(x, y, z):
        # The screen's bow, but not below the belt: the cabin's skirt there is buried in the tub, and the tub is not
        # warped — bowing it put the cabin's door ring up to a centimetre behind the tub's, and the trim/paint
        # boundary of the cabin's skirt then cut the deck's at the door's edge (turn 947).
        if windscreen_warp is None or y <= belt + 1e-6:
            return 0.0
        return windscreen_warp(x, z)

    def cabin_cap_material(rear, z, x, y):
        # The cabin's end caps are buried in the tub; inside a doorway the part below the belt is what the opening
        # looks onto when the door is open, so it is trim there and not the body's paint.
        if y < belt + 0.004 and door_at(1.0 if x > 0.0 else -1.0, z) is not None:
            return TRIM
        return PAINT

    def cabin_station(z, top, plan=1.0):
        # The station's bottom sits under the tub's lid at the station's own half width, so the cabin's wall crosses the
        # body's top surface instead of floating on it — and, on a fastback whose deck falls below the belt at the
        # tail, the station never turns upside down (the loft would then build inward-facing faces, which the winding
        # audit flags). The lid is a dome now (turn 831), so the height read is the dome at the wall's own x, not the
        # lid's edge: the edge is the dome's lowest line and the dome rose through the cabin's base.
        half = min(cabin_width, cabin_base_half(z, plan))
        bottom = min(cabin_bottom, tub_dome_y(half, z) - 0.014, max(base + 0.002, top - 0.004))
        return (z, half, bottom, max(top, bottom + 0.004))

    def rake(t):
        # The glass leaves the bonnet and turns over into the roof as a curve: zero slope at both ends, so the
        # screen blends into the roof instead of meeting a flat slab at a hard corner.
        return t * t * (3.0 - 2.0 * t)

    # A fastback has no flat boot: the tail is the same shell as the cabin, falling from the roof's back edge (through
    # the rear screen) down to the top of the tail, so the deck is built as the greenhouse's own last stations.
    tail_z = stations_z[stations_count - 1] - length * 0.005
    deck_end = tub_top(1.0) if fastback else belt
    rear_base_top = lerp(cabin_top, deck_end, 0.45) if fastback else belt
    greenhouse = []
    # The Schmidt's (the hypercars') top is a teardrop: the windscreen is a quarter of a sphere, the doors sit under
    # a half cylinder and the boot under a half cone that runs down to the end of the tail. A saloon's smoothstep
    # screens, crowned roof and flat deck behind the rear screen read as a slab with rounded ends on this car.
    teardrop = shape == "hypercar"
    bubble = shape == "bubble"
    # The split screens (the sprites that draw two panes with a pillar between them): the panes are laid either
    # side of the gap, no bar on the glass (turn 527). The teardrop cockpit has no split; the bubble keeps its
    # windscreen's only.
    # The lower bound is 8 mm (was 6): a one-pixel post (the Dementia Limousine's, 2.2 % of the body) still has to
    # leave a gap the screen views and carcheck read as a split (POST_GAP_MIN 0.008).
    ws_split = split_pillar_half(glass, "windscreen_post", 0.008, 0.016, 0.015) \
        if glass.get("windscreen_split") and not teardrop else 0.0
    # Turn 762: the bubble's rear screen too, now that its band is measured from the art (the Stinger's two rear
    # panes around the body-coloured post: rear window 84..95, rear_post 0.203 of the body, where the game table
    # had placed a 4-row strip). The teardrop cockpit has no rear screen at all — its cone is the glasshouse.
    rw_split = split_pillar_half(glass, "rear_post", 0.004, 0.016, 0.015) \
        if glass.get("rear_window_split") and not teardrop else 0.0
    # No open-top cars: the six sprites whose cabin reads as one glass canopy (5 Beamer, 13 Minx, 40 Maurice,
    # 44 Arachnid, 57 T-Rex, 39 Morton) all draw the same glass-coloured glasshouse with a highlight — none draws
    # seats or a cockpit — so they are closed cars whose cabin the artist painted in the glass colour. Turn 415's
    # open_top rule took that canopy for a convertible and stripped the roof, screens and side glass off five of
    # them (user, turn 419: "w części aut pozanikały całkowicie dachy, chociaż je powinny mieć, na przykład
    # Maurice i Minx").
    bubble_top_at = None
    if teardrop:
        # The sprite is the plan and the shaded rows are the shape (tools/spritescan, the luminance map of the art):
        # the glasshouse opens at row 25 with the windscreen, reaches its full width by row 34, keeps it to row 58 and
        # comes to a point at row 92. The user asked for the dome widened to the sides: 0.82 of the body's half width
        # at the belt (was 0.60, the luminance reading before), so the canopy meets the body's shoulder and the car
        # no longer carries a narrow pod on a wide deck.
        # The sprite's measured glass (the 48 x 110 art, rows 15..86): the windscreen arch opens at row 15 at the
        # centre and reaches full width by row 34, the canopy holds it to the rear window at row 75 and rounds off to
        # row 86. The model used to open at row 25 as a wide flat edge and start tapering at row 58, which left the
        # windscreen short of the art and the rear window narrower than the glass the texture draws there.
        canopy_front = z_of_row(15)
        dome_top = z_of_row(34)
        barrel_end = z_of_row(74)
        kFull = 0.82

        def canopy_station(z, top, frac):
            bottom = min(cabin_bottom, max(base + 0.002, top - 0.004))
            # The cone stands on the sunk tail, not on the belt: its underside follows the body it sits on, so the
            # tip stays a solid wedge instead of a 4 mm sliver (which the winding audit flagged as inverted faces).
            # It goes down to the lid's edge height (the crown drops the lid towards its sides), so the canopy wall
            # is embedded along its whole footprint instead of ending above the lid at the outer edges.
            half_c = min(cabin_width, max(0.008, tail_plan_base(z) * frac * tail_sink(z)[0]))
            bottom = min(bottom, max(base + 0.002, min(top - 0.006, tub_dome_y(half_c, z) - 0.004)))
            # The plan of the greenhouse follows the sunk tail as well, so the cone stays inside the body it stands on.
            return (z, half_c, bottom, max(top, bottom + 0.004))

        # Quarter of a sphere: the roof line rises as a quarter circle (vertical at the bonnet, flat at the crown)
        # and the plan opens the same way — from a narrow nose at row 15 out to the full canopy width at row 34.
        for t in (0.0, 0.10, 0.22, 0.36, 0.52, 0.70, 0.86, 1.0):
            k = math.sin(t * math.pi * 0.5)
            greenhouse.append(canopy_station(lerp(canopy_front, dome_top, t), belt + rise * k,
                                             kFull * (0.12 + 0.88 * k)))
        # Half a cylinder over the doors: the same section and the same width from the dome to the rear window.
        for t in (0.2, 0.4, 0.6, 0.8):
            greenhouse.append(canopy_station(lerp(dome_top, barrel_end, t), cabin_top, kFull))
        # Half a cone from the rear window's top to the very end of the boot: the roof and the plan fall together
        # and the cone ends at the tail tip, where the sunk tail of the body has come to its own point under it.
        cone_top = tub_h(tail_z) + (belt - base) * 0.10
        for t in (0.0, 0.2, 0.4, 0.6, 0.8, 1.0):
            greenhouse.append(canopy_station(lerp(barrel_end, tail_z, t), lerp(cabin_top, cone_top, t),
                                             kFull * (1.0 - 0.92 * t)))
    elif bubble:
        # The Stinger's cockpit: a dome over the windscreen, a barrel over the seats and a cone that closes to a ridge
        # on the boot — the boot and the tail behind it keep the body's own width (this is not the Schmidt's sunk
        # tail: only the cockpit tapers). The sprite's own numbers (tools/carparts.py, panels.roof/glass): the roof
        # panel is 0.664 of the body's width (width_max 0.667), the glass 0.588 — the bright highlight in the middle
        # of it is only half the roof, which is what the first cut read as the whole cockpit and drew it too narrow.
        # The glass opens from 0.46 at row 45 (26 of 56 px), the roof holds 0.66 from row 55 to 82 and then draws in
        # to a ~12 px ridge (0.18 of the body) by row 88.
        kFull = 0.66
        barrel_end = lerp(roof_front, roof_back, 0.94)
        cockpit_rear = rear_window_base + (rear_window_base - roof_back) * 0.5

        def cockpit_station(z, top, frac):
            nearest = min(range(stations_count), key=lambda i: abs(stations_z[i] - z))
            bottom = min(cabin_bottom, max(base + 0.002, top - 0.004))
            return (z, min(cabin_width, max(0.02, station_half_width(nearest, z) * frac)), bottom,
                    max(top, bottom + 0.004))

        # Quarter of a sphere over the windscreen: the roof line rises on a quarter circle and the plan opens with it.
        for t in (0.0, 0.2, 0.4, 0.6, 0.8, 1.0):
            k = math.sin(t * math.pi * 0.5)
            greenhouse.append(cockpit_station(lerp(windscreen_base, roof_front, t), belt + rise * k,
                                              kFull * (0.70 + 0.30 * k)))
        # Half a cylinder over the doors: the same section and the same width from the dome to the taper.
        for t in (0.33, 0.66):
            greenhouse.append(cockpit_station(lerp(roof_front, barrel_end, t), cabin_top, kFull))
        # The tail of the dome: the roof line comes down onto the deck instead of stopping in a wall standing on the
        # boot (the old cone ended 26 mm over the boot's lid, a sharp lip across the back of the cockpit, user turn
        # 778). The curve leaves the barrel level (no crease behind the seats) and levels off at the deck's own
        # height, so the canopy runs into the bootwork; the last ring is buried under the lid and capped out of
        # sight. The plan holds the sprite's own rear glass band over the screen (0.6 of the body's half at row 84,
        # 0.541 at row 95, tools/cars/spritescan `rear_band`) and then draws in to the ridge the art ends on.
        tail_glass = (rear_window_base - barrel_end) / max(1e-4, cockpit_rear - barrel_end)
        rear_band_frac = clamp(float((glass.get("rear_band") or {}).get("half_rear") or 0.82), 0.30, kFull)

        def tail_frac(t):
            if t <= tail_glass:
                return lerp(kFull, rear_band_frac, t / max(1e-4, tail_glass))
            return lerp(rear_band_frac, kFull * 0.30, rake((t - tail_glass) / max(1e-4, 1.0 - tail_glass)))

        def tail_half(z, frac):
            nearest = min(range(stations_count), key=lambda i: abs(stations_z[i] - z))
            return min(cabin_width, max(0.02, station_half_width(nearest, z) * frac))

        def tail_station(z, top, frac):
            half_s = tail_half(z, frac)
            deck = tub_dome_y(half_s, z)
            bottom = min(cabin_bottom, deck - 0.016, top - 0.006)
            return (z, half_s, bottom, max(top, bottom + 0.004))

        for t in (0.0, 0.12, 0.26, 0.42, 0.58, 0.72, 0.84, 0.93, 1.0):
            z = lerp(barrel_end, cockpit_rear, t)
            deck = tub_dome_y(tail_half(z, tail_frac(t)), z)
            greenhouse.append(tail_station(z, lerp(cabin_top, deck - 0.006, rake(t)), tail_frac(t)))
    else:
        # Seven stations per screen (the smoothstep rise read as three visible facets at five, turn 360), a five
        # station roof arc and four along the rear screen: the roof arc and the rear screen are gentle curves, and
        # at six windscreen stations the Furore GT's trim strip crossed the screen's base (turn 578).
        # The windscreen's front is an arch (turn 818): the sprite draws the screen bowed — its cowl edge set back at
        # the corners (windscreen_bow) and the band narrowing towards the cowl (`half_front` < `half_rear`, which
        # `glass_band_params` reads as an inverted trapezoid and drops) — so the cabin's front stations follow an
        # elliptical arc from the cowl tip (the band's own first-row width) out to the roof instead of standing as a
        # rectangle with a sheared edge. 39 measured screens: tip 0.34–0.53 of the band's width, bow up to 5.75 px.
        ws_band_raw = glass.get("windscreen_band") or {}
        ws_half_raw = float(ws_band_raw.get("half") or 0.0)
        ws_ok = ws_half_raw > 0.0 and bool(glass.get("windscreen_measured")) and kind != "train"
        ws_tip = clamp(float(ws_band_raw.get("half_front") or 0.0) / ws_half_raw, 0.30, 1.0) if ws_ok else 1.0
        # The pane's own plan as the sprite draws it (spritescan._glass_band `arc`, turn 898): six width shares
        # from the cowl to the roof. The arch is that shape when the art gave one — most screens are a dome (wide at
        # the roof, narrowing fast at the cowl) and a straight taper reads them as a trapezoid (the T-Rex measured
        # 0.98 flat where the sprite draws 0.47 -> 0.69).
        # The profile is only in the spec when the band was read as a pane (the synthetic bands pass the same
        # glass-share and coherence gates in spritescan), so it does not need `windscreen_measured`.
        ws_arc = [float(q) for q in (ws_band_raw.get("arc") or [])] if ws_half_raw > 0.0 and kind != "train" else []
        ws_arched = (len(ws_arc) >= 3 and ws_arc[0] < 0.97) or ws_tip < 0.995

        def windscreen_arc(t):
            u = clamp(t, 0.0, 1.0)
            if len(ws_arc) >= 3:
                x = u * (len(ws_arc) - 1)
                i = min(int(x), len(ws_arc) - 2)
                return ws_arc[i] + (ws_arc[i + 1] - ws_arc[i]) * (x - i)
            if ws_tip >= 0.995:
                return 1.0
            return ws_tip + (1.0 - ws_tip) * math.sqrt(max(0.0, 1.0 - (1.0 - u) * (1.0 - u)))

        # The rear screen's own plan, the mirror of the windscreen's (turn 944): spritescan._glass_band now reads the
        # arc for the rear band too (its roof end is the band's first row, rows run from the nose back), so the rear
        # pane and the cabin's rear rings can take the arch the sprite draws instead of a straight trapezoid.
        rw_band_raw = glass.get("rear_band") or {}
        rw_half_raw = float(rw_band_raw.get("half") or 0.0)
        rw_arc = [float(q) for q in (rw_band_raw.get("arc") or [])] if rw_half_raw > 0.0 and kind != "train" else []
        # The dome canopy already closes its own rear screen (it is lofted, not laid), so the arch is for the glass
        # the builder lays: `rw_arched` also needs a cabin whose rear rings are the loft's.
        rw_arched = len(rw_arc) >= 3 and rw_arc[0] < 0.97 and not bubble

        def rear_arc(t):
            """Width share of the rear screen at the share t of its length, 0 at the boot end of the band and 1 at
            the roof's back edge (spritescan stores the arc from the far end to the roof for both bands)."""
            u = clamp(t, 0.0, 1.0)
            if len(rw_arc) >= 3:
                x = u * (len(rw_arc) - 1)
                i = min(int(x), len(rw_arc) - 2)
                return rw_arc[i] + (rw_arc[i + 1] - rw_arc[i]) * (x - i)
            return 1.0

        # An arched screen narrows its rings from station to station; with the seven the flat screen needed the cells
        # between them twisted enough that the loft's diagonal stood through the pane (car_glass/car_paint on the
        # Meteors, turn 818), so an arch takes nine stations over the same span.
        ws_steps = (0.0, 1.0 / 6.0, 2.0 / 6.0, 0.5, 4.0 / 6.0, 5.0 / 6.0, 1.0) if not ws_arched else tuple(
            i / 8.0 for i in range(9))
        for t in ws_steps:
            z = lerp(windscreen_base, roof_front, t)
            top = belt + rise * rake(t)
            station = cabin_station(z, top, windscreen_arc(t))
            greenhouse.append(station)
        for t in ((0.10, 0.20, 0.30, 0.40, 0.50, 0.60, 0.70, 0.80, 0.90) if cone_tail_end > 0.0
                  else (0.10, 0.30, 0.50, 0.70, 0.90)):
            # sin^2, not sin, on the 1940s pontoon bodies: the arc's slope is zero at the roof's two ends, where the
            # screens (rake()) arrive flat — with sin the roof rose straight off the top of each screen at a nonzero
            # slope and the joint read as a crease across the roof's front and back edge (turn 970). The other
            # bodies keep sin: sin^2 lowers their roof near the ends enough to leave the doorway's top row without
            # the shell behind it (039, 042: +1 see-through cell each in `--insides`).
            arc = math.sin(math.pi * t) ** 2 if pontoon_body else math.sin(math.pi * t)
            zr = lerp(roof_front, roof_back, t)
            plan = 1.0 - roof_plan_taper * arc
            if cone_tail_end > 0.0 and zr > cone_z0:
                plan = cone_half(zr) / cabin_base_half(zr, 1.0)
            greenhouse.append(cabin_station(zr, belt + rise * (1.0 + roof_arc * arc), plan))
        if rear_wedge:
            # A rear window drawn as a V (spritescan.SpriteParts._glass_band apex): the panes narrow and meet at the
            # centre a few rows past the band, the boot behind the tip is short. The screen runs on to that apex and
            # the cabin's plan narrows with the sprite's own taper, so the rear is the cone the sprite draws instead
            # of a box cut off at the last glass row with a wide flat boot behind it.
            rw_hf = float((glass.get("rear_band") or {}).get("half_front") or 0.0)

            def wedge_plan(z):
                return clamp(rw_taper_frac(z) / max(1e-4, rw_hf), 0.16, 1.0) if rw_hf > 0.0 else 1.0

            if tapered:
                # Turn 797: the Romero's cabin tail is a cone that runs down onto the boot the way the Stinger's
                # cockpit does (the user: "bardziej smukły tył kabiny, coś podobnego jak w Stinger"). The roof line
                # used to stop at the belt height — a wall standing 3.5 cm over the boot's lid at the V's apex —
                # so the cone is laid down onto the deck instead: the top falls to the lid's own height, the plan
                # draws in to a ridge and the last ring is buried under the boot lid (capped out of sight).
                # Turn 798: the plan was the sprite's V taper plus a C pillar, which bent twice (at the band's ends)
                # and ended in a flat 10 cm needle — a faceted tent. It is now one smooth curve from the roof's own
                # back edge (its own plan there, so the loft has no bulge to step out of) to a rounded tip, and the
                # section rounds off with it (cabin_section_at: round_frac, and the lid closes from the roof's
                # slab to a 16 % ridge), the two things that make the tail a cone instead of a pyramid.
                def tail_station(z, top, half):
                    half_t = min(cabin_width, max(0.008, half))
                    deck = tub_dome_y(half_t, z)
                    bottom = min(cabin_bottom, deck - 0.016, top - 0.006)
                    return (z, half_t, bottom, max(top, bottom + 0.004))

                for i in range(25):
                    t = 0.5 * (1.0 - math.cos(math.pi * i / 24.0))
                    z = lerp(roof_back, cone_tail_end, t)
                    deck = tub_dome_y(min(cabin_width, max(0.008, cone_half(z))), z)
                    greenhouse.append(tail_station(z, lerp(cabin_top, deck - 0.006, rake(t)), cone_half(z)))
            else:
                for t in (0.0, 0.2, 0.4, 0.6, 0.8, 1.0):
                    z = lerp(roof_back, rear_wedge_z, t)
                    top = lerp(cabin_top, rear_base_top, rake(t)) if fastback else belt + rise * rake(1.0 - t)
                    greenhouse.append(cabin_station(z, top, wedge_plan(z)))
        else:
            # The rear screen's rings follow the sprite's own plan (rear_arc) the way the windscreen's follow
            # `windscreen_arc`; the pane is laid all the way to the roof's back edge now (`rw_glass_start`), so the
            # rings have to be there for it to follow. With the four rings the old flat screen needed, the pane's
            # top stood out of the loft over the last sixth of the rake; an arched rear screen takes the nine
            # stations the arched windscreen takes — seven, not nine: the nine added needle rows to the roof rail
            # and its pad on every arched coupe (--slivers 18 779 -> 18 996, +217; seven measures 205 on car_039
            # against the 205 of four stations and the 194 before t944), and the arc reads the same (turn 944).
            rw_steps = (0.0, 1.0 / 3.0, 2.0 / 3.0, 1.0) if not rw_arched else tuple(i / 6.0 for i in range(7))
            for t in rw_steps:
                top = lerp(cabin_top, rear_base_top, rake(t)) if fastback else belt + rise * rake(1.0 - t)
                plan = rear_arc(1.0 - t) if rw_arched else 1.0
                greenhouse.append(cabin_station(lerp(roof_back, rear_window_base, t), top, plan))
    if fastback:
        for t in (0.28, 0.55, 0.80, 1.0):
            greenhouse.append(cabin_station(lerp(rear_window_base, tail_z, t),
                                            lerp(rear_base_top, deck_end, t ** 0.85)))
    # The cabin's own station rings: a wide pad on the crowned roof samples them (add_roof_pad, turn 803).
    BODY.roof_zs = [st[0] for st in greenhouse]

    # The pillars: the A pillar is the flank beside the windscreen, the C pillar the one beside the rear screen, and a
    # four-door car has a B pillar between its two side windows. The game's car table marks the side windows' own
    # positions along the body, so the B pillar sits between them.
    b_pillar = (z_front_window + z_rear_window) * 0.5 if int(spec.get("doors", 4)) >= 4 else None
    flank_pillar = max(length * 0.022, 0.035)

    def side_window_ok(z):
        rear_edge = rear_window_base if fastback else roof_back
        if z <= roof_front + flank_pillar or z >= rear_edge - flank_pillar:
            return False
        if b_pillar is not None and abs(z - b_pillar) < length * 0.030:
            return False
        return True

    # The windscreen runs the whole rake, up to the roof's own edge: the sprite draws the glass right up to the
    # roof row (its widest row is the last one), and a pane stopped at 80 % of the rake left a painted brow at
    # exactly the screen's widest part — the arch read as a truncated trapezoid (turn 901). The bubble canopy keeps
    # the old brow: its windscreen pane met the cockpit's side glass there (Stinger 046, 35 car_glass/car_glass_door
    # pairs), and the rear screen keeps its own 0.82 (a wedge rear pane extended to the roof folded at its top,
    # Benson 035).
    ws_glass_end = lerp(windscreen_base, roof_front, 0.80 if bubble else 1.0)
    # The rear pane runs the whole rake to the roof's back edge, as the windscreen runs to its front edge (turn
    # 944): the 82 % stop left an 18 % painted brow the sprite does not draw. The dome canopy keeps its stop (it is
    # lofted into the roof) and so does the V-shaped wedge tail: its pane narrows to the apex by the sprite's own
    # taper and, laid up to the roof edge, folded at its top on the last ring (Benson 035, car_glass overlap in
    # t944 — measured back to 0 with the 82 % stop).
    rw_glass_start = lerp(rear_window_base, roof_back, 0.82 if (bubble or rear_wedge) else 1.0)
    # How far round the shoulder the screens run before the paint starts. A saloon keeps the glass to the middle of
    # its rounded cabin (the shoulders beside a screen are the A pillar and the roof rail); a bubble canopy's arch is
    # the whole cockpit, and the sprite draws its windscreen as wide as the roof, so only the nearly vertical rim
    # stays paint.
    screen_shoulder = 0.86 if bubble else 0.52
    # The flank's window band is framed the same way a door's is: a strip of paint under the roof rail and above the
    # belt, so the side glass sits in the cabin wall instead of filling it corner to corner. The loft needs a level
    # at each strip for the paint to be there at all.
    # The glass is framed by a thin painted strip above the belt and under the roof rail instead of a quarter of the
    # band: on a taxi or a police car the old frames and the roof shoulder took more than half of the greenhouse and
    # the side windows read as squashed slits. Five rows across the band are what lets a pane's corner be rounded in
    # the mesh — with one row the glass filled the band corner to corner and had no corner to round.
    band_h = roof_rail - belt
    rail_frame = max(0.008, band_h * 0.14)
    sill_frame = max(0.006, band_h * 0.07)
    glass_lo_y = belt + sill_frame
    glass_hi_y = roof_rail - rail_frame
    glass_levels = [lerp(glass_lo_y, glass_hi_y, i / 5.0) for i in range(1, 5)]
    side_glass_band = 0 if bubble else 1
    # A saloon's glass is its own set of panels laid on the cabin (build_glass_panels below): the cabin's loft rings
    # are ten times coarser than a window's corner, so glass cut out of the loft by a vertex test always came out a
    # staircase of triangles. The loft then only needs the two heights that frame the band, and no stations for the
    # pane outlines.
    glass_panels = not (teardrop or canopy)
    cabin_levels = ((belt, roof_rail) if (bubble or glass_panels)
                    else tuple([belt, glass_lo_y] + glass_levels + [glass_hi_y, roof_rail]))
    glass_band_hi = 1 if (bubble or glass_panels) else 5

    def in_side_glass_band(band):
        return side_glass_band <= band <= glass_band_hi
    # The screens' own measured plan (tools/spritescan.SpriteParts._glass_band): how wide the sprite draws the glass
    # and how far its corners round off. The screens are rounded rectangles in plan, not sheets cut off square.
    ws_half_frac, ws_corner_f, ws_corner_r, ws_half_f, ws_half_r = glass_band_params(glass, "windscreen_band")
    rw_half_frac, rw_corner_f, rw_corner_r, rw_half_f, rw_half_r = glass_band_params(glass, "rear_band")

    def body_half_at(z):
        nearest = min(range(stations_count), key=lambda i: abs(stations_z[i] - z))
        return station_half_width(nearest, z)

    # The game's own door frames overlap by a few centimetres on most four-door bodies, so a window cut to each
    # door's own span put two panes over one door. Each window stops at the pillar it shares with its neighbour.
    door_window_bounds = {}
    pillar_before, pillar_after = set(), set()
    for _side in (1.0, -1.0):
        _spans = sorted([sp for sp in DOORS
                         if sp.get("side") and not sp.get("rear") and sp["side"] * _side > 0.0],
                        key=lambda sp: sp["z0"])
        for _sp in _spans:
            # The front bound is the cabin's own cowl (where the raked screen meets the body), not the roof's front
            # edge: a door whose front edge lies under the windscreen's rake had its glass start at the roof front
            # and the long front stretch of the door stayed paint (the Beamer's pane was 32 mm of a 212 mm door,
            # the Land Roamer's 12 mm). The pane's rows follow the wall's top line (add_side_glass_panel), so a
            # column under the rake comes out shorter — the window's front corner follows the A pillar.
            rear_zone = (rear_window_base if fastback else roof_back) - flank_pillar
            if _sp["z1"] > rear_zone + 2.0 * length / max(1.0, float(spec["size_px"][1])):
                # The doorway the sprite's own frames measured runs past the cabin band's rear edge by more than
                # two sprite pixels: the cabin band stops short of the doorway (the Stretch Limousine's cabin is
                # the car table's window outputs, which end behind the rear door; the art's frame opens the door
                # right up to its far edge). The measured doorway is the ground truth, so the door's window
                # follows it to the edge, a pillar's margin short.
                rear_zone = _sp["z1"] - flank_pillar
            door_window_bounds[_sp["index"]] = [max(_sp["z0"], windscreen_base + flank_pillar),
                                                min(_sp["z1"], rear_zone)]
        for _a, _b in zip(_spans, _spans[1:]):
            if _b["z0"] < _a["z1"]:
                _edge = (_b["z0"] + min(_a["z1"], _b["z1"])) * 0.5
                # Turn 981 (review 2, D1-3.3): the pillar between two doors was 2 x _gap + 2 x the pane's own frame
                # margin (0.09 m on a 1 m car, a slit of glass). The shared end is cut by the narrow gap here and
                # gets a slim frame of its own (`door_window_frame`), so the B pillar is ~0.026 m.
                _gap = max(length * 0.004, 0.005)
                door_window_bounds[_a["index"]][1] = min(door_window_bounds[_a["index"]][1], _edge - _gap)
                door_window_bounds[_b["index"]][0] = max(door_window_bounds[_b["index"]][0], _edge + _gap)
                pillar_after.add(_a["index"])
                pillar_before.add(_b["index"])

    def door_window_frame(index, z0, z1):
        """The pane's frame margins at its two ends and its corner radius: the shared pillar side takes a slim
        margin (D1-3.3), an outer end keeps `pane_frame`'s own."""
        margin, radius = pane_frame(z0, z1)
        slim = min(margin, max(0.006, length * 0.006))
        return (slim if index in pillar_before else margin,
                slim if index in pillar_after else margin, radius)

    def door_window_span(span):
        """The z span of the glass in a flank door: the door's own span inside the cabin's side-glass zone (a long
        coupe door reaches forward to the cab's front pillar), cut short of the pillar it shares with the next door."""
        return tuple(door_window_bounds.get(span["index"], (span["z0"], span["z1"])))

    def flank_window_span(z):
        """The z span of the flank window between the pillars that covers z, or (None, None)."""
        rear_edge = rear_window_base if fastback else roof_back
        lo, hi = roof_front + flank_pillar, rear_edge - flank_pillar
        if z <= lo or z >= hi:
            return None, None
        if b_pillar is not None and abs(z - b_pillar) < length * 0.030:
            return None, None
        if b_pillar is not None and z < b_pillar:
            return lo, b_pillar - length * 0.030
        if b_pillar is not None:
            return b_pillar + length * 0.030, hi
        return lo, hi

    def pane_frame(z0, z1):
        """The frame a side pane keeps at its ends and the radius its corners round over, both scaled to the pane."""
        span_z = max(1e-4, z1 - z0)
        band = max(1e-4, glass_hi_y - glass_lo_y)
        # The frame at the pane's ends and the radius its corners round over are kept about the same size: a wide
        # frame under a small radius reads as a step down at each end of the window (the "bowling pin" a taxi's
        # side glass turned into) instead of a rounded corner.
        margin = min(max(0.010, length * 0.016), span_z * 0.16)
        radius_z = min(max(0.010, band * 0.30), span_z * 0.16)
        radius_y = min(band * 0.12, radius_z)
        return margin, min(radius_z, radius_y)

    def screen_glass(x, z, z0, z1, half_frac, corner_f, corner_r, half_front=0.0, half_rear=0.0, band_z=None):
        """Is (x, z) inside the glass pane of a screen that spans z0..z1 in plan: its measured half width (tapering
        along the sprite's own band where the art tapers it), with the corners rounded the way the sprite draws
        them."""
        if half_frac <= 0.0:
            return True
        span = max(1e-4, z1 - z0)
        b0, b1 = band_z if band_z else (z0, z1)
        half_x = band_half_at(half_frac, half_front, half_rear, (z - b0) / max(1e-4, b1 - b0)) * body_half_at(z)
        allow = half_x
        # The corner's own reach is capped: a band whose sprite narrows over most of its length would otherwise be
        # cut into a long staircase by the loft's stations. A corner is a chamfer of at most a fifth of the pane and
        # a little under half its width.
        if corner_f > 0.001:
            allow = min(allow, glass_round_allow(half_x, min(corner_f * span, span * 0.22, half_x * 0.45),
                                                 z - z0, span))
        if corner_r > 0.001:
            allow = min(allow, glass_round_allow(half_x, min(corner_r * span, span * 0.22, half_x * 0.45),
                                                 z1 - z, span))
        return abs(x) <= allow

    def build_glass_panels(crown):
        """The screens and the side glass as panels of their own laid on the cabin's own surface.

        The cabin's loft rings are several centimetres apart while a window's corner rounds over three or four, so
        glass cut out of the loft faces by a vertex test could only ever be a staircase of triangles — the fan of
        slivers that read as a jagged A pillar. `add_side_glass_panel` / `add_screen_glass_panel` build a grid
        sampled along the pane's own outline with the wall's own vertices as its rows, laid a hair off the surface.
        The paint under it stays painted, so the pillar, the roof rail and the frame strips round the glass are the
        cabin's own faces."""

        def section_of(station):
            return cabin_section_at(station)

        def screen_panel(z0, z1, half_frac, corner_f, corner_r, material, half_front=0.0, half_rear=0.0,
                         band_z=None, taper_fn=None, split=0.0, wide=False, wall_columns=False, col_step=0.2,
                         min_half=1e-4, offset=0.0022):
            span = max(1e-4, z1 - z0)
            b0, b1 = band_z if band_z else (z0, z1)

            def allow_at(z):
                # Unmeasured (the art's screen was painted as a chrome reflection, not dark glass): the screen
                # spans the cabin's own glasshouse, keeping a pillar's width at each side. The old fallback took
                # the lid's edge — the roof slab's half width, a hand's width of glass once the roof was narrow —
                # and the saloons whose band the classifier could not read came out with a sliver of a screen
                # (user, turn 411: "the glass does not fit, too narrow").
                if taper_fn is not None:
                    half_x = taper_fn(z) * body_half_at(z)
                else:
                    half_x = (band_half_at(half_frac, half_front, half_rear, (z - b0) / max(1e-4, b1 - b0))
                              * body_half_at(z) if half_frac > 0.0
                              else 0.82 * cabin_base_half(z))
                allow = half_x
                cf = corner_f if corner_f > 0.001 else (0.16 if half_frac <= 0.0 else 0.0)
                cr = corner_r if corner_r > 0.001 else (0.10 if half_frac <= 0.0 else 0.0)
                if cf > 0.001:
                    allow = min(allow, glass_round_allow(half_x, min(cf * span, span * 0.22, half_x * 0.45),
                                                         z - z0, span))
                if cr > 0.001:
                    allow = min(allow, glass_round_allow(half_x, min(cr * span, span * 0.22, half_x * 0.45),
                                                         z1 - z, span))
                return max(min_half, allow)

            add_screen_glass_panel(greenhouse, section_of, z0, z1, allow_at, material, windscreen_warp,
                                   split=split, wide=wide, wall_columns=wall_columns, col_step=col_step,
                                   offset=offset, follow=True)

        def side_panel(z0, z1, side, material, index=None):
            if index is None:
                margin, radius = (pane_frame(z0, z1) + (None,))[:3]
                margin_rear = None
            else:
                margin, margin_rear, radius = door_window_frame(index, z0, z1)
            add_side_glass_panel(greenhouse, section_of, z0, z1, glass_lo_y, glass_hi_y, margin, radius, side,
                                 material, margin_rear=margin_rear)

        # The pane follows the arch the cabin's front stations took (windscreen_arc): a pane laid to the band's full
        # width on the narrowed front rings stood out of the wall and crossed its paint (car_glass/car_paint on the
        # two Meteors, turn 818).
        ws_span = max(1e-4, roof_front - windscreen_base)
        ws_b0, ws_b1 = ws_band_z if ws_band_z else (windscreen_base, roof_front)

        def ws_taper(z):
            frac = windscreen_arc((z - windscreen_base) / ws_span)
            band = band_half_at(ws_half_frac, ws_half_f, ws_half_r, (z - ws_b0) / max(1e-4, ws_b1 - ws_b0))
            lid = cabin_top_scale_at(z) * cabin_base_half(z, frac) * 0.97
            return min(band * frac, lid) / max(body_half_at(z), 1e-6)

        screen_panel(windscreen_base, ws_glass_end, ws_half_frac, ws_corner_f, ws_corner_r, GLASS,
                     ws_half_f, ws_half_r, ws_band_z,
                     taper_fn=(ws_taper if ws_arched else None), split=ws_split)
        if rear_wedge:
            # The sprite's panes run on to the apex as thin tips (the classifier still sees them past the band), so
            # the pane is laid to the apex with the band's own taper and the line of the tips after it.
            # Over a tapered tail the pane's edge is the section's own widest line, not the lid edge: the cone's
            # lid has closed to a ridge there (turn 798) and the old test clipped the screen to a strip of the lid.
            screen_panel(rw_glass_start, rear_wedge_z, rw_half_frac, rw_corner_f, 0.0, GLASS,
                         taper_fn=rw_taper_frac, split=rw_split, wide=tapered,
                         col_step=(0.1 if tapered else 0.2), min_half=(0.0025 if tapered else 1e-4))
        else:
            # The rear pane gets the windscreen's taper too: the pane follows the arch the rear rings took
            # (`rear_arc`) and never stands wider than the ring's lid at that z (turn 944 — a pane laid to the
            # band's full width on narrowed rings stood out of the wall and crossed its paint on the front, turn 818).
            rw_span = max(1e-4, roof_back - rear_window_base)
            rw_b0, rw_b1 = rw_band_z if rw_band_z else (roof_back, rear_window_base)

            def rw_taper_plan(z):
                frac = rear_arc((z - rear_window_base) / rw_span)
                band = band_half_at(rw_half_frac, rw_half_f, rw_half_r, (z - rw_b0) / max(1e-4, rw_b1 - rw_b0))
                lid = cabin_top_scale_at(z) * cabin_base_half(z, frac) * 0.97
                return min(band * frac, lid) / max(body_half_at(z), 1e-6)

            screen_panel(rw_glass_start, rear_window_base, rw_half_frac, rw_corner_f, rw_corner_r, GLASS,
                         rw_half_f, rw_half_r, rw_band_z,
                         taper_fn=(rw_taper_plan if rw_arched else None), split=rw_split)

        # Side glass hangs only on the doors: a pane on a stretch of flank no door covers (a "quarter window"
        # between the doors or behind the last one) is invented — the top-down art draws no side glass at all —
        # and read as an extra window on the cars that do not have one there (the Shark's rear quarter, user,
        # turn 419: "część aut ma dalej 2 dodatkowe szyby, chociaż nie ma drzwi").
        for side in (1.0, -1.0):
            for span in DOORS:
                if not span.get("side") or span.get("rear") or span["side"] * side <= 0.0:
                    continue
                z0, z1 = door_window_span(span)
                if z1 - z0 < length * 0.02:
                    continue
                side_panel(z0, z1, side, DOOR_GLASS_FIRST + span["index"], index=span["index"])

    def cabin_material(z, y, n, band, x=0.0):
        if bubble:
            # The Stinger's door runs up into the cockpit's own wall (user, turn 778): the dome's flank over a
            # doorway is that door's paint, so the door is one panel from the sill to the window's top edge and
            # carries its window with it. `band >= 0` is the wall between the belt and the roof rail (the ring
            # below the belt is buried in the tub's lid and would cross it, car_paint/car_paint_door), and the
            # arch's own ring at 50 degrees (the face below it reads |n.x| 0.56 on this ellipse, the one above
            # 0.42) is the window's top — the pane's own top edge (side_y1) sits on it within a millimetre — so
            # the crown above stays paint and the roof does not swing with the door.
            if band >= 0 and abs(n.x) > 0.50:
                span = door_at(1.0 if x > 0.0 else -1.0, z)
                if span is not None:
                    return DOOR_FIRST + span["index"]
            return PAINT
        if glass_panels:
            # Every pane is a panel of its own (build_glass_panels), so the cabin itself is all paint — except the
            # flank band over a doorway: that is the door's own upper frame, and the window pane lies on it. Left as
            # paint it stayed behind when the door opened (the pane swung away from its frame and the body's wall
            # filled the opening, turn 903).
            # `cabin_levels` is (belt, roof_rail) here, so the wall between them is band 0 (`in_side_glass_band`
            # keeps the 1..1 index the loft's fuller level list uses — it is always false with only two levels).
            # Band -1 is the cabin's own skirt (the 1-2 cm the loft runs down below the deck so the cabin does not
            # float on the tub). It is what one sees through an open door in the last rows above the deck's skin:
            # trim over a doorway, together with the deck's own top skin inboard of the lid's edge (turn 947).
            if band == 0 and abs(n.x) > 0.5:
                span = door_at(n.x, z)
                if span is not None:
                    return DOOR_FIRST + span["index"]
            # Turn 990: the skirt is only the band *below* the belt. `band` is -1 above the roof rail too, so
            # the roof's own shoulders and crown over a doorway fell into this rule and came out TRIM — a grey
            # rectangle on the roof above the doors, visible from above (the interior shell's ceiling showed
            # through it on every crowned cabin the player looked down on: the Taxi Xpress, Z-Type, Wellard…).
            if band < 0 and y <= belt + 1e-4 and abs(n.x) > 0.2:
                span = door_at(n.x, z)
                if span is not None:
                    return TRIM
            return PAINT
        if canopy:
            # The canopy body is all paint (the sprite's texture goes on it); its glass is a layer of its own laid
            # over the dome after the loft (the teardrop glass block below), never painted on the body's faces.
            # Over a door the canopy is that door's own paint, so a lifting door carries its half of the canopy.
            if teardrop and y > belt:
                side = 1.0 if x > 0.0 else -1.0
                span = door_at(side, z)
                if span is not None:
                    return DOOR_FIRST + span["index"]
            if y <= belt and abs(n.x) > 0.2:
                if teardrop and _door_z is not None and _door_z[0] <= z <= _door_z[1]:
                    return TRIM
                side = 1.0 if x > 0.0 else -1.0
                span = door_at(side, z)
                if span is not None:
                    return TRIM
            return PAINT
        if n.y > 0.30:
            # The top: the windscreen and the rear window are the raked stretches either side of the roof. Only the
            # middle of the width is glass: the rounded shoulders beside the screen (the A pillars and the roof rail
            # running onto the roof) stay paint, so the glass does not span the whole cabin. Where the sprite
            # measured the screen's own width that measurement decides instead of a normal: a test on the face's
            # normal cuts the glass along the shoulder's rings and the edge comes out as a staircase, while a test on
            # x runs down one ring line for the whole length of the screen.
            if z <= ws_glass_end:
                if ws_half_frac > 0.0:
                    if not screen_glass(x, z, windscreen_base, ws_glass_end, ws_half_frac, ws_corner_f, ws_corner_r,
                                        ws_half_f, ws_half_r, ws_band_z):
                        return PAINT
                elif abs(n.x) > screen_shoulder:
                    return PAINT
                return GLASS
            in_rear = (rw_glass_start <= z <= rear_window_base) if fastback else (z >= rw_glass_start)
            if in_rear:
                if rw_half_frac > 0.0:
                    if not screen_glass(x, z, rw_glass_start, rear_window_base, rw_half_frac, rw_corner_f, rw_corner_r,
                                        rw_half_f, rw_half_r, rw_band_z):
                        return PAINT
                elif abs(n.x) > screen_shoulder:
                    return PAINT
                return GLASS
            return PAINT
        # Side glass is the flank between the belt and the roof rail: the loft is split at those two heights
        # (band 0), so the window is the whole greenhouse wall, not only the one curve band whose normal happened to
        # be vertical enough. Inside a door's span the glass is the door's own window (it turns with the panel);
        # outside a door it is glass only between the pillars (side_window_ok).
        if abs(n.x) > 0.5 and in_side_glass_band(band):
            span = door_at(n.x, z)
            if span is not None:
                if side_glass_band == 1:
                    # The door's own window: framed inside the door's span and inside the cabin's own side glass zone
                    # — a long coupe door reaches forward to the cab's front pillar, and its glass use to sit level
                    # with the windscreen, which read as a second window wrapped round the A pillar. Its corners
                    # round over a share of the band's height, the way the art draws a window's corners.
                    z0, z1 = door_window_span(span)
                    if z1 - z0 < length * 0.02:
                        return PAINT
                    margin, margin_rear, radius = door_window_frame(span["index"], z0, z1)
                    if not panel_window_ok(z, y, z0, z1, glass_lo_y, glass_hi_y, margin, radius, margin_rear):
                        return PAINT
                return DOOR_GLASS_FIRST + span["index"]
            if side_window_ok(z):
                if side_glass_band == 1:
                    # The window between the pillars keeps its rounded corners too.
                    z0, z1 = flank_window_span(z)
                    if z0 is not None:
                        margin, radius = pane_frame(z0, z1)
                        if not panel_window_ok(z, y, z0, z1, glass_lo_y, glass_hi_y, margin, radius):
                            return PAINT
                return GLASS
        return PAINT

    # Station lines at each pane's frame and where its rounded corner begins: the window outline is then the mesh's
    # own lines, so a rounded corner is a smooth quarter of the pane instead of a staircase of whole faces.
    pane_stations = []
    for span in (() if glass_panels else DOORS):
        if not span.get("side") or span.get("rear"):
            continue
        z0, z1 = door_window_span(span)
        if z1 - z0 < length * 0.02:
            continue
        margin, margin_rear, radius = door_window_frame(span["index"], z0, z1)
        pane_stations += [z0, z0 + margin, z0 + margin + radius, z1 - margin_rear - radius, z1 - margin_rear, z1]
    if not glass_panels:
        for zed in (roof_front + flank_pillar, (rear_window_base if fastback else roof_back) - flank_pillar):
            r = max(0.010, (glass_hi_y - glass_lo_y) * 0.55)
            pane_stations += [zed, zed + r, zed - r]
        if b_pillar is not None:
            for zed in (b_pillar - length * 0.030, b_pillar + length * 0.030):
                r = max(0.010, (glass_hi_y - glass_lo_y) * 0.55)
                pane_stations += [zed, zed + r, zed - r]
    greenhouse = with_stations(greenhouse, door_edges + pane_stations)

    def canopy_plan_half(z):
        """The teardrop canopy's plan half width at z, read from the arch stations the loft built."""
        lo = hi = greenhouse[0]
        for st in greenhouse:
            if st[0] <= z:
                lo = hi = st
            else:
                hi = st
                break
        if lo[0] == hi[0]:
            return lo[1]
        u = clamp((z - lo[0]) / (hi[0] - lo[0]), 0.0, 1.0)
        return lerp(lo[1], hi[1], u)

    def canopy_half_at(z, y):
        """The teardrop canopy's own half width at (z, y), read from the arch stations the loft built: a part hung
        on the canopy (the door mirror) rests on its wall instead of floating beside the narrow dome."""
        lo = hi = greenhouse[0]
        for st in greenhouse:
            if st[0] <= z:
                lo = hi = st
            else:
                hi = st
                break
        if lo[0] == hi[0]:
            half_z, top_z = lo[1], lo[3]
        else:
            u = clamp((z - lo[0]) / (hi[0] - lo[0]), 0.0, 1.0)
            half_z, top_z = lerp(lo[1], hi[1], u), lerp(lo[3], hi[3], u)
        if y <= belt:
            return half_z * 0.93
        if top_z <= belt + 1e-4:
            return half_z * 0.10
        t = clamp((y - belt) / (top_z - belt), 0.0, 0.999)
        return half_z * math.sqrt(max(0.0, 1.0 - t * t))

    if teardrop:
        loft_dome([(z, half, bottom, top, 1.0) for z, half, bottom, top in greenhouse], cabin_material,
                  section_of=lambda half, bottom, top, _scale: arch_section(half, bottom, top, belt))

        def teardrop_section_of(station):
            return arch_section(station[1], station[2], station[3], belt)


        # The sprite's glass on the canopy (the 48 x 110 art): the windscreen arch opens at row 15, the side glass
        # runs either side of the roof stripe (4 art px of a 32 px canopy -> 0.15 of the half width) down to row 75,
        # and the full-width rear window band closes at row 86. The panes are sheets of their own laid over the
        # painted canopy, split along the door spans so each lift door carries its glass and its half of the roof;
        # they wear no sprite texture.
        z_glass_front = z_of_row(15)
        z_rear_win = z_of_row(75)
        z_glass_rear = z_of_row(86)
        # The stripe is ~0.10 of the canopy half (was 0.15: the painted roof stripe ate a fifth of the canopy's
        # width and the side windows read narrow); the glass runs out to the dome's own edge (the sprite draws the
        # windows down to the belt, with only the body-colour roof stripe left painted on top).
        stripe_share, glass_share = 0.10, 0.995

        def canopy_glass_inner(z):
            return stripe_share * canopy_plan_half(z)

        def canopy_glass_outer(z):
            return glass_share * canopy_plan_half(z)

        def glass_spans(side, z0, z1):
            door_edges = [e for sp in DOORS if sp.get("side") and not sp.get("rear")
                          and sp["side"] * side > 0.0 for e in (sp["z0"], sp["z1"])
                          if z0 + 1e-6 < e < z1 - 1e-6]
            cuts = sorted(set([z0, z1] + door_edges))
            for a, b in zip(cuts, cuts[1:]):
                if b - a < 1e-4:
                    continue
                sp = door_at(side, (a + b) * 0.5)
                # A sheet that ends on a door's edge stands CANOPY_GLASS_OFFSET off the dome, and the dome's own
                # normal leans forward there: the pane reached 1.7 mm past the door's front edge and the renderer
                # read the door's hinge off the glass instead of the painted panel (audit --doors on the Schmidt,
                # turn 468). Stop the sheet 2 mm inside the cut — the panes sit on separate doors, so a hairline of
                # painted dome at the seam is where they part anyway.
                a2 = a + (0.002 if any(abs(a - e) < 1e-9 for e in door_edges) else 0.0)
                b2 = b - (0.002 if any(abs(b - e) < 1e-9 for e in door_edges) else 0.0)
                yield a2, b2, (DOOR_GLASS_FIRST + sp["index"]) if sp is not None else GLASS

        for side in (1.0, -1.0):
            # Only the strip's own outer ends (the windscreen's leading edge and the rear window's seam) round; the
            # cuts at the door edges stay square so the side glass is one big window split by a thin seam instead of
            # a row of small rounded panes.
            canopy_hint = lambda x, y, z: (x, y - belt, 0.0)  # noqa: E731
            for a, b, mat in glass_spans(side, z_glass_front, z_rear_win):
                add_canopy_glass_panel(greenhouse, teardrop_section_of, a, b, canopy_glass_inner,
                                       canopy_glass_outer, mat, corner=0.018, side=side,
                                       round_front=a <= z_glass_front + 1e-6,
                                       round_rear=b >= z_rear_win - 1e-6, out_hint=canopy_hint)
            for a, b, mat in glass_spans(side, z_rear_win, z_glass_rear):
                add_canopy_glass_panel(greenhouse, teardrop_section_of, a, b, lambda z: 0.0,
                                       canopy_glass_outer, mat, corner=0.022, side=side, round_inner=False,
                                       round_front=False, out_hint=canopy_hint)
    elif bubble:
        def bubble_arch(half, bottom, top):
            """The bubble's arch section: the widest line is the belt, and a tail station whose crown has already
            come down to the belt's own height keeps its widest line half way up instead — with the belt it squeezed
            the whole arc into the top two millimetres and the crown came out as a fan of needle triangles."""
            return arch_section(half, bottom, top, min(belt, bottom + (top - bottom) * 0.5))

        loft_dome([(z, half, bottom, top, 1.0) for z, half, bottom, top in greenhouse], cabin_material,
                  section_of=lambda half, bottom, top, _scale: bubble_arch(half, bottom, top),
                  extra_levels=(belt, roof_rail), warp_z=windscreen_warp)

        def bubble_section_of(station):
            return bubble_arch(station[1], station[2], station[3])

        def bubble_top_at(z):
            """The dome's roof line at z (the cockpit stations it was lofted through), for a part that has to lie on
            the canopy: the split windscreen's post runs along the dome over the glass."""
            pts = sorted((st[0], st[3]) for st in greenhouse)
            if z <= pts[0][0]:
                return pts[0][1]
            if z >= pts[-1][0]:
                return pts[-1][1]
            for (z0, y0), (z1, y1) in zip(pts, pts[1:]):
                if z0 <= z <= z1:
                    return lerp(y0, y1, (z - z0) / max(1e-9, z1 - z0))
            return pts[-1][1]

        # The bubble's glass is a layer of its own over the painted cockpit: screens and side windows as panels
        # (the body faces stay paint and wear the sprite), the door panes hung on the doors.
        def bubble_screen_allow(z, z0, z1, half_frac, cf, cr, hf, hr, band_z):
            span = max(1e-4, z1 - z0)
            b0, b1 = band_z if band_z else (z0, z1)
            if half_frac > 0.0:
                half_x = band_half_at(half_frac, hf, hr, (z - b0) / max(1e-4, b1 - b0)) * body_half_at(z)
            else:
                half_x = screen_shoulder * canopy_plan_half(z)
            allow = half_x
            if cf > 0.001:
                allow = min(allow, glass_round_allow(half_x, min(cf * span, span * 0.22, half_x * 0.45),
                                                     z - z0, span))
            if cr > 0.001:
                allow = min(allow, glass_round_allow(half_x, min(cr * span, span * 0.22, half_x * 0.45),
                                                     z1 - z, span))
            return max(1e-4, allow)

        add_screen_glass_panel(greenhouse, bubble_section_of, windscreen_base, ws_glass_end,
                               lambda z: bubble_screen_allow(z, windscreen_base, ws_glass_end, ws_half_frac,
                                                             ws_corner_f, ws_corner_r, ws_half_f, ws_half_r, ws_band_z),
                               GLASS, windscreen_warp, wide=True, plan_art=True, wall_columns=True,
                               split=ws_split)
        add_screen_glass_panel(greenhouse, bubble_section_of, rw_glass_start, rear_window_base,
                               lambda z: bubble_screen_allow(z, rw_glass_start, rear_window_base, rw_half_frac,
                                                             rw_corner_f, rw_corner_r, rw_half_f, rw_half_r,
                                                             rw_band_z),
                               GLASS, wide=True, plan_art=True, wall_columns=True, split=rw_split)
        bub_rear_edge = rear_window_base if fastback else roof_back
        # The bubble's side glass starts at the cabin's cowl too (see door_window_bounds): its dome's side runs
        # from the windscreen's base, so a door under the rake keeps its glass.
        side_zone = (windscreen_base + flank_pillar, bub_rear_edge - flank_pillar)
        side_y0 = belt + (roof_rail - belt) * 0.04
        side_y1 = roof_rail - (roof_rail - belt) * 0.14
        for side in (1.0, -1.0):
            for span in DOORS:
                if not span.get("side") or span.get("rear") or span["side"] * side <= 0.0:
                    continue
                z0, z1 = max(span["z0"], side_zone[0]), min(span["z1"], side_zone[1])
                if z1 - z0 < length * 0.02:
                    continue
                margin, radius = pane_frame(z0, z1)
                add_side_glass_panel(greenhouse, bubble_section_of, z0, z1, side_y0, side_y1, margin, radius,
                                     side, DOOR_GLASS_FIRST + span["index"])
    else:
        loft(greenhouse, cabin_material, cabin_top_scale, extra_levels=cabin_levels,
             warp_z=cabin_bow_warp, crown=cabin_crown, cap_material_of=cabin_cap_material,
             section_of=lambda half, bottom, top, z: cabin_section_at((z, half, bottom, top)))
        if glass_panels:
            build_glass_panels(cabin_crown)
    if teardrop or bubble:
        # The canopy's dark inside: a dome 12 mm inside the canopy's own (the same arch stations, every half width
        # and top pulled in), lofted as one closed shell of trim. The doors' own upper frame is the dome itself
        # (`cabin_material`), so with a door open the opening runs from the belt to the roof rail and has to back
        # onto trim — the Schmidt was see-through on every row, the Stinger's last two (turn 905). A box-shaped
        # shell (door_interior) cannot follow a half-cylinder: its ceiling is flat, and a flat one either poked
        # through the dome or dropped to the belt and left the upper rows empty.
        _cap_inset = 0.012
        # The dome's own bottom runs down into the tub (`cabin_bottom`), where the deck is body paint: the shell
        # starts just over the belt instead, or its skirt crossed the deck on every station (367 pairs on the
        # Stinger).
        # Only the stations whose crown stands clear of the belt: at the canopy's nose and tail the top is already
        # at the belt and a dome there is a sliver that pokes through the outer one.
        # The hypercar's deck falls below the belt at the flank, so a dome floor at belt + 4 mm left the doorway's
        # belt row (1.5 mm above the belt) under the floor and above the deck, with the dome's wall starting 4 mm
        # too high: the row looked through the car (17 cells on 036). Over a doorway the floor sits 2 mm under the
        # belt instead — just enough for the dome's first arc band to start at the belt — and outside the doorways
        # it stays at belt + 4 mm (a floor on the deck there cut the paint, 46 pairs). The bubble (046) keeps
        # belt + 4 mm (its dome is warped).
        def _canopy_floor(z, half):
            if teardrop and _door_z is not None and _door_z[0] - 1e-4 <= z <= _door_z[1] + 1e-4:
                return belt - 0.002
            return belt + 0.004

        _inner = [(z, max(0.02, half - _cap_inset), _canopy_floor(z, half - _cap_inset), top - _cap_inset, 1.0)
                  for z, half, bottom, top in greenhouse if top - _cap_inset > belt + 0.02]
        _keep = lambda *_a: TRIM  # noqa: E731
        if teardrop:
            loft_dome(_inner, _keep,
                      section_of=lambda half, bottom, top, _s: arch_section(half, bottom, top, belt))
        else:
            loft_dome(_inner, _keep,
                      section_of=lambda half, bottom, top, _s: bubble_arch(half, bottom, top),
                      warp_z=windscreen_warp)

    if not (teardrop or bubble):
        # The cabin's own wall at (x, z) — the loft's rings of the cabin interpolated vertex for vertex, so a split
        # post laid on it follows the mesh and not a formula for the rake.
        def cabin_section_of(station):
            return cabin_section_at(station)

        def cabin_wall_y(z, x):
            return wall_y_at(wall_polyline(greenhouse, cabin_section_of, z), x)

        def cabin_wall_x(z, y):
            return wall_x_at(wall_polyline(greenhouse, cabin_section_of, z), y)

        # The doors' upper frame swings away with the door (`cabin_material`), so the opening runs from the sill up
        # to the roof rail: the dark inside has to reach it too. The tub's interior box (built before the cabin)
        # stops just under the belt, so the cabin gets its own shell, inset from the cabin's own wall (turn 903).
        if DOORS and glass_panels:
            _side = [sp for sp in DOORS if sp.get("side") and not sp.get("rear")]
            if _side:
                # The shell spans the whole doorway and its ceiling follows the cabin's own top line: a flat
                # ceiling at the roof rail poked out through the raked screens (120 car_paint/car_trim pairs on the
                # T-Rex), and clipping the span to the flat roof left the rest of the opening see-through (only
                # 21 % of the doorway backed on the Furore GT).
                _iz0 = max(min(sp["z0"] for sp in _side), greenhouse[0][0] + 0.004)
                _iz1 = min(max(sp["z1"] for sp in _side), greenhouse[-1][0] - 0.004)
                _itop = roof_rail - 0.004
                # ... and the cabin's roof is crowned, so a ceiling at the centre line is above the roof at the
                # ceiling's own edge: the ceiling is lowered to the roof's height at the width the shell has there
                # (the Bug's ceiling cut the crown's flank, turn 903). Two passes settle the width it converges on.
                def _shell_top(z):
                    t = min(_itop, cabin_wall_y(z, 0.0) - 0.004)
                    for _ in range(2):
                        w = max(0.02, min(cabin_width, cabin_wall_x(z, max(belt + 0.03, t - 0.02)) * 0.96 * 0.97))
                        t = min(t, cabin_wall_y(z, w) - 0.004)
                    return t
                # Trim the ends off where the cabin's own top is barely over the belt (the foot of a screen).
                while _iz0 < _iz1 - SHELL_MIN_SPAN and _shell_top(_iz0) < belt + 0.02:
                    _iz0 += 0.01
                while _iz1 > _iz0 + SHELL_MIN_SPAN and _shell_top(_iz1) < belt + 0.02:
                    _iz1 -= 0.01
                # The floor stands 6 mm over the belt: the tub's lid inside the cabin (its crown reaches ~3 mm over
                # the belt on the Furore GT) cut a floor at the belt line. A flat floor keeps the shell's rows at
                # door_interior's own 0.08 m steps — following the lid forced 0.025 m rows and made needle cells
                # (the floor's quads are the full cabin width).
                # The cabin's own ring lines inside the shell, thinned: a wall cell that chords across a station
                # bend cut the door's own wall (T-Rex 16 pairs); two rows a few millimetres apart make needles.
                _shell_breaks = []
                for _st in greenhouse:
                    if _iz0 + 0.004 < _st[0] < _iz1 - 0.004 and all(abs(_st[0] - _b) >= 0.012 for _b in _shell_breaks):
                        _shell_breaks.append(_st[0])
                if _iz1 - _iz0 > SHELL_MIN_SPAN:
                    door_interior(_iz0, _iz1, cabin_width, belt + 0.006, _itop, TRIM,
                                  half_at=lambda z: cabin_base_half(z, 1.0),
                                  # 4 % further in than the cabin's own wall: the loft's triangulated ring and the
                                  # bilinear section differ where the ring twists at the foot of a screen (up to
                                  # 10 mm on the Furore GT), and the shell has to stay inside it.
                                  width_at=lambda z, y: cabin_wall_x(z, y) * 0.96,
                                  breaks=_shell_breaks, top_at=_shell_top, wall_rows=3,
                                  warp=windscreen_warp)

        # (x, z) -> y, the order add_deck_plate samples a lid in.
        BODY.roof_surface = lambda x, z: cabin_wall_y(z, x)

        # The measured boot/trunk details and tail lamps rest on the body's own top at the centre line: the tub's
        # lid where the body is the tub, the cabin's shell where the cabin stands above it. A fastback's boot is the
        # tail of the greenhouse all the way down (the tub's lid lies under it: car_lamp_rear/car_paint and
        # car_chrome/car_paint on the A-Type, turn 439), and on any saloon whose cabin runs a little past the
        # measured rear window the boot lies on that slope too (the Meteor's trunk ornament sat on the tub's lid
        # inside the cabin's rear slope and cut its paint and its rear glass, turn 441).
        cab_z0, cab_z1 = greenhouse[0][0], greenhouse[-1][0]

        # Where the rear glass pane ends: at the measured band, or at the apex row the sprite's panes run on to
        # (`rear_wedge`): under the pane the glass stands 2.2 mm over the cabin wall, so a detail whose first rows
        # still reach under it rests on the glass, and behind the pane on the wall (1.5 mm over the crowned wall's
        # top line, which bends between the stations — the Meteor's trunk ornament, turn 441).
        rear_glass_end = rear_wedge_z if rear_wedge else rear_window_base
        if rear_wedge:
            BODY.deck_glass_edge = rear_glass_end

        def deck_y(z):
            tub_y = tub_height(z)
            if z >= rear_window_base and cab_z0 - 1e-6 <= z <= cab_z1 + 1e-6:
                lift = 0.0026 if z <= rear_glass_end else 0.0015
                return max(tub_y, cabin_wall_y(z, 0.0) + lift)
            return tub_y

        BODY.deck_surface = deck_y

    # A split windscreen (glass.windscreen_split) has no post of its own: the two panes above are laid either side
    # of the pillar gap (`ws_split`) and the cabin wall stays painted between them (turn 527). The gap is still the
    # barrier a measured hood ornament must stop short of: its rear rows would run onto the screen (the GT-A1's
    # ornament against the split-screen post, turn 461).
    if glass.get("windscreen_split") and not teardrop:
        BODY.windscreen_post_z = windscreen_base - (2.0 * ws_split + 0.0022 + 0.0016)

    if style == "jeep":
        # The Armed Land Roamer's machine gun on a roof ring (object 248 in the game): the ring (car_paint_turret) is
        # the pivot the renderer's turret spin turns the gun about, driven by the game's own attached-sprite angle.
        gun_z = (roof_front + roof_back) * 0.5
        ring_r = max(0.018, width * 0.055)
        # The ring's base cap disc sat at 0.99 of the crowned roof's apex, so the roof's own crown poked through the
        # cap (car_paint/car_paint_turret on the Land Roamers, turn 457): the ring stands on the crown's top line.
        gun_y = max(cabin_top + rise * 0.02, cabin_wall_y(gun_z, 0.0) + 0.0008)
        tube((0.0, gun_y, gun_z), (0.0, gun_y + 0.030, gun_z), ring_r, TURRET_PAINT, sides=10)
        tube((0.0, gun_y + 0.042, gun_z), (0.0, gun_y + 0.042, gun_z - length * 0.24), ring_r * 0.46, TURRET_TRIM,
             sides=8)

    # The 1940s nose: a narrow bonnet standing between two separate fenders (user, turn 538: "sporo samochodów ma
    # też charakterystyczną maskę — jak tutaj ... Samochód Bug jest najbliżej tego ale trzeba to lepiej wykonać").
    # The tub is lofted from the sprite's own outline, so its lid is one crowned sheet across the whole front and
    # cannot show the step the art draws between the bonnet and the fender tops each side of it. The bonnet is
    # therefore its own narrow, crowned volume standing a couple of centimetres over the lid, and the fenders are two
    # rounded mudguards over the front wheels, flush with the plan's outline and proud of the tub's tumblehome
    # shoulder — the three volumes the user's sketch has (bonnet core, fenders, body).
    # The 1940s shapes get that front from the pontoon hull itself now (turn 568). The `finned_50s` bodies — the
    # Cop Car, the Stretch Limousine, the Special Agent Car — are 1970s saloons whose sprite draws one crowned
    # bonnet across the whole width (hood_shape present: False on all three, only the Sports Limousine measures
    # the catwalk), and the narrow core on them read as a block bolted to the middle of the hood (turn 583).
    fendered_front = (not canopy and shape not in ("hypercar", "bubble", "pontoon_40s", "fastback", "tapered",
                                                   "finned_50s")
                      and params["fins"])
    front_fender_back = None
    if fendered_front and stations_z[0] + length * 0.02 < windscreen_base:
        # The measured grille band lies on the bonnet's nose (a contour the art's own outline is cut to): the core
        # starts behind it rather than lifting the band's bottom, so the grille stays the flat dark band on the lid
        # it was.
        nose_z = stations_z[0] + length * 0.004
        grec_f = PART_INFO.get("grille") or {}
        if len(grec_f.get("profile") or []) >= 2 and not fastback:
            nose_z = max(nose_z, -length * 0.5 + clamp(float(grec_f.get("z1", 0.0)), 0.0, 1.0) * length
                         + max(0.004, length * 0.006))
        # The bonnet stops short of the screen: the cowl band between them is the tub's own lid, where the wipers
        # lie and the screen's first glass rows stand (a core run up to the screen's base cut the glass and the
        # wiper tubes, 3-30 pairs per car).
        cowl_z = windscreen_base - max(0.008, length * 0.014)
        bonnet_raise = max(0.014, (tub_h(cowl_z) - base) * 0.22)

        def bonnet_half(z):
            t = clamp((z - nose_z) / max(1e-5, cowl_z - nose_z), 0.0, 1.0)
            return max(0.02, tub_half(z) * (0.40 + 0.10 * t))

        def bonnet_top_y(z):
            t = clamp((z - nose_z) / max(1e-5, cowl_z - nose_z), 0.0, 1.0)
            return tub_lid_y(0.0, z) + bonnet_raise * (0.70 + 0.30 * t)

        def bonnet_bottom_y(z):
            return tub_mesh_lid_y(bonnet_half(z), z) - 0.012

        # Five stations across the bonnet and an arc-4 section: the core is its own volume, a slim crowned bar, and
        # every extra station or arc level is 8 faces of a shape that is flat along its own length (the first cuts
        # carried nine stations of arc 6 — 522 triangles a car; this is 210 — user, turn 544: "oszczędzaj wierzchołki").
        bonnet_zs = [lerp(nose_z, cowl_z, i / 4.0) for i in range(5)]
        core_stations = [(z, bonnet_half(z), bonnet_bottom_y(z), bonnet_top_y(z)) for z in bonnet_zs]
        # The core's lid is crowned like the tub's (0.10 of its height): the crown is the chord the measured hood
        # parts rest on (`bonnet_ring_y`), and a flat lid left them resting inside the shoulder's rounded corner.
        core_section = (lambda half, yb, yt, ts:
                        rounded_section(half, yb, yt, min(half * 0.45, (yt - yb) * 0.45), ts, arc=CORE_ARC,
                                        barrel=True, crown=0.10))
        with forced_plan_uv():
            loft_dome([(z, hw, yb, yt, 0.78) for z, hw, yb, yt in core_stations],
                      lambda *_: PAINT, cap_material=PAINT, section_of=core_section)

        def bonnet_ring_y(ring, x):
            """The core's own top face at x in one station ring: rounded_section with crown builds a chord from the
            crown at the centre down to the lid edge `top_w` (and then rounds off to the flank)."""
            _z, hw, y_bot, y_top = ring
            h = max(1e-4, y_top - y_bot)
            radius = min(hw * 0.45, h * 0.45)
            drop = min(0.10 * h, radius * 0.8)
            top_w = max(1e-4, hw * 0.78)
            ax = abs(x)
            if ax > hw:
                return y_bot
            return y_top - drop * min(ax, top_w) / top_w

        def bonnet_top_at(x, z):
            """The core's own lid face at (x, z) — the stations' chords interpolated along z, exactly like
            tub_mesh_lid_y — or the tub's lid where the core is not."""
            if z < bonnet_zs[0] or z > bonnet_zs[-1] or abs(x) > bonnet_half(z):
                return tub_mesh_lid_y(x, z)
            for (za, ha, ba, ta), (zb, hb, bb, tb) in zip(core_stations, core_stations[1:]):
                if za <= z <= zb:
                    t = (z - za) / max(1e-9, zb - za)
                    ya = bonnet_ring_y((za, ha, ba, ta), x)
                    yb2 = bonnet_ring_y((zb, hb, bb, tb), x)
                    return lerp(ya, yb2, t)
            return tub_mesh_lid_y(x, z)

        _deck_surface, _deck_top = BODY.deck_surface, BODY.deck_top_at

        def bonnet_centre(z):
            return bonnet_top_at(0.0, z) if nose_z <= z <= cowl_z else (
                _deck_surface(z) if _deck_surface is not None else tub_height(z))

        BODY.deck_surface = bonnet_centre
        BODY.deck_top_at = (lambda x, z: bonnet_top_at(x, z) if nose_z <= z <= cowl_z
                            else (_deck_top(x, z) if _deck_top is not None else tub_mesh_lid_y(x, z)))
        BODY.deck_surface_x = (lambda x, z: bonnet_top_at(x, z) if nose_z <= z <= cowl_z and abs(x) <= bonnet_half(z)
                               else bonnet_centre(z))
        BODY.bonnet_core_half = bonnet_half
        BODY.bonnet_core_z0 = nose_z
        BODY.deck_bonnet_end = min(BODY.deck_bonnet_end, cowl_z) if BODY.deck_bonnet_end is not None else cowl_z

        # The fenders: a rounded mudguard over each front wheel. Its outer face is the plan's own outline at the
        # axle, so it never grows the silhouette; its top stands at the lid's edge height, which is above the tub's
        # tumblehome shoulder there — that is the bulge the sprite draws beside the bonnet.
        door_lo = min((span["z0"] for span in DOORS), default=0.0)
        f_rear = min(wheel_radius * 2.4, max(0.04, door_lo - z_front_wheel - 0.012))
        f_front = min(length * 0.17, max(0.04, z_front_wheel + length * 0.5 - 0.01))
        fender_half = max(0.020, width * 0.060)
        front_fender_back = z_front_wheel + f_rear

        def fender_section(half, yb, yt, ts):
            # The mudguard's own section: a plain rounded section, arc 4 (21 points, 296 faces a fender with its
            # five stations; the default arc 8 was 37 points and 692).
            return rounded_section(half, yb, yt, min(half * 0.45, (yt - yb) * 0.45), ts, arc=FENDER_ARC)
        for side in (-1.0, 1.0):
            reach = max(half_width_at(z_front_wheel), 0.02) * 0.978
            half_w = max(fender_half, (reach - tub_half(z_front_wheel)) * 0.5 + 0.012)
            stations_f = []
            for i in range(5):
                t = i / 4.0
                z = z_front_wheel - f_front + (f_rear + f_front) * t
                along = (z - z_front_wheel) / (f_rear if z > z_front_wheel else f_front)
                bump = max(0.0, math.cos(min(abs(along), 1.0) * math.pi * 0.5)) ** 0.35
                y_top = tub_h(z) - (tub_h(z) - base) * (0.16 + 0.10 * (1.0 - bump))
                stations_f.append((z, 0.006 + half_w * bump, base + 0.050, y_top, 0.62))
            with forced_panel_uv():
                loft_dome(stations_f, lambda *_: PAINT,
                          [(z_front_wheel, wheel_radius, wheel_radius * ARCH_RADIUS + max(0.005, width * 0.01))],
                          offset_x=side * (reach - half_w), section_of=fender_section)

    if pontoon_body:
        # The 1940s pontoon body (turn 568): the hull above is narrowed, and the fenders are welded open shells
        # reaching the sprite's full outline over both axles — lower than the bonnet ridge (0.72-0.78 of belt),
        # with the arch lip as the outer skirt's own bottom line — joined under the doors by running boards.
        BODY.deck_surface = lambda z: tub_h(z) + lid_relief_centre(z)
        BODY.deck_top_at = tub_mesh_lid_y
        BODY.deck_surface_x = (lambda x, z: tub_mesh_lid_y(x, z))
        BODY.deck_half_at = (lambda z: tub_half(z) * 0.86)
        BODY.deck_zs = [r[0] for r in (tub_used or ())]
        BODY.liner_flank = (lambda z, y, outer=None: tub_flank(z, y, outer))
        BODY.bonnet_core_half = (lambda z: tub_half(z) if z <= windscreen_base else 0.02)
        BODY.bonnet_core_z0 = stations_z[0] + length * 0.018
        if BODY.deck_bonnet_end is None or windscreen_base < BODY.deck_bonnet_end:
            BODY.deck_bonnet_end = windscreen_base
        _side_doors = [sp for sp in DOORS if sp.get("side") and not sp.get("rear")]
        _door_lo = min((sp["z0"] for sp in _side_doors), default=z_front_wheel + length * 0.14)
        _door_hi = max((sp["z1"] for sp in _side_doors), default=z_rear_wheel - length * 0.14)
        _arch_r = wheel_radius * ARCH_RADIUS
        _pad = max(0.022, length * 0.022)
        # The fenders sweep the full length of the body's ends: from the nose back over the front wheel to the
        # door line, and from behind the doors over the rear wheel to the tail, so the silhouette at every station
        # is the fender's full outline (and a car whose axle sits far back still has its long front wing).
        # They stop at the doors (turn 587, user: "tylne błotniki nachodzą na drzwi tylne"): the spans came from
        # the arch alone, so a car whose doorway reaches past the arch's front lip (the Dementia Limousine's
        # 0.172..0.375 against the arch at 0.259, the B-Type's 0.094..0.313 against 0.240, ten of the pontoon
        # cars) had the wing laid over the rear door and its seam line. The door edges are the same ones the fin
        # code below clamps to.
        _door_gap = max(0.004, length * 0.004)
        # The arch lips: the fender ends the running board butts against (the board runs under the doors from one
        # arch to the other, so it keeps its own span whatever the doors do to the fenders).
        _arch_front_end = z_front_wheel + _arch_r + min(_pad, length * 0.03)
        _arch_rear_start = max(z_rear_wheel - _arch_r - _pad, z_front_wheel + _arch_r + _pad + length * 0.05)
        # The front wing runs from the nose to the scuttle (the cowl at the windscreen's base), not just to the
        # arch's rear lip (turn 617): the sprite draws the wing's band beside the bonnet all the way back (the
        # Wellard's long wings, the B-Type's), and a wing that stopped at the arch left the hull's flank bare and
        # narrow between the arch and the body — a waist the art does not have. A car whose axle sits behind the
        # cowl keeps the arch span, so the arch is never left uncovered.
        _scuttle_end = max(_arch_front_end, pontoon_cowl_z)
        _front_end = min(_door_lo - _door_gap, _scuttle_end) if _side_doors else _scuttle_end
        _rear_start = max(_arch_rear_start, _door_hi + _door_gap) if _side_doors else _arch_rear_start
        _front_span = (stations_z[0] + length * 0.006, _front_end)
        _rear_span = (_rear_start, stations_z[-1] - length * 0.006)

        def pontoon_fender(side, axle_z, z0, z1, front):
            if z1 - z0 < 0.02:
                return
            # The rows are the hull's own stations over the fender plus the arch circle's angles: the old eight evenly
            # spaced rows were a second, unrelated set of cuts only a few millimetres from some of the hull's arch
            # stations (two thin bands between them) and a tenth of the fender's triangles.
            zs = [z0, z1] + [r[0] for r in (tub_used or ()) if z0 + 1e-4 < r[0] < z1 - 1e-4]
            for ang in (-80, -62, -44, -26, 0, 26, 44, 62, 80):
                za = axle_z + _arch_r * math.sin(math.radians(ang))
                if z0 + 0.001 < za < z1 - 0.001:
                    zs.append(za)
            zs = sorted(set(round(z, 5) for z in zs), reverse=True)
            # The hull's own arch stations and the circle's angle rows can land a millimetre or two apart: two rows
            # that close make a needle band across the whole fender for no change in shape.
            thin = []
            for z in zs:
                if not thin or abs(z - thin[-1]) > 0.003:
                    thin.append(z)
            zs = thin
            crown = max(0.006, (belt - base) * 0.045)
            max_span = max(axle_z - z0, z1 - axle_z, 0.04)

            def wing_rec(z):
                bonnet = hood_top_of_base(z)
                h_top = bonnet if bonnet is not None else tub_h(z)
                ridge_frac = 0.76 if bonnet is None else (0.75 if not front else 0.72)
                along = clamp(abs(z - axle_z) / max_span, 0.0, 1.0)
                fade = max(0.0, math.cos(along * math.pi * 0.5)) ** 0.55
                y_top = base + (belt - base) * (ridge_frac - 0.16 + 0.16 * fade)
                # The fender ridge always sits below the bonnet's own top line (20-25 % lower).
                y_top = min(y_top, base + max(0.0, h_top - base) * 0.80)
                y_in = base + max(0.0, h_top - base) * 0.58
                y_in = min(y_in, y_top - 0.008)
                if abs(z - axle_z) < _arch_r:
                    arch_y = wheel_radius + math.sqrt(max(0.0, _arch_r * _arch_r - (z - axle_z) ** 2))
                else:
                    arch_y = 0.0
                if arch_y > 0.0:
                    # The shell's inner edge must not dip into the wheel opening either: it starts on the hull at
                    # the arch circle's own height over the tyre.
                    y_in = min(y_top - 0.006, max(y_in, arch_y + 0.0018))
                y_skirt = max(base + 0.008, wheel_radius * 1.02)
                y_bot = min(y_top - 0.006, max(y_skirt, arch_y + 0.0015))
                x_in = max(0.01, max(tub_flank(z, y_in), tub_flank_plain(z, y_in)) + 0.0012)
                # The sprite's own outline at this station. `outer_half` is the body's flat width (the fenders'
                # widest station, held along the car by straight_side), while the 1940s art draws a waist between the
                # wings — B-Type 0.234 at the doors against 0.281 at the axles, the Wellard 0.190 against 0.234 — and
                # the wing may not stand outside it. The hull is already 0.84 of the flat width (the waist), so where
                # the outline meets the hull there is no wing at all and the wing ends (turn 621).
                # The wing's outer face on the sprite's own row (`outline_half_at`): the 3-point averaged stations
                # read 0.6-0.9 art px wide at the waist (the Z-Type's doors: 28.8 against 28) and 0.5 short at the
                # fenders once the 0.985 share was taken (34 -> 33.5).
                cap = outline_half_at(z) * OUTLINE_FRAC if row_half_widths else measured_half_at(z) * 0.985
                return (z, y_top, y_in, y_bot, x_in, cap, arch_y)

            recs = [wing_rec(z) for z in zs]

            def wing_ok(rec):
                # 12 mm of wing beside the hull: a thinner end is a vertical blade 5-6 mm wide whose own triangles
                # shade badly (audit --slivers counts them).
                return rec[5] > rec[4] + 0.012

            # The wing covers the axle and runs back and forward while the art's outline still stands outside the
            # hull. Its ends are cut where the two meet — at the boundary itself, interpolated between the last row
            # that fits and the first that does not, so the wing tapers into the hull instead of stopping at the
            # nearest hull station (the Benson's tail: the run of rows split at one station 2.4 mm wide of the hull
            # and the longest-run rule dropped the whole tail, leaving the flank 2.4 cm under the art).
            ok = [wing_ok(rec) for rec in recs]
            if not any(ok):
                return
            k0 = min((i for i in range(len(recs)) if ok[i]), key=lambda i: abs(recs[i][0] - axle_z))
            a, b = k0, k0
            while a > 0 and ok[a - 1]:
                a -= 1
            while b + 1 < len(recs) and ok[b + 1]:
                b += 1

            def wing_end(z_good, z_bad):
                lo, hi = z_good, z_bad
                for _ in range(10):
                    mid = (lo + hi) * 0.5
                    if wing_ok(wing_rec(mid)):
                        lo = mid
                    else:
                        hi = mid
                return lo

            kept = recs[a:b + 1]
            if a > 0:
                z = wing_end(recs[a][0], recs[a - 1][0])
                if z > recs[a][0] + 0.003:
                    kept.insert(0, wing_rec(z))
            if b + 1 < len(recs):
                z = wing_end(recs[b][0], recs[b + 1][0])
                if z < recs[b][0] - 0.003:
                    kept.append(wing_rec(z))
            recs = kept
            if len(recs) < 2:
                return
            def wing_cols(x_in, y_in, y_top, y_bot, crown, dx):
                """The wing's own section across the arch: the five control points the shell always had (hull edge,
                inner shoulder, crest, outer shoulder, lip) refined into a smooth curve with a monotone cubic
                (PCHIP) through them, three chords per span — four chords round a ~180 degree arch read as a folded
                plate, which is what made the 1940s wings angular (turn 970). The anchors are unchanged, so the
                wing's crest, lip and hull edge stay where every other detail was measured."""
                ctrl = [(0.0, y_in),
                        (0.30, min(y_top + crown * 0.45, y_top + (y_top - y_in) * 0.55)),
                        (0.62, y_top + crown),
                        (0.86, y_top - crown * 0.25),
                        (1.0, y_bot)]
                xs = [c[0] for c in ctrl]
                ys = [c[1] for c in ctrl]
                n = len(xs)
                d = [(ys[i + 1] - ys[i]) / (xs[i + 1] - xs[i]) for i in range(n - 1)]
                m = [d[0]] + [0.0] * (n - 2) + [d[-1]]
                for i in range(1, n - 1):
                    if d[i - 1] * d[i] <= 0.0:
                        m[i] = 0.0
                    else:
                        m[i] = 2.0 * d[i - 1] * d[i] / (d[i - 1] + d[i])
                out = [(x_in, y_in)]
                for i in range(n - 1):
                    h = xs[i + 1] - xs[i]
                    for k in (1, 2, 3):
                        t = k / 3.0
                        h00 = 2 * t ** 3 - 3 * t ** 2 + 1
                        h10 = t ** 3 - 2 * t ** 2 + t
                        h01 = -2 * t ** 3 + 3 * t ** 2
                        h11 = t ** 3 - t ** 2
                        xx = xs[i] + h * t
                        yy = h00 * ys[i] + h10 * h * m[i] + h01 * ys[i + 1] + h11 * h * m[i + 1]
                        out.append((x_in + dx * xx, yy))
                out.append((x_out, y_bot))
                return out

            rows = []
            under = []
            for z, y_top, y_in, y_bot, x_in, cap, arch_y in recs:
                x_out = min(max(x_in + 0.018, cap if row_half_widths else outer_half(z) * 0.985), cap)
                dx = x_out - x_in
                cols = wing_cols(x_in, y_in, y_top, y_bot, crown, dx)
                pts = [(side * cx, cy, z) for cx, cy in cols]
                pts.sort(key=lambda item: item[0])
                rows.append(pts)
                under.append((z, y_bot, x_out, max(0.01, max(tub_flank(z, y_bot), tub_flank_plain(z, y_bot)) + 0.0012),
                              arch_y))
            with forced_panel_uv():
                add_welded_grid(rows, PAINT, smooth=True)
                # The shell was open at both ends and 8.5 mm off the hull along its inner edge: from behind, the gap
                # between the hull (0.84 of the outline) and the wing's outer wall was a dark hole down to the
                # running board (user, turn 615). Each end gets its own section face, and the inner edge sits on
                # the hull's paint.
                for end_row, face in ((rows[0], 1.0), (rows[-1], -1.0)):
                    add_face([V(p) for p in end_row], PAINT, Vector((0.0, 0.0, face)), smooth=False)
                # The wing's underside: the lip and the hull's flank at the lip's own height, in runs that stop at
                # the arch's lips — over the arch the lip rides the arch circle and a floor there would be a
                # painted shelf 1.5 mm over the liner drum, so the well stays dark. Each run keeps the arch row it
                # meets, so the floor closes onto the lip instead of ending a station short.
                ok = [rec[4] <= 0.0 for rec in under]
                runs, i = [], 0
                while i < len(ok):
                    if not ok[i]:
                        i += 1
                        continue
                    j = i
                    while j + 1 < len(ok) and ok[j + 1]:
                        j += 1
                    a, b = max(0, i - 1), min(len(ok) - 1, j + 1)
                    runs.append(list(range(a, b + 1)))
                    i = j + 1
                for run in runs:
                    if len(run) < 2:
                        continue
                    grid = []
                    for k in run:
                        z, y_bot, x_out, x_hb, _arch = under[k]
                        seg = [(side * x_hb, y_bot, z), (side * x_out, y_bot, z)]
                        seg.sort(key=lambda item: item[0])
                        grid.append(seg)
                    add_welded_grid(grid, PAINT, smooth=False,
                                    outward_of=lambda _r, _c, _m: (0.0, -1.0, 0.0))

        if stations_z[0] + length * 0.02 < windscreen_base:
            for side in (-1.0, 1.0):
                pontoon_fender(side, z_front_wheel, _front_span[0], _front_span[1], True)
                pontoon_fender(side, z_rear_wheel, _rear_span[0], _rear_span[1], False)

            # Running boards: a flat welded shelf in TRIM between the fenders, under the doors. Its span is the
            # arches' own (not the fenders' ends): a fender clamped back to the rear door's edge leaves the board
            # running to the arch lip and not into the tyre (the wheel check caught the board 37 mm into the rear
            # tyre on the Wellard when the board followed the clamped fender).
            rb_z0 = _arch_front_end + 0.004
            rb_z1 = _arch_rear_start - 0.004
            if rb_z1 - rb_z0 > 0.03:
                y_board = base + (belt - base) * 0.085
                board_t = max(0.007, (belt - base) * 0.038)
                rb_zs = sorted(set([lerp(rb_z0, rb_z1, i / 5.0) for i in range(6)] +
                                   [sp["z0"] for sp in _side_doors if rb_z0 < sp["z0"] < rb_z1] +
                                   [sp["z1"] for sp in _side_doors if rb_z0 < sp["z1"] < rb_z1] +
                                   [r[0] for r in (tub_used or ()) if rb_z0 + 1e-4 < r[0] < rb_z1 - 1e-4]),
                              reverse=True)
                for side in (-1.0, 1.0):
                    rows = []
                    for z in rb_zs:
                        x_in = max(0.01, max(tub_flank(z, y_board), tub_flank_plain(z, y_board)) + 0.0045)
                        # The board keeps to the sprite's own outline too: over the waist it tucks under the hull's
                        # flank instead of standing 3-4 cm outside the art (turn 621).
                        # The board is the widest thing between the fenders (the art draws the waist on it: the
                        # Taxi Xpress' doors read 30 art px against the board's 0.965 share -> 29), so on a body with
                        # the row profile it reaches the outline itself.
                        if row_half_widths:
                            x_out = max(x_in + 0.004, min(max(x_in + 0.02, outline_half_at(z) * OUTLINE_FRAC),
                                                          outline_half_at(z) * OUTLINE_FRAC))
                        else:
                            x_out = min(max(x_in + 0.02, outer_half(z) * 0.965),
                                        max(x_in + 0.004, measured_half_at(z) * 0.965))
                        pts = [(side * x_in, y_board, z), (side * x_out, y_board, z),
                               (side * x_out, y_board - board_t, z)]
                        pts.sort(key=lambda item: item[0])
                        rows.append(pts)
                    add_welded_grid(rows, TRIM, smooth=False)

            _tub_flank_base = tub_flank

            def pontoon_wheel_flank(z, y, outer=False):
                bx = _tub_flank_base(z, y, outer)
                if (_front_span[0] - 0.002 <= z <= _front_span[1] + 0.002
                        or _rear_span[0] - 0.002 <= z <= _rear_span[1] + 0.002):
                    return max(bx, outer_half(z) * 0.965)
                return bx

            BODY.wheel_flank = pontoon_wheel_flank

    # Down on the flank: at the belt the nose has already rounded inwards, and a lamp set at the top of the curve
    # hangs in the air beside the corner.
    lamp_y = belt - (belt - base) * 0.38
    front_lamp = None
    tail_lamp = None
    if shape == "hypercar":
        # The hypercar's headlamps are the nose domes like every other car's (turn 506: the sprite draws them on
        # the bonnet because a top view sees the lens there, and laid on the hood they were two pale patches on the
        # paint). Its tail is the sinking cone with no bar to stand above, so the tail lamps stay strips on the
        # cone's own slope.
        def tail_lamp():
            # Tail lamps as lens strips along the outer edges of the sunk tail deck, following the lid's own taper
            # (the generic contour lamps and the old boxes floated over the tail the belt height had already left).
            for side in (-1.0, 1.0):
                lid_patch(0.46, 0.84, spine_end - length * 0.090, spine_end - length * 0.022,
                          side, LAMP_REAR, raise_top=0.005, depth=0.010, rows=8)
    if pontoon_body:
        # The 1940s lamps sit in the fenders' own front and rear faces, not on the narrow hull's nose and tail.
        def front_lamp():
            _lw = clamp(width * 0.070, 0.022, 0.042)
            _lh = max(0.018, width * 0.048)
            _fz = _front_span[0] - 0.0004
            _bhalf, _by, _bh, _bm, _brec = bumper_params(0)
            _bar_top = _by + _bh * 0.5
            _ly = max(base + (belt - base) * 0.46, _bar_top + _lh * 0.5 + 0.004)
            _oh = max(0.020, outer_half(_front_span[0] + length * 0.03))
            for _side in (-1.0, 1.0):
                _lx = _side * max(0.020, _oh * 0.88)
                # The chrome rim (turn 997): the fender's own front face leaves room up to its outer edge.
                _room = (_oh - 0.0015) - (abs(_lx) + _lw * 0.5)
                _bz = min(LAMP_BEZEL, 1.0 + 2.0 * max(0.0, _room) / max(1e-5, _lw))
                lamp_dome((_lx, _ly, _fz), _lw, _lh, 0.016, LAMP, face=-1.0,
                          sides=12 if _bz >= 1.10 else 8, bezel=_bz if _bz >= 1.10 else 0.0)

        def tail_lamp():
            _lw = clamp(width * 0.055, 0.018, 0.034)
            _lh = max(0.020, width * 0.050)
            _rz = _rear_span[1] + 0.0004
            _bhalf, _by, _bh, _bm, _brec = bumper_params(1)
            _bar_top = _by + _bh * 0.5
            _ly = max(base + (belt - base) * 0.40, _bar_top + _lh * 0.5 + 0.004)
            _oh = max(0.018, outer_half(_rear_span[1] - length * 0.03))
            for _side in (-1.0, 1.0):
                _lx = _side * max(0.018, _oh * 0.88)
                _room = (_oh - 0.0015) - (abs(_lx) + _lw * 0.5)
                _bz = min(LAMP_BEZEL, 1.0 + 2.0 * max(0.0, _room) / max(1e-5, _lw))
                lamp_dome((_lx, _ly, _rz), _lw, _lh, 0.014, LAMP_REAR, face=1.0,
                          sides=12 if _bz >= 1.10 else 8, bezel=_bz if _bz >= 1.10 else 0.0)

    def bumper_params(end):
        station = 0 if end == 0 else stations_count - 1
        half = max(0.02, smoothed[station] * TUB_NARROW * 0.99 * tail_taper(stations_z[station])[0])
        rec = (PART_INFO.get("bumpers") or {}).get("front" if end == 0 else "rear") or {}
        if rec.get("present") and rec.get("width", 0.0) > 0.2:
            half = min(half, max(0.025, rec["width"] * width * 0.5 * 1.03))
        bar_h = (belt - base) * 0.24
        if rec.get("height"):
            bar_h = clamp(rec["height"] * length, 0.03, max(0.036, (belt - base) * 0.32))
        return half, base + (belt - base) * 0.22, bar_h, bumper_finish(rec), rec

    # A tall measured bar reaches the fallback lamp dome's own height (the Wreck 9's front bar stood over the
    # dome's lower half): the domes sit on the bar's shoulder instead.
    lamp_h_est = max(0.022, width * 0.05)
    front_lamp_y = max(lamp_y, bumper_params(0)[1] + bumper_params(0)[2] * 0.5 + 0.002 + lamp_h_est * 0.5) \
        if shape != "hypercar" else lamp_y
    rear_lamp_y = max(lamp_y, bumper_params(1)[1] + bumper_params(1)[2] * 0.5 + 0.002 + lamp_h_est * 0.5) \
        if shape != "hypercar" else lamp_y
    # What stands on the nose's centre line in front of the lamp height (the dome pair stands beside it), and the
    # half width of the flat grille slab a plain three-box builds there (0.0 when its grille is the measured
    # outline on the bonnet lip, or there is none). The measured grille leaves the nose face free; the Zaton grille
    # of a fastback has its bumper guards at width*0.23; the slab of a plain three-box stays between its guards,
    # and the lamps clear the guards' own outer edge.
    slab_half = 0.0
    # The 1970s nose (`finned_50s`: the Cop Car, the Stretch Limousine, the Trance-Am, the Special Agent Car): the
    # sprite paints the grille as a dark slot a few rows deep on the nose (parts.grille), which a top-down art can
    # only hint at, and the old bonnet-lip bead built nothing from it (its first row on the Cop Car is 0.048 of the
    # length, past GR_MAX_ROW) — the face between the lamps stayed the bare end cap. It stands as a trim panel in a
    # frame on the end plane, as wide as the art's band (never narrower than width*0.32) and clipped clear of the
    # lamp pair beside it. Turn 583.
    fin_grille_half = 0.0
    # Turn 803: the Cop Car's nose from the official render — a tall chrome-ringed grille with vertical bars
    # between two big round headlamps (`add_fire_nose`, the fire engine's own nose), built at the fin grille's own
    # site below instead of the flat trim panel and the two small oval domes.
    police_nose = style == "police" and shape == "finned_50s" and not pontoon_body and not fastback
    if shape == "finned_50s" and not pontoon_body and not fastback and not police_nose:
        _fin_w = max(0.03, min(end_half_front * 0.40, width * 0.16))
        _fin_room = max(0.02, end_half_front * 0.86 - _fin_w - 0.004)
        fin_grille_half = clamp(max(width * 0.16, float((PART_INFO.get("grille") or {}).get("width") or 0.0)
                                    * width * 0.5), 0.02, _fin_room)
    if shape == "hypercar" or police_nose:
        nose_obstacle = 0.0
    elif fin_grille_half > 0.0:
        nose_obstacle = fin_grille_half
    elif pontoon_body:
        # The pontoon hull's nose is narrow: the lamps stand clear of the vertical grille at the hull's front.
        nose_obstacle = max(0.014, tub_half(stations_z[0] + 1e-4) * 0.68, width * 0.09)
    elif fastback:
        nose_obstacle = max(width * 0.17 * 0.5, width * 0.23 + 0.008)
    else:
        _bhalf0, _bar_y0, _bar_h0, _bar_m0, _brec0 = bumper_params(0)
        _fb_half0, _sweep0 = bumper_geometry(-1.0, max(0.025, _bhalf0), _bar_y0, _bar_h0, 0.028, 0.0)
        _guard0 = bumper_guard_at(_fb_half0, _bar_h0, _bar_m0)
        if len((PART_INFO.get("grille") or {}).get("profile") or []) >= 2:
            nose_obstacle = 0.0
        else:
            # The generic nose slab stays inside a narrow nose: on the Maurice (40) the nose station is 40 % of
            # the half width, so width * 0.15 alone was 80 % of it and the headlamps had no room beside it — with
            # the tip rounding above the dome ring cut the slab (car_lamp/car_trim, 19 pairs). Capped to 0.55 of
            # the nose's own half width (the Maurice's slab 0.140 -> 0.103 m), the lamp clears it again.
            slab_half = min(width * 0.15, end_half_front * 0.55)
            if _guard0 is not None:
                slab_half = min(slab_half, _guard0[0] - _guard0[1] - 0.006)
            slab_half = max(0.02, slab_half)
            nose_obstacle = max(slab_half, (_guard0[0] + _guard0[1]) if _guard0 is not None else 0.0)
    add_lamps(lamp_y, rear_hook=tail_lamp, front_hook=(lambda: None) if police_nose else front_lamp,
              front_lamp_y=front_lamp_y, rear_lamp_y=rear_lamp_y, grille_half=nose_obstacle)

    # Bumpers, plates and grille. The bumper's width, height and finish come from the sprite's own bumper mask
    # (tools/carparts.py) when it has one, so a narrow chrome bumper on a wide body stays narrow and chrome.
    bumper_bars = {}
    for end, z_sign in ((0, -1.0), (1, 1.0)):
        bumper_half, bar_y, bar_h, material, rec = bumper_params(end)
        if shape == "hypercar" and end == 1:
            # The hypercar's tail narrows to a point, so a bumper bar cut to the last plan station stood rounded
            # around the tip far wider than the tail itself. The diffuser below wraps the tail instead.
            continue
        curved_bumper(z_sign, bumper_half, bar_y, bar_h, 0.028, material)
        bumper_bars[z_sign] = (bar_y, bar_h)
        if end == 0:
            front_bar = (bumper_half, bar_y, bar_h, material)
        if end == 0:
            # The fastback's own chrome bumper guards (below) stand on the front bar at width*0.23 and the rubber
            # strip ran straight through them (car_bumper/car_chrome, 40 pairs on the A-Type, turn 439): the strip
            # leaves a gap at each guard, as it does for the generic chrome overriders.
            fb_gaps = [(sd * width * 0.23 - 0.012, sd * width * 0.23 + 0.012) for sd in (-1.0, 1.0)] if fastback else []
            add_front_bumper_details(bumper_half, bar_y, bar_h, z_sign, material, extra_gaps=fb_gaps)
    if shape != "hypercar":
        # The nose and tail lamp bars are for the saloons whose sprites paint a lamp strip across the end cap; on the
        # hypercar the nose has its own headlights and tail lamps, and its tail tip is too low and narrow for them.
        # Where the sprite did measure the lamps (add_lamps laid them on the bonnet/boot where the art draws them) the
        # bar would only be a second set of lamps under the real ones — the same for the grille: the measured outline
        # (parts.grille, the dark/chrome band the top-down art draws across the nose) sits on the bonnet's front lip.
        grec = PART_INFO.get("grille") or {}
        # The fastback's (A-Type, Z-Type) whole nose is the Zaton grille below, not the measured band; the 1970s
        # nose has its own grille panel on the end plane (fin_grille_half above), not a bead on the bonnet lip.
        if len(grec.get("profile") or []) >= 2 and not fastback and not pontoon_body and fin_grille_half <= 0.0:
            # The band is the art's own dark row across the bonnet's front lip, and the plan uv already paints it
            # there. Built as a slab the height was 3.5-10 cm (the dark band's own depth along the car): the Wellard
            # and the Shark carried a 7 cm cube, the Wreck 0 a 10 cm one, standing on the bonnet (user, turn 544:
            # "pousuwaj klocki z masek części samochodów, bo są nienaturalnie za duże, albo je zmniejsz"). A low trim
            # bead over the front lip now: the height is capped at GR_MAX_H and rows further back than GR_MAX_ROW of
            # the length (the bonnet's own shading) are left to the paint.
            gprof = [row for row in grec["profile"] if len(row) >= 3 and float(row[0]) <= GR_MAX_ROW]
            if len(gprof) >= 2:
                gh = clamp((grec.get("z1", 0.05) - grec.get("z0", 0.0)) * length, 0.010, GR_MAX_H)
                gm = CHROME if grec.get("material") == "chrome" else TRIM
                add_contour_part_sym(gprof, base + (belt - base) * 0.42, gh, gm,
                                     half_override=end_half_front * 0.95,
                                     surface=BODY.deck_surface or tub_height, surface_x=BODY.deck_surface_x)
        elif not fastback and not pontoon_body and fin_grille_half <= 0.0:
            # The generic nose slab stays between the chrome overriders: at width*0.30 it was wider than the guard
            # pair (the guards stand at half*0.46) and their upright legs ran through it (car_chrome/car_trim on the
            # Spritzer and every chrome-bar three-box car without a measured grille, turn 442).
            gy = base + (belt - base) * 0.52
            gh = (belt - base) * 0.16
            y0, y1 = gy - gh * 0.5, gy + gh * 0.5
            nose_z = -(length * 0.5)
            # the rim's front face is a strip `fr` wide and the grille's full length: a strip thinner than 4 % of
            # that length is an audit sliver, so the rim grows with the grille's width
            fr = max(clamp(gh * 0.20, 0.004, 0.010), 0.085 * slab_half)
            # ... and the corner radius keeps an inner arc of at least 4 mm: the backing sheet is a fan from
            # the centre, and a chamfer shorter than 4 % of the radius reads as a sliver
            radius = max(clamp(gh * 0.30, 0.006, 0.020), fr + 0.004)
            add_front_ring(slab_half, y0, y1, radius, fr, nose_z, 0.010, CHROME, steps=1)
            in_hw = max(0.006, slab_half - fr)
            in_y0, in_y1 = y0 + fr, y1 - fr
            in_r = max(0.0006, radius - fr)
            rrect_face_fan(in_hw - 0.0003, in_y0 + 0.0003, in_y1 - 0.0003, in_r, nose_z - 0.0040, TRIM,
                           outward=-1.0, steps=1)
            # Upright slats: a horizontal slat is 60 x 2 mm once the fit has compressed the nose, an audit sliver
            # (the same needle the Cop Car's ring faces measure), an upright one is tall against its width.
            nb = max(3, min(5, int(round(2.0 * in_hw / 0.014))))
            pitch = 2.0 * in_hw / float(nb)
            bar_t = pitch * 0.48
            for k in range(nb):
                bx = -in_hw + pitch * (k + 0.5)
                inset = 0.0
                for xx in (bx - bar_t * 0.5, bx + bar_t * 0.5):
                    dx = in_hw - abs(xx)
                    if dx < in_r:
                        inset = max(inset, in_r - math.sqrt(max(0.0, in_r * in_r - (in_r - dx) ** 2)))
                half_b = (in_y1 - in_y0) * 0.5 - inset - 0.0006
                if half_b < 0.004:
                    continue
                box((bx, gy, nose_z - 0.0064), (bar_t, 2.0 * half_b, 0.0044), CHROME)
    if shape == "hypercar":
        # What the reference render leads with: a front splitter under the nose, a rear diffuser with strakes between
        # twin exhausts, and two fins standing on the tail. All of it at the game's scale — the sprite paints the
        # body, these are the pieces the flat top view cannot show.
        nose_z = -(length * 0.5)
        tail_z = length * 0.5
        box((0.0, base * 0.72, nose_z - 0.002), (width * 0.84, 0.012, 0.052), TRIM)
        for side in (-1.0, 1.0):
            # Canards at the corners of the splitter: the nose of the sprite is wider at its lamps than the splitter.
            box((side * width * 0.30, base * 0.80, nose_z + 0.020), (width * 0.16, 0.010, 0.030), TRIM)
        # Rear diffuser: a wedge under the tail that follows the tail's own narrowing plan, all of it measured from
        # the tail surface (the old slab and strakes were scaled by one width factor and reached past the cone).
        tail_z = spine_end
        diff_z0 = tail_z - length * 0.095
        diff_z1 = tail_z - length * 0.012
        diff_bottom = base * 0.55
        for i in range(4):
            za = lerp(diff_z0, diff_z1, i / 4.0)
            zb = lerp(diff_z0, diff_z1, (i + 1) / 4.0)
            xa, xb = max(0.015, tub_half(za) * 0.72), max(0.015, tub_half(zb) * 0.72)
            for side in (-1.0, 1.0):
                quad((side * xa, diff_bottom, za), (side * xb, diff_bottom, zb), (side * xb, base + 0.002, zb),
                     (side * xa, base + 0.002, za), TRIM, (side, 0.0, 0.0))
            quad((-xa, diff_bottom, za), (xa, diff_bottom, za), (xb, diff_bottom, zb), (-xb, diff_bottom, zb),
                 TRIM, (0.0, -1.0, 0.0))
        xe = max(0.015, tub_half(diff_z1) * 0.72)
        quad((-xe, diff_bottom, diff_z1), (xe, diff_bottom, diff_z1), (xe, base + 0.002, diff_z1),
             (-xe, base + 0.002, diff_z1), TRIM, (0.0, 0.0, 1.0))
        mid_dz = lerp(diff_z0, diff_z1, 0.5)
        mid_span = max(0.02, tub_half(mid_dz) * 0.72)
        # The strakes hang under the diffuser but stay above the road plane (they used to poke below z 0).
        for strake in (-0.60, -0.20, 0.20, 0.60):
            box((strake * mid_span, diff_bottom - 0.002, mid_dz),
                (max(0.006, width * 0.020), 0.012, (diff_z1 - diff_z0) * 0.70), TRIM)
        # Twin exhausts tucked under the tail deck: they leave from behind the diffuser's rear face and run below
        # the tail cone's floor. At the deck's own height they ran into the narrowing cone's sides and bottom
        # (car_chrome/car_paint, car_chrome/car_trim on the Schmidt, turn 431).
        ex_z = tail_z - length * 0.030
        ex_half = max(0.02, tub_half(ex_z))
        ex_r = max(0.008, width * 0.022)
        ex_y = max(ex_r + 0.002, base * 0.75)
        # The pipes reach behind the tail as far as the front overriders stand ahead of the nose: the plan uv maps
        # z = ±L/2 onto the sprite, so a body whose nose fittings stick out further than its tail ones reads the
        # whole model shifted in the plan (the Schmidt's 4.7 px nose overhang moved every row 2 px rearward; the
        # exhausts at the nose's own reach put the bounding box back on the plan's centre, plan IoU 0.9558 ->
        # 0.9662, turn 727). The reach is the guard chain's own: the bar's D-section bulge + the guard tube.
        _bh, _by, _bar_h, _bm, _brec = bumper_params(0)
        _bulge = 0.028 * 0.62
        _reach = _bulge
        _guard = bumper_guard_at(max(0.025, _bh), _bar_h, _bm)
        if _guard is not None:
            _out = math.sqrt(1.0 - 0.64 * 0.64)
            _gout = _guard[1] + 0.0016
            _nz, _ny = _out / _bulge, -0.64 / max(1e-4, _bar_h * 0.5)
            _reach = max(_reach, _bulge * _out + _gout * _nz / math.hypot(_nz, _ny) + _guard[1])
        for side in (-1.0, 1.0):
            tube((side * ex_half * 0.42, ex_y, diff_z1 + 0.002),
                 (side * ex_half * 0.42, ex_y, tail_z + _reach), ex_r, CHROME, sides=6)
    if fastback and not pontoon_body:
        # The Zaton nose: a tall, narrow chrome grille standing proud of the bonnet between the headlamps, and a pair
        # of vertical bumper guards. It is what reads as "1940s saloon" at the game's scale, where a grille is three
        # pixels of the sprite.
        # The grille stands from the bumper up to the bonnet's own top at the nose (tub_top(0)), not above it: a taller
        # slab was a plate sticking up out of the bonnet in the side views. Its bottom is the bumper bar's top edge
        # (the bar bulges out in front of it, so a slab starting lower was cut by the bar's face, turn 398).
        frec = (PART_INFO.get("bumpers") or {}).get("front") or {}
        fbar_h = (belt - base) * 0.24
        if frec.get("height"):
            fbar_h = clamp(frec["height"] * length, 0.03, max(0.036, (belt - base) * 0.32))
        fbar_top = base + (belt - base) * 0.22 + fbar_h * 0.5
        grille_top = tub_top(0.0) * 1.02
        grille_bottom = max(base + (belt - base) * 0.16, fbar_top + 0.004)
        grille_h = max(0.02, grille_top - grille_bottom)
        grille_y = (grille_top + grille_bottom) * 0.5
        # The grille slab, its bars and the guards start on the end plane and stand out: centred behind it they
        # crossed the rising bonnet's nose faces (car_chrome/car_paint, turn 397).
        box((0.0, grille_y, -(length * 0.5 + 0.008)), (width * 0.17, grille_h, 0.016), CHROME)
        for bar in (-0.42, 0.0, 0.42):
            # The bars stand 1.5 mm in front of the slab's face: at -(L/2 + 0.020) with 8 mm depth their back face
            # lay on the slab's front face and float rounding made them cross it (car_chrome/car_trim on the
            # A-Type, turn 442).
            box((bar * width * 0.17, grille_y, -(length * 0.5 + 0.0215)),
                (width * 0.020, grille_h * 0.90, 0.008), TRIM)
        for side in (-1.0, 1.0):
            # The guards stand on the bumper bar's bulge, in front of it: on the end plane they were buried in the
            # bar's D-section (turn 398).
            box((side * width * 0.23, base + (belt - base) * 0.34, -(length * 0.5 + 0.028 * 0.62 + 0.011)),
                (0.016, (belt - base) * 0.62, 0.014), CHROME)

    if police_nose:
        # Turn 803 (the official render): the Cop Car's tall chrome-ringed grille with upright bars between two big
        # round headlamps in chrome sockets, standing on the nose plane over the chrome bumper — and the twin
        # bonnet ribs the art draws down the hood (columns 16..26 and 38..46, rows 15..41 of its 64 x 126 sprite),
        # raised chrome strips following the lid's own mesh height.
        fbar = bumper_bars.get(-1.0)
        fbar_top = (fbar[0] + fbar[1] * 0.5) if fbar else (base + (belt - base) * 0.34)
        zface = stations_z[0]
        add_fire_nose(zface, fbar_top + 0.006, tub_h(zface + length * 0.0015) - 0.006,
                      lambda y: tub_flank(zface + 0.006, y), lamp_frac=0.38, lamp_cap=0.034,
                      vertical_bars=True)
        # Turn 831 (the review): the twin chrome "bonnet ribs" the old code read off columns 16..26 and 38..46 of the
        # sprite are the art's highlights along the domed bonnet's shoulders, not two plated bars: as 10 mm chrome
        # blocks they cut the dome and read as rails bolted to the hood. The dome itself is the bonnet now
        # (wing_top_section), so the ribs are not built.
    if fin_grille_half > 0.0:
        # The 1970s grille (see fin_grille_half): a wide trim panel in a frame on the nose plane, from the bumper
        # bar's top to the bonnet's front lip, with upright chrome ribs. Stacked in front of the end cap with thin
        # gaps like the pontoon grille, so no layer's triangles cut another's (audit --intersect).
        fbar = bumper_bars.get(-1.0)
        fbar_top = (fbar[0] + fbar[1] * 0.5) if fbar else (base + (belt - base) * 0.34)
        zface = stations_z[0]
        gtop = max(fbar_top + 0.022, tub_h(zface + length * 0.0015) - 0.002)
        gbot = fbar_top + 0.002
        gh = max(0.014, gtop - gbot)
        gy = (gtop + gbot) * 0.5
        gw = fin_grille_half
        _g = 0.0008
        _z1 = zface - _g
        box((0.0, gy, _z1 - 0.004), (gw * 2.0, gh, 0.008), CHROME)
        _z2 = _z1 - 0.008 - _g
        box((0.0, gy, _z2 - 0.002), (gw * 1.80, gh * 0.82, 0.004), TRIM)
        _z3 = _z2 - 0.004 - _g
        for _bar in (-0.50, 0.0, 0.50):
            box((_bar * gw * 0.80, gy, _z3 - 0.002), (max(0.0035, gw * 0.14), gh * 0.82, 0.004), CHROME)

    if pontoon_body:
        # The 1940s vertical grille: a tall, narrow chrome frame on the bullnose's front face, from the bumper
        # bar's top up to the bonnet's folded front lip, with a dark recess and three upright chrome ribs.
        fbar = bumper_bars.get(-1.0)
        fbar_top = (fbar[0] + fbar[1] * 0.5) if fbar else (base + (belt - base) * 0.34)
        nose_half = max(0.012, tub_half(stations_z[0] + 1e-4))
        gw = clamp(width * 0.10, 0.016, max(0.016, nose_half * 0.62))
        zface = -(length * 0.5)
        gtop = max(fbar_top + 0.022, tub_h(stations_z[0] + length * 0.0015) - 0.002)
        gbot = fbar_top + 0.002
        gh = max(0.014, gtop - gbot)
        gy = (gtop + gbot) * 0.5
        # Stacked in front of the nose cap with thin gaps: each layer's back face sits in front of the previous
        # layer's front face, so no box's triangles cut through another's (audit --intersect).
        _g = 0.0008
        _z1 = zface - _g
        box((0.0, gy, _z1 - 0.004), (gw * 2.0, gh, 0.008), CHROME)
        _z2 = _z1 - 0.008 - _g
        box((0.0, gy, _z2 - 0.002), (gw * 1.66, gh * 0.84, 0.004), TRIM)
        _z3 = _z2 - 0.004 - _g
        for _bar in (-0.55, 0.0, 0.55):
            box((_bar * gw, gy, _z3 - 0.002), (max(0.0035, gw * 0.22), gh * 0.84, 0.004), CHROME)

    # Fins, chrome spear, belt strip, door handles, mirrors.
    if params["fins"]:
        rear = stations_count - 1
        fin_half = station_half_width(rear, stations_z[rear]) * tail_taper(stations_z[rear])[0]
        z_back = stations_z[rear]
        z_fin_front = z_back - length * 0.26
        # The fin stands on the tail behind the last side door: its outer face lies on the flank plane, and over a
        # door's span (the limousine's rear door ends at 0.59 of a 1.73 m body) it cut the door's own paint faces
        # (car_paint/car_paint_door_N, turn 442).
        door_ends = [sp["z1"] for sp in DOORS if sp.get("side") and not sp.get("rear") and sp["z1"] < z_back]
        if door_ends:
            # Behind the seam strip that marks the door's rear edge (it is `max(0.003, length * 0.004)` wide): the
            # fin's front face started 4 mm behind the door and the strip still reached past it, the fin's top
            # face crossing the gap line (the Dementia Limousine's rear door, car_paint/car_trim, turn 507).
            z_fin_front = max(z_fin_front, max(door_ends) + max(0.003, length * 0.004) + 0.002)
        lid = tub_h(z_back)
        rise = car_height * 0.12
        for side in (-1.0, 1.0):
            x_out = side * fin_half
            x_in = side * (fin_half - 0.022)
            tri((x_out, lid, z_fin_front), (x_out, lid, z_back), (x_out, lid + rise, z_back), PAINT, (side, 0.0, 0.0))
            tri((x_in, lid, z_fin_front), (x_in, lid, z_back), (x_in, lid + rise, z_back), PAINT, (-side, 0.0, 0.0))
            quad((x_in, lid, z_fin_front), (x_out, lid, z_fin_front), (x_out, lid + rise, z_back),
                 (x_in, lid + rise, z_back), PAINT, (0.0, 1.0, 0.0))
    # The chrome spear only runs where the flank is at its full width: over the tapered nose and tail a strip cut to
    # the widest station stands off the body like a blade.
    # The body's own surface at every (z, y), read from the very section the tub loft built, so every detail
    # below sits on the flank instead of standing off it or sinking into it.
    # A trim strip along the flank, following the body's own width at every station. The chrome spear and the belt
    # line used to be straight boxes at one half-width: on a body that narrows towards the nose and the tail their
    # ends came out of the bodywork as two dark bars hanging in the air (the "sticking-out beams", turn 253).
    def flank_strip(z0, z1, y, height, material, offset=0.0025, gaps=()):
        # Four rows across the height and a column on every loft station: a strip of two chords (bottom, top) across
        # the curved section, or one chord across a station kink, dipped inside the paint (turn 398). Every station
        # interval is split further where the chord at its middle sits off the wall (emit below): the loft splits a
        # twisted cell along one diagonal and that diagonal stands up to ~3 mm outside the bilinear patch between
        # two rings (the cell at the front edge of an arch, whose ring's sill is lifted by the arch cut). The old
        # ten evenly spaced cuts between the ends are gone (turn 577): the adaptive split already decides where the
        # wall bends away and the fixed cuts were only extra columns (a chrome spear cost 232 quads on the Cop Car).
        # `gaps` are (side, za, zb) spans the strip leaves out — the door seams stand on the same flank 0.5 mm above
        # the strip's own offset and a panel gap a strip runs through is one the two surfaces fight over (turn 640).
        rows = 4
        gap_cuts = [q for _side, ga, gb in gaps for q in (ga, gb) if z0 + 1e-4 < q < z1 - 1e-4]
        base_cuts = sorted(set([z0, z1] + gap_cuts +
                               [r[0] for r in (tub_used or ()) if z0 + 1e-4 < r[0] < z1 - 1e-4]))
        cuts = [base_cuts[0]]

        def emit(a, b, depth):
            # A station interval is split further while the strip's own chord at its middle sits more than a
            # quarter of a millimetre off the mesh's cross-section there (a twisted cell whose diagonal bends
            # the wall between the rings).
            if depth < 3:
                mid = (a + b) * 0.5
                dev = max(abs(tub_flank(mid, y + height * j / rows)
                              - (tub_flank(a, y + height * j / rows) + tub_flank(b, y + height * j / rows)) * 0.5)
                          for j in range(rows + 1))
                if dev > 0.00025:
                    emit(a, mid, depth + 1)
                    emit(mid, b, depth + 1)
                    return
            cuts.append(b)

        for ca, cb in zip(base_cuts, base_cuts[1:]):
            emit(ca, cb, 0)
        for side in (-1.0, 1.0):
            # Turn 988 (review 1, section 4): shared vertices along the strip so it shades as one ribbon (it was
            # loose `smooth=False` quads, four vertices each).
            vmap = {}

            def vp(z, yy):
                key = (round(z, 7), round(yy, 7))
                v = vmap.get(key)
                if v is None:
                    v = V((side * (tub_flank(z, yy) + offset), yy, z))
                    vmap[key] = v
                return v

            for za, zb in zip(cuts, cuts[1:]):
                if any(ga - 1e-6 <= (za + zb) * 0.5 <= gb + 1e-6
                       for s, ga, gb in gaps if s == side):
                    continue
                if any(in_arch(z, yy, pad=0.003)
                       for z in (za, (za + zb) * 0.5, zb) for yy in (y, y + height * 0.5, y + height)):
                    continue
                for j in range(rows):
                    ya, yb = y + height * j / rows, y + height * (j + 1) / rows
                    add_face([vp(za, ya), vp(zb, ya), vp(zb, yb), vp(za, yb)], material,
                             Vector((side, 0.0, 0.0)), smooth=True)

    if params["spear"] and not skipped("spear"):
        # The spear leaves the fender's own rear edge where the fender is bolted over the wing: run through it, the
        # chrome strip cut the mudguard's paint faces (car_chrome/car_paint on every fendered car).
        spear_z0 = max(-length * 0.26, front_fender_back + 0.004) if front_fender_back is not None else -length * 0.26
        # The chrome line breaks at every panel gap: the door seam stands 0.5 mm above the strip on the same flank,
        # and in a twisted cell the two read the wall differently enough to cross (car_chrome/car_trim on the
        # Beamer, turn 640).
        flank_strip(spear_z0, length * 0.26, base + (belt - base) * 0.50, 0.010, CHROME,
                    gaps=[(sec, z, z + sw) for sec, z, sw in side_door_seams()])
    # No belt strip: the trim bar along the bottom of the side glass stood 2.5 mm off the flank from the A pillar to
    # the tail and ran on past the rear window across the boot in a straight line, where the body has already dropped
    # away - it read as a black beam bolted to the doors instead of a line in the paint (turn 258).

    add_door_handles(tub_flank, belt - (belt - base) * 0.20, wall_top=tub_wall_top)
    # The mirrors hang on the cabin's flanks: a mirror cut to the body's width stood out past the widest station of
    # the whole car (2 cm of trim on either side, the "wing" the side views showed). They sit on the cabin's own
    # surface at their own height, not on a box at the widest half-width (which floated beside the glass).
    # The mirror head sits at the front corner of the side glass, just above the belt (a mirror box at the belt half
    # way along the door read as a black square stuck to the door panel). It is small and tall, the way the sprite
    # draws the mirror: a hair of body width, a finger's height.
    if teardrop:
        # The teardrop canopy is narrow at its nose, so the mirror hangs on the canopy's own wall where the dome has
        # reached its full width (further forward it floated well inboard of where a mirror could sit).
        mirror_z = dome_top + length * 0.025
        mirror_y = belt + (cabin_top - belt) * 0.16

        def mirror_wall(z, y):
            return wall_x_at(wall_polyline(greenhouse, teardrop_section_of, z), y)
    elif bubble:
        mirror_z = cabin_front + (cabin_rear - cabin_front) * 0.06
        mirror_y = belt + (cabin_top - belt) * 0.10

        def mirror_wall(z, y):
            return wall_x_at(wall_polyline(greenhouse, bubble_section_of, z), y)
    else:
        # The mirror hangs where the side glass starts, the roof_front station: there the cabin wall has its full
        # height. At cabin_front + 6 % of the cabin the windscreen's rake has barely begun (the Beamer's wall is
        # 13 mm tall above the belt there) and the plaque's top row went over that thin wedge's own edge into the
        # paint (car_paint/car_trim on the Beamer, turn 429).
        mirror_z = min(cabin_rear, roof_front)
        mirror_y = belt + (cabin_top - belt) * 0.10

        def mirror_wall(z, y):
            return cabin_wall_x(z, y)
    # The teardrop canopy carries its side glass as a sheet 2.2 mm off the dome over the very wall the mirror hangs
    # on: the plaque's skirts started 0.2 mm off the paint and cut through that glass (car_glass_door_0/1/car_trim
    # on the Schmidt, turn 431). On the canopy it stands on the glass instead.
    # The door glass now starts at the cabin's cowl, so the mirror plaque can sit over the pane: its skirts then
    # stand on the glass (2.2 mm off the wall) instead of 0.2 mm off the paint, where they were coplanar with it
    # (car_glass_door/car_trim on the Beamer and the Minx, turn 460).
    mir_over_glass = any(span.get("side") and not span.get("rear")
                         and door_window_span(span)[0] - 1e-6 <= mirror_z <= door_window_span(span)[1] + 1e-6
                         for span in DOORS)
    # On the domed canopies the pane is CANOPY_GLASS_OFFSET over the wall (the Schmidt's canopy glass needed more
    # than 2.2 mm: the twisted cone cells at its tail stood 2 mm outside the bilinear wall the pane is laid on, and
    # the sheet cut the paint under it, turn 466), so a plaque over that glass starts on top of it.
    mirror_ground = (CANOPY_GLASS_OFFSET + 0.0014 if teardrop else (0.0036 if mir_over_glass else 0.0002))
    if pontoon_body:
        # The narrow hull's cabin wall stands on a tighter rounded shoulder: 2.8 mm clear of it keeps the plaque's
        # skirt off the shoulder faces (car_paint/car_trim on the Taxi Xpress, turn 568).
        mirror_ground = max(mirror_ground, 0.0028)
    # Turn 875 (plan P2): a rounded mirror head on the cabin's wall instead of the 8 x 7 mm flank tile — the tile
    # was a hair of trim a top-down sprite draws, and in a three-quarter view the car had no mirror at all.
    head_w = clamp(length * 0.020, 0.013, 0.022)
    head_h = max(0.010, width * 0.018)
    mirror_proud = max(0.006, mirror_ground + 0.0025)
    # The foot down to the wall only where the head stands directly on the paint: over a door glass pane (2.2 mm off
    # the wall), on the canopy glass (3.0 mm) or on the pontoon shoulder (2.8 mm clear) it would cut it.
    mirror_skirt = mirror_ground < 0.0015 and style != "wreck"
    for side in (-1.0, 1.0):
        add_mirror_head(mirror_wall, mirror_z, mirror_y, side, head_w, head_h, TRIM,
                        depth=max(0.007, min(0.011, mirror_proud + 0.002)), ground=mirror_ground,
                        skirt=mirror_skirt)

    # Details on the body's surface: rocker trim between the arches, arch lips, side markers and an exhaust.
    rocker_z0 = max(stations_z[0] + length * 0.04, z_front_wheel + arch_radius + 0.012)
    rocker_z1 = min(stations_z[-1] - length * 0.04, z_rear_wheel - arch_radius - 0.012)
    # At the sill, not part-way up the flank: a strip a fifth of the body's height up ran as a bar across the doors.
    if not pontoon_body:
        add_rocker_strip(tub_flank, rocker_z0, rocker_z1, base + (belt - base) * 0.045,
                         max(0.012, (belt - base) * 0.035), bottom=tub_wall_bottom,
                         zs=[r[0] for r in (tub_used or ())])
        if os.environ.get("REG2_DBG_LIP"):
            for _az, _ay, _ar in arches:
                sys.stderr.write("LIP arch az %.4f ay %.4f ar %.4f top %.4f flare %.4f\n" % (
                    _az, _ay, _ar, _ay + _ar, max(0.007, width * 0.022)))
            for _z in (stations_z[0], -0.4219, -0.3979, -0.3769, -0.35):
                sys.stderr.write("LIP z %.4f half %.4f wall_top %.4f tub_h %.4f\n" % (
                    _z, half_width_at(_z), tub_wall_top(_z), tub_h(_z)))
        # Turn 988: the arch lip follows the bilinear flank (`outer=True`): the paint beside the opening is the
        # clipped piece of the bilinear quad, which stands up to 3 mm outside the diagonal the lip used to read.
        add_arch_lips(tub_flank, arches, width, flank_plain=tub_flank_plain)
    if not pontoon_body:
        add_side_markers(tub_flank, lamp_y, stations_z[0], stations_z[-1], top_of=tub_wall_top,
                         skip_front=fendered_front)
    if shape != "hypercar":
        # The number plate on the tail face: the one-box, cab and tractor bodies all carry one, and the three-box
        # tail used to have none of its own (its cream bar was the generic lamp box).
        add_plate(stations_z[-1], base + (belt - base) * 0.26, face=1.0,
                  clear_above=bar_top(bumper_bars, 1.0))
        add_exhaust(tub_flank, stations_z[-1], side=1.0,
                    bumper=(bumper_bars.get(1.0) or (0.0, 0.0)) + (0.028 * 0.62,))
    # The panel gaps down the flanks at every door's two ends, and the wipers resting on the windscreen's rake.
    # The seam follows the wider of the loft's diagonal split and its bilinear quad: a cell a wheel arch clipped
    # twists its diagonal inwards, and a gap line read off the diagonal stood inside the paint there (the rear door
    # edge over the rear arch of the Dementia Limousine, car_paint/car_trim, turn 507).
    add_door_seams(lambda z, y: tub_flank(z, y, outer=True), base + (belt - base) * 0.24, belt - (belt - base) * 0.04,
                   top=tub_wall_top, bottom=tub_wall_bottom, offset=0.0055 if pontoon_body else 0.0030)
    add_flank_details(tub_flank, belt - (belt - base) * 0.30)
    if not (bubble or teardrop):
        # The blades lie on the pane's own plan width: a measured screen narrower than the 0.82 default (the
        # Aniston's 0.44, the Dementia's 0.54, the Sports Limousine's 0.375 at the cowl — turn 889) left them
        # standing out over the paint on both sides of the glass.
        _ws_fr = ws_half_frac if ws_half_frac > 0.0 else 0.82
        _ws_row = 0.18
        _wiper_half = min(cabin_width * 0.80,
                          band_half_at(_ws_fr, ws_half_f, ws_half_r, _ws_row)
                          * body_half_at(lerp(windscreen_base, roof_front, _ws_row)) * 1.25)
        add_wipers([(0.0, belt + (cabin_top - belt) * rake(0.06), windscreen_base),
                    (_wiper_half, belt + (cabin_top - belt) * rake(0.86), roof_front)],
                   surface=lambda z, x: cabin_wall_y(z, x),
                   warp=lambda x, z: loft_sheet_warp(greenhouse, cabin_section_of, windscreen_warp, x, z))
    # A whip aerial on the rear corner of the roof on the long-roofed bodies (the art draws it as a hair line).
    if style in ("taxi", "police", "wagon") or kind == "limo":
        add_aerial(roof_back - length * 0.03, cabin_top, -cabin_width * 0.62)

    add_wheels(half_fn=tub_half if shape == "hypercar" else None, with_liner=not pontoon_body)
    # The roof's own stations stand up to `roof_arc` of the cabin's rise above `cabin_top` (the crowned roof arc
    # built in the greenhouse loop), so a fitting laid at `cabin_top` had its base inside the crown (car_paint/
    # car_trim on the Cop Car's lightbar and the taxis' roof lights, turn 461). The dome shapes (hypercar, bubble)
    # have no crowned arc.
    roof_peak = cabin_top + (0.0 if (teardrop or bubble) else roof_arc * max(0.02, cabin_top - belt))
    add_roof_extras(roof_peak, roof_front, roof_back, cabin_width,
                    roof_at=None if (teardrop or bubble) else cabin_wall_y)
    # The roof's peak, not its edge line: the roof is a dome now (roof_arc of the rise), and a measured roof ornament
    # laid at `cabin_top` sat inside its crown (the Panto's chrome badge: car_chrome/car_paint, turn 544).
    return roof_peak


# How far the box bodies (van, bus, wreck, train) tuck their noses and tails in: the art's plan corners are
# rounded over the last 8 % of the length, and the loft's square corners stood out past them. Measured over the
# fleet (turn 694): 0.11/0.10 -> 0.9677, 0.08/0.07 -> 0.9679, 0.06/0.05 -> 0.9680, 0.04/0.035 -> 0.9680,
# 0.0/0.0 -> 0.9679 (the Coupe 067 and 068 lose 0.0035 with the tuck off, the Vans 023/024/025 and the
# Ambulance 023-026 gain most with it shallow); 0.06/0.05 with no crossing anywhere.
REAR_TAPER_NOSE = 0.06
REAR_TAPER_TAIL = 0.05
REAR_TAPER_SPAN_NOSE = 0.08
REAR_TAPER_SPAN_TAIL = 0.10


def build_onebox(bus_style=True):
    """A tall one-box body (van, bus, APC, buggy, train): flat sides with a window band, roof nearly flat."""
    params = {
        "van": dict(height=0.92, belt=0.44, win_top=0.74, end_top=0.84, top_scale=0.92, window="cab"),
        "bus": dict(height=0.95, belt=0.40, win_top=0.68, end_top=0.92, top_scale=0.94, window="full"),
        "apc": dict(height=0.88, belt=0.56, win_top=0.70, end_top=0.83, top_scale=0.86, window="slit"),
        "buggy": dict(height=0.80, belt=0.46, win_top=0.69, end_top=0.87, top_scale=0.90, window="cab"),
        "train": dict(height=0.94, belt=0.42, win_top=0.66, end_top=0.94, top_scale=0.94, window="full"),
        "wreck": dict(height=0.94, belt=0.48, win_top=0.72, end_top=0.88, top_scale=0.92, window="cab"),
    }[kind if kind in ("van", "bus", "apc", "buggy", "train", "wreck") else "van"]
    if style in ("boxcar", "flatbed"):
        params = dict(params)
        params["window"] = "none"
    if style in ("hotdog_noprop",) and kind == "van":
        params = dict(params)
    # The side elevation comes from the kind's profile (tools/cars/vehicle_types.py, carried by the spec): the heights
    # are guesses the art cannot give, written down in one table per kind — the heights, the sill, the belt line,
    # the window band and the cab's rake. Older specs without a profile fall back on the kind's own defaults.
    prof = spec.get("profile") or {}
    if prof:
        params = dict(params)
        for key in ("height", "belt", "win_top", "top_scale", "window"):
            if key in prof:
                params[key] = prof[key]
    if style in ("boxcar", "flatbed"):
        # A box car and a flatbed have no side windows, and the kind's own profile (train: a narrow window band) was
        # merged over the "none" above: the whole box came out with a pane running its full length.
        params["window"] = "none"
    train_join = None
    if kind == "train" and style in ("boxcar", "loco", "coach"):
        # All three sprites are drawn tiling: at a wagon's end the art holds a join pattern — a narrow coupling in
        # the middle and the side buffers, the ground showing between them — instead of a full-width cap. The Box
        # Car is two wagons with such a join at the waist too (rows 120..136 of its 84 x 256 art, turn 659); the
        # Train (the locomotive, 059) is one body whose two ends are the join (rows 0..12 and 246..256, turn 660);
        # the Train Cab (the coach, 060) has one at its rear only (rows 0..13 of its 80 x 256 art, its front a plain
        # taper). The closed one-box loft covered every one of those gaps.
        def _row_z(row):
            return length * 0.5 - (row / float(art_h)) * length

        if style == "coach":
            train_join = {
                "gap": None,
                "ends": (_row_z(256), _row_z(14)),
                "shoulders": [(14, 76), (16, 78)],
                "rows": [
                    (0, 1, [(34, 43)]), (2, 3, [(34, 45)]),
                    (4, 5, [(22, 23), (32, 47), (56, 57)]),
                    (6, 7, [(10, 17), (20, 25), (32, 37), (42, 47), (54, 59), (62, 67)]),
                    (8, 9, [(6, 25), (32, 49), (54, 73)]),
                    (10, 11, [(6, 25), (30, 49), (54, 73)]),
                    (12, 13, [(6, 25), (28, 51), (54, 73)]),
                ],
            }
        elif style == "boxcar":
            train_join = {
                "gap": (_row_z(136), _row_z(120)),
                "ends": (_row_z(246), _row_z(10)),
                "shoulders": [(10, 74), (14, 82), (114, 82), (120, 74),
                              (136, 74), (140, 82), (240, 82), (246, 76)],
                "rows": [
                    (0, 1, [(38, 45)]), (2, 3, [(10, 23), (36, 47), (60, 73)]),
                    (4, 7, [(8, 25), (34, 49), (58, 75)]), (8, 9, [(12, 23), (28, 55), (60, 71)]),
                    (120, 121, [(10, 23), (28, 55), (60, 73)]), (122, 123, [(12, 21), (32, 51), (62, 71)]),
                    (124, 125, [(8, 25), (32, 51), (58, 75)]), (126, 127, [(8, 25), (36, 47), (58, 75)]),
                    (128, 129, [(10, 23), (36, 47), (60, 73)]), (130, 133, [(8, 25), (34, 49), (58, 75)]),
                    (134, 135, [(12, 23), (28, 55), (60, 71)]),
                    (246, 247, [(10, 23), (28, 55), (60, 73)]), (248, 249, [(12, 21), (32, 51), (62, 71)]),
                    (250, 251, [(8, 25), (32, 51), (58, 75)]), (252, 253, [(8, 25), (36, 47), (58, 75)]),
                    (254, 255, [(10, 23), (36, 47), (60, 73)]),
                ],
            }
        else:
            train_join = {
                "gap": None,
                "ends": (_row_z(246), _row_z(12)),
                "shoulders": [(12, 76), (24, 80), (228, 80), (244, 76)],
                "rows": [
                    (0, 1, [(38, 45)]), (2, 3, [(34, 47)]), (4, 5, [(34, 49)]),
                    (6, 7, [(10, 23), (34, 39), (44, 49), (60, 73)]),
                    (8, 9, [(8, 25), (34, 49), (58, 75)]), (10, 11, [(8, 25), (28, 55), (58, 75)]),
                    (246, 247, [(8, 25), (32, 51), (58, 75)]), (248, 249, [(10, 23), (32, 51), (60, 73)]),
                    (250, 251, [(12, 21), (32, 51), (62, 71)]), (252, 255, [(36, 47)]),
                ],
            }
    flatbed = kind == "train" and style == "flatbed"
    if flatbed:
        # Turn 643: the Train FB's sprite is an open flat wagon — a low deck between two buffer beams, the side sills
        # and the deck's beams standing on it — and it was built as a box car (the same tall one-box as the Box Car).
        # Its body is the deck itself now: the height clamps to the floor (0.28), a slab just over the bogie wheels.
        params["height"] = 0.40
    if kind == "buggy":
        car_height = clamp(passenger_car_height(width, params["height"]), 0.20, 0.42)
    else:
        car_height = clamp(params["height"] * width * 1.05, 0.28, 0.82)
    sill = base + (car_height - base) * prof.get("sill", 0.0)
    belt = base + (car_height - base) * params["belt"]
    win_top = base + (car_height - base) * params["win_top"]

    BODY.window_top = win_top
    # The door panels hang from the belt line up to the roof (add_doors): a one-box body never recorded it, so vans
    # and buses had no doors at all in the model.
    BODY.belt_line = belt

    barrel = kind not in ("buggy",)
    # The window span along the body: the table's own window offsets clamped inside the silhouette.
    win_z0 = max(stations_z[0] + length * 0.04, min(z_front_window, z_rear_window))
    win_z1 = min(stations_z[-1] - length * 0.04, max(z_front_window, z_rear_window))
    if win_z1 - win_z0 < length * 0.12:
        win_z0, win_z1 = stations_z[0] + length * 0.10, stations_z[-1] - length * 0.10
    window_mode = params["window"]

    # The cab of a one-box body: the art's roof band covers the cargo roof (for a van it starts a third of the way
    # in), so it cannot say where the windscreen is. The kind's own cab does: the roof begins a short way in and the
    # windscreen is the slope between, steep for a bus, longer for a van. A bonneted van (the Medicar) has its
    # windscreen where the game's car table puts the front window instead, with the bonnet in front of it.
    cab_rake = prof.get("rake", {"van": 0.17, "wreck": 0.15, "apc": 0.13, "buggy": 0.20, "bus": 0.07}.get(kind, 0.0))
    bonnet = prof.get("bonnet", 0.0)
    bonnet_top = base + (car_height - base) * prof.get("bonnet_top", params["belt"])
    cowl_top = bonnet_top if bonnet > 0.0 else base + (car_height - base) * 0.44
    if kind in ("van", "bus") and style != "medicar" and window_mode != "none":
        # Turn 787: a van is a bonneted delivery van (the Opel Blitz the user showed). The sprite draws the front
        # panel ahead of the windscreen band — bumper, grille, bonnet — and the band itself is the screen: its first
        # row is where the bonnet ends and the cab's rake starts, the roof band's first row is where the rake ends.
        # Held inside the range a van's nose can occupy: the hot dog dummies' and the wreck's table-placed bands
        # sit too far back (0.26..0.34 of the art's length) to be a nose.
        _glass = spec.get("glass") or {}
        _ws_rows = _glass.get("windscreen") or []
        _roof_rows = _glass.get("roof") or []
        if len(_ws_rows) == 2 and len(_roof_rows) == 2:
            if kind == "bus":
                # Turn 945: a bus's band is the game's table rows too, and the guessed 0.07 rake sat in front of
                # them: the Bus's band is rows 13..25 of 256 (5.1 %..9.8 %) with the roof at row 26 (10.2 %), the
                # Karma Bus's 30..38 of 200 (15 %..19 %) with the roof at row 39 (19.5 %) — so its short nose is
                # the rows ahead of the band and the rake is the band itself.
                bonnet = clamp(_ws_rows[0] / float(max(1, art_h)), 0.03, 0.20)
                cab_rake = clamp(_roof_rows[0] / float(max(1, art_h)), bonnet + 0.03, 0.30)
            else:
                bonnet = clamp(_ws_rows[0] / float(max(1, art_h)), 0.11, 0.22)
                cab_rake = clamp(_roof_rows[0] / float(max(1, art_h)), bonnet + 0.04, 0.28)
            cowl_top = bonnet_top
    # A bonneted van carries the 1950s nose of add_van_nose and hangs its mirrors behind the screen (see below).
    van_bonnet = kind == "van" and bonnet > 0.0
    # The back of a van is a door, not a window: the rear glass is only put on when the art measured one (or a bus,
    # which has a rear window the top-down art cannot show).
    rear_glass = bool((spec.get("glass") or {}).get("rear_window_measured")) or kind == "bus"
    rear_rake = prof.get("rear_rake", cab_rake * 0.75 if rear_glass else 0.0)
    tail_rake = rear_rake if (cab_rake > 0.0 and rear_glass) else 0.0
    tail_top = base + (car_height - base) * 0.62
    # The side windows as spans along the body: `full` is a row of windows with a painted post between them (the
    # bus and the train), `slit` is the APC's one armoured slit, `cab` is the cab's door window and a rear quarter.
    def flank_doors(side):
        """The flank door spans of one side, as (z0, z1) along the body."""
        return sorted((span["z0"], span["z1"]) for span in DOORS
                      if span.get("side") and span["side"] * side > 0.0 and not span.get("rear"))

    def gaps_between_doors(side, lo, hi):
        """The stretches of one flank that no door takes: from `lo` to `hi` of the length (as z) with every doorway
        of that side cut out."""
        z_lo = -length * 0.5 + lo * length
        z_hi = -length * 0.5 + hi * length
        out = []
        cursor = z_lo
        for z0, z1 in flank_doors(side):
            if z1 <= cursor or z0 >= z_hi:
                continue
            if z0 > cursor:
                out.append((cursor, min(z0, z_hi)))
            cursor = max(cursor, z1)
        if cursor < z_hi:
            out.append((cursor, z_hi))
        return out

    def split_windows(gaps, widest):
        """Each gap filled with windows no wider than `widest`, a painted post between them. A window guessed from
        the length alone ran into the doorways and the door's own span cut it into fragments: the bus showed five
        unequal patches instead of its row of windows."""
        out = []
        for z0, z1 in gaps:
            gap = z1 - z0
            if gap < length * 0.08:
                continue
            count = max(1, int(round(gap / (length * widest))))
            post = length * 0.022 if count > 1 else 0.0
            step = (gap - post * (count - 1)) / count
            for k in range(count):
                a = z0 + k * (step + post)
                out.append(((a + length * 0.5) / length, (a + step + length * 0.5) / length))
        return out

    if window_mode == "full":
        widest = 0.88 / (5 if kind == "bus" else 4)
        panes_side = {side: split_windows(gaps_between_doors(side, 0.06, 0.94), widest) for side in (1.0, -1.0)}
    elif window_mode == "slit":
        panes_side = {side: [(0.25, 0.75)] for side in (1.0, -1.0)}
    elif window_mode == "cab":
        # The cab's side window is where the art's doorway is: the game's door table (or the measured doorway) says
        # where the flank doors sit, and a pane guessed from the rake landed a hair off the door's leading edge — the
        # strip between the two was painted glass and read as a sliver beside the door. The doors carry their own
        # glass, so their spans are the panes.
        panes_side = {}
        for side in (1.0, -1.0):
            spans = flank_doors(side)
            if spans:
                panes_side[side] = sorted(((z0 + length * 0.5) / length, (z1 + length * 0.5) / length)
                                          for z0, z1 in spans)
            else:
                # No door on this flank: no window either. The invented pane across the cab of a door-less body
                # (the wrecked van) read as an extra window (turn 419).
                panes_side[side] = []
            # No rear quarter pane: a van's flank behind the last door has no door to carry glass, and the
            # invented pane read as a second window over the cargo body (turn 419). A van whose back is a pair of
            # doors keeps its rear window in those doors (rear_door_cap).
    else:
        panes_side = {side: [] for side in (1.0, -1.0)}
    if style == "medicar":
        # The coach's long greenhouse (the user: "więcej szyb po bokach"): two fixed panes behind the cab door on
        # each flank with a painted post between them, so the side glazing runs back along the whole body.
        panes_side = {side: sorted(panes_side[side] + [(0.555, 0.725), (0.760, 0.930)]) for side in (1.0, -1.0)}
    panes_t = sorted(set(panes_side[1.0]) | set(panes_side[-1.0]))

    def window_span(z, side=0.0):
        """The span along the car of the side window z falls in, or None: the same bands is_window accepts, returned
        as (z0, z1) so a pane can be framed and its corners rounded inside its own span. `side` is the flank the face
        is on (±1); 0 asks about either."""
        t = (z + length * 0.5) / length
        lists = [panes_side[side]] if side in panes_side else [panes_side[1.0], panes_side[-1.0]]
        for panes in lists:
            for t0, t1 in panes:
                if t0 <= t <= t1:
                    return (-length * 0.5 + t0 * length, -length * 0.5 + t1 * length)
        return None

    def is_window(z, side=0.0):
        return window_span(z, side) is not None
    # With a sill level the flank carries three bands: rocker (below the sill), body (sill..belt), glass (belt..win_top).
    has_sill = "sill" in prof and prof["sill"] > 0.0
    # The window band is framed: a strip of body under the roof edge and a strip above the belt, so the side glass is
    # a window let into the flank instead of a hole cut from the sill to the roof. The loft gets a level at each
    # frame strip, which is what makes the frame paintable at all.
    frame_top = max(0.010, (win_top - belt) * 0.26)
    frame_sill = max(0.008, (win_top - belt) * 0.16)
    band_lo = belt + frame_sill
    band_hi = win_top - frame_top
    # Three rows across the window band instead of one: a pane has to have rows in it before its corners can be
    # rounded (a single row spans the whole band, so its "rounded corner" is the whole face).
    # Five rows across the band: the corners of a pane round over a share of its height, and with three rows the
    # nearest row already covered the whole corner, so every side window came out with square corners.
    band_m1 = lerp(band_lo, band_hi, 0.20)
    band_m2 = lerp(band_lo, band_hi, 0.40)
    band_m3 = lerp(band_lo, band_hi, 0.60)
    band_m4 = lerp(band_lo, band_hi, 0.80)
    # A one-box body's glass is its own panels too (the same `add_side_glass_panel`/`add_screen_glass_panel` a saloon
    # uses), so the loft no longer needs the band's extra rows or the stations that cut a pane's outline out of it.
    glass_panels = window_mode != "none"
    glass_band = 2 if has_sill else 1
    glass_band_hi = glass_band if glass_panels else glass_band + 4

    def in_glass_band(band):
        return glass_band <= band <= glass_band_hi
    ws_half_frac, ws_corner_f, ws_corner_r, ws_half_f, ws_half_r = glass_band_params(spec.get("glass"),
                                                                                    "windscreen_band")
    rw_half_frac, rw_corner_f, rw_corner_r, rw_half_f, rw_half_r = glass_band_params(spec.get("glass"), "rear_band")
    # A van's and a bus's screen stands nearly upright at the nose, so a top-down sprite barely shows it and the
    # measurement has no band to read (spritescan returns 0 for a band placed from the game's table). Left at 0 the
    # screen was painted across the whole rake from flank to flank - one glass sheet edge to edge, with square
    # corners. The fallback keeps a pillar each side (about 85 % of the roof's width) and rounds the corners.
    if ws_half_frac <= 0.0 and window_mode != "none" and cab_rake > 0.0:
        # A van's screen is a modest window between thick pillars: the sprite draws its glass about two thirds of
        # the body's half width (0.82 · 0.90 stretched it from pillar to pillar), with rounder corners.
        if kind == "van":
            ws_half_frac, ws_corner_f, ws_corner_r = 0.74, 0.30, 0.26
        else:
            ws_half_frac, ws_corner_f, ws_corner_r = 0.82, 0.28, 0.22
    if rw_half_frac <= 0.0 and rear_glass and tail_rake > 0.0:
        rw_half_frac, rw_corner_f, rw_corner_r = 0.82, 0.24, 0.26

    def body_half_at(z):
        return max(0.02, half_width_at(z) * TUB_NARROW)

    # The screens' spans along the rake: a painted strip at the cowl and under the roof's brow, the glass between.
    # Measured from the cowl, not the nose: a bonneted van's rake starts behind its bonnet (the Medicar's bonnet
    # reaches 0.31 and its rake 0.35, so `cab_rake * 0.74` fell in front of the cowl and the screen inverted).
    ws_t0 = lerp(bonnet, cab_rake, 0.10)
    # The screen runs up the rake and stops where the built surface itself turns into the roof's front lip: `body_top`
    # eases to the roof, so the loft's last chords over the rake are nearly flat (003's top rows n.y 1.00, 067 / 085
    # 0.88) — a pane run to `cab_rake` (turn 958) sat on the roof there. `ws_t1` is set from the loft's own rings
    # once they exist (below, at `stations`): the first chord whose rise per metre drops under WS_ROOF_SLOPE.
    ws_t1 = cab_rake
    # Turn 945: where the sprite measured the pane's own rows (`windscreen_band.glass_rows`), the glass spans
    # those rows of the rake instead of the fixed strip: the Bus draws its glass the whole band (rows 13..25 of
    # a rake 13..26), the Karma Bus only its lower half (34..38 of 30..39), the Ice-Cream Van's pane stops at
    # row 33 of a rake ending at 36. The rows are boundary counts, so the pane runs rows[0]..rows[1]+1.
    _ws_band = (spec.get("glass") or {}).get("windscreen_band") or {}
    _pane_rows = _ws_band.get("glass_rows")
    if ws_half_frac > 0.0 and cab_rake > bonnet and _pane_rows and len(_pane_rows) == 2 \
            and float(_pane_rows[1]) > float(_pane_rows[0]):
        _lo_row, _hi_row = bonnet * art_h, cab_rake * art_h
        if _hi_row - _lo_row > 1.0 and _lo_row - 0.75 <= float(_pane_rows[0]) \
                and float(_pane_rows[1]) + 1.0 <= _hi_row + 0.75:
            _f0 = clamp((float(_pane_rows[0]) - _lo_row) / (_hi_row - _lo_row), 0.0, 0.80)
            _f1 = clamp((float(_pane_rows[1]) + 1.0 - _lo_row) / (_hi_row - _lo_row), _f0 + 0.10, 1.0)
            ws_t0, ws_t1 = lerp(bonnet, cab_rake, _f0), lerp(bonnet, cab_rake, _f1)
    rw_t0 = 1.0 - tail_rake * 0.80
    rw_t1 = 1.0 - 0.08

    def pane_frame(z0, z1):
        """The painted frame a side pane keeps at its ends and the radius its corners round over. Both scale with the
        pane: a fixed margin ate most of a short bus window, and the old radius (over half the band's height) cut the
        top and bottom rows away so the pane came out as three uneven patches."""
        span_z = max(1e-4, z1 - z0)
        margin = min(max(0.012, length * 0.030), span_z * 0.22)
        radius = min(max(0.012, (band_hi - band_lo) * 0.42), span_z * 0.30)
        return margin, radius

    def window_frame(z0, z1):
        """The painted frame a side pane keeps at its ends and the radius its corners round over. A van's side window
        is a modest pane in the door rather than a glazed door: a wider painted frame all round."""
        side_share = 0.30 if kind == "van" else 0.20
        # A corner rounds over a modest share of the pane's height: a radius near half of it turns the window into a
        # capsule with a tab at each end instead of a rectangle with soft corners.
        up_share = 0.11 if kind == "van" else 0.10
        return (min(max(0.010, length * 0.022), (z1 - z0) * side_share),
                min(max(0.010, (band_hi - band_lo) * up_share), (z1 - z0) * 0.12))

    def window_frame_ok(z, y, z0, z1, y0, y1):
        return panel_window_ok(z, y, z0, z1, y0, y1, *window_frame(z0, z1))

    def body_material(z, y, n, band, x=0.0):
        t = (z + length * 0.5) / length
        span = door_at(n.x, z) if abs(n.x) > 0.38 else None
        if has_sill and y <= sill + 1e-4 and band < 0:
            return TRIM
        if span is not None and y >= base + 0.02:
            # A door carries its own window: the glass band inside the door's span is the door's glass, so the window
            # swings out with the door instead of staying on the body beside it. It keeps a painted frame all round
            # (`window_frame_ok`: a margin at both ends of the door and rounded corners) instead of touching the
            # door's own edges.
            if not glass_panels and in_glass_band(band) and abs(n.x) > 0.55 and \
                    window_frame_ok(z, y, span["z0"], span["z1"], band_lo, band_hi):
                return DOOR_GLASS_FIRST + span["index"]
            # The whole door, sill to the window band's top: with the panes as their own sheets (`glass_panels`)
            # the band above the belt stayed body paint, so the pane hung over paint that then stood behind it in
            # the opening (turn 930; the three-box fix of turn 904, the cab-box one of this turn).
            if y <= belt + 1e-3 or (glass_panels and y <= win_top + 1e-3):
                return DOOR_FIRST + span["index"]
        # The flank band is glass only where the wall faces sideways: the faces turning into the corner belong to
        # the windscreen (or the rear glass) rule below, and painting them from here left a ragged, torn edge
        # where the side window met the screen.
        # The side window is the strip of wall between the two frame levels on the faces that face sideways; the faces
        # turning into the nose corner or over the rounded top would make a torn pane. It is not clipped against the
        # cab's rake from here: the loft's own top row is the rake, so the pane ends where the roof starts.
        # The side window is framed inside its own span (a margin at both ends, corners rounded) and sits between the
        # two frame levels: a van's and a bus's pane used to be a rectangle touching the pillars and the roof rail.
        if (not glass_panels and in_glass_band(band) and span is None
                and is_window(z, 1.0 if n.x > 0.0 else -1.0) and abs(n.x) > 0.55 and band_lo < y < band_hi):
            zs = window_span(z, 1.0 if n.x > 0.0 else -1.0)
            if zs is not None:
                margin, radius = pane_frame(zs[0], zs[1])
                if not panel_window_ok(z, y, zs[0], zs[1], band_lo, band_hi, margin, radius):
                    return PAINT
            return GLASS
        # The windscreen and the rear glass are the raked top stretches at the two ends of the cab (the flat part of
        # the top only: the rounded shoulders beside them stay body colour). On a bonneted van the windscreen is only
        # the rake behind the bonnet — the deck in front of it is painted body colour, bonnet trim and all.
        # The screen is narrower than the roof (`abs(n.x) < 0.30` leaves a painted pillar each side and rounds the
        # screen's top corners) and stops at 86 % of the rake instead of running over the roof's brow: a bus and a van
        # used to wear one wide glass sheet from sill to roof, corner to corner.
        if not glass_panels and n.y > 0.45 and cab_rake > 0.0:
            # The screen covers the middle of the rake, not all of it: a painted strip at the cowl and under the roof's
            # brow (the glass used to run from the bonnet line right up to the roof). Its measured plan is a rounded
            # rectangle — narrower than the roof, corners rounded the way the sprite draws them, and nine tenths of
            # the width the sprite shows, which leaves the pillars standing on a van a little wider.
            if abs(n.x) < 0.30 and ws_t0 <= t <= ws_t1:
                if ws_half_frac > 0.0:
                    span = max(1e-4, ws_t1 - ws_t0)
                    half_x = band_half_at(ws_half_frac, ws_half_f, ws_half_r,
                                          (t - ws_t0) / span) * 0.90 * body_half_at(z)
                    edge_f = (t - ws_t0) * length
                    edge_r = (ws_t1 - t) * length
                    allow = half_x
                    if ws_corner_f > 0.001:
                        allow = min(allow, glass_round_allow(half_x, min(ws_corner_f * span * length, half_x * 0.60),
                                                             edge_f, span * length))
                    if ws_corner_r > 0.001:
                        allow = min(allow, glass_round_allow(half_x, min(ws_corner_r * span * length, half_x * 0.60),
                                                             edge_r, span * length))
                    if abs(x) > allow:
                        return PAINT
                return GLASS
            if abs(n.x) < 0.30 and tail_rake > 0.0 and rw_t0 <= t <= rw_t1:
                if rw_half_frac > 0.0:
                    span = max(1e-4, rw_t1 - rw_t0)
                    half_x = band_half_at(rw_half_frac, rw_half_f, rw_half_r,
                                          (t - rw_t0) / span) * 0.90 * body_half_at(z)
                    edge_f = (t - rw_t0) * length
                    edge_r = (rw_t1 - t) * length
                    allow = half_x
                    if rw_corner_f > 0.001:
                        allow = min(allow, glass_round_allow(half_x, min(rw_corner_f * span * length, half_x * 0.60),
                                                             edge_f, span * length))
                    if rw_corner_r > 0.001:
                        allow = min(allow, glass_round_allow(half_x, min(rw_corner_r * span * length, half_x * 0.60),
                                                             edge_r, span * length))
                    if abs(x) > allow:
                        return PAINT
                return GLASS
        return PAINT

    def body_top(z):
        t = (z + length * 0.5) / length
        if bonnet > 0.0 and t < bonnet:
            # The bonnet deck: flat between the nose and the cowl, at the belt line, its nose a touch lower so the
            # front reads as a bonnet and not as a shelf.
            f = clamp(t / (bonnet * 0.22), 0.0, 1.0)
            return lerp(bonnet_top - (car_height - base) * 0.05, bonnet_top, f * f * (3.0 - 2.0 * f))
        if cab_rake > 0.0 and t < cab_rake:
            f = clamp((t - bonnet) / max(1e-4, cab_rake - bonnet), 0.0, 1.0)
            return lerp(cowl_top, car_height, f * f * (3.0 - 2.0 * f))
        if tail_rake > 0.0 and t > 1.0 - tail_rake:
            f = (1.0 - t) / tail_rake
            return lerp(tail_top, car_height, f * f * (3.0 - 2.0 * f))
        if style == "medicar" and t > 0.70:
            # The coach's roofline sweeps down over its back third (the user: "bardziej smukły tył"), on top of the
            # small tuck every van's tail takes at the very end.
            f = clamp((t - 0.70) / 0.30, 0.0, 1.0)
            drop = 0.10 * f * f * (3.0 - 2.0 * f)
            if t > 0.955:
                f2 = clamp((t - 0.955) / 0.045, 0.0, 1.0)
                drop += 0.055 * f2 * f2 * (3.0 - 2.0 * f2)
            return car_height - (car_height - base) * drop
        # The roof drops a little over the very tail of a van (the rear doors' top edge), so the silhouette is not
        # a perfect brick at the back either.
        if kind in ("van", "wreck") and t > 0.955:
            f = clamp((t - 0.955) / 0.045, 0.0, 1.0)
            return lerp(car_height, car_height - (car_height - base) * 0.055, f * f * (3.0 - 2.0 * f))
        return car_height

    def rear_taper(z):
        """The ends of a boxy body are tucked in a little: the measured top-down outline is rounded at the corners
        while a constant-width loft read as a brick, its plan corners sticking out past the art. Both ends narrow
        over the last few percent of the length (a van's tail a touch more than its nose)."""
        if kind not in ("van", "wreck", "bus", "train"):
            return 1.0
        t = (z - stations_z[0]) / max(1e-4, stations_z[-1] - stations_z[0])
        nose = clamp(1.0 - t / REAR_TAPER_SPAN_NOSE, 0.0, 1.0)
        tail = clamp((t - (1.0 - REAR_TAPER_SPAN_TAIL)) / REAR_TAPER_SPAN_TAIL, 0.0, 1.0)
        nose = nose * nose * (3.0 - 2.0 * nose)
        tail = tail * tail * (3.0 - 2.0 * tail)
        tuck = 1.0 - max(REAR_TAPER_NOSE * nose, REAR_TAPER_TAIL * tail)
        if style == "medicar":
            # A long boat-tail (the user: "bardziej smukły tył"): the coach's body draws in over its back third on
            # top of the corner tuck every box body gets — 14 % narrower at the tail than at the waist.
            sweep = clamp((t - 0.62) / 0.38, 0.0, 1.0)
            sweep = sweep * sweep * (3.0 - 2.0 * sweep)
            tuck *= 1.0 - 0.10 * sweep
        return tuck

    wheel_scale = 1.0 if kind in ("train", "van", "bus", "apc", "wreck") else 1.20 if kind == "buggy" else 1.0
    wheel_radius = car_wheel_radius(wheel_scale)
    arch_radius = wheel_radius * ARCH_RADIUS
    # Trains included: their carriages used to be built with no arch at all, so the body slab ran through the
    # wheel sets at both ends. A flat wagon's deck lies over its bogie wheels (like the Transporter's deck, turn 544),
    # so it has no opening at all and its underside is the wheel's own top (turn 643).
    arches = [] if flatbed else [(z_front_wheel, wheel_radius, arch_radius), (z_rear_wheel, wheel_radius, arch_radius)]
    BODY.arch_circles[:] = arches
    body_bottom = base + wheel_radius * 1.52 if flatbed else base
    if flatbed:
        # The flat wagon's deck is the sprite's own outline and nothing else: the 3-point average that smooths a
        # flank smears the coupler's narrow station (0.045) into the deck's first one (0.24 -> 0.18) and the
        # corner taper then took another tenth off the end, so the deck's ends sat 5-7 px inside the art's own
        # outline (turn 643). The end stations keep their measured widths and the deck ends square, like the planks
        # and beams the art draws there.
        _deck_w = list(smoothed)
        for _i in (0, 1, 2, stations_count - 3, stations_count - 2, stations_count - 1):
            _deck_w[_i] = half_widths[_i]

        def half_at_deck(z):
            if z <= stations_z[0]:
                return _deck_w[0]
            if z >= stations_z[-1]:
                return _deck_w[-1]
            _t = (z - stations_z[0]) / (stations_z[-1] - stations_z[0]) * (stations_count - 1)
            _i = int(_t)
            return lerp(_deck_w[_i], _deck_w[min(stations_count - 1, _i + 1)], _t - _i)
    else:
        half_at_deck = half_width_at
    # Turn 821 (the user): the Medicar's bonnet and front wings are modelled in the body's own section. The sprite
    # (64 x 190 art) draws the cream bonnet as a strip down the middle (columns 12..51, 0.60 of the full width) with
    # the red wing tops either side, so over the bonnet's rows the box's top carries a wing each side of the narrow
    # bonnet lid (`wing_top_section`) — the front arch, the flank and the plan stay as they were.
    medicar_wings = style == "medicar"
    wing_x = 0.60
    wing_crest = max(0.024, (car_height - base) * 0.090)
    wing_z0 = stations_z[0] + length * 0.010
    wing_z1 = (-length * 0.5 + max(0.05, bonnet) * length) - length * 0.014

    def wing_k(z):
        # Full strength from the nose back (turn 831, as on the Cop Car): only the cowl end blends back into the box.
        if not medicar_wings or z >= wing_z1:
            return 0.0
        t = clamp((z - wing_z0) / max(1e-5, wing_z1 - wing_z0), 0.0, 1.0)
        k = min(1.0, (1.0 - t) / MEDICAR_WING_FADE)
        return k * k * (3.0 - 2.0 * k)

    def wing_x_at(z):
        t = clamp((z - wing_z0) / max(1e-5, wing_z1 - wing_z0), 0.0, 1.0)
        return lerp(0.42, 0.62, t ** 0.85)

    def wing_crest_at(z):
        span = (wing_z1 - z_front_wheel) if z > z_front_wheel else (z_front_wheel - wing_z0)
        peak = max(0.0, math.cos(clamp((z - z_front_wheel) / max(1e-4, span), -1.0, 1.0) * math.pi * 0.5)) ** 0.55
        return wing_crest * (0.50 + 0.50 * peak)

    if medicar_wings:
        BODY.wing_zone = (wing_z0, wing_z1, wing_x_at)

    stations = [(z, max(0.02, half_at_deck(z) * TUB_NARROW * (1.0 if flatbed else rear_taper(z))),
                 body_bottom, body_top(z))
                for z in dense_z(top_of=body_top, reach_scale=wheel_scale)]
    door_edges = [edge for span in DOORS if span.get("side") and not span.get("rear")
                  for edge in (span["z0"], span["z1"])]
    # The window band ends where is_window(z) turns over: a station line there keeps the glass edge straight instead
    # of letting the faces that straddle the boundary paint a ragged diagonal into the flank.
    window_edges = []
    for t0, t1 in (() if glass_panels else panes_t):
        # A station line at each end of the pane, at the inner edge of its frame and where its rounded corner begins:
        # the pane's outline is then a line of the mesh, so the faces inside it paint glass and the faces outside paint
        # body instead of whichever face boundary the stations happened to fall on (which left the bus windows as
        # uneven patches).
        margin, radius = pane_frame(-length * 0.5 + t0 * length, -length * 0.5 + t1 * length)
        margin_t, radius_t = margin / length, radius / length
        window_edges += [t0, t0 + margin_t, t0 + margin_t + radius_t, t1 - margin_t - radius_t, t1 - margin_t, t1]
    if window_mode == "cab":
        # The cab's rake ends at cab_rake: a station line there keeps the side window's top edge (which follows the
        # rake down towards the bonnet) from stepping across the whole pane.
        window_edges.append(cab_rake)
    if medicar_wings:
        # The wing unrolls ring by ring where it melts into the cowl: station rows over that stretch keep the folded
        # profile from springing open in one quad (`wing_fade_rows`).
        window_edges = [clamp(t, 0.0, 1.0) for t in window_edges
                        + [(z + length * 0.5) / length
                           for z in wing_fade_rows(stations, wing_z0, wing_z1, MEDICAR_WING_FADE)]]
    stations = with_stations(stations, door_edges + [-length * 0.5 + t * length for t in window_edges])
    if cab_rake > bonnet + 1e-4:
        # Where the screen's rake turns into the roof's lip, ring by ring: the pane ends at the ring before the first
        # flat chord of the loft's own top (`WS_ROOF_SLOPE`, rise per metre of z). The ring past `cab_rake` is the
        # roof itself, so the last chord of the rake is the one that turns over (003: slope 1.26 over the rake, then
        # 0.03; without it its pane still ran out onto the flat lid).
        _rake_a, _rake_b = -length * 0.5 + bonnet * length, -length * 0.5 + cab_rake * length
        _rake_rings = [st for st in stations if _rake_a - 1e-6 <= st[0] <= _rake_b + 1e-6]
        _roof_rings = [st for st in stations if st[0] > _rake_b + 1e-6]
        if _roof_rings:
            _rake_rings.append(_roof_rings[0])
        for _ra, _rb in zip(_rake_rings, _rake_rings[1:]):
            if (_rb[3] - _ra[3]) / max(1e-6, _rb[0] - _ra[0]) < WS_ROOF_SLOPE:
                ws_t1 = min(ws_t1, (_ra[0] + length * 0.5) / length)
                break
    if train_join is not None:
        # A station on each side of the gap and at each outer end, so the wagon shells end where the art's outline
        # ends (the join pattern's own last rows). The 3-point average the measured stations come from rounds the
        # shoulder of every join off, so the art's own half width (its right-hand edge column) is put back on the
        # shoulder rows.
        shoulders = train_join["shoulders"]
        _cuts = list(train_join["ends"]) + (list(train_join["gap"]) if train_join["gap"] else [])
        stations = with_stations(stations, _cuts
                                 + [length * 0.5 - (r / float(art_h)) * length for r, _c in shoulders])
        _shoulder_half = {round(length * 0.5 - (r / float(art_h)) * length, 6):
                          (c - art_w * 0.5) * cell_x for r, c in shoulders}
        stations = [(z, _shoulder_half.get(round(z, 6), hw), y0, y1) for z, hw, y0, y1 in stations]
    band_rows = () if glass_panels else (band_m1, band_m2, band_m3, band_m4)
    levels = (((sill, belt, band_lo) + band_rows + (band_hi, win_top)) if has_sill
              else ((belt, band_lo) + band_rows + (band_hi, win_top)))
    if flatbed:
        # A flat wagon has no window band and no sill line to paint: its deck is 6.5 cm tall, so the seven band levels
        # (each pushed 2 % of the height apart) stacked 1.3 mm rows into the slab and every facet between them was a
        # sliver (520 of them, turn 643). The deck's own outline and its sills carry its shading.
        levels = ()
    # Rear doors are the loft's own rear cap faces (rear_cap_material), not panels hung behind the body: opening them
    # leaves a real opening in the wall. The dark box inside is the cargo bay seen through that opening.
    have_rear_doors = rear_door_span() is not None
    lid_relief_at = lid_relief_sampler(spec, -length * 0.5, length * 0.5)

    box_sections = []

    def onebox_section_of(half, y_bottom, y_top, z, y_cut=None):
        """The box's own section, with the Medicar's front wings sculpted into the top over the bonnet."""
        radius = min(half * 0.45, (y_top - y_bottom) * 0.45)
        base = rounded_section(half, y_bottom, y_top, radius, params["top_scale"], arc=(tub_arc() if barrel else 6),
                               extra_levels=levels, barrel=barrel, crown=0.05, bulge=0.020,
                               lid_relief=lid_relief_at(z, half) if lid_relief_at else None, y_cut=y_cut)
        k = wing_k(z)
        if k <= 1e-6:
            return base
        return wing_top_section(base, half, y_bottom, y_top, params["top_scale"], k, wing_x_at(z), wing_crest_at(z),
                                crown=0.05)

    # A box body gets the same treatment, gentler: the roof and the bonnet crowned by a few percent of the height
    # and the flank swollen a couple of percent at mid height, so the paint catches a gradient along the panel.
    if flatbed:
        # The flat wagon's sprite draws its deck open: two slotted columns inside the deck (cols 32..33 / 54..55 of
        # its 88 x 256 art), two at the rim (cols 8..9 / 78..79, the gap between the side plank and the deck) and a
        # slot behind the rear buffer beam (rows 6..9, cols 42..45) — 396 art px the closed loft covered (turn 658).
        gap_art = [(6, 9, [(42, 45)]),
                   (70, 77, [(8, 9), (78, 79)]), (88, 95, [(8, 9), (78, 79)]),
                   (104, 105, [(32, 33), (54, 55)]), (106, 109, [(8, 9), (32, 33), (54, 55), (78, 79)]),
                   (110, 113, [(8, 9), (78, 79)]), (116, 123, [(32, 33), (54, 55)]),
                   (124, 127, [(8, 9), (32, 33), (54, 55), (78, 79)]), (128, 129, [(8, 9), (32, 33), (78, 79)]),
                   (130, 131, [(8, 9), (78, 79)]), (134, 141, [(32, 33), (54, 55)]),
                   (142, 147, [(8, 9), (32, 33), (54, 55), (78, 79)]), (148, 149, [(8, 9), (78, 79)]),
                   (154, 157, [(32, 33), (54, 55)]), (162, 169, [(8, 9), (78, 79)]),
                   (180, 187, [(8, 9), (78, 79)]), (200, 201, [(8, 9), (78, 79)])]
        deck_gaps = [(length * 0.5 - ((r1 + 1) / float(art_h)) * length,
                      length * 0.5 - (r0 / float(art_h)) * length,
                      [((c0 - art_w * 0.5) * cell_x, (c1 + 1 - art_w * 0.5) * cell_x) for c0, c1 in spans])
                     for r0, r1, spans in gap_art]
        # The deck is the art's own body rows — 14..243 of the 88 x 256 sprite, run by run, with the join pattern at
        # the two ends (rows 0..13 and 244..255: a narrow coupling in the middle, the buffer blocks at the sides and
        # the ground between them) built as boxes like the Box Car's and the locomotive's (turns 659, 660). The
        # slab used to run wall to wall over the join (turn 663).
        def _z_row(row):
            return length * 0.5 - (row / float(art_h)) * length

        deck_runs = [
            (14, 19, 32.0), (20, 25, 34.0), (26, 27, 38.0), (28, 29, 40.0), (30, 33, 42.0),
            (34, 47, 44.0), (48, 49, 42.0), (50, 59, 40.0), (60, 65, 44.0), (66, 69, 42.0),
            (70, 77, 42.0), (78, 83, 44.0), (84, 85, 42.0), (86, 87, 40.0), (88, 95, 40.0),
            (96, 97, 42.0), (98, 101, 44.0), (102, 103, 42.0), (104, 105, 42.0), (106, 109, 42.0),
            (110, 113, 42.0), (114, 115, 42.0), (116, 119, 44.0), (120, 121, 42.0), (122, 123, 40.0),
            (124, 127, 40.0), (128, 129, 40.0), (130, 131, 40.0), (132, 133, 42.0), (134, 139, 44.0),
            (140, 141, 42.0), (142, 147, 42.0), (148, 149, 42.0), (150, 153, 42.0), (154, 157, 44.0),
            (158, 159, 44.0), (160, 161, 40.0), (162, 169, 40.0), (170, 171, 40.0), (172, 173, 42.0),
            (174, 179, 44.0), (180, 187, 42.0), (188, 191, 42.0), (192, 197, 44.0), (198, 199, 42.0),
            (200, 201, 40.0), (202, 207, 40.0), (208, 211, 42.0), (212, 223, 44.0), (224, 225, 44.0),
            (226, 227, 42.0), (228, 231, 40.0), (232, 237, 34.0), (238, 243, 32.0),
        ]
        deck_top_y = body_top(0.0)
        # The slab's own ends are the deck's rows 14 and 243: without a station at each of them the slab's z list
        # ran out to the rear buffer-beam slot' s rows (6..9, a gap band it was given) and closed the art's join
        # pattern — the four buffer blocks and the ground between them — into one solid plate (turn 669).
        deck_st = sorted(([(_z_row(deck_runs[0][0]), max(0.02, deck_runs[0][2] * cell_x), body_bottom, deck_top_y)]
                          + [(_z_row(r1 + 1), max(0.02, px * cell_x), body_bottom, deck_top_y)
                             for r0, r1, px in deck_runs]
                          + [(_z_row(deck_runs[-1][1] + 1), max(0.02, deck_runs[-1][2] * cell_x),
                              body_bottom, deck_top_y)]),
                         key=lambda st: st[0])
        # A plank deck has square edges: the loft's barrel section narrowed to 0.84 of the half width at the
        # underside, which put the rim's own outline inside the sprite's outer slot (cols 8..9 at 0.77..0.82 of the
        # half), so the deck is the full measured outline from the underside to the top.
        pierced_slab([(st[0], st[1]) for st in deck_st], body_bottom, deck_top_y, deck_gaps, PAINT)
        flatbed_join = [
            (0, 1, [(40, 47)]), (2, 5, [(36, 51)]),
            (6, 7, [(14, 23), (36, 41), (46, 51), (64, 73)]),
            (8, 9, [(10, 27), (36, 41), (46, 51), (60, 77)]),
            (10, 11, [(10, 27), (34, 53), (60, 77)]), (12, 13, [(10, 27), (30, 57), (60, 77)]),
            (244, 245, [(10, 27), (30, 57), (60, 77)]), (246, 247, [(10, 27), (34, 53), (60, 77)]),
            (248, 249, [(12, 27), (34, 53), (60, 75)]), (250, 251, [(16, 23), (34, 53), (64, 73)]),
            (252, 255, [(38, 49)]),
        ]
        box_used = deck_st
        BODY.last_arch_cuts = []
    elif train_join is not None:
        # The shells run between the join bands and are capped there: the art draws the couplings and buffers in the
        # gaps. A two-wagon sprite (the Box Car) gets one shell per wagon; the locomotive one between its two ends.
        z_end_front, z_end_rear = train_join["ends"]
        if train_join["gap"] is None:
            spans = [(z_end_front, z_end_rear)]
        else:
            z_gap_front, z_gap_rear = train_join["gap"]
            spans = [(z_gap_rear, z_end_rear), (z_end_front, z_gap_front)]
        box_used = []
        for za, zb in spans:
            shell_st = [st for st in stations if za - 1e-9 <= st[0] <= zb + 1e-9]
            box_used = sorted((box_used or []) + (loft(shell_st, body_material, params["top_scale"], arches,
                                                       extra_levels=levels, barrel=barrel,
                                                       crown=0.05, bulge=0.020) or []), key=lambda r: r[0])
    else:
        # `onebox_section_of` is the box's own loft section in every case (wings or not): it is the default
        # `rounded_section` call with the P1 lid relief on top.
        box_used = loft(stations, body_material, params["top_scale"], arches, extra_levels=levels, barrel=barrel,
                        cap_rear=not have_rear_doors, crown=0.05, bulge=0.020,
                        section_of=onebox_section_of, sections_out=box_sections)

    box_sec_by_st = sections_by_station(box_used, box_sections)

    def box_section_of(station):
        half, y_bottom, y_top = station[1], station[2], station[3]
        hit = box_sec_by_st.get((round(float(station[0]), 9), round(float(y_bottom), 9)))
        if hit is not None:
            return hit
        if flatbed:
            # The flat wagon's deck is a square slab now (pierced_slab): its flank is the measured half width all the
            # way up, so the details placed on it (`flank(z, y)`) sit on the slab's own face (turn 658).
            return [((half, y_bottom), (1.0, 0.0), -1), ((half, y_top), (1.0, 0.0), -1),
                    ((-half, y_top), (-1.0, 0.0), -1), ((-half, y_bottom), (-1.0, 0.0), -1)]
        if medicar_wings:
            return onebox_section_of(half, y_bottom, y_top, station[0])
        radius = min(half * 0.45, (y_top - y_bottom) * 0.45)
        return rounded_section(half, y_bottom, y_top, radius, params["top_scale"], arc=8 if barrel else 6,
                               extra_levels=levels, barrel=barrel, crown=0.05, bulge=0.020,
                               lid_relief=lid_relief_at(station[0], half) if lid_relief_at else None)

    # The body's own rings, so every detail on the flank sits on the mesh: the old rounded_half_at re-sampled the
    # section without the crown and the bulge the loft builds it with (turn 406).
    box_sections = box_sections or [box_section_of(r) for r in (box_used or [])]

    if glass_panels:
        def screen_allow(z, t0, t1, half_frac, corner_f, corner_r, half_front=0.0, half_rear=0.0):
            t = (z + length * 0.5) / length
            span = max(1e-4, t1 - t0)
            half_x = band_half_at(half_frac, half_front, half_rear, (t - t0) / span) * 0.90 * body_half_at(z)
            allow = half_x
            if corner_f > 0.001:
                allow = min(allow, glass_round_allow(half_x, min(corner_f * span * length, half_x * 0.60),
                                                     (t - t0) * length, span * length))
            if corner_r > 0.001:
                allow = min(allow, glass_round_allow(half_x, min(corner_r * span * length, half_x * 0.60),
                                                     (t1 - t) * length, span * length))
            return allow

        for side in (1.0, -1.0):
            for t0, t1 in panes_side[side]:
                z0, z1 = -length * 0.5 + t0 * length, -length * 0.5 + t1 * length
                if z1 - z0 < length * 0.02:
                    continue
                # A pane that runs across a doorway is cut at the door's own edges: the piece over the door is the
                # door's glass and swings out with the panel, the rest stays on the body. Taking the pane's middle
                # alone left a pane straddling a doorway on the body, so the APC's slit hung over its door and
                # stayed behind when the door opened (turn 447).
                cuts = sorted(set([z0, z1] + [e for span in DOORS if span.get("side") and not span.get("rear")
                                              and span["side"] * side > 0.0 for e in (span["z0"], span["z1"])
                                              if z0 + 1e-4 < e < z1 - 1e-4]))
                for a, b in zip(cuts, cuts[1:]):
                    if b - a < length * 0.02:
                        continue
                    margin, radius = window_frame(a, b)
                    mid_z = (a + b) * 0.5
                    owner = None
                    for span in DOORS:
                        if span.get("side") and not span.get("rear") and span["side"] * side > 0.0 \
                                and span["z0"] - 1e-6 <= mid_z <= span["z1"] + 1e-6:
                            owner = span
                            break
                    add_side_glass_panel(box_used or stations, box_section_of, a, b, band_lo, band_hi, margin,
                                         radius, side, DOOR_GLASS_FIRST + owner["index"] if owner is not None else GLASS)
        if cab_rake > 0.0:
            # A split windscreen (the Bus's, the Karma Bus's, the SWAT van's) is two panes with the painted pillar
            # between them, not one sheet with a bar on it (turn 527).
            ws_split = split_pillar_half(spec.get("glass")) \
                if (spec.get("glass") or {}).get("windscreen_split") else 0.0
            add_screen_glass_panel(box_used or stations, box_section_of, -length * 0.5 + ws_t0 * length,
                                   -length * 0.5 + ws_t1 * length,
                                   lambda z: screen_allow(z, ws_t0, ws_t1, ws_half_frac, ws_corner_f, ws_corner_r,
                                                          ws_half_f, ws_half_r),
                                   GLASS,
                                   screen_bow_warp(-length * 0.5 + ws_t0 * length, -length * 0.5 + ws_t1 * length),
                                   follow=True, split=ws_split)
        if tail_rake > 0.0:
            add_screen_glass_panel(box_used or stations, box_section_of, -length * 0.5 + rw_t0 * length,
                                   -length * 0.5 + rw_t1 * length,
                                   lambda z: screen_allow(z, rw_t0, rw_t1, rw_half_frac, rw_corner_f, rw_corner_r,
                                                          rw_half_f, rw_half_r),
                                   GLASS)
        if kind == "bus" and window_mode != "none":
            # The bus's rear window: a flat rounded pane on the tail cap between the belt and the window top. The
            # tail is a vertical wall a top-down sprite cannot show, and the raked rear-screen path above never
            # fires on the bus (its rear_rake 0.05 gives rw_t0 0.96 > rw_t1 0.92), so the Bus and the Karma Bus had
            # no rear glass at all. The guessed band is the fallback width set just above (0.82 of the tail's half
            # width) — the rule the user gave in turn 592: everything that is neither a train nor a box gets its
            # rear window even when the art cannot show one.
            z_r, hw_r, _yb_r, _yt_r = stations[-1]
            rw_y0 = lerp(belt, win_top, 0.10)
            rw_y1 = lerp(belt, win_top, 0.94)
            rw_half_x = rw_half_frac * 0.92 * hw_r
            rw_radius = min(rw_half_x * 0.30, (rw_y1 - rw_y0) * 0.30)
            add_flat_glass_pane(-rw_half_x, rw_half_x, rw_y0, rw_y1, z_r, rw_radius, GLASS, 1.0)
    if have_rear_doors:
        z_r, hw_r, yb_r, yt_r = stations[-1]
        rear_door_cap(z_r, hw_r, yb_r, yt_r, params["top_scale"], extra_levels=levels, barrel=barrel)
    # The rear of a one-box van reads as a door pair instead of a bare slab: a centre seam, two handles, a belt
    # trim strip and (where the doors are solid) the rear window. Thin pieces sitting a hair proud of the tail.
    if kind in ("van", "wreck") and window_mode != "none":
        z_r, hw_r, yb_r, yt_r = stations[-1]
        # The rear bumper bar's top edge, read with the same numbers add_simple_bumpers will use (it is created
        # after this block): the door seam ran down through the bar's D-section (car_bumper/car_trim, turn 434).
        _rb = (PART_INFO.get("bumpers") or {}).get("rear") or {}
        _rbh = max(0.03, (car_height - base) * 0.14)
        if _rb.get("height"):
            _rbh = clamp(_rb["height"] * length, 0.028, max(0.036, (car_height - base) * 0.24))
        bar_top_rear = base + (car_height - base) * 0.12 + _rbh * 0.5
        yb_r = max(yb_r, bar_top_rear + 0.003)
        handle_y = belt + (win_top - belt) * 0.05
        handle_h = max(0.012, (yt_r - yb_r) * 0.045)
        belt_h = max(0.010, (yt_r - yb_r) * 0.030)
        win_lo = belt + (win_top - belt) * 0.15
        win_hi = belt + (win_top - belt) * 0.95
        if not have_rear_doors:
            # The solid tail's rear window: its lower edge clears the belt bar, the handles and the door seam —
            # they ran through the pane (car_glass/car_trim on the vans, turn 434).
            win_lo = max(win_lo, belt + belt_h * 0.5 + 0.002, handle_y + handle_h * 0.5 + 0.002)
            seam_top = win_lo - 0.002
        else:
            seam_top = yb_r + (yt_r - yb_r) * 0.50 + max(0.02, (yt_r - yb_r) * 0.86) * 0.5
        seam_len = max(0.02, seam_top - yb_r)
        # Each piece stands on the tail plane (its back face at z_r + 0.0005) instead of straddling the cap: they
        # used to sit at z_r - 0.004 .. z_r - 0.002 with 10-12 mm thickness, half inside the body (paint/trim on
        # the tail, turn 408). The rear bumper already reaches 30 mm past z_r, so the model's bounds do not grow.
        # A measured tail lamp plate stands on the same plane at the same 10 mm depth: on a van whose measured
        # tail lamp straddles the centre line (the SWAT Van's bar) the plate covers the seam, so the seam stops
        # at the plate's edge instead of running through it (car_lamp_rear/car_trim, turn 466).
        seam_x = max(0.008, width * 0.022)
        seam_pieces = [(yb_r, seam_top)]
        _plate_h = max(0.030, max(0.022, width * 0.05) * 1.6)
        _plate_y = base + (car_height - base) * 0.30
        for rec in (PART_INFO.get("lamps") or []):
            if rec.get("front") or not measured_lamp_like(rec):
                continue
            _pxs = [float(v) for e in (rec.get("profile") or []) if len(e) >= 3 for v in (e[1], e[2])]
            if not _pxs or not (min(_pxs) * end_half_rear * 0.95 < seam_x * 0.5
                                and max(_pxs) * end_half_rear * 0.95 > -seam_x * 0.5):
                continue
            lo, hi = _plate_y - _plate_h * 0.5 - 0.002, _plate_y + _plate_h * 0.5 + 0.002
            cut = []
            for a, b in seam_pieces:
                if b <= lo or a >= hi:
                    cut.append((a, b))
                    continue
                if a < lo:
                    cut.append((a, lo))
                if b > hi:
                    cut.append((hi, b))
            seam_pieces = [(a, b) for a, b in cut if b - a > 0.003]
        # The seam, the handles and the belt strip cross one another on the tail (the seam runs through the belt
        # strip, the handles sit on it), and all three used to stand on the same planes — their faces z-fought at
        # every crossing (16 coplanar pairs a van, turn 884). Each piece takes its own 1 mm step off the tail
        # plane, the farthest face of each still inside the 14 mm the handles reach.
        for a, b in seam_pieces:
            box((0.0, (a + b) * 0.5, z_r + 0.0005 + 0.005), (seam_x, b - a, 0.010), TRIM)
        for side in (-1.0, 1.0):
            box((side * hw_r * 0.34, handle_y, z_r + 0.0025 + 0.006),
                (max(0.028, width * 0.11), handle_h, 0.012), TRIM)
        box((0.0, belt, z_r + 0.0015 + 0.005), (hw_r * 1.86, belt_h, 0.010), TRIM)
        if not have_rear_doors:
            box((0.0, (win_lo + win_hi) * 0.5, z_r + 0.0005 + 0.005),
                (hw_r * 1.12, max(0.04, win_hi - win_lo), 0.010), GLASS)
    def flank(z, y, outer=None):
        return loft_surface_half(box_used, box_sections, z, y,
                                 outer=_FLANK_OUTER if outer is None else outer)

    # The box before the arches lifted its bottoms (see the cab-box's flank_plain).
    box_plain_sections = [box_section_of(r) for r in stations]

    def flank_plain(z, y):
        return loft_surface_half(stations, box_plain_sections, z, y)

    def box_wall_top(z):
        return loft_wall_top(box_used, box_sections, params["top_scale"], z)

    def box_wall_bottom(z):
        return loft_bottom_at(box_used, z)

    BODY.wheel_flank = flank
    BODY.wheel_flank_plain = flank_plain
    BODY.wheel_radius_scale = wheel_scale

    if not flatbed:
        # A flat wagon's deck is a solid slab over the wheels: it has no floor opening for a pan to close (the pan
        # would hang 15 cm under the deck's underside and past the art's outline at the tapered ends, turn 643).
        # A box car's pan is cut at the waist too: a plate across it fills the gap the sprite draws between its two
        # wagons in the plan (turn 659).
        pan_cuts = None
        if train_join is not None and train_join["gap"] is not None:
            pan_cuts = [(az - ar - 0.022, az + ar + 0.022) for az, _ay, ar in arches] + [train_join["gap"]]
        add_floor_pan(max(smoothed) * TUB_NARROW, 0.84, 0.78, arches, flank=flank, arch_cuts=pan_cuts)
    side_spans = [span for span in DOORS if span.get("side") and not span.get("rear")]
    if side_spans:
        sz0 = min(span["z0"] for span in side_spans)
        sz1 = max(span["z1"] for span in side_spans)
        # The box's top is clamped to the body's own top line over the door span: at the full belt+win_top height it
        # stood out through the raked bonnet/roof and its side walls cut the paint (turn 408). One height for the
        # whole doorway (2 cm under its lowest station) left the top rows of the opening showing the lid's paint,
        # so the ceiling follows the lid itself, read at the shell's own width (turn 930).
        # Turn 989: the ceiling reaches the doorway's own top. A door face is picked by its mid height (`y <=
        # win_top`), so its top row runs on to the next section row above `win_top` — the doorway the audit samples
        # is that high, and a ceiling at `win_top - 0.004` left the top row see-through (Hot Dog Dummy 4 085: 6
        # cells). The cap is the first section row above `win_top` over the doorway's span.
        def _door_cap(z):
            ys_ = [q[1] for q in wall_polyline(box_used or (), box_section_of, z)] if box_used else []
            above = [q for q in ys_ if q > win_top + 1e-4]
            return min(above) if above else (win_top - 0.004)

        cab_cap = max(win_top - 0.004, max(_door_cap(lerp(sz0, sz1, k / 8.0)) for k in range(9)))
        cab_int_top = min(cab_cap, min(body_top(lerp(sz0, sz1, k / 6.0)) for k in range(7)) - 0.020)

        def _onebox_ceil(z):
            t = min(cab_cap, body_top(z) - 0.012)
            for _ in range(2):
                lid = loft_lid_y(box_used or (), box_sections, z, _onebox_shell_w(z, t))
                if lid is not None:
                    t = min(t, lid - 0.012)
            return max(base + 0.06, t)

        def _onebox_shell_w(z, y):
            w = loft_surface_half(box_used, box_sections, z, y) if box_used else half_width_at(z)
            return max(0.02, min(half_width_at(z) * TUB_NARROW * 0.84 * 0.97, w * 0.97))

        door_interior(sz0, sz1, max(0.02, max(half_width_at((sz0 + sz1) * 0.5), half_width_at(0.0)) *
                                     TUB_NARROW * 0.84),
                      base + (car_height - base) * 0.06, cab_int_top, top_at=_onebox_ceil,
                      half_at=lambda z: half_width_at(z) * TUB_NARROW * rear_taper(z),
                      width_at=(lambda z, y: loft_surface_half(box_used, box_sections, z, y)) if box_used else None,
                      # 2 mm over the body's own floor: at 1.8 mm the floor strip lay on the wheel arch's liner
                      # drum (three coplanar trim pairs on 026, turn 909).
                      bottom_at=lambda z: box_wall_bottom(z) + 0.002, breaks=[r[0] for r in (box_used or ())])
    rear_span = rear_door_span()
    if rear_span is not None:
        depth = max(0.05, length * 0.12)
        # The box's own back face sat at length/2 - 0.004, which is 0.5 mm behind the tail plane (the stations stop
        # a few millimetres short of length/2): the interior's end wall covered the tail and crossed the measured
        # rear lamps (car_lamp_rear/car_trim, turn 444). Stop it inside the door leaf.
        r_int_z = stations[-1][0] - 0.006
        # A shell that follows the tail's own taper: the box's constant half width (0.2043) stood out of the
        # flank where the body narrows to the tail (car_paint/car_trim, turn 444).
        _int_y0, _int_y1 = rear_span[0], rear_span[1]

        def _rear_int_half(z):
            ys_ = [_int_y0 + (_int_y1 - _int_y0) * k / 6.0 for k in range(7)]
            return max(0.02, min(flank(z, yy) for yy in ys_) * 0.97)

        door_interior(r_int_z - depth, r_int_z,
                      max(0.04, interior_half(smoothed[stations_count - 1] * TUB_NARROW * 0.83,
                                              r_int_z - depth, r_int_z)),
                      _int_y0, _int_y1, half_at=_rear_int_half)

    # Windscreen and rear glass: where the cab has no rake (a box car, a train) they are thin panes on the caps;
    # elsewhere the raked top of the loft carries them.
    if window_mode != "none" and cab_rake <= 0.0:
        glass_h = max(0.05, (win_top - belt) * 0.92)
        glass_y = (belt + win_top) * 0.5
        front_w = width * 0.74
        # The panes stand 0.5 mm in front of the end caps: centred 2 mm past the end, half of each box was inside
        # the body and its sides crossed the tapered nose/tail faces (car_glass/car_paint on the Train, turn 433).
        if (spec.get("glass") or {}).get("windscreen_split"):
            # The upright split screen (the Train Cab's): two panes either side of the painted pillar, not one sheet
            # with a bar on it — the nose cap stays visible between them (turn 527).
            split_r = split_pillar_half(spec.get("glass"))
            pane_w = max(0.02, front_w * 0.5 - split_r)
            for sx in (-1.0, 1.0):
                box((sx * (front_w * 0.5 - pane_w * 0.5), glass_y, -(length * 0.5 + 0.0035)),
                    (pane_w, glass_h, 0.006), GLASS)
        else:
            box((0.0, glass_y, -(length * 0.5 + 0.0035)), (front_w, glass_h, 0.006), GLASS)
        box((0.0, glass_y, (length * 0.5 + 0.0035)), (end_half_rear * 1.30, glass_h * 0.85, 0.006), GLASS)

    lamp_y = base + (car_height - base) * 0.30 if kind != "buggy" else base + (car_height - base) * 0.34
    if flatbed:
        # The flat wagon's lamps stand in the deck's own end face (the art draws them between the buffers): a third
        # of the way up the slab, not 30 % up a box that is no longer there (turn 643).
        lamp_y = body_bottom + (car_height - body_bottom) * 0.62
    # A one-box body's measured front lamps are laid flat at `lamp_y` (30 % of the body height) inside the box: the
    # box's top is above them at every row, so they were never seen — only their slabs cut the door interior's
    # end wall (car_lamp/car_trim on the Bus, turn 457). The nose's own lamp domes from the sprite's lamp pixels
    # (`lamp_px`) are the visible lamps there instead.
    if not flatbed:
        # A flat wagon draws no lamp on its join plane: its sprite's two amber blobs sit ~0.3 m in from each end,
        # on the deck itself (rows 31 and 220 of the 88 x 256 art), so the plate built from them on the end plane
        # hung in the gap between the coupling and the buffer blocks (28 art px past the sprite at each end by the
        # art's own row 0, which is the coupling alone, turn 669).
        add_lamps(lamp_y, rear_plate_z=stations[-1][0],
                  rear_plate_x_min=(width * 0.11 + 0.003) if kind == "train" else 0.0,
                  front_x_min=(width * 0.11 + 0.003) if kind == "train" else 0.0,
                  front_hook=(lambda: None) if van_bonnet else None)
    # The flat wagon's ends are its buffer beams (the deck itself) with buffers on them: a car's rubber bumper bar
    # 17 cm below the deck would be a second, lower nose hanging under the buffers (turn 643).
    # A box car's and a locomotive's ends are their coupling and buffers (the art's own join pattern, turns 659 and
    # 660): a bumper bar across the end plane stood over the gap the sprite draws between them.
    bumper_bars = {} if (flatbed or train_join is not None) else add_simple_bumpers(car_height, 0.12)

    if kind != "train":
        if arches:
            rocker_z0 = max(stations_z[0] + length * 0.04, z_front_wheel + arch_radius + 0.012)
            rocker_z1 = min(stations_z[-1] - length * 0.04, z_rear_wheel - arch_radius - 0.012)
            add_rocker_strip(flank, rocker_z0, rocker_z1, base + (car_height - base) * 0.045,
                             max(0.012, (car_height - base) * 0.035), bottom=box_wall_bottom,
                             zs=[r[0] for r in (box_used or ())])
            add_arch_lips(flank, arches, width, flank_plain=flank_plain)
        if style == "medicar":
            # The coachbuilt ambulance's chrome side trim (the user's reference sheet, turn 789): a slim chrome
            # strip along the flank below the belt, from the front wing to the tail, broken at the arches.
            add_rocker_strip(flank, stations_z[0] + length * 0.05, stations_z[-1] - length * 0.02,
                             base + (car_height - base) * 0.38, 0.014, material=CHROME, offset=0.0026,
                             steps=24, zs=[r[0] for r in (box_used or ())])
        door_flank = lambda z, y: max(flank(z, y), max(0.02, half_width_at(z) * TUB_NARROW))
        add_door_handles(door_flank, belt - (belt - base) * 0.16, door_offset=0.013)
        # The gap at each door's ends, on the body's own flank: a van or a bus carried handles with no line saying
        # where the door was, which read as a handle bolted to a plain panel.
        add_door_seams(flank, base + (belt - base) * 0.24, belt - (belt - base) * 0.04, offset=0.0012,
                       top=box_wall_top, bottom=box_wall_bottom)
        # The panel gaps at each door's ends, the wipers on the cab's rake and the mud flaps behind the rear arch:
        # the flat flank of a van or a bus carries none of the ornaments a saloon has, and these are what make one
        # read as a vehicle and not as a box.
        add_flank_details(door_flank, belt - (belt - base) * 0.30)
        if window_mode != "none" and cab_rake > 0.0:
            # The blades lie on the pane's own plan width (as on the saloons): a measured screen narrower than the
            # 0.5-the-body default (the Bank Van's 0.50, the Karma Bus's 0.63 — turn 889) left them out over the
            # pillars.
            _ws_fr = ws_half_frac if ws_half_frac > 0.0 else 0.82
            _ws_row = 0.18
            _ws_z = stations_z[0] + length * (ws_t0 + _ws_row * (ws_t1 - ws_t0))
            _wiper_half = min(width * 0.30,
                              band_half_at(_ws_fr, ws_half_f, ws_half_r, _ws_row) * 0.90 * body_half_at(_ws_z) * 1.25)
            add_wipers([(0.0, body_top(stations_z[0] + length * ws_t0), stations_z[0] + length * ws_t0),
                        (_wiper_half, body_top(stations_z[0] + length * ws_t1),
                         stations_z[0] + length * ws_t1)],
                       surface=lambda z, x: wall_y_at(wall_polyline(box_used, box_section_of, z), x))
        if arches and kind in ("van", "bus", "trailer", "wreck"):
            add_mud_flaps(flank, z_rear_wheel, wheel_radius, flank_plain=flank_plain)
        if kind in ("van", "bus") and style not in ("hotdog", "icecream"):
            roof_half_now = max(0.02, max(smoothed) * TUB_NARROW * params["top_scale"])
            add_aerial(stations_z[-1] - length * 0.10, body_top(stations_z[-1] - length * 0.10), roof_half_now * 0.55)
        # A bonneted van hangs its mirror on the cab's front corner, just behind the screen's base (the cab-over's
        # sat part way up the rake, and on a body whose bonnet came forward the rake is where the roof rises).
        add_mirrors(lambda z, y: mirror_base(flank, z, y),
                    stations_z[0] + length * (min(0.90, cab_rake + 0.015) if van_bonnet
                                               else max(0.065, cab_rake * 0.85 + 0.015)),
                    belt + (win_top - belt) * (0.20 if van_bonnet else 0.12))
        if kind != "wreck":
            add_side_markers(flank, base + (car_height - base) * 0.32, stations_z[0], stations_z[-1])
            if van_bonnet:
                # Turn 787: a bonneted van carries the nose the user asked for — a tall chrome-barred grille between
                # two round headlamps — instead of the flat dark slab a cab-over nose wore.
                _lamp_px = [e for e in (spec.get("lamp_px") or []) if e and e[0]]
                _nose_lamp_x = (sum(abs(float(e[1])) for e in _lamp_px) / (len(_lamp_px) * PIXELS_PER_CELL)
                                if _lamp_px else None)
                add_van_nose(flank, stations_z[0], body_top(stations_z[0]), bar_top(bumper_bars, -1.0),
                             lamp_x=_nose_lamp_x, twin_lamp=(style == "medicar"))
                add_plate(-length * 0.5, bumper_bars[-1.0][0], face=-1.0, standoff=0.019)
            else:
                add_front_grille(flank, stations_z[0], base + (car_height - base) * 0.24,
                                 clear_above=bar_top(bumper_bars, -1.0))
            # The plate stands in front of the rear door seam (10.5 mm proud of the tail): centred 9 mm past it,
            # the plate and the seam box ran through each other (car_lamp/car_trim on the vans, turn 434).
            add_plate(stations_z[-1], base + (car_height - base) * 0.24, face=1.0,
                      clear_above=bar_top(bumper_bars, 1.0),
                      standoff=0.008 if kind in ("van", "wreck") and window_mode != "none" else 0.0)
            add_exhaust(flank, stations_z[-1], side=1.0,
                        bumper=(bumper_bars.get(1.0) or (0.0, 0.0)) + (0.028 * 0.62,))
    roof_half_local = max(0.02, max(smoothed) * TUB_NARROW * params["top_scale"])
    if kind == "train":
        # Wheel sets and couplers instead of rubber tyres. The couplers stand above the bumpers' top edge: at the
        # old fixed height their stub cut the bumper bar (bumper/trim, turn 416).
        add_wheels(radius_scale=wheel_scale, with_liner=False, arch=arch_radius)
        cy_f = max(base + car_height * 0.22, bar_top(bumper_bars, -1.0) + 0.032)
        cy_r = max(base + car_height * 0.22, bar_top(bumper_bars, 1.0) + 0.032)
        if flatbed:
            # The coupling stands in the deck's own end face, between the buffer pads (turn 643).
            cy_f = cy_r = (body_bottom + car_height) * 0.5
        # The stubs start on the end planes: centred 3 cm out, the back centimetre of each box was inside the body
        # and cut the end cap (car_paint/car_trim on the Train, turn 433). The stub stands 55 mm out of the end
        # plane, inside the 60 mm a coupling is allowed past the painted shell (audit_car_models END_MARGIN; the
        # 80 mm stub put the model's bounds 81 mm past its paint on the four rail cars, turn 468).
        # A flat wagon's coupling is the art's own span of its join rows — 8 art px across the rear end, 12 across
        # the front of its 88 x 256 sprite — where the loco's and the box car's `width * 0.22` stub stood 6..11 px
        # past the width the wagon's own tail row draws (turn 669).
        stub_f, stub_r = ((12.0 * cell_x, 8.0 * cell_x) if flatbed else (width * 0.22, width * 0.22))
        box((0.0, cy_f, -(length * 0.5 + 0.028)), (stub_f, 0.06, 0.055), TRIM)
        box((0.0, cy_r, (length * 0.5 + 0.028)), (stub_r, 0.06, 0.055), TRIM)
        if train_join is not None:
            # The couplings and side buffers at the join bands (turns 659, 660): the art's own spans, rows and
            # columns of its 84 x 256 sprite — a narrow coupling in the middle and the side buffers, with the ground
            # between them. One PAINT box per span of every run of equal rows.
            def art_x(col):
                return (col - art_w * 0.5) * cell_x

            def art_z(row):
                return length * 0.5 - (row / float(art_h)) * length

            join_y0 = base + (car_height - base) * 0.12
            join_y1 = base + (car_height - base) * 0.42
            join_h = max(0.02, join_y1 - join_y0)
            join_y = (join_y0 + join_y1) * 0.5
            # Painted, not trim: this is the wagon's own silhouette (the shell only runs to the join's last row), and
            # the renderer paints the top faces from the sprite's plan anyway.
            for r0, r1, spans in train_join["rows"]:
                za, zb = art_z(r1 + 1), art_z(r0)
                for c0, c1 in spans:
                    box(((art_x(c0) + art_x(c1 + 1)) * 0.5, join_y, (za + zb) * 0.5),
                        (art_x(c1 + 1) - art_x(c0), join_h, zb - za), PAINT)
        if flatbed:
            # The flat wagon's deck (turn 643), placed from the sprite's own rows of its 88 x 256 art: the side sills
            # run rows 40..219 at the deck's outer edge (art cols 4..7 and 80..83 = 0.82..0.90 of the half width),
            # the two longitudinal beams of the deck well stand at cols 32..33 and 54..55 (±0.25 of the half), and
            # the two buffer pads sit on the end platforms at raw rows 5..30 (x ±0.58 of the half, `deck_half`):
            # their round heads are what the art draws bright white at both ends.
            deck = car_height
            deck_half = max(0.02, flank(0.0, deck - 0.004))
            sill_h = max(0.030, (car_height - body_bottom) * 0.62)
            # The sill stands on the art's outer strip (cols 2..7) and the beam just inside the inner slot's edge
            # (cols 34..36): the old centres (0.93 and 0.25 of the flank width, 0.13 wide) stood exactly over the
            # deck's slotted columns (cols 8..9 and 32..33) and closed the gaps the slab now has (turn 658).
            sill_w = 6.0 * cell_x
            sill_x = (art_w * 0.5 - 5.0) * cell_x
            beam_h = max(0.008, (car_height - body_bottom) * 0.18)
            beam_w = 2.0 * cell_x
            beam_x = (art_w * 0.5 - 35.0) * cell_x
            # The two wagons' join pattern at the deck's ends, as boxes in the slab's own thickness.
            join_y = (body_bottom + deck_top_y) * 0.5
            join_h = max(0.01, deck_top_y - body_bottom)
            for r0, r1, spans in flatbed_join:
                za, zb = length * 0.5 - ((r1 + 1) / float(art_h)) * length, length * 0.5 - (r0 / float(art_h)) * length
                for c0, c1 in spans:
                    box((((c0 - art_w * 0.5) * cell_x + (c1 + 1 - art_w * 0.5) * cell_x) * 0.5, join_y,
                         (za + zb) * 0.5),
                        ((c1 + 1 - c0) * cell_x, join_h, zb - za), PAINT)
            run_z0, run_z1 = stations_z[0] + length * 0.155, stations_z[-1] - length * 0.155
            for side in (-1.0, 1.0):
                box((side * sill_x, deck + 0.0006 + sill_h * 0.5, (run_z0 + run_z1) * 0.5),
                    (sill_w, sill_h, run_z1 - run_z0), PAINT)
                box((side * beam_x, deck + 0.0006 + beam_h * 0.5, (run_z0 + run_z1) * 0.5),
                    (beam_w, beam_h, run_z1 - run_z0), PAINT)
                for pad_z in (-(length * 0.5 - length * 0.070), length * 0.5 - length * 0.070):
                    pad_half = max(0.02, flank(pad_z, deck - 0.004))
                    pad_r = max(0.020, pad_half * 0.26)
                    tube((side * pad_half * 0.70, deck + 0.0006, pad_z),
                         (side * pad_half * 0.70, deck + pad_r * 1.05, pad_z), pad_r, CHROME, sides=10)
    elif kind == "buggy":
        add_wheels(radius_scale=wheel_scale, with_liner=False, arch=arch_radius)
    else:
        add_wheels(radius_scale=wheel_scale, with_liner=True, arch=arch_radius)
    roof_panel_raise = 0.0
    if kind == "van" and not flatbed:
        # The roof skin (turn 740): a van's roof is a pressed panel, not the flat lid the loft's crown left — a
        # plate standing 5 mm proud from the top of the cab's rake to just short of the tail, inset from the roof's
        # rounded edge and following the crown, in PAINT so the sprite's own texture paints it (the top-down art
        # draws the seams, the roof catches the light on the panel's own edges).
        def roof_mesh_y(x, z):
            half_z = max(0.02, half_at_deck(z) * TUB_NARROW * rear_taper(z))
            top_w = max(1e-4, half_z * params["top_scale"])
            yt = body_top(z)
            return yt - 0.05 * (yt - base) * (min(abs(x), top_w) / top_w)

        # The skin stands 8 mm over the crown: the 5 mm plate was flush with the loft's own roof at the outer
        # columns (SWAT Van, 3 coplanar pairs, turn 893). Everything that stands on the roof reads this one height.
        ROOF_SKIN_RAISE = 0.008

        def roof_skin_y(x, z):
            """The skin's own top: the crown plus the plate's raise, 2 mm clear so nothing lays on the panel."""
            return roof_mesh_y(x, z) + ROOF_SKIN_RAISE + 0.002

        _z0 = stations_z[0] + length * max(cab_rake, 0.26) + 0.012
        _z1 = stations_z[-1] - length * 0.135
        if _z1 - _z0 > length * 0.20:
            _rows = []
            _n = 10
            for i in range(_n + 1):
                z = lerp(_z0, _z1, i / float(_n))
                half_z = max(0.02, half_at_deck(z) * TUB_NARROW * rear_taper(z))
                hw = half_z * params["top_scale"] * 0.88
                # The ends of the panel round off towards the roof's own shape.
                edge = min(i, _n - i) / 2.0
                hw *= 0.72 + 0.28 * min(1.0, edge)
                _rows.append((z, -hw, hw))
            add_deck_plate(_rows, roof_mesh_y, PAINT, raise_top=ROOF_SKIN_RAISE, columns=4)
            roof_panel_raise = ROOF_SKIN_RAISE + 0.002

    # The roof extras (the beacon bar of an emergency van) sit at the front of the roof: over the bonnet on a
    # bonneted van they would hang in the air in front of the windscreen, so that body starts them at its roof.
    add_roof_extras(car_height + roof_panel_raise, stations_z[0] + length * (cab_rake if bonnet > 0.0 else 0.15),
                    stations_z[-1] - length * 0.10, roof_half_local,
                    beacon_share=0.06 if bonnet > 0.0 else 0.20,
                    roof_at=(lambda z, x: roof_skin_y(x, z))
                    if (kind == "van" and not flatbed) else None,
                    roof_half_at=(lambda z: max(0.02, half_at_deck(z) * TUB_NARROW * rear_taper(z))
                                  * params["top_scale"]) if (kind == "van" and not flatbed) else None)
    if style == "medicar":
        # The coachbuilt ambulance's chrome roof utility rails (the user's reference sheet, turn 789): two slim
        # rails along the roof's shoulders, from just behind the beacons to near the tail, standing 4 mm over the
        # roof's own crowned panel and each resting on a foot at either end.
        _rail_z0 = stations_z[0] + length * max(cab_rake, 0.26) + length * 0.075
        # The rails stop short of the amber lamps at the roof's rear corners.
        _rail_z1 = stations_z[-1] - length * 0.10 - (stations_z[-1] - length * 0.10
                                                     - stations_z[0] - length * (cab_rake if bonnet > 0.0 else 0.15)) * 0.10 - 0.034

        def _rail_y(x, z):
            if kind == "van" and not flatbed:
                return roof_skin_y(x, z)
            return car_height

        def _rail_x(z):
            # The rails ride the roof's own local width: the body's boat-tail draws them in towards the tail.
            if kind == "van" and not flatbed:
                return max(0.02, half_at_deck(z) * TUB_NARROW * rear_taper(z) * params["top_scale"] * 0.60)
            return max(0.02, roof_half_local * 0.60)

        for side in (-1.0, 1.0):
            _pts = [(side * _rail_x(z), _rail_y(_rail_x(z), z), z)
                    for z in (lerp(_rail_z0, _rail_z1, k / 10.0) for k in range(11))]
            poly_tube([(px, py + 0.010, pz) for px, py, pz in _pts], 0.0065, CHROME, sides=6)
            for _k in (0, 10):
                _fz, _fx = _pts[_k][2], abs(_pts[_k][0])
                add_roof_pad(side * max(0.02, _fx), _fz, 0.0065, 0.008, 0.012, CHROME, _rail_y)
    if style == "tv":
        # The TV van's aerial (turn 740): the game attaches the tv_antenna sprite to the van's roof and turns it
        # towards the radio tower (Car::ManageTVAntenna, GetRadioTowerAngle), so in the top-down view it swings round
        # the roof. Built as a turret assembly — a mast, a boom pointing the way the van faces and a yoke with the
        # cross bars — with the turret materials, so the renderer turns the whole thing by the game's own angle
        # instead of laying the sprite flat on the roof (the decal could not turn).
        _ant_z = stations_z[0] + length * (cab_rake + 0.10 if cab_rake > 0.0 else 0.24)
        _ant_y = car_height + roof_panel_raise
        _mast_r = max(0.012, width * 0.024)
        tube((0.0, _ant_y + 0.0005, _ant_z), (0.0, _ant_y + 0.078, _ant_z), _mast_r, TURRET_CHROME, sides=8)
        tube((0.0, _ant_y + 0.078, _ant_z), (0.0, _ant_y + 0.092, _ant_z), _mast_r * 1.5, TURRET_CHROME, sides=8)
        # Boom: a rod along the car's axis, pointing forward (-z), with three cross bars hanging under it that
        # shorten towards the tip (they sit 1 mm clear of the boom: the two materials were cutting each other).
        _boom_y = _ant_y + 0.100
        _tip = _ant_z - width * 0.52
        box((0.0, _boom_y, (_ant_z + _tip) * 0.5), (0.014, 0.010, abs(_ant_z - _tip)), TURRET_TRIM)
        for i, _span in enumerate((0.30, 0.20, 0.12)):
            _bz = lerp(_ant_z - width * 0.06, _tip + width * 0.04, i / 2.0)
            box((0.0, _boom_y - 0.0085, _bz), (width * _span, 0.006, 0.008), TURRET_CHROME)
    if kind == "apc":
        # The Pacifier: an armoured carrier. Its sprite paints the turret's twin guns on the front of the roof (the
        # two dark barrels at rows 10-40 of the 96 x 170 art), two round hatches behind the turret and two oval
        # deck hatches at the tail. The onebox body underneath is the sprite's own plan; the turret is the shape
        # the sprite draws on top of it, and the twin guns stick out over the front as the art shows.
        gun_y = car_height + (car_height - base) * 0.10
        turret_y0 = car_height - 0.012
        turret_y1 = car_height + (car_height - base) * 0.17
        turret_z = -length * 0.17
        turret_r0 = min(roof_half_local * 0.62, width * 0.21)
        turret_r1 = min(roof_half_local * 0.50, width * 0.16)
        tube((0.0, turret_y0, turret_z), (0.0, turret_y1, turret_z), turret_r0, PAINT, sides=10,
             radius_end=turret_r1)
        # The barrels are rooted in the turret: started at the turret's middle (z -0.19 of the length) they ran
        # through the cone's own side wall (car_paint/car_trim, turn 457). Start each where its own 8-gon ring just
        # clears the cone's radius (the cone's radius at the ring point's height, circumscribed so the faceted cone
        # stays inside it).
        barrel_r = width * 0.030
        gun_x = width * 0.075

        def barrel_clear_z():
            for k in range(0, 120):
                zz = turret_z - (turret_r0 + 0.004) * k / 60.0
                ok = True
                for q in range(8):
                    ang = 2.0 * math.pi * q / 8.0
                    px = gun_x + math.cos(ang) * barrel_r
                    py = gun_y + math.sin(ang) * barrel_r
                    t = clamp((py - turret_y0) / max(1e-6, turret_y1 - turret_y0), 0.0, 1.0)
                    if math.hypot(px, zz - turret_z) < turret_r0 + (turret_r1 - turret_r0) * t + 0.0005:
                        ok = False
                        break
                if ok:
                    return zz
            return -length * 0.42

        gun_z0 = min(-length * 0.19, barrel_clear_z())
        for sx in (-1.0, 1.0):
            tube((sx * gun_x, gun_y, gun_z0), (sx * gun_x, gun_y, -length * 0.45),
                 barrel_r, TRIM, sides=8)
            tube((sx * width * 0.075, gun_y, -length * 0.42), (sx * width * 0.075, gun_y, -length * 0.455),
                 width * 0.042, TRIM, sides=8)
            tube((sx * roof_half_local * 0.55, car_height - 0.006, length * 0.035),
                 (sx * roof_half_local * 0.55, car_height + 0.014, length * 0.035),
                 min(roof_half_local * 0.34, width * 0.09), PAINT, sides=10)
            add_roof_pad(sx * roof_half_local * 0.46, length * 0.19, roof_half_local * 0.31,
                         length * 0.0425, 0.010, TRIM,
                         lambda x, z: (loft_lid_y(box_used, box_sections, z, x) or body_top(z)),
                         z_rows=[r[0] for r in (box_used or ())])
        # A vision slit and the lifting eyes on the front plate (the sprite's two dark lamps sit either side).
        box((0.0, base + (car_height - base) * 0.62, -length * 0.5 - 0.004), (width * 0.30, 0.022, 0.012), TRIM)
    return car_height


def build_cabbox():
    """Conventional American truck at the front plus a cargo box, bed or boom behind (truck, tow, pickup).

    The front section is not one tall cab-over slab: it has a low bonnet in front, a raked windscreen in the middle
    of the cab footprint and the tall cab roof behind it. The cab is made long enough to contain every measured side
    door (the sprite's own door animation), so the doors cut out of the loft are on the cab flank, never on the
    cargo box. The box sides use straight vertical sections, not the passenger-car barrel curve."""
    setup = {
        "truck": dict(height=1.00, cab=(0.18, 0.28), cab_top=0.88, cargo_top=1.0),
        "tow": dict(height=0.90, cab=(0.10, 0.40), cab_top=0.88, cargo_top=0.36),
        "pickup": dict(height=0.72, cab=(0.06, 0.45), cab_top=0.90, cargo_top=0.62),
        "wreck": dict(height=1.00, cab=(0.18, 0.30), cab_top=0.88, cargo_top=0.95),
    }[kind if kind in ("truck", "tow", "pickup", "wreck") else "truck"]
    style_cab = {"garbage": 0.26, "fire": 0.19, "box": 0.24}.get(style)
    cab_frac_front, cab_frac_back = setup["cab"]
    if style_cab is not None:
        cab_frac_back = style_cab + 0.02
    # The cab's side elevation comes from the kind's profile (tools/cars/vehicle_types.py): the belt line and the
    # window band are guesses the top-down art cannot give, written down per kind instead of as literals here.
    prof = spec.get("profile") or {}
    # The kind's profile carries the height (tools/cars/vehicle_types.py): a truck that comes out too tall clips into the
    # underside of a footbridge or an overpass deck, so the whole kind is lowered in one place, not per car.
    car_height = clamp(prof.get("height", setup["height"]) * width * 1.05, 0.28, 0.86)
    cab_top = base + (car_height - base) * prof.get("cab_top", setup["cab_top"])
    cab_sill = base + (cab_top - base) * prof.get("sill", 0.0)

    cab_belt = base + (cab_top - base) * prof.get("belt", 0.46)
    BODY.belt_line = cab_belt
    cab_win_top = base + (cab_top - base) * prof.get("win_top", 0.80)

    BODY.window_top = cab_win_top
    cab_has_sill = "sill" in prof and prof["sill"] > 0.0
    cab_start = stations_z[0]
    side_doors = [span for span in DOORS if span.get("side") and not span.get("rear")]
    if side_doors:
        required_back = max(span["z1"] for span in side_doors) + length * 0.018
        cab_frac_back = max(cab_frac_back, (required_back - cab_start) / max(1e-6, length))
    cab_frac_back = clamp(cab_frac_back, 0.20, 0.56)
    cab_end = cab_start + length * cab_frac_back
    cargo_top = base + (car_height - base) * prof.get("cargo_top", setup["cargo_top"])
    # No overlap with the cab: the two lofts have different sections (the cab's barrel fillet is narrower at the sill
    # than the cargo's flat wall), so 2 % of overlap had the cargo wall cross the cab's sill band all the way round
    # to the tail (paint/trim, turn 408). The caps sit 1 mm apart instead.
    cargo_start = cab_end + 0.001
    cargo_end = stations_z[-1]
    if style == "garbage":
        cargo_top = base + (car_height - base) * 1.06
    elif style == "fire":
        cargo_top = base + (car_height - base) * 0.98

    cab_region = max(0.05, cab_end - cab_start)
    # Where the bonnet ends and the windscreen rises: the windscreen rows the sprite itself drew (`glass.windscreen`
    # in the reversed SpriteParts art, row 0 = front), as a fraction of the length. The U-Jerk (69) is a cab-over
    # whose windscreen starts after a 10-row nose (9 % of the car); the Pickup (41) has a 32-row bonnet before its
    # 3-row screen. The old fixed 40 %/15 % split of the cab footprint gave the U-Jerk a bonnet it does not have and
    # pushed its windscreen a quarter of the car back; a sprite with no measured screen (the tow truck) keeps the
    # generic layout.
    art_h = max(1, int(spec["art_px"][1]))
    ws_rows = (spec.get("glass") or {}).get("windscreen")
    hood_end = None
    if ws_rows and 0 < int(ws_rows[0]) < int(ws_rows[1]) < art_h:
        measured_hood = stations_z[0] + float(ws_rows[0]) / art_h * length
        measured_screen = stations_z[0] + (float(ws_rows[1]) + 1.0) / art_h * length
        if cab_start - 1e-4 <= measured_hood and measured_screen > measured_hood + length * 0.012:
            # The screen + roof keep half the cab footprint and the bonnet stays inside the cab: the old bound
            # `cab_end - 24 % of the body` left a cab-over whose measured door makes the cab short with a 5 cm,
            # 42-degree bonnet ramp (the Fire Truck, turn 507), while the measured rows ask for 24 cm.
            hood_end = clamp(measured_hood, cab_start + length * 0.02, cab_end - cab_region * 0.50)
            screen_end = clamp(measured_screen, hood_end + length * 0.016, cab_end - cab_region * 0.25)
    if hood_end is None:
        # Generic cab-and-box layout: bonnet ~40 %, windscreen ~15 % of the cab footprint, the rest roof.
        hood_end = cab_start + cab_region * 0.40
        screen_end = hood_end + cab_region * 0.15
    hood_top_frac = prof.get("hood_top", 0.56)
    hood_top_y = base + (cab_top - base) * hood_top_frac
    nose_top_y = base + (cab_top - base) * hood_top_frac * 0.82

    def ease(t):
        t = clamp(t, 0.0, 1.0)
        return t * t * (3.0 - 2.0 * t)

    def cab_top_at(z):
        if z <= hood_end:
            return lerp(nose_top_y, hood_top_y, ease((z - cab_start) / max(1e-6, hood_end - cab_start)))
        if z <= screen_end:
            return lerp(hood_top_y, cab_top, ease((z - hood_end) / max(1e-6, screen_end - hood_end)))
        return cab_top

    cab_widen = 1.02 / 0.98 if style == "fire" else 1.0

    # The cab's taper is the measured outline itself now (turn 667: the box kinds keep their measured flank), so the
    # old scale (0.86 at the bonnet, 0.94 at the windscreen, 0.98 at the cab's back) narrowed the cab a second time:
    # over the whole cab the model stood a sixth of the way inside the art's own edge (the Garbage Truck 0.9500 ->
    # 0.9617, the Tow Truck 0.9465 -> 0.9589, the Box Truck 0.9624 -> 0.9713; the truck wrecks 076 / 079 likewise,
    # turn 668). Only the Fire Truck's widen factor is kept.
    def cab_scale_at(z):
        return cab_widen

    def cab_half_at(z):
        return max(0.02, (measured_half_at(z) if style == "fire" else half_width_at(z)) * TUB_NARROW
                   * cab_scale_at(z))

    win_z0 = screen_end + cab_region * 0.04
    win_z1 = cab_end - cab_region * 0.06
    glass_band = 1 if cab_has_sill else 0

    def cab_is_window(z):
        return win_z0 <= z <= win_z1

    def cab_material(z, y, n, band, x=0.0):
        # The cab is paint (the sprite's texture goes on it); its side windows are panels of their own laid on the
        # cab flank (after the loft), the door panes hung on the doors.
        if cab_has_sill and y <= cab_sill + 1e-4 and band < 0:
            return TRIM
        if not cab_has_sill and y <= base + (cab_belt - base) * 0.30 and band < 0:
            return TRIM
        side = abs(n.x) > 0.38
        span = door_at(n.x, z) if side else None
        # The whole door, sill to the window band's top: the band above the belt is the door's own frame, and the
        # pane hangs on it. Left as paint it stood behind the pane — visible through the glass, and left behind in
        # the opening when the door swung away (turn 930; the three-box fix of turn 904).
        if side and span is not None and base + 0.02 <= y <= cab_win_top + 1e-3:
            return DOOR_FIRST + span["index"]
        return PAINT

    wheel_scale = 1.25 if kind == "pickup" else 1.10
    wheel_radius = car_wheel_radius(wheel_scale)
    arch_radius = wheel_radius * ARCH_RADIUS
    arches = [(z_front_wheel, wheel_radius, arch_radius), (z_rear_wheel, wheel_radius, arch_radius)]
    BODY.arch_circles[:] = arches
    zs = {cab_start, hood_end, (hood_end + screen_end) * 0.5, screen_end, cab_end}
    for i in range(9):
        zs.add(lerp(cab_start, cab_end, i / 8.0))
    # Station lines along the front wheel's arch: the cut is a circle tested per face midpoint, so the finer the
    # stations there, the rounder the arch opening in the cab flank.
    for k in range(9):
        z = z_front_wheel + arch_radius * math.cos(math.pi * k / 8.0)
        if cab_start < z < cab_end:
            zs.add(z)
    for span in side_doors:
        for edge in (span["z0"], span["z1"]):
            if cab_start < edge < cab_end:
                zs.add(edge)
    zs.update(outline_breaks(cab_start, cab_end))
    cab_stations = [(z, cab_half_at(z), base, cab_top_at(z)) for z in sorted(zs)]
    cab_levels = (cab_sill, cab_belt, cab_win_top) if cab_has_sill else (cab_belt, cab_win_top)
    cab_sections = []
    cab_used = loft(cab_stations, cab_material, 0.92, arches, extra_levels=cab_levels, barrel=False,
                    sections_out=cab_sections)

    # The windscreen is its own rounded pane laid on the cab's raked top (add_screen_glass_panel), the way the
    # one-box screens are: painted pillars at both sides, the corners from glass_band_params, and the centre post
    # when the sprite draws a split screen.
    glass = spec.get("glass") or {}
    ws_half_frac, ws_corner_f, ws_corner_r, ws_half_f, ws_half_r = glass_band_params(glass, "windscreen_band")
    if ws_half_frac <= 0.0:
        ws_half_frac = 0.82
    ws_span = screen_end - hood_end
    ws_z0 = hood_end + ws_span * 0.08
    ws_z1 = screen_end - ws_span * 0.04
    if style == "fire":
        # Turn 795: a slightly smaller screen that keeps a painted brow under the roof edge and wider pillars (the
        # user: "odrobinę mniejsza szyba, żeby nie nachodziła na dach"): the pane covers 68 % of the rake, inset 16 %
        # at both ends, and 0.68 of the half width (the sprite's screen band is 16 % of the body's width narrower
        # than the default 0.82 reads).
        ws_half_frac = 0.68
        ws_z0 = hood_end + ws_span * 0.16
        ws_z1 = screen_end - ws_span * 0.16
    elif ws_rows and ws_span > 1e-6:
        # Turn 945: the pane follows the rows the sprite drew the glass in where the band measured them
        # (`glass_rows`): the Pickup's screen is its whole rake (rows 32..34 of the 32..35 the table gives), the
        # U-Jerk's starts two fifths of the way up (12..14 of 10..15 — its 10-row nose is paint), the Wreck 4's
        # stops five sixths up (57..61 of 57..63). The pane's ends map through the same rows the hood and screen
        # ends were placed from, so a build whose rake was clamped keeps its pane inside the rake.
        _pane_rows = (glass.get("windscreen_band") or {}).get("glass_rows")
        if _pane_rows and len(_pane_rows) == 2 and float(_pane_rows[1]) > float(_pane_rows[0]):
            _pz0 = stations_z[0] + float(_pane_rows[0]) / art_h * length
            _pz1 = stations_z[0] + (float(_pane_rows[1]) + 1.0) / art_h * length
            # Only where the rake is the band's own rows: a cab whose footprint clamped the measured band away
            # from the rake (the Wreck 4's screen rows 57..62 of 218 land past its clamped rake 30..46) keeps the
            # default strip instead of squeezing the pane to the rake's last fifth.
            if hood_end - length * 0.005 <= _pz0 and _pz1 <= screen_end + length * 0.005:
                _f0 = clamp((_pz0 - hood_end) / ws_span, 0.0, 0.80)
                _f1 = clamp((_pz1 - hood_end) / ws_span, _f0 + 0.10, 1.0)
                ws_z0, ws_z1 = hood_end + ws_span * _f0, hood_end + ws_span * _f1

    cab_sec_by_st = sections_by_station(cab_used, cab_sections)

    def cab_section_of(station):
        half, y_bottom, y_top = station[1], station[2], station[3]
        hit = cab_sec_by_st.get((round(float(station[0]), 9), round(float(y_bottom), 9)))
        if hit is not None:
            return hit
        radius = min(half * 0.45, (y_top - y_bottom) * 0.45)
        return rounded_section(half, y_bottom, y_top, radius, 0.92, arc=6, extra_levels=cab_levels,
                               barrel=False)

    cab_sections = cab_sections or [cab_section_of(r) for r in (cab_used or [])]

    def screen_allow(z, z0, z1, half_frac, cf, cr, half_front=0.0, half_rear=0.0):
        span = max(1e-4, z1 - z0)
        half_x = band_half_at(half_frac, half_front, half_rear, (z - z0) / span) * 0.90 * cab_half_at(z)
        allow = half_x
        if cf > 0.001:
            allow = min(allow, glass_round_allow(half_x, min(cf * span, half_x * 0.60), z - z0, span))
        if cr > 0.001:
            allow = min(allow, glass_round_allow(half_x, min(cr * span, half_x * 0.60), z1 - z, span))
        return allow

    # A split windscreen (the Box Truck's, the Garbage Truck's, the pickups') is two panes with the painted pillar
    # between them, not one sheet with a bar on it (turn 527).
    ws_split = split_pillar_half(glass) if glass.get("windscreen_split") else 0.0
    add_screen_glass_panel(cab_used or cab_stations, cab_section_of, ws_z0, ws_z1,
                           lambda z: screen_allow(z, ws_z0, ws_z1, ws_half_frac, ws_corner_f, ws_corner_r,
                                                  ws_half_f, ws_half_r),
                           GLASS, screen_bow_warp(ws_z0, ws_z1), follow=True, split=ws_split)

    # The cab's side windows: a layer of its own on the cab flank, one pane per door across the whole window band
    # (turn 387). The old cut put a pane where the table's door span fell and filled the rest of the band with two
    # panes of its own, each a narrow rounded pill either side of the door's own — a blob with two ears on the cab
    # (user: "co to są za okna na drzwiach, jakie normalny samochód ma takie szyby?"). The band is partitioned
    # between the doors of that side at the pillar between them; a flank with no door keeps one pane of cab glass.
    side_y0 = cab_belt + (cab_win_top - cab_belt) * 0.06
    side_y1 = cab_win_top - (cab_win_top - cab_belt) * 0.10
    side_band = max(1e-4, side_y1 - side_y0)
    for side in (1.0, -1.0):
        owned = sorted([span for span in side_doors if span["side"] * side > 0.0], key=lambda span: span["z0"])
        if not owned:
            # No door, no side glass: a pane across the whole band of a door-less cab (a wreck) is a window the
            # body does not have (turn 419).
            continue
        cuts = [win_z0]
        for a, b in zip(owned, owned[1:]):
            edge = (min(a["z1"], b["z1"]) + max(a["z0"], b["z0"])) * 0.5
            cuts.append(clamp(edge, win_z0 + length * 0.02, win_z1 - length * 0.02))
        cuts.append(win_z1)
        for k in range(len(cuts) - 1):
            # The pane keeps inside its own door's span: the glass reached past the painted panel's front and rear
            # edges (the U-Jerk Truck's pane ran 6 mm past the front and 9 mm past the rear), and with the door's
            # hinge taken from the furthest-forward of its meshes the panel then swung about a glass edge (turn 447).
            z0 = max(cuts[k], owned[k]["z0"])
            z1 = min(cuts[k + 1], owned[k]["z1"])
            if z1 - z0 < length * 0.02:
                continue
            margin = min(max(0.008, (z1 - z0) * 0.08), side_band * 0.22)
            radius = min(max(0.010, side_band * 0.26), (z1 - z0) * 0.20)
            add_side_glass_panel(cab_used or cab_stations, cab_section_of, z0, z1, side_y0, side_y1, margin, radius, side,
                                 DOOR_GLASS_FIRST + owned[k]["index"])
    if kind in ("pickup", "tow"):
        # The rear screen on the cab's back wall: two rounded panes with a centre pillar on a pickup (above the
        # bed's headboard), one rounded pane on the tow truck. A top-down sprite cannot draw glass standing on a
        # vertical back wall, so the band is the guess the user allowed in turn 592 ("jeśli nie widać szyby to
        # można zgadywać, że jakaś jest poza train i box"): 0.72 of the cab's half width when the art measured none.
        rw_half_frac, rw_corner_f, rw_corner_r, _rw_hf, _rw_hr = glass_band_params(glass, "rear_band")
        if rw_half_frac <= 0.0:
            rw_half_frac = 0.72
        y0 = lerp(cargo_top, cab_top, 0.20) if kind == "pickup" else lerp(cab_belt, cab_win_top, 0.12)
        y1 = max(y0 + 0.012, lerp(cab_belt, cab_win_top, 0.96))
        half_x = rw_half_frac * 0.92 * cab_half_at(cab_end)
        radius = min(half_x * 0.32, (y1 - y0) * 0.30)
        pillar = max(0.010, width * 0.030)
        if glass.get("windscreen_split"):
            panes = [(-half_x, -pillar * 0.5), (pillar * 0.5, half_x)]
        else:
            panes = [(-half_x, half_x)]
        for xa, xb in panes:
            if xb - xa < 0.008:
                continue
            add_flat_glass_pane(xa, xb, y0, y1, cab_end, radius, GLASS, 1.0)

    # The cargo part behind the cab. A pickup's or the tow truck's bed side is the body's flank as well: it reaches
    # down to the sill so the arch circle cuts the wheel opening out of it — a bed that ended above the tyres left
    # the rear wheels hanging loose under the body (the U-Jerk truck's "koła są oddzielne").
    # The Garbage Truck's compactor body sits on the chassis, its floor over the rear axles, so the tyres show
    # under it instead of being swallowed by a van's low sill (turn 762: "lepiej wymodelowany garbage truck
    # zamiast żeby wyglądał jak VAN"). The box truck and the fire truck keep their skirt.
    garbage_hopper = style == "garbage"
    if kind == "pickup" or kind == "tow":
        cargo_bottom = base
    elif garbage_hopper:
        cargo_bottom = base + (car_height - base) * 0.26
    else:
        cargo_bottom = base + (car_height - base) * 0.10
    # The pickup's bed is a well, not a lid (user: "wymodeluj głębszy bagażnik"): the cargo box is lofted only up to
    # the bed's own floor — whose lid is then the floor — and the sides, the headboard and the tailgate stand on it
    # up to the rim, with ribs across the floor the way the sprite draws them. The rim stays at cargo_top.
    pickup_bed_floor = base + (car_height - base) * 0.28 if kind == "pickup" else cargo_top
    if kind == "pickup":
        # The bed floor runs across the rear wheels: below the top of the tyre it cuts straight through it. It sits
        # on the arch, the way a pickup's wheel housing stands up into the bed.
        pickup_bed_floor = max(pickup_bed_floor,
                               min(cargo_top - 0.008, max(wheel_radius + arch_radius + 0.006,
                                                          wheel_radius * 2.0 + 0.006)))

    # The rear loader: the container's lid stops a hopper's length short of the tail and the deck there drops to the
    # trough's floor (`hopper_floor`); the trough's side walls and the tailgate stand over that lowered deck, so the
    # back of the truck is a bin rather than a van's flat tail (turn 762). The lowered deck is the trough's floor.
    # Turn 811 (the sprite): the trough of the refuse body is not a lid's step a hand's width long — the art draws
    # its dark ribbed interior over rows 13..66 of its 172 rows, from the tail to the three lobes (which start at
    # row 67), so the hopper is 38 % of the truck's length and the lid is what the lobes sit on.
    hopper_len = length * 0.38 if garbage_hopper else 0.0
    hopper_z = cargo_end - hopper_len
    hopper_floor = cargo_bottom + (cargo_top - cargo_bottom) * 0.52

    def cargo_material(z, y, n, band, x=0.0):
        if kind == "pickup":
            return TRIM if n.y > 0.55 and y > pickup_bed_floor - 0.02 else PAINT
        if kind == "tow":
            return PAINT
        if garbage_hopper and z > hopper_z - 1e-6:
            # The trough is bare metal: its lowered deck and the step wall facing the tail. The tailgate's top (the
            # strip at the container's own height) stays PAINT, so it wears the sprite's dotted rib band.
            if n.y > 0.45 and y <= hopper_floor + 0.02:
                return TRIM
            if n.z < -0.45:
                return TRIM
        if y <= cargo_bottom + (cargo_top - cargo_bottom) * 0.10:
            return TRIM
        return PAINT

    cargo_stations = []
    steps = 8
    cargo_zs = set(lerp(cargo_start, cargo_end, i / steps) for i in range(steps + 1))
    # The pickups' and tow truck's cargo body sits over the rear wheels too: station lines along the arch keep the
    # opening a round cutout instead of a jagged notch in the bed side.
    for k in range(9):
        z = z_rear_wheel + arch_radius * math.cos(math.pi * k / 8.0)
        if cargo_start < z < cargo_end:
            cargo_zs.add(z)
    cargo_zs.update(outline_breaks(cargo_start, cargo_end))
    if garbage_hopper:
        # The step down to the trough is a pair of stations 1.5 mm apart: the loft's own wall between them is the
        # container's back wall above the lid.
        cargo_zs.update((hopper_z, hopper_z + 0.0015, cargo_end - length * 0.020))
    for z in sorted(cargo_zs):
        if kind == "pickup" or kind == "tow":
            cw = max(0.02, half_width_at(z) * TUB_NARROW * 0.96)
        elif style == "fire":
            # The Fire Truck's sprite is its own outline (turn 649): the ladder body is 76 of the art's 84 px, with the
            # bracket rows at 68, and the flattened station put the whole cargo box out at the cab's 84 px. Read off
            # the measured stations, with no widening: the cargo IS the outline here.
            cw = max(0.02, measured_half_at(z) * TUB_NARROW)
        else:
            cw = max(0.02, half_width_at(z) * TUB_NARROW * 1.02)
        if garbage_hopper and z > hopper_z + 1e-6:
            top = hopper_floor
        else:
            top = pickup_bed_floor if kind == "pickup" else cargo_top
        cargo_stations.append((z, cw, cargo_bottom, top))
    cargo_arches = arches
    cargo_scale = 0.94 if kind == "truck" else 0.90

    if kind == "truck" and REAR_DOORS:
        # A box truck's back doors are the cargo box's own rear wall: its cap faces are the leaves, from the cargo
        # floor up to just under the roof rail.
        BODY.rear_door_ys = (cargo_bottom + (cargo_top - cargo_bottom) * 0.14, cargo_top - 0.022)
    have_rear_doors = rear_door_span() is not None
    cargo_sections = []
    cargo_used = loft(cargo_stations, cargo_material, cargo_scale, cargo_arches, barrel=False,
                      sections_out=cargo_sections,
                      cap_rear=not have_rear_doors)

    cargo_sec_by_st = sections_by_station(cargo_used, cargo_sections)

    def cargo_section_of(station):
        half, y_bottom, y_top = station[1], station[2], station[3]
        hit = cargo_sec_by_st.get((round(float(station[0]), 9), round(float(y_bottom), 9)))
        if hit is not None:
            return hit
        radius = min(half * 0.45, (y_top - y_bottom) * 0.45)
        return rounded_section(half, y_bottom, y_top, radius, cargo_scale, arc=6, barrel=False)

    cargo_sections = cargo_sections or [cargo_section_of(r) for r in (cargo_used or [])]
    if have_rear_doors:
        z_r, hw_r, yb_r, yt_r = cargo_stations[-1]
        rear_door_cap(z_r, hw_r, yb_r, yt_r, cargo_scale, barrel=False)
    rear_span = rear_door_span()
    if rear_span is not None:
        depth = max(0.05, length * 0.10)
        box((0.0, (rear_span[0] + rear_span[1]) * 0.5, cargo_end - depth * 0.5 - 0.004),
            (max(0.04, smoothed[stations_count - 1] * TUB_NARROW * 1.60), rear_span[1] - rear_span[0], depth), TRIM)
    cargo_half_scale = 0.96 if kind in ("pickup", "tow") else 1.02
    c_top_scale = 0.94 if kind == "truck" else 0.90

    # The pickup's bed stands on the lowered cargo box as walls of its own: its side is the visible flank over the
    # cargo range, built as a vertical sheet at `bed_half(z)` over `bed_zs` and cut at the rear arch (turn 406 had
    # the details read the cargo loft's wall under it instead — 2.5 mm inboard and clipped at a different hole).
    rim_t = 0.040
    bed_z0 = cargo_start + length * 0.015
    bed_z1 = cargo_end - length * (0.010 if kind == "pickup" else 0.0)
    side_steps = 8

    def bed_half(z):
        return max(0.02, half_width_at(z) * TUB_NARROW * 0.96)

    def bed_bottom(z):
        # The bed side is cut over the rear wheel by the arch circle, the same opening the flank gets.
        dz = z - z_rear_wheel
        if abs(dz) < arch_radius:
            return max(pickup_bed_floor,
                       wheel_radius + math.sqrt(max(0.0, arch_radius * arch_radius - dz * dz)))
        return pickup_bed_floor

    bed_zs = []
    if kind == "pickup":
        bed_set = set(lerp(bed_z0, bed_z1, i / side_steps) for i in range(side_steps + 1))
        for k in range(9):
            zc = z_rear_wheel + arch_radius * math.cos(math.pi * k / 8.0)
            if bed_z0 < zc < bed_z1:
                bed_set.add(zc)
        bed_zs = sorted(bed_set)

    def bed_wall_x(z):
        """The bed side's own x at z: linear between its stations, the very quads the wall is built from."""
        if not bed_zs:
            return bed_half(z)
        if z <= bed_zs[0]:
            return bed_half(bed_zs[0])
        if z >= bed_zs[-1]:
            return bed_half(bed_zs[-1])
        for a, b in zip(bed_zs, bed_zs[1:]):
            if a <= z <= b:
                return lerp(bed_half(a), bed_half(b), (z - a) / max(1e-9, b - a))
        return bed_half(z)

    def flank(z, y, outer=None):
        # The lofts' own surfaces (turn 406): rounded_half_at re-sampled the section without the arch-clipped
        # bottoms and without the stations' own tops. On a pickup the cargo range's wall is the bed's own side.
        # Turn 988: `outer` defaults to `_FLANK_OUTER` (see tub_flank).
        if outer is None:
            outer = _FLANK_OUTER
        # The cab and the cargo are 1 mm apart (`cargo_start = cab_end + 0.001`): a ring that lands in that gap
        # (the front wheel arch's lip wrapping round to the cab's rear, the Fire Truck) read 0 here and collapsed
        # onto the centre line — the lip's quad ran from the centre to the flank and cut the door paint. Each loft
        # answers for its own side of the gap now (`loft_surface_half` holds its end ring past the last station).
        values = [0.0]
        if cab_used and cab_start - 1e-4 <= z <= cargo_start:
            values.append(loft_surface_half(cab_used, cab_sections, z, y, outer=outer))
        if kind == "pickup" and bed_z0 - 1e-4 <= z <= bed_z1 + 1e-4:
            values.append(bed_wall_x(z))
        elif cargo_used and cargo_start - 1e-4 <= z <= cargo_end + 1e-4:
            values.append(loft_surface_half(cargo_used, cargo_sections, z, y, outer=outer))
        return max(values)

    # The same body read off the stations before the wheel arches lifted their bottoms: the loft's faces around an
    # arch opening come from the unlifted ring sections, so anything placed around the hole (the arch lip) has to
    # follow them or it sits inside the paint (turn 452).
    cab_plain_rings = [(r[0], r[1], r[2], r[3]) for r in cab_stations]
    cab_plain_sections = [cab_section_of(r) for r in cab_plain_rings]
    cargo_plain_rings = [(r[0], r[1], r[2], r[3]) for r in cargo_stations]
    cargo_plain_sections = [cargo_section_of(r) for r in cargo_plain_rings]

    def flank_plain(z, y):
        values = [0.0]
        if cab_start - 1e-4 <= z <= cab_end + 1e-4:
            values.append(loft_surface_half(cab_plain_rings, cab_plain_sections, z, y))
        if kind == "pickup" and bed_z0 - 1e-4 <= z <= bed_z1 + 1e-4:
            values.append(bed_wall_x(z))
        elif cargo_start - 1e-4 <= z <= cargo_end + 1e-4:
            values.append(loft_surface_half(cargo_plain_rings, cargo_plain_sections, z, y))
        return max(values)

    def body_wall_top(z):
        return loft_wall_top(cab_used, cab_sections, 0.92, z)

    def body_wall_bottom(z):
        return loft_bottom_at(cab_used, z)

    BODY.wheel_flank = flank
    BODY.wheel_flank_plain = flank_plain
    BODY.wheel_radius_scale = wheel_scale
    def _cabbox_shell_min(z, y):
        # The lofts' own shells (a pickup's bed sides are wider than the cargo loft under them): the well drum
        # sits inside both.
        values = []
        if cab_used and cab_start - 1e-4 <= z <= cab_end + 1e-4:
            values.append(loft_surface_half(cab_used, cab_sections, z, y))
        if cargo_used and cargo_start - 1e-4 <= z <= cargo_end + 1e-4:
            values.append(loft_surface_half(cargo_used, cargo_sections, z, y))
        return min(values) if values else flank(z, y)

    def _cabbox_shell_min_plain(z, y):
        values = []
        if cab_start - 1e-4 <= z <= cab_end + 1e-4:
            values.append(loft_surface_half(cab_plain_rings, cab_plain_sections, z, y))
        if cargo_start - 1e-4 <= z <= cargo_end + 1e-4:
            values.append(loft_surface_half(cargo_plain_rings, cargo_plain_sections, z, y))
        return min(values) if values else flank_plain(z, y)

    BODY.wheel_flank_min = _cabbox_shell_min
    BODY.wheel_flank_min_plain = _cabbox_shell_min_plain
    # The floor pan is cut at the cab/cargo join (the two lofts' closed caps) and follows the flank at its own
    # height: a pan run straight through the join crossed both caps (paint/trim on the Tow Truck, turn 452).
    _pan_cuts = [(cab_end - 0.0005, cargo_start + 0.0005)]
    for _az, _ay, _ar in arches:
        _pan_cuts.append((_az - _ar - 0.022, _az + _ar + 0.022))
    def _body_floor(z):
        vals = []
        if cab_used and cab_start - 1e-4 <= z <= cab_end + 1e-4:
            vals.append(loft_bottom_at(cab_used, z))
        if cargo_used and cargo_start - 1e-4 <= z <= cargo_end + 1e-4:
            vals.append(loft_bottom_at(cargo_used, z))
        return max(vals) if vals else 0.0

    add_floor_pan(max(smoothed) * TUB_NARROW, 0.78, 0.74, arches, flank=flank, arch_cuts=_pan_cuts,
                  bottom_at=_body_floor,
                  breaks=[r[0] for r in (cab_used or ())] + [r[0] for r in (cargo_used or ())])

    if side_doors:
        sz0 = min(span["z0"] for span in side_doors)
        sz1 = max(span["z1"] for span in side_doors)
        cab_inner = max(0.02, max(station_half_width(i, z) for i, z in enumerate(stations_z)
                                  if cab_start <= z <= cab_end) * TUB_NARROW * 0.82)
        cab_cap = cab_win_top - 0.004
        cab_int_top = min(cab_cap, min(cab_top_at(lerp(sz0, sz1, k / 6.0)) for k in range(7)) - 0.020)

        def _cab_ceil(z):
            # Ceiling per z, read off the cab's own lid at the shell's own width: the flat 2 cm under the lowest
            # station left the top of the opening showing the roof's paint (Fire Truck 14 cells, Tow Truck 16,
            # the pickups 16 each — turn 930).
            t = cab_top_at(z) - 0.012
            for _ in range(2):
                w = max(0.02, min(cab_inner, loft_surface_half(cab_used, cab_sections, z, t) * 0.97))
                lid = loft_lid_y(cab_used or (), cab_sections, z, w)
                if lid is not None:
                    t = min(t, lid - 0.012)
            return max(base + 0.05, t)

        door_interior(sz0, sz1, cab_inner, base + 0.02, cab_int_top, top_at=_cab_ceil, half_at=cab_half_at,
                      width_at=lambda z, y: loft_surface_half(cab_used, cab_sections, z, y),
                      bottom_at=lambda z: loft_bottom_at(cab_used, z),
                      breaks=[r[0] for r in (cab_used or ())])

    if kind == "pickup":
        # The bed's sides, headboard and tailgate, standing on the lowered cargo box (its lid is the floor now), so
        # the bed is a recess the height of the body's flank below the rim instead of a slab laid on a closed box.
        for side in (-1.0, 1.0):
            for i in range(len(bed_zs) - 1):
                za, zb = bed_zs[i], bed_zs[i + 1]
                ya, yb = bed_bottom(za), bed_bottom(zb)
                ha, hb = bed_half(za), bed_half(zb)
                quad((side * ha, ya, za), (side * hb, yb, zb),
                     (side * hb, cargo_top, zb), (side * ha, cargo_top, za), PAINT, (side, 0.0, 0.0))
                quad((side * (ha - rim_t), ya, za), (side * (hb - rim_t), yb, zb),
                     (side * (hb - rim_t), cargo_top, zb), (side * (ha - rim_t), cargo_top, za), TRIM,
                     (-side, 0.0, 0.0))
                quad((side * (ha - rim_t), cargo_top, za), (side * (hb - rim_t), cargo_top, zb),
                     (side * hb, cargo_top, zb), (side * ha, cargo_top, za), PAINT, (0.0, 1.0, 0.0))
                if ya > pickup_bed_floor + 1e-4 or yb > pickup_bed_floor + 1e-4:
                    # The cut edge of the panel over the wheel: close the lip between its outer and inner face.
                    quad((side * ha, ya, za), (side * hb, yb, zb), (side * (hb - rim_t), yb, zb),
                         (side * (ha - rim_t), ya, za), TRIM, (0.0, -1.0, 0.0))
        hw_f = bed_half(bed_z0)
        # Turn 772: the headboard has a thickness. Its outer paint face and its trim inner face were two quads in
        # one plane (back to back), so the two-sided renderer drew them at the same depth and the bed's front wall
        # came out as a fine red/grey lattice (the U-Jerk 069 and the Pickup 041 modelsheet). The inner face now
        # stands `head_t` into the bed and the top rim closes the gap.
        head_t = max(0.018, width * 0.040)
        quad((-hw_f, pickup_bed_floor, bed_z0), (hw_f, pickup_bed_floor, bed_z0), (hw_f, cargo_top, bed_z0),
             (-hw_f, cargo_top, bed_z0), PAINT, (0.0, 0.0, -1.0))
        quad((-hw_f + rim_t, pickup_bed_floor, bed_z0 + head_t), (hw_f - rim_t, pickup_bed_floor, bed_z0 + head_t),
             (hw_f - rim_t, cargo_top, bed_z0 + head_t), (-hw_f + rim_t, cargo_top, bed_z0 + head_t), TRIM,
             (0.0, 0.0, 1.0))
        quad((-(hw_f - rim_t), cargo_top, bed_z0 + head_t), (hw_f - rim_t, cargo_top, bed_z0 + head_t),
             (hw_f - rim_t, cargo_top, bed_z0), (-(hw_f - rim_t), cargo_top, bed_z0), PAINT, (0.0, 1.0, 0.0))
        # The bed's rear wall is the trim face inside; the tailgate is a separate hinged panel standing proud of it
        # with its own thickness, a top lip, two hinges and a handle.
        hw_r = bed_half(bed_z1)
        quad((-hw_r + rim_t, pickup_bed_floor, bed_z1), (hw_r - rim_t, pickup_bed_floor, bed_z1),
             (hw_r - rim_t, cargo_top, bed_z1), (-hw_r + rim_t, cargo_top, bed_z1), TRIM, (0.0, 0.0, -1.0))
        quad((-hw_r + rim_t, cargo_top, bed_z1), (hw_r - rim_t, cargo_top, bed_z1), (hw_r, cargo_top, bed_z1),
             (-hw_r, cargo_top, bed_z1), PAINT, (0.0, 1.0, 0.0))
        gate_t = max(0.024, width * 0.055)
        gate_half = max(0.02, hw_r - rim_t - 0.004)
        gate_y0 = pickup_bed_floor + 0.004
        gate_y1 = cargo_top - 0.004
        outer_z = bed_z1 + gate_t + 0.002
        box((0.0, (gate_y0 + gate_y1) * 0.5, bed_z1 + 0.002 + gate_t * 0.5),
            (gate_half * 2.0, gate_y1 - gate_y0, gate_t), PAINT)
        # The top lip runs from the gate's front face (bed_z1 + 0.002) to 5 mm past its outer face: it used to be
        # centred so its front face sat 3 mm inside the bed's inner wall, and the hinges/handle/ribs straddled the
        # gate's own face (paint/trim + chrome/paint, turn 408).
        lip_z0, lip_z1 = bed_z1 + 0.002, outer_z + 0.005
        box((0.0, cargo_top + 0.002, (lip_z0 + lip_z1) * 0.5),
            (gate_half * 2.0 + 0.012, 0.012, lip_z1 - lip_z0), PAINT)
        for side in (-1.0, 1.0):
            box((side * (gate_half - 0.022), gate_y0 + 0.016, outer_z + 0.0005 + 0.007),
                (0.022, 0.034, 0.014), CHROME)
        box((0.0, gate_y1 - 0.028, outer_z + 0.0005 + 0.005),
            (max(0.06, width * 0.20), 0.016, 0.010), CHROME)
        # The ribs stay between the hinges in x and below the handle in y (they ran through both of them, chrome/trim,
        # turn 408).
        rib_half = max(0.03, gate_half - 0.022 - 0.011 - 0.006)
        # The plate stands in the middle of the gate's face, so each rib leaves it a gap: the ribs and the plate
        # were laid over each other (car_lamp/car_trim, turn 446).
        rib_x_in = min(width * 0.24, 0.11) * 0.5 + 0.006
        for k in (0.28, 0.52):
            rib_y = lerp(gate_y0, gate_y1, k)
            if rib_half > rib_x_in + 0.012:
                for side in (-1.0, 1.0):
                    box((side * (rib_x_in + rib_half) * 0.5, rib_y, outer_z + 0.0005 + 0.0035),
                        (rib_half - rib_x_in, 0.010, 0.007), TRIM)
            else:
                box((0.0, rib_y, outer_z + 0.0005 + 0.0035), (rib_half * 2.0, 0.010, 0.007), TRIM)
        # The floor's ribs: thin raised strips across the bed, the dark lines the top-down sprite draws.
        rib_z0 = bed_z0 + (bed_z1 - bed_z0) * 0.10
        rib_z1 = bed_z1 - (bed_z1 - bed_z0) * 0.08
        for k in range(5):
            z = lerp(rib_z0, rib_z1, k / 4.0)
            # The rib is 34 mm long in z and has to fit the *narrowest* wall over its own length: `bed_wall_x` is
            # the wall's own chords (the quads it is built from), so neither end of the strip stands through the
            # paint where the bed tapers at the tail (car_paint/car_trim 14 on the U-Jerk, turn 772).
            rig_half = max(0.02, min(bed_wall_x(z - 0.017), bed_wall_x(z), bed_wall_x(z + 0.017)) - rim_t)
            # 1 mm clear of the bed floor: centred at +0.007 the rib's bottom face lay on the floor plane
            # (car_paint/car_trim on the U-Jerk, turn 442).
            box((0.0, pickup_bed_floor + 0.0075, z), (rig_half * 2.0, 0.013, 0.034), TRIM)
    if garbage_hopper:
        # The trough's sides and its tailgate. The lowered deck the container loft built between them is the floor,
        # so the truck's back is an open bin: a long truck with a rear-loader body instead of a van's flat tail.
        # The sprite (turn 811): the bin's interior is not the body's full width. Its dark ribbed trough spans
        # columns 17..55 of the 72-wide art (in columns 11..16 a bright rim rail runs along each side of it, the
        # body's paint outboard), so the walls' inner faces stand at the rail's inner edge — x 0.152 — and the flat
        # deck over them out to the body's own side is the art's rail and paint. The floor at hopper_floor reads the
        # same plan art, so the top-down view shows the drawing's ribbed interior.
        rail_in = max(0.02, width * 0.270)
        gate_t = max(0.028, width * 0.060)
        gate_z0 = cargo_end - gate_t

        def hopper_half(z):
            return max(0.02, half_width_at(z) * TUB_NARROW * 1.02)

        wall_zs = sorted(set([hopper_z + 0.0015] + [z for z in cargo_zs if hopper_z + 0.0015 < z < gate_z0 - 1e-6]
                             + [gate_z0]))
        wall_y0 = hopper_floor - 0.010
        for side in (-1.0, 1.0):
            for za, zb in zip(wall_zs, wall_zs[1:]):
                ha, hb = hopper_half(za), hopper_half(zb)
                quad((side * ha, wall_y0, za), (side * hb, wall_y0, zb),
                     (side * hb, cargo_top, zb), (side * ha, cargo_top, za), PAINT, (side, 0.0, 0.0))
                quad((side * rail_in, wall_y0, za), (side * rail_in, wall_y0, zb),
                     (side * rail_in, cargo_top, zb), (side * rail_in, cargo_top, za), TRIM,
                     (-side, 0.0, 0.0))
                quad((side * rail_in, cargo_top, za), (side * rail_in, cargo_top, zb),
                     (side * hb, cargo_top, zb), (side * ha, cargo_top, za), PAINT, (0.0, 1.0, 0.0))
            hw_f = hopper_half(hopper_z + 0.0015)
            quad((side * hw_f, wall_y0, hopper_z + 0.0015), (side * rail_in, wall_y0, hopper_z + 0.0015),
                 (side * rail_in, cargo_top, hopper_z + 0.0015), (side * hw_f, cargo_top, hopper_z + 0.0015),
                 TRIM, (0.0, 0.0, -1.0))
        # The tailgate: the container's own section (rounded top corner) over the last few centimetres.
        gate_cw = hopper_half(cargo_end)
        loft([(gate_z0, gate_cw, hopper_floor, cargo_top),
              (lerp(gate_z0, cargo_end, 0.5), gate_cw, hopper_floor, cargo_top),
              (cargo_end, gate_cw, hopper_floor, cargo_top)],
             cargo_material, cargo_scale, (), barrel=False)
        # The trough's floor is bare metal, so a plate inset inside the walls wears the sprite's own drawing of the
        # bin (rows 13..66: the ribbed dark interior): the plan art is a top-down projection, and the floor shows
        # exactly the drawing.
        _fl = [z for z in wall_zs if hopper_z + 0.002 - 1e-6 <= z <= gate_z0 + 1e-6]
        if len(_fl) >= 2:
            add_deck_plate([(z, -(rail_in - 0.002), rail_in - 0.002) for z in _fl],
                           lambda x, z: hopper_floor, PAINT, raise_top=0.004, columns=2)
        # The three lobes on the container's lid: the sprite draws them over rows 67..91 (columns 16..26, 30..40
        # and 44..54), i.e. the whole front half of the lid behind the cab — three rounded ridges along its length,
        # PAINT so the plan art gives each the drawing's own highlight.
        lobe_z0 = length * 0.5 - 91.0 / float(art_h) * length
        lobe_z1 = length * 0.5 - 67.0 / float(art_h) * length
        lobe_half = 5.0 * cell_x
        if lobe_z0 > cargo_start + 0.004 and lobe_z1 < hopper_z - 0.004:
            for lobe_x in (-14.0 * cell_x, 0.0, 14.0 * cell_x):
                add_roof_lobe(lobe_x, lobe_half, max(0.020, width * 0.055), lobe_z0, lobe_z1, cargo_top, PAINT)
    if kind == "tow":
        # The boom: a wedge rising from the bed towards the rear.
        z_front = cargo_start + length * 0.10
        z_back = cargo_end - length * 0.14
        top_front = cargo_top + 0.04
        top_back = cargo_top + car_height * 0.42
        half = max(0.02, half_width_at(0.0) * TUB_NARROW * 0.16)
        for side in (-1.0, 1.0):
            x = side * half
            tri((x, cargo_top, z_front), (x, cargo_top, z_back), (x, top_back, z_back), TRIM, (side, 0.0, 0.0))
            quad((x, cargo_top, z_front), (x, top_front, z_front + (z_back - z_front) * 0.2),
                 (x, top_back, z_back), (x, cargo_top, z_back), TRIM, (side, 0.0, 0.0))
        quad((-half, top_front, z_front + (z_back - z_front) * 0.2), (half, top_front, z_front + (z_back - z_front) * 0.2),
             (half, top_back, z_back), (-half, top_back, z_back), TRIM, (0.0, 1.0, 0.0))

    lamp_y = base + (car_height - base) * 0.26

    # The bars go in first so the nose lamps and the grille stand above a tall front bar: the cab-over truck's
    # lamp domes and grille slab poked through the bar's bulge (bumper/lamp + bumper/trim, turn 416).
    bumper_bars = add_simple_bumpers(car_height, 0.14)
    front_bar_top = bar_top(bumper_bars, -1.0)
    if lamp_y - 0.012 < front_bar_top + 0.004:
        lamp_y = front_bar_top + 0.022
    # A cab-over's front tyre reaches under the nose: its crown stands ahead of the nose plane (the Box Truck's by
    # 4 cm), and a headlamp dome at the nose sat inside the tyre once the wheel was seated on the narrower bonnet's
    # flank (wheel check, car 007, turn 507). The lens moves up to stand above the crown there.
    if z_front_wheel - wheel_radius < -length * 0.5:
        _dz = abs(z_front_wheel + length * 0.5)
        _crown = wheel_radius + math.sqrt(max(0.0, wheel_radius ** 2 - min(wheel_radius, _dz) ** 2))
        lamp_y = max(lamp_y, _crown + max(0.022, width * 0.05) * 0.5 + 0.0012)
    def pickup_rear_lamps():
        # The tailgate's outer face is the pickup's tail: the fallback corner domes stood on the loft's last
        # station, inside the gate and through the rear bar (bumper/lamp_rear, lamp/paint, turn 446). Two domes on
        # the gate, in the band between the ribs' top and the lip, clear of the hinges and the handle.
        dome_w = min(0.055, max(0.028, gate_half * 0.30))
        dome_h = max(0.016, min(0.024, (gate_y1 - 0.001) - (lerp(gate_y0, gate_y1, 0.52) + 0.008)))
        dome_y = (gate_y1 - 0.001 + lerp(gate_y0, gate_y1, 0.52) + 0.008) * 0.5
        for side in (-1.0, 1.0):
            lamp_dome((side * (gate_half - 0.004 - dome_w * 0.5), dome_y, outer_z),
                      dome_w, dome_h, 0.012, LAMP_REAR, face=1.0)

    rear_lamp_y = max(lamp_y, bar_top(bumper_bars, 1.0) + 0.002 + max(0.022, width * 0.05) * 0.5)
    add_lamps(lamp_y, size_frac=0.14, rear_lamp_y=rear_lamp_y,
              rear_hook=(pickup_rear_lamps if kind == "pickup" else None),
              front_hook=(lambda: None) if style == "fire" else None)

    rocker_z0 = max(cab_start + 0.03, z_front_wheel + arch_radius + 0.012)
    rocker_z1 = min(cab_end - 0.03, z_rear_wheel - arch_radius - 0.012)
    add_rocker_strip(flank, rocker_z0, rocker_z1, base + (cab_top - base) * 0.07,
                     max(0.012, (cab_top - base) * 0.045), bottom=body_wall_bottom,
                     zs=[r[0] for r in (cab_used or ())] + [r[0] for r in (cargo_used or ())])
    add_arch_lips(flank, arches if cargo_arches else arches[:1], width,
                  zs=(list(bed_zs) + [r[0] for r in (cab_used or ()) if r[0] < z_front_wheel]
                      + [r[0] for r in (cargo_used or ()) if r[0] < z_front_wheel]),
                  flank_plain=flank_plain)
    if style == "fire":
        # The body's side (the user's reference sheet, turn 793: SIDE EQUIPMENT LOCKERS & GROUND LADDERS): the
        # cargo flank carries a row of equipment lockers between the cab and the rear arch — vertical gaps, a belt
        # seam under the deck edge and a chrome handle on each door — and a ground ladder hung along the top of the
        # flank over the rear arch: two chrome rails with rungs between them. The sprite's flank is its rim band
        # (plain paint), so the lockers are seams and handles on the paint, not a second texture.
        # The lockers start behind the front arch: the cargo loft's first quarter shares the front wheel's opening.
        # Everything stands on the wall's straight part: the cargo section's top corner arc reaches 0.135 down from
        # the deck edge, and a plate that ran into it was refined into needle rows there.
        _wall_top = cargo_top - min(max(0.02, max(smoothed) * TUB_NARROW) * 0.45, (cargo_top - base) * 0.45) - 0.010
        # Turn 981: 1.2 mm of stand-off on the lockers' flank read. The cargo's first loft quad chords straight
        # across the outline's one-row step at the cab seam (15 mm of half width in 8 mm of z with the dense
        # outline), so `flank` reads that chord a fraction of a millimetre under the paint its quad stands on — the
        # last locker seam's ground skirt (0.8 mm) sat inside it (car_paint/car_trim, 8 pairs).
        _side_flank = lambda z, y: flank(z, y, outer=True) + 0.0012
        _lock_z0 = max(cargo_start + length * 0.010, z_front_wheel + arch_radius + 0.018)
        _lock_z1 = z_rear_wheel - arch_radius - 0.014
        _lock_y0 = base + (cargo_top - base) * 0.20
        _lock_y1 = _wall_top - (cargo_top - base) * 0.24
        _lock_zs = [r[0] for r in (cargo_used or ())]
        _lock_seam = max(0.006, length * 0.0035)
        _lockers = 4
        add_rocker_strip(_side_flank, _lock_z0, _lock_z1, _lock_y1 + 0.004, 0.014, material=TRIM, offset=0.0018,
                         zs=_lock_zs)
        for k in range(_lockers + 1):
            zc = lerp(_lock_z0, _lock_z1, k / float(_lockers))
            for side in (-1.0, 1.0):
                add_flank_plate(_side_flank, side, zc, _lock_seam, (_lock_y0 + _lock_y1) * 0.5,
                                _lock_y1 - _lock_y0, TRIM, proud=0.0030, ground=0.0008, zs=_lock_zs)
            if k < _lockers:
                hz = lerp(_lock_z0, _lock_z1, (k + 0.12) / float(_lockers))
                for side in (-1.0, 1.0):
                    add_flank_plate(_side_flank, side, hz, max(0.024, length * 0.015), _lock_y1 - 0.014,
                                    max(0.010, length * 0.006), CHROME, proud=0.0042, ground=0.0010, zs=_lock_zs)
        # The ladder: rails at two heights over the rear arch (their y clear the arch's top), rungs every ~9 cm.
        _lad_z0 = z_rear_wheel - arch_radius + 0.030
        _lad_z1 = cargo_end - length * 0.045
        _lad_y0 = _lock_y1 + 0.045
        _lad_y1 = min(_wall_top - 0.014, _lad_y0 + 0.042)
        if _lad_z1 - _lad_z0 > length * 0.10 and _lad_y1 > _lad_y0 + 0.02:
            for yy in (_lad_y0, _lad_y1):
                add_rocker_strip(_side_flank, _lad_z0, _lad_z1, yy, 0.011, material=CHROME, offset=0.0030,
                                 zs=_lock_zs)
            _rungs = max(3, int((_lad_z1 - _lad_z0) / max(0.06, length * 0.055)))
            for k in range(_rungs + 1):
                zc = lerp(_lad_z0 + 0.008, _lad_z1 - 0.008, k / float(_rungs))
                for side in (-1.0, 1.0):
                    add_flank_plate(_side_flank, side, zc, 0.010, (_lad_y0 + _lad_y1) * 0.5,
                                    (_lad_y1 - _lad_y0) + 0.008, CHROME, proud=0.0044, ground=0.0012, zs=_lock_zs)
    door_flank = lambda z, y: max(flank(z, y, outer=True), max(0.02, half_width_at(z) * TUB_NARROW))
    add_door_handles(door_flank, cab_belt - (cab_belt - base) * 0.16)
    add_door_seams(lambda z, y: flank(z, y, outer=True), base + (cab_belt - base) * 0.24,
                   cab_belt - (cab_belt - base) * 0.04, offset=0.0030,
                   top=body_wall_top, bottom=body_wall_bottom)
    mirror_z = hood_end + (screen_end - hood_end) * 0.25
    add_mirrors(lambda z, y: mirror_base(flank, z, y), mirror_z,
                cab_belt + (cab_win_top - cab_belt) * 0.12)
    # The marker follows the wall before the wheel arch lifted its rings (`flank_plain`), as the arch lip does: a
    # ring the arch lifted has its wall starting higher up, and the bilinear quad between a lifted and an unlifted
    # ring leans inwards — the marker read 3 mm narrow there and its inner face cut the clipped wall (the Fire
    # Truck's rear marker, car_lamp_rear/car_paint, turn 507).
    add_side_markers(lambda z, y: max(flank(z, y, outer=True), flank_plain(z, y)), lamp_y, stations_z[0],
                     stations_z[-1])
    if style != "fire":
        # The fire engine wears the chrome-barred grille of `add_van_nose` instead (its block below).
        add_front_grille(flank, stations_z[0], lamp_y, clear_above=bar_top(bumper_bars, -1.0), top=cab_top_at)
    if kind == "pickup":
        # On the tailgate's own face, between its bottom edge and the handle (the generic plate stood on the
        # loft's last station, inside the gate: lamp/paint, turn 446).
        _ph = max(0.014, min(min(0.030, max(0.018, width * 0.050)),
                             gate_y1 - 0.028 - 0.008 - gate_y0 - 0.004))
        box((0.0, gate_y0 + 0.002 + _ph * 0.5, outer_z + 0.0005 + 0.005),
            (min(width * 0.24, 0.11), _ph, 0.010), LAMP)
    else:
        add_plate(stations_z[-1], base + (car_height - base) * 0.30, face=1.0,
                  clear_above=bar_top(bumper_bars, 1.0))
    add_exhaust(flank, stations_z[-1], side=1.0,
                bumper=(bumper_bars.get(1.0) or (0.0, 0.0)) + (0.028 * 0.62,))
    add_wheels(radius_scale=wheel_scale, with_liner=True, arch=arch_radius)
    if style == "fire":
        # The hose bed lies on the body's roof, not over the cab; the twin orange pods and the siren are on the
        # cab's own roof (turn 793: the sprite draws them there, not one beacon on the deck).
        add_roof_extras(cargo_top, cargo_start, cargo_end, max(0.02, width * 0.35))
        add_fire_cab_roof(cab_top, screen_end, cab_end)
        # The nose (the reference sheet: a tall chrome-barred grille between two big round headlamps, over the
        # chrome bumper), on the bonnet's front face from the bumper's top edge to the deck line.
        add_fire_nose(stations_z[0], bar_top(bumper_bars, -1.0) + 0.010, cab_top_at(stations_z[0]) - 0.012,
                      lambda y: flank(stations_z[0] + 0.006, y))
        # The water cannon: the game attaches its own sprite (water_cannon_114) to this truck and turns it with
        # SPECIAL+left/right or the twin-stick aim. The model carries it as rotating geometry — the base
        # (car_paint_turret) sets the pivot, the nozzle (car_chrome_turret) swings with it — standing in the pump
        # panel's round housing the sprite draws at art rows 132..147 (z -0.129 of this body).
        cannon_z = length * 0.5 - 139.5 / float(art_h) * length
        ped_r = min(0.060, (8.0 / float(art_w)) * width + 0.010)
        # The housing: a chrome ring (a taper) with a dark well standing on its cap, so nothing cuts the ring's own
        # face; the turret's base then stands on the well.
        tube((0.0, cargo_top + 0.0006, cannon_z), (0.0, cargo_top + 0.016, cannon_z), ped_r, CHROME,
             sides=14, radius_end=ped_r * 0.90)
        tube((0.0, cargo_top + 0.0166, cannon_z), (0.0, cargo_top + 0.0200, cannon_z), ped_r * 0.66, TRIM,
             sides=12)
        cannon_y = cargo_top + 0.0204
        cannon_r = max(0.022, width * 0.062)
        tube((0.0, cannon_y, cannon_z), (0.0, cannon_y + cannon_r * 1.9, cannon_z), cannon_r, TURRET_PAINT,
             sides=10, radius_end=cannon_r * 0.86)
        # The nozzle leaves the base tube's outer wall (its axis ran from the base's centre line through the base
        # tube's wall) and reaches forward over the pump panel.
        tube((0.0, cannon_y + cannon_r * 1.30, cannon_z - cannon_r - 0.001),
             (0.0, cannon_y + cannon_r * 1.30, cannon_z - length * 0.135), cannon_r * 0.46, TURRET_CHROME,
             sides=8)
        # The rear step and the two couplers (the reference sheet: DUAL REAR COUPLERS & STEP BUMPER): a chrome
        # platform over the rear bar, the couplers' caps on the tail wall above the plate and the lamps.
        _bar_y, _bar_h = bumper_bars.get(1.0, (0.0, 0.0))
        _step_top = _bar_y + _bar_h * 0.5 + 0.014
        # Turn 981: the measured rear bumper bar is taller than the default one (0.11 of the art's length against
        # 0.14 of the body height), so the step plate rose into the measured tail lamps (car_chrome/car_lamp_rear,
        # 40 pairs). The plate stays just under the lamps: it is the same chrome as the bar it stands on.
        _step_top = min(_step_top, rear_lamp_y - max(0.022, width * 0.05) * 0.5 - 0.001)
        _step_z0, _step_z1 = cargo_end + 0.0008, cargo_end + 0.052
        _step_half = min(0.215, flank(cargo_end - 0.02, cargo_top * 0.5, outer=True) * 0.90)
        box((0.0, _step_top - 0.006, (_step_z0 + _step_z1) * 0.5), (_step_half * 2.0, 0.012,
                                                                  _step_z1 - _step_z0), CHROME)
        for side in (-1.0, 1.0):
            # A bracket from the step down into the bar (the bar is chrome too now, so it is one solid piece).
            box((side * _step_half * 0.52, _bar_y + _bar_h * 0.42, _step_z0 + 0.012),
                (0.030, 0.026, 0.022), CHROME)
            cx = side * min(0.115, flank(cargo_end, cargo_top * 0.6, outer=True) * 0.46)
            cy = base + (cargo_top - base) * 0.52
            tube((cx, cy, cargo_end + 0.0006), (cx, cy, cargo_end + 0.013), 0.026, CHROME, sides=10,
                 radius_end=0.021)
            tube((cx, cy, cargo_end + 0.0136), (cx, cy, cargo_end + 0.0170), 0.013, TRIM, sides=8)
    else:
        add_roof_extras(cab_top, screen_end, cab_end, max(0.02, width * 0.35))
    # The roof the measured roof ornaments rest on: the cab's own top on a pickup (cargo_top is the bed rim, and an
    # ornament laid there sat inside the cab's back wall — car_chrome/car_trim on the U-Jerk, turn 442), the cargo
    # deck on the fire truck.
    return max(cab_top, cargo_top)


def build_tractor():
    """The Truck Cab: an American conventional semi tractor — the long hood and grille up front, the cab and its
    sleeper behind it, and the bare chassis over the twin rear axles with the fifth wheel on top. The trailer is a
    separate car in the game (Container/Tanker/Transporter), so the back of this one is flat and empty."""
    prof = spec.get("profile") or {}
    # The cap keeps the tallest cabs under one map block (a storey is 1.0 cell): a truck cab that reaches it clips
    # into the underside of a footbridge or an overpass deck.
    car_height = clamp(prof.get("height", 1.04) * width * 1.05, 0.28, 0.74)
    wheel_radius = car_wheel_radius(1.10)
    tire = max(0.035, width * 0.085)
    sill = base + (car_height - base) * prof.get("sill", 0.0)

    belt = base + (car_height - base) * prof.get("belt", 0.50)
    BODY.belt_line = belt
    win_top = base + (car_height - base) * prof.get("win_top", 0.80)

    BODY.window_top = win_top
    hood_top = base + (car_height - base) * prof.get("hood_top", 0.56)
    frame_y = base + (car_height - base) * 0.07
    fender_y = base + wheel_radius * 2.0 + 0.022
    z_nose = stations_z[0]
    z_tail = stations_z[-1]

    # The sprite's own measured screens (tools/cars/spritescan.py sections): the windscreen band is the front of the cab and the
    # rear window band its back, so the cab stands where the art draws it and the bonnet ends where it starts.
    glass = spec.get("glass") or {}
    art_rows = float(art_h)
    ws_rows = glass.get("windscreen") or []
    rw_rows = glass.get("rear_window") or []
    # The band can open on the cowl rows before the pane: a truck cab's band is 12 rows tall while the glass is only
    # its rear 5 (spritescan._glass_band glass_rows). The rake stands on the pane's own rows, or the bonnet stops a
    # hand's width too early and the screen sits on the cowl.
    ws_glass_rows = (glass.get("windscreen_band") or {}).get("glass_rows") or [0, 0]
    ws_pane0 = ws_glass_rows[0] if ws_glass_rows[1] > ws_glass_rows[0] else (ws_rows[0] if ws_rows else 0)
    ws_pane1 = ws_glass_rows[1] if ws_glass_rows[1] > ws_glass_rows[0] else None
    hood_end_z = z_nose + length * (ws_pane0 / art_rows if ws_rows else 0.36)

    # The long hood in front of the cab, tapering towards the grille. It ends where the cab starts (the measured
    # windscreen), so moving the cab does not leave the bonnet running through it.
    # The cab starts where the hood ends (its measured windscreen), or earlier when a door span reaches in front of
    # it: computed here so the hood's rear cap can be left out when the cab's own front cap stands in its plane
    # (two caps face to face in one plane, turn 522).
    cab_front = hood_end_z
    cab_back = z_nose + length * (rw_rows[1] / art_rows if rw_rows else 0.74)
    side_doors = [span for span in DOORS if span.get("side") and not span.get("rear")]
    if side_doors:
        cab_front = min(cab_front, min(span["z0"] for span in side_doors) - length * 0.012)
        cab_back = max(cab_back, max(span["z1"] for span in side_doors) + length * 0.018)
    cab_span = max(0.05, cab_back - cab_front)
    hood = [(z_nose + 0.008, width * 0.35, frame_y + 0.03, hood_top - 0.05),
            (lerp(z_nose, hood_end_z, 0.45), width * 0.37, frame_y + 0.03, hood_top - 0.01),
            (hood_end_z, width * 0.40, frame_y + 0.03, hood_top)]
    loft(hood, lambda z, y, n, band, x=0.0: PAINT, 0.88, barrel=False,
         cap_rear=cab_front < hood_end_z - 0.0002)
    def hood_top_at(z):
        pts = [(z_nose + 0.008, hood_top - 0.05), (lerp(z_nose, hood_end_z, 0.45), hood_top - 0.01),
               (hood_end_z, hood_top)]
        if z <= pts[0][0]:
            return pts[0][1]
        for (za, ya), (zb, yb) in zip(pts, pts[1:]):
            if z <= zb:
                return lerp(ya, yb, (z - za) / max(1e-9, zb - za))
        return pts[-1][1]


    BODY.deck_surface = hood_top_at

    # Grille with its chrome bars, and the chrome front bumper. The slab's back stands on the hood's front cap
    # (z_nose + 0.008) instead of reaching 4 mm into the hood, and the bars stand proud of the slab's face: before,
    # the slab cut the cap and the bars lay hidden inside the slab (turn 407).
    grille_h = hood_top - frame_y - 0.07
    grille_z = z_nose + 0.008
    # Narrower than the headlamps that flank it (they sit at ~0.72 of the nose's half width): the old 0.50/0.48 of
    # the width ran through the lamps (car_chrome/car_lamp, turn 407).
    box((0.0, frame_y + 0.04 + grille_h * 0.5, grille_z - 0.010),
        (width * 0.42, grille_h, 0.020), CHROME)
    for i in range(3):
        box((0.0, frame_y + 0.04 + grille_h * (0.25 + 0.25 * i), grille_z - 0.023),
            (width * 0.36, 0.010, 0.006), TRIM)
    curved_bumper(-1.0, min(width * 0.47, outline_half_at(z_nose + length * 0.03)), frame_y + 0.035, 0.065, 0.036,
                  CHROME)

    # The cab, with the sleeper behind the doors and a flat back wall. It used to be fixed at 36%..74% of the length,
    # which left the cab longer than the sprite draws it and the chassis behind it a stub — the sprite's cab sits at
    # ~22%..56% (windscreen start .. rear window end) and the bare frame fills the rest.
    cab_bottom = frame_y + 0.01

    # Chassis rails behind the cab only: nothing hides them there (they used to run the whole length straight
    # through the hood's and the cab's caps).
    for side in (-1.0, 1.0):
        rail_z0 = cab_back + 0.003
        rail_z1 = length * 0.47
        box((side * width * 0.22, frame_y + 0.04, (rail_z0 + rail_z1) * 0.5),
            (0.036, 0.075, max(0.02, rail_z1 - rail_z0)), TRIM)

    # Front fenders over the steering wheels: rounded mudguard rails ending at the cab's front face (they used to
    # run into the cab): the paint mudguard over the wheel and a trim drum on the cab's own flank behind it.
    # The sprite draws the truck's whole outline as one full-width rectangle (sprite 57/58: 80 px of 80 from the
    # tail to the grille), so the rail runs on to the nose (it stopped 1.75 wheel radii ahead of the axle, leaving
    # the front 20 px narrower than the art) and its outer face is at 0.985 of the outline — the wheel band the art
    # draws beside the bonnet (turn 623).
    fend_z1 = cab_front - 0.003
    for side in (-1.0, 1.0):
        fz0 = min(z_front_wheel - wheel_radius * 1.75, z_nose + 0.004)
        fz1 = min(z_front_wheel + wheel_radius * 1.75, fend_z1)
        if fz1 - fz0 > 0.012:
            outline_rail(side * width * 0.4275, fz0, fz1, width * 0.065, fender_y - 0.024,
                         fender_y + 0.022, PAINT)
    # Conventional truck cab: the windscreen rakes up from the bonnet to the top of the screen, and the roof (with
    # its own rounded front) stands a little higher behind it. The screen's own rows are the sprite's pane rows, so
    # the bonnet ends where the art ends it; the top sits under the roof instead of reaching it, or the screen is a
    # wall from the bonnet to the roof (the user: the truck's screen was too tall and too narrow).
    screen_end = ((z_nose + length * (ws_pane1 / art_rows)) if ws_pane1 is not None
                  else cab_front + cab_span * 0.14)
    screen_end = clamp(screen_end, cab_front + cab_span * 0.06, cab_back - cab_span * 0.10)
    ws_top = base + (car_height - base) * prof.get("win_top", 0.82) * 1.04
    roof_front = min(cab_back, screen_end + cab_span * 0.16)
    cowl_top = hood_top - 0.01

    def cab_top_at(z):
        if z <= screen_end:
            t = clamp((z - cab_front) / max(1e-6, screen_end - cab_front), 0.0, 1.0)
            return lerp(cowl_top, ws_top, t * t * (3.0 - 2.0 * t))
        if z <= roof_front:
            t = clamp((z - screen_end) / max(1e-6, roof_front - screen_end), 0.0, 1.0)
            return lerp(ws_top, car_height, t * t * (3.0 - 2.0 * t))
        return car_height

    def cab_factor(t):
        return 0.42 + 0.03 * min(1.0, t / 0.12) - 0.02 * max(0.0, (t - 0.88) / 0.12)

    zs = {cab_front, screen_end, roof_front, cab_back}
    for i in range(9):
        zs.add(lerp(cab_front, cab_back, i / 8.0))
    for span in side_doors:
        for edge in (span["z0"], span["z1"]):
            if cab_front < edge < cab_back:
                zs.add(edge)
    cab = []
    for z in sorted(zs):
        t = (z - cab_front) / max(1e-6, cab_span)
        cab.append((z, width * cab_factor(t), cab_bottom, cab_top_at(z)))

    cab_has_sill = "sill" in prof and prof["sill"] > 0.0
    glass_band = 1 if cab_has_sill else 0

    def cab_material(z, y, n, band, x=0.0):
        # The cab is paint (the sprite's texture goes on it); its side windows are panels of their own laid on the
        # cab flank (after the loft), the door panes hung on the doors.
        if cab_has_sill and y <= sill + 1e-4 and band < 0:
            return TRIM
        side = abs(n.x) > 0.38
        span = door_at(n.x, z) if side else None
        # The whole door, sill to the window band's top (the band above the belt is the door's own frame, turn 930).
        if side and span is not None and cab_bottom + 0.01 <= y <= win_top + 1e-3:
            return DOOR_FIRST + span["index"]
        return PAINT

    tractor_levels = (sill, belt, win_top) if cab_has_sill else (belt, win_top)
    cab_sections = []
    cab_used = loft(cab, cab_material, 0.92, extra_levels=tractor_levels, barrel=False,
                    sections_out=cab_sections)

    def cab_half_at(z):
        t = clamp((z - cab_front) / max(1e-6, cab_span), 0.0, 1.0)
        return width * cab_factor(t)

    def tractor_section_of(station):
        half, y_bottom, y_top = station[1], station[2], station[3]
        radius = min(half * 0.45, (y_top - y_bottom) * 0.45)
        return rounded_section(half, y_bottom, y_top, radius, 0.92, arc=6, extra_levels=tractor_levels,
                               barrel=False)

    cab_sections = cab_sections or [tractor_section_of(r) for r in (cab_used or [])]
    cab_ring_z = [r[0] for r in (cab_used or [])]

    # The cab's dark inside behind the cut-out doors (turn 834, plan P3): the three-box, one-box, cab-box and beetle
    # bodies all carry this shell — the tractor had none, so through an open door the hull showed straight through
    # its own closed backfaces. The door now carries its window band (turn 930), so the road the opening takes runs
    # up to the window top: the ceiling follows the cab's own lid, read at the shell's own width.
    if side_doors:
        _t_z0 = min(span["z0"] for span in side_doors)
        _t_z1 = max(span["z1"] for span in side_doors)
        _t_half = max(0.02, width * max(cab_factor(0.0), cab_factor(1.0), cab_factor(0.5)) * 0.84)

        def _t_ceil(z):
            t = cab_top_at(z) - 0.012
            for _ in range(2):
                w = max(0.02, min(_t_half, loft_surface_half(cab_used, cab_sections, z, t) * 0.97))
                lid = loft_lid_y(cab_used or (), cab_sections, z, w)
                if lid is not None:
                    t = min(t, lid - 0.012)
            return max(cab_bottom + 0.05, t)

        _t_top = min(win_top - 0.004, min(cab_top_at(lerp(_t_z0, _t_z1, k / 6.0)) for k in range(7)) - 0.020)
        door_interior(_t_z0, _t_z1, _t_half, cab_bottom + (belt - cab_bottom) * 0.06, _t_top, top_at=_t_ceil,
                      half_at=cab_half_at,
                      bottom_at=lambda z: loft_bottom_at(cab_used, z), breaks=cab_ring_z)

    # The cab's side windows: a layer of its own on the cab flank — each door carries its pane, and the cab's
    # window band outside a door gets the cab's own glass.
    side_y0 = belt + (win_top - belt) * 0.06
    side_y1 = win_top - (win_top - belt) * 0.10
    for side in (1.0, -1.0):
        covered = []
        for sp in side_doors:
            if sp["side"] * side <= 0.0:
                continue
            z0, z1 = max(sp["z0"], cab_front), min(sp["z1"], cab_back)
            if z1 - z0 < length * 0.02:
                continue
            margin = max(0.010, (z1 - z0) * 0.12)
            radius = min(max(0.012, (side_y1 - side_y0) * 0.30), (z1 - z0) * 0.18)
            add_side_glass_panel(cab, tractor_section_of, z0, z1, side_y0, side_y1, margin, radius, side,
                                 DOOR_GLASS_FIRST + sp["index"])
            covered.append((z0, z1))
        # The cab's window band outside a door gets no pane: it was an invented window on the flank stretch beside
        # the door (turn 419) — the doors carry every window the cab has.

    ws_half_frac, ws_corner_f, ws_corner_r, ws_half_f, ws_half_r = glass_band_params(glass, "windscreen_band")
    if ws_half_frac <= 0.0:
        ws_half_frac = 0.82
    ws_span = screen_end - cab_front
    ws_z0 = cab_front + ws_span * 0.08
    ws_z1 = cab_front + ws_span * 0.96

    def tractor_screen_allow(z):
        span = max(1e-4, ws_z1 - ws_z0)
        # The band's half is a fraction of the *sprite's* half width (the silhouette the stations are measured
        # from), not of the cab's: the cab is narrower than the body over the fenders, and reading the fraction
        # against the cab made the truck's screen two thirds of the width the art draws (a narrow slot on a tall
        # face). It is still capped just inside the cab, so the pane never reaches past the pillars.
        half_x = min(band_half_at(ws_half_frac, ws_half_f, ws_half_r, (z - ws_z0) / span) * 0.5 * width,
                     cab_half_at(z) * 0.94)
        allow = half_x
        if ws_corner_f > 0.001:
            allow = min(allow, glass_round_allow(half_x, min(ws_corner_f * span, half_x * 0.60), z - ws_z0, span))
        if ws_corner_r > 0.001:
            allow = min(allow, glass_round_allow(half_x, min(ws_corner_r * span, half_x * 0.60), ws_z1 - z, span))
        return allow

    ws_warp = screen_bow_warp(ws_z0, ws_z1)
    # A split windscreen (the Truck Cab SX's) is two panes either side of the painted pillar, not one sheet with a
    # bar on it (turn 527).
    ws_split = split_pillar_half(glass) if glass.get("windscreen_split") else 0.0
    add_screen_glass_panel(cab, tractor_section_of, ws_z0, ws_z1, tractor_screen_allow, GLASS, ws_warp, follow=True,
                           split=ws_split)
    # The cab's rear window: a top-down sprite cannot draw a pane on the cab's back wall (the band the game's table
    # puts there is blank in the art on both tractor cabs), so it is the guessed pane the user allowed in turn 592
    # ("jeśli nie widać szyby to można zgadywać, że jakaś jest poza train i box"): a rounded pane between the belt
    # and the window top, 0.72 of the cab's half width when the art measured no band.
    rw_half_frac, rw_corner_f, rw_corner_r, _rw_hf, _rw_hr = glass_band_params(glass, "rear_band")
    if rw_half_frac <= 0.0:
        rw_half_frac = 0.72
    rw_y0 = lerp(belt, win_top, 0.12)
    rw_y1 = lerp(belt, win_top, 0.94)
    rw_half_x = rw_half_frac * 0.92 * cab_half_at(cab_back)
    rw_radius = min(rw_half_x * 0.32, (rw_y1 - rw_y0) * 0.30)
    add_flat_glass_pane(-rw_half_x, rw_half_x, rw_y0, rw_y1, cab_back, rw_radius, GLASS, 1.0)
    # Roof marker lights and the two chrome exhaust stacks behind the cab.
    for side in (-1.0, 1.0):
        tube((side * width * 0.36, cab_bottom + (car_height - cab_bottom) * 0.25, cab_back + 0.025),
             (side * width * 0.36, car_height + 0.05, cab_back + 0.025), 0.021, CHROME, sides=6)
    for i in range(5):
        box(((i - 2) * width * 0.13, car_height + 0.012, screen_end + cab_span * 0.06),
            (width * 0.09, 0.018, 0.024), LAMP)

    def cab_flank(z, y):
        return loft_surface_half(cab_used, cab_sections, z, y)

    # Fuel tanks on the cab's own flank (drums standing on the wall: the tubes centred at width*0.40 ran through the
    # cab's side), the fifth wheel over the tandem axles, rear mudguards.
    tank_y = frame_y + (car_height - frame_y) * 0.20
    tank_r = 0.048
    tank_z0 = max(z_front_wheel + length * 0.10, cab_front + 0.006)
    tank_z1 = min(z_rear_wheel - length * 0.14, cab_back - 0.001)
    # a trim step behind the front wheel on the cab's flank too (the old trim rail sat inside the cab)
    step_z0, step_z1 = clamp(z_front_wheel + wheel_radius * 1.25, cab_front + 0.004, cab_back - 0.02), \
        clamp(z_front_wheel + wheel_radius * 2.15, cab_front + 0.02, cab_back - 0.012)
    tank_z0 = max(tank_z0, step_z1 + 0.004)
    def cab_wall_line(z):
        return loft_wall_points(cab_used, cab_sections, z)

    def drum_depth(y):
        """A flank drum's depth at z: out to the sprite's own outline wherever the art is wider than the cab's flank
        (the fuel tank's rows read 40-42 art px against the cab's 37.8, and the art narrows again at the cab's back),
        and flush where the outline stands inside the flank — the 1.5 mm floor keeps a skin instead of a zero-width
        quad. A fixed 12 mm bump (turn 623) stood 1.4 art px proud of the waist and short of the widest rows."""
        return lambda z: max(0.0015, outline_half_at(z) * OUTLINE_FRAC - abs(cab_flank(z, y)) - 0.0005)

    # The tank stands over the doorway on both sides (the door runs from the sill to the window top), so the quads
    # that cross a door take that door's material and swing with it: the drum keeps its silhouette and the open
    # doorway shows the cab's dark inside instead of a tank hanging in the air (turn 932).
    tank_zs = list(cab_ring_z)
    for span in side_doors:
        for edge in (span["z0"], span["z1"]):
            if tank_z0 + 1e-4 < edge < tank_z1 - 1e-4:
                tank_zs.append(edge)

    def tank_material(side):
        def material(z):
            span = door_at(side, z)
            return CHROME_DOOR_FIRST + span["index"] if span is not None else CHROME
        return material

    for side in (-1.0, 1.0):
        add_flank_drum(cab_flank, side, tank_z0, tank_z1, tank_y, tank_r, drum_depth(tank_y),
                       tank_material(side), steps=6, zs=tank_zs, poly=cab_wall_line)
        add_flank_drum(cab_flank, side, step_z0, step_z1, fender_y - 0.025, 0.019, drum_depth(fender_y - 0.025),
                       TRIM, steps=2, zs=cab_ring_z, poly=cab_wall_line)
    tandem = (z_rear_wheel - length * 0.10, z_rear_wheel + length * 0.10)
    # The chassis deck over the tandem axles ran from the middle of the tandem to the tail only, and 0.62 of the
    # width: the sprite fills the whole rectangle from the cab's back to the tail (rows 0..53 are 80 px wide, laid
    # over the frame and the fifth wheel), so the deck starts behind the cab and reaches the fender rails at 0.70 of
    # the width (a wider deck crossed the rails: 76 paint/trim pairs). The rear fender rail starts behind the cab too
    # (it began 1.1 wheel radii ahead of the front tandem axle, leaving the 6 rows behind the cab 40 px wide against
    # the art's 80), with its outer face at 0.985 of the outline (turn 623).
    _deck_z0, _deck_z1 = cab_back + 0.004, min(z_tail - 0.005, tandem[1] + length * 0.08)
    box((0.0, frame_y + (car_height - frame_y) * 0.19, (_deck_z0 + _deck_z1) * 0.5),
        (2.0 * rail_inner(width * 0.4275, width * 0.065), 0.032, _deck_z1 - _deck_z0), TRIM)
    guard_front = min(tandem[0] - wheel_radius * 1.1, cab_back + 0.001)
    guard_back = z_tail - 0.005
    for side in (-1.0, 1.0):
        outline_rail(side * width * 0.4275, guard_front, guard_back, width * 0.065,
                     fender_y - 0.020, fender_y + 0.020, PAINT)

    lamp_y = base + (car_height - base) * 0.24
    # The tractor's tall chrome grille stands on the nose's centre line (width*0.42 wide): the headlamps flank it.
    add_lamps(lamp_y, size_frac=0.12, grille_half=width * 0.21)

    # The handle sits on the cab's own door wall, not on the plan's outline: the tractor's cab is narrower than the
    # hull plan (0.42 of the width), so the max with the plan hung the handle 35 mm off the door in the air — the
    # same fault the mirror had (turn 507).
    door_flank = lambda z, y: cab_flank(z, y)
    add_door_handles(door_flank, belt - (belt - cab_bottom) * 0.16)
    def cab_seam_bottom(z):
        # the door gap lines stop on the fuel tank where it runs along the flank
        above_tank = tank_y + tank_r if tank_z0 - 0.005 <= z <= tank_z1 + 0.005 else 0.0
        return max(loft_bottom_at(cab_used, z), above_tank)

    add_door_seams(cab_flank, cab_bottom + (belt - cab_bottom) * 0.24, belt - (belt - cab_bottom) * 0.04,
                   offset=0.0012, top=lambda z: loft_wall_top(cab_used, cab_sections, 0.92, z),
                   bottom=cab_seam_bottom)
    add_mirrors(lambda z, y: mirror_base(cab_flank, z, y),
                screen_end + cab_span * 0.04, belt + (win_top - belt) * 0.12)
    # The plate stands on the bumper's own outer face (the D-section bulges 0.62 of its depth in front of the nose).
    add_plate(z_nose - 0.036 * 0.62 + 0.005, frame_y + 0.035, face=-1.0)
    add_wheels(axles=(z_front_wheel, tandem[0], tandem[1]), radius_scale=1.10, with_liner=False)
    # The tandem runs dual wheels: a second tyre inboard on every rear hub.
    for axle_z in tandem:
        nearest = min(range(stations_count), key=lambda i: abs(stations_z[i] - axle_z))
        half = station_half_width(nearest, axle_z)
        for side in (-1.0, 1.0):
            wheel(side * (half - tire * 0.55), axle_z, wheel_radius, tire, sides=16, hub=False)
    add_roof_extras(car_height, cab_front, cab_back, max(0.02, width * 0.42))
    return car_height


def build_trailer():
    """A trailer: a long box (container/transporter) or a tank on a chassis, wheels under the rear."""
    car_height = clamp(0.94 * width, 0.32, 0.78)
    wheel_radius = car_wheel_radius(1.05)
    axles = [z for z in (z_front_wheel, z_rear_wheel) if abs(z) > length * 0.05]
    if not axles:
        axles = [z_rear_wheel if abs(z_rear_wheel) > 0.01 else length * 0.12]
    tank_bottom_fn = None
    if style == "tanker":
        # The barrel IS the sprite's plan (turn 146): a straight cylinder is a rectangle from above and left the
        # rounded ends the sprite draws uncovered. The loft runs through the sprite's own half widths, and the
        # section is a circle whose radius is that half width, so the plan matches the art row for row.
        # A barrel is round: its radius IS the sprite's half width at that row (the height follows from it, the
        # profile's own height would only shrink the plan the sprite draws).
        centre_y = base + wheel_radius * 0.70 + max(smoothed) * 0.92
        sections = []
        for i in range(stations_count):
            radius = max(0.02, smoothed[i])
            sections.append((stations_z[i], radius, centre_y - radius, centre_y + radius, 0.02))
        loft_dome(sections, lambda *_: PAINT, section_of=dome_section)
        # The end discs stand 0.5 mm in front of the tank's end caps: centred on the end plane their rear half sat
        # inside the dome and their side walls cut the loft's end faces (car_paint/car_trim on the Tanker, turn 438).
        def tank_bottom_at(zz):
            # The tank's lower surface at z, from its own stations (smoothed half widths = the barrel's radii).
            if zz <= stations_z[0]:
                return centre_y - max(0.02, smoothed[0])
            for i in range(stations_count - 1):
                if stations_z[i] <= zz <= stations_z[i + 1]:
                    u = (zz - stations_z[i]) / max(1e-9, stations_z[i + 1] - stations_z[i])
                    return centre_y - max(0.02, smoothed[i] + (smoothed[i + 1] - smoothed[i]) * u)
            return centre_y - max(0.02, smoothed[-1])

        tank_bottom_fn = tank_bottom_at
        for cap_sign in (-1.0, 1.0):
            radius = max(0.02, smoothed[0 if cap_sign < 0 else stations_count - 1])
            tube((0.0, centre_y, cap_sign * (length * 0.5 + 0.0005)),
                 (0.0, centre_y, cap_sign * (length * 0.5 + 0.0125)), radius * 0.92, TRIM, sides=12)
        car_height = max(car_height, centre_y + max(smoothed) - base)
        box((0.0, base + wheel_radius * 1.05, 0.0), (width * 0.46, wheel_radius * 0.30, length * 0.90), TRIM)
    elif style == "transporter":
        # The Transporter is the game's car carrier: its sprite is an OPEN deck — a raised rack rail along each
        # side, two pairs of chrome runners at the rear, a pair at the front, a chrome arch and the hitch frame
        # folded up between them — and the box the old code lofted (the Container's) stretched that art down a
        # 0.6 m tall slide (user, turn 544: "Transporter to płaska naczepa gdzie w 2D znajduje się sprite innego
        # pojazdu, trzeba to przenieść do 3D"). Everything below is placed from the sprite's own rows: the rail
        # runs rows 36..190, the rear runners 12..35, the front ones 190..215, the arch 204..215 and the hitch
        # frame 216..245 of 254.
        def z_of_row(row):
            # The sprite's first row is the vehicle's rear — the mapping the renderer paints with (v = 0.5 - z /
            # length, modelsheet's plan overlay). The map used to run the other way, so the arch and the hitch
            # frame stood on the tail while the art drew them on the nose (turn 654).
            return length * 0.5 - (row / float(art_h)) * length

        # The deck lies above the wheels (a flatbed, not a box the tyres are cut into): a wheel's top is at
        # 2*radius and the deck's own underside 1.52 radii over the ground line, so no arch is cut through it and
        # the tyres show under its edge as they do in the art.
        bottom = base + wheel_radius * 1.52
        deck_top = bottom + max(0.022, wheel_radius * 0.34)
        stations = [(stations_z[i], max(0.02, smoothed[i] * TUB_NARROW), bottom, deck_top)
                    for i in range(stations_count)]

        # The sprite's deck is see-through in slots: two centre slots, two dashed columns of slits inside the deck
        # (cols 28..29 / 50..51), two dashed columns at the rim (cols 6..7 / 72..73), the V of the hitch frame at
        # the nose (rows 222..243) and the gap between the two front horns (rows 252..253). The loft covered all of
        # them, so the art's holes read as solid deck in the plan (turn 656). Art px, columns inclusive, sprite 60
        # (80 x 254); `z_of_row` and `cell_x` put them on the model's own axes.
        gap_art = [(44, 53, [(38, 41)]), (172, 183, [(38, 41)])]
        for r0, r1 in ((66, 67), (78, 85), (94, 101), (110, 117), (128, 135), (144, 151), (160, 161)):
            gap_art.append((r0, r1, [(6, 7), (72, 73)]))
        for r0, r1 in ((68, 73), (80, 91), (98, 109), (118, 127), (136, 143), (154, 159)):
            gap_art.append((r0, r1, [(28, 29), (50, 51)]))
        gap_art += [(222, 223, [(24, 25), (54, 55)]), (224, 227, [(24, 27), (52, 55)]),
                    (228, 229, [(24, 25), (54, 55)]), (230, 231, [(34, 45)]), (232, 233, [(32, 47)]),
                    (234, 235, [(30, 49)]), (236, 237, [(28, 51)]), (238, 239, [(26, 53)]),
                    (240, 243, [(24, 55)]), (252, 253, [(22, 57)])]
        deck_gaps = [(z_of_row(r1 + 1), z_of_row(r0),
                      [((c0 - art_w * 0.5) * cell_x, (c1 + 1 - art_w * 0.5) * cell_x) for c0, c1 in spans])
                     for r0, r1, spans in gap_art]

        # The deck is paint right down to its underside: it stands on the chassis, and the art's rim band gives its
        # edge the trailer's own colour (a TRIM band was a flat dark strip hanging below the paint box).
        # The deck's end rows are the sprite's, not the loft's median stations: the art is full width from row 6,
        # 38 px over rows 4..5, 36 px over rows 2..3 and its last two rows are the four fingers at the rear (cols
        # 6..11, 16..21, 58..63, 68..73) — the 3-point averaged cap station was 38 px over the whole taper and
        # closed those two rows into a full-width plate. At the front the art's last two rows are the two horns
        # (cols 4..21, 58..75), i.e. the deck's 36 px outline with the gap it already has at cols 22..57.
        stations = [st for st in stations if st[0] <= z_of_row(2) + 1e-9]
        stations = sorted(stations + [(z_of_row(2), 36.0 * cell_x, bottom, deck_top),
                                      (z_of_row(4), 38.0 * cell_x, bottom, deck_top),
                                      (z_of_row(6), 40.0 * cell_x, bottom, deck_top),
                                      (z_of_row(252), 36.0 * cell_x, bottom, deck_top),
                                      (z_of_row(254), 36.0 * cell_x, bottom, deck_top)], key=lambda st: st[0])
        pierced_slab([(st[0], st[1]) for st in stations], bottom, deck_top, deck_gaps, PAINT)

        def end_finger(col0, col1, z0, z1):
            box((((col0 + col1 + 1) * 0.5 - art_w * 0.5) * cell_x, (bottom + deck_top) * 0.5, (z0 + z1) * 0.5),
                ((col1 + 1 - col0) * cell_x, deck_top - bottom, abs(z1 - z0)), PAINT)

        for c0, c1 in ((6, 11), (16, 21), (58, 63), (68, 73)):
            end_finger(c0, c1, z_of_row(2), length * 0.5)
        pan_h = max(0.010, wheel_radius * 0.14)
        # The chassis under the deck is two rails, not one pan across the full width: a pan above 0.164 wide is seen
        # through the deck's own slots (the centre ones open at |x| < 0.016, the inner columns at 0.082..0.098), and
        # the rails stop at the hitch frame (row 230) so they do not stand in its V gap either.
        chassis_lo, chassis_hi = z_of_row(230), length * 0.43
        for side in (-1.0, 1.0):
            box((side * (0.019 + 0.078) * 0.5, bottom - pan_h * 0.5 - 0.0008, (chassis_lo + chassis_hi) * 0.5),
                (0.078 - 0.019, pan_h, chassis_hi - chassis_lo), UNDERBODY)
        car_height = deck_top
        half_w = max(smoothed) * TUB_NARROW
        rail_lo, rail_hi = sorted((z_of_row(36), z_of_row(190)))
        # The rail stands on the art's own rim band (cols 2..5 and 74..77): at 0.79 of the half width its box
        # covered the sprite's outer slot columns (6..7 / 72..73) and the deck's new gaps there showed nothing.
        rail_x = half_w * 0.90
        rail_w = max(0.012, half_w * 0.10)
        rail_h = max(0.020, wheel_radius * 0.34)
        for side in (-1.0, 1.0):
            # The rack rail along each side of the deck: a low wall standing on the deck's own top.
            # The rail stands ON the deck's top: sunk 0.5 mm into it, its inner face lay in the same plane as the
            # deck's own slot walls (x = 0.85 of the half width — the art's slot columns start right where the rail
            # ends) and the two z-fought along every slot row (30 coplanar pairs, turn 886).
            box((side * rail_x, deck_top + rail_h * 0.5 + 0.0002, (rail_lo + rail_hi) * 0.5),
                (rail_w, rail_h, rail_hi - rail_lo), PAINT)
            # The chrome runners: two tubes per side at the rear and two at the front, lying on the deck (the
            # art draws them as long bright bars inside the rails). They stand inside the plan's outline.
            run_r = max(0.008, half_w * 0.035)
            run_y = deck_top + run_r - 0.0006
            for x_frac in (0.76, 0.55):
                x = side * half_w * x_frac
                for r0, r1 in ((12, 35), (190, 215)):
                    tube((x, run_y, z_of_row(r0)), (x, run_y, z_of_row(r1)), run_r, CHROME, sides=6)
            # The hitch frame's own side beam from the arch to the nose: the frame the V hangs in, standing on
            # the deck's top (its bottom 4 mm inside the deck crossed the deck faces — car_paint/car_trim).
            beam_h = rail_h * 0.5
            box((side * half_w * 0.66, deck_top + 0.0006 + beam_h * 0.5, z_of_row(232)),
                (rail_w * 0.8, beam_h, abs(z_of_row(246) - z_of_row(216))), TRIM)
        # The chrome arch across the hitch frame (rows 204..215): the bar the frame hangs under.
        arch_z = z_of_row(210)
        arch_r = max(0.008, half_w * 0.030)
        arch_y = deck_top + arch_r + 0.0004
        tube((-half_w * 0.62, arch_y, arch_z), (half_w * 0.62, arch_y, arch_z), arch_r, CHROME, sides=6)
        # The V the art draws between the hitch frame's arms is the deck's own gap (the wedge that used to fill it
        # is gone, turn 656): the opening is in `pierced_slab` above.
    else:
        bottom = base + wheel_radius * 0.55
        stations = [(stations_z[i], max(0.02, smoothed[i] * TUB_NARROW * 1.0), bottom, car_height)
                    for i in range(stations_count)]

        def trailer_material(z, y, n, band, x=0.0):
            return TRIM if y <= bottom + (car_height - bottom) * 0.10 else PAINT

        # The trailer's wheels are 1.05x a car's, so their arches have to be cut at the same radius (the box body
        # was a slab straight through the tyres before).
        BODY.arch_circles[:] = [(z, wheel_radius, wheel_radius * ARCH_RADIUS) for z in axles]
        loft(stations, trailer_material, 0.95, BODY.arch_circles, barrel=False)
        # The chassis pan is tucked up under the cargo floor and narrowed so it does not hang down at tyre height.
        pan_h = max(0.010, wheel_radius * 0.16)
        box((0.0, bottom - pan_h * 0.4, 0.0),
            (max(smoothed) * TUB_NARROW * 1.46, pan_h, length * 0.88), UNDERBODY)
    # Support legs at the front and a hitch. The legs stop on the tank's own lower surface (the full-height leg ran
    # through the barrel's belly) and the hitch stands in front of the end plane (centred 1 cm past it, half the
    # box sat inside the body) — car_paint/car_trim on the Tanker, turn 438.
    leg_z = stations_z[0] + length * 0.10
    # The measured front lamp blob on the nose can reach back past the leg box's front face (the Container's
    # centre marker does): the legs stand behind the lamp (car_lamp/car_trim, turn 466).
    for rec in (PART_INFO.get("lamps") or []):
        if not rec.get("front") or not measured_lamp_like(rec):
            continue
        _lrows = [float(e[0]) for e in (rec.get("profile") or []) if len(e) >= 3]
        if _lrows:
            leg_z = max(leg_z, -length * 0.5 + max(_lrows) * length + 0.0175 + 0.004)
    leg_top = base + car_height * 0.44
    if style == "transporter":
        # The support leg stands where the art draws its centre element (rows 205..221, ahead of the hitch frame's
        # V) and reaches up to the deck's underside — at the deck's tail row and 80 mm short of it before, it hung
        # in the air under the deck and stood in the middle of the art's V gap (turn 656).
        leg_z = length * 0.5 - (218 / float(art_h)) * length
        # 1.4 mm under the chassis rails' top: at bottom - 0.001 the leg's top face stood 0.2 mm under theirs and
        # the two read as one coplanar pair over the leg's footprint (6 pairs on the Transporter, turn 886).
        leg_top = bottom - 0.0022
    if tank_bottom_fn is not None:
        # The tank's own lower surface over the leg box's whole footprint: the belly rises towards the front, and
        # taken at the box centre alone the top face stood through the barrel at its rear half (car_paint/car_trim
        # on the Tanker, turn 461).
        leg_top = min(leg_top, min(tank_bottom_fn(leg_z + dz) for dz in (-0.0175, 0.0, 0.0175)) - 0.0005)
    # The legs and the drawbar stop 20 mm over the road on the car carrier: its deck lies above the wheels, so the
    # paint box's own bottom is the deck's underside and a leg down to the ground stood 0.143 under it (the audit's
    # BOTTOM_MARGIN is 0.12).
    foot = base + (0.020 if style == "transporter" else 0.0)
    leg_h = max(0.02, leg_top - foot)
    box((0.0, foot + leg_h * 0.5, leg_z), (width * 0.10, leg_h, 0.035), TRIM)
    # The drawbar eye stands 55 mm past the nose, inside the 60 mm a coupling may reach (audit_car_models
    # END_MARGIN; the 140 mm box put the trailer's bounds 14 cm ahead of its paint, turn 468).
    draw_z = stations_z[0] - 0.028
    if style == "transporter":
        # The carrier's sprite is its own deck: its last two rows are the gap between the two front horns, so the tow
        # eye ends where the deck's paint does instead of standing 55 mm past the art's own outline (turn 671).
        draw_z = length * 0.5 - (252.0 / float(art_h)) * length + 0.0275
    box((0.0, max(foot + 0.025, base + car_height * 0.18), draw_z),
        (width * 0.28, 0.05, 0.055), TRIM)
    # The tanker's end discs stand 12.5 mm in front of the tank's caps (the tube above): the lamps stand on the
    # disc's own face instead of cutting through it (car_lamp/car_trim on the Tanker, turn 506).
    if style == "tanker":
        lamp_front_z, lamp_rear_z = -(length * 0.5 + 0.013), length * 0.5 + 0.013
    elif style == "transporter":
        # The carrier's lamp domes stood 22 mm past each end plane, and with the tow eye 55 mm past the nose the
        # model's box was 5.5 % longer than the sprite's — the plan overlay centres the model's box on the art's,
        # so every row read 2 art px out (its slots and rim slits off the art's, turn 671). The domes now end on
        # the end planes.
        lamp_front_z, lamp_rear_z = -(length * 0.5 - 0.024), length * 0.5 - 0.020
    else:
        lamp_front_z = lamp_rear_z = None
    add_lamps(base + (car_height - base) * 0.28, front_z=lamp_front_z, rear_z=lamp_rear_z)
    add_wheels(axles=axles, radius_scale=1.05, with_liner=False, arch=wheel_radius * ARCH_RADIUS)
    return car_height


def build_tank():
    """The Tank: low wide hull, turret and gun, track boxes instead of wheels."""
    car_height = clamp(0.70 * width, 0.24, 0.58)
    track_h = car_height * 0.42
    track_half = width * 0.18
    track_top = base + track_h
    # The sprite draws the running gear as two track pods (front and rear) with the hull's waist between them: the
    # measured outline drops below the beam's width over the waist stations (Tank 054: 0.87 of the widest over
    # stations 8..11, rows 84..111 of its 92 x 162 art). The beams, their road wheels and the side skirts on them
    # run over those two pods only; the hull's own narrower flank shows in the waist (turn 636).
    step_z = stations_z[1] - stations_z[0]
    widest_half = max(half_widths)
    # The runs of raw stations that stand at the beam's full width; the waist stations (the hull between the
    # pods) break them. Each run is extended half a station either way, the extent its art rows reach.
    pods = []
    run = None
    for i in range(stations_count):
        if half_widths[i] >= 0.99 * widest_half:
            run = (i, i) if run is None else (run[0], i)
        elif run is not None:
            pods.append(run)
            run = None
    if run is not None:
        pods.append(run)
    pods = [(max(-length * 0.47, stations_z[a] - 0.5 * step_z),
             min(length * 0.47, stations_z[b] + 0.5 * step_z)) for a, b in pods]
    if not pods:
        pods = [(-length * 0.47, length * 0.47)]
    for side in (-1.0, 1.0):
        offset = side * (width * 0.5 - track_half * 0.75)

        def rail_material(z, y, n, band, x=0.0):
            # The dark rubber band is the rail's own side wall at the road-wheel height: the separate TYRE rail
            # stood 4 mm proud of the beam inside and outside and cut every face of it, and the road wheels cut
            # the band (turn 409). The beam's frame is underbody dark: it is the tank's running gear, the same
            # structural class as a tyre (the audit's overhang check skips it like the wheels).
            return TYRE if base + track_h * 0.05 < y < base + track_h * 0.95 else UNDERBODY

        for pod_z0, pod_z1 in pods:
            rounded_rail(offset, pod_z0, pod_z1, track_half * 0.75, base,
                         track_top, rail_material, stations=5, top_scale=0.70)

    # The hull's belly hangs down between the two track beams as a narrow keel (inside their inner faces), and above
    # their tops it widens to its full half width with a flat shelf a hair over the beams' lids: with the full
    # width down to the old bottom at 0.45 of the track height its flank cut the track beams and the road wheels
    # cut its flank (turn 409).
    hull_bottom = base + track_h * 0.45
    hull_half_cap = width * 0.5 - 0.008
    keel_half = max(0.02, width * 0.5 - track_half * 1.5 - 0.004)
    hull_levels = (track_top - 0.0006, track_top + 0.0006)

    def hull_section(half, y_bottom, y_top):
        sec = rounded_section(half, y_bottom, y_top, min(half * 0.45, (y_top - y_bottom) * 0.45), 0.86,
                              arc=8, extra_levels=hull_levels, barrel=False)
        pts = []
        for (x, y), _n, _tag in sec:
            if y < track_top - 1e-4:
                x = math.copysign(min(abs(x), keel_half), x)
            pts.append((x, y))
        out = []
        m = len(pts)
        for i in range(m):
            x, y = pts[i]
            xp, yp = pts[(i - 1) % m]
            xn, yn = pts[(i + 1) % m]
            tx, ty = xn - xp, yn - yp
            ln = math.hypot(tx, ty) or 1.0
            out.append(((x, y), (ty / ln, -tx / ln, 0.0), sec[i][2]))
        return out

    def hull_top(t):
        # Glacis at the front, a flatter engine deck behind.
        front_rise = min(1.0, t / 0.22)
        rear_drop = min(1.0, (1.0 - t) / 0.18)
        return hull_bottom + (car_height - hull_bottom) * (0.55 + 0.45 * min(front_rise, rear_drop))

    # The hull's own plan is the measured outline, not the flattened flank the cars get: the tank has no tumblehome
    # for the art to shade, and its waist stations are the hull between the two track pods (turn 636).
    stations = [(stations_z[i], max(0.02, min(smoothed_measured[i], hull_half_cap)), hull_bottom,
                 hull_top(i / (stations_count - 1.0))) for i in range(stations_count)]
    door_edges = [edge for span in DOORS if span.get("side") and not span.get("rear")
                  for edge in (span["z0"], span["z1"])]
    stations = with_stations(stations, door_edges)
    # The two ends as the art draws them (054's 92 x 162 sprite): the deck is set back between the track pods — rows
    # 0..9 at the rear and 150..161 at the front are transparent over the middle (rows 0..1 only from |x| 0.109 out
    # to 0.312, rows 8..9 from 0.047) while the pods run on to the end plane. The hull's loft stops where the deck is
    # full width again and the pods carry their ends as prongs (turn 651); the flat cap covered the notch with red.
    def art_x(px):
        return abs((px - art_w * 0.5) * cell_x)

    def art_z(row):
        return length * 0.5 - row * cell_z

    # (row0, row1, x_in, x_out) per step, from the middle outwards; the last step is the pod's end face.
    end_steps = (
        (art_z(10), 1.0, ((8, 9, 0.047, 0.359), (4, 7, 0.094, 0.344), (2, 3, 0.094, 0.328),
                          (0, 1, 0.109, 0.312))),
        (art_z(150), -1.0, ((150, 153, 0.062, 0.359), (154, 157, 0.016, 0.344), (158, 159, 0.047, 0.328),
                            (160, 161, 0.109, 0.312))),
    )
    # The hull's loft ends at the notch's two cuts (art_z(10) = +0.555, art_z(150) = -0.539): every station further
    # out is inside the notch and its ring would stand in the middle of the gap.
    stations = [st for st in stations if end_steps[1][0] < st[0] < end_steps[0][0]]
    for zc, _zsign, _steps in end_steps:
        if all(abs(zc - st[0]) > 1e-4 for st in stations):
            stations.append((zc, max(0.02, min(measured_half_at(zc), hull_half_cap)), hull_bottom,
                             hull_top((zc + length * 0.5) / length)))
    stations.sort(key=lambda st: st[0])
    door_y0 = base + track_h
    door_y1 = car_height * 0.94

    def hull_material(z, y, n, band, x=0.0):
        span = door_at(n.x, z) if abs(n.x) > 0.38 else None
        if span is not None and door_y0 <= y <= door_y1:
            return DOOR_FIRST + span["index"]
        return PAINT if y > hull_bottom + (car_height - hull_bottom) * 0.18 else TRIM

    hull_sections = []
    hull_used = loft(stations, hull_material, 0.86, barrel=False, section_of=hull_section,
                     sections_out=hull_sections)
    hull_sections = hull_sections or [hull_section(*r[1:]) for r in (hull_used or ())]

    # The pods' ends: two blocks per side per step (the low flank inside the keel's width, the deck out to the pod's
    # outer edge), from the hull's cut to the end plane.
    for zc, _zsign, steps in end_steps:
        for r0, r1, x_in, x_out in steps:
            za, zb = sorted((art_z(r1 + 1), art_z(r0)))
            zb = min(zb, art_z(0))
            za = max(za, art_z(162))
            if zb - za < 1e-4:
                continue
            top = hull_top(((za + zb) * 0.5 + length * 0.5) / length)
            x_out_c = min(x_out, hull_half_cap)
            x_low = min(x_out_c, keel_half)
            for side in (-1.0, 1.0):
                if x_low - x_in > 1e-3:
                    box((side * (x_in + x_low) * 0.5, (hull_bottom + track_top) * 0.5, (za + zb) * 0.5),
                        (x_low - x_in, track_top - hull_bottom, zb - za), TRIM)
                box((side * (x_in + x_out_c) * 0.5, (track_top + top) * 0.5, (za + zb) * 0.5),
                    (x_out_c - x_in, top - track_top, zb - za), PAINT)
    # The art's ends are the two pods, not a bar across the middle: the bumper blocks stand on the pods' end faces
    # (rows 0..1: |x| 0.109..0.312) instead of add_simple_bumpers' full-width bar across the notch.
    tank_x_in, tank_x_out = end_steps[0][2][-1][2], min(end_steps[0][2][-1][3], hull_half_cap)
    for zsign in (-1.0, 1.0):
        for side in (-1.0, 1.0):
            box((side * (tank_x_in + tank_x_out) * 0.5, base + (car_height - base) * 0.10,
                 zsign * (length * 0.5 + 0.012)),
                (tank_x_out - tank_x_in, max(0.03, (car_height - base) * 0.14), 0.024), TRIM)

    def hull_top_y(z):
        """The hull's own top at z, linear between its rings (the stations the loft really built)."""
        rings = [(r[0], r[3]) for r in (hull_used or [])]
        if not rings:
            return hull_top((z + length * 0.5) / length)
        if z <= rings[0][0]:
            return rings[0][1]
        for (za, ya), (zb, yb) in zip(rings, rings[1:]):
            if z <= zb:
                return lerp(ya, yb, (z - za) / max(1e-9, zb - za))
        return rings[-1][1]

    def hull_half_at_z(z):
        return max(0.02, min(measured_half_at(z), hull_half_cap))
    # The hull's dark inside behind the two hatches (turn 834, plan P3): the sprite draws the Tank's hatches as an
    # opening in the hull's own flank, so with the panel open the closed hull showed straight through its culled
    # backfaces. The shell sits inside the flank between the hatch's bottom and top, on the hull's own floor.
    _hatch_spans = [span for span in DOORS if span.get("side") and not span.get("rear")]
    if _hatch_spans:
        _h_z0 = min(span["z0"] for span in _hatch_spans)
        _h_z1 = max(span["z1"] for span in _hatch_spans)
        # The ceiling is the hull's own top line per z, not one height under it: a flat cap at 0.88 of the hull's
        # height left the top row of the hatch showing through the hull (054, turn 936), and the lift cap sits a
        # few centimetres under the deck while the hatch runs up to door_y1.
        def _tank_ceil(z):
            return max(door_y0 + 0.006, min(door_y1 - 0.004, hull_top_y(z) - 0.012))

        door_interior(_h_z0, _h_z1, max(0.02, hull_half_cap * 0.84), door_y0, min(door_y1, car_height),
                      top_at=_tank_ceil, half_at=lambda z: hull_half_at_z(z) * 0.96,
                      width_at=lambda z, y: loft_surface_half(hull_used, hull_sections, z, y),
                      bottom_at=lambda z: loft_bottom_at(hull_used, z), breaks=[r[0] for r in (hull_used or ())])

    # The turret turns: the game keeps its angle on the attached cannon sprite (Car::HandleRoofTurretRotation) and
    # the renderer spins the meshes named as a turret about the dome's own centre (car_paint_turret is the pivot).
    # Its frustum stands on the hull's own top (a cone's bottom ring 12 mm inside it cut the deck, turn 409) and
    # every fitting on it is placed off the cone's own surface: they used to straddle it.
    turret_base = hull_top_y(0.0) + 0.0005
    turret_h = car_height * 0.26
    turret_r0, turret_r1 = width * 0.20, width * 0.15
    turret_top = turret_base + turret_h
    tube((0.0, turret_base, 0.0), (0.0, turret_top, 0.0), turret_r0, TURRET_PAINT, sides=10, radius_end=turret_r1)

    def cone_r(y):
        t = clamp((y - turret_base) / max(1e-6, turret_h), 0.0, 1.0)
        return lerp(turret_r0, turret_r1, t)

    # The gun: a wider mantlet where it leaves the turret, a bore evacuator a third of the way out and the muzzle
    # brake the render shows — the barrel itself used to be one plain tube of even thickness. The mantlet's back
    # clears the cone's front-most point over its footprint; the barrel starts on the mantlet's flat face.
    barrel_y = turret_base + car_height * 0.13
    barrel_r = width * 0.045
    z_cone = -cone_r(barrel_y - barrel_r)
    mant_d = length * 0.055
    box((0.0, barrel_y, z_cone - 0.0004 - mant_d * 0.5),
        (width * 0.17, car_height * 0.17, mant_d), TURRET_TRIM)
    z_front = z_cone - 0.0004 - mant_d
    tube((0.0, barrel_y, z_front - 0.0004), (0.0, barrel_y, -length * 0.46), barrel_r, TURRET_TRIM, sides=8)
    tube((0.0, barrel_y, -length * 0.27), (0.0, barrel_y, -length * 0.31), width * 0.062, TURRET_TRIM, sides=8)
    tube((0.0, barrel_y, -length * 0.425), (0.0, barrel_y, -length * 0.465), width * 0.068, TURRET_TRIM, sides=8)
    # The commander's hatch and its cupola on the turret roof, the loader's hatch beside it (both on the flat top
    # plane); the two smoke discharger banks standing off the turret's cheeks and the stowage basket behind it,
    # clear of the cone's own rear extent over its footprint.
    tube((width * 0.055, turret_top + 0.0004, width * 0.01),
         (width * 0.055, turret_top + car_height * 0.04, width * 0.01), width * 0.062, TURRET_PAINT, sides=8)
    tube((-width * 0.070, turret_top + 0.0004, width * 0.02),
         (-width * 0.070, turret_top + car_height * 0.025, width * 0.02), width * 0.048, TURRET_PAINT, sides=8)
    for side in (-1.0, 1.0):
        for k in (-1, 0, 1):
            zc = -width * 0.03 + k * width * 0.035
            y_lo = turret_base + car_height * 0.16
            r_here = cone_r(y_lo)
            x_on = math.sqrt(max(0.0, r_here * r_here - min(abs(zc), r_here * 0.999) ** 2))
            dx, dy, dz = width * 0.03, car_height * 0.04, -width * 0.06
            s0 = (side * (x_on + width * 0.017 * 1.35), y_lo, zc)
            tube(s0, (s0[0] + side * dx, s0[1] + dy, s0[2] + dz), width * 0.017, TURRET_TRIM, sides=6)
    basket_hx = width * 0.07
    basket_y0 = turret_base + car_height * 0.04
    basket_y1 = basket_y0 + car_height * 0.12
    # the cone's rear-most point (at x = 0) over the basket's height: the flat front face of the box clears it
    basket_z0 = cone_r(basket_y0) + 0.0004
    box((0.0, (basket_y0 + basket_y1) * 0.5, basket_z0 + length * 0.035),
        (basket_hx * 2.0, basket_y1 - basket_y0, length * 0.07), TURRET_TRIM)
    # Road wheels on the track's own outer face, along each pod (four on the long pod, two on the short one on the
    # Tank): thin discs a millimetre proud of the band, so the side of the tank reads as wheels in a track and not
    # as one dark beam.
    for side in (-1.0, 1.0):
        for pod_z0, pod_z1 in pods:
            count = max(1, int(round((pod_z1 - pod_z0) / (track_h * 0.36 * 2.3))))
            for i in range(count):
                wz = lerp(pod_z0, pod_z1, (i + 0.5) / count)
                # TYRE like the band they sit in (a TRIM wheel cut both the TYRE band and the hull's paint flank),
                # and the RIM hub stands on the wheel's outer face instead of straddling it.
                # Adjacent road wheels overlap in z on the short pod (two discs 0.13 apart at a 0.152 diameter):
                # their outer faces used to stand on one plane and z-fought wherever the discs cross (28 coplanar
                # pairs, turn 886). The odd wheel sits 0.6 mm inboard — under the hub, invisible.
                shift = 0.0 if i % 2 == 0 else 0.0006
                face_x = width * 0.5 + 0.0012 - shift
                tube((side * (width * 0.5 - 0.006 - shift), base + track_h * 0.50, wz),
                     (side * face_x, base + track_h * 0.50, wz), track_h * 0.36, TYRE, sides=10)
                tube((side * (face_x + 0.0002), base + track_h * 0.50, wz),
                     (side * (face_x + 0.0020), base + track_h * 0.50, wz), track_h * 0.14, RIM, sides=8)
    # Side skirts: armour blocks over the upper track of each pod, the gap between them the panel seams the
    # render draws (they sit INSIDE the track's own width — the sprite's outline is the track).
    for side in (-1.0, 1.0):
        for pod_z0, pod_z1 in pods:
            count = max(1, int(round((pod_z1 - pod_z0) / (length * 0.225))))
            gap = length * 0.03
            for i in range(count):
                z0 = lerp(pod_z0, pod_z1, i / count) + (gap * 0.5 if i else 0.0)
                z1 = lerp(pod_z0, pod_z1, (i + 1) / count) - (gap * 0.5 if i < count - 1 else 0.0)
                # the inner face clear of the hull's own flank over the block's z range: at a fixed x it cut the
                # hull's lower (TRIM) band all along the length (turn 409)
                inner = max(hull_half_at_z(lerp(z0, z1, k / 4.0)) for k in range(5)) + 0.0005
                outer = max(inner + 0.004, width * 0.5 + 0.001)
                box((side * (inner + outer) * 0.5, base + track_h * 1.12, (z0 + z1) * 0.5),
                    (outer - inner, track_h * 0.52, z1 - z0), PAINT)
    # Front mudguards over the track ends (lying just under the hull's bottom, on the track tops) and the two tow
    # hooks on the glacis, standing on the hull's nose instead of inside it.
    for side in (-1.0, 1.0):
        # ended at x = width*0.5 - 0.010 (inside the side skirts' inner face) instead of running into them
        box((side * (width * 0.5 - track_half * 0.75), track_top - 0.006, -length * 0.465),
            (track_half * 0.75 * 1.68, 0.011, length * 0.055), TRIM)
        # (the two tow hooks sat at |x| 0.10..0.13, z -0.61: the hull's own nose was 0.135 half there, so they were
        # buried in the paint already, and with the end prongs (turn 651) the pod's deck covers that spot — gone.)
    # The engine deck: three grille plates behind the turret, resting on the hull's own top line (the formula
    # `hull_top` and the loft's stations differ by a millimetre, and the plates' sides cut the deck), and the two
    # exhaust pipes following the deck's slope at the tail.
    for i in range(3):
        gz = length * (0.20 + i * 0.085)
        half_len = length * 0.031
        top_y = max(hull_top_y(gz - half_len), hull_top_y(gz), hull_top_y(gz + half_len))
        box((0.0, top_y + 0.0006 + 0.005, gz), (width * 0.46, 0.010, length * 0.062), TRIM)
    for side in (-1.0, 1.0):
        ex_r = width * 0.035
        ex_x = side * width * 0.26
        # ends before the tail plane: the normal lift a steep deck slope adds pushes the last ring past z = length/2
        # and the model's bounds are what the sprite's plan is projected onto
        # The exhausts end on the hull's own tail ring (the deck is flat past it — a point beyond the last ring
        # kinked the tube's last rings into two inside-out triangles when the hull's ends were cut, turn 651).
        ex_top = max([r[0] for r in (hull_used or [])] or [length * 0.47])
        ex_fixed = [length * (0.36 + 0.03 * k) for k in range(4)]
        ex_zs = sorted(set([z for z in ex_fixed if z <= ex_top + 1e-6]
                           + [z for z in [r[0] for r in (hull_used or [])]
                              if length * 0.36 < z <= ex_top + 1e-6 and z < length * 0.47
                              and all(abs(z - f) >= 0.012 for f in ex_fixed)]))
        # lifted along the deck's normal (a vertical lift of the radius dipped under the sloping rear deck)
        ex_pts = [(ex_x, hull_top_y(z), z) for z in ex_zs]
        axis = rest_on_surface(ex_pts, ex_r, clear=0.0006)
        poly_tube(axis, ex_r, TRIM, sides=8, cap=True)
    add_lamps(base + car_height * 0.45, size_frac=0.10)
    # (the bumpers are the two pod blocks above: a full-width bar would span the notched middle of the ends)
    return car_height


def flank_panel(z0, z1, side, y0, y1, material, inner, outer, half=None):
    """A panel lying on the flank between z0 and z1, from y0 to y1, at `inner`..`outer` cells beside the body's own
    half width at each end — the flank of a car is not a plane, and a flat panel either sinks into it or floats off
    it. `half` overrides the width the panel hangs on (a cabin's flank is narrower than the tub's)."""

    def at(y, z, off):
        width = half if half is not None else max(0.02, half_width_at(z)) * TUB_NARROW
        return (side * (width + off), y, z)

    lo = [at(y0, z0, outer), at(y0, z1, outer), at(y1, z1, outer), at(y1, z0, outer)]
    hi = [at(y0, z0, inner), at(y0, z1, inner), at(y1, z1, inner), at(y1, z0, inner)]
    quad(lo[0], lo[1], lo[2], lo[3], material, (side, 0.0, 0.0))
    quad(hi[3], hi[2], hi[1], hi[0], material, (-side, 0.0, 0.0))
    quad(lo[0], lo[1], hi[1], hi[0], material, (0.0, -1.0, 0.0))
    quad(lo[3], lo[2], hi[2], hi[3], material, (0.0, 1.0, 0.0))
    quad(lo[0], lo[3], hi[3], hi[0], material, (0.0, 0.0, -1.0))
    quad(lo[1], lo[2], hi[2], hi[1], material, (0.0, 0.0, 1.0))


# Every door is cut directly out of the body's own loft faces: the side doors in build_threebox, build_beetle,
# build_onebox, build_cabbox, build_tractor and build_tank carry `car_paint_door_<n>` / `car_glass_door_<n>`, and
# the rear-face leaves are the rear cap faces themselves (`rear_cap_material`, one material per leaf); nothing is
# hung on the body. What is left to set here is the material extras the renderer reads — all from the sprite's own
# opening frames (tools/cars/spritescan.py doors -> door_art in the spec):
# * `hinge = "rear"`: the panel swings about its rear edge (a swing door measured `hinge_end: rear`, the Karma Bus's
#   rear pair); without it the front edge;
# * `swing = "up"`: a lifting door (kind `lift`) — the panel turns about the roof line, its underside up;
# * `motion = "slide"` + `slide = <cells>`: a sliding door (kind `slide` — the bus, the trains, the vans' side door,
#   the APC's side doors); the panel travels along the body by that many cells (+ towards the rear) instead of
#   swinging;
# * `motion = "ramp"`: the APC's rear plate (kind `ramp`), one full-width leaf folding down about its bottom edge;
# * `angle = <degrees>`: the swing door's own final angle from the closed panel, as the last sprite frame draws it
#   (the renderer's default 1.30 rad when absent).
for span in DOORS:
    index = span["index"]
    if span.get("rear"):
        names = ("car_paint_door_%dL" % index, "car_paint_door_%dR" % index,
                 "car_glass_door_%dL" % index, "car_glass_door_%dR" % index)
    else:
        names = ("car_paint_door_%d" % index, "car_glass_door_%d" % index,
                 "car_chrome_door_%d" % index)
    names = [name for name in names if name in bpy.data.materials]
    if not names:
        continue
    door_kind = span.get("kind") or "swing"
    if span.get("hinge_rear") and door_kind in ("swing", "rear-swing"):
        for name in names:
            bpy.data.materials[name]["hinge"] = "rear"
    if span.get("lift"):
        for name in names:
            bpy.data.materials[name]["swing"] = "up"
    if door_kind == "slide":
        for name in names:
            bpy.data.materials[name]["motion"] = "slide"
            bpy.data.materials[name]["slide"] = float(span.get("slide_cells") or 0.0)
    if span.get("ramp"):
        for name in names:
            bpy.data.materials[name]["motion"] = "ramp"
    deg = span.get("swing_deg")
    if deg is not None and door_kind in ("swing", "rear-swing"):
        for name in names:
            bpy.data.materials[name]["angle"] = float(deg)

roof_top = 0.0
if kind == "tank":
    BODY.body_layout = "tank"
    roof_top = build_tank()
elif kind == "trailer":
    BODY.body_layout = "trailer"
    roof_top = build_trailer()
elif kind == "tractor":
    BODY.body_layout = "tractor"
    roof_top = build_tractor()
elif kind in ("truck", "tow", "pickup"):
    BODY.body_layout = "cabbox"
    roof_top = build_cabbox()
elif kind == "beetle":
    BODY.body_layout = "beetle"
    roof_top = build_beetle()
elif kind in ("van", "bus", "apc", "buggy", "train"):
    BODY.body_layout = "onebox"
    roof_top = build_onebox(kind == "bus")
else:
    roof_top = build_threebox()
stage_done("build")
add_measured_details(roof_top)

stage_done("details")


def check_wheels():
    """The wheels against the bodywork: no body face may stand inside a tyre's own volume.

    This tests every face the builders made against every tyre they made (`WHEELS`): a face corner, an edge midpoint
    and the face centre are sampled, so a face that only straddles the arch circle is caught even when its corners
    are outside. The tyre, its hub (the rim) and the wheel-well drum (`arch_liner`, marked with `well_layer`) belong
    to the wheel itself and are skipped. Returns [(tyre, points, worst)] with the worst penetration in model units;
    `REG2_3D_WHEELDBG=1` prints the per-tyre numbers."""
    report = []
    for (wx, wy, wz, wr, ww) in BODY.wheels:
        worst = 0.0
        count = 0
        for face in bm.faces:
            if face.material_index in (TYRE, RIM) or face[well_layer]:
                continue
            # The builder works in Blender's axes (x, -z model, y model): the model's height is the mesh's z and its
            # length is the mesh's -y, which is what the wheels were recorded in.
            corners = [Vector((v.co.x, v.co.z, -v.co.y)) for v in face.verts]
            pts = list(corners)
            pts += [corners[i].lerp(corners[(i + 1) % len(corners)], 0.5) for i in range(len(corners))]
            centre = Vector((0.0, 0.0, 0.0))
            for co in corners:
                centre += co
            pts.append(centre / len(corners))
            for co in pts:
                if abs(co.x - wx) > ww - 0.0015:
                    continue
                depth = wr - math.hypot(co.y - wy, co.z - wz)
                if depth > 0.001:
                    count += 1
                    worst = max(worst, depth)
                    if os.environ.get("REG2_3D_WHEELDBG") and depth > 0.01 and count < 3:
                        print("  [wheelcheck] %s at x %.3f y %.3f z %.3f face %s depth %.1f mm" % (
                            MATERIALS[face.material_index], co.x, co.y, co.z,
                            [(round(v.co.x, 3), round(v.co.z, 3), round(-v.co.y, 3)) for v in face.verts], depth * 1000.0))
        report.append(((wx, wy, wz, wr, ww), count, worst))
    if os.environ.get("REG2_3D_WHEELDBG"):
        for rec in report:
            print("[wheelcheck] tyre x %.3f z %.3f r %.4f hw %.4f: %d points, worst %.1f mm" % (
                rec[0][0], rec[0][2], rec[0][3], rec[0][4], rec[1], rec[2] * 1000.0))
    return report


wheel_report = check_wheels()
sunk = [rec for rec in wheel_report if rec[2] > 0.003]
if sunk and os.environ.get("REG2_SKIP_WHEELCHECK") != "1":
    raise SystemExit("%s: wheel check failed (the body hangs over the tyre): %s" % (
        spec_path, "; ".join("tyre at z %.3f reaches %.0f mm into the body (%d points)" % (
            rec[0][2], rec[2] * 1000.0, rec[1]) for rec in sunk)))

# ---- fewer materials, same look ----
# The renderer derives each car material's uniform state from its name and takes the colour from the sprite's own
# slots (CarSlot in models3d_draw.cpp): the underbody is the same dark slot and the same matte plastic as the trim.
# Separate materials with identical state only add draw calls — a car had 13-17 of them, over a thousand draw calls
# a frame across the traffic and the shadow passes.
# The tyre keeps its own material (turn 266): rubber is matte and broad where the trim is a plastic with a small
# sheen, and merging the two is what left every tyre in the game shading like the grille. The rim keeps its own
# too (turn 329): its colour is the steel read from the sprite (slot 5), not the bright colour chrome takes
# (it was merged into chrome and came out the paint's own cream). The doors stay per-door because each swings about
# its own hinge, and the lamps keep their own materials because a broken lamp has to dim.
for face in bm.faces:
    if face.material_index == UNDERBODY:
        face.material_index = TRIM

# ---- the uv layer: the plan atlas for the painted faces, the bumper's own uv for the bars, (-1, -1) elsewhere ----
# Every face of a paint material gets the uv of the sprite atlas region it samples (bake_plan_uv below): the
# renderer builds the atlas per sprite from the game's own recoloured sprite (models3d_draw.cpp: BuildCarSheet).
# A negative u marks a face no sheet covers (glass, trim, chrome, lamps, tyres read their material colour).
# The bumper is separate: its face has no art of its own (a top-down sprite never drew the bar's front), so it reads
# our generated rubber texture (tools/detail_textures.py): u across the bar, v up its face from underside to top.
uv_layer = bm.loops.layers.uv.new("UVMap")
for face in bm.faces:
    for loop in face.loops:
        loop[uv_layer].uv = (-1.0, -1.0)
# Each bumper bar is its own island, so it gets its own 0..1 across its face: the bars stand at different heights and
# a single range over all of them squeezed the channel of the texture up to one bar and down to the other.
bumper_islands = []
seen_bumper = set()
for face in bm.faces:
    if face.material_index != BUMPER or face in seen_bumper:
        continue
    stack, island = [face], []
    seen_bumper.add(face)
    while stack:
        current = stack.pop()
        island.append(current)
        for edge in current.edges:
            for other in edge.link_faces:
                if other.material_index == BUMPER and other not in seen_bumper:
                    seen_bumper.add(other)
                    stack.append(other)
    bumper_islands.append(island)
for island in bumper_islands:
    # Blender's axes here are (x, -z model, y model): x runs along the bar and z is the height.
    xs = [loop.vert.co.x for face in island for loop in face.loops]
    zs = [loop.vert.co.z for face in island for loop in face.loops]
    x0, x1, z0, z1 = min(xs), max(xs), min(zs), max(zs)
    for face in island:
        for loop in face.loops:
            u = (loop.vert.co.x - x0) / max(1e-4, x1 - x0)
            v = (loop.vert.co.z - z0) / max(1e-4, z1 - z0)
            loop[uv_layer].uv = (u, v)

# ---- the tyres' tread uv ----
# The tyre wears the renderer's tiling tread tile (tools/atlas/detail_textures.py -> car_tyre.rgba), sampled with
# u round the circumference and v across the tyre's width: a wheel is a cylinder about the x axis through its own
# centre, and `wheel()` records that centre in BODY.wheels (x, axle height, axle z, radius, half width). Each tyre
# face belongs to the recorded wheel nearest its own centre in all three axes (the two wheels of one axle share
# their (y, z), only x tells left from right). The sidewall caps get the same uv the cylindrical map gives them
# (constant v); the shader masks the tread off there by the face's normal.
TYRE_TREAD_TILES = 5.0  # repeats of the tile round one whole circumference
if BODY.wheels:
    for face in bm.faces:
        if face.material_index != TYRE:
            continue
        centre = face.calc_center_median()
        cx, cy, cz = centre.x, centre.z, -centre.y
        wx, wy, wz, _wr, ww = min(BODY.wheels,
                                  key=lambda w: (cx - w[0]) ** 2 + (cy - w[1]) ** 2 + (cz - w[2]) ** 2)
        for loop in face.loops:
            co = loop.vert.co
            px, py, pz = co.x, co.z, -co.y
            u = (math.atan2(pz - wz, py - wy) / (2.0 * math.pi) + 0.5) * TYRE_TREAD_TILES
            v = 0.5 + (px - wx) / max(1e-4, 2.0 * ww)
            loop[uv_layer].uv = (u, v)

# ---- the sprite's picture as uv: the plan atlas ----
# The sprite used to be projected onto the model in the fragment shader (models.frag.glsl: PlanUv/PlanRimUv): every
# fragment turned the model's own position into a pixel of the sprite and chose the plan, the rim band or the end band
# by its normal and its depth inside the silhouette there. The model now carries that mapping as uv: the renderer
# builds one atlas per sprite in a fixed layout from the sprite's pixels and its measured bands
# (models3d_draw.cpp: BuildCarSheet / CarSheetTexture) and samples it like any other texture. Every face of a paint
# material is written with the uv of its own region, from its rest-pose position and its normal:
#   plan   u [0, .75]     v [0, .75]   the sprite's picture seen from above:  x / width + .5,  along
#   flank  u [.75, .875]  v [0, .75]   the left side:  the height fraction (sill 0 .. roof 1),  along
#          u [.875, 1]    v [0, .75]   the right side: the same
#   rear   u [0, .45]     v [.75, 1]   the tail:  x / width + .5,  the height fraction
#   front  u [.45, .90]   v [.75, 1]   the nose:  the same
#   roof   u [.90, 1]     v [.75, 1]   the roof:  one flat colour, the middle of the sprite's roof band
# where along = .5 - z / length. Each region is inset by PLAN_UV_PAD so a bilinear tap on an edge stays inside it.
# The region choice is the shader's rule read once per face instead of once per fragment: top faces (normal mostly
# up) and faces well inside the outline read the plan; a flank face inside the silhouette's rim band reads its side's
# flank panel; a nose/tail face inside the end band reads the end panel; everything else takes the plan.
PLAN_UV_PAD = 0.008
PLAN_UV_REGIONS = {
    "plan": (0.0, 0.0, 0.75, 0.75),
    "flank_l": (0.75, 0.0, 0.875, 0.75),
    "flank_r": (0.875, 0.0, 1.0, 0.75),
    "rear": (0.0, 0.75, 0.45, 1.0),
    "front": (0.45, 0.75, 0.90, 1.0),
    # The roof is one flat colour the renderer samples from a small central patch of the sprite's own roof band
    # (models3d_draw.cpp: BuildCarSheet) — the sprite's roof is drawn across the whole body width with its own
    # shading and highlights, and stretched over the 3D roof those read as patches, not lacquer.
    "roof": (0.90, 0.75, 1.0, 1.0),
}

# Styles whose roof wears the sprite's own plan art instead of that one flat colour. Empty since turn 559 (the
# Medicar's roof is lacquered like every other car — user: "użyć lakierowania, zamiast nakładania tekstury" — since
# its sprite draws no roof band for the flat colour to sample) but for the Fire Truck (turn 793): the sprite's
# top-down drawing of its deck IS the hose bed — the corrugated silver bed, its red coamings, the pump panel and the
# turret's round housing — so the deck wears that art instead of one flat colour sampled from its middle (which
# flattened the whole bed into cream). The 3D bed is built on top of it (add_roof_extras) and the art paints the
# shoulders and coamings the geometry leaves bare. The taxis (turn 795): their sprites draw the black-and-white
# checker stripe running the length of the car's top — the roof and bonnet wear that plan art instead of one flat
# yellow sampled from the roof band (the model's roof reads the plan right out to the silhouette edge, the same as
# the fire engine's deck).
PLAN_ROOF_STYLES = ("fire", "taxi")


def plan_uv(region, fu, fv):
    """The uv of one point of a region: fu across it, fv along it (both 0..1), inset by PLAN_UV_PAD. The atlas rows
    run top to bottom (row 0 is the sheet's first row, as the renderer uploads it), while Blender's uv has v = 0 at
    the bottom and the glTF exporter writes 1 - v, so the returned v is already in the file's own sense."""
    u0, v0, u1, v1 = PLAN_UV_REGIONS[region]
    pad = PLAN_UV_PAD
    return (u0 + pad + (u1 - u0 - 2.0 * pad) * fu, 1.0 - (v0 + pad + (v1 - v0 - 2.0 * pad) * fv))


def bake_plan_uv():
    """Write the plan-atlas uv of every face of a paint material (see PLAN_UV_REGIONS)."""
    rim = spec.get("rim") or {}
    band_x = float(rim.get("band_px") or 0.0) * cell_x
    end_rear_z = float(rim.get("end_rear_px") or 0.0) * cell_z
    end_front_z = float(rim.get("end_front_px") or 0.0) * cell_z
    top = max((v.co.z for v in bm.verts), default=0.0)
    # Turn 981 (review 2, D1-2.1): a roof the sprite paints a livery/emblem on (the Z-Type's yellow Z, the
    # GT-A1's roundel, the gang emblems) wears the plan art instead of one flat colour sampled from its middle.
    _roof_livery = bool((spec.get("glass") or {}).get("roof_livery")) or int(spec.get("car", -1)) in (70, 19)
    flat_roof = style not in PLAN_ROOF_STYLES and not _roof_livery and not roof_stripe_livery()
    # A van's roof aerial (and the bus's) stands well above the body: the height fraction the atlas layout uses
    # is the body's, so the model's top is capped at its own width (the renderer does the same: CarSheetTexture).
    top = min(top, width)
    if top <= 1e-4 or width <= 1e-4 or length <= 1e-4:
        return
    bm.normal_update()
    for face in bm.faces:
        # A glass pane of a canopy (uv_role 2): the dome the sprite draws from above, so the pane reads its glass band
        # through the plan uv instead of staying at the flat material tint (the Schmidt's and Stinger's domes read
        # as one black balloon).
        if face[uv_role_layer] == 2 and "glass" in MATERIALS[face.material_index]:
            for loop in face.loops:
                co = loop.vert.co
                fx = min(1.0, max(0.0, co.x / width + 0.5))
                along = min(1.0, max(0.0, 0.5 + co.y / length))
                loop[uv_layer].uv = plan_uv("plan", fx, along)
            continue
        if "paint" not in MATERIALS[face.material_index]:
            continue
        n = Vector(face.normal)
        if n.length_squared < 1e-12:
            continue
        n.normalize()
        # Blender's axes are (x, -z model, y model): the model's normal is (x, z, -y) of Blender's.
        nx, ny, nz = n.x, n.z, -n.y
        centre = face.calc_center_median()
        cx, cz = centre.x, -centre.y
        cy = centre.z
        # A face near the silhouette's own edge in x: the sprite's plan there is not roof or bonnet but the outline
        # ring the art draws around the body (dark, anti-aliased). Those faces wear the flank band/panel, whatever
        # their normal says: a box body's whole top arc (a van's roof turning down into its flank) is that close to
        # the widest point, and reading the plan there stamped the sprite's dark edge on the shoulder as blue zigzags
        # (the van's A pillar and rear corner). The same goes for a face near either end of the body in z: the plan's
        # first and last rows are the sprite's bumper ring, and an up-facing face there takes the end band instead.
        # The silhouette's own half width at this z, not the box's full width: a narrow nose or tail (a 1940s bonnet
        # or a tapered boot) has abs(cx) far inside 0.5 * width, and the old test read those faces as interior and
        # sampled the plan's black outline ring / transparent corner instead of the flank panel.
        local_half = max(0.02, raw_half_width_at(cz))
        near_edge = local_half - abs(cx) <= band_x + 0.5 * cell_x
        front_side = cz < 0.0
        band_z = (end_front_z if front_side else end_rear_z) + 0.5 * cell_z
        near_end = 0.5 * length - abs(cz) <= band_z
        end_role = "front" if front_side else "rear"
        # A top face on the roof itself (inside a roof plate's z range, at its own height): the roof wears one flat
        # colour sampled from a small central patch of the sprite's roof band, not the top-down art stretched across
        # it. The upper edge of the y window keeps the deck beside the cabin (at the belt line, in the same z) out.
        on_roof = False
        if ny > 0.7 and flat_roof:
            for roof_y, roof_z0, roof_z1 in BODY.roof_plates:
                if roof_z0 - 1e-3 <= cz <= roof_z1 + 1e-3 and cy >= roof_y - max(0.02, (roof_y - base) * 0.30):
                    on_roof = True
                    break
        # The bonnet wings (turn 866): outboard of the catwalk valley the section's top is the fender, which the
        # sprite paints in the body's second colour (the Medicar's red wings either side of the cream bonnet, the
        # Cop Car's navy ones either side of the pale bonnet); the bonnet's lid and the steep valley wall between
        # the two are the bonnet's own paint. None of it is the flat roof lacquer the rest of the body wears.
        wing_valley = wing_crest = None
        if BODY.wing_zone is not None and BODY.wing_zone[0] <= cz <= BODY.wing_zone[1]:
            wing_valley, wing_crest = wing_edges(local_half, BODY.wing_zone[2](cz))
        if face[uv_role_layer] == 3:
            role = "plan"
        elif face[uv_role_layer] == 1:
            role = "panel"
        elif on_roof:
            role = "roof"
        elif ny > 0.7:
            if style in ("medicar", "police"):
                # Turn 559: the Medicar's roof and bonnet are one flat lacquer (the sheet's roof region — the body's
                # paint, since the sprite has no roof band): no plan art stretched over them, and no rim band near the
                # edges (that seam was the zigzag of light and dark triangles of turn 538).
                # Turn 564: the Cop Car too — its sprite's bonnet art (the painted ribs and the windscreen line) read
                # as a blurred texture smeared over the hood ("czy nie jest oteksturowany"); the police livery stays
                # the pale top against the dark flank band, and the light bar is the model's own 3D piece.
                # Turn 866: the fender's top (outboard of the valley) takes the flank's lacquer instead — the
                # sprite's bonnet rows paint that band the side colour, and with the whole top one lacquer the
                # wings came out cream and only the valley wall red, the opposite of the art.
                role = "flank" if (wing_valley is not None and abs(cx) > wing_valley) else "roof"
            elif not flat_roof:
                # The roof is the sprite's own art (PLAN_ROOF_STYLES): one continuous plan mapping right out to the
                # edge. The rim band a top face near the edge would otherwise take met the plan at |x| ≈ 0.58 of the
                # half width — a face-centre test on a smooth roof, so the seam was a sawtooth of light and dark
                # triangles across the Medicar's bonnet and roof (user, turn 538: "lakierowanie jest popsute, zawiera
                # jakieś rąby i trójkąty").
                role = "plan"
            elif BODY.body_layout == "onebox":
                # A one-box body (van, bus, APC, buggy, train) has a flat roof all the way to its ends, so every
                # top face outside the roof plate wears the roof's own flat colour instead of the sprite's end
                # walls drawn in perspective (item 26b, turn 477) or the flank band near the widest point.
                role = "roof"
            else:
                # Turn 596: every other up-facing face reads the plan right out to the silhouette edge — no switch
                # to flank/end by a per-face proximity test in the middle of a smooth surface. The switch made
                # neighbouring triangles of a curved bonnet or shoulder sample two different regions (plan vs flank
                # band) and showed as a sawtooth along the body; the runtime sheet cleans the outline ring out
                # of the plan and the flank fades to the same paint, so the plan edge blends instead.
                role = "plan"
        elif abs(nx) >= abs(nz) and abs(nx) > 0.15:
            if wing_crest is not None and abs(cx) < wing_crest:
                # The valley wall: the steep face from the bonnet's edge down to the catwalk beside the fenders.
                # It is the bonnet's paint (the sprite's cream runs up to the valley), not the flank — the flank
                # starts at the fender's crest and its outer wall.
                role = "roof"
            elif near_edge:
                role = "flank"
            else:
                # A sideways face well inside the outline: the sprite has no side to give it there, so it takes the
                # flank panel's own paint. It used to lean on the plan when it leaned up (a shoulder), and the
                # sprite's top-down windows then came out as dark smears on the painted shoulder; the panel's
                # smooth lacquer is what a flank is.
                role = "panel"
        elif near_end:
            role = end_role
        else:
            # A face facing along the car between the end bands (an arch's inner wall, the underbody): the plan
            # has nothing for it, so it wears the flank panel's paint instead of the sprite's roof picture.
            role = "flank" if near_edge else "panel"
        side_region = "flank_r" if cx > 0.0 else "flank_l"
        for loop in face.loops:
            co = loop.vert.co
            px, py, pz = co.x, co.z, -co.y
            fx = min(1.0, max(0.0, px / width + 0.5))
            t = min(1.0, max(0.0, py / top))
            along = min(1.0, max(0.0, 0.5 - pz / length))
            if role == "plan":
                loop[uv_layer].uv = plan_uv("plan", fx, along)
            elif role == "flank":
                loop[uv_layer].uv = plan_uv(side_region, t, along)
            elif role == "panel":
                loop[uv_layer].uv = plan_uv(side_region, 1.0, along)
            elif role == "roof":
                loop[uv_layer].uv = plan_uv("roof", 0.5, 0.5)
            else:
                loop[uv_layer].uv = plan_uv(role, fx, t)


def fit_sprite_bounds(keep_x=0.95, keep_z=0.92):
    """Każdy model w granicach sprite'a (turn 818). The plan uv maps the sprite's solid art box onto the car
    footprint `width` × `length` (car_info w/h in cells: uPlanSize), and the body's own stations are placed by the
    art's rows (row 0 → +length/2), so the body spans the footprint exactly — but the parts hung on it (bumpers,
    lamps, exhausts, the trains' coupling horns, mirrors) reach past the art's first and last rows: 82 of 83 models
    were 0.01–0.19 cells longer than the sprite they are painted from. Fit the finished mesh to the footprint:
    centre it, then where an axis overshoots compress only the outer `1 − keep` of each half: across (keep 0) the
    whole width scales — the overshoot there is the flank and the lamps, 1–2 art pixels of the stations' median —
    and along the car (keep 0.80) only the end zones where the bumpers and lamps stand are pressed onto the
    sprite's own first and last rows, so the body the art measured keeps its exact rows. Returns the two
    compression factors (1.0 = the axis already fitted)."""
    def axis(get, set_, extent, keep):
        # No shift: the body's rows are the art's rows, and the art box is centred on the model's origin — the plan uv
        # (0.5 - z / length) reads it that way. Only the side that overshoots is pressed onto the footprint edge.
        half = extent * 0.5
        lo = min(get(v) for v in bm.verts)
        hi = max(get(v) for v in bm.verts)
        k = 1.0
        for sign, amax in ((1.0, hi), (-1.0, -lo)):
            if amax <= half + 1e-6:
                continue
            lim = half * keep
            kk = ((half - lim) / (amax - lim)) if amax - lim > 1e-6 else 0.0
            k = min(k, kk)
            for v in bm.verts:
                a = get(v) * sign
                if a > lim:
                    set_(v, sign * (lim + (a - lim) * kk))
        return k

    kx = axis(lambda v: v.co.x, lambda v, x: setattr(v.co, "x", x), width, keep_x)
    ky = axis(lambda v: v.co.y, lambda v, y: setattr(v.co, "y", y), length, keep_z)
    return kx, ky


fit_sx, fit_sy = fit_sprite_bounds()
stage_done("fit")
bake_plan_uv()
stage_done("uv")


def weld_body(dist=1e-5):
    """Scala karoserię w jedną siatkę (turn 815): `V()` daje każdemu kawałkowi własne wierzchołki, więc stykające się
    kawałki jednego materiału (pasy nadwozia, błotniki, pokrywa, pas przedni) stoją na dwóch wierzchołkach w tym
    samym punkcie i cieniują się jak dwie osobne powierzchnie — na łączeniu widać próg. Zespawanie wierzchołków o
    tym samym położeniu i tym samym materiale (wierzchołek na styku dwóch materiałów zostaje: eksporter i tak
    rozdziela prymitywy po materiale) scala je w jeden ciągły płat, a jego normalne są uśredniane. Zwraca liczbę
    zespawnych wierzchołków."""
    # Per material, `remove_doubles` (turn 832, the review): the old hash grid (round(v.co * 1/dist)) missed pairs whose
    # coordinates straddle a cell boundary — two vertices 1e-9 apart either side of x = k/dist landed in different
    # cells and stayed apart. A vertex shared by two materials is left to both (the exporter splits primitives per
    # material anyway, and `unify_paint_normals` handles the paint/door seam).
    by_mat = {}
    for v in bm.verts:
        mats = {f.material_index for f in v.link_faces}
        if len(mats) != 1:
            continue
        by_mat.setdefault(next(iter(mats)), []).append(v)
    welded = 0
    for vs in by_mat.values():
        if len(vs) < 2:
            continue
        before = len(bm.verts)
        bmesh.ops.remove_doubles(bm, verts=vs, dist=dist)
        welded += before - len(bm.verts)
    if welded:
        bm.verts.ensure_lookup_table()
        bm.edges.ensure_lookup_table()
        bm.faces.ensure_lookup_table()
    return welded


welded_n = weld_body()
stage_done("weld")


def check_mesh():
    """The finished mesh against the invariants the exporter and the renderer rely on. Raises on what would corrupt
    the file or the draw ranges (an empty mesh, non-finite coordinates, a face on a material slot that does not
    exist) and returns the counts the build log prints. Zero-area faces and non-manifold edges (shared by more than
    two faces; boundary edges are normal — the glass panes are open sheets) are reported, not raised: the audit
    tools (`tools/audit/audit_car_models.py`, `carcheck.py`) judge the model itself."""
    bad_verts = sum(1 for v in bm.verts if not all(math.isfinite(c) for c in v.co))
    bad_mats = sum(1 for f in bm.faces if not 0 <= f.material_index < len(MATERIALS))
    if not bm.faces or bad_verts or bad_mats:
        raise SystemExit("%s: mesh check failed: %d faces, %d non-finite vertices, %d faces on a bad material slot" % (
            spec_path, len(bm.faces), bad_verts, bad_mats))
    zero_area = sum(1 for f in bm.faces if f.calc_area() < 1e-12)
    boundary = sum(1 for e in bm.edges if len(e.link_faces) == 1)
    non_manifold = sum(1 for e in bm.edges if len(e.link_faces) > 2)
    return len(bm.verts), len(bm.faces), zero_area, boundary, non_manifold


verts_n, faces_n, zero_area, boundary, non_manifold = check_mesh()
stage_done("check")
me = bpy.data.meshes.new("Car")
bm.to_mesh(me)
bm.free()
# The other half of the weld pass: a smooth face shades by its vertex normals, so an edge between two smooth faces is
# hard only where the surface really creases (a shoulder step, a wheel-arch lip); panels built flat (`quad`/`box`)
# keep their own flat faces. 40 degrees: the loft's arcs turn a few degrees a ring, its creases far more.
me.set_sharp_from_angle(angle=math.radians(40.0))


def unify_paint_normals(mesh, angle_deg=40.0):
    """Normalne lakieru i lakierowanych drzwi liczone razem (turn 832, the review): glTF dzieli siatkę po
    materiale, więc drzwi (`car_paint_door_N`) mają własne wierzchołki na tej samej krawędzi co lakier ciała — gdy
    drzwi są zamknięte, wzdłuż szwu zostawała widoczna krawędź cienia, której na gładkiej burcie nie ma. Dla każdej
    grupy wierzchołków w tym samym punkcie liczymy normalną ze wszystkich ścianek lakieru (drzwi włącznie) w granicy
    `angle_deg`, więc szew cieniuje się jak jedna powierzchnia, a twarde krawędzie (kąt większy) zostają twarde.
    Ustawiamy ją jako normalne pętli (`normals_split_custom_set`), żeby eksporter zapisał ją w NORMAL."""
    cosang = math.cos(math.radians(angle_deg))
    family = {PAINT} | set(range(DOOR_FIRST, DOOR_FIRST + 4)) | \
        set(range(REAR_DOOR_L, REAR_DOOR_L + 4)) | set(range(REAR_DOOR_R, REAR_DOOR_R + 4))
    loops = mesh.loops
    current = [Vector(c.vector) for c in mesh.corner_normals]
    mat_of_loop = [0] * len(loops)
    for poly in mesh.polygons:
        for li in range(poly.loop_start, poly.loop_start + poly.loop_total):
            mat_of_loop[li] = poly.material_index
    groups = {}
    for li, loop in enumerate(loops):
        if mat_of_loop[li] not in family:
            continue
        co = mesh.vertices[loop.vertex_index].co
        key = (int(round(co.x * 1e5)), int(round(co.y * 1e5)), int(round(co.z * 1e5)))
        groups.setdefault(key, []).append(li)
    changed = 0
    for idxs in groups.values():
        if len(idxs) < 2 or len({mat_of_loop[li] for li in idxs}) < 2:
            continue
        # Loops at one point that shade as one surface: the connected groups of loops within `angle_deg` of each
        # other (union-find), each given the average of its own members — so both sides of the seam get exactly the
        # same normal (averaging each loop against its own neighbourhood left the two sides a hair apart).
        parent = list(range(len(idxs)))

        def find(a):
            while parent[a] != a:
                parent[a] = parent[parent[a]]
                a = parent[a]
            return a

        for a in range(len(idxs)):
            for b in range(a + 1, len(idxs)):
                if current[idxs[a]].dot(current[idxs[b]]) >= cosang:
                    ra, rb = find(a), find(b)
                    if ra != rb:
                        parent[rb] = ra
        comps = {}
        for a in range(len(idxs)):
            comps.setdefault(find(a), []).append(a)
        for members in comps.values():
            if len(members) < 2:
                continue
            if len({mat_of_loop[idxs[a]] for a in members}) < 2:
                continue
            acc = Vector((0.0, 0.0, 0.0))
            for a in members:
                acc += current[idxs[a]]
            if acc.length < 1e-6:
                continue
            acc.normalize()
            for a in members:
                current[idxs[a]] = acc.copy()
                changed += 1
    if changed:
        mesh.normals_split_custom_set([tuple(n) for n in current])
    return changed


unified_n = unify_paint_normals(me)
stage_done("normals")

for name in MATERIALS:
    me.materials.append(bpy.data.materials[name])
body = bpy.data.objects.new("Car", me)
scene.collection.objects.link(body)

glb_out = os.path.abspath(glb_out)
try:
    os.makedirs(os.path.dirname(glb_out), exist_ok=True)
except OSError as error:
    raise SystemExit("%s: cannot create the output folder for %s: %s" % (spec_path, glb_out, error))
if _IN_SCENE:
    # The in-scene wrapper supplies `_skip_export` (a marker file so the check below passes); the open scene is
    # neither selected nor exported.
    result = globals()["_skip_export"](filepath=glb_out)
else:
    bpy.ops.object.select_all(action='SELECT')
    try:
        result = bpy.ops.export_scene.gltf(filepath=glb_out, export_format='GLB', use_selection=True,
                                           export_yup=True, export_apply=True, export_animations=False,
                                           export_extras=True)
    except Exception as error:
        raise SystemExit("%s: glTF export failed: %s" % (spec_path, error))
if "FINISHED" not in (result or ()) or not os.path.isfile(glb_out) or os.path.getsize(glb_out) == 0:
    raise SystemExit("%s: glTF export wrote nothing to %s (%s)" % (spec_path, glb_out, result))
stage_done("export")
print("built %s (%s/%s, %s) -> %s (%d faces, %d verts, zero-area %d, boundary %d, non-manifold %d, welded %d, "
      "unified %d, fit %.4f %.4f)" % (
          spec_path, kind, style, spec.get("name", ""), glb_out, faces_n, verts_n, zero_area, boundary, non_manifold,
          welded_n, unified_n, fit_sx, fit_sy))
if _BUILD_STATS is not None:
    print("stats %s: %s (total %.2f s)" % (
        spec.get("name", ""), ", ".join("%s %.3f" % (name, secs) for name, secs in _BUILD_STATS),
        sum(secs for _name, secs in _BUILD_STATS)))
