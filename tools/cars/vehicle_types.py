"""The GTA2 vehicle roster: model id -> name, body kind and style, for the model generator.

The names are the retail game's own, from `GTA2 DATA/data/nyc.gci` (the `{Name}` header of each car block, in
`car_model_enum` order; the enum itself lives in `Source/enums.hpp`). The 83 records cover model ids 0..86 with four
unused slots (9, 15, 20, 43). The body kind is what the Blender builder (`tools/models/blender/build_car.py`) switches on:
a 1950s sedan, a low sports coupé, a one-box van or bus, a cab-plus-box truck, a pickup, a tank, a trailer, a train...
The style names the variant details (roof hot dog, fire ladder, taxi sign, ...).

Derived from the game's car table (dims, window spans, flags, wheels) and the vehicle descriptions in
https://gta.fandom.com/wiki/Vehicles_in_GTA_2; the measured numbers are in STATUS-3D.md.

    python3 tools/cars/vehicle_types.py            # prints the roster
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import os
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
BODY_SHAPES = {
    42: "fastback",   # A-Type
    70: "fastback",   # Z-Type
    36: "hypercar",   # Schmidt: a low mid-engine car drawn as one glass canopy, no boot, splitter and diffuser
    # The Stinger: a two-seater whose cockpit is a bubble — dome over the windscreen, barrel over the seats and a
    # cone that closes to a ridge on the boot. The boot and the tail keep the body's full width (unlike the
    # Schmidt, whose whole tail sinks into the cone).
    46: "bubble",
}

# Cars whose doors lift instead of swinging out on a vertical hinge. `tools/cars/doors.py` measures the same signature from
# the game's own opening frames (a solid panel lying flat, out from the flank, longer along the body than it stands
# out of it: `lift` in doors.json); the model writes `extras.swing = "up"` on the door's materials and the renderer
# then turns the panel about the roof line, its underside towards the sky, instead of about a vertical hinge.
DOOR_SWINGS = {
    36: "up",   # Schmidt
}


def body_shape(model):
    """The named body shape of a model id, or "" for the default three-box body."""
    return BODY_SHAPES.get(int(model), "")


def door_swing(model):
    """How the doors of a model open: "up" for a lift, "" for a hinge on the flank."""
    return DOOR_SWINGS.get(int(model), "")


def vehicle(model):
    """(name, kind, style) for a model id; a model the table does not name stays a plain car."""
    return VEHICLES.get(int(model), ("Car %d" % int(model), "car", "saloon"))


def main():
    for model in sorted(VEHICLES):
        name, kind, style = VEHICLES[model]
        print("%2d %-20s %-8s %s" % (model, name, kind, style))
    return 0


if __name__ == "__main__":
    sys.exit(main())
