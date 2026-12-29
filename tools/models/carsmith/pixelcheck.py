#!/usr/bin/env python3
"""Pixel for pixel: the model seen from straight above against its sprite, counted in the sprite's own pixels.

    python3 tools/models/carsmith/pixelcheck.py [--cars build/carsmith] [--only 8,42] [--sheet out.png]

A sprite pixel is covered when the model fills more than half of it. For every car:
    missing   pixels the sprite draws and the model leaves empty
    extra     pixels the model fills where the sprite draws nothing
    glass     the same two counts for the side glass alone: the dark band trace.py reads between the roof and the
              cabin's foot against the model's panes, over the rows of the roof (only cars with a traced roof)
The sheet shows the sprite with the wrong pixels marked: red missing, blue extra, and for the glass yellow (the sprite's
glass, no pane there) and cyan (a pane where the sprite has none).
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
K = 4          # samples across an art column; a sprite pixel is two art columns wide


def cover(cls, kind):
    """Share of each sprite pixel that the class fills, from the model's picture at K samples an art column."""
    on = (cls == kind) if kind else (cls > 0)
    h, w = on.shape
    n = 2 * K
    return on[:h // n * n, :w // n * n].reshape(h // n, n, w // n, n).mean((1, 3))


def check(style, spec, path):
    import compare
    import trace
    idx = style.indices(spec)
    r0, r1, c0, c1 = style.box(spec)
    drawn = idx[r0:r1 + 1, c0:c1 + 1][::-1] > 0          # nose down, as compare.top draws the model
    h, w = drawn.shape
    import drawn as D
    box = D.of_glb(spec, path)
    px = K * spec["art_px"][1] / (box["size_px"][1] / 64.0)
    rgb, cls, depth = compare.top(compare.load(path), w * 2 * K, h * 2 * K, px)
    body = cover(cls, 0) > .5
    out = dict(pixels=int(drawn.sum()), missing=int((drawn & ~body).sum()), extra=int((body & ~drawn).sum()))
    marks = np.zeros((h, w), int)
    marks[drawn & ~body], marks[body & ~drawn] = 1, 2
    t = trace.traced({84: 14}.get(spec["car"], spec["car"]))
    if t:
        want = np.zeros((h, w), bool)
        rows = np.arange(t["rows"][0], t["rows"][1] + 1)
        for r, a, b in zip(rows, t["roof"], t["cab"]):
            y = h - 1 - r // 2                             # art rows count from the nose
            for s in (1, -1):
                x0, x1 = sorted((w / 2 + s * a / 2, w / 2 + s * b / 2))
                want[y, int(round(x0)):int(round(x1))] = True
        band = np.zeros((h, w), bool)
        band[h - 1 - rows[-1] // 2:h - rows[0] // 2] = True
        centre = np.abs(np.arange(w) + .5 - w / 2) < np.min(t["roof"]) / 2 - 1      # (the screens are not side glass)
        have = (cover(cls, 2) > .5) & band & ~centre[None]
        out.update(glass=int(want.sum()), glass_missing=int((want & ~have).sum()), glass_extra=int((have & ~want).sum()))
        marks[want & ~have], marks[have & ~want] = 3, 4
    return out, drawn, marks


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--cars", default=os.path.join(ROOT, "build", "carsmith"))
    ap.add_argument("--sty", default="")
    ap.add_argument("--only", default="")
    ap.add_argument("--sheet", default="")
    ap.add_argument("--json", default="")
    a = ap.parse_args()
    import art
    style = art.Style(a.sty or None)
    only = [int(q) for q in a.only.split(",") if q.strip()]
    rows, tiles = [], []
    specs = os.path.join(ROOT, "tools", "specs", "cars")
    for f in sorted(os.listdir(specs)):
        if not f.startswith("car_spec_"):
            continue
        spec = json.load(open(os.path.join(specs, f)))
        path = os.path.join(a.cars, "car_%03d.glb" % spec["car"])
        if (only and spec["car"] not in only) or not os.path.isfile(path):
            continue
        got, drawn, marks = check(style, spec, path)
        rows.append((spec["car"], spec["name"], got))
        if a.sheet:
            from PIL import Image
            pic = style.pictures(spec)[0][::-1, :, :3][::2, ::2].astype(np.uint8)
            pic = np.where(drawn[..., None], pic, 70).astype(np.uint8)
            for k, col in ((1, (255, 0, 0)), (2, (40, 90, 255)), (3, (255, 255, 0)), (4, (0, 255, 255))):
                pic[marks == k] = col
            tiles.append(Image.fromarray(pic).resize((pic.shape[1] * 6, pic.shape[0] * 6), Image.NEAREST))
    rows.sort(key=lambda r: -(r[2]["missing"] + r[2]["extra"]))
    print("car name               pixels missing extra | glass missing extra")
    for car, name, g in rows:
        print("%3d %-18s %6d %7d %5d | %s" % (car, name[:18], g["pixels"], g["missing"], g["extra"],
                                              "%5d %7d %5d" % (g["glass"], g["glass_missing"], g["glass_extra"]) if "glass" in g else "    -"))
    tot = lambda k: sum(g.get(k, 0) for _, _, g in rows)
    print("%d cars: %d pixels, %d missing (%.2f %%), %d extra (%.2f %%); side glass %d, %d missing, %d extra" % (
        len(rows), tot("pixels"), tot("missing"), 100.0 * tot("missing") / max(tot("pixels"), 1), tot("extra"), 100.0 * tot("extra") / max(tot("pixels"), 1),
        tot("glass"), tot("glass_missing"), tot("glass_extra")))
    if a.json:
        json.dump({str(c): g for c, _, g in rows}, open(a.json, "w"))
    if a.sheet and tiles:
        from PIL import Image
        sheet = Image.new("RGB", (sum(t.width + 8 for t in tiles), max(t.height for t in tiles)), (70, 70, 70))
        x = 0
        for t in tiles:
            sheet.paste(t, (x, 0))
            x += t.width + 8
        sheet.save(a.sheet)


if __name__ == "__main__":
    main()
