#!/usr/bin/env python3
"""The paint jobs: which colours a car wears and where on its sprite each of them is read.

The sprite is never laid on the model. A colour is a list of sample points on the sprite; the renderer averages those
pixels in the colour variant the car wears (models3d_draw.cpp, CarLacquerTexture), so the 3D car has the colour of its
top-down picture in every remap. Markings are faces of their own above the lacquer (decals.py) with colours of their own.

    python3 tools/models/carsmith/lacquer.py                             # pick the points again -> lacquer.json

A plain car's colours are its panels' lit lacquer, read by sprite.py (roof, bonnet, boot; the body wears the bonnet's).
Where that reading is not trusted the body's colour is the lit half of every lacquer pixel of the sprite - the ones
that change their hue from one colour variant to another. PAINT names the places for everything else:

PAINT[car][name] is a list of boxes (x0, x1, r0, r1) in art pixels - |x| from the centre line, rows from the nose - or
("fixed", r, g, b), or ("bright", boxes) for a thin light line among darker art, or ("lit", boxes) for paint among black
panel gaps, or ("at", points) for single places (x from the centre line, signed; row from the nose). The first name, `body`, is the lacquer of everything that has no colour of its own; `hood`, `roof`, `boot`,
`nose`, `flank` recolour that part of the shell. `cabin` is the pillars and window frames: a hardtop
with a colour of its own (`roof` and `cabin`), which the sprite draws the same grey in every colour of the car.
"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
FILE = os.path.join(HERE, "lacquer.json")
POINTS = 64
AWNING = dict(awning=("fixed", .56, .17, .09), stripe=("fixed", .72, .66, .52))      # the red and cream dashes along the food vans' sides
CREAM = [(12, 15, 104, 114), (0, 12, 15, 50)]
HOTDOG = dict(body=[(30, 42, 90, 160), (6, 28, 10, 24)], roof=[(5, 25, 30, 40)], bun=[(18, 25, 70, 150)], sausage=[(8, 11, 60, 150)],
              mustard=("bright", [(0, 9, 55, 145)]), **AWNING)
PAINT = {
    3: dict(body=[(8, 34, 8, 30), (30, 44, 60, 150)], roof=[(16, 28, 66, 108)]),
    4: dict(body=("lit", [(4, 30, 6, 18), (30, 38, 20, 50)]), roof=[(4, 22, 30, 55)], load=[(16, 22, 78, 148)], dome=[(0, 8, 84, 93)]),
    5: dict(roof=[(0, 12, 68, 90)], cabin="roof"),
    6: dict(body=[(24, 40, 30, 100)], ridge=[(0, 14, 30, 100)]),
    7: dict(body=[(4, 14, 30, 45), (0, 30, 130, 200)]),
    11: dict(body=[(0, 9, 70, 80), (0, 9, 110, 125)], hood=[(16, 28, 70, 200)], roof="hood", nose="hood", wall="hood"),
    12: dict(body=("lit", [(22, 30, 8, 40)]), hood=[(4, 14, 15, 35)], boot="hood", roof=[(4, 15, 52, 64)]),
    13: dict(roof=[(0, 14, 50, 75)], cabin="roof"),
    17: dict(body=("lit", [(4, 30, 8, 28), (8, 18, 76, 92)]), roof=("lit", [(10, 30, 56, 69)]), ladder=[(0, 16, 150, 220)]),
    19: dict(body=[(16, 22, 34, 42), (14, 16, 56, 76), (10, 22, 14, 28)], stripe=[(0, 3, 8, 25), (0, 10, 58, 74)]),
    21: dict(body=[(4, 14, 20, 35), (4, 14, 45, 70)]),
    22: dict(body=[(4, 18, 10, 38)], roof=[(4, 18, 55, 68)], star=("bright", [(0, 5, 22, 33)])),
    23: HOTDOG, 24: HOTDOG, 25: HOTDOG, 26: HOTDOG, 85: HOTDOG,
    27: dict(body=[(28, 42, 90, 160)], roof=[(6, 24, 24, 34)], hood="roof", scoop=[(4, 20, 64, 90)], cone=[(0, 8, 105, 140)], **AWNING),
    30: dict(body=[(4, 18, 10, 38)], roof=[(4, 18, 55, 80)], star=("bright", [(0, 5, 22, 33)])),
    34: dict(body=("lit", [(24, 31, 12, 60)]), hood=CREAM, roof="hood", boot="hood", cross=("lit", [(8, 15, 118, 126), (8, 15, 130, 138)]), belt=("bright", [(18, 25, 70, 160)])),
    36: dict(body=[(4, 10, 8, 18), (14, 20, 60, 90)], spine=[(0, 2, 40, 80)]),
    39: dict(roof=[(0, 14, 60, 85)], cabin="roof"),
    40: dict(roof=[(0, 14, 50, 80)], cabin="roof"),
    44: dict(roof=[(0, 12, 65, 85)], cabin="roof"),
    49: dict(body=[(8, 22, 12, 34), (8, 16, 62, 92)], stripe=[(0, 4, 62, 92)]),
    51: dict(body=[(6, 16, 14, 32), (8, 16, 78, 100)], white=("fixed", .92, .92, .92), black=("fixed", .05, .05, .06)),
    52: dict(body=("lit", [(26, 34, 90, 145)]), roof=[(8, 26, 36, 44)], hood=[(8, 24, 12, 22)], load="roof", white=[(0, 4, 80, 150)], blue=[(14, 17, 85, 145)]),
    54: dict(body=[(8, 38, 20, 150)]),
    55: dict(body=[(14, 36, 40, 220)]),
    56: dict(body=[(6, 16, 10, 26), (8, 16, 72, 95)], white=("fixed", .92, .92, .92), black=("fixed", .05, .05, .06)),
    57: dict(roof=[(0, 14, 60, 85)], cabin="roof"),
    58: dict(body=[(6, 28, 14, 24), (6, 28, 34, 50)]),
    59: dict(body=[(18, 34, 60, 200)], light=[(0, 9, 76, 174)]),
    60: dict(body=[(30, 38, 60, 220)], cab=[(6, 20, 90, 220)], bonnet=[(4, 16, 20, 60)]),
    61: dict(body=[(10, 34, 26, 38)]),
    63: dict(body=[(6, 20, 18, 28), (6, 26, 38, 64)]),
    64: dict(body=[(6, 24, 12, 26), (4, 16, 38, 60)]),
    65: dict(body=[(8, 34, 20, 230)]),
    66: dict(body=[(6, 30, 50, 62), (20, 34, 215, 240)]),
    67: dict(body=[(6, 30, 30, 100)]),
    68: dict(body=[(6, 30, 30, 100)]),
    # The black car (variant 2, the Zaibatsu's) is painted in greys that lean to green, most of all on the lit roof. These
    # are the places whose shades are black there and still the car's own colour in the other eleven variants.
    70: dict(body=("at", [(-7, 17), (-27, 9), (-23, 9), (23, 9), (-25, 11), (-27, 15), (-13, 19), (13, 21), (-13, 23),
                          (13, 23), (-13, 25), (13, 25), (-13, 119), (-13, 119), (-13, 119), (-13, 119), (-27, 7), (27, 7),
                          (27, 13), (15, 21), (-23, 109), (-23, 111), (25, 113), (-11, 121)])),
    71: dict(body=[(0, 5, 18, 55), (0, 5, 76, 108)], stripe=[(8, 14, 20, 55)]),
    83: dict(body=[(9, 20, 20, 35), (9, 13, 62, 90)], stripe=[(0, 6, 62, 90)]),
    84: dict(body=[(8, 27, 8, 32)], roof=[(0, 14, 50, 90)], hood=[(0, 27, 8, 32)], boot=[(0, 27, 100, 118)]),      # 14's sprite in one dark paint: her lit bonnet, taken towards the roof, made it grey
    86: dict(body=[(12, 28, 60, 170)], strip=[(0, 8, 80, 110)]),
}
_store = None


# How far a bonnet or a boot is taken towards the roof's lacquer. The sprite draws the roof lightest and the bonnet at
# about .6 of it, which is how the artist says "higher"; on a body with a light of its own the full step reads as two
# colours, so the panels below the roof keep half of it.
TOWARDS_ROOF = .5


def paint(car):
    """name -> boxes, the body first. A plain car's colours are its panels' lit lacquer as sprite.py reads them:
    ("panel", name) stands for that reading; the body (flanks, nose, tail) wears the bonnet's."""
    got = dict(PAINT.get(car, {}))
    if not got:
        import sprite
        a = sprite.read(car)
        if a and a.get("ok"):
            got = dict(body=("panel", "hood"), roof=("panel", "roof"), hood=("panel", "hood"), boot=("panel", "boot" if "boot" in a["points"] else "hood"))
    out = {"body": got.pop("body", None)}
    out.update(got)
    return out


def _panel(car, name):
    """The sample points of a panel, as (u, v) of the art rectangle; below the roof half of them are the roof's."""
    import sprite
    a = sprite.read(car)["points"]
    own = np.array(a[name]).reshape(-1, 2)
    if name == "roof":
        return own
    roof = np.array(a["roof"]).reshape(-1, 2)
    n = min(len(own), len(roof))
    k = int(round(n * TOWARDS_ROOF))
    pick = lambda q, m: q[np.unique(np.linspace(0, len(q) - 1, max(m, 1)).astype(int))]
    return np.concatenate([pick(own, n - k), pick(roof, k)]) if k else own


def names(car):
    return list(paint(car))


def swatches(car):
    """What goes into the model's `lacquer` extras, in the order of names()."""
    global _store
    if _store is None:
        _store = json.load(open(FILE))
    return [_store[str(car)][n] for n in names(car)]


def _lacquer(variants):
    """The pixels that are lacquer: those that change with the car's colour from one variant of the sprite to another.
    Glass, chrome, tyres and the black outline are the same in all of them."""
    v = np.stack(variants).astype(float)
    seen = (v[..., 3] > 100).all(0)
    chroma = v[..., :3] - (v[..., :3] @ [.299, .587, .114])[..., None]      # (a remap also tints glass and chrome a little: sprite.py)
    return seen & (chroma.std(0).max(-1) > 20)


def _strip(path, colours):
    """The paint strip as the game builds it (CarLacquerTexture), for modelviewer.py and preview.py --livery."""
    cells = np.repeat(np.array([[round(c) for c in rgb] + [255] for rgb in colours], np.uint8), 8, 0)
    with open(path, "wb") as f:
        f.write(b"RGBA" + np.array([len(cells), 8], "<u4").tobytes() + np.tile(cells, (8, 1)).tobytes())


def measure(atlases, sheets=None, sty=None):
    """The points are picked on the style file's own pixels (art.py), which are what the game averages at them;
    with a folder of atlases, on their enlarged and filtered pictures, as until 2026-12-29."""
    root = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
    variants, store, pages, style = {}, {}, {}, None
    if atlases:
        from PIL import Image
        atlas = json.load(open(os.path.join(atlases, "car_body.json")))
        for e in atlas["sprites"]:
            variants.setdefault(e["index"], []).append(e)
    else:
        import art
        style = art.Style(sty)

    def picture(e, r):
        page = atlas["sheet"] if not e["page"] else atlas["sheet"].replace(".png", "_%d.png" % (e["page"] + 1))
        if page not in pages:
            pages[page] = Image.open(os.path.join(atlases, page)).convert("RGBA")
        return np.array(pages[page].crop((e["x"] + r[0], e["y"] + r[1], e["x"] + r[2], e["y"] + r[3])))
    for f in sorted(os.listdir(os.path.join(root, "tools/specs/cars"))):
        if not f.startswith("car_spec_"):
            continue
        spec = json.load(open(os.path.join(root, "tools/specs/cars", f)))
        every = list(style.pictures(spec, True)[:, ::-1]) if style else [picture(e, spec["art_rect"]) for e in variants[spec["sprite"]]]
        art = every[0][..., :3].astype(float)
        h, w = art.shape[:2]
        x = np.abs(np.arange(w) + .5 - w / 2)
        row = h - .5 - np.arange(h)          # the picture is stored tail first
        spec_paint, out, seen = paint(spec["car"]), {}, {}
        for name, boxes in spec_paint.items():
            lo, hi = .06, .94                # evenly from its darkest to its lightest: the points' mean is the paint's mean
            if isinstance(boxes, str):
                out[name], seen[name] = out[boxes], seen[boxes]
                continue
            if boxes and boxes[0] == "panel":
                picks = [tuple(q) for q in _panel(spec["car"], boxes[1])]
                out[name] = [round(float(q), 4) for p in picks for q in p]
                c = seen[name] = np.mean([art[int(v * h), int(u * w)] for u, v in picks], 0)
                print("car %2d %-14s %-8s %s (panel)" % (spec["car"], spec["name"][:14], name, c.astype(int)))
                continue
            if boxes and boxes[0] == "fixed":
                out[name], seen[name] = list(boxes[1:]), np.array(boxes[1:]) * 255
                continue
            if boxes and boxes[0] == "at":
                picks = [((q + w / 2) / w, (r + .5) / h) for q, r in boxes[1]]
                picks = [(u, 1 - v) for u, v in picks]       # (the picture is stored tail first)
                out[name] = [round(float(q), 4) for p in picks for q in p]
                c = seen[name] = np.mean([art[int(v * h), int(u * w)] for u, v in picks], 0)
                print("car %2d %-14s %-8s %s (at)" % (spec["car"], spec["name"][:14], name, c.astype(int)))
                continue
            if boxes and boxes[0] == "bright":
                boxes, lo, hi = boxes[1], .86, .97
            if boxes and boxes[0] == "lit":
                boxes, lo, hi = boxes[1], .30, .94
            picks = []
            mask = _lacquer(every) if boxes is None else np.ones((h, w), bool)
            if boxes is None:                # the whole car's lacquer: its lit half, not the shaded rims (sprite.py)
                lo, hi = .50, .92
            boxes = boxes or [(0, w, 0, h)]
            for x0, x1, r0, r1 in boxes:     # each box counts the same, whatever its size
                v, u = np.where(((x >= x0) & (x <= x1))[None] & ((row >= r0) & (row <= r1))[:, None] & mask)
                if not len(v):
                    raise SystemExit("car %d: empty box %r for %s" % (spec["car"], (x0, x1, r0, r1), name))
                lum = art[v, u] @ [.299, .587, .114]
                order = np.argsort(lum, kind="stable")
                n = POINTS // len(boxes)
                k = order[np.unique(np.linspace(lo * (len(order) - 1), hi * (len(order) - 1), n).astype(int))]
                picks += [((u[i] + .5) / w, (v[i] + .5) / h) for i in k]
            out[name] = [round(float(q), 4) for p in picks for q in p]
            c = seen[name] = np.mean([art[int(v * h), int(u * w)] for u, v in picks], 0)
            print("car %2d %-14s %-8s %s" % (spec["car"], spec["name"][:14], name, c.astype(int)))
        store[spec["car"]] = out
        if sheets:
            _strip(os.path.join(sheets, "livery_%d.rgba" % spec["sprite"]), [seen[n] for n in spec_paint])
    if sheets:
        return
    with open(FILE, "w") as out:
        out.write("{\n" + ",\n".join('"%d": %s' % (k, json.dumps(v, separators=(",", ":"))) for k, v in store.items()) + "\n}\n")


if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--atlases", default="", help="pick on the enlarged pictures of this folder instead of the style file")
    ap.add_argument("--sty", default="", help="the style file (default: ste.sty of the game data folder)")
    ap.add_argument("--sheets", default="", help="write the paint strips for the model viewer here instead of lacquer.json")
    a = ap.parse_args()
    if a.sheets:
        os.makedirs(a.sheets, exist_ok=True)
    measure(a.atlases, a.sheets, a.sty or None)
