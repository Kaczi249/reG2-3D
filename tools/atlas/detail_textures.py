#!/usr/bin/env python3
"""Generates the models' own detail textures into `assets/atlases/details.rgba`.

The game's sprite art only covers a car from above: a flank, a bumper or a grille has no pixels of its own and every
such face used to wear a few stretched texels of the sprite. These textures are ours — made here, not read from the
game's data — and the model's own uv (tools/models/blender/build_car.py) points at them.

    python3 tools/atlas/detail_textures.py                 # writes assets/atlases/details.rgba (+ a PNG preview)
    python3 tools/atlas/detail_textures.py --out /tmp/x    # somewhere else

The file format is the one the renderer's sheet loader reads: the magic "RGBA", two u32 (width, height), then the
pixels row by row from v = 0 up.

Layout of the sheet (128x64):
    car_bumper  the whole sheet: a moulded rubber bumper bar, u across the bar, v from its underside (0) to its top (1)
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import math
import os
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))  # the reG2-3D folder
OUT = os.path.join(ROOT, "assets", "atlases", "details.rgba")
WIDTH, HEIGHT = 128, 64


def hash01(x, y, seed=0):
    h = (x * 73856093) ^ (y * 19349663) ^ (seed * 83492791)
    h &= 0xFFFFFFFF
    h = (h ^ (h >> 13)) * 1274126177 & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0


def bumper_pixel(u, v):
    """One texel of the rubber bumper bar: moulded ribs along the bar, a channel down its middle, grain on top."""
    t = v / float(HEIGHT - 1)                      # 0 underside .. 1 top of the bar
    # Ribs: 16 across the bar, soft crests with a dark groove between them. The distance between them is a few
    # millimetres of the real bar; at the game's scale that is the one detail that says "rubber", not "paint".
    rib = 0.5 + 0.5 * (-math.cos(6.2831853 * u / 8.0))
    base = 0.170 * (0.84 + 0.34 * rib ** 1.3)
    # The channel that runs along the bar's middle: a dark slot with a light lip above and below it.
    if 30 <= v <= 33:
        base *= 0.55
    elif 28 <= v <= 29 or 34 <= v <= 35:
        base *= 1.16
    # The top of the bar catches the sky, the underside sits in its own shade.
    if t > 0.86:
        base *= 1.12
    elif t < 0.14:
        base *= 0.78
    # Fine grain, so a close look does not read as a flat colour and the ribs do not look printed on.
    base *= 0.96 + 0.08 * hash01(u, v, 7)
    r = min(1.0, base * 0.97)
    g = min(1.0, base * 0.98)
    b = min(1.0, base * 1.03)
    return int(r * 255.0 + 0.5), int(g * 255.0 + 0.5), int(b * 255.0 + 0.5), 255


def build_bumper():
    rows = []
    for v in range(HEIGHT):
        for u in range(WIDTH):
            rows.append(bumper_pixel(u, v))
    return rows


def write_rgba(path, pixels, width, height):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as fh:
        fh.write(b"RGBA")
        fh.write(struct.pack("<II", width, height))
        for px in pixels:
            fh.write(bytes(px))


def write_preview(path, pixels, width, height, scale=4):
    try:
        from PIL import Image
    except ImportError:
        return
    img = Image.new("RGB", (width, height))
    img.putdata([(p[0], p[1], p[2]) for p in pixels])
    img = img.resize((width * scale, height * scale), Image.NEAREST)
    img.save(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", default=OUT, help="the .rgba sheet to write")
    parser.add_argument("--preview", default="", help="also write a PNG preview here")
    args = parser.parse_args()
    pixels = build_bumper()
    write_rgba(args.out, pixels, WIDTH, HEIGHT)
    if args.preview:
        write_preview(args.preview, pixels, WIDTH, HEIGHT)
    print("wrote %s (%dx%d)" % (args.out, WIDTH, HEIGHT))


if __name__ == "__main__":
    main()
