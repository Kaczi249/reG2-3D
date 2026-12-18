#!/usr/bin/env python3
"""Numbered contact sheet of the world's tile art, so a tile can be named by its number.

REG2_3D_TILESHOT=<tile[,tile...]> writes the game's own tile pictures as tile_NNN.ppm (64x64) while the
level bakes. This lays them out on ONE sheet, every tile at the same size with its number printed under it,
and writes a manifest saying where each one is.

    python3 tools/atlas/tile_atlas.py --tiles /tmp/tiles --out dumped/tile-atlas

Output, in --out:

    tiles.png           all tiles in one sheet, COLS per row, scaled by --scale (default 2x), number under each
    manifest.json       tile number -> x, y, w, h on the sheet and the source file
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import os
import re

from PIL import Image, ImageDraw

TILE_RE = re.compile(r"tile_(\d+)\.ppm$")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--tiles", required=True, help="folder with tile_NNN.ppm dumps")
    ap.add_argument("--out", required=True, help="output folder for the sheet")
    ap.add_argument("--scale", type=int, default=2)
    ap.add_argument("--cols", type=int, default=32)
    args = ap.parse_args()

    found = {}
    for name in os.listdir(args.tiles):
        m = TILE_RE.search(name)
        if m:
            found[int(m.group(1))] = os.path.join(args.tiles, name)
    if not found:
        raise SystemExit("no tile_NNN.ppm files in %s" % args.tiles)

    numbers = sorted(found)
    art = Image.open(found[numbers[0]])
    cell_w = art.width * args.scale + 12
    cell_h = art.height * args.scale + 12
    label_h = 20
    cols = min(args.cols, len(numbers))
    rows = (len(numbers) + cols - 1) // cols
    os.makedirs(args.out, exist_ok=True)
    sheet = Image.new("RGB", (cols * cell_w, rows * (cell_h + label_h)), (28, 30, 34))
    draw = ImageDraw.Draw(sheet)
    manifest = {"sheet": "tiles.png", "tiles": {}}
    for i, number in enumerate(numbers):
        cx = (i % cols) * cell_w
        cy = (i // cols) * (cell_h + label_h)
        tile = Image.open(found[number]).convert("RGB")
        if args.scale != 1:
            tile = tile.resize((tile.width * args.scale, tile.height * args.scale), Image.NEAREST)
        ox = cx + (cell_w - tile.width) // 2
        oy = cy + (cell_h - tile.height) // 2
        sheet.paste(tile, (ox, oy))
        draw.text((cx + 6, cy + cell_h + 3), str(number), fill=(235, 240, 245))
        manifest["tiles"][str(number)] = {"x": ox, "y": oy, "w": tile.width, "h": tile.height,
                                          "source": os.path.basename(found[number])}
    sheet.save(os.path.join(args.out, "tiles.png"))
    with open(os.path.join(args.out, "manifest.json"), "w") as handle:
        json.dump(manifest, handle, indent=1)
    print("%d tiles on one sheet (%dx%d) -> %s" % (len(numbers), sheet.width, sheet.height, args.out))


if __name__ == "__main__":
    main()
