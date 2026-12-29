#!/usr/bin/env python3
"""Where the game itself puts a car's lamps -> lamps.json.

The game lights a car by laying small patches over its sprite: one for the left headlight, one for the left brake
light (the right ones are the same patches mirrored), and one or two for what stands on the roof: a siren's two
halves, a taxi's sign, a bus's roof lamp. A patch is the lamp, pixel for pixel, so the model's lamps go where it is.

    python3 tools/models/carsmith/lamps.py                  # every car -> lamps.json
    python3 tools/models/carsmith/lamps.py --only 33 --show

Stored per car, in art rows from the nose and art columns from the centre line (see art.py):
    head, brake   x = the patch's centre, row, w, h = its size, n = its sprite pixels
    roof          x0, x1, row0, row1 of everything the roof patches cover
A build reads lamps.json; the style file is only needed to read the patches again.
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
STORE = os.path.join(HERE, "lamps.json")
_store = None


def read(car):
    """What `measure` stored for this car, or None."""
    global _store
    if _store is None:
        _store = json.load(open(STORE)) if os.path.isfile(STORE) else {}
    return _store.get(str(car))


def _lamp(style, spec, slot, front):
    d = style.delta(spec, slot)
    if d is None:
        return None
    ys, xs = np.where(d[0])
    if len(ys) < 3:
        return None
    r0, r1, c0, c1 = style.box(spec)
    rows, cols = style.to_art(spec, ys, xs)
    length = (r1 - r0 + 1) * 2
    # A headlight lies in the first quarter of the car and a brake light in the last, beside the centre line: what
    # does not is something else the sprite keeps in that slot.
    if not (rows.mean() < .25 * length if front else rows.mean() > .75 * length) or abs(cols.mean()) < 2:
        return None
    return dict(x=round(float(abs(cols.mean())), 2), row=round(float(rows.mean()), 2),
                w=int(cols.max() - cols.min()) + 2, h=int(rows.max() - rows.min()) + 2, n=int(len(ys)))


def measure(style, spec):
    import art
    out = {}
    for name, slot, front in (("head", art.HEAD, True), ("brake", art.BRAKE, False)):
        v = _lamp(style, spec, slot, front)
        if v:
            out[name] = v
    rows, cols = [], []
    for slot in art.ROOF:
        d = style.delta(spec, slot)
        if d is not None:
            ys, xs = np.where(d[0])
            r, c = style.to_art(spec, ys, xs)
            rows.append(r); cols.append(c)
    if rows:
        rows, cols = np.concatenate(rows), np.concatenate(cols)
        out["roof"] = dict(x0=round(float(cols.min() - 1), 1), x1=round(float(cols.max() + 1), 1),
                           row0=round(float(rows.min() - 1), 1), row1=round(float(rows.max() + 1), 1), n=int(len(rows)))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--sty", default="", help="the style file (default: ste.sty of the game data folder)")
    ap.add_argument("--only", default="")
    ap.add_argument("--show", action="store_true")
    a = ap.parse_args()
    import art
    style = art.Style(a.sty or None)
    only = [int(q) for q in a.only.split(",") if q.strip()]
    specs = os.path.join(ROOT, "tools", "specs", "cars")
    out = {}
    for f in sorted(os.listdir(specs)):
        if not f.startswith("car_spec_"):
            continue
        spec = json.load(open(os.path.join(specs, f)))
        if only and spec["car"] not in only:
            continue
        got = measure(style, spec)
        if got:
            out[str(spec["car"])] = got
        if a.show or only:
            print("car %3d %-18s %s" % (spec["car"], spec["name"][:18], got))
    if not only:
        with open(STORE, "w") as f:
            f.write("{\n" + ",\n".join('"%s": %s' % (k, json.dumps(v, separators=(",", ":"))) for k, v in out.items()) + "\n}\n")
        print("%d cars with lamps -> %s" % (len(out), STORE))


if __name__ == "__main__":
    main()
