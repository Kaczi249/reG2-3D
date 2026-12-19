"""The side elevation of a vehicle: the heights a top-down sprite cannot show.

A sprite is a photograph of the car's top. Everything the analysis measures from it — length, width, the sections
along the length, where the windscreen and the rear window are, where the wheels sit — lies in the plan. There is not
one pixel of vertical information in it: no side view exists in the game's art, so nothing can be measured about how
tall the body is, where the sill ends, where the belt line runs or how far up the windows go. Those numbers are
**guessed** — and that is exactly why they have to live in one table, written down with the reasoning, instead of
being scattered as literals through the builders (which is how a van ended up with a window band from 44 % to 74 % of
its height, the same proportions as a bus, and a flat slab below it).

The method is therefore "measure the plan, guess the side, and keep the two tied together":

* the **plan** comes from `tools/cars/spritesections.py` / `tools/cars/spritescan.py`: sections, widths, the windscreen's
  run, the cab's rake, the corners;
* the **side** is this table: heights as fractions of the body's height above the ground, per kind — the
  proportions a real vehicle of that kind has and that read right at the game's scale (a van is a tall box with the
  cab window in its upper quarter; a bus carries its windows lower and all along; a truck cab sits high over its
  wheels; a pickup's bed rim is below its cab's belt line);
* the **ties**: the body's height still scales with the sprite's width (`height` below, the same heuristic the
  builders always used, because the sprites are drawn chunky), the windscreen's rake comes from the measured plan
  (`rake`, a fraction of the length) and only its *angle* follows from the profiles' heights. A change of one number
  here moves every vehicle of that kind the same way, which is what makes the guess tunable instead of accidental.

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

    python3 tools/cars/vehicle_profiles.py            # prints the table
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import sys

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
    "van":     {"height": 0.92, "sill": 0.11, "belt": 0.55, "win_top": 0.74, "top_scale": 0.92, "window": "cab",
                "rake": 0.17, "rear_rake": 0.0},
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
                "cab_top": 1.00, "cargo_top": 0.62, "cab": 0.45},
    # The conventional semi tractor: long hood (below the belt), tall cab, glass high.
    "tractor": {"height": 0.96, "sill": 0.12, "belt": 0.52, "win_top": 0.82, "top_scale": 0.92, "window": "cab",
                "hood_top": 0.56},
    "trailer": {"height": 0.94, "sill": 0.10, "belt": 0.60, "win_top": 0.80, "top_scale": 0.94, "window": "none"},
    "tank":    {"height": 0.70, "sill": 0.14, "belt": 0.60, "win_top": 0.80, "top_scale": 0.90, "window": "none"},
}

# Styles that change the side elevation rather than only the trim: the cargo body's height.
STYLE_OVERRIDES = {
    ("truck", "garbage"): {"cab": 0.28, "cargo_top": 1.06},
    ("truck", "fire"): {"cab": 0.21, "cargo_top": 0.98},
    ("truck", "box"): {"cab": 0.26, "cargo_top": 1.00},
    ("van", "hotdog"): {"window": "cab"},
    ("van", "icecream"): {"window": "cab"},
    # The Medicar (model 34) is the one van with a bonnet in front of the cab: the game's own car table puts its
    # front window 32 % down the body (every other van has it at 17 %, `front_window` 17 against 24–30) and the
    # sprite draws the bonnet there, with the windscreen as the short, steep rake behind it. `bonnet` is the deck's
    # length and `bonnet_top` its height (the belt line, where its chrome trim sits); `rake` then starts at the roof.
    ("van", "medicar"): {"bonnet": 0.31, "bonnet_top": 0.55, "rake": 0.35},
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
