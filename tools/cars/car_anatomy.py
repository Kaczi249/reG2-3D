"""The anatomy of every car sprite: where the bonnet, the windscreen, the roof, the rear window and the boot are.

This is the internal specification the car models are built to. One measurement per car and one document
(`--doc docs-3d/CARS-3D.md`) that states it for a reader.

What a car sprite is: a top-down picture of one car, drawn at the map's texel density (64 px per cell). Drawn on it,
in this order from the nose:

    nose         the bonnet (a van: the nose and the cab's front), back to where the windscreen starts
    windscreen   the raked screen — in a top-down picture a band of two to eight rows
    roof         the flat top of the cabin, between the two screens
    rear_window  the rear glass — small, and a van or a truck has none at all
    tail         the boot, the cargo bed, the rear doors

Two independent sources say where the cabin is, and they disagree often:

* the **art** (`spritescan.SpriteParts`): the glass bands and the long bright roof along the centre line. It sees
  what the sprite actually draws, but it is fooled by anything drawn *on* the roof (a taxi sign splits the roof in
  two), by a stripe down the middle of the bonnet (a checker), and by a van whose whole body is one bright box;
* the **game's car table** (`front_window`, `rear_window`): the offsets, in pixels along the body, of the side
  windows — the very numbers the game uses when it breaks a window. The cabin lies between them, and they are
  never wrong, but they say nothing about where the glass is drawn.

`spritescan._reconcile_cabin` joins them: the table places the cabin's two ends, the art refines the screens when
its bands sit on those ends. The section builder (`tools/cars/spritesections.py`) and the Blender car builder
(`tools/models/blender/build_car.py`, the `glass` block of `car_spec_NNN.json`) both read the joined answer, so the roof of
a model and the row band the specification names are the same rows.

Numbers are fractions of the car's length, `0` at the nose and `1` at the tail, plus the sprite rows they came from.

    python3 tools/cars/car_anatomy.py --atlases "../GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json \
        --out assets/specs/cars/car_anatomy.json --doc docs-3d/CARS-3D.md
    python3 tools/cars/car_anatomy.py ... --only 56          # one car, printed
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import atlas  # noqa: E402
import spritescan  # noqa: E402
import vehicle_profiles  # noqa: E402
import vehicle_types  # noqa: E402

SECTIONS = ("nose", "windscreen", "roof", "rear_window", "tail")


def anatomy(parts):
    """The five sections of one sprite as {name: (start, end)} in fractions of the body's length."""
    cabin = parts.cabin or {}
    body = parts.body_mask
    ys = [y for y in range(parts.height) if body[y].any()]
    if not ys:
        return None
    first, last = ys[0], ys[-1]
    length = float(max(1, last - first))

    def fraction(row):
        return (row - first) / length

    roof = cabin.get("roof")
    if not roof:
        return {"sections": {"nose": (0.0, 1.0)}, "source": "none", "rows": (first, last), "row_bands": {}}
    windscreen = cabin.get("windscreen")
    rear = cabin.get("rear_window")
    bands = {
        "nose": (first, (windscreen[0] if windscreen else roof[0]) - 1),
        "windscreen": windscreen,
        "roof": roof,
        "rear_window": rear,
        "tail": ((rear[1] if rear else roof[1]) + 1, last),
    }
    sections = {}
    for name in SECTIONS:
        band = bands.get(name)
        if band is None:
            continue
        sections[name] = (round(fraction(band[0]), 4), round((fraction(band[1]) + 1.0 / length), 4))
    return {"sections": sections, "source": cabin.get("source", "?"), "rows": (first, last),
            "synthetic": list(cabin.get("synthetic") or []), "canopy": bool(cabin.get("canopy")),
            "row_bands": {k: list(v) for k, v in bands.items() if v}}


def table_cabin(info):
    """The game's own cabin, as fractions of the length: its window offsets along the body."""
    if not info or not info.get("h"):
        return None
    front, rear = info.get("front_window"), info.get("rear_window")
    if front is None or rear is None:
        return None
    rows = sorted(((info["h"] * 0.5 - front) / info["h"], (info["h"] * 0.5 - rear) / info["h"]))
    if rows[1] - rows[0] < 0.10:
        return None
    return (round(rows[0], 4), round(rows[1], 4))


def measure(crops, car):
    sprite = crops.get(car["sprite"])
    if sprite is None:
        return None
    art, _w, _h = atlas.art_box(sprite)
    parts = spritescan.SpriteParts(art, car)
    found = anatomy(parts)
    if found is None:
        return None
    name, kind, style = vehicle_types.vehicle(car["car"])
    return {
        "car": car["car"], "name": name, "kind": kind, "style": style, "sprite": car["sprite"],
        "sprite_px": [car.get("w", 0), car.get("h", 0)],
        "art_rows": found["rows"][1] - found["rows"][0] + 1,
        "sections": found["sections"], "row_bands": found["row_bands"],
        "source": found["source"], "synthetic": found.get("synthetic", []),
        "canopy": found.get("canopy", False),
        "table_cabin": table_cabin(car),
        "wheels": {"front": car.get("front_wheel"), "rear": car.get("rear_wheel")},
        "doors": car.get("doors"),
    }


def median(values):
    values = sorted(v for v in values if v is not None)
    if not values:
        return None
    middle = len(values) // 2
    return values[middle] if len(values) % 2 else (values[middle - 1] + values[middle]) * 0.5


def kind_summary(records):
    """Per kind: the median share of every section, and how many cars of the kind carry each section at all."""
    kinds = {}
    for record in records:
        entry = kinds.setdefault(record["kind"], {"cars": 0, "sections": {name: [] for name in SECTIONS}})
        entry["cars"] += 1
        for name in SECTIONS:
            band = record["sections"].get(name)
            if band:
                entry["sections"][name].append(band[1] - band[0])
    for entry in kinds.values():
        entry["median"] = {name: median(values) for name, values in entry["sections"].items()}
        entry["present"] = {name: len(values) for name, values in entry["sections"].items()}
    return kinds


def write_document(records, path):
    kinds = kind_summary(records)
    lines = []
    add = lines.append
    add("# Car anatomy (internal specification)")
    add("")
    add("Generated by `tools/cars/car_anatomy.py` — do not edit by hand, regenerate:")
    add("")
    add("```sh")
    add('python3 tools/cars/car_anatomy.py --atlases "../GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json \\')
    add("    --out assets/specs/cars/car_anatomy.json --doc docs-3d/CARS-3D.md")
    add("```")
    add("")
    add("All numbers are a **fraction of the car length**: `0` = front (bumper), `1` = rear. The art rows (`rows`) are")
    add("in the reversed `SpriteParts` art — row 0 is the front of the car.")
    add("")
    add("## What is where")
    add("")
    add("| section | what it is in the top-down art | what the model makes of it |")
    add("|---|---|---|")
    add("| `nose` | bonnet (on a van: the front and nose of the cab) | top surface in front of the cab, lamps and bumper at its end |")
    add("| `windscreen` | windscreen strip (2–8 art rows) | windscreen slope: from `windscreen[0]` on the bonnet to `windscreen[1]` on the roof |")
    add("| `roof` | flat cab roof between the windows | flat roof between `roof[0]` and `roof[1]`; extras sit here (taxi sign, ice cream, lights) |")
    add("| `rear_window` | rear window strip (small; a van or truck does not have one) | rear window slope, from `rear_window[0]` on the roof to `rear_window[1]` |")
    add("| `tail` | boot / bed / rear doors | top surface behind the cab, rear lamps and bumper |")
    add("")
    add("Two sources and how they are combined:")
    add("")
    add("* **the art** (`spritescan.SpriteParts`) — glass bands and the longest bright roof run along the centre. It sees what")
    add("  was drawn, but it is confused by everything drawn *on* the roof (a taxi sign splits the roof in half), a stripe")
    add("  along the bonnet (chequers) and a van whose entire body is one bright box;")
    add("* **the game table** (`front_window`, `rear_window`) — offsets of the side windows along the car (the same ones the game")
    add("  uses to smash windows). They say where the cab is, but not where the glass was drawn.")
    add("")
    add("`spritescan._reconcile_cabin` places the cab on the offsets from the table and only refines the windows with the art bands")
    add("if the band lies at that end of the cab (tolerance 3 % of the length). A band that was not there is **synthetic**")
    add("(`synthetic` in the JSON) — it is a position, not proof that glass was drawn there; that is why a van does not get a")
    add("rear window for that reason (`glass.rear_window_measured` in the spec).")
    add("")
    add("## Median per vehicle type")
    add("")
    add("| type | cars | nose | windscreen | roof | rear_window | tail | how many have a given section |")
    add("|---|---|---|---|---|---|---|---|")
    for kind in sorted(kinds):
        entry = kinds[kind]
        med = entry["median"]

        def cell(name):
            value = med.get(name)
            return "%.0f%%" % (100.0 * value) if value is not None else "—"

        add("| `%s` | %d | %s | %s | %s | %s | %s | %s |" % (
            kind, entry["cars"], cell("nose"), cell("windscreen"), cell("roof"), cell("rear_window"), cell("tail"),
            " ".join("%s %d" % (name, entry["present"][name]) for name in SECTIONS)))
    add("")
    add("## Side profile (heights that the top view does not show)")
    add("")
    add("From `tools/cars/vehicle_profiles.py` — fractions of the body height from the ground. These are guessed numbers (a sprite has not")
    add("a single pixel of height), which is why they are in one table.")
    add("")
    add("| type | height | sill | belt | win_top | top_scale | window | rake | rear_rake |")
    add("|---|---|---|---|---|---|---|---|---|")
    for kind in sorted(kinds):
        profile = vehicle_profiles.profile(kind, "")
        if not profile:
            continue
        add("| `%s` | %s | %s | %s | %s | %s | %s | %s | %s |" % (
            kind, profile.get("height", "—"), profile.get("sill", "—"), profile.get("belt", "—"),
            profile.get("win_top", "—"), profile.get("top_scale", "—"), profile.get("window", "—"),
            profile.get("rake", "—"), profile.get("rear_rake", "—")))
    add("")
    add("## Each car")
    add("")
    add("`table` = cab window from the game table (`front_window`..`rear_window`), `synth.` = which windows came from the table,")
    add("because the art did not provide them (they are in the model, but are not proof that glass was drawn there).")
    add("")
    add("| # | car | type | style | nose | windscreen | roof | rear_window | tail | table | synth. |")
    add("|---|---|---|---|---|---|---|---|---|---|---|")
    for record in records:
        sec = record["sections"]

        def cell(name):
            band = sec.get(name)
            return "%.0f–%.0f%%" % (100.0 * band[0], 100.0 * band[1]) if band else "—"

        table = record.get("table_cabin")
        add("| %d | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
            record["car"], record["name"], record["kind"], record["style"], cell("nose"), cell("windscreen"),
            cell("roof"), cell("rear_window"), cell("tail"),
            "%.0f–%.0f%%" % (100.0 * table[0], 100.0 * table[1]) if table else "—",
            ", ".join(record.get("synthetic") or []) or "—"))
    add("")
    disagreements = [r for r in records if r.get("synthetic")]
    add("## Where the art was not enough (%d of %d cars)" % (len(disagreements), len(records)))
    add("")
    add("| # | car | type | what came from the table |")
    add("|---|---|---|---|")
    for record in disagreements:
        add("| %d | %s | %s | %s |" % (record["car"], record["name"], record["kind"],
                                       ", ".join(record["synthetic"])))
    add("")
    with open(path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines))
    return len(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--atlases", required=True)
    parser.add_argument("--cars", required=True)
    parser.add_argument("--out", default="")
    parser.add_argument("--doc", default="")
    parser.add_argument("--only", default="")
    args = parser.parse_args()
    crops = atlas.load_atlas(args.atlases)
    with open(args.cars, "r", encoding="utf-8") as handle:
        cars = json.load(handle)["cars"]
    wanted = {int(v) for v in args.only.split(",") if v.strip()} if args.only else None
    records = []
    for car in cars:
        if wanted is not None and car["car"] not in wanted:
            continue
        record = measure(crops, car)
        if record:
            records.append(record)
    if args.out:
        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        with open(args.out, "w", encoding="utf-8") as handle:
            json.dump({"cars": records}, handle, indent=1)
    if args.doc:
        write_document(records, args.doc)
    for record in records:
        sec = record["sections"]
        print("%2d %-20s %-8s nose %s wind %s roof %s rear %s tail %s %s" % (
            record["car"], record["name"][:20], record["kind"],
            *["%.2f-%.2f" % sec[n] if n in sec else "  —  " for n in SECTIONS],
            ("synthetic:" + ",".join(record["synthetic"])) if record["synthetic"] else ""))
    print("%d cars measured" % len(records))
    return 0


if __name__ == "__main__":
    sys.exit(main())
