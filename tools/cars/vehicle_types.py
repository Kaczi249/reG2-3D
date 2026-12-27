"""The GTA2 vehicle roster: model id -> name, body kind and style, for the model generator.

The names are the retail game's own, from `<game folder>/data/nyc.gci` (the folder read by `GTA2_DIR` / `RECOMPLAUNCHER_DATA` or the per-user setup folder) (the `{Name}` header of each car block, in
`car_model_enum` order; the enum itself lives in `Source/enums.hpp`). The 83 records cover model ids 0..86 with four
unused slots (9, 15, 20, 43). The body kind is what the Blender builder (`tools/models/blender/build_car.py`) switches on:
a 1950s sedan, a low sports coupé, a one-box van or bus, a cab-plus-box truck, a pickup, a tank, a trailer, a train...
The style names the variant details (roof hot dog, fire ladder, taxi sign, ...).

Derived from the game's car table (dims, window spans, flags, wheels) and the vehicle descriptions in
https://gta.fandom.com/wiki/Vehicles_in_GTA_2; the measured numbers are in STATUS-3D.md.

The side elevation (`PROFILES`, `STYLE_OVERRIDES`, `profile(kind, style)`) is the heights the plan
cannot show: a sprite is a photograph of the car's top, so how tall the body is, where the sill
ends, where the belt line runs and how far up the windows go are **guessed** — kept in one table so
one number moves every vehicle of that kind the same way.

What each number is:

    height     body height as a multiple of the sprite's width (before the clamp in the builder); for passenger
               kinds build_threebox/build_beetle cap it at pedestrian height (~0.33 of a cell, NPC ~0.36)
    sill       top of the dark rocker/skirt band at the very bottom, as a fraction of the body's height
    belt       bottom of the side glass (the belt line)
    win_top    top of the side glass: the roof line
    top_scale  how wide the roof is against the belt — the tumblehome; the shoulder is the section's own arc
    window     which parts of the side carry glass: "cab" (the cab's door window), "full" (a window band all along,
               with pillars), "slit" (an armoured car's slits), "none" (a box car)
    rake       where the cab's roof starts, as a fraction of the length (one-box and cab kinds); 0 = no rake
    rear_rake  where the rear glass starts, as a fraction of the length (0 = the back is a door, not a window)
    bonnet     the length of a bonnet deck in front of the windscreen, as a fraction of the length (only the
               Medicar: the other one-box bodies are cab-over, their windscreen starting at the nose)
    bonnet_top its height, as a fraction of the body's height (the belt line, so the hood trim sits on it)

    python3 tools/cars/vehicle_types.py              # roster and profile table
    python3 tools/cars/vehicle_types.py types        # roster only
    python3 tools/cars/vehicle_types.py profiles     # profile table only
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import sys


# model id: (display name, kind, style)
VEHICLES = {
    0: ("Romero", "car", "coupe"),
    1: ("Wellard", "car", "saloon"),
    2: ("Aniston BD4", "sports", "coupe"),
    3: ("Pacifier", "apc", "apc"),
    4: ("G4 Bank Van", "van", "bank"),
    5: ("Beamer", "sports", "convertible"),
    6: ("Box Car", "train", "boxcar"),
    7: ("Box Truck", "truck", "box"),
    8: ("Bug", "beetle", "bug"),
    10: ("Bulwark", "car", "saloon"),
    11: ("Bus", "bus", "city"),
    12: ("Cop Car", "car", "police"),
    13: ("Minx", "compact", "convertible"),
    14: ("Eddy", "car", "saloon"),
    16: ("Panto", "compact", "hatch"),
    17: ("Fire Truck", "truck", "fire"),
    18: ("Shark", "car", "saloon"),
    19: ("GT-A1", "sports", "race"),
    21: ("Garbage Truck", "truck", "garbage"),
    22: ("Armed Land Roamer", "compact", "jeep"),
    23: ("Hot Dog Van", "van", "hotdog"),
    24: ("Hot Dog Dummy 1", "van", "hotdog_noprop"),
    25: ("Hot Dog Dummy 2", "van", "hotdog_noprop"),
    26: ("Hot Dog Dummy 3", "van", "hotdog_noprop"),
    27: ("Ice-Cream Van", "van", "icecream"),
    28: ("Dementia Limousine", "limo", "limo"),
    29: ("Dementia", "compact", "micro"),
    30: ("Land Roamer", "compact", "jeep"),
    31: ("Jefferson", "sports", "coupe"),
    32: ("Stretch Limousine", "limo", "limo"),
    33: ("Sports Limousine", "limo", "limo"),
    34: ("Medicar", "van", "medicar"),
    35: ("Benson", "sports", "coupe"),
    36: ("Schmidt", "compact", "saloon"),
    37: ("Miara", "sports", "coupe"),
    38: ("Big Bug", "beetle", "buggy"),
    39: ("Morton", "sports", "coupe"),
    40: ("Maurice", "compact", "saloon"),
    41: ("Pickup", "pickup", "pickup"),
    42: ("A-Type", "sports", "coupe"),
    44: ("Arachnid", "sports", "roadster"),
    45: ("Spritzer", "sports", "coupe"),
    46: ("Stinger", "sports", "coupe"),
    47: ("Meteor", "sports", "coupe"),
    48: ("Meteor", "sports", "coupe"),
    49: ("Hachura", "sports", "coupe"),
    50: ("B-Type", "car", "saloon"),
    51: ("Taxi Xpress", "car", "taxi"),
    52: ("SWAT Van", "van", "swat"),
    53: ("Michelli Roadster", "sports", "roadster"),
    54: ("Tank", "tank", "tank"),
    55: ("Tanker", "trailer", "tanker"),
    56: ("Taxi", "car", "taxi"),
    57: ("T-Rex", "sports", "coupe"),
    58: ("Tow Truck", "tow", "tow"),
    59: ("Train", "train", "loco"),
    60: ("Train Cab", "train", "coach"),
    61: ("Train FB", "train", "flatbed"),
    62: ("Trance-Am", "sports", "muscle"),
    63: ("Truck Cab", "tractor", "tractor"),
    64: ("Truck Cab SX", "tractor", "tractor"),
    65: ("Container", "trailer", "container"),
    66: ("Transporter", "trailer", "transporter"),
    67: ("TV Van", "van", "tv"),
    68: ("Van", "van", "van"),
    69: ("U-Jerk Truck", "pickup", "pickup"),
    70: ("Z-Type", "sports", "coupe"),
    71: ("Rumbler", "sports", "coupe"),
    72: ("Wreck 0", "wreck", "wreck"),
    73: ("Wreck 1", "sports", "wreck"),
    74: ("Wreck 2", "car", "wreck"),
    75: ("Wreck 3", "car", "wreck"),
    76: ("Wreck 4", "truck", "wreck"),
    77: ("Wreck 5", "car", "wreck"),
    78: ("Wreck 6", "compact", "wreck"),
    79: ("Wreck 7", "truck", "wreck"),
    80: ("Wreck 8", "van", "wreck"),
    81: ("Wreck 9", "car", "wreck"),
    82: ("Jagular XK", "sports", "coupe"),
    83: ("Furore GT", "sports", "coupe"),
    84: ("Special Agent Car", "car", "saloon"),
    85: ("Hot Dog Dummy 4", "van", "hotdog_noprop"),
    86: ("Karma Bus", "bus", "school"),
}


# The body shape, where the plan alone does not say what the roof does between the screens. The roster's two Zaton
# cars (the A-Type 42 and the Z-Type 70) are 1940s bodywork: no flat boot behind the cabin — the roof runs back into
# a long deck that falls to the tail and the rear window is set into that slope (a fastback); the screens are arcs
# that sweep round into the pillars, so a windscreen is deeper than the straight band the centre line measures; and
# the nose carries a tall, narrow chrome grille between the headlamps. Everything else is the generic three-box
# saloon of the builder. Keyed by model id; `body_shape` returns "" for the default three-box shape.
#
# The 1940s/50s split (turn 568): "pontoon_40s" is the pre-war/1940s body — a narrow central hull with a bullnose
# bonnet and vertical chrome grille, separate lower pontoon fenders over both axles, running boards under the doors
# and a rounded teardrop tail with no fins. "finned_50s" is the full-width late-1950s cruiser (chrome spear, tail
# fins): the builder's existing three-box body. "tapered" (Romero) and "fastback" (A-Type, Z-Type) gained the same
# 1940s hull as part of that turn and keep their own tail/fastback deck.
BODY_SHAPES = {
    # The Romero: a coupe whose tail draws in and falls away over its last quarter (the sprite's outline is a
    # full-width rectangle to the bumper, which the builder lofted into a slab — the user asked for a slimmer tail).
    0: "tapered",
    1: "pontoon_40s",   # Wellard
    10: "pontoon_40s",  # Bulwark
    12: "finned_50s",   # Cop Car
    14: "pontoon_40s",  # Eddy
    18: "pontoon_40s",  # Shark
    28: "pontoon_40s",  # Dementia Limousine
    29: "pontoon_40s",  # Dementia
    31: "pontoon_40s",  # Jefferson
    32: "finned_50s",   # Stretch Limousine
    35: "pontoon_40s",  # Benson
    39: "pontoon_40s",  # Morton
    42: "fastback",     # A-Type (1940s fastback)
    50: "pontoon_40s",  # B-Type
    51: "pontoon_40s",  # Taxi Xpress
    56: "pontoon_40s",  # Taxi
    62: "finned_50s",   # Trance-Am
    70: "fastback",     # Z-Type (1940s fastback)
    74: "pontoon_40s",  # Wreck 2
    75: "pontoon_40s",  # Wreck 3
    77: "pontoon_40s",  # Wreck 5
    84: "finned_50s",   # Special Agent Car
    36: "hypercar",   # Schmidt: a low mid-engine car drawn as one glass canopy, no boot, splitter and diffuser
    # The Stinger: a two-seater whose cockpit is a bubble — dome over the windscreen, barrel over the seats and a
    # cone that closes to a ridge on the boot. The boot and the tail keep the body's full width (unlike the
    # Schmidt, whose whole tail sinks into the cone).
    46: "bubble",
}

# Shapes whose art is trusted over the game's car-table window offsets (the sprite draws the shape itself). The
# default three-box and "finned_50s" keep the table's cabin placement.
ART_TRUSTED_SHAPES = ("tapered", "fastback", "hypercar", "bubble", "pontoon_40s")


def shape_trusts_art(model):
    """True when the car's declared body shape makes the sprite art the authority over the table's window offsets."""
    return body_shape(model) in ART_TRUSTED_SHAPES

# Cars whose doors lift instead of swinging out on a vertical hinge (turn 500: every car's opening frames were
# reviewed again — `tools/cars/spritescan.py doors` measures the same signature: the panel keeps its long axis along
# the body through the frames and is drawn as a plate, not an edge; `lift` in doors.json). The model writes
# `extras.swing = "up"` on the door's materials and the renderer then turns the panel about the roof line (the top
# outer corner of the door, shader's uDoorLift branch), its underside towards the sky, instead of about a vertical
# hinge.
DOOR_SWINGS = {
    1: "up",    # Wellard: the panel lifts flat out of the flank, dark underside with its trim along the top edge
    35: "up",    # Benson: the panel stands up over the cabin, a sliver of it past the flank
    36: "up",    # Schmidt: the big cream panel lies flat beside the flank (sprite rows 25..43)
    83: "up",    # Furore GT: the panel lifts up and out at an angle, its light face towards the sky
}

# Cars whose split windscreen the measurement cannot be trusted on: the art does not paint their screens dark enough
# for the glass rows to be measured, so the band the split is read from comes from the game's car table instead
# (`synthetic` in the spec) and the brightness test can fire on whatever the sprite draws there — a grille, a bonnet
# or the cargo. The sprites were checked one by one: these have no pillar down the middle of the screen.
# Keyed by model id; `split_screen` returns None for the cars whose measurement stands.
SPLIT_SCREENS = {
    6: False,    # Box Car: a box car has no windscreen; the band is the box's side panel
    # Turn 587: the Cop Car (12) came off this list. Turn 553 read its pale centre strip as the roof light bar, but
    # the bar sits on the roof (rows 72..95 of the flipped sprite) while the measured windscreen band (40..44) is
    # the art's two dark panes either side of a pale pillar — the art draws a split screen there.
    # Turn 795: the Fire Truck (17) came off this list. The scanner's glass classifier is hue-based (cool window
    # colours) and this sprite paints its screen near-white, so `_measured_windows()` returns None, the band comes
    # from the game's table (rows 31..42, which land on the art's pale screen) and no post was ever read. The
    # sprite does draw the pillar: the screen band (flipped rows 34..41) is two panes either side of a 4 px darker
    # strip at columns 40..43 of 84 — 0.036 of the body's width, on the centre line. `SPLIT_SCREENS` keys the
    # override; the builder's default post for an unmeasured one is 0.016 half-width (32 mm), the art's 30 mm.
    17: True,
    19: False,   # GT-A1: the band is the white roundel painted across the roof
    34: False,   # Medicar: the band is the bonnet front, not a screen
    42: False,   # A-Type: the bands are the roof's own centre highlight (the art splits its rear V instead)
    50: False,   # B-Type: the bright stripe down the middle is the body's own centre chrome line
    65: False,   # Container: a container on a chassis has no cab
    66: False,   # Transporter: the band is the car deck, not a cab screen
    69: False,   # U-Jerk Truck: the band is the hood front (grille and badge)
    85: False,   # Hot Dog Dummy 4: the band is the hot dog on the roof
    # Turn 845: the Stretch Limousine (32) came off the synthetic band — `SpriteParts._band_from_profile` re-read its
    # cabin rows off the art (66..192) because the game's table band sat ~13 rows ahead of the doorways. On those
    # rows the art's bright centre column is the glass's own highlight (bluish, 0.38/0.39/0.50 against the warm
    # bonnet chrome 0.60/0.56/0.49), not a pillar: the row-by-row post test read it as a split screen.
    32: False,
    # Turn 787: the vans' windscreens are two panes either side of a painted centre post (the 1950s delivery van the
    # user asked for). The band is table-placed on every one of them (`synthetic`), so the row-by-row post test has
    # no glass to read; the art draws the post and the builder splits the screen at `windscreen_post`.
    4: True, 23: True, 24: True, 25: True, 26: True, 27: True, 52: True, 67: True, 68: True, 80: True, 85: True,
}


def body_shape(model):
    """The named body shape of a model id, or "" for the default three-box body."""
    return BODY_SHAPES.get(int(model), "")


def door_swing(model):
    """How the doors of a model open: "up" for a lift, "" for a hinge on the flank."""
    return DOOR_SWINGS.get(int(model), "")


def split_screen(model):
    """(True/False) where the measured split windscreen has to be overridden, None where the measurement stands."""
    return SPLIT_SCREENS.get(int(model))


def vehicle(model):
    """(name, kind, style) for a model id; a model the table does not name stays a plain car."""
    return VEHICLES.get(int(model), ("Car %d" % int(model), "car", "saloon"))


# ---- Per-model build switches -------------------------------------------------------------------------------------
# Every one of these is a decision the builder cannot take from the sprite: it was measured model by model and is
# written into the car's spec JSON (`build`: see tools/cars/cars.py) so the whole configuration of a model travels
# with its data. The builder (tools/models/blender/build_car.py) reads them off the spec; the defaults are the fleet
# rule.
#
#   tub_arc      chords a side of the body's cross-section. 8 since turn 994 ("gładka i smukła, a nie ociosany
#                kloc"): the 1940s pontoons have run 8 since turn 970. 4 keeps the old flat-sided ring for the five
#                cars the finer ring hurt — 019 the GT-A1 and 082 the Jagular XK (their chrome crossed the paint,
#                110 and 46 pairs), 072 the Wreck 0 (paint/trim 4) and 026 / 085 the Hot Dog Dummy 3 and 4 (one
#                see-through door cell each).
#   bonnet_wings the 1940s bonnet sculpt (`wing_top_section`: domed narrow bonnet, catwalk valley, fender crests)
#                on a three-box body, turn 991. False on 016 the Panto and 045 the Spritzer: their sprite paints a
#                chrome lip ornament across the fender ridge and the sculpted dome pierces the flat plate
#                (car_chrome/car_paint 30 + 24 pairs).
#   arch_pinch   the pre-D1-1.1 arch section: the station's `y_bottom` is raised before the section is built, so
#                the flank pinches over the axle (turn 989). True on the twelve cars the continuous `y_cut` hurt:
#                037 the side marker, 060 the Train Cab's side glass, 076 the tyre (crossings), and
#                012/017/023/024/025/027/036/041/071 an `--insides` door cell.
BUILD_DEFAULTS = {"tub_arc": 8, "bonnet_wings": True, "arch_pinch": False}

BUILD_OVERRIDES = {
    12: {"arch_pinch": True},
    16: {"bonnet_wings": False},
    17: {"arch_pinch": True},
    19: {"tub_arc": 4},
    23: {"arch_pinch": True},
    24: {"arch_pinch": True},
    25: {"arch_pinch": True},
    26: {"tub_arc": 4},
    27: {"arch_pinch": True},
    36: {"arch_pinch": True},
    37: {"arch_pinch": True},
    41: {"arch_pinch": True},
    45: {"bonnet_wings": False},
    60: {"arch_pinch": True},
    71: {"arch_pinch": True},
    72: {"tub_arc": 4},
    76: {"arch_pinch": True},
    82: {"tub_arc": 4},
    85: {"tub_arc": 4},
}


def build_overrides(model):
    """The model's own build switches with the fleet defaults filled in (a dict, written into the spec's `build`)."""
    out = dict(BUILD_DEFAULTS)
    out.update(BUILD_OVERRIDES.get(int(model), {}))
    return out


# The profile of every kind a builder knows. Fractions are of the body's height, measured from the ground up.
PROFILES = {
    # Cars: the three-box builder has its own proportions (belt at the waist, a raked cabin); the entry here is the
    # body height it scales with.
    "car":     {"height": 0.80, "sill": 0.10, "belt": 0.65, "win_top": 0.93, "top_scale": 0.78, "window": "cab"},
    "sports":  {"height": 0.68, "sill": 0.10, "belt": 0.62, "win_top": 0.93, "top_scale": 0.78, "window": "cab"},
    "compact": {"height": 0.84, "sill": 0.10, "belt": 0.64, "win_top": 0.93, "top_scale": 0.78, "window": "cab"},
    "limo":    {"height": 0.78, "sill": 0.10, "belt": 0.64, "win_top": 0.93, "top_scale": 0.78, "window": "cab"},
    # The Beetle (model 8, "Bug"): one dome from the bonnet over the cabin and down the fastback tail. The glass
    # starts high (0.62) and the crown is narrow (0.52 of the half width) — that tumblehome IS the Beetle's rounded
    # roof, and it is the one number that turns the box back into a dome.
    "beetle":  {"height": 0.88, "sill": 0.10, "belt": 0.62, "win_top": 0.92, "top_scale": 0.52, "window": "cab",
                "rake": 0.33, "rear_rake": 0.0},
    # One-box: a van is a tall cargo box whose cab window sits in its upper quarter — the belt line is above the
    # middle (a driver sits upright, elbow high), the roof is thin, the rocker is a dark skirt. A bus carries its
    # window band lower and all the way along, split by pillars. An armoured car has slits instead. A buggy is low
    # and open. A train car is a long box with a narrow window band.
    # win_top 0.80 -> 0.74: the van's door windows came out nearly as tall as the door itself; a van's cab glass is
    # a narrower band in the upper part of the door.
    # Turn 787: a van is a bonneted delivery van (the Opel Blitz the user showed) — a short bonnet ahead of the cab
    # (the sprite's front panel runs up to the windscreen band's first row, `build_onebox` reads the row off the
    # spec), the screen raked back to where the art's roof band begins, the bonnet's deck at the belt line.
    "van":     {"height": 0.92, "sill": 0.11, "belt": 0.55, "win_top": 0.74, "top_scale": 0.92, "window": "cab",
                "rake": 0.215, "rear_rake": 0.0, "bonnet": 0.16, "bonnet_top": 0.55},
    "bus":     {"height": 0.90, "sill": 0.08, "belt": 0.48, "win_top": 0.74, "top_scale": 0.94, "window": "full",
                "rake": 0.07, "rear_rake": 0.05},
    "apc":     {"height": 0.88, "sill": 0.14, "belt": 0.60, "win_top": 0.76, "top_scale": 0.86, "window": "slit",
                "rake": 0.13, "rear_rake": 0.0},
    "buggy":   {"height": 0.80, "sill": 0.16, "belt": 0.52, "win_top": 0.76, "top_scale": 0.90, "window": "cab",
                "rake": 0.20, "rear_rake": 0.0},
    "train":   {"height": 0.94, "sill": 0.08, "belt": 0.46, "win_top": 0.70, "top_scale": 0.94, "window": "full",
                "rake": 0.0, "rear_rake": 0.0},
    # A wreck is a burnt shell of one of the bodies above: the three-box one (kind "wreck" is car 72 only).
    "wreck":   {"height": 0.80, "sill": 0.10, "belt": 0.65, "win_top": 0.93, "top_scale": 0.78, "window": "cab"},
    # Cab and box: the cab is a tall, narrow box over the front wheels with its glass high (the belt is at the
    # driver's elbow, the roof close above); the cargo behind it is as tall as the kind says — a box truck's body
    # rises above the cab, a pickup's bed rim sits well below it, a tow truck has an empty bed.
    "truck":   {"height": 0.94, "sill": 0.12, "belt": 0.52, "win_top": 0.82, "top_scale": 0.92, "window": "cab",
                "cab_top": 0.88, "cargo_top": 1.00, "cab": 0.28},
    "tow":     {"height": 0.90, "sill": 0.14, "belt": 0.52, "win_top": 0.84, "top_scale": 0.92, "window": "cab",
                "cab_top": 0.88, "cargo_top": 0.36, "cab": 0.40},
    "pickup":  {"height": 0.72, "sill": 0.12, "belt": 0.50, "win_top": 0.84, "top_scale": 0.92, "window": "cab",
                # cab_top 1.00 -> 0.90 (turn 377): the U-Jerk's and the Pickup's cab read too tall next to the
                # sprite (a top-down sprite gives no height); the cab roof sits a tenth of the body height lower.
                "cab_top": 0.90, "cargo_top": 0.62, "cab": 0.45},
    # The conventional semi tractor: long hood (below the belt), tall cab, glass high.
    "tractor": {"height": 0.96, "sill": 0.12, "belt": 0.52, "win_top": 0.82, "top_scale": 0.92, "window": "cab",
                "hood_top": 0.56},
    "trailer": {"height": 0.94, "sill": 0.10, "belt": 0.60, "win_top": 0.80, "top_scale": 0.94, "window": "none"},
    "tank":    {"height": 0.70, "sill": 0.14, "belt": 0.60, "win_top": 0.80, "top_scale": 0.90, "window": "none"},
}

# Styles that change the side elevation rather than only the trim: the cargo body's height.
STYLE_OVERRIDES = {
    ("truck", "garbage"): {"cab": 0.28, "cargo_top": 1.06},
    # Turn 795: the fire engine's bonnet stands higher (hood_top 0.56 -> 0.66 of the cab's rise): the sheet's
    # 1950s engine has a tall bonnet with a big chrome grille, and the taller deck also shortens the windscreen's
    # rake — the screen the user asked to be smaller ("wyższa maska ... odrobinę mniejsza szyba").
    ("truck", "fire"): {"cab": 0.21, "cargo_top": 0.98, "hood_top": 0.66},
    ("truck", "box"): {"cab": 0.26, "cargo_top": 1.00},
    ("van", "hotdog"): {"window": "cab"},
    ("van", "icecream"): {"window": "cab"},
    # The Medicar (model 34) is the one van with a bonnet in front of the cab: the game's own car table puts its
    # front window 32 % down the body (every other van has it at 17 %, `front_window` 17 against 24–30) and the
    # sprite draws the bonnet there, with the windscreen as the short, steep rake behind it. `bonnet` is the deck's
    # length and `bonnet_top` its height (the belt line, where its chrome trim sits); `rake` then starts at the roof.
    ("van", "medicar"): {"bonnet": 0.31, "bonnet_top": 0.61, "rake": 0.35, "height": 0.86},
}

DEFAULT = {"height": 0.85, "sill": 0.10, "belt": 0.52, "win_top": 0.80, "top_scale": 0.90, "window": "cab"}


def profile(kind, style=""):
    """The side elevation of one vehicle: a copy of its kind's entry with the style's overrides applied."""
    out = dict(DEFAULT)
    out.update(PROFILES.get(kind, {}))
    out.update(STYLE_OVERRIDES.get((kind, style), {}))
    out["kind"] = kind
    out["style"] = style
    return out


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else ""
    if what in ("-h", "--help"):
        print(__doc__)
        return 0
    if what not in ("", "types", "profiles"):
        sys.stderr.write("usage: vehicle_types.py [types|profiles]\n")
        return 2
    if what in ("", "types"):
        for model in sorted(VEHICLES):
            name, kind, style = VEHICLES[model]
            print("%2d %-20s %-8s %s" % (model, name, kind, style))
    if what in ("", "profiles"):
        if not what:
            print("")
        print("%-9s %6s %5s %5s %7s %9s %-6s %5s %5s" % ("kind", "height", "sill", "belt", "win_top", "top_scale",
                                                         "window", "rake", "rear"))
        for kind, entry in sorted(PROFILES.items()):
            print("%-9s %6.2f %5.2f %5.2f %7.2f %9.2f %-6s %5.2f %5.2f" % (
                kind, entry.get("height", 0.0), entry.get("sill", 0.0), entry.get("belt", 0.0),
                entry.get("win_top", 0.0), entry.get("top_scale", 0.0), entry.get("window", "-"),
                entry.get("rake", 0.0), entry.get("rear_rake", 0.0)))
        print("style overrides: %s" % ", ".join("%s/%s %s" % (k, s, v) for (k, s), v in sorted(STYLE_OVERRIDES.items())))
    return 0


if __name__ == "__main__":
    sys.exit(main())
