"""Studies every car sprite as a stack of sections, writes the anatomy document, and lays the sprites out on sheets.

`spritescan.py` cuts one sprite into sections and measures its rim; this is the study around it. `study` (the default
command) runs the section measurement over the whole roster, aggregates it per vehicle kind, and reports what the
numbers say — which sections a kind has, how long each of them usually is, how round its ends are, where its axles
sit, and **which cars disagree with their own kind** (those are either a real oddity or a detector failure, and both
are worth looking at before a model is built from the numbers). The montage it draws shows the sections over the art,
so the segmentation can be looked at instead of trusted.

`anatomy` writes the internal specification the car models are built to: where the bonnet, the windscreen, the roof,
the rear window and the boot lie in every sprite — one measurement per car and one document (`--doc docs-3d/CARS-3D.md`)
for a reader. Two independent sources say where the cabin is, and they disagree often:

* the **art** (`spritescan.SpriteParts`): the glass bands and the long bright roof along the centre line. It sees
  what the sprite actually draws, but it is fooled by anything drawn *on* the roof (a taxi sign splits the roof in
  two), by a stripe down the middle of the bonnet (a checker), and by a van whose whole body is one bright box;
* the **game's car table** (`front_window`, `rear_window`): the offsets, in pixels along the body, of the side
  windows — the very numbers the game uses when it breaks a window. The cabin lies between them, and they are
  never wrong, but they say nothing about where the glass is drawn.

`spritescan._reconcile_cabin` joins them: the table places the cabin's two ends, the art refines the screens when its
bands sit on those ends. Numbers are fractions of the car's length, `0` at the nose and `1` at the tail, plus the
sprite rows they came from.

`sheet` lays every car sprite and every door-opening frame out in roster order (the game's atlas is a packed page set,
not something a person can look at) and writes a manifest saying what is where: `cars_native.png` (every sprite at
the game's own pixel size, no labels — the sheet an upscaler wants), `cars_labelled.png` (twice the size, model number
and name under each cell), `car_doors_native.png` (rows = cars, frames of a door one after another) and `manifest.json`.

Commands:

    python3 tools/cars/sprite_study.py --atlases ... --cars ... --out dumped/sprite-study [--render] [--only car,sports]
    python3 tools/cars/sprite_study.py --compare dumped/sprite-study/sections.json /tmp/sections-new.json
    python3 tools/cars/sprite_study.py anatomy --atlases ... --cars ... \
        --out assets/specs/cars/car_anatomy.json --doc docs-3d/CARS-3D.md
    python3 tools/cars/sprite_study.py sheet --atlases ... --cars ... --out dumped/car-atlas

Outputs of `study` in --out: `sections.json` (every car's measurement), `report.txt`, `outliers.txt`,
`montage_<kind>.png` and `rims_<kind>.png` with --render; `--prior-out` / `--prior-in` write / validate the per-kind
median table.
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
from PIL import Image, ImageDraw

import atlas
import spritescan
import vehicle_types


# ---- The section study: aggregate, outliers, montages, prior table ----
# A section's colour in the montage, and in the order the sections sit along a car.
COLOURS = {
    "nose": (60, 190, 90),
    "windscreen": (70, 170, 255),
    "roof": (250, 205, 60),
    "rear_window": (150, 120, 255),
    "tail": (240, 110, 90),
    "body": (200, 200, 200),
}


def measure(table, sprites, wanted=None):
    """Runs the section measurement over the roster: {car: {kind, style, name, ...sections}}."""
    out = {}
    for number in sorted(table):
        if wanted is not None and number not in wanted:
            continue
        info = table[number]
        sprite = sprites.get(info["sprite"])
        if sprite is None:
            continue
        art, _w, _h = atlas.art_box(sprite)
        parts = spritescan.SpriteParts(art, info)
        measured = spritescan.sections(parts)
        if measured is None:
            continue
        name, kind, style = vehicle_types.vehicle(number)
        measured = dict(measured)
        band = spritescan.rim(parts)
        measured["rim"] = {"depth_px": band["depth_px"], "half_px": band["half_px"], "ratio": band["ratio"]} \
            if band else None
        measured["name"] = name
        measured["kind"] = kind
        measured["style"] = style
        measured["art_px"] = [parts.width, parts.height]
        out[number] = measured
    return out


def fractions(measured):
    """{section name: fraction of the length} for one car."""
    return {s["name"]: s["fraction"] for s in measured["sections"]}


def by_kind(measured):
    kinds = {}
    for number, m in measured.items():
        kinds.setdefault(m["kind"], []).append(int(number))
    return kinds


def aggregate(measured):
    """Per kind: the median fraction of each section, the interquartile spread, the median corner and axles."""
    report = {}
    for kind, numbers in sorted(by_kind(measured).items()):
        names = {}
        for number in numbers:
            for s in measured[number]["sections"]:
                names.setdefault(s["name"], []).append(s["fraction"])
        sections = {}
        for name, values in names.items():
            values = np.array(values, np.float32)
            sections[name] = {
                "count": int(len(values)),
                "median": round(float(np.median(values)), 4),
                "q1": round(float(np.percentile(values, 25)), 4),
                "q3": round(float(np.percentile(values, 75)), 4),
                "mean": round(float(values.mean()), 4),
            }
        corners = {"front": float(np.median([measured[n]["corner"]["front"] for n in numbers])),
                   "rear": float(np.median([measured[n]["corner"]["rear"] for n in numbers]))}
        layouts = {}
        for number in numbers:
            layouts[measured[number]["layout"]] = layouts.get(measured[number]["layout"], 0) + 1
        bands = [measured[n]["rim"] for n in numbers if measured[n].get("rim")]
        report[kind] = {
            "rim": {
                "count": len(bands),
                "depth_px": round(float(np.median([b["depth_px"] for b in bands])), 2) if bands else 0.0,
                "ratio": round(float(np.median([b["ratio"] for b in bands])), 3) if bands else 0.0,
                "ratio_min": round(float(np.min([b["ratio"] for b in bands])), 3) if bands else 0.0,
                "ratio_max": round(float(np.max([b["ratio"] for b in bands])), 3) if bands else 0.0,
            },
            "cars": [int(n) for n in numbers],
            "sections": sections,
            "corner": {k: round(v, 4) for k, v in corners.items()},
            "layout": layouts,
            "axles": [round(float(np.median([measured[n]["axles"][i] for n in numbers if len(measured[n]["axles"]) > i])),
                             4) for i in range(2)],
        }
    return report


def outliers(measured, report, tolerance=0.10):
    """Cars whose section is far from the median of their own kind (a hint for the detector, not a verdict)."""
    found = []
    for number, m in sorted(measured.items()):
        kind = m["kind"]
        if kind not in report:
            continue
        for s in m["sections"]:
            stats = report[kind]["sections"].get(s["name"])
            if not stats:
                continue
            delta = s["fraction"] - stats["median"]
            if abs(delta) > max(tolerance, 0.5 * stats["median"]):
                found.append((int(number), m["name"], s["name"], round(s["fraction"], 3), stats["median"],
                              round(delta, 3)))
    return found


def report_text(measured, report, found):
    lines = []
    lines.append("== car sprite sections ==")
    measured_count = sum(1 for m in measured.values() if m["layout"] != "plain")
    lines.append("%d cars, %d with measured section bands, %d without (one box each)"
                 % (len(measured), measured_count, len(measured) - measured_count))
    lines.append("")
    header = "%-10s %3s  %-18s %6s %6s %6s %6s %6s  %-11s %-12s  %-11s" % (
        "kind", "n", "layouts", "nose", "wind", "roof", "rear", "tail", "corner", "axles", "rim px/share")
    lines.append(header)
    lines.append("-" * len(header))
    for kind, data in report.items():
        s = data["sections"]
        cell = lambda name: ("%5.1f%%" % (100 * s[name]["median"])) if name in s else "    -"
        layouts = "+".join("%s %d" % (k, v) for k, v in sorted(data["layout"].items()))
        lines.append("%-10s %3d  %-18s %6s %6s %6s %6s %6s  %.2f/%.2f   %.2f %.2f   %5.1f %.2f" % (
            kind, len(data["cars"]), layouts[:18], cell("nose"), cell("windscreen"), cell("roof"),
            cell("rear_window"), cell("tail"), data["corner"]["front"], data["corner"]["rear"],
            data["axles"][0], data["axles"][1], data["rim"]["depth_px"], data["rim"]["ratio"]))
    lines.append("")
    lines.append("outliers (a section far from its kind's median — look at the art before trusting the numbers):")
    if not found:
        lines.append("  none")
    for number, name, section, value, median, delta in found:
        lines.append("  %3d %-20s %-12s %.2f (kind %.2f, %+.2f)" % (number, name[:20], section, value, median, delta))
    return "\n".join(lines)


def render(measured, out_dir, scale=3):
    """One montage per kind: every car's sprite with its sections drawn and its fractions written next to it."""
    os.makedirs(out_dir, exist_ok=True)
    for kind, numbers in sorted(by_kind(measured).items()):
        numbers = sorted(numbers)
        if not numbers:
            continue
        tiles = []
        for number in numbers:
            m = measured[number]
            info_sprite = m.get("sprite")
            tiles.append((number, m))
        width = max(t[1]["art_px"][0] for t in tiles)
        height = max(t[1]["art_px"][1] for t in tiles)
        cols = 6
        rows = (len(tiles) + cols - 1) // cols
        tile_w = width * scale + 100
        tile_h = height * scale + 26
        sheet = Image.new("RGB", (cols * tile_w, rows * tile_h), (22, 24, 28))
        draw = ImageDraw.Draw(sheet)
        for i, (number, m) in enumerate(tiles):
            x = (i % cols) * tile_w
            y = (i // cols) * tile_h
            draw.text((x + 2, y + 2), "%d %s %s" % (number, m["name"][:14], m["layout"]), fill=(235, 235, 240))
            for s in m["sections"]:
                top = y + 16 + s["row0"] * scale
                bottom = y + 16 + (s["row1"] + 1) * scale
                colour = COLOURS.get(s["name"], (255, 255, 255))
                draw.rectangle([x + 2, top, x + 2 + width * scale - 1, bottom], outline=colour)
                draw.text((x + width * scale + 6, top), "%s %.0f%%" % (s["name"][:5], 100 * s["fraction"]),
                          fill=colour)
            draw.text((x + width * scale + 6, y + 2), "corner %.2f/%.2f" % (m["corner"]["front"], m["corner"]["rear"]),
                      fill=(180, 180, 190))
        # The art itself goes in last, faded, so the boxes sit on top of it.
        for i, (number, m) in enumerate(tiles):
            sprite = m.get("sprite")
            if sprite is None:
                continue
            x = (i % cols) * tile_w
            y = (i // cols) * tile_h
            img = sprite.convert("RGB").resize((width * scale, height * scale), Image.NEAREST)
            sheet.paste(Image.blend(sheet.crop((x + 2, y + 16, x + 2 + width * scale, y + 16 + height * scale)),
                                    img, 0.55), (x + 2, y + 16))
        sheet.save(os.path.join(out_dir, "montage_%s.png" % kind))


def render_rims(table, sprites, measured, out_dir, scale=3):
    """One montage per kind: each sprite, and beside it the rim band unwrapped (`spritescan.strip_image`) — the
    picture the flank of the model is textured from. The band's depth is drawn on the sprite as a thin outline, so a
    measurement that grabbed too much (or too little) of the sprite is visible at a glance."""
    os.makedirs(out_dir, exist_ok=True)
    for kind, numbers in sorted(by_kind(measured).items()):
        tiles = []
        for number in sorted(numbers):
            info = table[number]
            sprite = sprites.get(info["sprite"])
            if sprite is None:
                continue
            art, _w, _h = atlas.art_box(sprite)
            parts = spritescan.SpriteParts(art, info)
            band = spritescan.rim(parts)
            if band is None:
                continue
            tiles.append((number, measured[number], parts, band))
        if not tiles:
            continue
        art_w = max(t[2].width for t in tiles) * scale
        art_h = max(t[2].height for t in tiles) * scale
        strip = spritescan.strip_image(tiles[0][2], tiles[0][3], scale=scale)
        strip_w = strip.width
        cols = 3
        tile_w = art_w + strip_w + 130
        tile_h = max(art_h, strip.width and strip.height) + 18
        rows = (len(tiles) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * tile_w, rows * tile_h), (22, 24, 28))
        draw = ImageDraw.Draw(sheet)
        for i, (number, m, parts, band) in enumerate(tiles):
            x = (i % cols) * tile_w
            y = (i // cols) * tile_h
            draw.text((x + 2, y + 2), "%d %s rim %.0fpx %.2f" % (number, m["name"][:12], band["depth_px"],
                                                                 band["ratio"]), fill=(235, 235, 240))
            img = Image.fromarray(np.clip(parts.rgb * 255, 0, 255).astype(np.uint8))
            sheet.paste(img.resize((parts.width * scale, parts.height * scale), Image.NEAREST), (x + 2, y + 16))
            band_img = spritescan.strip_image(parts, band, scale=scale)
            sheet.paste(band_img, (x + 2 + art_w + 6, y + 16))
        sheet.save(os.path.join(out_dir, "rims_%s.png" % kind))


def prior_table(report):
    """The per-kind prior a model may fall back on: the median fraction of every section a kind usually has, the
    rounded corners, the axles, and the layout most of its cars came out as."""
    prior = {}
    for kind, data in report.items():
        layouts = data["layout"]
        dominant = max(layouts.items(), key=lambda kv: kv[1])[0] if layouts else "plain"
        prior[kind] = {
            "layout": dominant,
            "cars": len(data["cars"]),
            "sections": {name: {"fraction": stats["median"], "q1": stats["q1"], "q3": stats["q3"],
                                "count": stats["count"]}
                         for name, stats in data["sections"].items()},
            "corner": data["corner"],
            "axles": data["axles"],
            "rim": data["rim"],
        }
    return prior


def validate(measured, prior, tolerance=0.10):
    """Cars a prior disagrees with: the measurement is kept, but flagged — either the car is unusual or the detector
    slipped, and both are worth a look before a model is built from the numbers."""
    flagged = []
    for number, m in sorted(measured.items()):
        want = prior.get(m["kind"])
        if not want or want["layout"] not in ("three-box", "cab-box") or m["layout"] == "plain":
            continue
        for s in m["sections"]:
            stats = want["sections"].get(s["name"])
            if not stats:
                continue
            if abs(s["fraction"] - stats["fraction"]) > max(tolerance, 0.5 * stats["fraction"]):
                flagged.append((int(number), m["name"], s["name"], round(s["fraction"], 3), stats["fraction"]))
    return flagged


def compare(old_path, new_path, verbose=False):
    """Prints which cars' sections moved between two runs of the detector."""
    old = {int(k): v for k, v in json.load(open(old_path, encoding="utf-8")).items()}
    new = {int(k): v for k, v in json.load(open(new_path, encoding="utf-8")).items()}
    changed = 0
    rows = []
    for number in sorted(set(old) | set(new)):
        a = fractions(old[number]) if number in old else {}
        b = fractions(new[number]) if number in new else {}
        if not a or not b:
            rows.append((number, "layout %s -> %s" % (old.get(number, {}).get("layout"), new.get(number, {}).get("layout"))))
            changed += 1
            continue
        moves = ["%s %.2f->%.2f" % (name, a.get(name, 0.0), b.get(name, 0.0))
                 for name in sorted(set(a) | set(b)) if abs(a.get(name, 0.0) - b.get(name, 0.0)) > 0.02]
        if moves:
            changed += 1
            rows.append((number, "  ".join(moves)))
    for number, text in rows:
        print("%3d %s" % (number, text))
    print("%d of %d cars changed" % (changed, len(set(old) | set(new))))
    return changed

# ---- The anatomy document ----
SECTIONS = ("nose", "windscreen", "roof", "rear_window", "tail")


def anatomy(parts):
    """The five sections of one sprite as {name: (start, end)} in fractions of the body's length."""
    cabin = parts.cabin or {}
    body = parts.body_mask
    ys = [y for y in range(parts.height) if body[y].any()]
    if not ys:
        return None
    first, last = ys[0], ys[-1]
    # Turn 981 (review 2, S3): the fractions divide by the row count (art_rows), not by last - first, so the tail
    # ends at exactly 1.0 instead of 1.0079..1.0115; and the tail keeps at least max(2, 2 %) rows.
    art_rows = float(max(1, last - first + 1))

    def fraction(row):
        return (row - first) / art_rows

    roof = cabin.get("roof")
    if not roof:
        return {"sections": {"nose": (0.0, 1.0)}, "source": "none", "rows": (first, last), "row_bands": {}}
    windscreen = cabin.get("windscreen")
    rear = cabin.get("rear_window")
    min_tail = max(2, int(0.02 * art_rows))
    if rear:
        rear = (rear[0], max(rear[0], min(rear[1], last - min_tail)))
    after = rear[1] if rear else roof[1]
    after = min(after, last - min_tail)
    bands = {
        "nose": (first, (windscreen[0] if windscreen else roof[0]) - 1),
        "windscreen": windscreen,
        "roof": roof,
        "rear_window": rear,
        "tail": (after + 1, last),
    }
    sections = {}
    for name in SECTIONS:
        band = bands.get(name)
        if band is None:
            continue
        sections[name] = (round(fraction(band[0]), 4), round(fraction(band[1] + 1), 4))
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


def measure_anatomy(crops, car):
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
    add("Generated by `tools/cars/sprite_study.py anatomy` — do not edit by hand, regenerate:")
    add("")
    add("```sh")
    add('python3 tools/cars/sprite_study.py anatomy --atlases "$GTA2_DIR/addons/atlases" --cars assets/specs/cars/cars.json \\')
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
    add("From `tools/cars/vehicle_types.py` — fractions of the body height from the ground. These are guessed numbers (a sprite has not")
    add("a single pixel of height), which is why they are in one table.")
    add("")
    add("| type | height | sill | belt | win_top | top_scale | window | rake | rear_rake |")
    add("|---|---|---|---|---|---|---|---|---|")
    for kind in sorted(kinds):
        profile = vehicle_types.profile(kind, "")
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

# ---- Atlas contact sheets ----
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

def main_study(argv=None):
    parser = argparse.ArgumentParser(prog="sprite_study.py", description="Studies every car sprite as a stack of sections.")
    parser.add_argument("--atlases")
    parser.add_argument("--cars")
    parser.add_argument("--out", default="dumped/sprite-study")
    parser.add_argument("--only", default="", help="comma separated kinds (car,sports,van,...)")
    parser.add_argument("--render", action="store_true", help="write the per-kind montages")
    parser.add_argument("--compare", nargs=2, metavar=("OLD", "NEW"),
                        help="compare two sections.json runs instead of measuring")
    parser.add_argument("--prior-out", default="", help="write the per-kind prior table (the medians) to this file")
    parser.add_argument("--prior-in", default="", help="validate this run against a prior table and list disagreements")
    args = parser.parse_args(argv)

    if args.compare:
        return 0 if compare(*args.compare) >= 0 else 0
    if not args.atlases or not args.cars:
        parser.error("--atlases and --cars are required to measure")

    table = {int(car["car"]): car for car in json.load(open(args.cars, encoding="utf-8"))["cars"]}
    sprites = atlas.load_atlas(args.atlases)
    wanted = None
    if args.only:
        kinds = {v.strip() for v in args.only.split(",") if v.strip()}
        wanted = {n for n in table if vehicle_types.vehicle(n)[1] in kinds}
    measured = measure(table, sprites, wanted)
    report = aggregate(measured)
    found = outliers(measured, report)
    text = report_text(measured, report, found)
    print(text)

    os.makedirs(args.out, exist_ok=True)
    if args.render:
        # The montage draws the art, so the study keeps a copy of each sprite it drew (not written to sections.json).
        for number in measured:
            info = table[number]
            sprite = sprites.get(info["sprite"])
            art, w, h = atlas.art_box(sprite)
            measured[number]["sprite"] = art
        render(measured, args.out)
        render_rims(table, sprites, measured, args.out)
        for number in measured:
            measured[number].pop("sprite", None)
    with open(os.path.join(args.out, "sections.json"), "w", encoding="utf-8") as handle:
        json.dump(measured, handle, indent=1)
    with open(os.path.join(args.out, "report.txt"), "w", encoding="utf-8") as handle:
        handle.write(text + "\n")
    with open(os.path.join(args.out, "outliers.txt"), "w", encoding="utf-8") as handle:
        for number, name, section, value, median, delta in found:
            handle.write("%3d %-20s %-12s %.3f (kind %.3f, %+.3f)\n" % (number, name, section, value, median, delta))
    if args.prior_out:
        prior = prior_table(report)
        os.makedirs(os.path.dirname(os.path.abspath(args.prior_out)), exist_ok=True)
        with open(args.prior_out, "w", encoding="utf-8") as handle:
            json.dump(prior, handle, indent=1)
        print("prior -> %s" % args.prior_out)
    if args.prior_in:
        prior = json.load(open(args.prior_in, encoding="utf-8"))
        flagged = validate(measured, prior)
        print("prior disagreements (%d):" % len(flagged))
        for number, name, section, value, expected in flagged:
            print("  %3d %-20s %-12s %.2f (prior %.2f)" % (number, name[:20], section, value, expected))
    print("%d cars -> %s" % (len(measured), args.out))
    return 0


def main_anatomy(argv=None):
    parser = argparse.ArgumentParser(prog="sprite_study.py anatomy", description="The anatomy of every car sprite.")
    parser.add_argument("--atlases", required=True)
    parser.add_argument("--cars", required=True)
    parser.add_argument("--out", default="")
    parser.add_argument("--doc", default="")
    parser.add_argument("--only", default="")
    args = parser.parse_args(argv)
    crops = atlas.load_atlas(args.atlases)
    with open(args.cars, "r", encoding="utf-8") as handle:
        cars = json.load(handle)["cars"]
    wanted = {int(v) for v in args.only.split(",") if v.strip()} if args.only else None
    records = []
    for car in cars:
        if wanted is not None and car["car"] not in wanted:
            continue
        record = measure_anatomy(crops, car)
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


def main_sheet(argv=None):
    parser = argparse.ArgumentParser(prog="sprite_study.py sheet", description="One sheet of every car sprite and its door frames.")
    parser.add_argument("--atlases", required=True, help="addons/atlases with car_body.json and its pages")
    parser.add_argument("--cars", default=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                                       "assets", "specs", "cars", "cars.json"))
    parser.add_argument("--out", required=True, help="folder for the sheets and the manifest")
    parser.add_argument("--scale", type=int, default=2, help="scale of the labelled sheet (default 2)")
    args = parser.parse_args(argv)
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


COMMANDS = {"study": main_study, "anatomy": main_anatomy, "sheet": main_sheet}


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    command = argv[0] if argv and argv[0] in COMMANDS else "study"
    if argv and argv[0] in COMMANDS:
        argv = argv[1:]
    return COMMANDS[command](argv)


if __name__ == "__main__":
    sys.exit(main())
