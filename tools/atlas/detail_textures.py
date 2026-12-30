#!/usr/bin/env python3
"""Generates the models' own detail textures into `assets/atlases/details.rgba`.

The game's sprite art only covers a car from above: a flank, a bumper or a grille has no pixels of its own and every
such face used to wear a few stretched texels of the sprite. These textures are ours — made here, not read from the
game's data — and the model's own uv (tools/models/carsmith) points at them.

    python3 tools/atlas/detail_textures.py                 # writes assets/atlases/details.rgba (+ a PNG preview)
    python3 tools/atlas/detail_textures.py --out /tmp/x    # somewhere else

The file format is the one the renderer's sheet loader reads: the magic "RGBA", two u32 (width, height), then the
pixels row by row from v = 0 up.

Layout of the sheet (128x64):
    car_bumper  the whole sheet: a moulded rubber bumper bar, u across the bar, v from its underside (0) to its top (1)

Beside it the script writes the pedestrians' four tiling tiles (`ped_skin.rgba`, `ped_cloth.rgba`, `ped_hair.rgba`,
`ped_leather.rgba`, 256x256 each, sampled with GL_REPEAT): they carry the skin pores, the cloth weave, the hair
strands and the leather grain the model shader used to calculate procedurally. One tile covers 1/UV_DENSITY of the
model's metres - 6.25 cm of the body, about 26 cm of a 1.75 m pedestrian - so a texel is a millimetre of the body.
They store a grey multiplier around 1 (the shader mixes the palette colour towards the texel).

And the cars' three tiling tiles (`car_paint.rgba`, `car_tyre.rgba`, `car_trim.rgba`, 256x256, GL_REPEAT): metallic
flake under the lacquer, the tyre's tread and the plastic grain of the trim — the micro-detail the sprite cannot
hold. These store a grey delta around 0.5: the shader does `albedo *= 1 + (texel - 0.5) * swing`, the swing being
the runtime's per-material strength. One tile covers 6.25 cm of the car (a quarter of the body's unit), and the
tyre's uv runs five tiles round the wheel's circumference.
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


# ---- the pedestrians' own tiles ----------------------------------------------------------------------------------
# The sprite gives a pedestrian eight flat palette colours and no texture at all: pores, weave, strands and grain have
# to come from somewhere. They used to be calculated in the fragment shader from the vertex's model-space position
# (models.frag.glsl, uCloth); turn 426 moved the patterns here - four small tiling tiles the renderer loads and binds
# per material slot (models3d_draw.cpp: PedDetail), sampled with the uv the ped model carries (build_ped.py). The
# tiles store a multiplier around 1: what is drawn on the body is the palette colour times this texel.
PED_TILE = 256
PED_TILES = ("skin", "cloth", "hair", "leather", "denim", "knit")


def ped_texture_path(out, name):
    """Where a ped tile is written: beside the bumper sheet, `ped_<name>.rgba`."""
    folder = os.path.dirname(os.path.abspath(out))
    return os.path.join(folder, "ped_%s.rgba" % name)


def lattice(ix, iy, period, seed):
    """A tileable hash lattice: wraps every `period` cells, so the tile repeats without a seam."""
    return hash01(ix % period, iy % period, seed)


def vnoise(x, y, period, seed):
    """Periodic value noise over the tile: smooth between lattice points `period` texels apart."""
    fx, fy = x / float(period), y / float(period)
    ix, iy = int(math.floor(fx)), int(math.floor(fy))
    tx, ty = fx - ix, fy - iy
    tx = tx * tx * (3.0 - 2.0 * tx)
    ty = ty * ty * (3.0 - 2.0 * ty)
    a = lattice(ix, iy, period, seed)
    b = lattice(ix + 1, iy, period, seed)
    c = lattice(ix, iy + 1, period, seed)
    d = lattice(ix + 1, iy + 1, period, seed)
    top = a + (b - a) * tx
    bottom = c + (d - c) * tx
    return top + (bottom - top) * ty


def ped_pixel(kind, u, v, size):
    """One texel of a ped tile: a grey multiplier (the renderer multiplies the palette colour by it).

    One tile covers 1/UV_DENSITY of the model's metres - 6.25 cm of the body, about 26 cm of a 1.75 m pedestrian - so at
    the tile's 256 texels a texel is a millimetre of the real body. The patterns are meant for that size: the old
    64-texel tiles had a thread four millimetres wide and stayed inside 0.90..1.0, which is why the clothes read as flat
    colour (turn 544)."""
    if kind == "skin":
        # Pores: a fine speckle of blobs two texels across over slower creases and the mottling of the skin's own
        # tone. Still shallow - a face that goes 20 % darker in blotches reads as dirt (turn 423).
        pore = vnoise(u, v, 4, 11)
        crease = vnoise(u, v, 16, 13)
        mottle = vnoise(u, v, 64, 12)
        value = 0.945 + 0.040 * pore + 0.018 * (crease - 0.5) + 0.030 * (mottle - 0.5)
    elif kind == "cloth":
        # A plain weave: warp and weft yarn four texels apart (about 4 mm of the body), the yarn that is on top at
        # the crossing catching the light along its crown and the one below lost in the gap between them, so the
        # surface reads as woven cloth from the first metre away. Then the yarn's own unevenness (a slub every few
        # millimetres), the dye, and the soft folds a garment has.
        iu, iv = u // 4, v // 4
        crest_u = math.sin(math.pi * ((u % 4) + 0.5) / 4.0)
        crest_v = math.sin(math.pi * ((v % 4) + 0.5) / 4.0)
        warp_up = ((iu + iv) & 1) == 0
        top = crest_u if warp_up else crest_v
        fibre = hash01(iu, v // 8, 23) if warp_up else hash01(u // 8, iv, 24)
        dye = vnoise(u, v, 32, 22)
        fold = vnoise(u, v, 64, 25)
        value = 0.765 + 0.120 * top + 0.035 * fibre + 0.030 * dye + 0.070 * fold
    elif kind == "denim":
        # Twill: the blue warp over three white threads and under one, a step further on every row, so the surface runs in
        # fine diagonals with the weft showing as pale flecks; the warp's slubs run down the leg, and the dye has worn off
        # in soft patches.
        rib = math.sin(math.pi * (((u + v) % 4) + 0.5) / 4.0)
        weft = 0.075 if (u + v) % 4 == 3 and hash01(u, v, 51) > 0.35 else 0.0
        slub = vnoise(u * 16, v, 64, 52)
        worn = 0.6 * vnoise(u, v, 64, 53) + 0.4 * vnoise(u, v, 16, 54)
        value = 0.690 + 0.100 * rib + weft + 0.075 * slub + 0.115 * worn
    elif kind == "knit":
        # Jersey: columns of small V stitches, eight texels wide and eight high, dark between the columns.
        half = abs((u % 8) + 0.5 - 4.0) / 4.0
        row = ((v + int(half * 5.0)) % 8 + 0.5) / 8.0
        stitch = math.sin(math.pi * row) * (1.0 - 0.75 * half ** 4)
        value = 0.735 + 0.170 * stitch + 0.025 * hash01(u, v, 61) + 0.060 * vnoise(u, v, 64, 62)
    elif kind == "hair":
        # Strands along v: noise stretched thirty times as long as it is wide, at two widths. No period and no wave —
        # a regular streak with a slow swing is what a plank of wood looks like.
        fine = vnoise(u * 32, v, 64, 33) if u % 2 == 0 else vnoise(u * 32 + 17, v, 64, 34)
        lock = vnoise(u * 8, v, 64, 35)
        value = 0.640 + 0.230 * fine + 0.130 * lock
    else:
        # Leather and rubber (the vest, the gear, the soles): pebbles four texels across with dark creases between
        # them, a fine scuff and the slow wear of a surface that is touched every day.
        iu, iv = u // 4, v // 4
        fu = ((u % 4) + 0.5) / 4.0 - 0.5
        fv = ((v % 4) + 0.5) / 4.0 - 0.5
        ox = hash01(iu, iv, 41) - 0.5
        oy = hash01(iu, iv, 42) - 0.5
        pebble = max(0.0, 1.0 - math.hypot(fu - 0.7 * ox, fv - 0.7 * oy) / 0.72)
        scuff = vnoise(u, v, 8, 44)
        mottle = vnoise(u, v, 64, 43)
        value = 0.760 + 0.150 * pebble + 0.055 * scuff + 0.055 * mottle
    value = 0.0 if value < 0.0 else (1.0 if value > 1.0 else value)
    c = int(value * 255.0 + 0.5)
    return c, c, c, 255


def build_ped_tile(kind):
    pixels = []
    for v in range(PED_TILE):
        for u in range(PED_TILE):
            pixels.append(ped_pixel(kind, u, v, PED_TILE))
    return pixels


# ---- the cars' own tiles -----------------------------------------------------------------------------------------
# The sprite gives a car a handful of palette colours from above and nothing for its paint's metallic flake, a
# tyre's tread or the grain of its plastic trim. The three tiles here follow the pedestrian tiles (turn 426): small
# repeating textures the renderer binds to unit 11 (uDetail) for the material that wants them and multiplies the
# material colour by. A texel is a grey delta around 0.5 -- the shader does albedo *= 1 + (texel - 0.5) * swing --
# so the tile is centred on "no change" and the runtime sets the swing per material.
CAR_TILE = 256
CAR_TILES = ("paint", "tyre", "trim")


def car_texture_path(out, name):
    """Where a car tile is written: beside the bumper sheet, `car_<name>.rgba`."""
    folder = os.path.dirname(os.path.abspath(out))
    return os.path.join(folder, "car_%s.rgba" % name)


def car_pixel(kind, u, v, size):
    """One texel of a car tile: a grey delta around 0.5 (the shader's swing is set per material)."""
    if kind == "paint":
        # Metallic flake under the lacquer: single-texel glints (a millimetre of paint; the tile covers a quarter of
        # the car's unit, 6.25 cm) over a two-texel grain and the slow mottle of a sprayed coat. The tile repeats
        # every 6.25 cm, so the pattern never lines up with a panel.
        flake = hash01(u % size, v % size, 71)
        grain = hash01((u // 2) % (size // 2), (v // 2) % (size // 2), 72)
        mottle = vnoise(u, v, 64, 73)
        value = 0.5 + 0.17 * (flake - 0.5) + 0.10 * (grain - 0.5) + 0.13 * (mottle - 0.5)
    elif kind == "tyre":
        # Tread: blocks round the circumference (eight to the tile, the wheel's uv runs five tiles to the
        # revolution) with a dark groove between them, a chevron shift across the tread's width and the rubber's
        # own grain. `edge` is the distance to the groove's middle: the groove is the narrow dark cut, the block
        # the raised body with a sipe across its own middle.
        sv = v / float(size)
        su = u / float(size)
        f = su * 8.0 + 1.5 * (sv - 0.5)
        f -= math.floor(f)
        edge = min(f, 1.0 - f)
        block = min(1.0, edge / 0.11)
        body = 0.23 + 0.60 * (block * block * (3.0 - 2.0 * block))
        sipe = min(1.0, abs(f - 0.5) / 0.05)
        body *= 0.72 + 0.28 * sipe
        body *= 0.93 + 0.14 * hash01(u % size, v % size, 81)
        # Centred on 0.5: the average tyre reads as the material's own colour (the dark grooves are the whole
        # pattern, and a tile whose mean were 0.75 would lighten every tyre instead of cutting its tread).
        value = 0.5 + (body - 0.752) * 0.85
    else:
        # Plastic grain and brushed streaks (the trim, the underbody): a fine grain over a per-row streak (the
        # brushing runs along u) and the slow mottle of an aged moulding.
        streak = hash01(0, v % size, 92)
        fine = hash01(u % size, v % size, 93)
        mottle = vnoise(u, v, 64, 94)
        value = 0.5 + 0.20 * (streak - 0.5) + 0.16 * (fine - 0.5) + 0.18 * (mottle - 0.5)
    value = 0.0 if value < 0.0 else (1.0 if value > 1.0 else value)
    c = int(value * 255.0 + 0.5)
    return c, c, c, 255


def build_car_tile(kind):
    pixels = []
    for v in range(CAR_TILE):
        for u in range(CAR_TILE):
            pixels.append(car_pixel(kind, u, v, CAR_TILE))
    return pixels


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
    for kind in PED_TILES:
        tile = build_ped_tile(kind)
        path = ped_texture_path(args.out, kind)
        write_rgba(path, tile, PED_TILE, PED_TILE)
        if args.preview:
            write_preview(args.preview.replace(".png", "_ped_%s.png" % kind), tile, PED_TILE, PED_TILE, scale=2)
        print("wrote %s (%dx%d)" % (path, PED_TILE, PED_TILE))
    for kind in CAR_TILES:
        tile = build_car_tile(kind)
        path = car_texture_path(args.out, kind)
        write_rgba(path, tile, CAR_TILE, CAR_TILE)
        if args.preview:
            write_preview(args.preview.replace(".png", "_car_%s.png" % kind), tile, CAR_TILE, CAR_TILE, scale=2)
        print("wrote %s (%dx%d)" % (path, CAR_TILE, CAR_TILE))


if __name__ == "__main__":
    main()
