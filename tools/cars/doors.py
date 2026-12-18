"""Where a car's doors are, measured from the game's own art.

The game opens a door as a **delta patch over the body sprite**: `Car_Door::AnimateOpening` sets one bit per frame in
the sprite's mask (`kDoorFirstDeltaIdx_61A808 = {7, 24, 11, 28}`, `Car_10.cpp`) and
`DamageAreaFlags::ApplyDamageDeltas` applies `sprite_delta::ApplyToPixels` (frames 0..3 of door 0 and 2) or
`ApplyMirroredToPixels` (doors 1 and 3 reuse the same art mirrored, `sprite.cpp`). The patched picture is therefore a
photograph of the door swinging open — the only place the art says how long a door is and which end it hangs on.
The dump (`REG2_3D_DUMPATLAS`, `atlas_car_open.*`) writes that picture for every car, door and frame; this reads it.

The car's own table (`car_info.num_doors`, `door_info {rx, ry}` from `gGtx_0x106C->get_car_door_data`) says how many
doors a model has and where the game puts a pedestrian to enter it — `rx` is the side (+ right, - left, wrapped by one
cell: `Car::GetDoorWorldPosition` subtracts a cell when |rx| >= 64, so `rx` = 64 is a door in the rear face and
`rx` = 84 is the side of a 40-pixel-wide bus), `ry` is the position along the body (positive towards the front).

What is measured here, per model and door:

    side       right / left / rear — from the changed columns against the sprite's centre
    rows       the doorway along the sprite's rows (row 0 = the car's rear, as the game draws it)
    hinge      the end of the doorway the open door stays attached to (the end nearest the door's own swing)
    length     the door's span in cells, and `centre` where the game puts the pedestrian (the table's `ry`)

    python3 tools/cars/doors.py --dump /tmp/atlas --out assets/specs/cars/doors.json
    python3 tools/cars/doors.py --spec assets/specs/cars --out assets/specs/cars/doors.json   # print a table

`--spec` reads the per-car specs `cars.py --dump-spec` wrote and prints the table without touching the sprites; the
measurement itself needs the dump the game wrote (`atlas_car.*` and `atlas_car_open.*`).
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import os
import struct
import sys

import numpy as np
from PIL import Image

PIXELS_PER_CELL = 64.0


def read_page(path):
    with open(path, "rb") as handle:
        magic = handle.read(4)
        if magic != b"RGBA":
            raise ValueError("%s: not an RGBA page" % path)
        width, height = struct.unpack("<II", handle.read(8))
        return Image.frombytes("RGBA", (width, height), handle.read(width * height * 4))


class Atlas:
    def __init__(self, folder, name):
        self.image = read_page(os.path.join(folder, "atlas_%s.rgba" % name))
        with open(os.path.join(folder, "atlas_%s.json" % name), "r", encoding="utf-8") as handle:
            self.rects = {entry["name"]: entry for entry in json.load(handle)["sprites"]}

    def crop(self, name):
        entry = self.rects.get(name)
        if not entry:
            return None
        return np.asarray(self.image.crop((entry["x"], entry["y"], entry["x"] + entry["w"],
                                           entry["y"] + entry["h"]))).astype(np.int16)


def measure_door(base, opened):
    """(rows, hinge_row, side) of one door from the closed and the fully open picture of the same body."""
    if base is None or opened is None or base.shape != opened.shape:
        return None
    changed = np.abs(opened - base).sum(2) > 30
    if not changed.any():
        return None
    height, width = changed.shape
    opaque = base[:, :, 3] > 0
    inside = changed & opaque
    outside = changed & ~opaque
    if not inside.any():
        return None
    rows = np.where(inside.any(axis=1))[0]
    cols = np.where(inside.any(axis=0))[0]
    side = "right" if cols.mean() > width * 0.5 else "left"
    lift = False
    if outside.any():
        swing_rows = np.where(outside.any(axis=1))[0]
        swing = (swing_rows.min() + swing_rows.max()) * 0.5
        hinge = int(rows.max()) if abs(swing - rows.max()) < abs(swing - rows.min()) else int(rows.min())
        # A door that lifts instead of swinging out on a vertical hinge: the frames draw the panel lying flat, out
        # from the flank, with its underside towards the camera (the Schmidt's cream panel). In plan that is a
        # rectangle longer along the body than it stands out of it, wide enough to be a panel and not the door's own
        # edge. A hinged door at the same frame shows its edge: a long, thin line. Measured on the outermost frame,
        # so the flag comes from the art and not from a list of models.
        swing_cols = np.where(outside.any(axis=0))[0]
        out_w = int(swing_cols.max() - swing_cols.min() + 1)
        out_h = int(swing_rows.max() - swing_rows.min() + 1)
        lift = bool(out_h > out_w and out_w >= 5 and int(outside.sum()) >= 5 * out_h)
    else:
        hinge = int(rows.max())
    return {"row0": int(rows.min()), "row1": int(rows.max()), "hinge_row": hinge, "side": side,
            "art_h": int(height), "art_w": int(width), "lift": lift}


def door_side_from_table(entry, sprite_width_px):
    """The side the game's own door_info says: `rx` is the side coordinate, wrapped by one cell."""
    rx, ry = entry
    while rx >= 64:
        rx -= 64
    while rx <= -64:
        rx += 64
    if rx == 0:
        return "rear", rx, ry
    return ("right" if rx > 0 else "left"), rx, ry


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--dump", default="", help="folder with atlas_car.* and atlas_car_open.* (the game's dump)")
    parser.add_argument("--cars", default="assets/specs/cars/cars.json", help="cars.json from REG2_3D_CARDBG")
    parser.add_argument("--spec", default="", help="folder of car_spec_NNN.json (prints the table, no dump needed)")
    parser.add_argument("--out", default="", help="write the measurements to this JSON")
    args = parser.parse_args()

    table = {}
    if os.path.exists(args.cars):
        with open(args.cars, "r", encoding="utf-8") as handle:
            table = {int(car["car"]): car for car in json.load(handle)["cars"]}

    if args.dump:
        base_atlas = Atlas(args.dump, "car")
        open_atlas = Atlas(args.dump, "car_open")
    else:
        base_atlas = open_atlas = None

    out = {}
    for number in sorted(table):
        car = table[number]
        doors = car.get("doors", 0)
        entries = car.get("door_px") or []
        rows = []
        for index in range(min(doors, 4)):
            entry = entries[index] if index < len(entries) else (0, 0)
            side, rx, ry = door_side_from_table(entry, car["w"])
            record = {"door": index, "side": side, "rx": rx, "ry": ry}
            if base_atlas is not None and side in ("left", "right"):
                base = base_atlas.crop("car_%03d_p2_r0" % car["sprite"])
                opened = open_atlas.crop("open_%03d_d%d_f4" % (number, index))
                measured = measure_door(base, opened)
                if measured:
                    record.update(measured)
                    # Sprite row 0 is the car's rear (Draw::DrawFigure puts uv (0,0) at the left-rear corner), and the
                    # model's length runs along z with the front at -z: z = +length/2 at row 0.
                    # The model's length spans the sprite's *solid* silhouette (tools/atlas/atlas.py art_box: a texel below
                    # alpha 0x80 is transparent to the renderer, so the faint halo of the sprite's own drop shadow is
                    # not part of the car). Rows are therefore measured from the top of that box, not of the canvas.
                    base_rows = np.where((base[:, :, 3] >= 128).any(axis=1))[0]
                    box_y0 = int(base_rows.min()) if len(base_rows) else 0
                    height = int(base_rows.max() - box_y0 + 1) if len(base_rows) else measured["art_h"]
                    length = car["h"] / PIXELS_PER_CELL
                    span_rows = measured["row1"] - measured["row0"] + 1
                    record["length_px"] = span_rows
                    record["z0"] = round(length * 0.5 - (measured["row1"] - box_y0 + 1) / height * length, 4)
                    record["z1"] = round(length * 0.5 - (measured["row0"] - box_y0) / height * length, 4)
                    record["hinge_z"] = round(length * 0.5 - (measured["hinge_row"] - box_y0 + 0.5) / height * length, 4)
            rows.append(record)
        out[number] = rows

    if args.spec or not args.dump:
        print("%-4s %-18s %-4s %-6s %-9s %-9s %s" % ("car", "name", "door", "side", "rows", "hinge", "length"))
        for number in sorted(out):
            for record in out[number]:
                print("%-4d %-18s %-4d %-6s %-9s %-9s %s" % (
                    number, "", record["door"], record["side"],
                    "%d..%d" % (record["row0"], record["row1"]) if "row0" in record else "-",
                    record.get("hinge_row", "-"),
                    ("%d px / %.2f cells" % (record["length_px"], record["length_px"] * (out and 1 or 1)))
                    if "length_px" in record else "-"))

    if args.out:
        os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
        with open(args.out, "w", encoding="utf-8") as handle:
            json.dump({"doors": {str(k): v for k, v in sorted(out.items())}}, handle, indent=1)
        print("%d cars measured -> %s" % (len(out), args.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
