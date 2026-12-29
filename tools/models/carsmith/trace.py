#!/usr/bin/env python3
"""The glass house traced off the sprite, row by row -> roof.json.

Seen from above a sprite's roof is a lit dome inside a dark band: the side glass, with the roof rail as its inner edge
and the cabin's foot as its outer one. `styles.py` used to give both as one number a car, which made every roof a
rectangle; here they are read at every art row between the two screens, so a roof that is an oval in the sprite is one
in the model.

    python3 tools/models/carsmith/trace.py                                # every passenger car -> roof.json
    python3 tools/models/carsmith/trace.py --only 42 --show               # print one

The pixels are the style file's own (art.py); `--atlases DIR` traces the enlarged, filtered pictures instead.
The style file is only needed to trace again; a build reads roof.json.
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
STORE = os.path.join(HERE, "roof.json")
FAMILIES = ("forties", "fifties", "sport", "bubble")
_store = None


def traced(car):
    """{"rows": [first, last], "roof": [...], "cab": [...]} in art columns from the centre line, a value a row; or None."""
    global _store
    if _store is None:
        _store = json.load(open(STORE)) if os.path.isfile(STORE) else {}
    return _store.get(str(car))


def _smooth(y, sigma):
    n = int(4 * sigma) + 1
    k = np.exp(-0.5 * (np.arange(-n, n + 1) / sigma) ** 2)
    pad = np.concatenate([np.full(n, y[0]), y, np.full(n, y[-1])])
    return np.convolve(pad, k / k.sum(), "valid")


def _half(atlases, spec, cache={}):
    """The sprite folded about its centre line: brightness[row from the nose, column from the centre], its opaque width."""
    from PIL import Image
    if not isinstance(atlases, str):          # a sprite.source(): the style file's own pixels
        a = atlases.pictures(spec)[0]
        lum, w = a[..., :3].mean(-1), a.shape[1]
        return (lum[:, :w // 2][:, ::-1] + lum[:, w - w // 2:]) / 2, (a[..., 3] > 0).sum(1) / 2.0
    if "atlas" not in cache:
        cache["atlas"] = json.load(open(os.path.join(atlases, "car_body.json")))
        cache["first"], cache["pages"] = {}, {}
        for e in cache["atlas"]["sprites"]:
            cache["first"].setdefault(e["index"], e)
    atlas, e = cache["atlas"], cache["first"][spec["sprite"]]
    page = atlas["sheet"] if not e["page"] else atlas["sheet"].replace(".png", "_%d.png" % (e["page"] + 1))
    if page not in cache["pages"]:
        cache["pages"][page] = Image.open(os.path.join(atlases, page)).convert("RGBA")
    r = spec["art_rect"]
    a = np.array(cache["pages"][page].crop((e["x"] + r[0], e["y"] + r[1], e["x"] + r[2], e["y"] + r[3]))).astype(float)[::-1]
    lum, w = a[..., :3].mean(-1), a.shape[1]
    half = (lum[:, :w // 2][:, ::-1] + lum[:, w - w // 2:]) / 2
    return half, (a[..., 3] > 0).sum(1) / 2.0


def _cross(y, c, i, step, level, stop):
    """Walking from pixel i in direction `step`: the border (art columns) behind the last pixel darker than `level`.
    None if no lighter pixel follows before `stop`. Glass is the dark pixels themselves; no guess is made at how much
    of a half-dark pixel beside them is glass."""
    j = i
    while j != stop:
        if y[j + step] >= level:
            return c[j] + step
        j += step
    return None


def _exact(half, edge, st, r0, r1):
    """The band on the sprite's own pixels, row by row: the run of pixels darker than a quarter of the way up from the
    glass to the roof (inside) and half way up to the lit shoulder (outside); its two borders are pixel borders. The
    rows a screen's corners reach into are not side glass: they take the value of the nearest row that is."""
    off = half.shape[1] % 2                  # an odd sprite: its middle pixel is folded onto itself
    y_all = half[:, off::2]
    c = off + 2 * np.arange(y_all.shape[1]) + 1.0
    rows = np.arange(r0, r1 + 1)
    roof, cab = np.full(len(rows), np.nan), np.full(len(rows), np.nan)
    for k, r in enumerate(rows):
        y = y_all[r]
        last = min(int((edge[r] - off) // 2) - 1, len(y) - 1)             # the last pixel of the car in this row
        a = max(1, int((st["roof"] - 5 - off) // 2))
        b = min(last, int(np.ceil((st["cab"] + 5 - off) / 2)))
        if b <= a:
            continue
        lit = np.percentile(y[:a + 1], 80)   # (not the centre line: a sign, a stripe or a number lies on it)
        for i in range(a, b + 1):            # the first dark dip beside the roof: further out lies the body's shaded side
            if y[i] <= y[i - 1] and y[i] <= y[min(i + 1, len(y) - 1)] and lit - y[i] > max(.3 * lit, 25):
                break
        else:
            continue
        dark = y[i]
        v = _cross(y, c, i, -1, dark + .25 * (lit - dark), 0)
        if v is not None:
            roof[k] = v
        crest = y[i:last + 1].max()
        v = _cross(y, c, i, 1, dark + .5 * (crest - dark), last) if crest - dark > max(12, .25 * (lit - dark)) else None
        # (no lit shoulder beside the glass, or one too far out to be it: the dark runs on into the body's side and
        # nothing in the picture says where the glass ends; the band is as wide as the car's row in styles.py has it)
        cab[k] = v if v is not None and v - c[i] < 7 else roof[k] + st["cab"] - st["roof"]
    lo = int(np.ceil(max(st["ws"][2], 0))) + 1
    hi = len(rows) - int(np.ceil(max(st["rs"][2], 0))) - max(3, int(round(.08 * len(rows))))      # (the roof's rear corners are rounder than the pane's)
    if hi - lo < 6:
        lo, hi = 0, len(rows)
    for v, nominal, d0, d1 in ((roof, st["roof"], -3.0, 5.0), (cab, st["cab"], -2.5, 4.5)):
        v[(v < nominal + d0) | (v > nominal + d1)] = np.nan
        v[:lo], v[hi:] = np.nan, np.nan
        ok = ~np.isnan(v)
        if ok.sum() < max(6, .5 * (hi - lo)):
            return None
        med = np.interp(rows, rows[ok], v[ok])
        run = np.array([np.median(med[max(0, q - 3):q + 4]) for q in range(len(med))])
        med = np.where(np.abs(med - run) > 1.0, run, med)
        v[:] = _smooth(med, 2.0)
    roof = np.minimum(roof, cab - 1.0)
    return dict(rows=[int(r0), int(r1)], roof=[round(float(x), 2) for x in roof], cab=[round(float(x), 2) for x in cab])


def trace(atlases, spec, st):
    """Roof rail and cabin foot at every row of the roof. A row where the band is not found, or lies far from the car's
    own numbers (a light bar, a taxi sign, a stripe), takes its neighbours' values."""
    half, edge = _half(atlases, spec)
    if not isinstance(atlases, str):
        return _exact(half, edge, st, int(np.ceil(st["ws"][1])) + 1, int(np.floor(st["rs"][0])) - 1)
    r0, r1 = int(np.ceil(st["ws"][1])) + 1, int(np.floor(st["rs"][0])) - 1
    rows = np.arange(r0, r1 + 1)
    roof, cab = np.full(len(rows), np.nan), np.full(len(rows), np.nan)
    for k, r in enumerate(rows):
        y = _smooth(half[max(r - 1, 0):r + 2].mean(0), .8)
        lit = np.median(y[:4])
        for i in range(max(3, int(st["roof"] - 4)), int(min(edge[r] - 1, st["cab"] + 5))):
            if y[i] <= y[i - 1] and y[i] <= y[min(i + 1, len(y) - 1)] and lit - y[i] > max(.3 * lit, 25):
                break
        else:
            continue
        dark = y[i]
        level, j = lit - .75 * (lit - dark), i
        while j > 0 and y[j] < level:
            j -= 1
        roof[k] = j + (level - y[j]) / min(y[j + 1] - y[j], -1e-6) if j < i else i - 1.0
        crest, j = y[i:int(edge[r])].max(), i
        while j < edge[r] - 1 and y[j] < dark + .5 * (crest - dark):
            j += 1
        cab[k] = j if crest - dark > 12 and j - i < 4 else i + 1.5
    for v, nominal, lo, hi in ((roof, st["roof"], -3.0, 5.0), (cab, st["cab"], -2.5, 4.5)):
        v[(v < nominal + lo) | (v > nominal + hi)] = np.nan
        ok = ~np.isnan(v)
        if ok.sum() < max(6, .5 * len(v)):
            return None
        med = np.interp(rows, rows[ok], v[ok])
        run = np.array([np.median(med[max(0, q - 3):q + 4]) for q in range(len(med))])
        med = np.where(np.abs(med - run) > 1.5, run, med)
        v[:] = _smooth(med, 2.0)
    roof = np.minimum(roof, cab - 1.0)
    return dict(rows=[int(r0), int(r1)], roof=[round(float(x), 2) for x in roof], cab=[round(float(x), 2) for x in cab])


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--atlases", default="", help="trace the enlarged pictures of this folder instead of the style file")
    ap.add_argument("--sty", default="", help="the style file (default: ste.sty of the game data folder)")
    ap.add_argument("--only", default="")
    ap.add_argument("--show", action="store_true")
    a = ap.parse_args()
    import sprite
    a.atlases = a.atlases or sprite.source(sty=a.sty)
    import styles
    out = {} if not a.only else (json.load(open(STORE)) if os.path.isfile(STORE) else {})
    for car in sorted(styles.CARS):
        st = dict(styles.BASE)
        st.update(styles.FAMILIES[styles.CARS[car]["family"]])
        st.update(styles.CARS[car])
        if a.only and str(car) not in a.only.split(","):
            continue
        if st["family"] not in FAMILIES or st.get("wreck") or st["cone"] or st["canopy"] or st["rs"] is None or st.get("trace") is False:
            continue
        spec = json.load(open(os.path.join(ROOT, "tools", "specs", "cars", "car_spec_%03d.json" % car)))
        t = trace(a.atlases, spec, st)
        if t is None:
            print("car %3d %-18s no band found: keeps its numbers" % (car, spec["name"]))
            out.pop(str(car), None)
            continue
        out[str(car)] = t
        n = len(t["roof"])
        print("car %3d %-18s roof %4.1f (%4.1f %4.1f %4.1f)   cab %4.1f (%4.1f %4.1f %4.1f)" % (
            car, spec["name"], st["roof"], t["roof"][0], t["roof"][n // 2], t["roof"][-1], st["cab"], t["cab"][0], t["cab"][n // 2], t["cab"][-1]))
        if a.show:
            print("   roof", t["roof"], "\n   cab ", t["cab"])
    with open(STORE, "w") as f:
        f.write("{\n" + ",\n".join(' "%s": %s' % (k, json.dumps(v)) for k, v in sorted(out.items(), key=lambda kv: int(kv[0]))) + "\n}\n")


if __name__ == "__main__":
    main()
