"""Studies every car sprite as a stack of sections and compares the cars with each other.

`tools/cars/spritesections.py` cuts one sprite into sections; this is the study around it: it runs the measurement over
the whole roster, aggregates it per vehicle kind, and reports what the numbers say — which sections a kind has, how
long each of them usually is, how round its ends are, where its axles sit, and **which cars disagree with their own
kind** (those are either a real oddity or a detector failure, and both are worth looking at before a model is built
from the numbers). The montage it draws shows the sections over the art, so the segmentation can be looked at
instead of trusted.

    python3 tools/cars/sprite_study.py --atlases "../GTA2 DATA/addons/atlases" --cars assets/specs/cars/cars.json \
        --out dumped/sprite-study [--render] [--only car,sports]

    # what changed between two runs of the detector (the same car measured twice):
    python3 tools/cars/sprite_study.py --compare dumped/sprite-study/sections.json /tmp/sections-new.json

Outputs in --out: `sections.json` (every car's measurement), `report.txt` (the table below), `outliers.txt`,
`montage_<kind>.png` with --render.

Why sections: a model built station-per-row of art copies the dither and shading of a 64-pixel picture into the
silhouette and every car comes out a slightly different box. Sections average those rows into a handful of numbers
that a builder can turn into a shape: how wide the section is at its ends and in the middle, how much it tapers, how
round the car's corners are, where the axles sit.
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

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import atlas  # noqa: E402
import spriterim  # noqa: E402
import spritescan  # noqa: E402
import spritesections  # noqa: E402
import vehicle_types  # noqa: E402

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
        measured = spritesections.sections(parts)
        if measured is None:
            continue
        name, kind, style = vehicle_types.vehicle(number)
        measured = dict(measured)
        band = spriterim.rim(parts)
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
    """One montage per kind: each sprite, and beside it the rim band unwrapped (`spriterim.strip_image`) — the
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
            band = spriterim.rim(parts)
            if band is None:
                continue
            tiles.append((number, measured[number], parts, band))
        if not tiles:
            continue
        art_w = max(t[2].width for t in tiles) * scale
        art_h = max(t[2].height for t in tiles) * scale
        strip = spriterim.strip_image(tiles[0][2], tiles[0][3], scale=scale)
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
            band_img = spriterim.strip_image(parts, band, scale=scale)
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


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--atlases")
    parser.add_argument("--cars")
    parser.add_argument("--out", default="dumped/sprite-study")
    parser.add_argument("--only", default="", help="comma separated kinds (car,sports,van,...)")
    parser.add_argument("--render", action="store_true", help="write the per-kind montages")
    parser.add_argument("--compare", nargs=2, metavar=("OLD", "NEW"),
                        help="compare two sections.json runs instead of measuring")
    parser.add_argument("--prior-out", default="", help="write the per-kind prior table (the medians) to this file")
    parser.add_argument("--prior-in", default="", help="validate this run against a prior table and list disagreements")
    args = parser.parse_args()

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


if __name__ == "__main__":
    sys.exit(main())
