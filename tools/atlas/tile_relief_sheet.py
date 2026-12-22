#!/usr/bin/env python3
"""Packs the tile relief maps dumped by the game (REG2_3D_DUMPBUMP=<folder>) into contact-sheet PNGs.

The game writes one PPM (the tangent-space normal map, RGB = normal * 0.5 + 0.5) and one PGM (height, the A channel)
per relief tile as `bump-NNN.ppm` / `bump-NNN-height.pgm` (NNN = the tile number). This tool lays them out on two
sheets next to them — `normal_sheet.png` and `height_sheet.png` — plus `index.csv` (sheet column, row, tile), so the
relief of a whole district can be inspected at a glance.

    python3 tools/atlas/tile_relief_sheet.py assets/atlases/tile_relief/bil
    python3 tools/atlas/tile_relief_sheet.py assets/atlases/tile_relief/bil --scale 1   # full 72 px tiles
"""

import argparse
import csv
import os
import sys

import numpy as np
from PIL import Image


def read_ppm(path):
    with open(path, "rb") as handle:
        data = handle.read()
    parts = data.split(b"\n", 3)
    width, height = map(int, parts[1].split())
    return np.frombuffer(parts[3], dtype=np.uint8).reshape(height, width, 3)


def read_pgm(path):
    with open(path, "rb") as handle:
        data = handle.read()
    parts = data.split(b"\n", 3)
    width, height = map(int, parts[1].split())
    return np.frombuffer(parts[3], dtype=np.uint8).reshape(height, width)


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", help="the REG2_3D_DUMPBUMP folder")
    parser.add_argument("--scale", type=float, default=2.0, help="sheet scale (2 = half size, the default)")
    args = parser.parse_args(argv[1:])
    folder = args.folder
    if not os.path.isdir(folder):
        print("no such folder: %s" % folder)
        return 1
    normal_files = sorted(
        name for name in os.listdir(folder) if name.startswith("bump-") and name.endswith(".ppm") and "height" not in name
    )
    if not normal_files:
        print("no bump-*.ppm files in %s" % folder)
        return 1
    tiles = []
    for name in normal_files:
        number = int(name[5:8])
        normal = read_ppm(os.path.join(folder, name))
        height_path = os.path.join(folder, "bump-%03d-height.pgm" % number)
        height = read_pgm(height_path) if os.path.isfile(height_path) else np.zeros((normal.shape[0], normal.shape[1]), np.uint8)
        tiles.append((number, normal, height))
    tile_w, tile_h = tiles[0][1].shape[1], tiles[0][1].shape[0]
    cols = 32
    rows = (len(tiles) + cols - 1) // cols
    normal_sheet = np.zeros((rows * tile_h, cols * tile_w, 3), np.uint8)
    height_sheet = np.zeros((rows * tile_h, cols * tile_w), np.uint8)
    with open(os.path.join(folder, "index.csv"), "w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["column", "row", "tile"])
        for index, (number, normal, height) in enumerate(tiles):
            col = index % cols
            row = index // cols
            normal_sheet[row * tile_h : (row + 1) * tile_h, col * tile_w : (col + 1) * tile_w] = normal
            height_sheet[row * tile_h : (row + 1) * tile_h, col * tile_w : (col + 1) * tile_w] = height
            writer.writerow([col, row, number])
    normal_image = Image.fromarray(normal_sheet)
    height_image = Image.fromarray(height_sheet)
    if args.scale != 1.0:
        size = (max(1, int(round(cols * tile_w / args.scale))), max(1, int(round(rows * tile_h / args.scale))))
        normal_image = normal_image.resize(size, Image.LANCZOS)
        height_image = height_image.resize(size, Image.LANCZOS)
    normal_image.save(os.path.join(folder, "normal_sheet.png"))
    height_image.save(os.path.join(folder, "height_sheet.png"))
    print("%d tiles (%dx%d) -> normal_sheet.png, height_sheet.png, index.csv" % (len(tiles), tile_w, tile_h))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
