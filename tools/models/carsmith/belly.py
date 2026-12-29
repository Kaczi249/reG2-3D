#!/usr/bin/env python3
"""The floor a sprite draws where the model is open.

A sprite is a solid picture: between a truck's chassis rails, under a transporter's runways, behind a tractor's cab it
draws dark metal, and a model built of rails and decks lets the road show through there. `fill` looks at the finished
model from straight above in the sprite's own pixels (compare.top, as pixelcheck.py does) and lays a flat dark plate
under every drawn pixel the model leaves open, just below the lowest metal round each hole - but only inside the picture: a pixel on the outline is the hull's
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
Y = .078         # the plate's least height: under every chassis, over the road
DROP = .012      # how far under the lowest metal round a hole its plate lies
SLIVER = .004    # cells: how far outside the outline a triangle may reach uncut (a quarter of a pixel)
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


def _model(mesh):
    return [(name, np.asarray(p, float).reshape(-1, 3, 3)) for name, chunks in mesh.parts.items() if "cabin" not in name for p, _, _ in chunks]


def trim(mesh, spec):
    """Whatever stands outside the picture's outline is drawn in onto it. A vehicle of boxes (rail stock, trailers,
    the tank) is as wide as its widest row, and its picture steps a pixel in and out along the side - ribs, brackets,
    steps - and rounds its corners (the flat wagon: 390 pixels too many); a car's hull follows its side but its ends
    are a bumper's bar where the picture is a rounded nose.

    Across first: the outline is each side's outermost drawn pixel a row, joined straight from row to row; the
    triangles that cross it are cut at the rows where it bends, so that they can bend with it, and their points are
    moved in. Then the same along the car, column by column, for the two ends. Tyres are left round. Returns the
    triangles cut."""
    import drawn
    d = mask(spec["car"])
    if d is None or spec["car"] in drawn.SAME:
        return 0
    h, w = d.shape
    # row 0 is the nose, -z; `ax` is the axis moved (0: x, across; 2: z, along), `at` the one the outline runs along
    rows = [np.where(r)[0] for r in d]
    cols = [np.where(c)[0] for c in d.T]
    passes = [(0, 2, (np.arange(h) + .5 - h / 2.0) / 64.0,
               np.array([(c.max() + 1 - w / 2.0) / 64.0 if len(c) else 0.0 for c in rows]),
               np.array([(w / 2.0 - c.min()) / 64.0 if len(c) else 0.0 for c in rows])),
              (2, 0, (np.arange(w) + .5 - w / 2.0) / 64.0,
               np.array([(c.max() + 1 - h / 2.0) / 64.0 if len(c) else 0.0 for c in cols]),
               np.array([(h / 2.0 - c.min()) / 64.0 if len(c) else 0.0 for c in cols]))]

    def cut(poly, at, q):
        """Splits a convex polygon (rows of x y z, normal, uv) at q on axis `at`: (the part before, the part after)."""
        lo, hi = [], []
        for i in range(len(poly)):
            a, b = poly[i], poly[(i + 1) % len(poly)]
            (lo if a[at] <= q else hi).append(a)
            if (a[at] - q) * (b[at] - q) < 0:
                m = a + (b - a) * ((q - a[at]) / (b[at] - a[at]))
                m[at] = q
                lo.append(m)
                hi.append(m)
        return lo, hi

    count = 0
    for ax, at, centre, far, near in passes:
        n = len(centre)
        least = np.minimum(far, near)
        # (a triangle bends only where the outline does: a straight run of both sides needs no cut)
        bend = np.ones(n, bool)
        bend[1:-1] = (np.abs(np.diff(far, 2)) > 1e-9) | (np.abs(np.diff(near, 2)) > 1e-9)
        qb = centre[bend]

        def clamp(p):
            p[:, ax] = np.clip(p[:, ax], -np.interp(p[:, at], centre, near), np.interp(p[:, at], centre, far))
            return p

        for name, chunks in mesh.parts.items():
            if "car_tyre" in name or "car_rim" in name:
                continue
            for ci, (p, nrm, u) in enumerate(chunks):
                v = np.concatenate([np.asarray(p, float), np.asarray(nrm, float), np.asarray(u, float)], 1).reshape(-1, 3, 8)
                if not len(v):
                    continue
                q0, q1 = v[:, :, at].min(1), v[:, :, at].max(1)
                i0 = np.clip(np.searchsorted(centre, q0) - 1, 0, n - 1)
                i1 = np.clip(np.searchsorted(centre, q1), 0, n - 1)
                reach = np.abs(v[:, :, ax]).max(1)
                # (a quarter of a pixel outside is no pixel: such a triangle is not cut, its points are moved only)
                need = np.array([reach[t] > least[i0[t]:i1[t] + 1].min() + SLIVER for t in range(len(v))])
                if not need.any():
                    g = clamp(v.reshape(-1, 8).copy())
                    chunks[ci] = (g[:, :3], g[:, 3:6], g[:, 6:8])
                    continue
                out = [clamp(v[~need].reshape(-1, 8).copy())]
                for t in np.where(need)[0]:
                    rest = [row.copy() for row in v[t]]
                    for q in qb[(qb > q0[t] + 1e-7) & (qb < q1[t] - 1e-7)]:
                        part, rest = cut(rest, at, q)
                        if len(part) >= 3:
                            g = clamp(np.array(part))
                            out.append(np.concatenate([g[[0, k, k + 1]] for k in range(1, len(g) - 1)]))
                        if len(rest) < 3:
                            break
                    if len(rest) >= 3:
                        g = clamp(np.array(rest))
                        out.append(np.concatenate([g[[0, k, k + 1]] for k in range(1, len(g) - 1)]))
                    count += 1
                o = np.concatenate(out)
                chunks[ci] = (o[:, :3], o[:, 3:6], o[:, 6:8])
    return count


def holes(mesh, spec, edge=False):
    """Drawn pixels inside the picture that the model leaves open (rows from the tail, as compare.top draws), as a list
    of holes: (pixels [(row, col)], the height its plate lies at). `edge`: the picture's outline pixels too."""
    import compare
    import drawn
    drawn_px = mask(spec["car"])
    if drawn_px is None or spec["car"] in drawn.SAME:           # (26 is not built to its picture)
        return None, []
    d = drawn_px[::-1]
    h, w = d.shape
    n = 2 * K
    _, cls, depth = compare.top(_model(mesh), w * n, h * n, n * 64.0)
    on = (cls > 0).reshape(h, n, w, n)
    body = on.mean((1, 3)) > .5
    # how high the model stands over each pixel it covers (the median of its samples)
    high = np.where(on, depth.reshape(h, n, w, n), np.nan)
    import warnings
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", RuntimeWarning)       # (a pixel the model does not touch: nan)
        high = np.nanmedian(high.transpose(0, 2, 1, 3).reshape(h, w, n * n), 2)
    pad = np.pad(d, 1)
    inner = np.ones_like(d)
    for dy in (0, 1, 2):
        for dx in (0, 1, 2):
            inner &= pad[dy:dy + h, dx:dx + w]
    open_px = (d if edge else inner) & ~body
    seen, out = np.zeros_like(open_px), []
    for y, x in zip(*np.where(open_px)):
        if seen[y, x]:
            continue
        stack, part, rim = [(y, x)], [], []
        seen[y, x] = True
        while stack:
            a, b = stack.pop()
            part.append((a, b))
            for c, e in ((a + 1, b), (a - 1, b), (a, b + 1), (a, b - 1)):
                if not (0 <= c < h and 0 <= e < w):
                    continue
                if open_px[c, e]:
                    if not seen[c, e]:
                        seen[c, e] = True
                        stack.append((c, e))
                elif body[c, e] and np.isfinite(high[c, e]):
                    rim.append(high[c, e])
        if len(part) >= (1 if edge else LEAST):            # (smaller: the rasteriser's, not the model's)
            # Just under the low metal round the hole (its lower quarter: one tyre beside it is not the frame), so the plate closes the frame it lies in and does not hang
            # in the air below it (a plate at one height for all showed from the side as a line under the transporter).
            out.append((part, max(Y, (float(np.percentile(rim, 25)) if rim else Y) - DROP)))
    return (h, w), out


def fill(mesh, spec, edge=False):
    """Lays the plates; returns how many pixels they cover. `edge`: out to the picture's outline (a vehicle of boxes,
    whose outline is brackets and buffers; a car's is its hull's business)."""
    size, found = holes(mesh, spec, edge)
    if not found:
        return 0
    h, w = size
    pts, count = [], 0
    for part, y in found:
        px = np.zeros((h, w), bool)
        for a, b in part:
            px[a, b] = True
        count += len(part)
        for i in np.where(px.any(1))[0]:
            row = np.concatenate([[False], px[i], [False]])
            edges = np.where(row[1:] != row[:-1])[0]
            z0, z1 = (h / 2.0 - i) / 64.0, (h / 2.0 - i - 1) / 64.0
            for a, b in zip(edges[::2], edges[1::2]):
                x0, x1 = (a - w / 2.0) / 64.0, (b - w / 2.0) / 64.0
                pts += [(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z0), (x1, y, z1), (x0, y, z1)]
    p = np.array(pts, float)
    mesh.parts.setdefault("car_trim", []).append((p, np.tile([0.0, 1.0, 0.0], (len(p), 1)), np.full((len(p), 2), -1.0)))
    return count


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
