"""The leaf-cluster atlas the vegetation models cut their foliage cards out of.

Forests in the 3D view used to be solid blobs of one colour: every game object that carries a real sprite gets its own
pixels, the trees did not. The models now take leaf cards (`tools/models/propsmith/plants.py`) and this paints what is on
them: a 2x2 grid of leaf/needle/frond art, transparent around it, so the renderer's alpha test (`texel.a < 0.4`) turns
each card into leaves instead of a rectangle.

The palette and the look come from the game's own vegetation tiles (`REG2_3D_TILESHOT`: tile 219 is the broadleaf's
radial branch crown, tile 220 the drooping conifer). Their art is dark olive — lit pixels around (82, 90, 49), body
(57, 66, 33), shadow (33, 41, 16), deepest (18, 24, 10) and brown twigs — so the atlas uses those colours instead of
the saturated green the first procedural sheet had.

    python3 tools/atlas/veg_atlas.py                      # writes assets/atlases/veg.rgba
    python3 tools/atlas/veg_atlas.py --preview veg.png    # and the same sheet as a PNG to look at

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

import numpy as np
from PIL import Image, ImageDraw

SIZE = 512
TILES = 2

# Sampled from the sprite tiles 219/220 (REG2_3D_TILESHOT); the atlas is sample-space art like the sprites.
DEEP = (18, 24, 10)
DARK = (33, 41, 16)
MID = (57, 66, 33)
LIGHT = (82, 90, 49)
HIGH = (104, 112, 58)
TWIG = (52, 44, 26)
TWIG_LIGHT = (72, 62, 36)


def blade(length, width, fill, side, rnd):
    """One leaf seen near enough to have a midrib: two halves, one in the light and one a shade darker, as image + size."""
    w, h = int(length * 1.05) + 3, int(width * 1.2) + 3
    image = Image.new("RGBA", (w, h), fill + (0,))
    draw = ImageDraw.Draw(image)
    cy = h * 0.5
    up, down = [], []
    for i in range(15):
        t = i / 14.0
        half = width * 0.5 * (math.sin(math.pi * t ** 0.78) ** 0.85 if 0 < t < 1 else 0.0)
        up.append((1 + length * t, cy - half))
        down.append((1 + length * t, cy + half))
    dim = tuple(int(c * 0.80) for c in fill)
    draw.polygon(up + [(1 + length, cy), (1, cy)], fill=(fill if side else dim) + (255,))
    draw.polygon(down + [(1 + length, cy), (1, cy)], fill=(dim if side else fill) + (255,))
    rib = tuple(min(255, int(c * 1.16) + 4) for c in fill)
    draw.line([(1, cy), (1 + length * 0.9, cy)], fill=rib + (255,), width=max(1, int(width * 0.06)))
    return image


def broadleaf_tile(seed, size, sprigs, per, leaf_len):
    """A spray of broadleaf: twigs fanned out from the middle, leaves in pairs along each and one at the tip, the deep
    ones first and the lit ones over them. Painted four times too big and brought down, so the edges are clean."""
    rnd = random.Random(seed)
    big = size * 4
    image = Image.new("RGBA", (big, big), MID + (0,))
    draw = ImageDraw.Draw(image)
    c = big * 0.5
    leaves = []
    for layer, (reach, shades) in enumerate(((1.0, (DEEP, DARK, DARK)), (0.93, (DARK, MID, MID)), (0.74, (MID, LIGHT, LIGHT, HIGH)))):
        for k in range(sprigs):
            ang = 2.0 * math.pi * (k + layer * 0.37) / sprigs + rnd.uniform(-0.22, 0.22)
            r1 = big * 0.385 * reach * rnd.uniform(0.82, 1.0)
            tip = (c + math.cos(ang) * r1, c + math.sin(ang) * r1)
            draw.line([(c, c), tip], fill=(TWIG if layer else DEEP) + (255,), width=max(2, big // 90))
            for i in range(per):
                t = 0.10 + 0.90 * i / max(per - 1, 1)
                base = (c + math.cos(ang) * r1 * t, c + math.sin(ang) * r1 * t)
                for side in ((-1, 1) if i < per - 1 else (0,)):
                    turn = ang + side * rnd.uniform(0.75, 1.15) + rnd.uniform(-0.15, 0.15)
                    length = big * leaf_len * rnd.uniform(0.75, 1.1)
                    room = big * 0.485 - math.hypot(base[0] - c, base[1] - c)      # nothing is cut by the tile's edge
                    length = min(length, max(room, big * 0.06))
                    fill = rnd.choice(shades)
                    grain = rnd.uniform(0.90, 1.12)
                    leaves.append((layer, base, turn, length, tuple(int(min(255, v * grain)) for v in fill)))
    leaves.sort(key=lambda q: q[0])
    for _layer, base, turn, length, fill in leaves:
        art = blade(length, length * rnd.uniform(0.46, 0.58), fill, math.sin(turn) < 0.3, rnd)
        w, h = art.size
        pad = Image.new("RGBA", (2 * w, 2 * w), fill + (0,))
        pad.paste(art, (w, w - h // 2))                                          # the stalk sits in the middle: the pivot
        pad = pad.rotate(-math.degrees(turn), resample=Image.BICUBIC)
        image.alpha_composite(pad, (max(0, int(base[0]) - w), max(0, int(base[1]) - w)),
                              (max(0, w - int(base[0])), max(0, w - int(base[1]))))
    return image.resize((size, size), Image.LANCZOS)


def bleed(page):
    """Leaf colour under the transparent pixels: the smaller mips average it in, and a black rim would show there."""
    a = np.asarray(page).astype(np.float32)
    solid = a[..., 3:] > 200
    out = np.where(solid, a[..., :3], 0.0)
    known = solid.astype(np.float32)
    acc = out * known
    for _ in range(24):
        w = sum(np.roll(known, s, ax) for ax in (0, 1) for s in (-1, 1))
        v = sum(np.roll(acc, s, ax) for ax in (0, 1) for s in (-1, 1))
        grown = (known == 0) & (w > 0)
        acc = np.where(grown, v / np.maximum(w, 1e-6), acc)
        known = np.where(grown, 1.0, known)
    acc = np.where(known > 0, acc, np.array(MID, np.float32))
    return Image.fromarray(np.concatenate([acc, a[..., 3:]], 2).clip(0, 255).astype(np.uint8), "RGBA")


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
    parser.add_argument("--out", default=os.path.join(root, "assets", "atlases"), help="folder for veg.rgba")
    parser.add_argument("--preview", help="also write the sheet as a PNG to this file (assets/ holds only what the game loads)")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)

    page = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    tile = SIZE // TILES
    tiles = [
        broadleaf_tile(3, tile, 9, 4, 0.150),        # 0: broadleaf cluster, dense
        broadleaf_tile(19, tile, 6, 4, 0.175),       # 1: broadleaf cluster, open (larger leaves)
        conifer_tile(2, tile),                       # 2: conifer spray
        palm_tile(4, tile),                          # 3: palm frond
    ]
    for t, art in enumerate(tiles):
        page.paste(art, ((t % TILES) * tile, (t // TILES) * tile))
    page = bleed(page)
    if args.preview:
        page.save(args.preview)
    with open(os.path.join(args.out, "veg.rgba"), "wb") as handle:
        handle.write(b"RGBA")
        handle.write(struct.pack("<II", SIZE, SIZE))
        handle.write(page.tobytes())
    print("veg atlas: %dx%d, %d tiles -> %s" % (SIZE, SIZE, TILES * TILES, args.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
