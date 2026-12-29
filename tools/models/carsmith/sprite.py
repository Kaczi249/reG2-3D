#!/usr/bin/env python3
"""Read a car's sprite: what every pixel is, which panel it belongs to, and what the picture says of colour and height.

The sprite is the only drawing of the car there is, and it is drawn to be read from straight above:

    lacquer   the pixels that change their hue from one colour variant of the sprite to the next. Glass, chrome,
              rubber, lamps and the black outline only get a little lighter or darker in the 38 of them.
    panels    the lacquer falls into the bonnet, the roof, the boot and the flanks (wings, shoulders, doors seen from
              above). The two screens divide it along the car: they are the runs of rows whose middle is not lacquer.
              Across the car the roof ends at the side glass, the bonnet where the wings begin.
    tone      the artist lit the car from above: the higher a panel, the lighter he drew it. The roof is the lightest
              lacquer of the picture, a bonnet is darker, the wings darker again. `tone` is each panel's brightness as
              a share of the roof's, and the height the hull gives a panel can be checked against it.
    colour    a panel's lacquer is its lit, flat middle: the brighter half of its pixels, without the highlight the
              artist dotted on. (The plain average took the shaded rim in, and a 3D body that is shaded once more
              came out half as bright as its picture.)
    split     a windscreen in two panes has a post down its middle: a column of the screen that is as light as the
              frame while the glass on both sides of it is dark.

    python3 tools/models/carsmith/sprite.py                                       # every car -> sprite.json
    python3 tools/models/carsmith/sprite.py --only 42 --show                      # print one
    python3 tools/models/carsmith/sprite.py --only 8,42 --sheet out.png           # the picture beside what was read

The pixels are the style file's own (art.py), each drawn twice as wide and long so that rows and columns are those of
styles.py; `--atlases DIR` reads the enlarged, filtered pictures of build/atlases instead, as it was done until 2026-12-29.
A build reads sprite.json; the style file is only needed to read the sprites again.
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
STORE = os.path.join(HERE, "sprite.json")
POINTS = 48
LUM = np.array([.299, .587, .114])
_store = None


def read(car):
    """What `measure` stored for this car, or None."""
    global _store
    if _store is None:
        _store = json.load(open(STORE)) if os.path.isfile(STORE) else {}
    return _store.get(str(car))


class Atlas(object):
    def __init__(self, folder):
        from PIL import Image
        self.folder, self.Image, self.pages = folder, Image, {}
        self.atlas = json.load(open(os.path.join(folder, "car_body.json")))
        self.variants = {}
        for e in self.atlas["sprites"]:
            self.variants.setdefault(e["index"], []).append(e)

    def pictures(self, spec):
        """Every colour variant of the car's sprite as (n, rows, columns, 4), row 0 the nose."""
        out = []
        for e in self.variants[spec["sprite"]]:
            page = self.atlas["sheet"] if not e["page"] else self.atlas["sheet"].replace(".png", "_%d.png" % (e["page"] + 1))
            if page not in self.pages:
                self.pages[page] = self.Image.open(os.path.join(self.folder, page)).convert("RGBA")
            r = spec["art_rect"]
            out.append(np.array(self.pages[page].crop((e["x"] + r[0], e["y"] + r[1], e["x"] + r[2], e["y"] + r[3])))[::-1])
        return np.stack(out).astype(float)


def _runs(on):
    """[(first, last)] of the True runs of a row of flags."""
    d = np.diff(np.concatenate([[0], on.astype(int), [0]]))
    return list(zip(np.where(d == 1)[0], np.where(d == -1)[0] - 1))


def _fill(on, gap):
    """Close holes of up to `gap` rows in a row of flags."""
    out = on.copy()
    for a, b in _runs(~on):
        if a > 0 and b < len(on) - 1 and b - a + 1 <= gap:
            out[a:b + 1] = True
    return out


def analyse(spec, pictures, trace=None):
    """-> dict(masks, panels, screens, split, tone, colours); see the head of the file."""
    v = pictures
    art = v[0][..., :3]
    h, w = art.shape[:2]
    inside = (v[..., 3] > 100).all(0)
    lum = art @ LUM
    # A remap tints the whole palette a little, glass and chrome included, so brightness alone changes everywhere. What
    # only lacquer does is change its hue: the spread of the colour with its brightness taken out.
    chroma = v[..., :3] - (v[..., :3] @ LUM)[..., None]
    lacquer = inside & (chroma.std(0).max(-1) > 20)
    x = np.abs(np.arange(w) + .5 - w / 2)            # columns from the centre line
    rows = np.arange(h) + .5

    # Along the car: the share of lacquer in a band beside the centre line (the line itself carries a bonnet's
    # ornament and a roof's aerial). A screen is a run of rows without lacquer there, between two runs with it.
    band = (x > 2) & (x < max(7, .22 * w / 2))
    share = (lacquer & band[None]).sum(1) / np.maximum((inside & band[None]).sum(1), 1)
    paint = _fill(share > .5, 1)
    body = _runs(paint)
    body = [r for r in body if r[1] - r[0] >= 3]
    screens = []
    for (a0, a1), (b0, b1) in zip(body, body[1:]):
        if b0 - a1 - 1 >= 2:
            screens.append((int(a1 + 1), int(b0 - 1)))
    out = dict(size=[int(w), int(h)], screens=screens)
    if len(body) < 2:
        return out
    # The roof is the longest stretch of lacquer that has a screen on at least one side and lies behind the first.
    inner = [r for r in body[1:]] if len(body) > 1 else []
    roof_rows = max(inner[:-1] or inner, key=lambda r: r[1] - r[0]) if len(body) > 2 else body[1]
    k = body.index(roof_rows)
    ws = (body[k - 1][1] + 1, roof_rows[0] - 1)
    rs = (roof_rows[1] + 1, body[k + 1][0] - 1) if k + 1 < len(body) else None
    out.update(ws=[int(ws[0]), int(ws[1])], rs=[int(rs[0]), int(rs[1])] if rs else None, roof_rows=[int(roof_rows[0]), int(roof_rows[1])])

    # Across the car, row by row over the roof: the lacquer that hangs together with the centre line is the roof.
    roof = np.zeros((h, w), bool)
    half = np.zeros(h)
    c = w // 2
    for r in range(roof_rows[0], roof_rows[1] + 1):
        for sgn in (1, -1):
            j = c if sgn > 0 else c - 1
            miss = 0
            while 0 <= j < w and miss < 2:
                if lacquer[r, j]:
                    roof[r, j] = True
                    miss = 0
                else:
                    miss += 1
                j += sgn
        half[r] = roof[r].sum() / 2.0
    # ... but a roof without side glass runs out into the flanks: cut it where the brightness falls off the roof's own.
    core = roof & (x[None] < 5)
    top = float(np.median(lum[core])) if core.any() else 0.0
    if trace is not None:
        t0, t1 = trace["rows"]
        lim = np.interp(rows, np.arange(t0, t1 + 1) + .5, np.array(trace["roof"]) + 1.0)
        roof &= x[None] <= lim[:, None]
    else:
        roof &= lum > .62 * top
    hood = lacquer & (rows[:, None] < ws[0]) & ~roof
    boot = lacquer & (rows[:, None] > (rs[1] if rs else roof_rows[1])) & ~roof
    # The bonnet proper is what lies between the wings: as wide as the windscreen's foot, the rest is flank.
    wide = float(np.percentile(x[None].repeat(h, 0)[roof], 96)) if roof.any() else w / 4
    centre = x[None] <= wide + 1.5
    flank = lacquer & ~roof & ~(hood & centre) & ~(boot & centre)
    hood, boot = hood & centre, boot & centre
    panels = dict(roof=roof, hood=hood, boot=boot, flank=flank)
    out["masks"] = dict(lacquer=lacquer, inside=inside, **panels)

    def lit(mask):
        """The pixels of a panel that are its flat, lit lacquer: between its median and its 92nd percentile."""
        if mask.sum() < 12:
            return None
        l = lum[mask]
        lo, hi = np.percentile(l, 50), np.percentile(l, 92)
        return mask & (lum >= lo) & (lum <= hi)

    colours, tone, points = {}, {}, {}
    for name, mask in panels.items():
        m = lit(mask)
        if m is None or m.sum() < 6:
            continue
        colours[name] = [round(float(q), 1) for q in art[m].mean(0)]
        rr, cc = np.where(m)
        order = np.argsort(lum[rr, cc], kind="stable")
        pick = order[np.unique(np.linspace(0, len(order) - 1, POINTS).astype(int))]
        # (u, v) of the sprite's art rectangle as the renderer reads it: the picture is stored tail first
        points[name] = [round(float(q), 4) for i in pick for q in ((cc[i] + .5) / w, (h - 1 - rr[i] + .5) / h)]
    if "roof" in colours:
        base = max(float(np.dot(colours["roof"], LUM)), 1.0)
        tone = {k: round(float(np.dot(c, LUM)) / base, 3) for k, c in colours.items()}
    out.update(colours=colours, tone=tone, points=points, roof_half=round(float(np.percentile(half[roof_rows[0]:roof_rows[1] + 1], 75)), 2))

    # The windscreen's post: in the rows of the screen, the centre columns against the glass beside them.
    a, b = ws
    if b - a >= 1:
        glass = lum[a:b + 1][:, (x > 3) & (x < max(6, .5 * wide))]
        post = lum[a:b + 1][:, x < 1.5]
        dark = float(np.median(glass))
        frame = float(np.percentile(lum[max(a - 2, 0):b + 3][:, x < wide], 85))
        rise = (float(np.median(post)) - dark) / max(frame - dark, 12.0)
        out["split"] = dict(rise=round(rise, 2), on=bool(rise > .45 and frame - dark > 25))
    return out


def trusted(car, a):
    """Whether the reading is one of a plain car: its windscreen lies where the drawing board (styles.py) has it, and
    the roof is the lightest lacquer. A police car's white roof, a glass roof, a wreck or a van's flat top is not."""
    import styles
    row = styles.CARS.get(car)
    if not row or row["family"] not in ("forties", "fifties", "sport", "bubble") or row.get("wreck") or not a.get("ws"):
        return False
    if max(abs(a["ws"][0] - row["ws"][0]), abs(a["ws"][1] + 1 - row["ws"][1])) > 4:      # (two pixels of the sprite)
        return False
    tone = a.get("tone") or {}
    return "roof" in tone and .30 < tone.get("hood", 0) < 1.05 and tone.get("flank", 1) < 1.05


def source(atlases="", sty=""):
    """Where the pictures come from: the style file, or the atlases if a folder of them is named."""
    if atlases:
        return Atlas(atlases)
    import art
    return art.Style(sty or None)


def measure(at, only=None, show=False):
    import trace as T
    store = {}
    specs = os.path.join(ROOT, "tools", "specs", "cars")
    for f in sorted(os.listdir(specs)):
        if not f.startswith("car_spec_"):
            continue
        spec = json.load(open(os.path.join(specs, f)))
        if only and spec["car"] not in only:
            continue
        a = analyse(spec, at.pictures(spec), T.traced(spec["car"]))
        a.pop("masks", None)
        a["ok"] = trusted(spec["car"], a)
        store[str(spec["car"])] = a
        if show:
            print("car %2d %-16s %s ws %s rs %s roof %s split %s tone %s" % (spec["car"], spec["name"][:16], "ok" if a["ok"] else "--", a.get("ws"), a.get("rs"), a.get("roof_rows"), a.get("split"), a.get("tone")))
    return store


def sheet(at, cars, path, scale=5):
    """The sprite, what each pixel was read as, and the panels in their own lacquer."""
    from PIL import Image
    import trace as T
    tiles = []
    for car in cars:
        spec = json.load(open(os.path.join(ROOT, "tools", "specs", "cars", "car_spec_%03d.json" % car)))
        v = at.pictures(spec)
        a = analyse(spec, v, T.traced(car))
        art = v[0][..., :3]
        cls = np.full(art.shape, 60.0)
        flat = cls.copy()
        if "masks" in a:
            m = a["masks"]
            cls[m["inside"]] = (20, 20, 24)
            for name, col in (("flank", (70, 110, 200)), ("hood", (220, 150, 40)), ("boot", (200, 80, 160)), ("roof", (240, 240, 120))):
                cls[m[name]] = col
            flat[m["inside"]] = art[m["inside"]] * .35
            for name in ("flank", "hood", "boot", "roof"):
                if name in a["colours"]:
                    flat[m[name]] = a["colours"][name]
            for key in ("ws", "rs"):
                if a.get(key):
                    cls[a[key][0]:a[key][1] + 1][m["inside"][a[key][0]:a[key][1] + 1] & ~m["lacquer"][a[key][0]:a[key][1] + 1]] = (90, 200, 220) if not (key == "ws" and a.get("split", {}).get("on")) else (240, 60, 60)
        row = np.concatenate([np.where(v[0][..., 3:] > 100, art, 60.0), cls, flat], 1)
        im = Image.fromarray(row.astype(np.uint8)).resize((row.shape[1] * scale, row.shape[0] * scale), Image.NEAREST)
        tiles.append(im)
    out = Image.new("RGB", (sum(t.width + 6 for t in tiles), max(t.height for t in tiles)), (60, 60, 60))
    px = 0
    for t in tiles:
        out.paste(t, (px, 0))
        px += t.width + 6
    out.save(path)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--atlases", default="", help="read the enlarged pictures of this folder instead of the style file")
    ap.add_argument("--sty", default="", help="the style file (default: ste.sty of the game data folder)")
    ap.add_argument("--only", default="")
    ap.add_argument("--show", action="store_true")
    ap.add_argument("--sheet", default="")
    a = ap.parse_args()
    ids = [int(q) for q in a.only.split(",") if q.strip()]
    at = source(a.atlases, a.sty)
    if a.sheet:
        sheet(at, ids, a.sheet)
    else:
        got = measure(at, ids or None, a.show or bool(ids))
        if not ids:
            with open(STORE, "w") as f:
                f.write("{\n" + ",\n".join('"%s": %s' % (k, json.dumps(v, separators=(",", ":"))) for k, v in got.items()) + "\n}\n")
            print("%d cars -> %s" % (len(got), STORE))
