"""The leaf-cluster atlas the vegetation models cut their foliage cards out of.

Forests in the 3D view used to be solid blobs of one colour: every game object that carries a real sprite gets its own
pixels, the trees did not. The models now take leaf cards (`tools/models/blender/build_tree.py`) and this paints what is on
them: a 2x2 grid of leaf clusters, green on transparent, so the renderer's alpha test (`texel.a < 0.4`) turns each
card into leaves instead of a rectangle.

    python3 tools/atlas/veg_atlas.py                      # writes assets/atlases/veg.rgba + veg.png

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
import struct
import sys

from PIL import Image, ImageDraw

SIZE = 128
TILES = 2


def leaf(draw, cx, cy, length, width, angle, shade):
    """One leaf: a pointed oval along `angle`, drawn as a polygon so the alpha is crisp."""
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
    poly = [(cx + x * ca - y * sa, cy + x * sa + y * ca) for x, y in pts]
    draw.polygon(poly, fill=(int(34 * shade), int(104 * shade), int(32 * shade), 255))


def cluster(seed, origin, size):
    """One tile: a fan of leaves about a twig, densest in the middle — what a leafy clump looks like from above."""
    image = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    cx = cy = size * 0.5
    count = 26
    for i in range(count):
        # a golden-angle spiral spreads the leaves without them stacking on one another
        ang = i * 2.39996 + seed * 0.7
        r = size * 0.34 * math.sqrt((i + 0.5) / count)
        lx = cx + math.cos(ang) * r
        ly = cy + math.sin(ang) * r
        length = size * (0.34 - 0.10 * (i / count))
        width = length * 0.52
        shade = 0.82 + 0.18 * ((i * 7 + seed * 5) % 3) / 2.0
        leaf(draw, lx, ly, length, width, ang + math.pi * 0.5, shade)
    return image


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", default=os.path.join(root, "assets", "atlases"), help="folder for veg.rgba/veg.png")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)

    page = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    tile = SIZE // TILES
    for t in range(TILES * TILES):
        page.paste(cluster(3 + t * 5, (0, 0), tile), ((t % TILES) * tile, (t // TILES) * tile))
    page.save(os.path.join(args.out, "veg.png"))
    with open(os.path.join(args.out, "veg.rgba"), "wb") as handle:
        handle.write(b"RGBA")
        handle.write(struct.pack("<II", SIZE, SIZE))
        handle.write(page.tobytes())
    print("veg atlas: %dx%d, %d tiles -> %s" % (SIZE, SIZE, TILES * TILES, args.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
