"""The leaf-cluster atlas the vegetation models cut their foliage cards out of.

Forests in the 3D view used to be solid blobs of one colour: every game object that carries a real sprite gets its own
pixels, the trees did not. The models now take leaf cards (`tools/models/blender/build_tree.py`) and this paints what is on
them: a 2x2 grid of leaf/needle/frond art, transparent around it, so the renderer's alpha test (`texel.a < 0.4`) turns
each card into leaves instead of a rectangle.

The palette and the look come from the game's own vegetation tiles (`REG2_3D_TILESHOT`: tile 219 is the broadleaf's
radial branch crown, tile 220 the drooping conifer). Their art is dark olive — lit pixels around (82, 90, 49), body
(57, 66, 33), shadow (33, 41, 16), deepest (18, 24, 10) and brown twigs — so the atlas uses those colours instead of
the saturated green the first procedural sheet had.

    python3 tools/atlas/veg_atlas.py                      # writes assets/atlases/veg.rgba + veg.png

Tiles: 0/1 broadleaf clusters (two densities), 2 conifer spray (twig with needles, base at the tile's bottom), 3 palm
frond (rachis with paired leaflets, base at the bottom, tip at the top — the palm strip maps it across the tile).

`.rgba` is the form the model shader's sheet loader reads (`PortMipTexture::Load`): the four magic bytes, the width
and height as little-endian 32-bit, then the pixels row by row from the top.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import math
import os
import random
import struct
import sys

from PIL import Image, ImageDraw

SIZE = 128
TILES = 2

# Sampled from the sprite tiles 219/220 (REG2_3D_TILESHOT); the atlas is sample-space art like the sprites.
DEEP = (18, 24, 10)
DARK = (33, 41, 16)
MID = (57, 66, 33)
LIGHT = (82, 90, 49)
HIGH = (104, 112, 58)
TWIG = (52, 44, 26)
TWIG_LIGHT = (72, 62, 36)
LEAF_SHADES = [DEEP, DARK, MID, LIGHT, HIGH]


def leaf_shape(cx, cy, length, width, angle, fill):
    """One pointed oval leaf as a polygon, so its silhouette is crisp pixel art."""
    pts = []
    for i in range(9):
        t = i / 8.0
        x = -length * 0.5 + length * t
        y = math.sin(t * math.pi) * width * 0.5
        pts.append((x, y))
    for i in range(8, -1, -1):
        t = i / 8.0
        x = -length * 0.5 + length * t
        y = -math.sin(t * math.pi) * width * 0.5
        pts.append((x, y))
    ca, sa = math.cos(angle), math.sin(angle)
    return [(cx + x * ca - y * sa, cy + x * sa + y * ca) for x, y in pts]


def leaf(draw, cx, cy, length, width, angle, fill):
    draw.polygon(leaf_shape(cx, cy, length, width, angle, fill), fill=fill + (255,))


def shade_for(lx, ly, rnd):
    """Upper-left biased light, like a tree lit from above: light leaves towards the top-left, deep ones beneath."""
    lit = 0.55 - 0.42 * lx + 0.35 * -ly + rnd.uniform(-0.30, 0.30)
    if lit > 0.78:
        return HIGH
    if lit > 0.58:
        return LIGHT
    if lit > 0.36:
        return MID
    if lit > 0.16:
        return DARK
    return DEEP


def broadleaf_tile(seed, size, count, spread, leaf_len):
    """A clump of broadleaf: a few twigs fanned out from the middle with small pointed leaves on them, darker beneath
    and lighter on top — the twiggy, olive canopy tile 219 draws."""
    rnd = random.Random(seed)
    image = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    cx = cy = size * 0.5
    twig_w = max(1, size // 48)
    for k in range(5):
        ang = 2.0 * math.pi * k / 5.0 + rnd.uniform(-0.35, 0.35) + seed * 0.23
        r0, r1 = size * 0.05, size * (0.40 + 0.12 * rnd.random())
        draw.line([(cx + math.cos(ang) * r0, cy + math.sin(ang) * r0),
                   (cx + math.cos(ang) * r1, cy + math.sin(ang) * r1)], fill=TWIG + (255,), width=twig_w)
        for side in (-0.55, 0.55):
            a2 = ang + side + rnd.uniform(-0.2, 0.2)
            b = (cx + math.cos(ang) * r1 * 0.62, cy + math.sin(ang) * r1 * 0.62)
            draw.line([b, (b[0] + math.cos(a2) * size * 0.16, b[1] + math.sin(a2) * size * 0.16)],
                      fill=TWIG_LIGHT + (255,), width=max(1, twig_w - 1))
    leaves = []
    for i in range(count):
        ang = i * 2.39996 + rnd.uniform(-0.35, 0.35) + seed * 0.7
        dist = spread * size * math.sqrt((i + 0.5) / count) * rnd.uniform(0.72, 1.06)
        lx, ly = math.cos(ang) * dist, math.sin(ang) * dist
        length = size * leaf_len * rnd.uniform(0.72, 1.14)
        width = length * rnd.uniform(0.38, 0.52)
        la = ang + rnd.uniform(-0.85, 0.85)
        fill = shade_for(lx / size, ly / size, rnd)
        leaves.append((sum(fill), lx, ly, length, width, la, fill))
    # Dark leaves first, bright ones last: the light catches the upper layer of the clump.
    leaves.sort(key=lambda q: q[0])
    for _lum, lx, ly, length, width, la, fill in leaves:
        leaf(draw, cx + lx, cy + ly, length, width, la, fill)
    return image


def conifer_tile(seed, size):
    """A conifer spray: a twig rising from the bottom centre with needles sweeping up and out on both sides, widest
    in the middle and tapering to the tip — the feathery bough tile 220 draws."""
    rnd = random.Random(seed)
    image = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    cx = size * 0.5
    bottom, top = size * 0.96, size * 0.03
    rows = 16
    needles = []
    for r in range(rows):
        t = r / (rows - 1.0)
        y = bottom + (top - bottom) * t
        span = size * 0.44 * math.sin(math.pi * (0.10 + 0.80 * t))
        for side in (-1.0, 1.0):
            for j in range(3):
                off = (j - 1) * size * 0.045 * side
                bx = cx + side * size * 0.01
                by = y + off * 0.35
                nx = cx + side * (span * rnd.uniform(0.72, 1.04))
                ny = by - span * rnd.uniform(0.42, 0.58)
                fill = LIGHT if (r + j + (0 if side < 0 else 1)) % 5 == 0 else (
                    MID if (r + j) % 3 else DARK)
                needles.append((bx, by, nx, ny, fill, max(2, size // 32)))
    for bx, by, nx, ny, fill, w in needles:
        draw.line([(bx, by), (nx, ny)], fill=fill + (255,), width=w)
    draw.line([(cx, bottom), (cx, top)], fill=TWIG + (255,), width=max(2, size // 30))
    draw.line([(cx - 1, bottom), (cx - 1, top)], fill=TWIG_LIGHT + (255,), width=1)
    return image


def palm_tile(seed, size):
    """A palm frond: the rachis from the tile's bottom (the crown end) to its top (the tip) with paired narrow
    leaflets sweeping forward — the strip maps the tile across the frond's width, so a true leaflet angle in the
    world is much steeper than the shallow rake drawn here."""
    rnd = random.Random(seed)
    image = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    cx = size * 0.5
    bottom, top = size * 0.97, size * 0.03
    pairs = 8
    for i in range(pairs):
        t = (i + 0.5) / pairs
        y = bottom + (top - bottom) * t
        length = size * 0.46 * (0.42 + 0.58 * math.sin(math.pi * (0.14 + 0.74 * t)))
        for side in (-1.0, 1.0):
            base_x = cx + side * 1.5
            tip_x = cx + side * length
            tip_y = y - size * 0.17
            mid_x, mid_y = (base_x + tip_x) * 0.5, (y + tip_y) * 0.5
            w = max(2.0, length * 0.20)
            fill = LIGHT if (i + (0 if side < 0 else 1)) % 4 == 0 else (MID if (i % 2) else DARK)
            poly = [(base_x, y - w * 0.5), (mid_x, mid_y - w * 0.55), (tip_x, tip_y),
                    (mid_x, mid_y + w * 0.45), (base_x, y + w * 0.5)]
            draw.polygon(poly, fill=fill + (255,))
            draw.line([(base_x, y), (tip_x, tip_y)], fill=DEEP + (255,), width=1)
    draw.line([(cx, bottom), (cx, top)], fill=TWIG_LIGHT + (255,), width=max(2, size // 28))
    return image


def main():
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", default=os.path.join(root, "assets", "atlases"), help="folder for veg.rgba/veg.png")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)

    page = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    tile = SIZE // TILES
    tiles = [
        broadleaf_tile(3, tile, 22, 0.44, 0.30),     # 0: broadleaf cluster, dense
        broadleaf_tile(19, tile, 14, 0.46, 0.36),    # 1: broadleaf cluster, open (larger leaves)
        conifer_tile(2, tile),                       # 2: conifer spray
        palm_tile(4, tile),                          # 3: palm frond
    ]
    for t, art in enumerate(tiles):
        page.paste(art, ((t % TILES) * tile, (t // TILES) * tile))
    page.save(os.path.join(args.out, "veg.png"))
    with open(os.path.join(args.out, "veg.rgba"), "wb") as handle:
        handle.write(b"RGBA")
        handle.write(struct.pack("<II", SIZE, SIZE))
        handle.write(page.tobytes())
    print("veg atlas: %dx%d, %d tiles -> %s" % (SIZE, SIZE, TILES * TILES, args.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
