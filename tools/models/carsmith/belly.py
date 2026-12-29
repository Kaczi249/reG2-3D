#!/usr/bin/env python3
"""The floor a sprite draws where the model is open.

A sprite is a solid picture: between a truck's chassis rails, under a transporter's runways, behind a tractor's cab it
draws dark metal, and a model built of rails and decks lets the road show through there. `fill` looks at the finished
model from straight above in the sprite's own pixels (compare.top, as pixelcheck.py does) and lays a flat dark plate
under every drawn pixel the model leaves open - but only inside the picture: a pixel on the outline is the hull's
business (a plate there would stand out of the body like a flange).

The build needs the picture's opaque pixels and must not need the game's data, so they are kept in `belly.json`
(one string of run lengths a car, written here from the style file):

    python3 tools/models/carsmith/belly.py [--sty PATH]
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
PATH = os.path.join(HERE, "belly.json")
K = 2            # samples across an art column (a sprite pixel is two art columns wide)
Y = .078         # the plate's height: under every chassis, over the road
LEAST = 3        # pixels: smaller holes are the rasteriser's, not the model's
_masks = None


def mask(car):
    """The sprite's opaque pixels, row 0 = the nose; None for a car the file does not know."""
    global _masks
    if _masks is None:
        _masks = json.load(open(PATH)) if os.path.exists(PATH) else {}
    e = _masks.get(str(car))
    if not e:
        return None
    runs = np.array(e["runs"], int)
    flat = np.repeat(np.arange(len(runs)) % 2 == 1, runs)
    return flat.reshape(e["h"], e["w"])


def holes(mesh, spec):
    """Drawn pixels inside the picture that the model leaves open (rows from the tail, as compare.top draws)."""
    import compare
    import drawn
    drawn_px = mask(spec["car"])
    if drawn_px is None:
        return None
    if spec["car"] in drawn.SAME:           # not built to its picture
        return None
    d = drawn_px[::-1]
    h, w = d.shape
    model = [(name, np.asarray(p, float).reshape(-1, 3, 3)) for name, chunks in mesh.parts.items() if "cabin" not in name for p, _, _ in chunks]
    n = 2 * K
    _, cls, _ = compare.top(model, w * n, h * n, n * 64.0)
    body = (cls > 0).reshape(h, n, w, n).mean((1, 3)) > .5
    pad = np.pad(d, 1)
    inner = np.ones_like(d)
    for dy in (0, 1, 2):
        for dx in (0, 1, 2):
            inner &= pad[dy:dy + h, dx:dx + w]
    open_px = inner & ~body
    # drop specks: a hole of fewer than LEAST pixels (4-connected)
    seen = np.zeros_like(open_px)
    for y, x in zip(*np.where(open_px)):
        if seen[y, x]:
            continue
        stack, part = [(y, x)], []
        seen[y, x] = True
        while stack:
            a, b = stack.pop()
            part.append((a, b))
            for c, e in ((a + 1, b), (a - 1, b), (a, b + 1), (a, b - 1)):
                if 0 <= c < h and 0 <= e < w and open_px[c, e] and not seen[c, e]:
                    seen[c, e] = True
                    stack.append((c, e))
        if len(part) < LEAST:
            for a, b in part:
                open_px[a, b] = False
    return open_px


def fill(mesh, spec):
    """Lays the plate; returns how many pixels it covers."""
    open_px = holes(mesh, spec)
    if open_px is None or not open_px.any():
        return 0
    h, w = open_px.shape
    pts = []
    for i in range(h):
        row = np.concatenate([[False], open_px[i], [False]])
        edges = np.where(row[1:] != row[:-1])[0]
        z0, z1 = (h / 2.0 - i) / 64.0, (h / 2.0 - i - 1) / 64.0
        for a, b in zip(edges[::2], edges[1::2]):
            x0, x1 = (a - w / 2.0) / 64.0, (b - w / 2.0) / 64.0
            pts += [(x0, Y, z0), (x1, Y, z0), (x1, Y, z1), (x0, Y, z0), (x1, Y, z1), (x0, Y, z1)]
    p = np.array(pts, float)
    mesh.parts.setdefault("car_trim", []).append((p, np.tile([0.0, 1.0, 0.0], (len(p), 1)), np.full((len(p), 2), -1.0)))
    return int(open_px.sum())


def main():
    import art
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--sty", default="")
    a = ap.parse_args()
    style, out = art.Style(a.sty or None), {}
    specs = os.path.join(ROOT, "tools", "specs", "cars")
    for f in sorted(f for f in os.listdir(specs) if f.startswith("car_spec_")):
        spec = json.load(open(os.path.join(specs, f)))
        idx = style.indices(spec)
        r0, r1, c0, c1 = style.box(spec)
        m = (idx[r0:r1 + 1, c0:c1 + 1] > 0).ravel()
        cuts = np.where(m[1:] != m[:-1])[0] + 1
        runs = np.diff(np.concatenate([[0], cuts, [len(m)]])).tolist()
        if m[0]:
            runs = [0] + runs
        out[str(spec["car"])] = dict(w=int(c1 - c0 + 1), h=int(r1 - r0 + 1), runs=runs)
    with open(PATH, "w") as fh:
        fh.write("{\n" + ",\n".join('"%s": %s' % (k, json.dumps(v, separators=(",", ":"))) for k, v in out.items()) + "\n}\n")
    print("%d cars -> %s" % (len(out), PATH))


if __name__ == "__main__":
    main()
