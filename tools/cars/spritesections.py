"""Reads a car sprite as a stack of sections along its length: the units a body is modelled from.

A sprite is pixels; a model is shapes. Going from one to the other pixel by pixel (a station per row of art) copies
the dither and the shading of a 64-pixel picture into the silhouette, and every car ends up a slightly different,
slightly jagged box. This module measures the *sections* instead: the bonnet, the windscreen, the roof, the rear
window and the boot (a van has a nose, a roof and a tail, a bus is one long box), each with its own extent and with a
handful of numbers that describe the shape the builder has to make up — how wide the section is at its ends and in the
middle, how much it tapers, how round the section's own ends are.

The bands come from `spritescan.SpriteParts`, which measures the windows along the sprite's centre line; this module
only turns those bands into an ordered layout and adds the width profile of every section. Everything is in the
sprite's own pixels plus the cell scale, so the same numbers can be compared between cars and fed to the builder.

    python3 tools/cars/spritesections.py --atlases ... --cars assets/specs/cars/cars.json --only 50

The study that runs it over the whole roster and compares the results is `tools/cars/sprite_study.py`.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import atlas  # noqa: E402
import spritescan  # noqa: E402

# The sections in the order they sit along a car, front (row 0) first. `nose` and `tail` are whatever is outside the
# cabin: a bonnet, a boot, a flat bed, the end cap of a van.
NAMES = ("nose", "windscreen", "roof", "rear_window", "tail", "body")


def row_spans(mask):
    """For every row the art's first and last painted column (None where the row is empty)."""
    height = mask.shape[0]
    spans = [None] * height
    for y in range(height):
        xs = np.nonzero(mask[y])[0]
        if len(xs):
            spans[y] = (int(xs.min()), int(xs.max()))
    return spans


def _half(spans, y):
    return 0.0 if spans[y] is None else (spans[y][1] - spans[y][0] + 1) * 0.5


def _mean_half(spans, rows):
    values = [_half(spans, y) for y in rows if 0 <= y < len(spans) and spans[y] is not None]
    return float(np.mean(values)) if values else 0.0


def layout_of(parts):
    """Which shape family the measured bands make: a saloon has a windscreen *and* a rear window, a van or a truck
    cab has a windscreen only, a box (a bus, a train, a tank) has neither: one long roof."""
    cabin = parts.cabin or {}
    roof, windscreen, rear = cabin.get("roof"), cabin.get("windscreen"), cabin.get("rear_window")
    if not roof:
        return "plain"
    if cabin.get("canopy"):
        return "canopy"
    if windscreen and rear:
        return "three-box"
    if windscreen or rear:
        return "cab-box"
    return "box"


def sections(parts):
    """The sprite cut into sections along its length. Returns a dict:

    `layout`   as `layout_of`: three-box / cab-box / box / canopy / plain
    `sections` a list of {name, row0, row1, fraction, half (cells, mean), half_start/mid/end, half_max, taper},
               in order from the front
    `y_first`, `y_last`, `length_px`, `half_max` (cells) — the body's own extent
    `axles`    the game's wheel offsets from the car table as fractions of the length, `wheel_rows` the tyre blobs
               the scan found (a cross-check only: the blobs go missing on light tyres)
    `corner`   how long the silhouette takes to reach its full width from each end (a fraction of the length): the
               radius a modeller has to round the nose and the tail with
    """
    body = parts.body_mask
    spans = row_spans(body)
    ys = np.nonzero(body.any(axis=1))[0]
    if not len(ys):
        return None
    y_first, y_last = int(ys.min()), int(ys.max())
    length = y_last - y_first + 1
    cell_x = float(parts.info["w"]) / 64.0 / parts.width if parts.info else 1.0
    cabin = parts.cabin or {}
    roof = cabin.get("roof")
    windscreen = cabin.get("windscreen")
    rear = cabin.get("rear_window")

    # The row bands: whatever the centre line gave; a car with no measured band is one section.
    bands = {}
    if roof:
        before = windscreen[0] if windscreen else roof[0]
        bands["nose"] = (y_first, before - 1)
        if windscreen:
            bands["windscreen"] = tuple(windscreen)
        bands["roof"] = tuple(roof)
        if rear:
            bands["rear_window"] = tuple(rear)
        after = rear[1] if rear else roof[1]
        bands["tail"] = (after + 1, y_last)
    else:
        # Nothing measured along the centre line (a bus, a train, a tank): the body is one section, not a guess.
        bands["body"] = (y_first, y_last)

    out = []
    for name in NAMES:
        band = bands.get(name)
        if band is None:
            continue
        row0, row1 = max(y_first, band[0]), min(y_last, band[1])
        if row1 < row0:
            continue
        rows = list(range(row0, row1 + 1))
        start = _mean_half(spans, rows[:max(1, len(rows) // 5)])
        end = _mean_half(spans, rows[-max(1, len(rows) // 5):])
        middle = _mean_half(spans, rows[len(rows) // 3:max(len(rows) // 3 + 1, 2 * len(rows) // 3)])
        out.append({
            "name": name,
            "row0": int(row0),
            "row1": int(row1),
            "fraction": round(len(rows) / float(length), 4),
            "half": round(_mean_half(spans, rows) * cell_x, 4),
            "half_start": round(start * cell_x, 4),
            "half_mid": round(middle * cell_x, 4),
            "half_end": round(end * cell_x, 4),
            "half_max": round(max(_half(spans, y) for y in rows) * cell_x, 4),
            "taper": round((end - start) / max(1.0, _mean_half(spans, rows)), 3),
        })

    half_max = max(_half(spans, y) for y in range(y_first, y_last + 1)) * cell_x
    # The corner of the plan: how many rows in from the end the silhouette takes to reach 95 % of the width the body
    # has a sixth of the way in. A pointed nose (a sports car) needs a long radius, a van's a short one.
    body_half = _half(spans, y_first + max(1, int(length / 6.0))) * cell_x
    corner = {}
    for label, rows in (("front", range(y_first, y_last + 1)), ("rear", range(y_last, y_first - 1, -1))):
        reach = None
        for step, y in enumerate(rows):
            if _half(spans, y) * cell_x >= 0.95 * max(body_half, 1e-6):
                reach = step
                break
        corner[label] = round((reach if reach is not None else 0) / float(length), 4)

    # The axles: the game's own wheel offsets from the table, as fractions of the body's length (they are the ones
    # the physics and the model's wheels use; the tyre blobs the scan finds are only a cross-check).
    axles = []
    if parts.info and parts.info.get("h"):
        scale_rows = parts.height / float(parts.info["h"])
        for key in ("front_wheel", "rear_wheel"):
            if key in parts.info:
                row = parts.height * 0.5 - parts.info[key] * scale_rows
                axles.append(round((row - y_first) / float(length), 4))
    wheel_rows = sorted(round((w["y"] - y_first) / float(length), 4) for w in parts.wheels)
    return {
        "layout": layout_of(parts),
        "sections": out,
        "y_first": y_first,
        "y_last": y_last,
        "length_px": length,
        "half_max": round(half_max, 4),
        "corner": corner,
        "axles": sorted(axles),
        "wheel_rows": wheel_rows,
    }


def section_at(measured, row):
    """The section a sprite row falls in (None outside the body)."""
    for s in measured["sections"]:
        if s["row0"] <= row <= s["row1"]:
            return s
    return None


def describe(measured):
    """One line of text, for the study's report: the sections and their fractions of the length."""
    return "  ".join("%s %.0f%%" % (s["name"][:5], 100.0 * s["fraction"]) for s in measured["sections"])


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--atlases", required=True)
    parser.add_argument("--cars", required=True)
    parser.add_argument("--only", default="")
    parser.add_argument("--json", default="", help="write the measurement of every car into this file")
    args = parser.parse_args()

    import vehicle_types
    table = {int(car["car"]): car for car in json.load(open(args.cars, encoding="utf-8"))["cars"]}
    sprites = atlas.load_atlas(args.atlases)
    wanted = {int(v) for v in args.only.split(",") if v.strip()} if args.only else None
    report = {}
    for number in sorted(table):
        if wanted is not None and number not in wanted:
            continue
        info = table[number]
        sprite = sprites.get(info["sprite"])
        if sprite is None:
            continue
        art, _w, _h = atlas.art_box(sprite)
        parts = spritescan.SpriteParts(art, info)
        measured = sections(parts)
        name, kind, style = vehicle_types.vehicle(number)
        report[number] = measured
        print("%3d %-20s %-8s %-9s %s  corner %.2f/%.2f  axles %s" % (
            number, name[:20], kind, style, describe(measured),
            measured["corner"]["front"], measured["corner"]["rear"],
            ",".join("%.2f" % r for r in measured["axles"])))
    if args.json:
        os.makedirs(os.path.dirname(os.path.abspath(args.json)), exist_ok=True)
        with open(args.json, "w", encoding="utf-8") as handle:
            json.dump(report, handle, indent=1)
        print("%d cars -> %s" % (len(report), args.json))


if __name__ == "__main__":
    sys.exit(main())
