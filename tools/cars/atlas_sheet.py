"""One sheet of every car sprite, plus the door-opening animation frames, for upscaling or study.

The car side of the game's atlas is a packed page set (`addons/atlases/car_body*.png` + `open.png`), which is what
the tools read but not what a person can look at: sprites of 83 cars and 714 door frames sit wherever the packer put
them. This lays them out in roster order, one cell per car, and writes a manifest saying what is where.

    python3 tools/cars/atlas_sheet.py --atlases "GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json \
        --out dumped/car-atlas

Output, in --out:

    cars_native.png       every car's top-down sprite at the game's own pixel size, on a flat background (the sheet
                          an upscaler wants: no labels, nothing but the art)
    cars_labelled.png     the same at twice the size with the model number and name under each cell
    car_doors_native.png  the frames of every car's doors opening (rows = cars, frames of a door one after another)
    manifest.json         the grid: per car its model number, name, sprite index, cell position and pixel size, and
                          the pixel rectangles of its door frames

The art is the game's own (the atlas the tools build from `REG2_3D_DUMPATLAS`); this only crops and repacks it.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import os
import sys

from PIL import Image, ImageDraw

import atlas
import vehicle_types

COLS = 8
PAD = 6


def base_sheet(crops, cars, scale, labelled):
    """A grid of every car's sprite. Cells are the largest sprite's size plus a pad, so no car is scaled."""
    numbers = sorted(cars)
    cell_w = max(crops[n].width for n in numbers) + PAD * 2
    cell_h = max(crops[n].height for n in numbers) + PAD * 2
    label_h = 16 if labelled else 0
    rows = (len(numbers) + COLS - 1) // COLS
    sheet = Image.new("RGB", (COLS * cell_w * scale, rows * (cell_h + label_h) * scale), (32, 36, 40))
    draw = ImageDraw.Draw(sheet)
    cells = {}
    for i, number in enumerate(numbers):
        art = crops[number]
        if scale != 1:
            art = art.resize((art.width * scale, art.height * scale), Image.NEAREST)
        cx = (i % COLS) * cell_w * scale
        cy = (i // COLS) * (cell_h + label_h) * scale
        ox = cx + (cell_w * scale - art.width) // 2
        oy = cy + (cell_h * scale - art.height) // 2
        sheet.paste(art, (ox, oy), art)
        cells[number] = {"x": ox, "y": oy, "w": art.width, "h": art.height, "sprite": cars[number]["sprite"]}
        if labelled:
            draw.text((cx + 4, cy + cell_h * scale + 2), "%d %s" % (number, vehicle_types.vehicle(number)[0]),
                      fill=(225, 230, 235))
    return sheet, cells


def doors_sheet(frames, scale):
    """The door-opening frames: one row per car, the frames of each door side by side in the order the game plays
    them. `frames` maps a car number to its list of pictures in (door, frame) order."""
    numbers = sorted(frames)
    cell_w = max(art.width for n in numbers for _d, _f, art in frames[n]) + PAD * 2
    cell_h = max(art.height for n in numbers for _d, _f, art in frames[n]) + PAD * 2
    per_row = 16
    rows = (len(numbers) + per_row - 1) // per_row
    sheet = Image.new("RGB", (per_row * cell_w * scale, rows * cell_h * scale), (32, 36, 40))
    cells = {}
    for r, number in enumerate(numbers):
        rx = (r % per_row) * cell_w * scale
        ry = (r // per_row) * cell_h * scale
        cells[str(number)] = []
        for c, (door, frame, art) in enumerate(frames[number][:per_row]):
            if scale != 1:
                art = art.resize((art.width * scale, art.height * scale), Image.NEAREST)
            ox = rx + c * cell_w * scale + (cell_w * scale - art.width) // 2
            oy = ry + (cell_h * scale - art.height) // 2
            sheet.paste(art, (ox, oy), art)
            cells[str(number)].append({"door": door, "frame": frame, "x": ox, "y": oy, "w": art.width, "h": art.height})
    return sheet, cells


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--atlases", required=True, help="addons/atlases with car_body.json and its pages")
    parser.add_argument("--cars", default=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                                       "assets", "specs", "cars", "cars.json"))
    parser.add_argument("--out", required=True, help="folder for the sheets and the manifest")
    parser.add_argument("--scale", type=int, default=2, help="scale of the labelled sheet (default 2)")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)

    with open(args.cars, "r", encoding="utf-8") as handle:
        table = {int(car["car"]): car for car in json.load(handle)["cars"]}
    crops_all = atlas.load_atlas(args.atlases)
    # the car's own sprite index is the atlas entry the game draws for its model (cars.json "sprite")
    cars = {n: c for n, c in table.items() if c["sprite"] in crops_all}
    crops = {n: atlas.art_box(crops_all[c["sprite"]])[0] for n, c in cars.items()}

    native, cells = base_sheet(crops, cars, 1, labelled=False)
    native.save(os.path.join(args.out, "cars_native.png"))
    labelled, _ = base_sheet(crops, cars, max(1, args.scale), labelled=True)
    labelled.save(os.path.join(args.out, "cars_labelled.png"))

    frames = {}
    open_path = os.path.join(args.atlases, "open.json")
    if os.path.exists(open_path):
        with open(open_path, "r", encoding="utf-8") as handle:
            manifest = json.load(handle)
        pages = {}
        for entry in manifest["sprites"]:
            number = entry["index"]
            if number not in cars:
                continue
            page = entry["page"]
            if page not in pages:
                name = "open.png" if page == 0 else "open_%d.png" % (page + 1)
                pages[page] = Image.open(os.path.join(args.atlases, name)).convert("RGBA")
            crop = pages[page].crop((entry["x"], entry["y"], entry["x"] + entry["w"], entry["y"] + entry["h"]))
            frames.setdefault(number, []).append((entry["palette"], entry["remap"], crop))
        for number in frames:
            frames[number].sort(key=lambda item: (item[0], item[1]))
    doors_cells = {}
    if frames:
        door_sheet, doors_cells = doors_sheet(frames, 1)
        door_sheet.save(os.path.join(args.out, "car_doors_native.png"))

    with open(os.path.join(args.out, "manifest.json"), "w", encoding="utf-8") as handle:
        json.dump({"columns": COLS, "cars": {str(n): cells[n] for n in sorted(cells)},
                   "doors": doors_cells}, handle, indent=1)
    print("cars: %d, door frames: %d -> %s" % (len(cells), sum(len(v) for v in doors_cells.values()), args.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
