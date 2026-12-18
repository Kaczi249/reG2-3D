"""The sprite atlas the car tools read: the car body pages and the art inside a sprite's canvas.

Shared by `cars.py` (which builds the models) and `spritescan.py` (which measures a sprite before the model
is built), so neither has to import the other.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import json
import os

from PIL import Image

# One cell is 64 pixels of sprite art: the unit every measurement in the car tools is converted from.
PIXELS_PER_CELL = 64.0


# A texel of alpha below 0x80 is transparent to the game's renderer (SpritePixel in port/src/frame3d.cpp): the
# faint halo a sprite carries is its own soft drop shadow, not part of the car. The same threshold is the game's
# own (SpriteBounds), so a model built from this box has the outline the top-down view draws.
ALPHA_SOLID = 128


def art_box(sprite):
    """The sprite's art inside its canvas: the canvas has margins, and it is the art that is the car's footprint.
    The box is the solid silhouette — the rows of the sprite's own shadow are not the car."""
    alpha = sprite.split()[3].point(lambda v: 255 if v >= ALPHA_SOLID else 0)
    box = alpha.getbbox()
    if not box:
        return sprite, sprite.width, sprite.height
    x0, y0, x1, y1 = box
    return sprite.crop(box), x1 - x0, y1 - y0


def load_atlas(folder):
    """sprite index -> an RGBA crop of the base palette's art (palette 2, remap 0)."""
    with open(os.path.join(folder, "car_body.json"), "r", encoding="utf-8") as handle:
        manifest = json.load(handle)
    pages = {}

    def page(number):
        if number not in pages:
            name = "car_body.png" if number == 0 else "car_body_%d.png" % (number + 1)
            pages[number] = Image.open(os.path.join(folder, name)).convert("RGBA")
        return pages[number]

    best = {}
    for entry in manifest["sprites"]:
        index = entry["index"]
        rank = (0 if (entry["palette"] == 2 and entry["remap"] == 0) else 1, entry["palette"], entry["remap"])
        if index not in best or rank < best[index][0]:
            best[index] = (rank, entry)
    crops = {}
    for index, (_rank, entry) in best.items():
        crops[index] = page(entry["page"]).crop((entry["x"], entry["y"], entry["x"] + entry["w"],
                                                 entry["y"] + entry["h"]))
    return crops
